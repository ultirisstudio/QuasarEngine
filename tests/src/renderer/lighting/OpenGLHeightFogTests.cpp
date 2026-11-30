#include "helpers/LogHelpers.h"
#include "helpers/NullWindow.h"
#include "helpers/RenderHelpers.h"

#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/Camera.h>
#include <quasar/renderer/Color.h>
#include <quasar/renderer/Renderer.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/lighting/Environment.h>
#include <quasar/renderer/lighting/Fog.h>
#include <quasar/renderer/lighting/FogHistory.h>
#include <quasar/renderer/lighting/Lights.h>
#include <quasar/renderer/material/Material.h>
#include <quasar/renderer/material/PipelineLibrary.h>
#include <quasar/renderer/mesh/Mesh.h>
#include <quasar/renderer/mesh/Primitives.h>

#include <doctest/doctest.h>

#include <glad/gl.h>
#include <glm/common.hpp>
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
#include <optional>
#include <string_view>
#include <vector>

namespace
{
    constexpr std::uint32_t Size = 32;
    constexpr float GroundSize = 40.0f;
    constexpr glm::vec3 GroundColor{0.2f, 0.5f, 0.1f};
    constexpr glm::vec3 FogColor{0.8f, 0.9f, 1.0f};
    constexpr float Ambient = 0.3f;
    constexpr glm::vec3 SunDirection{0.0f, -0.4f, 1.0f};
    constexpr int Steps = 4000;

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
            m_Framebuffer = GetContext().CreateFramebuffer(
                {.Width = Size, .Height = Size, .Attachments = {Quasar::FramebufferFormat::Rgba16F, Quasar::FramebufferFormat::Depth24Stencil8}});
            REQUIRE(m_Renderer != nullptr);
            REQUIRE(m_Quad != nullptr);
            REQUIRE(m_Framebuffer != nullptr);
        }

        Quasar::GraphicsContext& GetContext() const { return *m_Window->GetGraphicsContext(); }

        Quasar::Scope<Quasar::Material> CreateMaterial(std::string_view pipeline) const
        {
            Quasar::Scope<Quasar::Material> material = m_Library->CreateMaterial(pipeline);
            REQUIRE(material != nullptr);
            return material;
        }

        Image Render(Quasar::Material& material, const Quasar::Camera& camera, const Quasar::SceneLights& lights) const
        {
            return Render(material, camera, lights,
                          glm::scale(glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f)), glm::vec3(GroundSize)));
        }

        Image Render(Quasar::Material& material, const Quasar::Camera& camera, const Quasar::SceneLights& lights, const glm::mat4& surface) const
        {
            m_Framebuffer->ClearColor(0, glm::vec4(0.0f));
            m_Framebuffer->ClearDepthStencil();
            m_Renderer->BeginScene(camera, m_Framebuffer.get(), lights);
            m_Renderer->Submit(*m_Quad, material, surface);
            m_Renderer->EndScene();
            GetContext().EndFrame();

            Image pixels(std::size_t{Size} * Size);
            m_Framebuffer->Bind();
            glReadPixels(0, 0, Size, Size, GL_RGBA, GL_FLOAT, pixels.data());
            m_Framebuffer->Unbind();
            return pixels;
        }

    private:
        Quasar::Scope<Quasar::Window> m_Window;
        Quasar::Scope<Quasar::PipelineLibrary> m_Library;
        Quasar::Scope<Quasar::Renderer> m_Renderer;
        Quasar::Scope<Quasar::Mesh> m_Quad;
        Quasar::Scope<Quasar::Framebuffer> m_Framebuffer;
    };

    Quasar::Scope<Quasar::Material> CreateGround(const Fixture& fixture)
    {
        Quasar::Scope<Quasar::Material> material = fixture.CreateMaterial(Quasar::PipelineLibrary::Unlit);
        material->SetVec4("Color", glm::vec4(GroundColor, 1.0f));
        return material;
    }

    Quasar::SceneLights CreateLights(const std::optional<Quasar::HeightFog>& fog)
    {
        return {.Directional = Quasar::DirectionalLight{.Direction = SunDirection, .Ambient = Ambient}, .Fog = fog};
    }

    Quasar::HeightFog CreateFog()
    {
        return {.Color = FogColor, .Density = 0.3f, .Height = 1.0f, .Falloff = 0.5f, .MaxOpacity = 1.0f, .SunScattering = 0.5f};
    }

    Quasar::Camera CreatePerspective()
    {
        Quasar::Camera camera;
        camera.SetPerspective({.VerticalFov = glm::radians(70.0f), .Near = 0.1f, .Far = 100.0f});
        camera.SetPosition({0.0f, 3.0f, 6.0f});
        camera.LookAt({0.0f, 0.0f, -4.0f}, {0.0f, 1.0f, 0.0f});
        return camera;
    }

    Quasar::Camera CreateOrthographic()
    {
        Quasar::Camera camera = CreatePerspective();
        camera.SetOrthographic({.Height = 12.0f, .Near = -5.0f, .Far = 40.0f});
        return camera;
    }

    glm::vec3 GetFogColor(const Quasar::HeightFog& fog, glm::vec3 direction)
    {
        const float cosine = glm::dot(direction, -glm::normalize(SunDirection));
        const float spread = 1.0f + (fog.Anisotropy * fog.Anisotropy) - (2.0f * fog.Anisotropy * cosine);
        const float phase = (1.0f - (fog.Anisotropy * fog.Anisotropy)) / (spread * std::sqrt(spread));
        return Quasar::SrgbToLinear(fog.Color) * (Ambient + (fog.SunScattering * phase));
    }

    float CrossFog(const Quasar::HeightFog& fog, glm::vec3 start, glm::vec3 end)
    {
        float depth = 0.0f;
        for (int step = 0; step < Steps; ++step)
        {
            const glm::vec3 point = glm::mix(start, end, (static_cast<float>(step) + 0.5f) / static_cast<float>(Steps));
            depth += fog.Density * std::exp(-fog.Falloff * (point.y - fog.Height));
        }
        return depth * glm::length(end - start) / static_cast<float>(Steps);
    }

    Image FogGround(const Quasar::Camera& camera, const std::optional<Quasar::HeightFog>& fog)
    {
        const glm::mat4 toWorld = glm::inverse(camera.GetViewProjection());
        const glm::vec3 forward = glm::normalize(glm::vec3(glm::inverse(camera.GetView()) * glm::vec4(0.0f, 0.0f, -1.0f, 0.0f)));
        const glm::vec3 color = Quasar::SrgbToLinear(GroundColor);
        Image image(std::size_t{Size} * Size, glm::vec4(0.0f));
        for (std::uint32_t y = 0; y < Size; ++y)
        {
            for (std::uint32_t x = 0; x < Size; ++x)
            {
                const glm::vec2 ndc = ((glm::vec2(x, y) + 0.5f) / static_cast<float>(Size) * 2.0f) - 1.0f;
                const glm::vec4 near = toWorld * glm::vec4(ndc, 0.0f, 1.0f);
                const glm::vec4 far = toWorld * glm::vec4(ndc, 1.0f, 1.0f);
                const glm::vec3 first = glm::vec3(near) / near.w;
                const glm::vec3 last = glm::vec3(far) / far.w;
                const float along = first.y / (first.y - last.y);
                const glm::vec3 position = first + ((last - first) * along);
                if (along < 0.0f || along > 1.0f || std::abs(position.x) >= GroundSize / 2.0f || std::abs(position.z) >= GroundSize / 2.0f)
                {
                    continue;
                }
                glm::vec3 fogged = color;
                if (fog)
                {
                    glm::vec3 start = camera.GetPosition();
                    if (camera.GetProjectionType() == Quasar::ProjectionType::Orthographic)
                    {
                        start = position - (forward * std::max(glm::dot(position - camera.GetPosition(), forward), 0.0f));
                    }
                    const glm::vec3 offset = position - start;
                    const float opacity = std::min(1.0f - std::exp(-CrossFog(*fog, start, position)), fog->MaxOpacity);
                    const glm::vec3 direction = glm::length(offset) > 0.0f ? glm::normalize(offset) : forward;
                    fogged = glm::mix(color, GetFogColor(*fog, direction), opacity);
                }
                image[(std::size_t{y} * Size) + x] = glm::vec4(fogged, 1.0f);
            }
        }
        return image;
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
}

TEST_CASE("Each pixel is hidden by the fog that the view crosses to reach it, from a perspective or an orthographic camera")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const Quasar::Scope<Quasar::Material> ground = CreateGround(fixture);
    const Quasar::HeightFog fog = CreateFog();

    for (const Quasar::Camera& camera : {CreatePerspective(), CreateOrthographic()})
    {
        const Image drawn = fixture.Render(*ground, camera, CreateLights(fog));

        CHECK(GetLargestDifference(drawn, FogGround(camera, std::nullopt)) > 0.2f);
        CHECK(GetLargestDifference(drawn, FogGround(camera, fog)) < 2e-3f);
    }
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("Without a fog or its density, the surfaces keep their colors, and the most opacity limits how much the fog hides")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const Quasar::Scope<Quasar::Material> ground = CreateGround(fixture);
    const Quasar::Camera camera = CreatePerspective();
    const Image clear = FogGround(camera, std::nullopt);
    Quasar::HeightFog fog = CreateFog();

    CHECK(GetLargestDifference(fixture.Render(*ground, camera, CreateLights(std::nullopt)), clear) < 1e-3f);
    fog.Density = 0.0f;
    CHECK(GetLargestDifference(fixture.Render(*ground, camera, CreateLights(fog)), clear) < 1e-3f);

    fog = {.Color = FogColor, .Density = 50.0f, .Falloff = 0.0f, .MaxOpacity = 0.25f, .SunScattering = 0.0f};
    const glm::vec4 expected(glm::mix(Quasar::SrgbToLinear(GroundColor), Quasar::SrgbToLinear(FogColor) * Ambient, 0.25f), 1.0f);
    const Image capped = fixture.Render(*ground, camera, CreateLights(fog));
    for (std::size_t index = 0; index < capped.size(); ++index)
    {
        if (clear[index].w > 0.0f)
        {
            CHECK(glm::all(glm::lessThan(glm::abs(capped[index] - expected), glm::vec4(2e-3f))));
        }
    }
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("Every pipeline of the engine hides its surfaces in the fog")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const Quasar::Camera camera = CreatePerspective();
    const Image clear = FogGround(camera, std::nullopt);
    const Quasar::HeightFog fog{.Color = FogColor, .Density = 1000.0f, .Falloff = 0.0f, .SunScattering = 0.0f};
    const glm::vec4 expected(Quasar::SrgbToLinear(FogColor) * Ambient, 1.0f);

    for (const std::string_view pipeline :
         {Quasar::PipelineLibrary::Unlit, Quasar::PipelineLibrary::BlinnPhong, Quasar::PipelineLibrary::Pbr, Quasar::PipelineLibrary::PbrDoubleSided})
    {
        CAPTURE(pipeline);
        const Quasar::Scope<Quasar::Material> material = fixture.CreateMaterial(pipeline);
        const Image drawn = fixture.Render(*material, camera, CreateLights(fog));
        for (std::size_t index = 0; index < drawn.size(); ++index)
        {
            if (clear[index].w > 0.0f)
            {
                CHECK(glm::all(glm::lessThan(glm::abs(drawn[index] - expected), glm::vec4(2e-3f))));
            }
        }
    }
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("With an environment, the fog takes the colors of the blurred sky in each direction, above and below the horizon")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const Quasar::Scope<Quasar::Material> wall = CreateGround(fixture);
    constexpr glm::vec3 sky{0.1f, 0.2f, 1.0f};
    constexpr glm::vec3 ground{0.3f, 0.6f, 0.1f};
    const Quasar::Scope<Quasar::Environment> environment = TestHelpers::CreateHorizonEnvironment(fixture.GetContext(), sky, ground);
    Quasar::Camera camera;
    camera.SetPerspective({.VerticalFov = glm::radians(90.0f), .Near = 0.1f, .Far = 100.0f});
    const glm::mat4 facing = glm::scale(glm::translate(glm::mat4(1.0f), {0.0f, 0.0f, -50.0f}), glm::vec3(400.0f));
    const Quasar::HeightFog fog{.Color = glm::vec3(1.0f), .Density = 1000.0f, .Falloff = 0.0f, .SunScattering = 0.0f};

    for (const float volume : {0.0f, 20.0f})
    {
        CAPTURE(volume);
        Quasar::HeightFog volumetric = fog;
        volumetric.VolumeDistance = volume;
        const Image image = fixture.Render(
            *wall, camera, {.Directional = std::nullopt, .Environment = {.Map = environment.get(), .Intensity = 2.0f}, .Fog = volumetric}, facing);
        const auto row = [&image](std::uint32_t y) { return glm::vec3(image[(std::size_t{y} * Size) + (Size / 2)]); };
        const glm::vec3 top = row(Size - 1);
        const glm::vec3 bottom = row(0);
        CHECK(top.z > top.y * 1.5f);
        CHECK(bottom.y > bottom.z);
        CHECK(top.z > 1.0f);
        for (std::uint32_t y = 1; y < Size; ++y)
        {
            CAPTURE(y);
            CHECK(row(y).z >= row(y - 1).z - 1e-3f);
            CHECK(row(y).y <= row(y - 1).y + 1e-3f);
        }
        CHECK(glm::all(glm::lessThan(glm::abs(row(Size / 2) - row((Size / 2) - 1)), glm::vec3(0.1f))));
    }
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("Up to its volume distance, the fog is computed in cells, which give nearly the exact fog of the same density")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const Quasar::Scope<Quasar::Material> ground = CreateGround(fixture);

    for (const float distance : {50.0f, 8.0f})
    {
        CAPTURE(distance);
        Quasar::HeightFog fog = CreateFog();
        fog.VolumeDistance = distance;
        const Quasar::Camera perspective = CreatePerspective();
        CHECK(GetLargestDifference(fixture.Render(*ground, perspective, CreateLights(fog)), FogGround(perspective, fog)) < 0.01f);
        const Quasar::Camera orthographic = CreateOrthographic();
        CHECK(GetLargestDifference(fixture.Render(*ground, orthographic, CreateLights(fog)), FogGround(orthographic, fog)) < 0.025f);
    }
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("In the volume of fog, the point and spot lights light the fog around them")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const Quasar::Scope<Quasar::Material> ground = fixture.CreateMaterial(Quasar::PipelineLibrary::Unlit);
    ground->SetVec4("Color", glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
    const Quasar::Camera camera = CreatePerspective();
    Quasar::SceneLights lights{.Directional = std::nullopt,
                               .Points = {{.Position = {0.0f, 1.0f, 0.0f}, .Intensity = 2.0f, .Range = 4.0f}},
                               .Fog = Quasar::HeightFog{.Density = 0.3f, .Falloff = 0.0f}};
    const glm::vec4 clip = camera.GetViewProjection() * glm::vec4(lights.Points[0].Position, 1.0f);
    const glm::uvec2 light = glm::uvec2(((glm::vec2(clip) / clip.w * 0.5f) + 0.5f) * static_cast<float>(Size));
    const auto brightness = [](const Image& image, glm::uvec2 pixel) { return image[(std::size_t{pixel.y} * Size) + pixel.x].x; };

    const Image flat = fixture.Render(*ground, camera, lights);
    CHECK(brightness(flat, light) < 1e-3f);

    lights.Fog->VolumeDistance = 30.0f;
    const Image lit = fixture.Render(*ground, camera, lights);
    CHECK(brightness(lit, light) > 0.05f);
    CHECK(brightness(lit, light) > 4.0f * brightness(lit, {1, Size - 2}));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("With a history, the volume of fog blends each frame with the previous ones, seen from where the camera was")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const Quasar::Scope<Quasar::Material> ground = CreateGround(fixture);
    const Quasar::Scope<Quasar::FogHistory> history = Quasar::FogHistory::Create(fixture.GetContext());
    REQUIRE(history != nullptr);
    CHECK_FALSE(history->IsValid());
    Quasar::HeightFog fog = CreateFog();
    fog.VolumeDistance = 50.0f;
    Quasar::SceneLights lights = CreateLights(fog);
    lights.FogHistory = history.get();
    Quasar::Camera camera = CreatePerspective();

    for (int frame = 0; frame < 40; ++frame)
    {
        fixture.Render(*ground, camera, lights);
    }
    CHECK(history->IsValid());
    const Image still = fixture.Render(*ground, camera, lights);
    CHECK(GetLargestDifference(still, FogGround(camera, fog)) < 0.035f);
    CHECK(GetLargestDifference(fixture.Render(*ground, camera, lights), still) < 0.005f);

    camera.LookAt({0.5f, 0.0f, -4.5f}, {0.0f, 1.0f, 0.0f});
    CHECK(GetLargestDifference(fixture.Render(*ground, camera, lights), FogGround(camera, fog)) < 0.035f);

    history->Reset();
    CHECK_FALSE(history->IsValid());
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}
