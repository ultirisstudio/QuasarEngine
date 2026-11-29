#include "helpers/ImageFiles.h"
#include "helpers/LogHelpers.h"
#include "helpers/MathHelpers.h"
#include "helpers/ModelFiles.h"
#include "helpers/NullWindow.h"
#include "helpers/RenderHelpers.h"
#include "helpers/TemporaryFiles.h"

#include <quasar/asset/AssetHandle.h>
#include <quasar/asset/AssetManager.h>
#include <quasar/asset/AssetRegistry.h>
#include <quasar/asset/MaterialDescription.h>
#include <quasar/asset/Model.h>
#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/io/File.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/Camera.h>
#include <quasar/renderer/Image.h>
#include <quasar/renderer/Renderer.h>
#include <quasar/renderer/api/Framebuffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/lighting/Lights.h>
#include <quasar/renderer/material/Material.h>
#include <quasar/renderer/material/PipelineLibrary.h>
#include <quasar/renderer/mesh/Mesh.h>
#include <quasar/renderer/mesh/Primitives.h>
#include <quasar/scene/Entity.h>
#include <quasar/scene/ModelEntities.h>
#include <quasar/scene/Scene.h>
#include <quasar/scene/components/MeshRendererComponent.h>
#include <quasar/scene/components/RelationshipComponent.h>
#include <quasar/scene/components/TransformComponent.h>

#include <doctest/doctest.h>

#include <glm/mat4x4.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

using Quasar::AssetHandle;
using Quasar::AssetManager;
using Quasar::Model;

namespace
{
    class Fixture
    {
    public:
        Fixture() : m_Window(TestHelpers::CreateWindowWithContext())
        {
            REQUIRE(m_Window != nullptr);
            m_Pipelines = Quasar::CreateScope<Quasar::PipelineLibrary>(*m_Window->GetGraphicsContext());
            REQUIRE(m_Pipelines->AddDefaults());
            m_Assets = CreateManager();
            std::filesystem::create_directories(GetFolder() / "Models");
            TestHelpers::WriteQuadsGltf(GetFolder() / "Models" / "Quads.gltf");
        }

        AssetManager& GetAssets() const { return *m_Assets; }
        Quasar::GraphicsContext& GetContext() const { return *m_Window->GetGraphicsContext(); }
        const std::filesystem::path& GetFolder() const { return m_Folder.GetPath(); }

        Quasar::Scope<AssetManager> CreateManager() const
        {
            Quasar::Scope<AssetManager> assets = Quasar::CreateScope<AssetManager>(*m_Window->GetGraphicsContext(), *m_Pipelines);
            REQUIRE(assets->Open(GetFolder()));
            return assets;
        }

    private:
        Quasar::Scope<Quasar::Window> m_Window;
        TestHelpers::TemporaryFolder m_Folder;
        Quasar::Scope<Quasar::PipelineLibrary> m_Pipelines;
        Quasar::Scope<AssetManager> m_Assets;
    };
}

TEST_CASE("The meshes of the primitives are given by every asset manager, once each")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    Quasar::Mesh* cube = fixture.GetAssets().Get(AssetManager::CubeMesh);
    REQUIRE(cube != nullptr);
    CHECK(fixture.GetAssets().Get(AssetManager::CubeMesh) == cube);
    CHECK(fixture.GetAssets().Get(AssetManager::SphereMesh) != nullptr);
    CHECK(fixture.GetAssets().Get(AssetManager::QuadMesh) != nullptr);
    CHECK(fixture.GetAssets().Get(AssetManager::QuadMesh)->GetBounds().has_value());
    CHECK(fixture.GetAssets().Get(AssetHandle<Quasar::Mesh>()) == nullptr);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("An imported model registers its meshes, writes its materials into its Materials folder and its inner textures into its Textures folder, with their "
          "alpha cutoff and their sides")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    AssetManager& assets = fixture.GetAssets();

    const AssetHandle<Model> handle = assets.ImportModel("Models/Quads.gltf");

    REQUIRE(handle.IsValid());
    const Quasar::AssetRegistry& registry = assets.GetRegistry();
    CHECK(registry.FindMesh("Models/Quads.gltf", 0).has_value());
    CHECK(registry.FindMesh("Models/Quads.gltf", 1).has_value());
    CHECK_FALSE(registry.FindMesh("Models/Quads.gltf", 2).has_value());
    CHECK(std::filesystem::exists(fixture.GetFolder() / "Models" / "Textures" / "Quads_1.png"));
    const std::optional<Quasar::UUID> color = registry.FindByPath("Models/Color.png");
    const std::optional<Quasar::UUID> normal = registry.FindByPath("Models/Textures/Quads_1.png");
    REQUIRE(color.has_value());
    REQUIRE(normal.has_value());
    CHECK(registry.Find(*color)->Texture.Color);
    CHECK_FALSE(registry.Find(*normal)->Texture.Color);

    const std::optional<Quasar::UUID> red = registry.FindByPath("Models/Materials/Quads_Red.qmat");
    REQUIRE(red.has_value());
    const Quasar::MaterialDescription* description = assets.GetDescription(AssetHandle<Quasar::Material>(*red));
    REQUIRE(description != nullptr);
    CHECK(TestHelpers::IsNear(glm::vec3(std::get<glm::vec4>(description->Values.at("Color"))), glm::vec3(1.0f, 0.0f, 0.0f)));
    CHECK(std::get<float>(description->Values.at("Metallic")) == 0.25f);
    CHECK(std::get<float>(description->Values.at("Roughness")) == 0.75f);
    CHECK(description->Textures.at("Texture").GetId() == *color);
    CHECK(description->Pipeline == Quasar::PipelineLibrary::Pbr);
    CHECK_FALSE(description->Values.contains("AlphaCutoff"));
    const std::optional<Quasar::UUID> glow = registry.FindByPath("Models/Materials/Quads_Glow.qmat");
    REQUIRE(glow.has_value());
    const Quasar::MaterialDescription* glowing = assets.GetDescription(AssetHandle<Quasar::Material>(*glow));
    CHECK(glowing->Textures.at("NormalMap").GetId() == *normal);
    CHECK(glowing->Pipeline == Quasar::PipelineLibrary::PbrDoubleSided);
    CHECK(std::get<float>(glowing->Values.at("AlphaCutoff")) == 0.25f);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The maps that a material of a model lacks are taken from the files next to its base color, unless its settings say not to")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const std::filesystem::path models = fixture.GetFolder() / "Models";
    std::optional<std::string> text = Quasar::ReadTextFile(models / "Quads.gltf");
    REQUIRE(text.has_value());
    text->replace(text->find("Color.png"), std::string_view("Color.png").size(), "Door_BaseColor.png");
    REQUIRE(Quasar::WriteTextFile(models / "Door.gltf", *text));
    REQUIRE(Quasar::WriteTextFile(models / "Plain.gltf", *text));
    std::filesystem::copy_file(models / "Color.png", models / "Door_BaseColor.png");
    TestHelpers::WriteTga(models / "Door_Normal.tga", 1, 1, {{128, 128, 255, 255}});
    TestHelpers::WriteTga(models / "Door_Roughness.tga", 1, 1, {{51, 51, 51, 255}});
    TestHelpers::WriteTga(models / "Window_Metalness.tga", 1, 1, {{255, 255, 255, 255}});
    AssetManager& assets = fixture.GetAssets();

    REQUIRE(assets.ImportModel("Models/Door.gltf").IsValid());
    REQUIRE(assets.ImportModel("Models/Plain.gltf", {.FindMaps = false}).IsValid());

    const Quasar::AssetRegistry& registry = assets.GetRegistry();
    const Quasar::MaterialDescription* door = assets.GetDescription(AssetHandle<Quasar::Material>(*registry.FindByPath("Models/Materials/Door_Red.qmat")));
    REQUIRE(door != nullptr);
    CHECK(door->Textures.at("NormalMap").GetId() == registry.FindByPath("Models/Door_Normal.tga"));
    CHECK(door->Textures.at("MetallicRoughnessMap").GetId() == registry.FindByPath("Models/Textures/Door_BaseColor_ORM.png"));
    CHECK(std::get<float>(door->Values.at("Roughness")) == 1.0f);
    const std::optional<Quasar::Image> packed = Quasar::Image::FromFile(models / "Textures" / "Door_BaseColor_ORM.png");
    REQUIRE(packed.has_value());
    CHECK(packed->Pixels.at(1) == std::byte{51});
    CHECK(packed->Pixels.at(2) == std::byte{0});
    CHECK(assets.GetDescription(AssetHandle<Quasar::Material>(*registry.FindByPath("Models/Materials/Door_Glow.qmat")))->Textures.size() == 1);
    const Quasar::MaterialDescription* plain = assets.GetDescription(AssetHandle<Quasar::Material>(*registry.FindByPath("Models/Materials/Plain_Red.qmat")));
    REQUIRE(plain != nullptr);
    CHECK(plain->Textures.size() == 1);
    CHECK(registry.Find(*registry.FindByPath("Models/Plain.gltf"))->Model.FindMaps == false);
    CHECK(TestHelpers::CountLogs(Quasar::LogLevel::Info, "takes 2 maps") == 1);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A model gives its nodes with their meshes and materials, and its meshes keep the texture coordinates and the tangents of the engine")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    AssetManager& assets = fixture.GetAssets();
    const AssetHandle<Model> handle = assets.ImportModel("Models/Quads.gltf", {.Scale = 0.5f});

    const Model* model = assets.Get(handle);

    REQUIRE(model != nullptr);
    CHECK(assets.Get(handle) == model);
    REQUIRE(model->Nodes.size() == 3);
    CHECK(model->Nodes[0].Name == "Root");
    CHECK(model->Nodes[0].Transform[0][0] == 0.5f);
    CHECK(model->Nodes[0].Children.size() == 2);
    const Quasar::ModelNode& left = model->Nodes[model->Nodes[0].Children[0]];
    CHECK(left.Name == "Left");
    REQUIRE(left.Parts.size() == 1);
    CHECK(left.Parts[0].Mesh.GetId() == assets.GetRegistry().FindMesh("Models/Quads.gltf", 0));
    CHECK(left.Parts[0].Material.GetId() == assets.GetRegistry().FindByPath("Models/Materials/Quads_Red.qmat"));

    const Quasar::Mesh* mesh = assets.Get(left.Parts[0].Mesh);
    REQUIRE(mesh != nullptr);
    CHECK(mesh->GetBounds()->Max.x == 0.5f);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The asset manager tells the model files it can import by their extension")
{
    CHECK(AssetManager::CanImportModel("Models/Helmet.gltf"));
    CHECK(AssetManager::CanImportModel("Models/Helmet.GLB"));
    CHECK(AssetManager::CanImportModel("Ship.fbx"));
    CHECK(AssetManager::CanImportModel("Ship.obj"));
    CHECK_FALSE(AssetManager::CanImportModel("Color.png"));
    CHECK_FALSE(AssetManager::CanImportModel("Sky.hdr"));
    CHECK_FALSE(AssetManager::CanImportModel("Models"));
}

TEST_CASE("A model file is read once by its import, and not again by a later import or by the model")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const AssetHandle<Model> handle = fixture.GetAssets().ImportModel("Models/Quads.gltf");
    REQUIRE(fixture.GetAssets().Save());
    REQUIRE(std::filesystem::remove(fixture.GetFolder() / "Models" / "Quads.gltf"));

    const Model* model = fixture.GetAssets().Get(handle);

    REQUIRE(model != nullptr);
    CHECK(fixture.GetAssets().Get(model->Nodes[1].Parts[0].Mesh) != nullptr);
    const Quasar::Scope<AssetManager> other = fixture.CreateManager();
    CHECK(other->ImportModel("Models/Quads.gltf") == handle);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A model file is read with the import of its registry, its edited materials are kept, and a file that is not a model is refused")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const AssetHandle<Model> handle = fixture.GetAssets().ImportModel("Models/Quads.gltf");
    const AssetHandle<Quasar::Material> red(*fixture.GetAssets().GetRegistry().FindByPath("Models/Materials/Quads_Red.qmat"));
    Quasar::MaterialDescription edited = *fixture.GetAssets().GetDescription(red);
    edited.Values.insert_or_assign("Roughness", 0.1f);
    REQUIRE(fixture.GetAssets().SetDescription(red, edited));
    REQUIRE(fixture.GetAssets().SaveMaterial(red));
    REQUIRE(fixture.GetAssets().Save());

    const Quasar::Scope<AssetManager> other = fixture.CreateManager();
    CHECK(other->ImportModel(fixture.GetFolder() / "Models" / "Quads.gltf") == handle);
    CHECK(*other->GetDescription(red) == edited);
    REQUIRE(other->Get(handle) != nullptr);
    CHECK(other->Get(other->Get(handle)->Nodes[1].Parts[0].Mesh) != nullptr);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));

    REQUIRE(Quasar::WriteTextFile(fixture.GetFolder() / "Broken.gltf", "{\"asset\": "));
    CHECK_FALSE(other->ImportModel("Broken.gltf").IsValid());
    CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
}

TEST_CASE("The entities of a model follow its nodes, with a mesh renderer for each mesh")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const Model* model = fixture.GetAssets().Get(fixture.GetAssets().ImportModel("Models/Quads.gltf"));
    REQUIRE(model != nullptr);
    Quasar::Scene scene;

    const Quasar::Entity root = Quasar::CreateModelEntities(scene, *model, "Quads");

    CHECK(scene.GetEntityCount() == 3);
    CHECK_FALSE(root.Has<Quasar::MeshRendererComponent>());
    const std::vector<Quasar::Entity> children = root.GetChildren();
    REQUIRE(children.size() == 2);
    const Quasar::Entity right = children[1];
    CHECK(right.Get<Quasar::TransformComponent>().Position == glm::vec3(1.0f, 0.0f, 0.0f));
    CHECK(right.Get<Quasar::TransformComponent>().Scale == glm::vec3(2.0f));
    CHECK(right.Get<Quasar::MeshRendererComponent>().Mesh == model->Nodes[2].Parts[0].Mesh);
    CHECK(right.Get<Quasar::MeshRendererComponent>().Material == model->Nodes[2].Parts[0].Material);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A mesh of a model is textured and lit by its normal map as the quad of the primitives, whose texture coordinates and tangents it shares")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    AssetManager& assets = fixture.GetAssets();
    Quasar::GraphicsContext& context = fixture.GetContext();
    const Quasar::Mesh* imported = assets.Get(assets.Get(assets.ImportModel("Models/Quads.gltf"))->Nodes[1].Parts[0].Mesh);
    const Quasar::Mesh* quad = assets.Get(AssetManager::QuadMesh);
    REQUIRE(imported != nullptr);
    REQUIRE(quad != nullptr);
    const Quasar::Scope<Quasar::Renderer> renderer = Quasar::Renderer::Create(context);
    const Quasar::Scope<Quasar::Framebuffer> target = context.CreateFramebuffer({.Width = 8, .Height = 8});
    REQUIRE(renderer != nullptr);
    REQUIRE(target != nullptr);
    Quasar::Camera camera;
    camera.SetPerspective({.VerticalFov = glm::radians(90.0f), .Near = 0.1f, .Far = 10.0f});
    camera.SetPosition({0.0f, 0.0f, 1.0f});
    camera.LookAt({0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f});

    const std::array<std::uint8_t, 8> topWhite{255, 255, 255, 255, 0, 0, 0, 255};
    const std::array<std::uint8_t, 4> towardTop{128, 191, 238, 255};
    const Quasar::Scope<Quasar::Texture2D> halves =
        context.CreateTexture2D({.Width = 1, .Height = 2, .Filter = Quasar::TextureFilter::Nearest, .Mipmaps = false}, std::as_bytes(std::span(topWhite)));
    const Quasar::Scope<Quasar::Texture2D> normalMap =
        context.CreateTexture2D({.Format = Quasar::TextureFormat::Rgba8, .Mipmaps = false}, std::as_bytes(std::span(towardTop)));
    Quasar::Material* material = assets.Get(assets.CreateMaterial({.Pipeline = "PBR", .Values = {{"Roughness", 1.0f}}}));
    REQUIRE(material != nullptr);
    material->SetTexture("Texture", halves.get());
    material->SetTexture("NormalMap", normalMap.get());
    const Quasar::SceneLights fromAbove{.Directional = Quasar::DirectionalLight{.Direction = {0.0f, -0.87f, -0.5f}, .Intensity = 0.5f, .Ambient = 0.0f}};

    const auto draw = [&](const Quasar::Mesh& mesh)
    {
        target->ClearColor(0, {0.0f, 0.0f, 0.0f, 1.0f});
        target->ClearDepthStencil();
        renderer->BeginScene(camera, target.get(), fromAbove);
        renderer->Submit(mesh, *material, glm::mat4(1.0f));
        renderer->EndScene();
        return std::array{TestHelpers::ReadColor(*target, 4, 2), TestHelpers::ReadColor(*target, 4, 5)};
    };

    const std::array<TestHelpers::Color, 2> expected = draw(*quad);
    CHECK(expected[0][0] > 50);
    CHECK(expected[1][0] < 5);
    const std::array<TestHelpers::Color, 2> colors = draw(*imported);
    CHECK(TestHelpers::IsNear(colors[0], expected[0]));
    CHECK(TestHelpers::IsNear(colors[1], expected[1]));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}
