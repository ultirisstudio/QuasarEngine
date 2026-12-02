#include "helpers/LogHelpers.h"
#include "helpers/MathHelpers.h"
#include "helpers/NullWindow.h"
#include "helpers/RenderHelpers.h"

#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Pipeline.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/api/VertexArray.h>
#include <quasar/renderer/effects/AutoExposure.h>
#include <quasar/renderer/effects/ToneMapper.h>

#include <doctest/doctest.h>

#include <glad/gl.h>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cmath>
#include <string_view>

namespace
{
    constexpr std::string_view BandsShader = R"(
#type vertex
#version 450 core

void main()
{
    const vec2 positions[3] = vec2[](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
    gl_Position = vec4(positions[gl_VertexID], 0.0, 1.0);
}

#type fragment
#version 450 core
uniform vec3 u_Luminances;
uniform vec2 u_Ends;
layout(location = 0) out vec4 o_Color;

void main()
{
    float x = gl_FragCoord.x / 64.0;
    o_Color = vec4(vec3(x < u_Ends.x ? u_Luminances.x : (x < u_Ends.y ? u_Luminances.y : u_Luminances.z)), 1.0);
}
)";

    class Fixture
    {
    public:
        Fixture() : m_Window(TestHelpers::CreateWindowWithContext())
        {
            REQUIRE(m_Window != nullptr);
            m_Image = GetContext().CreateFramebuffer({.Width = 64, .Height = 16, .Attachments = {Quasar::FramebufferFormat::Rgba16F}});
            m_Exposure = Quasar::AutoExposure::Create(GetContext());
            m_Shader = TestHelpers::CreateShader(GetContext(), BandsShader, "Bands");
            m_Pipeline = GetContext().CreatePipeline({.Shader = m_Shader.get(), .DepthTest = false, .Culling = Quasar::CullMode::None});
            m_Triangle = GetContext().CreateVertexArray();
            REQUIRE(m_Image != nullptr);
            REQUIRE(m_Exposure != nullptr);
            REQUIRE(m_Pipeline != nullptr);
            REQUIRE(m_Triangle != nullptr);
        }

        Quasar::GraphicsContext& GetContext() const { return *m_Window->GetGraphicsContext(); }
        Quasar::AutoExposure& GetExposure() const { return *m_Exposure; }
        Quasar::Framebuffer& GetImage() const { return *m_Image; }

        float Measure(const glm::vec3& luminances, const glm::vec2& ends, const Quasar::AutoExposureSettings& settings, float deltaTime = 0.0f) const
        {
            m_Shader->SetVec3("u_Luminances", luminances);
            m_Shader->SetVec2("u_Ends", ends);
            m_Pipeline->Bind();
            m_Image->Bind();
            GetContext().Draw(*m_Triangle, 3);
            m_Image->Unbind();
            m_Exposure->Update(*m_Image, settings, deltaTime);
            return m_Exposure->ReadExposure();
        }

        float Measure(float luminance, const Quasar::AutoExposureSettings& settings, float deltaTime = 0.0f) const
        {
            return Measure(glm::vec3(luminance), {1.0f, 1.0f}, settings, deltaTime);
        }

    private:
        Quasar::Scope<Quasar::Window> m_Window;
        Quasar::Scope<Quasar::Framebuffer> m_Image;
        Quasar::Scope<Quasar::AutoExposure> m_Exposure;
        Quasar::Scope<Quasar::Shader> m_Shader;
        Quasar::Scope<Quasar::Pipeline> m_Pipeline;
        Quasar::Scope<Quasar::VertexArray> m_Triangle;
    };

    bool IsNearRatio(float value, float expected, float tolerance = 0.04f)
    {
        return std::abs((value / expected) - 1.0f) < tolerance;
    }
}

TEST_CASE("The auto exposure brings the average luminance of the image to mid gray, by its compensation and within its luminances")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    CHECK(fixture.GetExposure().ReadExposure() == 0.0f);

    CHECK(IsNearRatio(fixture.Measure(2.0f, {}), 0.09f));
    CHECK(IsNearRatio(fixture.GetExposure().ReadLuminance(), 2.0f));
    fixture.GetExposure().Reset();
    CHECK(IsNearRatio(fixture.Measure(2.0f, {.Compensation = 1.0f}), 0.18f));
    fixture.GetExposure().Reset();
    CHECK(IsNearRatio(fixture.Measure(0.001f, {}), 6.0f));
    CHECK(IsNearRatio(fixture.GetExposure().ReadLuminance(), 0.03f));
    fixture.GetExposure().Reset();
    CHECK(IsNearRatio(fixture.Measure(500.0f, {}), 0.006f));
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The auto exposure leaves out the black pixels and the pixels outside of its percentiles")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;

    CHECK(IsNearRatio(fixture.Measure({0.0f, 1.0f, 1.0f}, {0.5f, 1.0f}, {}), 0.18f));
    fixture.GetExposure().Reset();
    CHECK(IsNearRatio(fixture.Measure({0.01f, 10.0f, 10000.0f}, {0.5f, 0.97f}, {}), 0.018f));
    fixture.GetExposure().Reset();
    CHECK(IsNearRatio(fixture.Measure({0.01f, 10.0f, 10.0f}, {0.5f, 1.0f}, {.LowPercentile = 0.0f, .HighPercentile = 1.0f}), 0.18f / std::sqrt(0.01f * 10.0f)));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The auto exposure jumps to the image at first, then follows it in stops, faster toward a brighter image")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const Quasar::AutoExposureSettings settings{.BrightenSpeed = 1.0f, .DarkenSpeed = 3.0f};

    const float start = fixture.Measure(1.0f, settings, 10.0f);
    CHECK(IsNearRatio(start, 0.18f));
    const float darker = fixture.Measure(4.0f, settings, 0.1f);
    const float expectedDarker = std::exp2(std::log2(start) + ((std::log2(start / 4.0f) - std::log2(start)) * (1.0f - std::exp(-0.3f))));
    CHECK(IsNearRatio(darker, expectedDarker, 0.01f));
    const float brighter = fixture.Measure(1.0f, settings, 0.1f);
    const float expectedBrighter = std::exp2(std::log2(darker) + ((std::log2(start) - std::log2(darker)) * (1.0f - std::exp(-0.1f))));
    CHECK(IsNearRatio(brighter, expectedBrighter, 0.01f));
    CHECK(IsNearRatio(fixture.Measure(1.0f, {.BrightenSpeed = 0.0f}, 0.1f), 0.18f));

    fixture.Measure(4.0f, settings, 0.1f);
    fixture.GetExposure().Reset();
    CHECK(IsNearRatio(fixture.Measure(4.0f, settings, 0.1f), 0.045f));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The tone mapper multiplies the colors by the exposure of an auto exposure")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const Quasar::Scope<Quasar::ToneMapper> toneMapper = Quasar::ToneMapper::Create(fixture.GetContext());
    const Quasar::Scope<Quasar::Framebuffer> target = fixture.GetContext().CreateFramebuffer({.Width = 64, .Height = 16});
    REQUIRE(toneMapper != nullptr);
    REQUIRE(target != nullptr);
    fixture.Measure(4.0f, {});

    toneMapper->Apply(fixture.GetImage(), target.get(), 1.0f, Quasar::Tonemapping::None, &fixture.GetExposure().GetExposure());
    CHECK(TestHelpers::IsNear(TestHelpers::ReadColor(*target, 3, 3), {118, 118, 118, 255}, 3));
    toneMapper->Apply(fixture.GetImage(), target.get(), 2.0f, Quasar::Tonemapping::None, &fixture.GetExposure().GetExposure());
    CHECK(TestHelpers::IsNear(TestHelpers::ReadColor(*target, 3, 3), {162, 162, 162, 255}, 3));
    toneMapper->Apply(fixture.GetImage(), target.get(), 0.1f, Quasar::Tonemapping::None);
    CHECK(TestHelpers::IsNear(TestHelpers::ReadColor(*target, 3, 3), {170, 170, 170, 255}, 2));
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}
