#include "helpers/ImageFiles.h"
#include "helpers/LogHelpers.h"
#include "helpers/NullWindow.h"
#include "helpers/RenderHelpers.h"
#include "helpers/TemporaryFiles.h"

#include <quasar/asset/AssetManager.h>
#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/io/EngineResources.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/Camera.h>
#include <quasar/renderer/Renderer.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Pipeline.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/lighting/Environment.h>
#include <quasar/renderer/material/Material.h>
#include <quasar/renderer/material/PipelineLibrary.h>
#include <quasar/renderer/mesh/Mesh.h>
#include <quasar/renderer/mesh/Primitives.h>

#include <doctest/doctest.h>

#include <glad/gl.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/mat4x4.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

using Quasar::PipelineLibrary;
using Quasar::UniformType;
using TestHelpers::Color;
using TestHelpers::CountErrors;
using TestHelpers::IsNear;

namespace
{
    constexpr float Sin60 = std::numbers::sqrt3_v<float> / 2.0f;

    class Fixture
    {
    public:
        Fixture() : m_Window(TestHelpers::CreateWindowWithContext())
        {
            REQUIRE(m_Window != nullptr);
            m_Library = Quasar::CreateScope<PipelineLibrary>(GetContext());
            m_Framebuffer = GetContext().CreateFramebuffer({.Width = 8, .Height = 8});
            m_Renderer = Quasar::Renderer::Create(GetContext());
            m_Quad = Quasar::Mesh::Create(GetContext(), Quasar::Primitives::CreateQuad());
            REQUIRE(m_Framebuffer != nullptr);
            REQUIRE(m_Renderer != nullptr);
            REQUIRE(m_Quad != nullptr);
            SetCamera({0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f});
        }

        Quasar::GraphicsContext& GetContext() const { return *m_Window->GetGraphicsContext(); }
        PipelineLibrary& GetLibrary() const { return *m_Library; }

        void SetCamera(const glm::vec3& position, const glm::vec3& target, const glm::vec3& up = {0.0f, 1.0f, 0.0f})
        {
            m_Camera.SetPerspective({.VerticalFov = glm::radians(90.0f), .Near = 0.1f, .Far = 10.0f});
            m_Camera.SetPosition(position);
            m_Camera.LookAt(target, up);
        }

        Color Draw(Quasar::Material& material, const Quasar::SceneLights& lights = {}, const glm::mat4& transform = glm::mat4(1.0f)) const
        {
            m_Framebuffer->ClearColor(0, {0.0f, 0.0f, 0.0f, 1.0f});
            m_Framebuffer->ClearDepthStencil();
            m_Renderer->BeginScene(m_Camera, m_Framebuffer.get(), lights);
            m_Renderer->Submit(*m_Quad, material, transform);
            m_Renderer->EndScene();

            std::array<std::uint8_t, 4> pixel{};
            m_Framebuffer->Bind();
            glReadPixels(4, 3, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
            m_Framebuffer->Unbind();
            return {pixel[0], pixel[1], pixel[2], pixel[3]};
        }

        std::array<float, 2> DrawDepth(Quasar::Pipeline& pipeline, Quasar::Material& material) const
        {
            const Quasar::Scope<Quasar::Framebuffer> depth =
                GetContext().CreateFramebuffer({.Width = 8, .Height = 8, .Attachments = {Quasar::FramebufferFormat::Depth32F}});
            REQUIRE(depth != nullptr);
            depth->ClearDepthStencil();
            m_Renderer->BeginScene(m_Camera, depth.get(), Quasar::SceneLights{.Directional = std::nullopt});
            const std::optional<Quasar::PlacedObject> object = m_Renderer->PlaceObject(glm::mat4(1.0f));
            REQUIRE(object.has_value());
            m_Renderer->Submit(*m_Quad, pipeline, material, *object);
            m_Renderer->EndScene();
            GetContext().EndFrame();

            std::array<float, 2> depths{};
            depth->Bind();
            glReadPixels(3, 3, 2, 1, GL_DEPTH_COMPONENT, GL_FLOAT, depths.data());
            depth->Unbind();
            return depths;
        }

    private:
        Quasar::Scope<Quasar::Window> m_Window;
        Quasar::Scope<PipelineLibrary> m_Library;
        Quasar::Scope<Quasar::Framebuffer> m_Framebuffer;
        Quasar::Scope<Quasar::Renderer> m_Renderer;
        Quasar::Scope<Quasar::Mesh> m_Quad;
        Quasar::Camera m_Camera;
    };

    Color Gray(int value)
    {
        return {value, value, value, 255};
    }

    Quasar::ShaderSpecification ReadShader(std::string_view name)
    {
        const std::optional<Quasar::ShaderSpecification> shader =
            Quasar::ShaderSpecification::FromFile(Quasar::GetEngineResourcesDirectory() / "shaders" / (std::string(name) + ".glsl"));
        REQUIRE(shader.has_value());
        return *shader;
    }

    Quasar::Scope<Quasar::Material> CreateLit(const PipelineLibrary& library)
    {
        Quasar::Scope<Quasar::Material> material = library.CreateMaterial(PipelineLibrary::BlinnPhong);
        REQUIRE(material != nullptr);
        material->SetFloat("Specular", 0.0f);
        return material;
    }

    Quasar::Scope<Quasar::Material> CreatePbr(const PipelineLibrary& library, float roughness = 1.0f, float metallic = 0.0f)
    {
        Quasar::Scope<Quasar::Material> material = library.CreateMaterial(PipelineLibrary::Pbr);
        REQUIRE(material != nullptr);
        material->SetFloat("Roughness", roughness);
        material->SetFloat("Metallic", metallic);
        return material;
    }

    Quasar::Scope<Quasar::Texture2D> CreatePixel(Quasar::GraphicsContext& context, std::array<std::uint8_t, 4> pixel)
    {
        Quasar::Scope<Quasar::Texture2D> texture =
            context.CreateTexture2D({.Format = Quasar::TextureFormat::Rgba8, .Mipmaps = false}, std::as_bytes(std::span(pixel)));
        REQUIRE(texture != nullptr);
        return texture;
    }

    Quasar::SceneLights Sun(const Quasar::DirectionalLight& light)
    {
        return {.Directional = light};
    }

    Quasar::SceneLights Light(const glm::vec3& direction, float ambient = 0.0f)
    {
        return Sun({.Direction = direction, .Ambient = ambient});
    }
}

TEST_CASE("The default pipelines of a library are Unlit, BlinnPhong, PBR and PBRDoubleSided, and are added once")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    PipelineLibrary& library = fixture.GetLibrary();
    CHECK(library.Get(PipelineLibrary::Unlit) == nullptr);

    CHECK(library.AddDefaults());

    for (const std::string_view name : {PipelineLibrary::Unlit, PipelineLibrary::BlinnPhong, PipelineLibrary::Pbr})
    {
        const Quasar::Pipeline* pipeline = library.Get(name);
        REQUIRE(pipeline != nullptr);
        CHECK(pipeline->GetSpecification().Shader != nullptr);
        CHECK(pipeline->GetSpecification().Culling == Quasar::CullMode::Back);
    }
    REQUIRE(library.Get(PipelineLibrary::PbrDoubleSided) != nullptr);
    CHECK(library.Get(PipelineLibrary::PbrDoubleSided)->GetSpecification().Culling == Quasar::CullMode::None);
    CHECK(library.Get(PipelineLibrary::Unlit) != library.Get(PipelineLibrary::BlinnPhong));
    CHECK(library.Get(PipelineLibrary::BlinnPhong) != library.Get(PipelineLibrary::Pbr));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));

    const Quasar::Pipeline* unlit = library.Get(PipelineLibrary::Unlit);
    CHECK_FALSE(library.AddDefaults());
    CHECK(CountErrors("already has one") == 4);
    CHECK(library.Get(PipelineLibrary::Unlit) == unlit);
}

TEST_CASE("The materials of the default pipelines start white, with a highlight for BlinnPhong")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());

    const Quasar::Scope<Quasar::Material> unlit = fixture.GetLibrary().CreateMaterial(PipelineLibrary::Unlit);
    REQUIRE(unlit != nullptr);
    CHECK(unlit->GetSpecification().Pipeline == fixture.GetLibrary().Get(PipelineLibrary::Unlit));
    CHECK(IsNear(fixture.Draw(*unlit), Gray(255)));

    const Quasar::Scope<Quasar::Material> lit = fixture.GetLibrary().CreateMaterial(PipelineLibrary::BlinnPhong);
    REQUIRE(lit != nullptr);
    CHECK(IsNear(fixture.Draw(*lit, Light({0.0f, 0.0f, 1.0f}, 1.0f)), Gray(255)));

    lit->SetVec4("Color", {0.0f, 0.0f, 0.0f, 1.0f});
    const Color highlight = fixture.Draw(*lit, Light({0.0f, 0.0f, -1.0f}));
    CHECK(highlight[0] > 100);
    CHECK(highlight[0] < 125);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A pipeline of a library has the state of its definition with the shader of the library")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;

    Quasar::Pipeline* pipeline = fixture.GetLibrary().Add("Two sided", {.Shader = ReadShader("Unlit"),
                                                                        .State = {.Culling = Quasar::CullMode::None},
                                                                        .UniformBinding = 4,
                                                                        .Uniforms = {{"Color", UniformType::Vec4}},
                                                                        .Textures = {{.Name = "Texture", .Slot = 0}}});

    REQUIRE(pipeline != nullptr);
    CHECK(fixture.GetLibrary().Get("Two sided") == pipeline);
    CHECK(pipeline->GetSpecification().Shader != nullptr);
    CHECK(pipeline->GetSpecification().Culling == Quasar::CullMode::None);

    const Quasar::Scope<Quasar::Material> material = fixture.GetLibrary().CreateMaterial("Two sided");
    REQUIRE(material != nullptr);
    CHECK(material->GetSpecification().Pipeline == pipeline);
    CHECK(material->GetSpecification().UniformBinding == 4);
    CHECK(material->GetSpecification().Uniforms.GetMembers().size() == 1);
    CHECK(material->GetSpecification().Textures.size() == 1);
    CHECK(IsNear(fixture.Draw(*material), {0, 0, 0, 0}));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A library refuses a pipeline without a name, with a name already used or whose shaders cannot be created")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    PipelineLibrary& library = fixture.GetLibrary();
    Quasar::Pipeline* first = library.Add("Unlit copy", {.Shader = ReadShader("Unlit")});
    REQUIRE(first != nullptr);

    CHECK(library.Add("", {.Shader = ReadShader("Unlit")}) == nullptr);
    CHECK(CountErrors("without a name") == 1);
    CHECK(library.Add("Unlit copy", {.Shader = ReadShader("BlinnPhong")}) == nullptr);
    CHECK(CountErrors("already has one") == 1);
    CHECK(library.Get("Unlit copy") == first);

    const std::optional<Quasar::ShaderSpecification> broken = Quasar::ShaderSpecification::Parse(
        "Broken", "#type vertex\n#version 450 core\nvoid main() { broken }\n#type fragment\n#version 450 core\nvoid main() {}\n");
    REQUIRE(broken.has_value());
    CHECK(library.Add("Broken", {.Shader = *broken}) == nullptr);
    CHECK(CountErrors("its shader cannot be created") == 1);
    CHECK(library.Get("Broken") == nullptr);

    CHECK(library.Add("Broken depth", {.Shader = ReadShader("PBR"), .CutoutDepthShader = broken}) == nullptr);
    CHECK(CountErrors("its cut out depth cannot be created") == 1);
    CHECK(library.Get("Broken depth") == nullptr);
}

TEST_CASE("The PBR pipelines draw the depth of their cut out materials without the pixels below the alpha cutoff")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    PipelineLibrary& library = fixture.GetLibrary();
    REQUIRE(library.AddDefaults());
    for (const std::string_view name : {PipelineLibrary::Unlit, PipelineLibrary::BlinnPhong})
    {
        CAPTURE(name);
        CHECK(library.GetCutoutDepth(*library.Get(name), Quasar::CullMode::None) == nullptr);
    }
    for (const std::string_view name : {PipelineLibrary::Pbr, PipelineLibrary::PbrDoubleSided})
    {
        CAPTURE(name);
        for (const Quasar::CullMode culling : {Quasar::CullMode::None, Quasar::CullMode::Back, Quasar::CullMode::Front})
        {
            const Quasar::Pipeline* depth = library.GetCutoutDepth(*library.Get(name), culling);
            REQUIRE(depth != nullptr);
            CHECK(depth->GetSpecification().Culling == culling);
        }
    }
    const Quasar::Scope<Quasar::Pipeline> outside =
        fixture.GetContext().CreatePipeline({.Shader = library.Get(PipelineLibrary::Pbr)->GetSpecification().Shader});
    REQUIRE(outside != nullptr);
    CHECK(library.GetCutoutDepth(*outside, Quasar::CullMode::None) == nullptr);

    Quasar::Pipeline& depth = *library.GetCutoutDepth(*library.Get(PipelineLibrary::Pbr), Quasar::CullMode::Back);
    const Quasar::Scope<Quasar::Material> material = CreatePbr(library);
    constexpr std::array<std::uint8_t, 8> pixels{255, 255, 255, 0, 255, 255, 255, 255};
    const Quasar::Scope<Quasar::Texture2D> texture = fixture.GetContext().CreateTexture2D(
        {.Width = 2, .Height = 1, .Format = Quasar::TextureFormat::Rgba8, .Filter = Quasar::TextureFilter::Nearest, .Mipmaps = false},
        std::as_bytes(std::span(pixels)));
    REQUIRE(texture != nullptr);
    material->SetTexture("Texture", texture.get());

    const auto isDrawn = [](float value) { return value < 1.0f; };
    std::array<float, 2> depths = fixture.DrawDepth(depth, *material);
    CHECK(isDrawn(depths[0]));
    CHECK(isDrawn(depths[1]));

    material->SetFloat("AlphaCutoff", 0.5f);
    depths = fixture.DrawDepth(depth, *material);
    CHECK_FALSE(isDrawn(depths[0]));
    CHECK(isDrawn(depths[1]));

    material->SetVec2("TilingOffset", {0.5f, 0.0f});
    depths = fixture.DrawDepth(depth, *material);
    CHECK(isDrawn(depths[0]));
    CHECK_FALSE(isDrawn(depths[1]));

    material->SetVec4("Color", {1.0f, 1.0f, 1.0f, 0.4f});
    depths = fixture.DrawDepth(depth, *material);
    CHECK_FALSE(isDrawn(depths[0]));
    CHECK_FALSE(isDrawn(depths[1]));
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A library cannot create a material of a pipeline it does not have")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;

    CHECK(fixture.GetLibrary().CreateMaterial("Missing") == nullptr);
    CHECK(CountErrors("has none of this name") == 1);
}

TEST_CASE("The BlinnPhong pipeline lights a surface by the angle of the light, plus its ambient part")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const Quasar::Scope<Quasar::Material> lit = CreateLit(fixture.GetLibrary());

    CHECK(IsNear(fixture.Draw(*lit, Light({0.0f, 0.0f, -1.0f})), Gray(255)));
    CHECK(IsNear(fixture.Draw(*lit, Light({0.0f, 0.0f, -4.0f})), Gray(255)));
    CHECK(IsNear(fixture.Draw(*lit, Light({0.0f, -Sin60, -0.5f})), Gray(128)));
    CHECK(IsNear(fixture.Draw(*lit, Light({0.0f, 0.0f, 1.0f})), Gray(0)));
    CHECK(IsNear(fixture.Draw(*lit, Light({0.0f, 0.0f, 1.0f}, 0.25f)), Gray(64)));
    CHECK(IsNear(fixture.Draw(*lit, Light({0.0f, -Sin60, -0.5f}, 0.25f)), Gray(191)));

    lit->SetVec4("Color", {0.0f, 0.0f, 0.0f, 1.0f});
    lit->SetFloat("Specular", 1.0f);
    lit->SetFloat("Shininess", 1.0f);
    CHECK(fixture.Draw(*lit, Light({0.0f, -0.6f, -0.8f}))[0] > 200);
    CHECK(IsNear(fixture.Draw(*lit, Light({0.0f, 0.6f, 0.8f})), Gray(0)));
}

TEST_CASE("The BlinnPhong pipeline uses the color and the intensity of the light, and the color of the material, both converted to linear")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const Quasar::Scope<Quasar::Material> lit = CreateLit(fixture.GetLibrary());

    CHECK(
        IsNear(fixture.Draw(*lit, Sun({.Direction = {0.0f, 0.0f, -1.0f}, .Color = {1.0f, 0.0f, 0.0f}, .Intensity = 0.5f, .Ambient = 0.0f})), {128, 0, 0, 255}));

    lit->SetVec4("Color", {0.0f, 1.0f, 0.5f, 0.5f});
    CHECK(IsNear(fixture.Draw(*lit, Light({0.0f, 0.0f, -1.0f})), {0, 255, 55, 128}));

    lit->SetVec4("Color", glm::vec4(1.0f));
    CHECK(IsNear(fixture.Draw(*lit, Sun({.Direction = {0.0f, 0.0f, -1.0f}, .Color = glm::vec3(0.5f), .Ambient = 0.0f})), Gray(55)));
}

TEST_CASE("The BlinnPhong pipeline turns the normals with the mesh, and a zero light direction goes down")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const Quasar::Scope<Quasar::Material> lit = CreateLit(fixture.GetLibrary());

    const glm::mat4 facingBack = glm::rotate(glm::mat4(1.0f), glm::radians(180.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    fixture.SetCamera({0.0f, 0.0f, -1.0f}, {0.0f, 0.0f, 0.0f});
    CHECK(IsNear(fixture.Draw(*lit, Light({0.0f, 0.0f, 1.0f}), facingBack), Gray(255)));
    CHECK(IsNear(fixture.Draw(*lit, Light({0.0f, 0.0f, -1.0f}), facingBack), Gray(0)));

    const glm::mat4 stretched = glm::rotate(glm::scale(glm::mat4(1.0f), glm::vec3(2.0f, 1.0f, 1.0f)), glm::radians(45.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    fixture.SetCamera({0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f});
    CHECK(IsNear(fixture.Draw(*lit, Light({0.0f, 0.0f, -1.0f}), stretched), Gray(228)));

    const glm::mat4 facingUp = glm::scale(glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f)), glm::vec3(3.0f, 1.0f, 1.0f));
    fixture.SetCamera({0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f});
    CHECK(IsNear(fixture.Draw(*lit, Light({0.0f, 0.0f, 0.0f}), facingUp), Gray(255)));
    CHECK(IsNear(fixture.Draw(*lit, Light({1.0f, -1.0f, 0.0f}), facingUp), Gray(180)));
}

TEST_CASE("A point light lights a surface by its intensity over the square of the distance, until its range")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const Quasar::Scope<Quasar::Material> lit = CreateLit(fixture.GetLibrary());
    const auto point = [](const Quasar::PointLight& light) { return Quasar::SceneLights{.Directional = std::nullopt, .Points = {light}}; };

    CHECK(IsNear(fixture.Draw(*lit, point({.Position = {0.0f, 0.0f, 1.0f}})), Gray(243)));
    CHECK(IsNear(fixture.Draw(*lit, point({.Position = {0.0f, 0.0f, 2.0f}, .Intensity = 4.0f})), Gray(251)));
    CHECK(IsNear(fixture.Draw(*lit, point({.Position = {0.0f, 0.0f, 2.0f}, .Intensity = 4.0f, .Range = 3.0f})), Gray(161)));
    CHECK(IsNear(fixture.Draw(*lit, point({.Position = {0.0f, 0.0f, 2.0f}, .Intensity = 4.0f, .Range = 2.0f})), Gray(0)));
    CHECK(IsNear(fixture.Draw(*lit, point({.Position = {0.0f, 0.0f, 1.0f}, .Color = {1.0f, 0.0f, 0.0f}, .Intensity = 0.5f})), {122, 0, 0, 255}));
    CHECK(IsNear(fixture.Draw(*lit, point({.Position = {0.0f, 0.0f, -1.0f}})), Gray(0)));
    CHECK(IsNear(fixture.Draw(*lit, Quasar::SceneLights{.Directional = std::nullopt}), Gray(0)));
}

TEST_CASE("A spot light lights only inside its cone, fully inside its inner angle")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const Quasar::Scope<Quasar::Material> lit = CreateLit(fixture.GetLibrary());
    const auto spot = [](const glm::vec3& direction, float inner, float outer)
    {
        return Quasar::SceneLights{
            .Directional = std::nullopt,
            .Spots = {{.Position = {0.0f, 0.0f, 1.0f}, .Direction = direction, .InnerAngle = glm::radians(inner), .OuterAngle = glm::radians(outer)}}};
    };

    CHECK(IsNear(fixture.Draw(*lit, spot({0.0f, 0.0f, -1.0f}, 20.0f, 30.0f)), Gray(243)));
    CHECK(IsNear(fixture.Draw(*lit, spot({0.0f, 0.0f, -3.0f}, 20.0f, 30.0f)), Gray(243)));
    CHECK(IsNear(fixture.Draw(*lit, spot({0.0f, 0.0f, 0.0f}, 20.0f, 30.0f)), Gray(243)));
    CHECK(IsNear(fixture.Draw(*lit, spot({0.0f, 0.0f, 1.0f}, 20.0f, 30.0f)), Gray(0)));
    CHECK(IsNear(fixture.Draw(*lit, spot({0.0f, 0.0f, -1.0f}, 5.0f, 15.0f)), Gray(94)));
    CHECK(IsNear(fixture.Draw(*lit, spot({0.0f, 0.0f, -1.0f}, 2.0f, 8.0f)), Gray(0)));
    CHECK(IsNear(fixture.Draw(*lit, spot({0.0f, 0.0f, -1.0f}, 40.0f, 30.0f)), Gray(243)));
}

TEST_CASE("The point and spot lights add up with the directional light")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const Quasar::Scope<Quasar::Material> lit = CreateLit(fixture.GetLibrary());
    Quasar::SceneLights lights = Sun({.Direction = {0.0f, 0.0f, -1.0f}, .Intensity = 0.25f, .Ambient = 0.0f});
    lights.Points.push_back({.Position = {0.0f, 0.0f, 1.0f}, .Intensity = 0.25f});
    CHECK(IsNear(fixture.Draw(*lit, lights), Gray(125)));

    lights.Spots.push_back({.Position = {0.0f, 0.0f, 1.0f}, .Intensity = 0.25f});
    CHECK(IsNear(fixture.Draw(*lit, lights), Gray(185)));
}

TEST_CASE("A scene uses all its point and spot lights, and each cluster of the view up to the most lights per cluster")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const Quasar::Scope<Quasar::Material> lit = CreateLit(fixture.GetLibrary());
    const Quasar::PointLight point{.Position = {0.0f, 0.0f, 1.0f}, .Intensity = 0.01f};
    const Quasar::SpotLight spot{.Position = {0.0f, 0.0f, 1.0f}, .Intensity = 0.01f};
    const Quasar::SceneLights single{.Directional = std::nullopt, .Points = {{.Position = {0.0f, 0.0f, 1.0f}}}};
    const Quasar::SceneLights many{.Directional = std::nullopt, .Points = std::vector(50, point), .Spots = std::vector(50, spot)};
    CHECK(IsNear(fixture.Draw(*lit, many), fixture.Draw(*lit, single), 2));

    const Quasar::SceneLights full{.Directional = std::nullopt, .Points = std::vector(Quasar::MaxLightsPerCluster, point)};
    Quasar::SceneLights crowded = full;
    crowded.Points.push_back({.Position = {0.0f, 0.0f, 1.0f}, .Intensity = 100.0f});
    CHECK(fixture.Draw(*lit, full)[0] > 150);
    CHECK(IsNear(fixture.Draw(*lit, crowded), fixture.Draw(*lit, full)));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The PBR materials start white, not metallic, half rough, without emission and with flat normals")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const Quasar::Scope<Quasar::Material> material = fixture.GetLibrary().CreateMaterial(PipelineLibrary::Pbr);
    REQUIRE(material != nullptr);

    CHECK(material->GetSpecification().Pipeline == fixture.GetLibrary().Get(PipelineLibrary::Pbr));
    CHECK(IsNear(fixture.Draw(*material, Light({0.0f, 0.0f, 1.0f}, 0.5f)), Gray(128)));
    CHECK(IsNear(fixture.Draw(*material, Quasar::SceneLights{.Directional = std::nullopt}), Gray(0)));
    CHECK(IsNear(fixture.Draw(*material, Light({0.0f, -Sin60, -0.5f})), Gray(129)));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A PBR surface is not drawn where its alpha is below its cutoff, and a double-sided one is lit from behind as from the front")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const Quasar::SceneLights ambient = Light({0.0f, 0.0f, 1.0f}, 0.5f);
    const Quasar::Scope<Quasar::Material> material = CreatePbr(fixture.GetLibrary());
    material->SetVec4("Color", {1.0f, 1.0f, 1.0f, 0.25f});
    CHECK(fixture.Draw(*material, ambient)[0] == 128);

    material->SetFloat("AlphaCutoff", 0.5f);
    CHECK(IsNear(fixture.Draw(*material, ambient), Gray(0)));
    material->SetFloat("AlphaCutoff", 0.2f);
    CHECK(fixture.Draw(*material, ambient)[0] == 128);

    const glm::mat4 behind = glm::rotate(glm::mat4(1.0f), glm::radians(180.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    const Quasar::Scope<Quasar::Material> oneSided = CreatePbr(fixture.GetLibrary());
    const Quasar::Scope<Quasar::Material> doubleSided = fixture.GetLibrary().CreateMaterial(PipelineLibrary::PbrDoubleSided);
    REQUIRE(doubleSided != nullptr);
    doubleSided->SetFloat("Roughness", 1.0f);
    CHECK(IsNear(fixture.Draw(*oneSided, ambient, behind), Gray(0)));
    CHECK(IsNear(fixture.Draw(*doubleSided, ambient, behind), fixture.Draw(*oneSided, ambient)));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A matte PBR surface is lit like a BlinnPhong one without highlight, by every kind of light")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const Quasar::Scope<Quasar::Material> pbr = CreatePbr(fixture.GetLibrary());
    const Quasar::Scope<Quasar::Material> blinnPhong = CreateLit(fixture.GetLibrary());
    const std::array<Quasar::SceneLights, 4> scenes{
        Sun({.Direction = {0.0f, 0.0f, -1.0f}, .Intensity = 0.5f, .Ambient = 0.0f}),
        Sun({.Direction = {0.0f, -Sin60, -0.5f}, .Ambient = 0.0f}),
        Quasar::SceneLights{.Directional = std::nullopt, .Points = {{.Position = {0.0f, 0.0f, 1.0f}, .Intensity = 0.5f}}},
        Quasar::SceneLights{.Directional = std::nullopt, .Spots = {{.Position = {0.0f, 0.0f, 1.0f}, .Intensity = 0.5f}}},
    };

    for (std::size_t index = 0; index < scenes.size(); ++index)
    {
        CAPTURE(index);
        const Color lit = fixture.Draw(*pbr, scenes.at(index));
        const Color reference = fixture.Draw(*blinnPhong, scenes.at(index));
        CHECK(reference[0] > 100);
        CHECK(lit[0] >= reference[0]);
        CHECK(lit[0] <= reference[0] + 3);
    }
}

TEST_CASE("A PBR metal reflects the light in its own color and has no diffuse color")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const Quasar::SceneLights light = Sun({.Direction = {0.0f, 0.0f, -1.0f}, .Intensity = 0.5f, .Ambient = 0.0f});

    const Quasar::Scope<Quasar::Material> metal = CreatePbr(fixture.GetLibrary(), 1.0f, 1.0f);
    metal->SetVec4("Color", {1.0f, 0.0f, 0.0f, 1.0f});
    CHECK(IsNear(fixture.Draw(*metal, light), {102, 0, 0, 255}));

    const Quasar::Scope<Quasar::Material> plastic = CreatePbr(fixture.GetLibrary(), 1.0f, 0.0f);
    plastic->SetVec4("Color", {1.0f, 0.0f, 0.0f, 1.0f});
    CHECK(IsNear(fixture.Draw(*plastic, light), {129, 1, 1, 255}));

    const Quasar::Scope<Quasar::Texture2D> notMetallic = CreatePixel(fixture.GetContext(), {0, 255, 0, 255});
    metal->SetTexture("MetallicRoughnessMap", notMetallic.get());
    CHECK(IsNear(fixture.Draw(*metal, light), {129, 1, 1, 255}));
}

TEST_CASE("A smooth PBR surface reflects the light only around the mirror direction, and a rough one spreads it")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const Quasar::SceneLights mirror = Sun({.Direction = {0.0f, 0.0f, -1.0f}, .Ambient = 0.0f});
    const Quasar::SceneLights aside = Sun({.Direction = {0.0f, -Sin60, -0.5f}, .Ambient = 0.0f});

    const Quasar::Scope<Quasar::Material> rough = CreatePbr(fixture.GetLibrary(), 1.0f, 1.0f);
    CHECK(IsNear(fixture.Draw(*rough, mirror), Gray(204)));
    CHECK(IsNear(fixture.Draw(*rough, aside), Gray(137)));

    const Quasar::Scope<Quasar::Material> smooth = CreatePbr(fixture.GetLibrary(), 0.2f, 1.0f);
    CHECK(IsNear(fixture.Draw(*smooth, mirror), Gray(255)));
    CHECK(IsNear(fixture.Draw(*smooth, aside), Gray(2)));

    const Quasar::Scope<Quasar::Texture2D> halfRough = CreatePixel(fixture.GetContext(), {0, 51, 255, 255});
    rough->SetTexture("MetallicRoughnessMap", halfRough.get());
    CHECK(IsNear(fixture.Draw(*rough, aside), Gray(2)));
}

TEST_CASE("A PBR normal map tilts the surface toward the top of its image, by its scale, and turns with the mesh")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const Quasar::Scope<Quasar::Material> material = CreatePbr(fixture.GetLibrary());
    const Quasar::SceneLights fromAbove = Sun({.Direction = {0.0f, -Sin60, -0.5f}, .Intensity = 0.5f, .Ambient = 0.0f});
    const Quasar::Scope<Quasar::Texture2D> towardTop = CreatePixel(fixture.GetContext(), {128, 191, 238, 255});
    const Quasar::Scope<Quasar::Texture2D> towardBottom = CreatePixel(fixture.GetContext(), {128, 64, 238, 255});
    const Color flat = fixture.Draw(*material, fromAbove);
    CHECK(IsNear(flat, Gray(65)));

    material->SetTexture("NormalMap", towardTop.get());
    CHECK(IsNear(fixture.Draw(*material, fromAbove), Gray(111), 2));
    material->SetTexture("NormalMap", towardBottom.get());
    CHECK(IsNear(fixture.Draw(*material, fromAbove), Gray(1), 2));
    material->SetFloat("NormalScale", 0.0f);
    CHECK(IsNear(fixture.Draw(*material, fromAbove), flat, 2));

    material->SetFloat("NormalScale", 1.0f);
    material->SetTexture("NormalMap", towardTop.get());
    const glm::mat4 turned = glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    const Quasar::SceneLights fromLeft = Sun({.Direction = {Sin60, 0.0f, -0.5f}, .Intensity = 0.5f, .Ambient = 0.0f});
    CHECK(IsNear(fixture.Draw(*material, fromLeft, turned), Gray(111), 2));
    CHECK(IsNear(fixture.Draw(*material, fromAbove, turned), Gray(56), 2));
}

TEST_CASE("The PBR ambient light reaches the surface by its occlusion map, and the emission adds to the light")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const Quasar::Scope<Quasar::Material> material = CreatePbr(fixture.GetLibrary());
    const Quasar::SceneLights ambient = Light({0.0f, 0.0f, 1.0f}, 0.5f);
    CHECK(IsNear(fixture.Draw(*material, ambient), Gray(128)));

    const Quasar::Scope<Quasar::Texture2D> hidden = CreatePixel(fixture.GetContext(), {0, 0, 0, 255});
    material->SetTexture("OcclusionMap", hidden.get());
    CHECK(IsNear(fixture.Draw(*material, ambient), Gray(0)));
    material->SetFloat("OcclusionStrength", 0.5f);
    CHECK(IsNear(fixture.Draw(*material, ambient), Gray(64)));

    material->SetVec3("Emissive", {1.0f, 0.0f, 0.0f});
    material->SetFloat("EmissiveIntensity", 0.5f);
    CHECK(IsNear(fixture.Draw(*material, Quasar::SceneLights{.Directional = std::nullopt}), {128, 0, 0, 255}));
    CHECK(IsNear(fixture.Draw(*material, ambient), {192, 64, 64, 255}));
    material->SetTexture("EmissiveMap", hidden.get());
    CHECK(IsNear(fixture.Draw(*material, Quasar::SceneLights{.Directional = std::nullopt}), Gray(0)));
}

TEST_CASE("An imported PBR material reads its maps, and the factors of the maps it has become 1")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const TestHelpers::TemporaryFolder folder;
    const Quasar::SceneLights light = Sun({.Direction = {0.0f, 0.0f, -1.0f}, .Intensity = 0.5f, .Ambient = 0.0f});
    for (const char* name : {"Metal", "Plastic"})
    {
        std::filesystem::create_directories(folder.GetPath() / name);
        TestHelpers::WriteTga(folder.GetPath() / name / "Red_Color.tga", 1, 1, {{255, 0, 0, 255}});
        TestHelpers::WriteGrayTga(folder.GetPath() / name / "Red_Roughness.tga", 255);
    }
    TestHelpers::WriteGrayTga(folder.GetPath() / "Metal" / "Red_Metalness.tga", 255);
    Quasar::AssetManager assets(fixture.GetContext(), fixture.GetLibrary());
    REQUIRE(assets.Open(folder.GetPath()));

    Quasar::Material* metal = assets.Get(assets.ImportPbrMaterial("Metal"));
    REQUIRE(metal != nullptr);
    CHECK(IsNear(fixture.Draw(*metal, light), {102, 0, 0, 255}));
    Quasar::Material* plastic = assets.Get(assets.ImportPbrMaterial("Plastic"));
    REQUIRE(plastic != nullptr);
    CHECK(IsNear(fixture.Draw(*plastic, light), {129, 1, 1, 255}));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("In a sky of one color, every PBR surface shows that color, whatever its roughness and its metalness")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const Quasar::Scope<Quasar::Environment> environment = TestHelpers::CreateHorizonEnvironment(fixture.GetContext(), glm::vec3(0.5f), glm::vec3(0.5f));
    const Quasar::SceneLights sky{.Directional = std::nullopt, .Environment = {.Map = environment.get()}};

    for (const float metallic : {0.0f, 1.0f})
    {
        for (const float roughness : {0.0f, 0.2f, 0.5f, 1.0f})
        {
            CAPTURE(metallic);
            CAPTURE(roughness);
            const Quasar::Scope<Quasar::Material> material = CreatePbr(fixture.GetLibrary(), roughness, metallic);
            CHECK(IsNear(fixture.Draw(*material, sky), Gray(128), 3));
        }
    }

    const Quasar::Scope<Quasar::Material> matte = CreatePbr(fixture.GetLibrary());
    CHECK(IsNear(fixture.Draw(*matte, {.Directional = std::nullopt, .Environment = {.Map = environment.get(), .Intensity = 0.5f}}), Gray(64), 2));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The light of a PBR surface comes from the sky around its normal, and a smooth metal reflects the sky behind the camera")
{
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const Quasar::Scope<Quasar::Environment> environment = TestHelpers::CreateHorizonEnvironment(fixture.GetContext(), glm::vec3(0.8f), glm::vec3(0.0f));
    const Quasar::SceneLights level{.Directional = std::nullopt, .Environment = {.Map = environment.get()}};
    const glm::mat4 upTowardCamera = glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    const Quasar::SceneLights turned{.Directional = std::nullopt, .Environment = {.Map = environment.get(), .WorldToEnvironment = upTowardCamera}};

    const Quasar::Scope<Quasar::Material> matte = CreatePbr(fixture.GetLibrary());
    CHECK(IsNear(fixture.Draw(*matte, level), Gray(102), 4));
    CHECK(IsNear(fixture.Draw(*matte, turned), Gray(204), 4));

    const Quasar::Scope<Quasar::Material> mirror = CreatePbr(fixture.GetLibrary(), 0.0f, 1.0f);
    CHECK(IsNear(fixture.Draw(*mirror, turned), Gray(204), 4));
    const glm::mat4 downTowardCamera = glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    CHECK(IsNear(fixture.Draw(*mirror, {.Directional = std::nullopt, .Environment = {.Map = environment.get(), .WorldToEnvironment = downTowardCamera}}),
                 Gray(0), 2));
}

TEST_CASE("Without a sky, the ambient of the directional light lights a PBR surface evenly, in its diffuse color and its reflections")
{
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const Quasar::SceneLights ambient = Sun({.Direction = {0.0f, 0.0f, 1.0f}, .Intensity = 1.0f, .Ambient = 0.5f});
    const Quasar::Scope<Quasar::Material> matte = CreatePbr(fixture.GetLibrary());
    CHECK(IsNear(fixture.Draw(*matte, ambient), Gray(128), 3));
    const Quasar::Scope<Quasar::Material> metal = CreatePbr(fixture.GetLibrary(), 0.3f, 1.0f);
    CHECK(IsNear(fixture.Draw(*metal, ambient), Gray(128), 3));
}

TEST_CASE("A PBR normal map whose far mipmaps blend bumps of different directions makes the surface rougher")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    constexpr std::uint32_t size = 64;
    std::vector<std::uint8_t> bumps;
    for (std::uint32_t y = 0; y < size; ++y)
    {
        for (std::uint32_t x = 0; x < size; ++x)
        {
            bumps.insert(bumps.end(), {static_cast<std::uint8_t>((x + y) % 2 == 0 ? 218 : 38), 128, 218, 255});
        }
    }
    const Quasar::Scope<Quasar::Texture2D> normalMap =
        fixture.GetContext().CreateTexture2D({.Width = size, .Height = size, .Format = Quasar::TextureFormat::Rgba8}, std::as_bytes(std::span(bumps)));
    REQUIRE(normalMap != nullptr);
    const Quasar::SceneLights aside = Sun({.Direction = {0.0f, -Sin60, -0.5f}, .Ambient = 0.0f});
    const Quasar::Scope<Quasar::Material> smooth = CreatePbr(fixture.GetLibrary(), 0.2f, 1.0f);
    const Color flat = fixture.Draw(*smooth, aside);
    CHECK(flat[0] < 5);

    smooth->SetTexture("NormalMap", normalMap.get());
    CHECK(fixture.Draw(*smooth, aside)[0] > flat[0] + 40);
    smooth->SetFloat("NormalScale", 0.0f);
    CHECK(IsNear(fixture.Draw(*smooth, aside), flat));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The tiling of a PBR material repeats and moves all its textures")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    REQUIRE(fixture.GetLibrary().AddDefaults());
    const std::array<std::uint8_t, 8> halves{0, 0, 0, 255, 255, 255, 255, 255};
    const Quasar::Scope<Quasar::Texture2D> texture = fixture.GetContext().CreateTexture2D(
        {.Width = 2, .Height = 1, .Filter = Quasar::TextureFilter::Nearest, .Mipmaps = false}, std::as_bytes(std::span(halves)));
    REQUIRE(texture != nullptr);
    const Quasar::Scope<Quasar::Material> material = CreatePbr(fixture.GetLibrary());
    material->SetTexture("Texture", texture.get());
    const Quasar::SceneLights ambient = Light({0.0f, 0.0f, 1.0f}, 1.0f);
    const auto isBlack = [&] { return fixture.Draw(*material, ambient)[0] < 10; };
    CHECK_FALSE(isBlack());

    material->SetVec2("TilingOffset", {0.5f, 0.0f});
    CHECK(isBlack());
    material->SetVec2("TilingOffset", {0.0f, 0.0f});
    material->SetVec2("Tiling", {0.5f, 1.0f});
    CHECK(isBlack());
    material->SetVec2("Tiling", {2.0f, 1.0f});
    CHECK(isBlack());
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}
