#include "helpers/LogHelpers.h"
#include "helpers/TemporaryFiles.h"

#include <quasar/asset/AssetHandle.h>
#include <quasar/asset/AssetRegistry.h>
#include <quasar/core/UUID.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/api/Texture.h>

#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <unordered_set>

using Quasar::AssetRegistry;
using Quasar::AssetType;
using Quasar::UUID;

TEST_CASE("An asset handle holds the UUID of an asset of one type, and an empty handle refers to no asset")
{
    const UUID id = UUID::Generate();
    const Quasar::AssetHandle<Quasar::Material> material(id);
    CHECK(material.IsValid());
    CHECK(material.GetId() == id);
    CHECK_FALSE(Quasar::AssetHandle<Quasar::Material>().IsValid());
    CHECK(Quasar::AssetHandle<Quasar::Texture2D>::Type == AssetType::Texture);
    CHECK(Quasar::AssetHandle<Quasar::Environment>::Type == AssetType::Environment);

    const std::unordered_set<Quasar::AssetHandle<Quasar::Material>> handles{material, material, Quasar::AssetHandle<Quasar::Material>(UUID::Generate())};
    CHECK(handles.size() == 2);
    for (const AssetType type : {AssetType::Texture, AssetType::Material, AssetType::Environment})
    {
        CHECK(Quasar::ParseAssetType(Quasar::GetAssetTypeName(type)) == type);
    }
    CHECK_FALSE(Quasar::ParseAssetType("Sound").has_value());
}

TEST_CASE("A registry gives each file one UUID, found by its path written in any form")
{
    const TestHelpers::ScopedLog log;
    AssetRegistry registry;
    const UUID bricks = registry.Add({.Type = AssetType::Texture, .Path = "Bricks\\Color.png"});
    REQUIRE(bricks.IsValid());
    CHECK(registry.Add({.Type = AssetType::Texture, .Path = "./Bricks/Color.png"}) == bricks);
    CHECK(registry.FindByPath("Bricks/./Color.png") == bricks);
    REQUIRE(registry.Find(bricks) != nullptr);
    CHECK(registry.Find(bricks)->Path == "Bricks/Color.png");
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));

    CHECK_FALSE(registry.Add({.Type = AssetType::Material, .Path = "Bricks/Color.png"}).IsValid());
    CHECK_FALSE(registry.Add({.Type = AssetType::Texture, .Path = ""}).IsValid());
    CHECK_FALSE(registry.Add(bricks, {.Type = AssetType::Texture, .Path = "Other.png"}));
    CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));

    CHECK(registry.Remove(bricks));
    CHECK_FALSE(registry.Remove(bricks));
    CHECK(registry.Find(bricks) == nullptr);
    CHECK_FALSE(registry.FindByPath("Bricks/Color.png").has_value());
}

TEST_CASE("A registry saved to a file is read back with the same assets and settings")
{
    const TestHelpers::ScopedLog log;
    const TestHelpers::TemporaryFolder folder;
    AssetRegistry registry;
    const UUID normal =
        registry.Add({.Type = AssetType::Texture,
                      .Path = "Bricks/Normal.png",
                      .Texture = {.Color = false, .Filter = Quasar::TextureFilter::Nearest, .Wrap = Quasar::TextureWrap::ClampToEdge, .Mipmaps = false}});
    const UUID sky =
        registry.Add({.Type = AssetType::Environment, .Path = "Skies/Sky Day.hdr", .Environment = {.Size = 512, .SunThreshold = 20.0f, .Normalize = false}});
    const UUID material = registry.Add({.Type = AssetType::Material, .Path = "Bricks/Bricks.qmat"});

    REQUIRE(registry.Save(folder.GetPath() / "Assets" / "AssetRegistry.yaml"));
    const std::optional<AssetRegistry> read = AssetRegistry::Load(folder.GetPath() / "Assets" / "AssetRegistry.yaml");

    REQUIRE(read.has_value());
    CHECK(read->GetAssets() == registry.GetAssets());
    CHECK(read->FindByPath("Skies/Sky Day.hdr") == sky);
    CHECK(read->Find(normal)->Texture.Filter == Quasar::TextureFilter::Nearest);
    CHECK(read->Find(material)->Type == AssetType::Material);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A registry leaves out the assets it cannot read, and refuses a text without a list of assets")
{
    const TestHelpers::ScopedLog log;
    const std::string text = "Assets:\n"
                             "  - Id: 00000000000000a1\n"
                             "    Type: Texture\n"
                             "    Path: Good.png\n"
                             "  - Id: 00000000000000a2\n"
                             "    Type: Sound\n"
                             "    Path: Music.ogg\n"
                             "  - Type: Texture\n"
                             "    Path: NoId.png\n";

    const std::optional<AssetRegistry> registry = AssetRegistry::Parse(text);

    REQUIRE(registry.has_value());
    CHECK(registry->GetAssets().size() == 1);
    CHECK(registry->FindByPath("Good.png") == UUID(0xa1));
    CHECK(registry->Find(UUID(0xa1))->Texture.Color);
    CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
    CHECK_FALSE(AssetRegistry::Parse("Assets: [").has_value());
    CHECK_FALSE(AssetRegistry::Parse("Name: Game").has_value());
    CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
}

TEST_CASE("The import settings of a texture give the format and the sampling of the texture")
{
    const Quasar::TextureSpecification color = Quasar::TextureImportSettings{}.ToSpecification();
    CHECK(color.Format == Quasar::TextureFormat::Srgba8);
    CHECK(color.Mipmaps);
    const Quasar::TextureSpecification data =
        Quasar::TextureImportSettings{.Color = false, .Filter = Quasar::TextureFilter::Nearest, .Wrap = Quasar::TextureWrap::ClampToEdge, .Mipmaps = false}
            .ToSpecification();
    CHECK(data.Format == Quasar::TextureFormat::Rgba8);
    CHECK(data.Filter == Quasar::TextureFilter::Nearest);
    CHECK(data.Wrap == Quasar::TextureWrap::ClampToEdge);
    CHECK_FALSE(data.Mipmaps);
}

TEST_CASE("The meshes of a model file share its path and are found by their number, with the scale of the model saved")
{
    const TestHelpers::ScopedLog log;
    AssetRegistry registry;
    const UUID model = registry.Add({.Type = AssetType::Model, .Path = "Models/Helmet.glb", .Model = {.Scale = 0.01f, .FindMaps = false}});
    const UUID first = registry.Add({.Type = AssetType::Mesh, .Path = "Models/Helmet.glb", .Index = 0});
    const UUID second = registry.Add({.Type = AssetType::Mesh, .Path = "Models/Helmet.glb", .Index = 1});

    REQUIRE(model.IsValid());
    REQUIRE(first.IsValid());
    REQUIRE(second.IsValid());
    CHECK(first != second);
    CHECK(registry.Add({.Type = AssetType::Mesh, .Path = "Models/Helmet.glb", .Index = 1}) == second);
    CHECK(registry.FindByPath("Models/Helmet.glb") == model);
    CHECK(registry.FindMesh("Models/Helmet.glb", 0) == first);
    CHECK_FALSE(registry.FindMesh("Models/Helmet.glb", 2).has_value());

    const std::optional<AssetRegistry> read = AssetRegistry::Parse(registry.Serialize());
    REQUIRE(read.has_value());
    CHECK(read->GetAssets() == registry.GetAssets());
    CHECK(read->Find(model)->Model.Scale == 0.01f);
    CHECK_FALSE(read->Find(model)->Model.FindMaps);
    CHECK(read->FindMesh("Models/Helmet.glb", 1) == second);
    CHECK(registry.Remove(first));
    CHECK_FALSE(registry.FindMesh("Models/Helmet.glb", 0).has_value());
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}
