#include "helpers/LogHelpers.h"
#include "helpers/MathHelpers.h"
#include "helpers/NullWindow.h"
#include "helpers/TemporaryFiles.h"

#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/lighting/EnvironmentMap.h>

#include <doctest/doctest.h>

#include <glad/gl.h>
#include <glm/geometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    constexpr std::uint32_t PanoramaWidth = 64;
    constexpr std::uint32_t PanoramaHeight = 32;

    constexpr std::string_view SampleShader = R"(
#type compute
#version 450 core
layout(local_size_x = 1) in;
layout(binding = 3) uniform samplerCube u_Environment;
layout(binding = 1, rgba16f) writeonly uniform imageCube u_Result;
uniform vec3 u_Direction;

void main()
{
    imageStore(u_Result, ivec3(0), textureLod(u_Environment, u_Direction, 0.0));
}
)";

    class Fixture
    {
    public:
        Fixture() : m_Window(TestHelpers::CreateWindowWithContext())
        {
            REQUIRE(m_Window != nullptr);
            const std::optional<Quasar::ShaderSpecification> specification = Quasar::ShaderSpecification::Parse("Sample", SampleShader);
            REQUIRE(specification.has_value());
            m_Sampler = GetContext().CreateShader(*specification);
            m_Result = GetContext().CreateTextureCube({.Size = 1, .Mipmaps = false});
            REQUIRE(m_Sampler != nullptr);
            REQUIRE(m_Result != nullptr);
        }

        Quasar::GraphicsContext& GetContext() const { return *m_Window->GetGraphicsContext(); }

        // A panorama whose red is u and whose green is v, at the center of each pixel
        Quasar::Scope<Quasar::Texture2D> CreateCoordinatesPanorama() const
        {
            std::vector<float> pixels;
            for (std::uint32_t y = 0; y < PanoramaHeight; ++y)
            {
                for (std::uint32_t x = 0; x < PanoramaWidth; ++x)
                {
                    pixels.insert(pixels.end(), {(static_cast<float>(x) + 0.5f) / static_cast<float>(PanoramaWidth),
                                                 (static_cast<float>(y) + 0.5f) / static_cast<float>(PanoramaHeight), 0.0f, 1.0f});
                }
            }
            Quasar::Scope<Quasar::Texture2D> panorama =
                GetContext().CreateTexture2D({.Width = PanoramaWidth, .Height = PanoramaHeight, .Format = Quasar::TextureFormat::Rgba16F, .Mipmaps = false},
                                             std::as_bytes(std::span(pixels)));
            REQUIRE(panorama != nullptr);
            return panorama;
        }

        glm::vec4 Sample(Quasar::TextureCube& environment, glm::vec3 direction) const
        {
            environment.Bind(3);
            m_Result->BindImage(1, 0);
            m_Sampler->SetVec3("u_Direction", direction);
            GetContext().DispatchCompute(*m_Sampler, {1, 1, 1});
            m_Result->Bind(4);
            glActiveTexture(GL_TEXTURE4);
            GLint name = 0;
            glGetIntegerv(GL_TEXTURE_BINDING_CUBE_MAP, &name);
            glm::vec4 texel(0.0f);
            glGetTextureSubImage(static_cast<GLuint>(name), 0, 0, 0, 0, 1, 1, 1, GL_RGBA, GL_FLOAT, sizeof(texel), &texel);
            return texel;
        }

    private:
        Quasar::Scope<Quasar::Window> m_Window;
        Quasar::Scope<Quasar::Shader> m_Sampler;
        Quasar::Scope<Quasar::TextureCube> m_Result;
    };

    bool IsAt(glm::vec4 texel, glm::vec2 coordinates)
    {
        constexpr float tolerance = 0.02f;
        return std::abs(texel.x - coordinates.x) < tolerance && std::abs(texel.y - coordinates.y) < tolerance;
    }
}

TEST_CASE("An environment map shows the center of the panorama toward -Z, +X on its right, and its top straight up")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const Quasar::Scope<Quasar::Texture2D> panorama = fixture.CreateCoordinatesPanorama();

    const Quasar::Scope<Quasar::TextureCube> environment = Quasar::CreateEnvironmentMap(fixture.GetContext(), *panorama, 32);

    REQUIRE(environment != nullptr);
    CHECK(environment->GetSpecification().Size == 32);
    CHECK(environment->GetSpecification().Format == Quasar::TextureFormat::Rgba16F);
    CHECK(environment->GetLevelCount() == 6);
    CHECK(IsAt(fixture.Sample(*environment, {0.0f, 0.0f, -1.0f}), {0.5f, 0.5f}));
    CHECK(IsAt(fixture.Sample(*environment, {1.0f, 0.0f, 0.0f}), {0.75f, 0.5f}));
    CHECK(IsAt(fixture.Sample(*environment, {-1.0f, 0.0f, 0.0f}), {0.25f, 0.5f}));
    CHECK(fixture.Sample(*environment, {0.0f, 1.0f, 0.0f}).y < 0.03f);
    CHECK(fixture.Sample(*environment, {0.0f, -1.0f, 0.0f}).y > 0.97f);
    const glm::vec3 diagonal = glm::normalize(glm::vec3(1.0f, 1.0f, -1.0f));
    const float up = std::acos(diagonal.y) / std::numbers::pi_v<float>;
    CHECK(IsAt(fixture.Sample(*environment, diagonal), {0.625f, up}));
    const glm::vec3 behind = glm::normalize(glm::vec3(0.3f, -0.2f, 1.0f));
    const glm::vec2 expected(0.5f + (std::atan2(behind.x, -behind.z) / (2.0f * std::numbers::pi_v<float>)), std::acos(behind.y) / std::numbers::pi_v<float>);
    CHECK(IsAt(fixture.Sample(*environment, behind), expected));
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("An environment map is loaded from an HDR file, and is refused without a file or with faces of size 0")
{
    const Fixture fixture;
    {
        const TestHelpers::ScopedLog log;
        std::string hdr = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 4\n";
        for (int pixel = 0; pixel < 8; ++pixel)
        {
            hdr += std::string{'\x80', '\x80', '\x80', '\x82'};
        }
        const TestHelpers::TemporaryFile file("Sky.hdr", hdr);

        const Quasar::Scope<Quasar::TextureCube> environment = Quasar::LoadEnvironmentMap(fixture.GetContext(), file.GetPath(), 8);

        REQUIRE(environment != nullptr);
        CHECK(environment->GetSpecification().Size == 8);
        const glm::vec4 texel = fixture.Sample(*environment, {0.0f, 0.0f, -1.0f});
        CHECK(TestHelpers::IsNear(texel.x, 2.0f, 1e-3f));
        CHECK(TestHelpers::IsNear(texel.z, 2.0f, 1e-3f));
        CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
    }
    {
        const TestHelpers::ScopedLog log;
        CHECK(Quasar::LoadEnvironmentMap(fixture.GetContext(), std::filesystem::temp_directory_path() / "Missing.hdr") == nullptr);
        CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
    }
    {
        const TestHelpers::ScopedLog log;
        const Quasar::Scope<Quasar::Texture2D> panorama = fixture.CreateCoordinatesPanorama();
        CHECK(Quasar::CreateEnvironmentMap(fixture.GetContext(), *panorama, 0) == nullptr);
        CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
    }
}
