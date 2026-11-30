#include "helpers/LogHelpers.h"
#include "helpers/NullWindow.h"

#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/Camera.h>
#include <quasar/renderer/Color.h>
#include <quasar/renderer/Renderer.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/lighting/Lights.h>
#include <quasar/renderer/material/Material.h>
#include <quasar/renderer/material/PipelineLibrary.h>
#include <quasar/renderer/mesh/Mesh.h>
#include <quasar/renderer/mesh/Primitives.h>

#include <doctest/doctest.h>

#include <glad/gl.h>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/mat4x4.hpp>
#include <glm/matrix.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace
{
    constexpr std::uint32_t Size = 48;
    constexpr float GroundSize = 40.0f;

    using Image = std::vector<glm::vec4>;

    class Fixture
    {
    public:
        Fixture() : m_Window(TestHelpers::CreateWindowWithContext())
        {
            REQUIRE(m_Window != nullptr);
            m_Library = Quasar::CreateScope<Quasar::PipelineLibrary>(GetContext());
            REQUIRE(m_Library->AddDefaults());
            m_Renderer = Quasar::Renderer::Create(GetContext());
            m_Quad = Quasar::Mesh::Create(GetContext(), Quasar::Primitives::CreateQuad());
            m_Material = m_Library->CreateMaterial(Quasar::PipelineLibrary::BlinnPhong);
            m_Framebuffer = GetContext().CreateFramebuffer(
                {.Width = Size, .Height = Size, .Attachments = {Quasar::FramebufferFormat::Rgba16F, Quasar::FramebufferFormat::Depth24Stencil8}});
            REQUIRE(m_Renderer != nullptr);
            REQUIRE(m_Quad != nullptr);
            REQUIRE(m_Material != nullptr);
            REQUIRE(m_Framebuffer != nullptr);
            m_Material->SetFloat("Specular", 0.0f);
        }

        Quasar::GraphicsContext& GetContext() const { return *m_Window->GetGraphicsContext(); }

        void Draw(const Quasar::Camera& camera, const Quasar::SceneLights& lights, Quasar::Framebuffer& target) const
        {
            target.ClearColor(0, glm::vec4(0.0f));
            target.ClearDepthStencil();
            m_Renderer->BeginScene(camera, &target, lights);
            const glm::mat4 ground = glm::scale(glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f)), glm::vec3(GroundSize));
            m_Renderer->Submit(*m_Quad, *m_Material, ground);
            m_Renderer->EndScene();
        }

        Image Render(const Quasar::Camera& camera, const Quasar::SceneLights& lights) const
        {
            Draw(camera, lights, *m_Framebuffer);
            GetContext().EndFrame();
            return Read(*m_Framebuffer);
        }

        Quasar::Scope<Quasar::Framebuffer> CreateTarget() const
        {
            return GetContext().CreateFramebuffer(
                {.Width = Size, .Height = Size, .Attachments = {Quasar::FramebufferFormat::Rgba16F, Quasar::FramebufferFormat::Depth24Stencil8}});
        }

        static Image Read(Quasar::Framebuffer& framebuffer)
        {
            Image pixels(std::size_t{Size} * Size);
            framebuffer.Bind();
            glReadPixels(0, 0, Size, Size, GL_RGBA, GL_FLOAT, pixels.data());
            framebuffer.Unbind();
            return pixels;
        }

    private:
        Quasar::Scope<Quasar::Window> m_Window;
        Quasar::Scope<Quasar::PipelineLibrary> m_Library;
        Quasar::Scope<Quasar::Renderer> m_Renderer;
        Quasar::Scope<Quasar::Mesh> m_Quad;
        Quasar::Scope<Quasar::Material> m_Material;
        Quasar::Scope<Quasar::Framebuffer> m_Framebuffer;
    };

    Quasar::SceneLights CreateLights()
    {
        Quasar::SceneLights lights{.Directional = std::nullopt};
        for (int z = 0; z < 6; ++z)
        {
            for (int x = 0; x < 6; ++x)
            {
                const glm::vec3 position(-5.0f + (2.0f * static_cast<float>(x)), 0.3f + (0.2f * static_cast<float>(z % 3)),
                                         2.0f - (1.5f * static_cast<float>(z)));
                const glm::vec3 color(0.3f + (0.1f * static_cast<float>(x)), 0.5f, 0.8f - (0.1f * static_cast<float>(z)));
                if ((x + z) % 3 == 0)
                {
                    lights.Spots.push_back({.Position = position + glm::vec3(0.0f, 1.0f, 0.0f),
                                            .Direction = {0.2f, -1.0f, 0.1f},
                                            .Color = color,
                                            .Intensity = 0.2f,
                                            .Range = 2.5f,
                                            .InnerAngle = glm::radians(15.0f),
                                            .OuterAngle = glm::radians(40.0f)});
                }
                else
                {
                    lights.Points.push_back({.Position = position, .Color = color, .Intensity = 0.05f, .Range = 1.0f + (0.25f * static_cast<float>(x % 3))});
                }
            }
        }
        return lights;
    }

    Quasar::Camera CreatePerspective()
    {
        Quasar::Camera camera;
        camera.SetPerspective({.VerticalFov = glm::radians(70.0f), .Near = 0.1f, .Far = 100.0f});
        camera.SetPosition({0.0f, 3.0f, 5.0f});
        camera.LookAt({0.0f, 0.0f, -2.0f}, {0.0f, 1.0f, 0.0f});
        return camera;
    }

    float GetLargestDifference(const Image& first, const Image& second)
    {
        float largest = 0.0f;
        for (std::size_t index = 0; index < first.size(); ++index)
        {
            const glm::vec4 difference = glm::abs(first[index] - second[index]);
            largest = std::max({largest, difference.x, difference.y, difference.z});
        }
        return largest;
    }

    float Attenuate(glm::vec3 toLight, float range)
    {
        const float distanceSquared = std::max(glm::dot(toLight, toLight), 1e-4f);
        const float fade = std::clamp(1.0f - std::pow(distanceSquared / (range * range), 2.0f), 0.0f, 1.0f);
        return fade * fade / distanceSquared;
    }

    glm::vec3 LightGround(glm::vec3 position, const Quasar::SceneLights& lights)
    {
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        glm::vec3 color(0.0f);
        const auto add = [&](glm::vec3 lightPosition, float range, glm::vec3 radiance)
        {
            const glm::vec3 toLight = lightPosition - position;
            if (glm::dot(toLight, toLight) < range * range)
            {
                color += radiance * Attenuate(toLight, range) * std::max(glm::dot(up, glm::normalize(toLight)), 0.0f);
            }
        };
        for (const Quasar::PointLight& light : lights.Points)
        {
            add(light.Position, light.Range, Quasar::SrgbToLinear(light.Color) * light.Intensity);
        }
        for (const Quasar::SpotLight& light : lights.Spots)
        {
            const float outer = std::cos(light.OuterAngle);
            const float inner = std::cos(light.InnerAngle);
            const float along = glm::dot(glm::normalize(position - light.Position), glm::normalize(light.Direction));
            const float cone = std::clamp((along - outer) / (inner - outer), 0.0f, 1.0f);
            add(light.Position, light.Range, Quasar::SrgbToLinear(light.Color) * light.Intensity * cone * cone);
        }
        return color;
    }

    Image LightGround(const Quasar::Camera& camera, const Quasar::SceneLights& lights)
    {
        const glm::mat4 toWorld = glm::inverse(camera.GetViewProjection());
        Image image(std::size_t{Size} * Size, glm::vec4(0.0f));
        for (std::uint32_t y = 0; y < Size; ++y)
        {
            for (std::uint32_t x = 0; x < Size; ++x)
            {
                const glm::vec2 ndc = ((glm::vec2(x, y) + 0.5f) / static_cast<float>(Size) * 2.0f) - 1.0f;
                const glm::vec4 near = toWorld * glm::vec4(ndc, -1.0f, 1.0f);
                const glm::vec4 far = toWorld * glm::vec4(ndc, 1.0f, 1.0f);
                const glm::vec3 start = glm::vec3(near) / near.w;
                const glm::vec3 end = glm::vec3(far) / far.w;
                const float along = start.y / (start.y - end.y);
                const glm::vec3 position = start + ((end - start) * along);
                if (along >= 0.0f && along <= 1.0f && std::abs(position.x) < GroundSize / 2.0f && std::abs(position.z) < GroundSize / 2.0f)
                {
                    image[(std::size_t{y} * Size) + x] = glm::vec4(LightGround(position, lights), 1.0f);
                }
            }
        }
        return image;
    }

    float GetBrightest(const Image& image)
    {
        float brightest = 0.0f;
        for (const glm::vec4& pixel : image)
        {
            brightest = std::max({brightest, pixel.x, pixel.y, pixel.z});
        }
        return brightest;
    }
}

TEST_CASE("Each pixel is lit by all the point and spot lights that reach it, from a perspective or an orthographic camera")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const Quasar::SceneLights lights = CreateLights();
    Quasar::Camera orthographic = CreatePerspective();
    orthographic.SetOrthographic({.Height = 12.0f, .Near = -5.0f, .Far = 40.0f});

    for (const Quasar::Camera& camera : {CreatePerspective(), orthographic})
    {
        const Image drawn = fixture.Render(camera, lights);
        const Image expected = LightGround(camera, lights);

        CHECK(GetBrightest(expected) > 0.05f);
        CHECK(GetLargestDifference(drawn, expected) < 0.01f);
    }
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The scenes of a frame each sort their own lights, into their own targets")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const Quasar::SceneLights lights = CreateLights();
    const Quasar::SceneLights left{.Directional = std::nullopt, .Points = {{.Position = {-3.0f, 0.5f, 0.0f}, .Intensity = 0.5f, .Range = 3.0f}}};
    const Quasar::Camera camera = CreatePerspective();
    const Image alone = fixture.Render(camera, lights);
    const Image leftAlone = fixture.Render(camera, left);
    const Quasar::Scope<Quasar::Framebuffer> first = fixture.CreateTarget();
    const Quasar::Scope<Quasar::Framebuffer> second = fixture.CreateTarget();
    REQUIRE(first != nullptr);
    REQUIRE(second != nullptr);

    fixture.Draw(camera, left, *first);
    fixture.Draw(camera, lights, *second);
    fixture.GetContext().EndFrame();

    CHECK(GetLargestDifference(Fixture::Read(*first), leftAlone) < 1e-3f);
    CHECK(GetLargestDifference(Fixture::Read(*second), alone) < 1e-3f);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}
