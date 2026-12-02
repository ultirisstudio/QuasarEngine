#include "helpers/LogHelpers.h"
#include "helpers/NullWindow.h"
#include "helpers/RenderHelpers.h"

#include <quasar/asset/AssetHandle.h>
#include <quasar/asset/AssetManager.h>
#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/io/EngineResources.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/BoundingBox.h>
#include <quasar/renderer/Camera.h>
#include <quasar/renderer/FrameProfiler.h>
#include <quasar/renderer/Renderer.h>
#include <quasar/renderer/ShaderBindings.h>
#include <quasar/renderer/api/Buffer.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Pipeline.h>
#include <quasar/renderer/api/RenderStatistics.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/effects/Bloom.h>
#include <quasar/renderer/lighting/Environment.h>
#include <quasar/renderer/lighting/IrradianceVolume.h>
#include <quasar/renderer/material/Material.h>
#include <quasar/renderer/material/PipelineLibrary.h>
#include <quasar/renderer/mesh/Mesh.h>
#include <quasar/renderer/mesh/Primitives.h>
#include <quasar/scene/Entity.h>
#include <quasar/scene/Scene.h>
#include <quasar/scene/SceneRenderer.h>
#include <quasar/scene/components/CameraComponent.h>
#include <quasar/scene/components/DirectionalLightComponent.h>
#include <quasar/scene/components/FogComponent.h>
#include <quasar/scene/components/IrradianceVolumeComponent.h>
#include <quasar/scene/components/MeshRendererComponent.h>
#include <quasar/scene/components/PointLightComponent.h>
#include <quasar/scene/components/ReflectionProbeComponent.h>
#include <quasar/scene/components/SkyboxComponent.h>
#include <quasar/scene/components/SpotLightComponent.h>
#include <quasar/scene/components/TransformComponent.h>

#include <doctest/doctest.h>

#include <glad/gl.h>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using Quasar::CameraComponent;
using Quasar::DirectionalLightComponent;
using Quasar::Entity;
using Quasar::FogComponent;
using Quasar::MeshRendererComponent;
using Quasar::PointLightComponent;
using Quasar::SpotLightComponent;
using Quasar::TransformComponent;
using TestHelpers::Color;
using TestHelpers::IsNear;
using TestHelpers::ReadWindowPixel;

namespace
{
    using MaterialHandle = Quasar::AssetHandle<Quasar::Material>;

    constexpr Color Black{0, 0, 0, 255};
    constexpr Color Red{255, 0, 0, 255};
    constexpr Color Blue{0, 0, 255, 255};

    Quasar::Scope<Quasar::Shader> CreateUnlitWith(Quasar::GraphicsContext& context, Quasar::ShaderStage stage, std::string_view declarations,
                                                  std::string_view statement)
    {
        std::optional<Quasar::ShaderSpecification> specification =
            Quasar::ShaderSpecification::FromFile(Quasar::GetEngineResourcesDirectory() / "shaders" / "Unlit.glsl");
        REQUIRE(specification.has_value());
        for (Quasar::ShaderSource& source : specification->Sources)
        {
            if (source.Stage == stage)
            {
                const std::size_t main = source.Code.find("void main()");
                REQUIRE(main != std::string::npos);
                source.Code.insert(main, std::string(declarations) + "\n");
                const std::size_t end = source.Code.rfind('}');
                REQUIRE(end != std::string::npos);
                source.Code.insert(end, "    " + std::string(statement) + "\n");
            }
        }
        Quasar::Scope<Quasar::Shader> shader = context.CreateShader(*specification);
        REQUIRE(shader != nullptr);
        return shader;
    }

    class Fixture
    {
    public:
        Fixture() : m_Window(TestHelpers::CreateWindowWithContext())
        {
            REQUIRE(m_Window != nullptr);
            Quasar::GraphicsContext& context = *m_Window->GetGraphicsContext();
            const std::optional<Quasar::ShaderSpecification> unlit =
                Quasar::ShaderSpecification::FromFile(Quasar::GetEngineResourcesDirectory() / "shaders" / "Unlit.glsl");
            REQUIRE(unlit.has_value());
            m_Shader = context.CreateShader(*unlit);
            REQUIRE(m_Shader != nullptr);
            m_Pipeline = context.CreatePipeline({.Shader = m_Shader.get()});
            m_Framebuffer = context.CreateFramebuffer({.Width = 8, .Height = 8});
            m_Renderer = Quasar::Renderer::Create(context);
            REQUIRE(m_Pipeline != nullptr);
            REQUIRE(m_Framebuffer != nullptr);
            REQUIRE(m_Renderer != nullptr);
            m_Pipelines = Quasar::CreateScope<Quasar::PipelineLibrary>(context);
            m_Assets = Quasar::CreateScope<Quasar::AssetManager>(context, *m_Pipelines);
            m_Red = CreateColor({1.0f, 0.0f, 0.0f, 1.0f});
            m_Blue = CreateColor({0.0f, 0.0f, 1.0f, 1.0f});
            m_SceneRenderer = Quasar::SceneRenderer::Create(
                *m_Renderer, *m_Assets, {.Background = glm::vec3(0.0f), .Tonemap = Quasar::Tonemapping::None, .LightProbes = {.AutomaticVolume = false}});
            REQUIRE(m_SceneRenderer != nullptr);
        }

        Quasar::GraphicsContext& GetContext() const { return *m_Window->GetGraphicsContext(); }
        Quasar::Scene& GetScene() { return m_Scene; }
        Quasar::SceneRenderer& GetSceneRenderer() const { return *m_SceneRenderer; }
        Quasar::Framebuffer& GetFramebuffer() const { return *m_Framebuffer; }
        MaterialHandle GetRed() const { return m_Red; }
        MaterialHandle GetBlue() const { return m_Blue; }
        Quasar::AssetManager& GetAssets() const { return *m_Assets; }
        Quasar::PipelineLibrary& GetPipelines() const { return *m_Pipelines; }
        Quasar::Material& GetMaterial(MaterialHandle material) const { return *m_Assets->Get(material); }

        MaterialHandle Own(Quasar::Scope<Quasar::Material> material) const
        {
            REQUIRE(material != nullptr);
            return m_Assets->Add(std::move(material));
        }

        Entity AddQuad(MaterialHandle material, const TransformComponent& transform = {})
        {
            Entity entity = m_Scene.CreateEntity("Quad");
            entity.Get<TransformComponent>() = transform;
            entity.Add<MeshRendererComponent>(MeshRendererComponent{.Mesh = Quasar::AssetManager::QuadMesh, .Material = material});
            return entity;
        }

        void AddQuadWithoutMaterial()
        {
            m_Scene.CreateEntity("Without material").Add<MeshRendererComponent>(MeshRendererComponent{.Mesh = Quasar::AssetManager::QuadMesh});
        }

        Entity AddCamera(const glm::vec3& position, bool primary = true)
        {
            Entity entity = m_Scene.CreateEntity("Camera");
            entity.Get<TransformComponent>().Position = position;
            auto& camera = entity.Add<CameraComponent>();
            camera.Camera = CreateCamera();
            camera.Primary = primary;
            return entity;
        }

        static Quasar::Camera CreateCamera()
        {
            Quasar::Camera camera;
            camera.SetPerspective({.VerticalFov = glm::radians(90.0f), .Near = 0.1f, .Far = 10.0f});
            return camera;
        }

        void Clear() const
        {
            m_Framebuffer->ClearColor(0, {0.0f, 0.0f, 0.0f, 1.0f});
            m_Framebuffer->ClearDepthStencil();
        }

        Color ReadColor(int x, int y) const { return TestHelpers::ReadColor(*m_Framebuffer, x, y); }

        MaterialHandle CreateColor(glm::vec4 color) const { return CreateColor(color, *m_Pipeline); }

        MaterialHandle CreateColor(glm::vec4 color, Quasar::Pipeline& pipeline) const
        {
            Quasar::Scope<Quasar::Material> material = Quasar::Material::Create(
                *m_Window->GetGraphicsContext(),
                {.Pipeline = &pipeline, .Uniforms = {{"Color", Quasar::UniformType::Vec4}}, .Textures = {{.Name = "Texture", .Slot = 0}}});
            REQUIRE(material != nullptr);
            material->SetVec4("Color", color);
            return Own(std::move(material));
        }

    private:
        Quasar::Scope<Quasar::Window> m_Window;
        Quasar::Scope<Quasar::Shader> m_Shader;
        Quasar::Scope<Quasar::Pipeline> m_Pipeline;
        Quasar::Scope<Quasar::Framebuffer> m_Framebuffer;
        Quasar::Scope<Quasar::Renderer> m_Renderer;
        Quasar::Scope<Quasar::PipelineLibrary> m_Pipelines;
        Quasar::Scope<Quasar::AssetManager> m_Assets;
        MaterialHandle m_Red;
        MaterialHandle m_Blue;
        Quasar::Scope<Quasar::SceneRenderer> m_SceneRenderer;
        Quasar::Scene m_Scene;
    };
}

TEST_CASE("The scene renderer draws the entities that have a mesh and a material, at their transforms")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    const glm::vec3 half(0.5f);
    fixture.AddQuad(fixture.GetRed(), {.Position = {-0.5f, 0.5f, 0.0f}, .Scale = half});
    fixture.AddQuad(fixture.GetBlue(), {.Position = {0.5f, -0.5f, 0.0f}, .Scale = half});
    fixture.GetScene().CreateEntity("Empty").Add<MeshRendererComponent>();
    fixture.AddQuadWithoutMaterial();
    fixture.GetScene().CreateEntity("Without renderer");
    Quasar::Camera camera = Fixture::CreateCamera();
    camera.SetPosition({0.0f, 0.0f, 1.0f});

    fixture.Clear();
    fixture.GetSceneRenderer().Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());

    CHECK(IsNear(fixture.ReadColor(1, 1), Red));
    CHECK(IsNear(fixture.ReadColor(6, 6), Blue));
    CHECK(IsNear(fixture.ReadColor(6, 1), Black));
    CHECK(IsNear(fixture.ReadColor(1, 6), Black));
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("Once its materials are sent, the scene renderer draws a frame without uploads to the driver")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    fixture.AddQuad(fixture.GetRed(), {.Position = {-0.5f, 0.5f, 0.0f}, .Scale = glm::vec3(0.5f)});
    fixture.AddQuad(fixture.GetBlue(), {.Position = {0.5f, -0.5f, 0.0f}, .Scale = glm::vec3(0.5f)});
    Entity sun = fixture.GetScene().CreateEntity("Sun");
    sun.Add<DirectionalLightComponent>();
    Quasar::Camera camera = Fixture::CreateCamera();
    camera.SetPosition({0.0f, 0.0f, 1.0f});
    Quasar::GraphicsContext& context = fixture.GetContext();

    for (int frame = 0; frame < 2; ++frame)
    {
        fixture.Clear();
        fixture.GetSceneRenderer().Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());
        context.EndFrame();
    }

    const Quasar::RenderStatistics& statistics = context.GetFrameStatistics();
    CHECK(statistics.Draws > 4);
    CHECK(statistics.Uploads == 0);
    CHECK(statistics.UploadedBytes > 0);
    CHECK(IsNear(fixture.ReadColor(1, 1), Red));
    CHECK(IsNear(fixture.ReadColor(6, 6), Blue));
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("The meshes out of the view of the camera are not drawn, and the ones out of the view of the light cast no shadow")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    fixture.AddQuad(fixture.GetRed()).Get<MeshRendererComponent>().CastShadows = false;
    const std::vector<Entity> hidden{fixture.AddQuad(fixture.GetBlue(), {.Position = {0.0f, 0.0f, 3.0f}}),
                                     fixture.AddQuad(fixture.GetBlue(), {.Position = {20.0f, 0.0f, 0.0f}}),
                                     fixture.AddQuad(fixture.GetBlue(), {.Position = {0.0f, 0.0f, -20.0f}})};
    Quasar::Camera camera = Fixture::CreateCamera();
    camera.SetPosition({0.0f, 0.0f, 1.0f});

    fixture.Clear();
    fixture.GetSceneRenderer().Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());
    CHECK(fixture.GetSceneRenderer().GetStatistics() == Quasar::SceneRendererStatistics{.Objects = 4, .VisibleObjects = 1, .ShadowCasters = 0});
    CHECK(IsNear(fixture.ReadColor(3, 3), Red));

    Entity sun = fixture.GetScene().CreateEntity("Sun");
    sun.Add<DirectionalLightComponent>();
    sun.Get<TransformComponent>().Rotation = glm::angleAxis(glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    fixture.GetSceneRenderer().Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());
    CHECK(fixture.GetSceneRenderer().GetStatistics() == Quasar::SceneRendererStatistics{.Objects = 4, .VisibleObjects = 1, .ShadowCasters = 1});

    fixture.GetSceneRenderer().SetSettings({.Shadows = {.Enabled = false}, .LightProbes = {.AutomaticVolume = false}});
    fixture.GetSceneRenderer().Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());
    CHECK(fixture.GetSceneRenderer().GetStatistics() == Quasar::SceneRendererStatistics{.Objects = 4, .VisibleObjects = 1, .ShadowCasters = 0});

    Quasar::GraphicsContext& context = fixture.GetContext();
    context.EndFrame();
    fixture.GetSceneRenderer().Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());
    context.EndFrame();
    const std::uint64_t trianglesWithoutShadows = context.GetFrameStatistics().Triangles;
    fixture.GetSceneRenderer().SetSettings({.LightProbes = {.AutomaticVolume = false}});
    fixture.GetSceneRenderer().Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());
    context.EndFrame();
    const std::uint64_t culledTriangles = context.GetFrameStatistics().Triangles;
    const std::uint64_t quad = 2;
    CHECK(culledTriangles == trianglesWithoutShadows + quad);
    for (const Entity& entity : hidden)
    {
        entity.Get<TransformComponent>().Position = {0.0f, 0.0f, -1.0f};
    }
    fixture.GetSceneRenderer().Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());
    context.EndFrame();
    CHECK(context.GetFrameStatistics().Triangles == culledTriangles + (8 * quad));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The scene renderer draws the meshes that share a mesh and a material in one draw, whatever the order of the entities")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    constexpr int count = 8;
    std::vector<Entity> blue;
    for (int index = 0; index < count; ++index)
    {
        const float x = -0.875f + (0.25f * static_cast<float>(index));
        const Entity entity = fixture.AddQuad(index % 2 == 0 ? fixture.GetRed() : fixture.GetBlue(), {.Position = {x, 0.0f, 0.0f}, .Scale = glm::vec3(0.25f)});
        if (index % 2 != 0)
        {
            blue.push_back(entity);
        }
    }
    Quasar::Camera camera = Fixture::CreateCamera();
    camera.SetPosition({0.0f, 0.0f, 1.0f});
    fixture.GetSceneRenderer().SetSettings({.Tonemap = Quasar::Tonemapping::None,
                                            .Shadows = {.Enabled = false},
                                            .AmbientOcclusion = {.Enabled = false},
                                            .LightProbes = {.AutomaticVolume = false}});
    Quasar::GraphicsContext& context = fixture.GetContext();
    const auto render = [&]
    {
        fixture.Clear();
        fixture.GetSceneRenderer().Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());
        context.EndFrame();
        return context.GetFrameStatistics();
    };

    render();
    const Quasar::RenderStatistics twoMaterials = render();
    const std::uint32_t sceneBlocks = 5;
    const std::uint32_t passes = 2;
    const std::uint32_t materials = 2;
    CHECK(twoMaterials.UniformBufferBinds == (passes * sceneBlocks) + materials);
    const std::uint32_t objects = 1;
    const std::uint32_t cullingGroups = 1;
    const std::uint32_t visibleObjects = 1;
    CHECK(twoMaterials.StorageBufferBinds == objects + cullingGroups + visibleObjects);
    for (int pixel = 0; pixel < 8; ++pixel)
    {
        CAPTURE(pixel);
        const Color color = fixture.ReadColor(pixel, 4);
        CHECK((pixel % 2 == 0 ? color[0] > color[2] + 100 : color[2] > color[0] + 100));
    }

    for (const Entity& entity : blue)
    {
        entity.Get<MeshRendererComponent>().Material = fixture.GetRed();
    }
    const Quasar::RenderStatistics oneMaterial = render();
    CHECK(twoMaterials.Draws == oneMaterial.Draws + 1);
    CHECK(twoMaterials.Triangles == oneMaterial.Triangles);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("The scene renderer draws the depth first, so the lit pass shades each pixel once, for the mesh in front")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    const Quasar::Scope<Quasar::Shader> shader = CreateUnlitWith(
        context, Quasar::ShaderStage::Fragment, "layout(early_fragment_tests) in;\nlayout(std430, binding = 7) buffer Shading\n{\n    uint u_Shaded;\n};\n",
        "atomicAdd(u_Shaded, 1u);");
    const Quasar::Scope<Quasar::Pipeline> pipeline = context.CreatePipeline({.Shader = shader.get()});
    REQUIRE(pipeline != nullptr);
    const auto create = [&](glm::vec4 color) { return fixture.CreateColor(color, *pipeline); };
    const MaterialHandle blue = create({0.0f, 0.0f, 1.0f, 1.0f});
    const MaterialHandle red = create({1.0f, 0.0f, 0.0f, 1.0f});
    for (int layer = 0; layer < 4; ++layer)
    {
        fixture.AddQuad(layer == 3 ? red : blue, {.Position = {0.0f, 0.0f, -0.25f * static_cast<float>(3 - layer)}, .Scale = glm::vec3(10.0f)});
    }
    const Quasar::Scope<Quasar::StorageBuffer> shaded = context.CreateStorageBuffer(sizeof(std::uint32_t), 7);
    REQUIRE(shaded != nullptr);
    shaded->Bind();
    Quasar::Camera camera = Fixture::CreateCamera();
    camera.SetPosition({0.0f, 0.0f, 1.0f});
    fixture.GetSceneRenderer().SetSettings(
        {.Tonemap = Quasar::Tonemapping::None, .Shadows = {.Enabled = false}, .AmbientOcclusion = {.Enabled = false}, .Samples = 1});
    fixture.Clear();
    fixture.GetSceneRenderer().Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());
    context.EndFrame();

    const std::vector<std::byte> bytes = shaded->Read();
    REQUIRE(bytes.size() == sizeof(std::uint32_t));
    std::uint32_t count = 0;
    std::memcpy(&count, bytes.data(), sizeof(count));
    const Quasar::FramebufferSpecification& target = fixture.GetFramebuffer().GetSpecification();
    CHECK(count == target.Width * target.Height);
    for (int y = 0; y < 8; y += 3)
    {
        for (int x = 0; x < 8; x += 3)
        {
            CAPTURE(x);
            CAPTURE(y);
            const Color color = fixture.ReadColor(x, y);
            CHECK(color[0] > color[2] + 100);
        }
    }
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("With occlusion culling, the lit pass skips the meshes hidden behind the depth, and keeps the ones that show")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    const Quasar::Scope<Quasar::Shader> shader =
        CreateUnlitWith(context, Quasar::ShaderStage::Vertex, "layout(std430, binding = 7) buffer Drawn\n{\n    uint u_Drawn[16];\n};\n",
                        "u_Drawn[min(uint(round(object.Model[0][0] * 4.0)), 15u)] = 1u;");
    const Quasar::Scope<Quasar::Pipeline> pipeline = context.CreatePipeline({.Shader = shader.get()});
    REQUIRE(pipeline != nullptr);
    const MaterialHandle red = fixture.CreateColor({1.0f, 0.0f, 0.0f, 1.0f}, *pipeline);
    const MaterialHandle blue = fixture.CreateColor({0.0f, 0.0f, 1.0f, 1.0f}, *pipeline);
    constexpr std::uint32_t wall = 4;
    constexpr std::uint32_t hidden = 2;
    constexpr std::uint32_t showing = 5;
    fixture.AddQuad(red, {.Scale = glm::vec3(1.0f)});
    fixture.AddQuad(blue, {.Position = {0.0f, 0.0f, -1.0f}, .Scale = glm::vec3(0.5f)});
    fixture.AddQuad(blue, {.Position = {1.0f, 0.0f, -1.0f}, .Scale = glm::vec3(1.25f)});
    Quasar::Camera camera = Fixture::CreateCamera();
    camera.SetPosition({0.0f, 0.0f, 1.0f});
    const auto render = [&](bool culling)
    {
        const Quasar::Scope<Quasar::StorageBuffer> drawn = context.CreateStorageBuffer(16 * sizeof(std::uint32_t), 7);
        REQUIRE(drawn != nullptr);
        drawn->Bind();
        fixture.GetSceneRenderer().SetSettings({.Tonemap = Quasar::Tonemapping::None,
                                                .Shadows = {.Enabled = false},
                                                .AmbientOcclusion = {.Enabled = false},
                                                .LightProbes = {.AutomaticVolume = false},
                                                .OcclusionCulling = culling});
        fixture.Clear();
        fixture.GetSceneRenderer().Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());
        context.EndFrame();
        std::array<std::uint32_t, 16> values{};
        const std::vector<std::byte> bytes = drawn->Read();
        REQUIRE(bytes.size() == sizeof(values));
        std::memcpy(values.data(), bytes.data(), sizeof(values));
        return values;
    };

    const std::array<std::uint32_t, 16> culled = render(true);
    CHECK(culled.at(wall) == 1);
    CHECK(culled.at(showing) == 1);
    CHECK(culled.at(hidden) == 0);
    CHECK(fixture.ReadColor(4, 4)[0] > 200);
    const Color right = fixture.ReadColor(6, 4);
    CHECK(right[2] > right[0] + 100);

    const std::array<std::uint32_t, 16> all = render(false);
    CHECK(all.at(wall) == 1);
    CHECK(all.at(showing) == 1);
    CHECK(all.at(hidden) == 1);
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The scene renderer places each mesh once for the image and the shadow map, and draws its casters in one draw")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    constexpr int count = 8;
    const auto addQuads = [&fixture](float y)
    {
        for (int index = 0; index < count; ++index)
        {
            const float x = -0.875f + (0.25f * static_cast<float>(index));
            const Entity quad = fixture.AddQuad(fixture.GetRed(), {.Position = {x, y, 0.0f}, .Scale = glm::vec3(0.25f)});
            quad.Get<MeshRendererComponent>().CastShadows = index % 2 == 0;
        }
    };
    addQuads(0.0f);
    Entity sun = fixture.GetScene().CreateEntity("Sun");
    sun.Add<DirectionalLightComponent>();
    sun.Get<TransformComponent>().Rotation = glm::angleAxis(glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    Quasar::Camera camera = Fixture::CreateCamera();
    camera.SetPosition({0.0f, 0.0f, 1.0f});
    Quasar::GraphicsContext& context = fixture.GetContext();
    const auto render = [&](bool shadows)
    {
        fixture.GetSceneRenderer().SetSettings(
            {.Shadows = {.Enabled = shadows}, .AmbientOcclusion = {.Enabled = false}, .LightProbes = {.AutomaticVolume = false}});
        fixture.GetSceneRenderer().Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());
        context.EndFrame();
        return context.GetFrameStatistics();
    };

    render(true);
    const Quasar::RenderStatistics withShadows = render(true);
    CHECK(withShadows.Draws == render(false).Draws + 1);

    addQuads(0.5f);
    const Quasar::RenderStatistics twiceAsMany = render(true);
    CHECK(fixture.GetSceneRenderer().GetStatistics() ==
          Quasar::SceneRendererStatistics{.Objects = 2 * count, .VisibleObjects = 2 * count, .ShadowCasters = count});
    const std::uint64_t objectBytes = 112;
    CHECK(twiceAsMany.UploadedBytes == withShadows.UploadedBytes + (count * objectBytes));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The scene renderer draws from the primary camera, at the transform of its entity")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    fixture.AddQuad(fixture.GetRed(), {.Position = {-2.0f, 0.0f, 0.0f}});
    fixture.AddQuad(fixture.GetBlue(), {.Position = {2.0f, 0.0f, 0.0f}, .Rotation = glm::angleAxis(glm::radians(-90.0f), glm::vec3(0.0f, 1.0f, 0.0f))});
    fixture.AddCamera({0.0f, 0.0f, 1.0f}, false);
    const Entity camera = fixture.AddCamera({-2.0f, 0.0f, 1.0f});

    fixture.Clear();
    fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
    CHECK(IsNear(fixture.ReadColor(4, 4), Red));

    auto& transform = camera.Get<TransformComponent>();
    transform.Position = {0.0f, 0.0f, 0.0f};
    transform.Rotation = glm::angleAxis(glm::radians(-90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    transform.Scale = glm::vec3(5.0f);
    fixture.Clear();
    fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
    CHECK(IsNear(fixture.ReadColor(4, 4), Blue));
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("Without a primary camera, the scene renderer draws nothing and logs one error until it finds one again")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    fixture.AddQuad(fixture.GetRed(), {.Scale = glm::vec3(10.0f)});
    fixture.AddCamera({0.0f, 0.0f, 1.0f}, false);

    fixture.Clear();
    for (int frame = 0; frame < 3; ++frame)
    {
        fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
    }
    CHECK(IsNear(fixture.ReadColor(4, 4), Black));

    const std::vector<Quasar::LogMessage> messages = Quasar::Log::GetMemorySink()->GetMessages();
    const auto errors = std::ranges::count_if(messages, [](const Quasar::LogMessage& message) { return message.Level == Quasar::LogLevel::Error; });
    CHECK(errors == 1);

    const Entity camera = fixture.AddCamera({0.0f, 0.0f, 1.0f});
    fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
    CHECK(IsNear(fixture.ReadColor(4, 4), Red));

    camera.Get<CameraComponent>().Primary = false;
    fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
    fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
    const std::vector<Quasar::LogMessage> later = Quasar::Log::GetMemorySink()->GetMessages();
    CHECK(std::ranges::count_if(later, [](const Quasar::LogMessage& message) { return message.Level == Quasar::LogLevel::Error; }) == 2);
}

TEST_CASE("The scene renderer lights the scene with its directional light, and without one the scene is dark")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    Quasar::PipelineLibrary library(fixture.GetContext());
    REQUIRE(library.AddDefaults());
    const MaterialHandle lit = fixture.Own(library.CreateMaterial(Quasar::PipelineLibrary::BlinnPhong));
    fixture.GetMaterial(lit).SetFloat("Specular", 0.0f);
    fixture.AddQuad(lit);
    fixture.AddCamera({0.0f, 0.0f, 1.0f});
    const auto render = [&fixture]
    {
        fixture.Clear();
        fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
        return fixture.ReadColor(4, 4);
    };

    CHECK(IsNear(render(), {0, 0, 0, 255}));

    Entity sun = fixture.GetScene().CreateEntity("Sun");
    auto& component = sun.Add<DirectionalLightComponent>(DirectionalLightComponent{.Ambient = 0.0f});
    CHECK(IsNear(render(), {255, 255, 255, 255}));

    sun.Get<TransformComponent>().Rotation = glm::angleAxis(glm::radians(180.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    component = {.Color = {1.0f, 0.0f, 0.0f}, .Intensity = 0.5f, .Ambient = 1.0f};
    CHECK(IsNear(render(), {188, 0, 0, 255}));

    const Entity rig = fixture.GetScene().CreateEntity("Rig");
    rig.Get<TransformComponent>().Rotation = glm::angleAxis(glm::radians(180.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    REQUIRE(sun.SetParent(rig, false));
    component = {.Ambient = 0.0f};
    CHECK(IsNear(render(), {255, 255, 255, 255}));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The scene renderer places the meshes and the camera at their places in the world, under their parents")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    const Entity holder = fixture.GetScene().CreateEntity("Holder");
    holder.Get<TransformComponent>().Position = {-2.0f, 0.0f, 0.0f};
    Entity quad = fixture.AddQuad(fixture.GetRed(), {.Position = {2.0f, 0.0f, 0.0f}});
    REQUIRE(quad.SetParent(holder, false));

    const Entity rig = fixture.GetScene().CreateEntity("Rig");
    rig.Get<TransformComponent>().Rotation = glm::angleAxis(glm::radians(180.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    Entity camera = fixture.AddCamera({0.0f, 0.0f, -1.0f});
    camera.Get<TransformComponent>().Rotation = glm::angleAxis(glm::radians(180.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    REQUIRE(camera.SetParent(rig, false));

    fixture.Clear();
    fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
    CHECK(IsNear(fixture.ReadColor(4, 4), Red));

    holder.Get<TransformComponent>().Position = {-10.0f, 0.0f, 0.0f};
    fixture.Clear();
    fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
    CHECK(IsNear(fixture.ReadColor(4, 4), Black));
}

TEST_CASE("The scene renderer brings the linear colors of the scene back to sRGB, over its background")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    const MaterialHandle gray = fixture.CreateColor({0.5f, 0.5f, 0.5f, 1.0f});
    fixture.AddQuad(gray);
    fixture.AddCamera({0.0f, 0.0f, 1.0f});
    fixture.GetSceneRenderer().SetSettings({.Background = {0.25f, 0.5f, 1.0f}, .Tonemap = Quasar::Tonemapping::None});

    fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());

    CHECK(IsNear(fixture.ReadColor(4, 4), {128, 128, 128, 255}));
    CHECK(IsNear(fixture.ReadColor(0, 0), {64, 128, 255, 255}));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The exposure and the tonemapping bring the colors above 1 back to the screen")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    const MaterialHandle white = fixture.CreateColor(glm::vec4(1.0f));
    fixture.AddQuad(white);
    fixture.AddCamera({0.0f, 0.0f, 1.0f});
    const auto render = [&fixture](float exposure, Quasar::Tonemapping tonemap)
    {
        fixture.GetSceneRenderer().SetSettings({.Exposure = exposure, .Tonemap = tonemap});
        fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
        return fixture.ReadColor(4, 4)[0];
    };

    CHECK(render(2.0f, Quasar::Tonemapping::None) == 255);
    CHECK(std::abs(render(0.5f, Quasar::Tonemapping::None) - 188) <= 1);
    CHECK(std::abs(render(1.0f, Quasar::Tonemapping::Reinhard) - 188) <= 1);
    CHECK(std::abs(render(2.0f, Quasar::Tonemapping::Reinhard) - 213) <= 1);
    CHECK(std::abs(render(1.0f, Quasar::Tonemapping::Aces) - 232) <= 1);
    CHECK(std::abs(render(2.0f, Quasar::Tonemapping::Aces) - 245) <= 1);
    CHECK(fixture.GetSceneRenderer().GetSettings().Exposure == 2.0f);
    CHECK(fixture.GetSceneRenderer().GetSettings().Tonemap == Quasar::Tonemapping::Aces);
}

TEST_CASE("The scene framebuffer takes the size of the target, or of the window, and the window receives the image")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    fixture.AddCamera({0.0f, 0.0f, 1.0f});
    fixture.GetSceneRenderer().SetSettings({.Background = {0.0f, 1.0f, 0.0f}, .Tonemap = Quasar::Tonemapping::None});
    const auto scene = [&fixture]() -> const Quasar::FramebufferSpecification& { return fixture.GetSceneRenderer().GetSceneFramebuffer().GetSpecification(); };
    CHECK(scene().Attachments.front() == Quasar::FramebufferFormat::Rgba16F);

    fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
    CHECK(scene().Width == 8);
    CHECK(scene().Height == 8);

    const Quasar::Scope<Quasar::Framebuffer> wide = fixture.GetContext().CreateFramebuffer({.Width = 16, .Height = 4});
    REQUIRE(wide != nullptr);
    fixture.GetSceneRenderer().Render(fixture.GetScene(), wide.get());
    CHECK(scene().Width == 16);
    CHECK(scene().Height == 4);

    fixture.GetContext().ClearWindow({1.0f, 0.0f, 0.0f, 1.0f});
    fixture.GetSceneRenderer().Render(fixture.GetScene());
    const glm::uvec2 window = fixture.GetContext().GetWindowSize();
    CHECK(scene().Width == window.x);
    CHECK(scene().Height == window.y);
    CHECK(IsNear(ReadWindowPixel(static_cast<int>(window.x) - 1, static_cast<int>(window.y) - 1), {0, 255, 0, 255}));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The scene renderer lights the scene with its point and spot lights, at their places in the world, and skips the ones out of view")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    Quasar::PipelineLibrary library(fixture.GetContext());
    REQUIRE(library.AddDefaults());
    const MaterialHandle lit = fixture.Own(library.CreateMaterial(Quasar::PipelineLibrary::BlinnPhong));
    fixture.GetMaterial(lit).SetFloat("Specular", 0.0f);
    fixture.AddQuad(lit);
    fixture.AddCamera({0.0f, 0.0f, 1.0f});
    const auto render = [&fixture]
    {
        fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
        return fixture.ReadColor(4, 4);
    };
    constexpr Color fullyLit{250, 250, 250, 255};

    const Entity holder = fixture.GetScene().CreateEntity("Holder");
    Entity lamp = fixture.GetScene().CreateEntity("Lamp");
    lamp.Get<TransformComponent>().Position = {0.0f, 0.0f, 1.0f};
    auto& bulb = lamp.Add<PointLightComponent>(PointLightComponent{.Intensity = 0.5f});
    REQUIRE(lamp.SetParent(holder, false));
    CHECK(IsNear(render(), {184, 184, 184, 255}));
    bulb.Intensity = 1.0f;
    CHECK(IsNear(render(), fullyLit));
    CHECK(fixture.GetSceneRenderer().GetStatistics().Lights == 1);
    CHECK(fixture.GetSceneRenderer().GetStatistics().VisibleLights == 1);
    holder.Get<TransformComponent>().Position = {0.0f, 0.0f, 20.0f};
    CHECK(IsNear(render(), Black));
    CHECK(fixture.GetSceneRenderer().GetStatistics().Lights == 1);
    CHECK(fixture.GetSceneRenderer().GetStatistics().VisibleLights == 0);

    const Entity rig = fixture.GetScene().CreateEntity("Rig");
    rig.Get<TransformComponent>().Rotation = glm::angleAxis(glm::radians(180.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    Entity torch = fixture.GetScene().CreateEntity("Torch");
    torch.Get<TransformComponent>() = {.Position = {0.0f, 0.0f, -1.0f}, .Rotation = glm::angleAxis(glm::radians(180.0f), glm::vec3(0.0f, 1.0f, 0.0f))};
    torch.Add<SpotLightComponent>();
    REQUIRE(torch.SetParent(rig, false));
    CHECK(IsNear(render(), fullyLit));
    CHECK(fixture.GetSceneRenderer().GetStatistics().Lights == 2);
    CHECK(fixture.GetSceneRenderer().GetStatistics().VisibleLights == 1);
    rig.Get<TransformComponent>().Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    CHECK(IsNear(render(), Black));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

namespace
{
    struct ShadowScene
    {
        explicit ShadowScene(Fixture& fixture) : Library(fixture.GetContext())
        {
            REQUIRE(Library.AddDefaults());
            Lit = fixture.Own(Library.CreateMaterial(Quasar::PipelineLibrary::BlinnPhong));
            fixture.GetMaterial(Lit).SetFloat("Specular", 0.0f);
            const glm::quat facingUp = glm::angleAxis(glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
            fixture.AddQuad(Lit, {.Rotation = facingUp, .Scale = glm::vec3(20.0f)});
            Occluder = fixture.AddQuad(Lit, {.Position = {0.0f, 3.0f, 0.0f}, .Rotation = facingUp, .Scale = glm::vec3(4.0f)});
            Camera = fixture.AddCamera({0.0f, 1.0f, 0.0f});
            Camera.Get<TransformComponent>().Rotation = facingUp;
            Sun = fixture.GetScene().CreateEntity("Sun");
            Sun.Get<TransformComponent>().Rotation = facingUp;
            Sun.Add<DirectionalLightComponent>(DirectionalLightComponent{.Ambient = 0.1f});
        }

        Quasar::PipelineLibrary Library;
        MaterialHandle Lit;
        Entity Occluder;
        Entity Camera;
        Entity Sun;
    };

    constexpr Color Shadowed{89, 89, 89, 255};
    constexpr Color White{255, 255, 255, 255};
}

TEST_CASE("The meshes hide the directional light from the surfaces behind them, even out of the view of the camera")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    const ShadowScene scene(fixture);
    const auto render = [&fixture](int x, int y)
    {
        fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
        return fixture.ReadColor(x, y);
    };

    CHECK(IsNear(render(4, 4), Shadowed, 3));
    CHECK(IsNear(render(1, 6), Shadowed, 3));
    CHECK(fixture.GetSceneRenderer().GetShadowMap().GetSpecification().Width == 2048);

    scene.Occluder.Get<TransformComponent>().Position.x = 30.0f;
    CHECK(IsNear(render(4, 4), White));
    scene.Occluder.Get<TransformComponent>().Position.x = 0.0f;

    scene.Occluder.Get<MeshRendererComponent>().CastShadows = false;
    CHECK(IsNear(render(4, 4), White));
    scene.Occluder.Get<MeshRendererComponent>().CastShadows = true;
    CHECK(IsNear(render(4, 4), Shadowed, 3));

    scene.Sun.Get<DirectionalLightComponent>().CastShadows = false;
    CHECK(IsNear(render(4, 4), White));
    scene.Sun.Get<DirectionalLightComponent>().CastShadows = true;
    CHECK(IsNear(render(4, 4), Shadowed, 3));

    Quasar::SceneRendererSettings settings = fixture.GetSceneRenderer().GetSettings();
    settings.Shadows.Enabled = false;
    fixture.GetSceneRenderer().SetSettings(settings);
    const Quasar::Scope<Quasar::Framebuffer> closest =
        fixture.GetContext().CreateFramebuffer({.Width = 1, .Height = 1, .Attachments = {Quasar::FramebufferFormat::Depth32F}});
    REQUIRE(closest != nullptr);
    closest->ClearDepthStencil(0.0f);
    closest->BindDepthTexture(Quasar::ShaderBindings::ShadowMap);
    CHECK(IsNear(render(4, 4), White));

    settings.Shadows = {.Resolution = 512};
    fixture.GetSceneRenderer().SetSettings(settings);
    CHECK(IsNear(render(4, 4), Shadowed, 3));
    CHECK(fixture.GetSceneRenderer().GetShadowMap().GetSpecification().Width == 512);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A surface lit at an angle does not shadow itself, and an orthographic camera also gets shadows")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    const ShadowScene scene(fixture);
    scene.Occluder.Get<TransformComponent>().Position.x = 30.0f;
    scene.Sun.Get<TransformComponent>().Rotation =
        glm::angleAxis(glm::radians(45.0f), glm::vec3(0.0f, 0.0f, 1.0f)) * glm::angleAxis(glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());

    for (const auto& [x, y] : {std::pair{1, 1}, std::pair{4, 4}, std::pair{6, 6}, std::pair{1, 6}, std::pair{6, 1}})
    {
        CAPTURE(x);
        CAPTURE(y);
        CHECK(IsNear(fixture.ReadColor(x, y), {232, 232, 232, 255}));
    }

    scene.Occluder.Get<TransformComponent>().Position.x = 0.0f;
    scene.Sun.Get<TransformComponent>().Rotation = glm::angleAxis(glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    scene.Camera.Get<CameraComponent>().Camera.SetOrthographic({.Height = 2.0f, .Near = 0.1f, .Far = 10.0f});
    fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
    CHECK(IsNear(fixture.ReadColor(4, 4), Shadowed, 3));
}

TEST_CASE("The shadow map moves by whole pixels when the camera moves or turns, so that the shadows do not shimmer")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    const ShadowScene scene(fixture);
    scene.Sun.Get<TransformComponent>().Rotation =
        glm::angleAxis(glm::radians(30.0f), glm::vec3(0.0f, 1.0f, 0.0f)) * glm::angleAxis(glm::radians(-60.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    const auto pixelOfOrigin = [&fixture]
    {
        fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
        const glm::vec4 clip = fixture.GetSceneRenderer().GetShadowViewProjection() * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
        return ((glm::vec2(clip) / clip.w) * 0.5f + 0.5f) * 2048.0f;
    };
    const glm::vec2 first = pixelOfOrigin();

    for (const glm::vec3& move : {glm::vec3(0.0137f, 0.0f, 0.0f), glm::vec3(0.0f, 0.021f, 0.0091f), glm::vec3(1.37f, 0.4f, -2.2f)})
    {
        CAPTURE(move.x);
        scene.Camera.Get<TransformComponent>().Position += move;
        scene.Camera.Get<TransformComponent>().Rotation = glm::angleAxis(0.013f, glm::vec3(0.0f, 1.0f, 0.0f)) * scene.Camera.Get<TransformComponent>().Rotation;
        const glm::vec2 moved = pixelOfOrigin();
        const glm::vec2 shift = moved - first;
        CHECK(std::abs(shift.x - std::round(shift.x)) < 0.01f);
        CHECK(std::abs(shift.y - std::round(shift.y)) < 0.01f);
    }
}

TEST_CASE("A surface lit at a grazing angle does not shadow itself, thanks to the biases")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    const ShadowScene scene(fixture);
    scene.Occluder.Get<TransformComponent>().Position.x = 30.0f;
    scene.Sun.Get<TransformComponent>().Rotation =
        glm::angleAxis(glm::radians(80.0f), glm::vec3(0.0f, 0.0f, 1.0f)) * glm::angleAxis(glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    fixture.GetSceneRenderer().SetSettings({.Tonemap = Quasar::Tonemapping::None, .Shadows = {.Resolution = 128}});
    const auto lowest = [&fixture]
    {
        fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
        int value = 255;
        for (int y = 0; y < 8; ++y)
        {
            for (int x = 0; x < 8; ++x)
            {
                value = std::min(value, fixture.ReadColor(x, y)[0]);
            }
        }
        return value;
    };

    CHECK(lowest() > 130);

    fixture.GetSceneRenderer().SetSettings({.Tonemap = Quasar::Tonemapping::None, .Shadows = {.Resolution = 128, .DepthBias = 0.0f, .NormalBias = 0.0f}});
    CHECK(lowest() < 125);

    fixture.GetSceneRenderer().SetSettings({.Tonemap = Quasar::Tonemapping::None, .Shadows = {.Resolution = 128, .DepthBias = 0.03f, .NormalBias = 0.0f}});
    CHECK(lowest() > 130);
}

TEST_CASE("The shadow map covers the view only up to the shadow distance, and the surfaces beyond it are lit")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    const ShadowScene scene(fixture);
    fixture.GetSceneRenderer().SetSettings({.Tonemap = Quasar::Tonemapping::None, .Shadows = {.Distance = 3.0f}});
    const auto isOnMap = [&fixture](const glm::vec3& point)
    {
        fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
        const glm::vec4 clip = fixture.GetSceneRenderer().GetShadowViewProjection() * glm::vec4(point, 1.0f);
        return std::abs(clip.x / clip.w) <= 1.0f && std::abs(clip.y / clip.w) <= 1.0f;
    };

    CHECK(isOnMap({0.0f, 0.0f, 0.0f}));
    CHECK_FALSE(isOnMap({10.0f, 0.0f, 0.0f}));
    scene.Camera.Get<CameraComponent>().Camera.SetOrthographic({.Height = 2.0f, .Near = 0.1f, .Far = 1000.0f});
    CHECK(isOnMap({0.0f, 0.0f, 0.0f}));
    CHECK_FALSE(isOnMap({10.0f, 0.0f, 0.0f}));

    scene.Camera.Get<CameraComponent>().Camera.SetPerspective({.VerticalFov = glm::radians(90.0f), .Near = 0.1f, .Far = 10.0f});
    scene.Occluder.Get<TransformComponent>().Position.x = 30.0f;
    fixture.GetScene().ForEach<MeshRendererComponent, TransformComponent>(
        [](Entity /*entity*/, const MeshRendererComponent& /*renderer*/, TransformComponent& transform)
        {
            if (transform.Scale.x == 20.0f)
            {
                transform.Position.y = -6.0f;
            }
        });
    fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
    CHECK(IsNear(fixture.ReadColor(4, 4), White));
}

TEST_CASE("The shadows have soft edges, over a few pixels of the shadow map")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    const ShadowScene scene(fixture);
    scene.Camera.Get<TransformComponent>().Position.x = 2.0f;
    fixture.GetSceneRenderer().SetSettings({.Tonemap = Quasar::Tonemapping::None, .Shadows = {.Resolution = 32, .Distance = 3.0f}});
    const Quasar::Scope<Quasar::Framebuffer> wide = fixture.GetContext().CreateFramebuffer({.Width = 64, .Height = 64});
    REQUIRE(wide != nullptr);

    fixture.GetSceneRenderer().Render(fixture.GetScene(), wide.get());
    std::vector<std::uint8_t> row(std::size_t{64} * 4);
    wide->Bind();
    glReadPixels(0, 32, 64, 1, GL_RGBA, GL_UNSIGNED_BYTE, row.data());
    wide->Unbind();

    int between = 0;
    for (std::size_t x = 0; x < 64; ++x)
    {
        between += row[x * 4] > Shadowed[0] + 10 && row[x * 4] < 245 ? 1 : 0;
    }
    CAPTURE(between);
    CHECK(between >= 10);
    CHECK(row[0] < Shadowed[0] + 10);
    CHECK(row[std::size_t{63} * 4] > 245);
}

TEST_CASE("Several samples per pixel smooth the edges of the meshes, up to the limit of the GPU")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    const MaterialHandle white = fixture.CreateColor(glm::vec4(1.0f));
    fixture.AddQuad(white, {.Rotation = glm::angleAxis(glm::radians(30.0f), glm::vec3(0.0f, 0.0f, 1.0f)), .Scale = glm::vec3(1.2f)});
    fixture.AddCamera({0.0f, 0.0f, 1.0f});
    const auto partlyCovered = [&fixture](std::uint32_t samples)
    {
        fixture.GetSceneRenderer().SetSettings({.Background = glm::vec3(0.0f), .Tonemap = Quasar::Tonemapping::None, .Samples = samples});
        fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
        int count = 0;
        for (int y = 0; y < 8; ++y)
        {
            for (int x = 0; x < 8; ++x)
            {
                const int red = fixture.ReadColor(x, y)[0];
                count += red > 10 && red < 245 ? 1 : 0;
            }
        }
        return count;
    };
    const std::uint32_t limit = fixture.GetContext().GetMaxSamples();

    CHECK(partlyCovered(1) == 0);
    CHECK(fixture.GetSceneRenderer().GetSceneFramebuffer().GetSpecification().Samples == 1);
    CHECK(partlyCovered(0) == 0);
    CHECK(fixture.GetSceneRenderer().GetSceneFramebuffer().GetSpecification().Samples == 1);
    if (limit >= 4)
    {
        CHECK(partlyCovered(4) > 4);
        CHECK(fixture.GetSceneRenderer().GetSceneFramebuffer().GetSpecification().Samples == 4);
    }
    CHECK(partlyCovered(1000) > 0);
    CHECK(fixture.GetSceneRenderer().GetSceneFramebuffer().GetSpecification().Samples == limit);
    CHECK(fixture.GetSceneRenderer().GetSettings().Samples == 1000);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The ambient occlusion darkens the ambient light where surfaces meet, and the direct lights only when asked")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    Quasar::PipelineLibrary library(fixture.GetContext());
    REQUIRE(library.AddDefaults());
    const MaterialHandle lit = fixture.Own(library.CreateMaterial(Quasar::PipelineLibrary::BlinnPhong));
    fixture.GetMaterial(lit).SetFloat("Specular", 0.0f);
    const glm::quat facingUp = glm::angleAxis(glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    fixture.AddQuad(lit, {.Rotation = facingUp, .Scale = glm::vec3(20.0f)});
    fixture.AddQuad(lit, {.Position = {0.0f, 1.0f, 0.0f}, .Scale = glm::vec3(2.0f)});
    Entity camera = fixture.AddCamera({0.0f, 1.5f, 2.5f});
    camera.Get<CameraComponent>().Camera.SetViewportSize(64, 64);
    camera.Get<TransformComponent>().Rotation =
        glm::quatLookAtRH(glm::normalize(glm::vec3(0.0f, 0.3f, 0.0f) - glm::vec3(0.0f, 1.5f, 2.5f)), {0.0f, 1.0f, 0.0f});
    Entity sun = fixture.GetScene().CreateEntity("Sun");
    auto& light = sun.Add<DirectionalLightComponent>(DirectionalLightComponent{.Ambient = 1.0f});
    sun.Get<TransformComponent>().Rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    const Quasar::Scope<Quasar::Framebuffer> target = fixture.GetContext().CreateFramebuffer({.Width = 64, .Height = 64});
    REQUIRE(target != nullptr);
    const Quasar::Camera& view = camera.Get<CameraComponent>().Camera;
    const auto render = [&](const Quasar::AmbientOcclusionSettings& occlusion, const glm::vec3& point)
    {
        fixture.GetSceneRenderer().SetSettings({.Tonemap = Quasar::Tonemapping::None, .Shadows = {.Enabled = false}, .AmbientOcclusion = occlusion});
        fixture.GetSceneRenderer().Render(fixture.GetScene(), target.get());
        Quasar::Camera placed = view;
        placed.SetPosition(camera.Get<TransformComponent>().Position);
        placed.SetOrientation(camera.Get<TransformComponent>().Rotation);
        const glm::vec4 clip = placed.GetViewProjection() * glm::vec4(point, 1.0f);
        const glm::vec2 pixel = (glm::vec2(clip) / clip.w * 0.5f + 0.5f) * 64.0f;
        return TestHelpers::ReadColor(*target, static_cast<int>(pixel.x), 63 - static_cast<int>(pixel.y))[0];
    };
    const glm::vec3 crease(0.0f, 0.0f, 0.08f);
    const glm::vec3 open(0.0f, 0.0f, 1.6f);

    const int ambient = render({.Enabled = false}, open);
    CHECK(ambient > 200);
    CHECK(std::abs(render({.Enabled = false}, crease) - ambient) <= 2);
    CHECK(render({.HalfResolution = false}, crease) < ambient - 20);
    CHECK(std::abs(render({.HalfResolution = false}, open) - ambient) <= 3);
    CHECK(render({}, crease) < ambient - 15);
    CHECK(std::abs(render({}, open) - ambient) <= 3);
    CHECK(std::abs(render({.Enabled = false}, crease) - ambient) <= 2);

    light.Ambient = 0.0f;
    sun.Get<TransformComponent>().Rotation = facingUp;
    const int direct = render({.Enabled = false}, crease);
    CHECK(direct > 200);
    CHECK(std::abs(render({.DirectLightingStrength = 0.0f}, crease) - direct) <= 2);
    CHECK(render({.HalfResolution = false, .DirectLightingStrength = 1.0f}, crease) < direct - 20);
    CHECK(render({.DirectLightingStrength = 3.0f}, crease) == render({.DirectLightingStrength = 1.0f}, crease));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The ambient occlusion sees the sides of the meshes that their materials draw, and only them")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    Quasar::PipelineLibrary library(fixture.GetContext());
    REQUIRE(library.AddDefaults());
    const MaterialHandle lit = fixture.Own(library.CreateMaterial(Quasar::PipelineLibrary::BlinnPhong));
    fixture.GetMaterial(lit).SetFloat("Specular", 0.0f);
    const Quasar::Scope<Quasar::Pipeline> twoSidedPipeline = fixture.GetContext().CreatePipeline(
        {.Shader = fixture.GetMaterial(lit).GetSpecification().Pipeline->GetSpecification().Shader, .Culling = Quasar::CullMode::None});
    REQUIRE(twoSidedPipeline != nullptr);
    Quasar::MaterialSpecification twoSidedSpecification = fixture.GetMaterial(lit).GetSpecification();
    twoSidedSpecification.Pipeline = twoSidedPipeline.get();
    const MaterialHandle twoSided = fixture.Own(Quasar::Material::Create(fixture.GetContext(), twoSidedSpecification));
    fixture.GetMaterial(twoSided).SetFloat("Specular", 0.0f);

    const glm::quat facingUp = glm::angleAxis(glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    fixture.AddQuad(lit, {.Rotation = facingUp, .Scale = glm::vec3(20.0f)});
    const Entity wall = fixture.AddQuad(
        lit, {.Position = {0.0f, 1.0f, 0.0f}, .Rotation = glm::angleAxis(glm::radians(180.0f), glm::vec3(0.0f, 1.0f, 0.0f)), .Scale = glm::vec3(2.0f)});
    Entity camera = fixture.AddCamera({0.0f, 1.5f, 2.5f});
    camera.Get<CameraComponent>().Camera.SetViewportSize(64, 64);
    camera.Get<TransformComponent>().Rotation =
        glm::quatLookAtRH(glm::normalize(glm::vec3(0.0f, 0.3f, 0.0f) - glm::vec3(0.0f, 1.5f, 2.5f)), {0.0f, 1.0f, 0.0f});
    Entity sun = fixture.GetScene().CreateEntity("Sun");
    sun.Add<DirectionalLightComponent>(DirectionalLightComponent{.Ambient = 1.0f});
    sun.Get<TransformComponent>().Rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    const Quasar::Scope<Quasar::Framebuffer> target = fixture.GetContext().CreateFramebuffer({.Width = 64, .Height = 64});
    REQUIRE(target != nullptr);
    const Quasar::Camera& view = camera.Get<CameraComponent>().Camera;
    const auto render = [&](bool occlusion)
    {
        fixture.GetSceneRenderer().SetSettings(
            {.Tonemap = Quasar::Tonemapping::None, .Shadows = {.Enabled = false}, .AmbientOcclusion = {.Enabled = occlusion, .HalfResolution = false}});
        fixture.GetSceneRenderer().Render(fixture.GetScene(), target.get());
        Quasar::Camera placed = view;
        placed.SetPosition(camera.Get<TransformComponent>().Position);
        placed.SetOrientation(camera.Get<TransformComponent>().Rotation);
        const glm::vec4 clip = placed.GetViewProjection() * glm::vec4(0.0f, 0.0f, 0.08f, 1.0f);
        const glm::vec2 pixel = (glm::vec2(clip) / clip.w * 0.5f + 0.5f) * 64.0f;
        return TestHelpers::ReadColor(*target, static_cast<int>(pixel.x), 63 - static_cast<int>(pixel.y))[0];
    };

    const int ambient = render(false);
    CHECK(ambient > 200);
    CHECK(std::abs(render(true) - ambient) <= 3);

    wall.Get<MeshRendererComponent>().Material = twoSided;
    CHECK(render(true) < ambient - 20);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

namespace
{
    MaterialHandle CreateHalfCutout(Fixture& fixture, std::string_view pipeline, Quasar::Texture2D& texture)
    {
        const MaterialHandle material = fixture.Own(fixture.GetPipelines().CreateMaterial(pipeline));
        fixture.GetMaterial(material).SetTexture("Texture", &texture);
        fixture.GetMaterial(material).SetFloat("AlphaCutoff", 0.5f);
        return material;
    }

    Quasar::Scope<Quasar::Texture2D> CreateHalfTransparent(Quasar::GraphicsContext& context)
    {
        constexpr std::array<std::uint8_t, 8> pixels{255, 255, 255, 0, 255, 255, 255, 255};
        Quasar::Scope<Quasar::Texture2D> texture = context.CreateTexture2D(
            {.Width = 2, .Height = 1, .Format = Quasar::TextureFormat::Rgba8, .Filter = Quasar::TextureFilter::Nearest, .Mipmaps = false},
            std::as_bytes(std::span(pixels)));
        REQUIRE(texture != nullptr);
        return texture;
    }
}

TEST_CASE("With several samples per pixel, the edges of the cut out materials are partly covered instead of jagged")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    REQUIRE(fixture.GetPipelines().AddDefaults());
    std::array<std::uint8_t, 32> pixels{};
    for (std::size_t texel = 0; texel < 8; ++texel)
    {
        std::fill_n(pixels.begin() + static_cast<std::ptrdiff_t>(texel * 4), 3, std::uint8_t{255});
        pixels.at((texel * 4) + 3) = static_cast<std::uint8_t>(texel * 255 / 7);
    }
    const Quasar::Scope<Quasar::Texture2D> ramp = fixture.GetContext().CreateTexture2D(
        {.Width = 8, .Height = 1, .Format = Quasar::TextureFormat::Rgba8, .Wrap = Quasar::TextureWrap::ClampToEdge, .Mipmaps = false},
        std::as_bytes(std::span(pixels)));
    REQUIRE(ramp != nullptr);
    const MaterialHandle leaves = fixture.Own(fixture.GetPipelines().CreateMaterial(Quasar::PipelineLibrary::Pbr));
    Quasar::Material& material = fixture.GetMaterial(leaves);
    material.SetTexture("Texture", ramp.get());
    material.SetVec4("Color", {0.0f, 0.0f, 0.0f, 1.0f});
    material.SetVec3("Emissive", glm::vec3(1.0f));
    material.SetFloat("AlphaCutoff", 0.45f);
    fixture.AddQuad(leaves, {.Scale = glm::vec3(2.0f)});
    Quasar::Camera camera = Fixture::CreateCamera();
    camera.SetPosition({0.0f, 0.0f, 1.0f});
    const auto render = [&](std::uint32_t samples)
    {
        fixture.GetSceneRenderer().SetSettings({.Background = glm::vec3(0.0f),
                                                .Tonemap = Quasar::Tonemapping::None,
                                                .Shadows = {.Enabled = false},
                                                .AmbientOcclusion = {.Enabled = false},
                                                .Samples = samples});
        fixture.Clear();
        fixture.GetSceneRenderer().Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());
        fixture.GetContext().EndFrame();
        std::array<int, 8> row{};
        for (int x = 0; x < 8; ++x)
        {
            row.at(static_cast<std::size_t>(x)) = fixture.ReadColor(x, 4)[0];
        }
        return row;
    };

    const std::array<int, 8> jagged = render(1);
    CHECK(jagged[0] < 5);
    CHECK(jagged[3] < 5);
    CHECK(jagged[4] > 250);
    CHECK(jagged[7] > 250);
    const std::array<int, 8> smooth = render(4);
    CHECK(smooth[0] < 5);
    CHECK(smooth[3] > 20);
    CHECK(smooth[3] < 235);
    CHECK(smooth[4] > 250);
    CHECK(smooth[7] > 250);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The cut out materials leave the pixels that they do not draw out of the shadows")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    REQUIRE(fixture.GetPipelines().AddDefaults());
    const ShadowScene scene(fixture);
    const Quasar::Scope<Quasar::Texture2D> texture = CreateHalfTransparent(fixture.GetContext());
    const MaterialHandle leaves = CreateHalfCutout(fixture, Quasar::PipelineLibrary::PbrDoubleSided, *texture);
    scene.Occluder.Get<MeshRendererComponent>().Material = leaves;
    const auto render = [&fixture](int x, int y)
    {
        fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
        return fixture.ReadColor(x, y);
    };

    CHECK(IsNear(render(1, 4), White));
    CHECK(IsNear(render(6, 4), Shadowed, 3));
    CHECK(fixture.GetSceneRenderer().GetStatistics().ShadowCasters == 2);

    fixture.GetMaterial(leaves).SetFloat("AlphaCutoff", 0.0f);
    CHECK(IsNear(render(1, 4), Shadowed, 3));
    CHECK(IsNear(render(6, 4), Shadowed, 3));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The cut out materials leave the pixels that they do not draw out of the ambient occlusion")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    REQUIRE(fixture.GetPipelines().AddDefaults());
    const MaterialHandle lit = fixture.Own(fixture.GetPipelines().CreateMaterial(Quasar::PipelineLibrary::BlinnPhong));
    fixture.GetMaterial(lit).SetFloat("Specular", 0.0f);
    const Quasar::Scope<Quasar::Texture2D> texture = CreateHalfTransparent(fixture.GetContext());
    const MaterialHandle leaves = CreateHalfCutout(fixture, Quasar::PipelineLibrary::Pbr, *texture);

    fixture.AddQuad(lit, {.Rotation = glm::angleAxis(glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f)), .Scale = glm::vec3(20.0f)});
    fixture.AddQuad(leaves, {.Position = {0.0f, 1.0f, 0.0f}, .Scale = glm::vec3(2.0f)});
    const Entity camera = fixture.AddCamera({0.0f, 1.5f, 2.5f});
    camera.Get<CameraComponent>().Camera.SetViewportSize(64, 64);
    camera.Get<TransformComponent>().Rotation =
        glm::quatLookAtRH(glm::normalize(glm::vec3(0.0f, 0.3f, 0.0f) - glm::vec3(0.0f, 1.5f, 2.5f)), {0.0f, 1.0f, 0.0f});
    Entity sun = fixture.GetScene().CreateEntity("Sun");
    sun.Add<DirectionalLightComponent>(DirectionalLightComponent{.Ambient = 1.0f});
    sun.Get<TransformComponent>().Rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    const Quasar::Scope<Quasar::Framebuffer> target = fixture.GetContext().CreateFramebuffer({.Width = 64, .Height = 64});
    REQUIRE(target != nullptr);
    Quasar::Camera view = camera.Get<CameraComponent>().Camera;
    view.SetPosition(camera.Get<TransformComponent>().Position);
    view.SetOrientation(camera.Get<TransformComponent>().Rotation);
    const auto render = [&](bool occlusion, float x)
    {
        fixture.GetSceneRenderer().SetSettings(
            {.Tonemap = Quasar::Tonemapping::None, .Shadows = {.Enabled = false}, .AmbientOcclusion = {.Enabled = occlusion, .HalfResolution = false}});
        fixture.GetSceneRenderer().Render(fixture.GetScene(), target.get());
        const glm::vec4 clip = view.GetViewProjection() * glm::vec4(x, 0.0f, 0.08f, 1.0f);
        const glm::vec2 pixel = (glm::vec2(clip) / clip.w * 0.5f + 0.5f) * 64.0f;
        return TestHelpers::ReadColor(*target, static_cast<int>(pixel.x), 63 - static_cast<int>(pixel.y))[0];
    };

    const int ambient = render(false, -0.5f);
    CHECK(ambient > 200);
    CHECK(std::abs(render(true, -0.5f) - ambient) <= 3);
    CHECK(render(true, 0.5f) < ambient - 20);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The fog volume is dark in the shadows of the directional light, unless the settings turn the volume off")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    const ShadowScene scene(fixture);
    fixture.GetMaterial(scene.Lit).SetVec4("Color", {0.0f, 0.0f, 0.0f, 1.0f});
    scene.Occluder.Get<TransformComponent>().Position.x = -2.0f;
    fixture.GetScene().CreateEntity("Fog").Add<FogComponent>(FogComponent{.Density = 2.0f, .Falloff = 0.0f, .SunScattering = 1.0f, .Anisotropy = 0.0f});
    const auto render = [&fixture](bool volume)
    {
        Quasar::SceneRendererSettings settings = fixture.GetSceneRenderer().GetSettings();
        settings.FogVolume.Enabled = volume;
        fixture.GetSceneRenderer().SetSettings(settings);
        fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
        return std::pair(fixture.ReadColor(1, 4)[0], fixture.ReadColor(6, 4)[0]);
    };

    const auto [shadowed, lit] = render(true);
    CHECK(lit > 230);
    CHECK(shadowed < 110);
    const auto [left, right] = render(false);
    CHECK(left > 230);
    CHECK(std::abs(left - right) <= 3);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The scene renderer blends the frames of its fog volume, which smooths the edges of the shadows in the fog")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    const ShadowScene scene(fixture);
    fixture.GetMaterial(scene.Lit).SetVec4("Color", {0.0f, 0.0f, 0.0f, 1.0f});
    const float angle = glm::radians(30.0f);
    auto& occluder = scene.Occluder.Get<TransformComponent>();
    occluder.Position = {-20.0f * std::cos(angle), 9.0f, 20.0f * std::sin(angle)};
    occluder.Rotation = glm::angleAxis(angle, glm::vec3(0.0f, 1.0f, 0.0f)) * occluder.Rotation;
    occluder.Scale = glm::vec3(40.0f);
    scene.Camera.Get<TransformComponent>().Position.y = 7.0f;
    scene.Camera.Get<CameraComponent>().Camera.SetViewportSize(320, 180);
    fixture.GetScene().CreateEntity("Fog").Add<FogComponent>(FogComponent{.Density = 0.15f, .Falloff = 0.0f, .SunScattering = 1.0f, .Anisotropy = 0.0f});
    const Quasar::Scope<Quasar::Framebuffer> target = fixture.GetContext().CreateFramebuffer({.Width = 320, .Height = 180});
    REQUIRE(target != nullptr);
    const auto render = [&]
    {
        fixture.GetSceneRenderer().Render(fixture.GetScene(), target.get());
        fixture.GetContext().EndFrame();
    };
    const auto getStairs = [&target]
    {
        std::vector<glm::vec2> crossings;
        for (int y = 40; y < 140; ++y)
        {
            for (int x = 60; x < 259; ++x)
            {
                const float left = static_cast<float>(TestHelpers::ReadColor(*target, x, y)[0]);
                const float right = static_cast<float>(TestHelpers::ReadColor(*target, x + 1, y)[0]);
                if ((left - 128.0f) * (right - 128.0f) <= 0.0f && left != right)
                {
                    crossings.emplace_back(static_cast<float>(x) + ((128.0f - left) / (right - left)), static_cast<float>(y));
                    break;
                }
            }
        }
        REQUIRE(crossings.size() > 50);
        glm::vec2 mean(0.0f);
        for (const glm::vec2& crossing : crossings)
        {
            mean += crossing / static_cast<float>(crossings.size());
        }
        float covariance = 0.0f;
        float variance = 0.0f;
        for (const glm::vec2& crossing : crossings)
        {
            covariance += (crossing.x - mean.x) * (crossing.y - mean.y);
            variance += (crossing.y - mean.y) * (crossing.y - mean.y);
        }
        const float slope = covariance / variance;
        float stairs = 0.0f;
        for (const glm::vec2& crossing : crossings)
        {
            stairs = std::max(stairs, std::abs(crossing.x - (mean.x + (slope * (crossing.y - mean.y)))));
        }
        return stairs;
    };

    render();
    const float alone = getStairs();
    for (int frame = 0; frame < 48; ++frame)
    {
        render();
    }
    const float blended = getStairs();
    CHECK(alone > 0.3f);
    CHECK(blended < 0.6f * alone);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The scene renderer measures each of its steps, from the culling to the post-processing, with the lights and the fog volume")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    const ShadowScene scene(fixture);
    Quasar::FrameProfiler& profiler = fixture.GetContext().GetProfiler();
    profiler.SetEnabled(true);
    REQUIRE(fixture.GetSceneRenderer().GetPostProcessing().Add(Quasar::Bloom::Create(fixture.GetContext())) != nullptr);
    fixture.GetScene().CreateEntity("Lamp").Add<PointLightComponent>(PointLightComponent{.Range = 2.0f});
    fixture.GetScene().CreateEntity("Fog").Add<FogComponent>();

    for (std::size_t frame = 0; frame <= Quasar::FrameProfiler::FramesInFlight && profiler.GetTimings().empty(); ++frame)
    {
        profiler.BeginFrame();
        fixture.GetSceneRenderer().Render(fixture.GetScene(), &fixture.GetFramebuffer());
        profiler.EndFrame();
        glFinish();
    }

    std::vector<std::pair<std::string, std::uint32_t>> sections;
    for (const Quasar::SectionTiming& timing : profiler.GetTimings())
    {
        sections.emplace_back(timing.Name, timing.Depth);
        CHECK(timing.GpuMilliseconds >= 0.0);
    }
    const std::vector<std::pair<std::string, std::uint32_t>> expected{
        {"Gather and cull", 0}, {"Sort and batch", 0},    {"Shadows", 0}, {"Depth prepass", 0}, {"Ambient occlusion", 0}, {"Occlusion", 1},       {"Blur", 1},
        {"Upsample", 1},        {"Occlusion culling", 0}, {"Scene", 0},   {"Light culling", 1}, {"Fog volume", 1},        {"Post-processing", 0}, {"Bloom", 1},
        {"Tone mapping", 1}};
    CHECK(sections == expected);
    CHECK(profiler.GetFrameGpuMilliseconds() > 0.0);
    profiler.SetEnabled(false);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
}

TEST_CASE("The sky is drawn behind the meshes instead of the background, by its intensity, and turns with its entity")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    const Quasar::Scope<Quasar::Texture2D> panorama = TestHelpers::CreatePanorama(
        context, {8, 4}, [](glm::uvec2 pixel) { return pixel.x < 4 ? glm::vec4(1.0f, 0.0f, 0.0f, 1.0f) : glm::vec4(0.0f, 0.0f, 1.0f, 1.0f); });
    const Quasar::AssetHandle<Quasar::Environment> environment = fixture.GetAssets().Add(Quasar::Environment::FromPanorama(context, *panorama, 16));
    REQUIRE(environment.IsValid());
    Entity sky = fixture.GetScene().CreateEntity("Sky");
    sky.Add<Quasar::SkyboxComponent>(Quasar::SkyboxComponent{.Map = environment});
    const glm::quat towardCamera = glm::angleAxis(glm::radians(-90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    fixture.AddQuad(fixture.GetRed(), {.Position = {2.0f, 0.0f, 0.0f}, .Rotation = towardCamera});
    Quasar::Camera camera = Fixture::CreateCamera();
    camera.SetPosition({0.0f, 0.0f, 0.0f});
    camera.LookAt({1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
    const auto render = [&]
    {
        fixture.GetSceneRenderer().Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());
        context.EndFrame();
    };

    render();
    CHECK(IsNear(fixture.ReadColor(4, 4), Red));
    CHECK(IsNear(fixture.ReadColor(0, 0), Blue));
    CHECK(IsNear(fixture.ReadColor(7, 7), Blue));

    sky.Get<Quasar::SkyboxComponent>().Intensity = 0.5f;
    render();
    CHECK(IsNear(fixture.ReadColor(0, 0), {0, 0, 188, 255}, 2));

    sky.Get<Quasar::SkyboxComponent>().Intensity = 1.0f;
    sky.Get<TransformComponent>().Rotation = glm::angleAxis(glm::radians(180.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    render();
    CHECK(IsNear(fixture.ReadColor(0, 0), Red));
    CHECK(IsNear(fixture.ReadColor(4, 4), Red));

    Quasar::FrameProfiler& profiler = context.GetProfiler();
    profiler.SetEnabled(true);
    for (std::size_t frame = 0; frame <= Quasar::FrameProfiler::FramesInFlight && profiler.GetTimings().empty(); ++frame)
    {
        profiler.BeginFrame();
        render();
        profiler.EndFrame();
        glFinish();
    }
    CHECK(std::ranges::any_of(profiler.GetTimings(), [](const Quasar::SectionTiming& timing) { return timing.Name == "Sky" && timing.Depth == 0; }));
    profiler.SetEnabled(false);

    sky.Get<Quasar::SkyboxComponent>().Map = {};
    render();
    CHECK(IsNear(fixture.ReadColor(0, 0), Black));
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The fog of a FogComponent hides the meshes and the sky, from the height of its entity")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    const Quasar::Scope<Quasar::Texture2D> panorama = TestHelpers::CreatePanorama(context, {8, 4}, [](glm::uvec2 /*pixel*/) { return glm::vec4(1.0f); });
    const Quasar::AssetHandle<Quasar::Environment> environment = fixture.GetAssets().Add(Quasar::Environment::FromPanorama(context, *panorama, 16));
    REQUIRE(environment.IsValid());
    fixture.GetScene().CreateEntity("Sky").Add<Quasar::SkyboxComponent>(Quasar::SkyboxComponent{.Map = environment});
    const MaterialHandle green = fixture.CreateColor({0.0f, 1.0f, 0.0f, 1.0f});
    fixture.AddQuad(green, {.Position = {2.0f, 0.0f, 0.0f}, .Rotation = glm::angleAxis(glm::radians(-90.0f), glm::vec3(0.0f, 1.0f, 0.0f))});
    Entity fog = fixture.GetScene().CreateEntity("Fog");
    fog.Get<TransformComponent>().Position.y = -50.0f;
    fog.Add<FogComponent>(FogComponent{.Color = {1.0f, 0.0f, 0.0f}, .Density = 100.0f, .Falloff = 1.0f, .SunScattering = 0.0f});
    Quasar::Camera camera = Fixture::CreateCamera();
    camera.LookAt({1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
    const auto render = [&]
    {
        fixture.GetSceneRenderer().Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());
        context.EndFrame();
    };

    render();
    CHECK(IsNear(fixture.ReadColor(4, 4), {0, 255, 0, 255}));
    CHECK(IsNear(fixture.ReadColor(0, 0), {255, 255, 255, 255}));

    fog.Get<TransformComponent>().Position.y = 0.0f;
    render();
    CHECK(IsNear(fixture.ReadColor(4, 4), Red));
    CHECK(IsNear(fixture.ReadColor(0, 0), Red));

    fog.Get<FogComponent>().Density = 1.0f;
    camera.LookAt({0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f});
    render();
    const Color straightUp = fixture.ReadColor(4, 4);
    CHECK(IsNear(straightUp, {255, 165, 165, 255}, 4));
    CHECK(fixture.ReadColor(0, 0)[1] < straightUp[1]);

    fog.Remove<FogComponent>();
    render();
    CHECK(IsNear(fixture.ReadColor(4, 4), {255, 255, 255, 255}));
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The scene renderer bakes its light probes once, and again when they change or when asked")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    fixture.AddQuad(fixture.GetRed());
    fixture.GetSceneRenderer().SetSettings({.LightProbes = {.AutomaticVolume = false, .FrameBudget = 0.0f}});
    Quasar::Camera camera = Fixture::CreateCamera();
    camera.SetPosition({0.0f, 0.0f, 1.0f});
    const auto render = [&]
    {
        fixture.GetSceneRenderer().Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());
        fixture.GetContext().EndFrame();
        return fixture.GetSceneRenderer().GetStatistics().BakedProbes;
    };

    CHECK(render() == 0);
    CHECK(fixture.GetSceneRenderer().GetIrradianceVolume() == nullptr);
    Entity volume = fixture.GetScene().CreateEntity("Volume");
    volume.Get<TransformComponent>().Scale = glm::vec3(4.0f);
    volume.Add<Quasar::IrradianceVolumeComponent>(Quasar::IrradianceVolumeComponent{.Resolution = {2, 1, 1}, .Bounces = 1});
    CHECK(render() == 2);
    REQUIRE(fixture.GetSceneRenderer().GetIrradianceVolume() != nullptr);
    CHECK(fixture.GetSceneRenderer().GetIrradianceVolume()->IsBaked());
    CHECK(fixture.GetSceneRenderer().GetIrradianceVolume()->GetBounds() == Quasar::BoundingBox{.Min = glm::vec3(-2.0f), .Max = glm::vec3(2.0f)});
    CHECK(render() == 0);

    volume.Get<TransformComponent>().Position.x = 1.0f;
    CHECK(render() == 2);
    volume.Get<Quasar::IrradianceVolumeComponent>().Bounces = 3;
    CHECK(render() == 6);
    fixture.GetSceneRenderer().BakeLightProbes();
    CHECK(render() == 6);
    CHECK(render() == 0);

    Entity probe = fixture.GetScene().CreateEntity("Probe");
    probe.Add<Quasar::ReflectionProbeComponent>();
    CHECK(render() == 7);
    CHECK(fixture.GetSceneRenderer().GetReflectionProbes().GetProbes().size() == 1);
    volume.Remove<Quasar::IrradianceVolumeComponent>();
    CHECK(render() == 1);
    CHECK(fixture.GetSceneRenderer().GetIrradianceVolume() == nullptr);
    probe.Remove<Quasar::ReflectionProbeComponent>();
    CHECK(render() == 0);
    CHECK(fixture.GetSceneRenderer().GetReflectionProbes().GetProbes().empty());
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("Without a volume, the scene renderer covers its meshes with probes over several frames, and keeps their grid while they stay in it")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    const Entity quad = fixture.AddQuad(fixture.GetRed(), {.Scale = glm::vec3(3.0f)});
    fixture.GetSceneRenderer().SetSettings({.LightProbes = {.FrameBudget = 1e-6f}});
    Quasar::Camera camera = Fixture::CreateCamera();
    camera.SetPosition({0.0f, 0.0f, 1.0f});
    Quasar::SceneRenderer& renderer = fixture.GetSceneRenderer();
    const auto render = [&]
    {
        renderer.Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());
        fixture.GetContext().EndFrame();
        return renderer.GetStatistics().BakedProbes;
    };

    const Quasar::IrradianceGrid grid = Quasar::IrradianceVolume::Cover({.Min = {-1.5f, -1.5f, 0.0f}, .Max = {1.5f, 1.5f, 0.0f}}, 2.0f);
    REQUIRE(grid.Resolution == glm::uvec3(2, 2, 1));
    for (int frame = 0; frame < 8; ++frame)
    {
        CAPTURE(frame);
        CHECK(renderer.GetIrradianceVolume() == nullptr);
        CHECK(render() == 1);
        CHECK(renderer.IsBakingLightProbes() == (frame < 7));
    }
    REQUIRE(renderer.GetIrradianceVolume() != nullptr);
    CHECK(renderer.GetIrradianceVolume()->GetBounds() == grid.Bounds);
    CHECK(renderer.GetIrradianceVolume()->GetResolution() == grid.Resolution);
    CHECK(render() == 0);

    quad.Get<TransformComponent>().Position.x = 0.3f;
    CHECK(render() == 0);
    quad.Get<TransformComponent>() = {.Position = {1.0f, 1.0f, 0.0f}, .Scale = glm::vec3(1.8f)};
    CHECK(render() == 0);
    quad.Get<TransformComponent>().Position.x = 1.3f;
    CHECK(render() == 1);
    CHECK(renderer.IsBakingLightProbes());
    REQUIRE(renderer.GetIrradianceVolume() != nullptr);
    CHECK(renderer.GetIrradianceVolume()->GetBounds() == grid.Bounds);

    renderer.SetSettings({.LightProbes = {.AutomaticVolume = false}});
    CHECK(render() == 0);
    CHECK_FALSE(renderer.IsBakingLightProbes());
    CHECK(renderer.GetIrradianceVolume() == nullptr);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("Baked light probes darken a closed room that the sky lit, also without a volume, and make its mirror floor reflect its walls")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    Quasar::GraphicsContext& context = fixture.GetContext();
    REQUIRE(fixture.GetPipelines().AddDefaults());
    const MaterialHandle walls = fixture.Own(fixture.GetPipelines().CreateMaterial(Quasar::PipelineLibrary::PbrDoubleSided));
    fixture.GetMaterial(walls).SetVec4("Color", {0.0f, 0.0f, 0.0f, 1.0f});
    fixture.GetMaterial(walls).SetFloat("Roughness", 1.0f);
    fixture.GetMaterial(walls).SetVec3("Emissive", {1.0f, 0.0f, 0.0f});
    const MaterialHandle mirror = fixture.Own(fixture.GetPipelines().CreateMaterial(Quasar::PipelineLibrary::Pbr));
    fixture.GetMaterial(mirror).SetFloat("Metallic", 1.0f);
    fixture.GetMaterial(mirror).SetFloat("Roughness", 0.0f);
    const MaterialHandle plaster = fixture.Own(fixture.GetPipelines().CreateMaterial(Quasar::PipelineLibrary::PbrDoubleSided));

    Entity room = fixture.GetScene().CreateEntity("Room");
    room.Get<TransformComponent>().Scale = {6.0f, 4.0f, 6.0f};
    room.Add<MeshRendererComponent>(MeshRendererComponent{.Mesh = Quasar::AssetManager::CubeMesh, .Material = walls});
    const glm::quat facingUp = glm::angleAxis(glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    const Entity floor = fixture.AddQuad(mirror, {.Position = {0.0f, -1.9f, 0.0f}, .Rotation = facingUp, .Scale = glm::vec3(5.0f)});
    const Quasar::AssetHandle<Quasar::Environment> sky =
        fixture.GetAssets().Add(TestHelpers::CreateHorizonEnvironment(context, glm::vec3(1.0f), glm::vec3(1.0f)));
    fixture.GetScene().CreateEntity("Sky").Add<Quasar::SkyboxComponent>(Quasar::SkyboxComponent{.Map = sky});

    Quasar::Camera camera = Fixture::CreateCamera();
    camera.SetPosition({0.0f, 0.5f, 0.0f});
    camera.SetOrientation(glm::angleAxis(glm::radians(-60.0f), glm::vec3(1.0f, 0.0f, 0.0f)));
    fixture.GetSceneRenderer().SetSettings({.Background = glm::vec3(0.0f),
                                            .Tonemap = Quasar::Tonemapping::None,
                                            .Shadows = {.Enabled = false},
                                            .AmbientOcclusion = {.Enabled = false},
                                            .FogVolume = {.Enabled = false},
                                            .LightProbes = {.AutomaticVolume = false, .FrameBudget = 0.0f}});
    const auto render = [&]
    {
        fixture.GetSceneRenderer().Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());
        context.EndFrame();
        return fixture.ReadColor(4, 4);
    };

    const Color reflectsSky = render();
    CHECK(reflectsSky[1] > 200);
    Entity probe = fixture.GetScene().CreateEntity("Probe");
    probe.Get<TransformComponent>().Scale = {6.0f, 4.0f, 6.0f};
    probe.Add<Quasar::ReflectionProbeComponent>();
    const Color reflectsWalls = render();
    CHECK(reflectsWalls[0] > 200);
    CHECK(reflectsWalls[1] < 80);

    floor.Get<MeshRendererComponent>().Material = plaster;
    probe.Remove<Quasar::ReflectionProbeComponent>();
    const Color litBySky = render();
    CHECK(litBySky[1] > 150);
    Entity volume = fixture.GetScene().CreateEntity("Volume");
    volume.Get<TransformComponent>().Scale = {5.0f, 3.0f, 5.0f};
    volume.Add<Quasar::IrradianceVolumeComponent>(Quasar::IrradianceVolumeComponent{.Resolution = {3, 2, 3}, .Bounces = 1});
    const Color litByWalls = render();
    CHECK(litByWalls[0] > 150);
    CHECK(litByWalls[1] < 60);

    volume.Remove<Quasar::IrradianceVolumeComponent>();
    CHECK(render()[1] > 150);
    fixture.GetSceneRenderer().SetSettings({.Background = glm::vec3(0.0f),
                                            .Tonemap = Quasar::Tonemapping::None,
                                            .Shadows = {.Enabled = false},
                                            .AmbientOcclusion = {.Enabled = false},
                                            .FogVolume = {.Enabled = false},
                                            .LightProbes = {.FrameBudget = 0.0f}});
    const Color litByAutomaticVolume = render();
    CHECK(litByAutomaticVolume[0] > 150);
    CHECK(litByAutomaticVolume[1] < 60);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("With auto exposure, the scene renderer brings a dark scene to mid gray, and without it keeps its exposure")
{
    const TestHelpers::ScopedLog log;
    Fixture fixture;
    fixture.AddQuad(fixture.CreateColor({0.3f, 0.3f, 0.3f, 1.0f}), {.Scale = glm::vec3(4.0f)});
    Quasar::Camera camera = Fixture::CreateCamera();
    camera.SetPosition({0.0f, 0.0f, 1.0f});
    const auto render = [&](bool automatic)
    {
        fixture.GetSceneRenderer().SetSettings({.Tonemap = Quasar::Tonemapping::None,
                                                .AutoExposure = {.Enabled = automatic},
                                                .Shadows = {.Enabled = false},
                                                .AmbientOcclusion = {.Enabled = false}});
        fixture.GetSceneRenderer().Render(fixture.GetScene(), camera, &fixture.GetFramebuffer());
        fixture.GetContext().EndFrame();
        return fixture.ReadColor(4, 4)[0];
    };

    CHECK(std::abs(render(false) - 77) <= 1);
    CHECK(std::abs(render(true) - 118) <= 3);
    CHECK(std::abs(render(true) - 118) <= 3);
    CHECK(std::abs(render(false) - 77) <= 1);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}
