#include "helpers/LogHelpers.h"
#include "helpers/MathHelpers.h"
#include "helpers/NullWindow.h"

#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/BoundingBox.h>
#include <quasar/renderer/Camera.h>
#include <quasar/renderer/Renderer.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/lighting/IrradianceVolume.h>
#include <quasar/renderer/lighting/Lights.h>
#include <quasar/renderer/lighting/SphericalHarmonics.h>
#include <quasar/renderer/material/Material.h>
#include <quasar/renderer/material/PipelineLibrary.h>
#include <quasar/renderer/mesh/Mesh.h>
#include <quasar/renderer/mesh/Primitives.h>

#include <doctest/doctest.h>

#include <glad/gl.h>
#include <glm/common.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace
{
    constexpr std::uint32_t FaceSize = 8;

    class Fixture
    {
    public:
        Fixture() : m_Window(TestHelpers::CreateWindowWithContext())
        {
            REQUIRE(m_Window != nullptr);
            m_Radiance = GetContext().CreateFramebuffer({.Width = FaceSize, .Height = FaceSize, .Attachments = {Quasar::FramebufferFormat::Rgba16F}});
            m_Visibility = GetContext().CreateFramebuffer({.Width = FaceSize, .Height = FaceSize, .Attachments = {Quasar::FramebufferFormat::Red8}});
            REQUIRE(m_Radiance != nullptr);
            REQUIRE(m_Visibility != nullptr);
        }

        Quasar::GraphicsContext& GetContext() const { return *m_Window->GetGraphicsContext(); }

        void AddFace(Quasar::IrradianceVolume& volume, std::uint32_t probe, std::uint32_t face, glm::vec3 radiance, float front) const
        {
            m_Radiance->ClearColor(0, glm::vec4(radiance, 1.0f));
            m_Visibility->ClearColor(0, glm::vec4(front));
            const Quasar::Camera camera = Quasar::Camera::ForCubeFace(face, volume.GetProbePosition(probe), 0.1f, 10.0f);
            volume.AddFace(probe, face, *m_Radiance, *m_Visibility, camera.GetViewProjection());
        }

    private:
        Quasar::Scope<Quasar::Window> m_Window;
        Quasar::Scope<Quasar::Framebuffer> m_Radiance;
        Quasar::Scope<Quasar::Framebuffer> m_Visibility;
    };

    std::array<float, 28> ReadProbe(const Quasar::IrradianceVolume& volume, std::uint32_t probe)
    {
        const std::vector<glm::vec4> texels = volume.GetMap().Read();
        const glm::uvec3 resolution = volume.GetResolution();
        const std::size_t perBlock = std::size_t{resolution.x} * resolution.y * resolution.z;
        REQUIRE(texels.size() == perBlock * 7);
        std::array<float, 28> values{};
        for (std::size_t block = 0; block < 7; ++block)
        {
            const glm::vec4 texel = texels[(block * perBlock) + probe];
            for (std::size_t channel = 0; channel < 4; ++channel)
            {
                values.at((block * 4) + channel) = texel[static_cast<glm::length_t>(channel)];
            }
        }
        return values;
    }
}

TEST_CASE("An irradiance volume places its probes at the corners of its cells, and refuses an empty box or a wrong number of probes")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const Quasar::Scope<Quasar::IrradianceVolume> volume =
        Quasar::IrradianceVolume::Create(fixture.GetContext(), {.Min = {-2.0f, 0.0f, -2.0f}, .Max = {2.0f, 2.0f, 2.0f}}, {3, 2, 1});
    REQUIRE(volume != nullptr);
    CHECK(volume->GetProbeCount() == 6);
    CHECK_FALSE(volume->IsBaked());
    CHECK(volume->GetProbePosition(0) == glm::vec3(-2.0f, 0.0f, 0.0f));
    CHECK(volume->GetProbePosition(1) == glm::vec3(0.0f, 0.0f, 0.0f));
    CHECK(volume->GetProbePosition(5) == glm::vec3(2.0f, 2.0f, 0.0f));
    CHECK(volume->GetProbePosition(6) == glm::vec3(0.0f, 1.0f, 0.0f));
    CHECK(volume->GetCellSize() == glm::vec3(2.0f, 2.0f, 4.0f));
    CHECK(volume->GetMap().GetSpecification().Depth == 7);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));

    const TestHelpers::ScopedLog refused;
    const Quasar::BoundingBox box{.Min = glm::vec3(-1.0f), .Max = glm::vec3(1.0f)};
    CHECK(Quasar::IrradianceVolume::Create(fixture.GetContext(), box, {0, 1, 1}) == nullptr);
    CHECK(Quasar::IrradianceVolume::Create(fixture.GetContext(), box, {17, 16, 16}) == nullptr);
    CHECK(Quasar::IrradianceVolume::Create(fixture.GetContext(), {.Min = glm::vec3(1.0f), .Max = {2.0f, 2.0f, 1.0f}}, {2, 2, 2}) == nullptr);
    volume->AddFace(6, 0, *fixture.GetContext().CreateFramebuffer({.Width = 1, .Height = 1}),
                    *fixture.GetContext().CreateFramebuffer({.Width = 1, .Height = 1}), glm::mat4(1.0f));
    CHECK(TestHelpers::CountErrors() == 4);
}

TEST_CASE("Each probe keeps the diffuse light of the 6 faces around it, unless it sees mostly the back of the triangles")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const Quasar::Scope<Quasar::IrradianceVolume> volume =
        Quasar::IrradianceVolume::Create(fixture.GetContext(), {.Min = glm::vec3(-1.0f), .Max = glm::vec3(1.0f)}, {2, 1, 1});
    REQUIRE(volume != nullptr);

    volume->BeginCapture();
    for (std::uint32_t face = 0; face < 6; ++face)
    {
        fixture.AddFace(*volume, 0, face, face == 2 ? glm::vec3(1.0f, 0.5f, 0.25f) : glm::vec3(0.0f), 1.0f);
        fixture.AddFace(*volume, 1, face, glm::vec3(0.5f), face < 3 ? 0.0f : 1.0f);
    }
    volume->EndCapture();
    CHECK(volume->IsBaked());

    std::vector<glm::vec4> cube(std::size_t{6} * FaceSize * FaceSize, glm::vec4(0.0f));
    constexpr std::ptrdiff_t facePixels = std::ptrdiff_t{FaceSize} * FaceSize;
    std::fill(cube.begin() + (2 * facePixels), cube.begin() + (3 * facePixels), glm::vec4(1.0f, 0.5f, 0.25f, 1.0f));
    const std::array<glm::vec3, 9> expected = Quasar::SphericalHarmonics::FromCube(cube, FaceSize).GetDiffuseCoefficients();
    const std::array<float, 28> lit = ReadProbe(*volume, 0);
    for (std::size_t index = 0; index < 27; ++index)
    {
        CAPTURE(index);
        CHECK(TestHelpers::IsNear(lit.at(index), expected.at(index / 3)[static_cast<glm::length_t>(index % 3)], 2e-3f));
    }
    CHECK(lit[27] == 1.0f);
    CHECK(ReadProbe(*volume, 1) == std::array<float, 28>{});

    volume->BeginCapture();
    for (std::uint32_t face = 0; face < 6; ++face)
    {
        fixture.AddFace(*volume, 1, face, glm::vec3(0.5f), 1.0f);
    }
    volume->EndCapture();
    std::array<float, 28> black{};
    black[27] = 1.0f;
    CHECK(ReadProbe(*volume, 0) == black);
    const std::array<float, 28> uniform = ReadProbe(*volume, 1);
    CHECK(TestHelpers::IsNear(uniform[0], 0.5f, 2e-3f));
    CHECK(TestHelpers::IsNear(uniform[4], 0.0f, 2e-3f));
    CHECK(uniform[27] == 1.0f);
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A baked irradiance volume lights the surfaces up to half a cell outside its box, then fades into the environment")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    const Quasar::Scope<Quasar::Renderer> renderer = Quasar::Renderer::Create(context);
    Quasar::PipelineLibrary library(context);
    REQUIRE(library.AddDefaults());
    const Quasar::Scope<Quasar::Material> white = library.CreateMaterial(Quasar::PipelineLibrary::BlinnPhong);
    const Quasar::Scope<Quasar::Mesh> quad = Quasar::Mesh::Create(context, Quasar::Primitives::CreateQuad());
    const Quasar::Scope<Quasar::Framebuffer> target =
        context.CreateFramebuffer({.Width = 4, .Height = 4, .Attachments = {Quasar::FramebufferFormat::Rgba16F, Quasar::FramebufferFormat::Depth32F}});
    const Quasar::Scope<Quasar::IrradianceVolume> volume =
        Quasar::IrradianceVolume::Create(context, {.Min = glm::vec3(-4.0f), .Max = glm::vec3(4.0f)}, {3, 3, 3});
    REQUIRE(renderer != nullptr);
    REQUIRE(white != nullptr);
    REQUIRE(quad != nullptr);
    REQUIRE(target != nullptr);
    REQUIRE(volume != nullptr);
    Quasar::Camera camera;
    const auto render = [&](const glm::vec3& place)
    {
        camera.SetPosition(place + glm::vec3(0.0f, 0.0f, 3.0f));
        target->ClearColor(0, glm::vec4(0.0f));
        target->ClearDepthStencil();
        renderer->BeginScene(camera, target.get(),
                             {.Directional = Quasar::DirectionalLight{.Intensity = 0.0f, .Ambient = 0.0f}, .Probes = {.Irradiance = volume.get()}});
        renderer->Submit(*quad, *white, glm::translate(glm::mat4(1.0f), place));
        renderer->EndScene();
        glm::vec4 pixel(0.0f);
        target->Bind();
        glReadPixels(2, 2, 1, 1, GL_RGBA, GL_FLOAT, &pixel);
        target->Unbind();
        return glm::vec3(pixel);
    };

    CHECK(render(glm::vec3(0.0f)) == glm::vec3(0.0f));
    volume->BeginCapture();
    for (std::uint32_t probe = 0; probe < volume->GetProbeCount(); ++probe)
    {
        for (std::uint32_t face = 0; face < 6; ++face)
        {
            fixture.AddFace(*volume, probe, face, {0.5f, 0.25f, 0.0f}, 1.0f);
        }
    }
    volume->EndCapture();

    CHECK(TestHelpers::IsNear(render(glm::vec3(0.0f)), {0.5f, 0.25f, 0.0f}, 3e-3f));
    CHECK(TestHelpers::IsNear(render({5.5f, 0.0f, 0.0f}), {0.5f, 0.25f, 0.0f}, 3e-3f));
    const glm::vec3 fading = render({7.0f, 0.0f, 0.0f});
    CHECK(fading.x > 0.1f);
    CHECK(fading.x < 0.4f);
    CHECK(TestHelpers::IsNear(fading.y, fading.x * 0.5f, 3e-3f));
    CHECK(render({9.0f, 0.0f, 0.0f}) == glm::vec3(0.0f));
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}
