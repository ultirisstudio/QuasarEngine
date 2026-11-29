#include "helpers/LogHelpers.h"
#include "helpers/TemporaryFiles.h"

#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/material/PbrTextureFiles.h>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string_view>

using Quasar::PbrTextureFiles;

namespace
{
    void CreateFiles(const std::filesystem::path& folder, std::initializer_list<std::string_view> names)
    {
        for (const std::string_view name : names)
        {
            const std::ofstream file(folder / name);
        }
    }
}

TEST_CASE("The maps of an ambientCG folder are found by the ends of their names")
{
    const TestHelpers::ScopedLog log;
    const TestHelpers::TemporaryFolder folder;
    const std::filesystem::path& path = folder.GetPath();
    CreateFiles(path, {"Bricks_1K-JPG_Color.jpg", "Bricks_1K-JPG_NormalGL.jpg", "Bricks_1K-JPG_NormalDX.jpg", "Bricks_1K-JPG_Roughness.jpg",
                       "Bricks_1K-JPG_Metalness.jpg", "Bricks_1K-JPG_AmbientOcclusion.jpg", "Bricks_1K-JPG_Displacement.jpg", "Bricks_1K-JPG_Emission.jpg",
                       "Bricks.usda", "Bricks_Color.txt"});

    const PbrTextureFiles files = PbrTextureFiles::FromFolder(path);

    CHECK(files.Color == path / "Bricks_1K-JPG_Color.jpg");
    CHECK(files.Normal == path / "Bricks_1K-JPG_NormalGL.jpg");
    CHECK(files.Roughness == path / "Bricks_1K-JPG_Roughness.jpg");
    CHECK(files.Metalness == path / "Bricks_1K-JPG_Metalness.jpg");
    CHECK(files.Occlusion == path / "Bricks_1K-JPG_AmbientOcclusion.jpg");
    CHECK(files.Emissive == path / "Bricks_1K-JPG_Emission.jpg");
    CHECK(files.MetallicRoughness.empty());
    CHECK_FALSE(files.IsEmpty());
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("The other names of the maps are found whatever their case, and the first name wins")
{
    const TestHelpers::ScopedLog log;
    const TestHelpers::TemporaryFolder folder;
    const std::filesystem::path& path = folder.GetPath();
    CreateFiles(path, {"rock_diff.png", "Rock_ALBEDO.PNG", "rock_basecolor.tga", "rock_normal.png", "rock_metallic.bmp", "rock_ao.jpeg"});

    const PbrTextureFiles files = PbrTextureFiles::FromFolder(path);

    CHECK(files.Color == path / "Rock_ALBEDO.PNG");
    CHECK(files.Normal == path / "rock_normal.png");
    CHECK(files.Metalness == path / "rock_metallic.bmp");
    CHECK(files.Occlusion == path / "rock_ao.jpeg");
    CHECK(files.Roughness.empty());
}

TEST_CASE("An ORM file is both the metallic roughness and the occlusion")
{
    const TestHelpers::TemporaryFolder folder;
    CreateFiles(folder.GetPath(), {"Metal_ORM.png", "Metal_BaseColor.png"});

    const PbrTextureFiles files = PbrTextureFiles::FromFolder(folder.GetPath());

    CHECK(files.MetallicRoughness == folder.GetPath() / "Metal_ORM.png");
    CHECK(files.Occlusion == folder.GetPath() / "Metal_ORM.png");
    CHECK(files.Color == folder.GetPath() / "Metal_BaseColor.png");
}

TEST_CASE("The maps next to a base color are the files of its folder whose names start as its name")
{
    const TestHelpers::ScopedLog log;
    const TestHelpers::TemporaryFolder folder;
    const std::filesystem::path& path = folder.GetPath();
    CreateFiles(path, {"Door_BaseColor.png", "door_Normal.png", "Door_Roughness.jpg", "Window_Metalness.png", "Door_Glass_AO.png"});

    const PbrTextureFiles files = PbrTextureFiles::FromColorFile(path / "Door_BaseColor.png");

    CHECK(files.Color == path / "Door_BaseColor.png");
    CHECK(files.Normal == path / "door_Normal.png");
    CHECK(files.Roughness == path / "Door_Roughness.jpg");
    CHECK(files.Metalness.empty());
    CHECK(files.Occlusion.empty());
    CHECK(PbrTextureFiles::FromColorFile(path / "Door_Glass_AO.png").IsEmpty());
    CHECK(PbrTextureFiles::FromColorFile(path / "Door.png").IsEmpty());
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A folder without maps gives no files, and a folder that cannot be read logs an error")
{
    const TestHelpers::TemporaryFolder folder;
    CreateFiles(folder.GetPath(), {"readme.md", "Preview.png"});
    {
        const TestHelpers::ScopedLog log;
        CHECK(PbrTextureFiles::FromFolder(folder.GetPath()).IsEmpty());
        CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
    }
    {
        const TestHelpers::ScopedLog log;
        CHECK(PbrTextureFiles::FromFolder(folder.GetPath() / "Missing").IsEmpty());
        CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
    }
}
