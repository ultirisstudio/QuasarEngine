#include "helpers/ImageFiles.h"
#include "helpers/LogHelpers.h"
#include "helpers/NullWindow.h"
#include "helpers/TemporaryFiles.h"

#include <quasar/asset/AssetHandle.h>
#include <quasar/asset/AssetManager.h>
#include <quasar/asset/AssetRegistry.h>
#include <quasar/asset/MaterialDescription.h>
#include <quasar/core/Base.h>
#include <quasar/core/UUID.h>
#include <quasar/core/Window.h>
#include <quasar/io/File.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/Image.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/material/Material.h>
#include <quasar/renderer/material/PipelineLibrary.h>

#include <doctest/doctest.h>

#include <glad/gl.h>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

using Quasar::AssetHandle;
using Quasar::AssetManager;
using Quasar::MaterialDescription;
using Quasar::Texture2D;
using TestHelpers::Rgba;

namespace
{
    class Fixture
    {
    public:
        Fixture() : m_Window(TestHelpers::CreateWindowWithContext())
        {
            REQUIRE(m_Window != nullptr);
            m_Pipelines = Quasar::CreateScope<Quasar::PipelineLibrary>(GetContext());
            REQUIRE(m_Pipelines->AddDefaults());
            m_Assets = CreateManager();
        }

        Quasar::GraphicsContext& GetContext() const { return *m_Window->GetGraphicsContext(); }
        AssetManager& GetAssets() const { return *m_Assets; }
        const std::filesystem::path& GetFolder() const { return m_Folder.GetPath(); }

        Quasar::Scope<AssetManager> CreateManager() const
        {
            Quasar::Scope<AssetManager> assets = Quasar::CreateScope<AssetManager>(GetContext(), *m_Pipelines);
            REQUIRE(assets->Open(GetFolder()));
            return assets;
        }

        std::filesystem::path WriteColor(const std::filesystem::path& file, Rgba color) const
        {
            std::filesystem::create_directories((GetFolder() / file).parent_path());
            TestHelpers::WriteTga(GetFolder() / file, 1, 1, {color});
            return file;
        }

    private:
        Quasar::Scope<Quasar::Window> m_Window;
        TestHelpers::TemporaryFolder m_Folder;
        Quasar::Scope<Quasar::PipelineLibrary> m_Pipelines;
        Quasar::Scope<AssetManager> m_Assets;
    };

    Rgba ReadPixel(Texture2D& texture)
    {
        texture.Bind(5);
        glActiveTexture(GL_TEXTURE5);
        GLint name = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &name);
        Rgba pixel{};
        glGetTextureSubImage(static_cast<GLuint>(name), 0, 0, 0, 0, 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, static_cast<GLsizei>(pixel.size()), pixel.data());
        return pixel;
    }
}

TEST_CASE("An imported texture is loaded once with its settings, and the same file gives the same handle")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    AssetManager& assets = fixture.GetAssets();
    const std::filesystem::path file = fixture.WriteColor("Textures/Red.tga", {255, 0, 0, 255});

    const AssetHandle<Texture2D> color = assets.ImportTexture(file);
    const AssetHandle<Texture2D> again = assets.ImportTexture(fixture.GetFolder() / "Textures" / "Red.tga", {.Color = false});

    REQUIRE(color.IsValid());
    CHECK(again == color);
    CHECK(assets.GetRegistry().Find(color.GetId())->Path == "Textures/Red.tga");
    Texture2D* texture = assets.Get(color);
    REQUIRE(texture != nullptr);
    CHECK(assets.Get(color) == texture);
    CHECK(texture->GetSpecification().Format == Quasar::TextureFormat::Srgba8);
    CHECK(ReadPixel(*texture) == Rgba{255, 0, 0, 255});
    const AssetHandle<Texture2D> data = assets.ImportTexture(fixture.WriteColor("Textures/Normal.tga", {128, 128, 255, 255}), {.Color = false});
    CHECK(assets.Get(data)->GetSpecification().Format == Quasar::TextureFormat::Rgba8);
    CHECK(assets.Get(AssetHandle<Texture2D>()) == nullptr);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A texture that cannot be loaded is replaced by a checkerboard, and a missing file is not imported")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    AssetManager& assets = fixture.GetAssets();
    CHECK_FALSE(assets.ImportTexture("Missing.png").IsValid());
    const AssetHandle<Texture2D> broken = assets.ImportTexture(fixture.WriteColor("Broken.tga", {1, 2, 3, 255}));
    REQUIRE(Quasar::WriteTextFile(fixture.GetFolder() / "Broken.tga", "not an image"));

    Texture2D* checkerboard = assets.GetMissingTexture();
    REQUIRE(checkerboard != nullptr);
    CHECK(assets.Get(broken) == checkerboard);
    CHECK(assets.Get(AssetHandle<Texture2D>(Quasar::UUID::Generate())) == checkerboard);
    CHECK(ReadPixel(*checkerboard) == Rgba{255, 0, 255, 255});
    CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
}

TEST_CASE("A registry saved by a manager is opened by another one, which loads the same assets")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const AssetHandle<Texture2D> texture = fixture.GetAssets().ImportTexture(fixture.WriteColor("Green.tga", {0, 255, 0, 255}));
    REQUIRE(fixture.GetAssets().Save());
    CHECK(std::filesystem::exists(fixture.GetFolder() / AssetManager::RegistryFileName));

    const Quasar::Scope<AssetManager> other = fixture.CreateManager();

    CHECK(other->GetRegistry().GetAssets() == fixture.GetAssets().GetRegistry().GetAssets());
    REQUIRE(other->Get(texture) != nullptr);
    CHECK(ReadPixel(*other->Get(texture)) == Rgba{0, 255, 0, 255});
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A material made from a description is saved to its file, edited, and read back by another manager")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    AssetManager& assets = fixture.GetAssets();
    const AssetHandle<Texture2D> texture = assets.ImportTexture(fixture.WriteColor("Blue.tga", {0, 0, 255, 255}));
    const MaterialDescription description{.Pipeline = "PBR", .Values = {{"Roughness", 0.25f}}, .Textures = {{"Texture", texture}}};

    const AssetHandle<Quasar::Material> handle = assets.CreateMaterial(description, "Materials/Blue.qmat");

    REQUIRE(handle.IsValid());
    CHECK(std::filesystem::exists(fixture.GetFolder() / "Materials" / "Blue.qmat"));
    REQUIRE(assets.Get(handle) != nullptr);
    CHECK(assets.GetDescription(handle) != nullptr);
    CHECK(*assets.GetDescription(handle) == description);

    MaterialDescription edited = description;
    edited.Values.insert_or_assign("Tiling", glm::vec2(4.0f));
    REQUIRE(assets.SetDescription(handle, edited));
    CHECK(*assets.GetDescription(handle) == edited);
    REQUIRE(assets.SaveMaterial(handle));
    REQUIRE(assets.Save());

    const Quasar::Scope<AssetManager> other = fixture.CreateManager();
    REQUIRE(other->Get(handle) != nullptr);
    CHECK(*other->GetDescription(handle) == edited);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A material of an unknown pipeline is not made, and a material file that cannot be read gives the checkerboard material")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    AssetManager& assets = fixture.GetAssets();
    CHECK_FALSE(assets.CreateMaterial({.Pipeline = "Toon"}, "Toon.qmat").IsValid());
    CHECK_FALSE(std::filesystem::exists(fixture.GetFolder() / "Toon.qmat"));
    CHECK_FALSE(assets.SetDescription(AssetHandle<Quasar::Material>(Quasar::UUID::Generate()), {}));

    REQUIRE(Quasar::WriteTextFile(fixture.GetFolder() / "Broken.qmat", "Values: [1, 2]\n"));
    const AssetHandle<Quasar::Material> broken = assets.ImportMaterial("Broken.qmat");
    REQUIRE(broken.IsValid());
    Quasar::Material* material = assets.Get(broken);
    REQUIRE(material != nullptr);
    CHECK(assets.Get(AssetHandle<Quasar::Material>(Quasar::UUID::Generate())) == material);
    CHECK(assets.GetDescription(broken) == nullptr);
    CHECK_FALSE(assets.SaveMaterial(broken));
    CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
}

TEST_CASE("Assets made by code get a handle without being in the registry, and an environment is loaded from its panorama")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    AssetManager& assets = fixture.GetAssets();
    const std::array<std::uint8_t, 4> white{255, 255, 255, 255};
    Quasar::Scope<Texture2D> made = fixture.GetContext().CreateTexture2D({.Mipmaps = false}, std::as_bytes(std::span(white)));
    Texture2D* texture = made.get();

    const AssetHandle<Texture2D> handle = assets.Add(std::move(made));
    const AssetHandle<Quasar::Material> unlit = assets.CreateMaterial({.Pipeline = "Unlit", .Values = {{"Color", glm::vec4(1.0f, 0.0f, 0.0f, 1.0f)}}});

    CHECK(assets.Get(handle) == texture);
    CHECK(assets.Get(unlit) != nullptr);
    CHECK(assets.GetRegistry().GetAssets().empty());
    CHECK_FALSE(assets.Add(Quasar::Scope<Texture2D>()).IsValid());

    std::string hdr = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 4\n";
    for (int pixel = 0; pixel < 8; ++pixel)
    {
        hdr += std::string{'\x80', '\x80', '\x80', '\x81'};
    }
    REQUIRE(Quasar::WriteTextFile(fixture.GetFolder() / "Sky.hdr", hdr));
    const AssetHandle<Quasar::Environment> sky = assets.ImportEnvironment("Sky.hdr", {.Size = 8});
    REQUIRE(assets.Get(sky) != nullptr);
    CHECK(assets.Get(sky)->GetSky().GetSpecification().Size == 8);
    CHECK(assets.Get(AssetHandle<Quasar::Environment>()) == nullptr);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A folder of PBR maps becomes a material file, with the grayscale maps packed once into an ORM texture")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const std::filesystem::path folder = fixture.GetFolder() / "Bricks";
    std::filesystem::create_directories(folder);
    TestHelpers::WriteTga(folder / "Bricks_Color.tga", 1, 1, {{200, 100, 50, 255}});
    TestHelpers::WriteTga(folder / "Bricks_NormalGL.tga", 1, 1, {{128, 128, 255, 255}});
    TestHelpers::WriteGrayTga(folder / "Bricks_Roughness.tga", 100);
    TestHelpers::WriteGrayTga(folder / "Bricks_Metalness.tga", 200);
    TestHelpers::WriteGrayTga(folder / "Bricks_AmbientOcclusion.tga", 50);

    const AssetHandle<Quasar::Material> bricks = fixture.GetAssets().ImportPbrMaterial("Bricks");

    REQUIRE(bricks.IsValid());
    CHECK(std::filesystem::exists(folder / "Bricks.qmat"));
    const std::optional<Quasar::Image> packed = Quasar::Image::FromFile(folder / "Bricks_ORM.png");
    REQUIRE(packed.has_value());
    CHECK(packed->Pixels == std::vector<std::byte>{std::byte{50}, std::byte{100}, std::byte{200}, std::byte{255}});
    const MaterialDescription* description = fixture.GetAssets().GetDescription(bricks);
    REQUIRE(description != nullptr);
    CHECK(description->Textures.size() == 4);
    CHECK(description->Textures.at("MetallicRoughnessMap") == description->Textures.at("OcclusionMap"));
    CHECK(std::get<float>(description->Values.at("Metallic")) == 1.0f);
    CHECK_FALSE(fixture.GetAssets().GetRegistry().Find(description->Textures.at("NormalMap").GetId())->Texture.Color);

    MaterialDescription edited = *description;
    edited.Values.insert_or_assign("Roughness", 0.5f);
    REQUIRE(fixture.GetAssets().SetDescription(bricks, edited));
    REQUIRE(fixture.GetAssets().SaveMaterial(bricks));
    REQUIRE(fixture.GetAssets().Save());
    const Quasar::Scope<AssetManager> other = fixture.CreateManager();
    const AssetHandle<Quasar::Material> again = other->ImportPbrMaterial(folder);
    CHECK(*other->GetDescription(again) == edited);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));

    std::filesystem::create_directories(fixture.GetFolder() / "Empty");
    CHECK_FALSE(other->ImportPbrMaterial("Empty").IsValid());
    CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
}
