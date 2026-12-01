#include "helpers/LogHelpers.h"
#include "helpers/MathHelpers.h"
#include "helpers/NullWindow.h"
#include "helpers/RenderHelpers.h"

#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/BoundingBox.h>
#include <quasar/renderer/Camera.h>
#include <quasar/renderer/Renderer.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/lighting/Environment.h>
#include <quasar/renderer/lighting/IrradianceVolume.h>
#include <quasar/renderer/lighting/Lights.h>
#include <quasar/renderer/lighting/ReflectionProbes.h>
#include <quasar/renderer/material/Material.h>
#include <quasar/renderer/material/PipelineLibrary.h>
#include <quasar/renderer/mesh/Mesh.h>
#include <quasar/renderer/mesh/Primitives.h>

#include <doctest/doctest.h>

#include <glad/gl.h>
#include <glm/ext/matrix_transform.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace
{
    constexpr glm::vec3 Red{1.0f, 0.0f, 0.0f};
    constexpr glm::vec3 Blue{0.0f, 0.0f, 1.0f};
    constexpr std::size_t FacePixels = std::size_t{Quasar::ReflectionProbes::Size} * Quasar::ReflectionProbes::Size;

    class Fixture
    {
    public:
        Fixture() : m_Window(TestHelpers::CreateWindowWithContext())
        {
            REQUIRE(m_Window != nullptr);
            m_Face = GetContext().CreateFramebuffer(
                {.Width = Quasar::ReflectionProbes::Size, .Height = Quasar::ReflectionProbes::Size, .Attachments = {Quasar::FramebufferFormat::Rgba16F}});
            m_Probes = Quasar::ReflectionProbes::Create(GetContext());
            REQUIRE(m_Face != nullptr);
            REQUIRE(m_Probes != nullptr);
        }

        Quasar::GraphicsContext& GetContext() const { return *m_Window->GetGraphicsContext(); }
        Quasar::ReflectionProbes& GetProbes() const { return *m_Probes; }

        void Bake(std::uint32_t index, const Quasar::ReflectionProbe& probe) const
        {
            m_Probes->BeginCapture();
            for (std::uint32_t face = 0; face < 6; ++face)
            {
                m_Face->ClearColor(0, glm::vec4(face == 4 ? Red : Blue, 1.0f));
                m_Probes->AddFace(face, *m_Face, Quasar::Camera::ForCubeFace(face, probe.Position, 0.1f, 10.0f));
            }
            m_Probes->EndCapture(index, probe);
        }

    private:
        Quasar::Scope<Quasar::Window> m_Window;
        Quasar::Scope<Quasar::Framebuffer> m_Face;
        Quasar::Scope<Quasar::ReflectionProbes> m_Probes;
    };

    glm::vec3 ReadCenter(const std::vector<glm::vec4>& pixels, std::size_t size, std::size_t cube, std::size_t face)
    {
        return glm::vec3(pixels.at((((cube * 6) + face) * size * size) + ((size / 2) * size) + (size / 2)));
    }
}

TEST_CASE("A reflection probe keeps the faces around its point at its index, blurred more at each level")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    Quasar::ReflectionProbes& probes = fixture.GetProbes();
    CHECK(probes.GetProbes().empty());
    CHECK(probes.GetRoughLevel() == Quasar::Environment::MaxRoughLevel);
    CHECK(probes.GetMap().GetSpecification().Layers == Quasar::ReflectionProbes::MaxProbes);

    const Quasar::ReflectionProbe probe{.Position = {1.0f, 2.0f, 3.0f}, .Intensity = 0.5f};
    fixture.Bake(0, probe);
    REQUIRE(probes.GetProbes().size() == 1);
    CHECK(probes.GetProbes()[0].Position == probe.Position);
    CHECK(probes.GetProbes()[0].Intensity == 0.5f);

    const std::vector<glm::vec4> sharp = probes.GetMap().Read(0);
    REQUIRE(sharp.size() == FacePixels * 6 * Quasar::ReflectionProbes::MaxProbes);
    CHECK(TestHelpers::IsNear(ReadCenter(sharp, Quasar::ReflectionProbes::Size, 0, 4), Red, 1e-3f));
    CHECK(TestHelpers::IsNear(ReadCenter(sharp, Quasar::ReflectionProbes::Size, 0, 0), Blue, 1e-3f));
    CHECK(ReadCenter(sharp, Quasar::ReflectionProbes::Size, 1, 4) == glm::vec3(0.0f));
    const std::size_t roughSize = Quasar::ReflectionProbes::Size >> probes.GetRoughLevel();
    const glm::vec3 rough = ReadCenter(probes.GetMap().Read(probes.GetRoughLevel()), roughSize, 0, 4);
    CHECK(rough.x > 0.2f);
    CHECK(rough.x < 0.9f);
    CHECK(rough.z > 0.1f);

    fixture.Bake(1, {.Position = glm::vec3(0.0f)});
    CHECK(probes.GetProbes().size() == 2);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));

    const TestHelpers::ScopedLog refused;
    fixture.Bake(3, probe);
    probes.EndCapture(2, probe);
    probes.AddFace(6, *fixture.GetContext().CreateFramebuffer({.Width = 1, .Height = 1}), Quasar::Camera());
    CHECK(TestHelpers::CountErrors() == 3);
    CHECK(probes.GetProbes().size() == 2);
    probes.Clear();
    CHECK(probes.GetProbes().empty());
}

TEST_CASE("A smooth surface inside the box of a reflection probe reflects the probe, and the sky outside of it or where the probes darken it")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    const Quasar::Scope<Quasar::Renderer> renderer = Quasar::Renderer::Create(context);
    Quasar::PipelineLibrary library(context);
    REQUIRE(library.AddDefaults());
    const Quasar::Scope<Quasar::Material> mirror = library.CreateMaterial(Quasar::PipelineLibrary::Pbr);
    const Quasar::Scope<Quasar::Mesh> quad = Quasar::Mesh::Create(context, Quasar::Primitives::CreateQuad());
    const Quasar::Scope<Quasar::Framebuffer> target =
        context.CreateFramebuffer({.Width = 4, .Height = 4, .Attachments = {Quasar::FramebufferFormat::Rgba16F, Quasar::FramebufferFormat::Depth32F}});
    const Quasar::Scope<Quasar::Environment> sky = TestHelpers::CreateHorizonEnvironment(context, glm::vec3(1.0f), glm::vec3(1.0f));
    REQUIRE(renderer != nullptr);
    REQUIRE(mirror != nullptr);
    REQUIRE(quad != nullptr);
    REQUIRE(target != nullptr);
    mirror->SetFloat("Metallic", 1.0f);
    mirror->SetFloat("Roughness", 0.0f);
    fixture.Bake(0, {.Position = glm::vec3(0.0f), .Box = {.Min = glm::vec3(-2.0f), .Max = glm::vec3(2.0f)}, .BlendDistance = 0.5f});

    Quasar::Camera camera;
    const auto render = [&](const glm::vec3& place, const Quasar::SceneLightProbes& probes, Quasar::Environment* environment)
    {
        camera.SetPosition(place + glm::vec3(0.0f, 0.0f, 1.5f));
        target->ClearColor(0, glm::vec4(0.0f));
        target->ClearDepthStencil();
        renderer->BeginScene(
            camera, target.get(),
            {.Directional = Quasar::DirectionalLight{.Intensity = 0.0f, .Ambient = 0.0f}, .Environment = {.Map = environment}, .Probes = probes});
        renderer->Submit(*quad, *mirror, glm::translate(glm::mat4(1.0f), place));
        renderer->EndScene();
        glm::vec4 pixel(0.0f);
        target->Bind();
        glReadPixels(2, 2, 1, 1, GL_RGBA, GL_FLOAT, &pixel);
        target->Unbind();
        return glm::vec3(pixel);
    };

    const glm::vec3 inside = render(glm::vec3(0.0f), {.Reflections = &fixture.GetProbes()}, nullptr);
    CHECK(inside.x > 0.8f);
    CHECK(inside.z < 0.1f);
    CHECK(render({20.0f, 0.0f, 0.0f}, {.Reflections = &fixture.GetProbes()}, nullptr) == glm::vec3(0.0f));
    const glm::vec3 open = render({20.0f, 0.0f, 0.0f}, {.Reflections = &fixture.GetProbes()}, sky.get());
    CHECK(open.y > 0.8f);

    const Quasar::Scope<Quasar::IrradianceVolume> room =
        Quasar::IrradianceVolume::Create(context, {.Min = glm::vec3(16.0f, -4.0f, -4.0f), .Max = glm::vec3(24.0f, 4.0f, 4.0f)}, {3, 3, 3});
    const Quasar::Scope<Quasar::Framebuffer> dark = context.CreateFramebuffer({.Width = 4, .Height = 4, .Attachments = {Quasar::FramebufferFormat::Rgba16F}});
    const Quasar::Scope<Quasar::Framebuffer> front = context.CreateFramebuffer({.Width = 4, .Height = 4, .Attachments = {Quasar::FramebufferFormat::Red8}});
    REQUIRE(room != nullptr);
    REQUIRE(dark != nullptr);
    REQUIRE(front != nullptr);
    dark->ClearColor(0, glm::vec4(0.0f));
    front->ClearColor(0, glm::vec4(1.0f));
    room->BeginCapture();
    for (std::uint32_t probe = 0; probe < room->GetProbeCount(); ++probe)
    {
        for (std::uint32_t face = 0; face < 6; ++face)
        {
            room->AddFace(probe, face, *dark, *front, Quasar::Camera::ForCubeFace(face, room->GetProbePosition(probe), 0.1f, 10.0f).GetViewProjection());
        }
    }
    room->EndCapture();
    const glm::vec3 closed = render({20.0f, 0.0f, 0.0f}, {.Irradiance = room.get(), .Reflections = &fixture.GetProbes()}, sky.get());
    CHECK(closed.y < 0.05f);
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}
