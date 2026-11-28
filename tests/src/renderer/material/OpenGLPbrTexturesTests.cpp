#include "helpers/ImageFiles.h"
#include "helpers/LogHelpers.h"
#include "helpers/NullWindow.h"
#include "helpers/TemporaryFiles.h"

#include <quasar/core/Base.h>
#include <quasar/core/Window.h>
#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/material/PbrTextures.h>

#include <doctest/doctest.h>

#include <glad/gl.h>

#include <array>
#include <cstdint>
#include <filesystem>

using Quasar::PbrTextureFiles;
using Quasar::PbrTextures;
using Quasar::TextureFormat;
using TestHelpers::Rgba;

namespace
{
    class Fixture
    {
    public:
        Fixture() : m_Window(TestHelpers::CreateWindowWithContext()) { REQUIRE(m_Window != nullptr); }

        Quasar::GraphicsContext& GetContext() const { return *m_Window->GetGraphicsContext(); }
        std::filesystem::path GetFile(const char* name) const { return m_Folder.GetPath() / name; }

        std::filesystem::path WriteGray(const char* name, std::uint8_t value, std::uint16_t size = 1) const
        {
            const std::filesystem::path file = GetFile(name);
            TestHelpers::WriteGrayTga(file, value, size);
            return file;
        }

        std::filesystem::path WriteColor(const char* name, Rgba color) const
        {
            const std::filesystem::path file = GetFile(name);
            TestHelpers::WriteTga(file, 1, 1, {color});
            return file;
        }

    private:
        Quasar::Scope<Quasar::Window> m_Window;
        TestHelpers::TemporaryFolder m_Folder;
    };

    Rgba ReadPixel(Quasar::Texture2D& texture)
    {
        texture.Bind(5);
        glActiveTexture(GL_TEXTURE5);
        GLint name = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &name);
        Rgba pixel{};
        glGetTextureImage(static_cast<GLuint>(name), 0, GL_RGBA, GL_UNSIGNED_BYTE, static_cast<GLsizei>(pixel.size()), pixel.data());
        return pixel;
    }
}

TEST_CASE("The grayscale roughness and metalness are packed into one texture, with the occlusion in red and white where a map is missing")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    PbrTextureFiles files{.Roughness = fixture.WriteGray("Roughness.tga", 100), .Metalness = fixture.WriteGray("Metalness.tga", 200)};

    const PbrTextures withoutOcclusion = PbrTextures::Load(fixture.GetContext(), files);
    REQUIRE(withoutOcclusion.GetMetallicRoughness() != nullptr);
    CHECK(withoutOcclusion.GetMetallicRoughness()->GetSpecification().Format == TextureFormat::Rgba8);
    CHECK(ReadPixel(*withoutOcclusion.GetMetallicRoughness()) == Rgba{255, 100, 200, 255});
    CHECK(withoutOcclusion.GetOcclusion() == nullptr);

    files.Occlusion = fixture.WriteGray("Occlusion.tga", 50);
    const PbrTextures withOcclusion = PbrTextures::Load(fixture.GetContext(), files);
    REQUIRE(withOcclusion.GetMetallicRoughness() != nullptr);
    CHECK(ReadPixel(*withOcclusion.GetMetallicRoughness()) == Rgba{50, 100, 200, 255});
    CHECK(withOcclusion.GetOcclusion() == withOcclusion.GetMetallicRoughness());

    files.Metalness.clear();
    const PbrTextures withoutMetalness = PbrTextures::Load(fixture.GetContext(), files);
    REQUIRE(withoutMetalness.GetMetallicRoughness() != nullptr);
    CHECK(ReadPixel(*withoutMetalness.GetMetallicRoughness()) == Rgba{50, 100, 255, 255});
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The colors are loaded as sRGB and the other maps as they are stored, and the missing maps have no texture")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const PbrTextureFiles files{.Color = fixture.WriteColor("Color.tga", {200, 100, 50, 255}),
                                .Normal = fixture.WriteColor("Normal.tga", {128, 128, 255, 255}),
                                .Emissive = fixture.WriteColor("Emissive.tga", {255, 0, 0, 255})};

    const PbrTextures textures = PbrTextures::Load(fixture.GetContext(), files, {.Filter = Quasar::TextureFilter::Nearest});

    REQUIRE(textures.GetColor() != nullptr);
    REQUIRE(textures.GetNormal() != nullptr);
    REQUIRE(textures.GetEmissive() != nullptr);
    CHECK(textures.GetColor()->GetSpecification().Format == TextureFormat::Srgba8);
    CHECK(textures.GetNormal()->GetSpecification().Format == TextureFormat::Rgba8);
    CHECK(textures.GetEmissive()->GetSpecification().Format == TextureFormat::Srgba8);
    CHECK(textures.GetColor()->GetSpecification().Filter == Quasar::TextureFilter::Nearest);
    CHECK(ReadPixel(*textures.GetNormal()) == Rgba{128, 128, 255, 255});
    CHECK(textures.GetMetallicRoughness() == nullptr);
    CHECK(textures.GetOcclusion() == nullptr);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A metallic roughness file is used as it is, with the occlusion of the same file or of its own")
{
    const TestHelpers::ScopedLog log;
    const Fixture fixture;
    const std::filesystem::path orm = fixture.WriteColor("Packed.tga", {10, 20, 30, 255});
    const std::filesystem::path occlusion = fixture.WriteGray("Occlusion.tga", 40);

    const PbrTextures packed = PbrTextures::Load(fixture.GetContext(), {.MetallicRoughness = orm, .Roughness = occlusion, .Occlusion = orm});
    REQUIRE(packed.GetMetallicRoughness() != nullptr);
    CHECK(ReadPixel(*packed.GetMetallicRoughness()) == Rgba{10, 20, 30, 255});
    CHECK(packed.GetOcclusion() == packed.GetMetallicRoughness());

    const PbrTextures separate = PbrTextures::Load(fixture.GetContext(), {.MetallicRoughness = orm, .Occlusion = occlusion});
    REQUIRE(separate.GetOcclusion() != nullptr);
    CHECK(separate.GetOcclusion() != separate.GetMetallicRoughness());
    CHECK(ReadPixel(*separate.GetOcclusion()) == Rgba{40, 40, 40, 255});

    const PbrTextures occlusionOnly = PbrTextures::Load(fixture.GetContext(), {.Occlusion = occlusion});
    CHECK(occlusionOnly.GetMetallicRoughness() == nullptr);
    CHECK(occlusionOnly.GetOcclusion() != nullptr);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A map that cannot be loaded, or grayscale maps of different sizes, are left out with an error")
{
    const Fixture fixture;
    {
        const TestHelpers::ScopedLog log;
        const PbrTextures textures = PbrTextures::Load(fixture.GetContext(), {.Color = fixture.GetFile("Missing.png")});
        CHECK(textures.GetColor() == nullptr);
        CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
    }
    {
        const TestHelpers::ScopedLog log;
        const PbrTextures textures =
            PbrTextures::Load(fixture.GetContext(), {.Roughness = fixture.WriteGray("Small.tga", 10, 1), .Metalness = fixture.WriteGray("Large.tga", 20, 2)});
        CHECK(textures.GetMetallicRoughness() == nullptr);
        CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
    }
}
