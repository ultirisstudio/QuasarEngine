#include "helpers/LogHelpers.h"
#include "helpers/TemporaryFiles.h"

#include <quasar/asset/AssetHandle.h>
#include <quasar/asset/MaterialDescription.h>
#include <quasar/core/UUID.h>
#include <quasar/log/MemoryLogSink.h>

#include <doctest/doctest.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <optional>
#include <string>

using Quasar::MaterialDescription;

TEST_CASE("A material saved to a file is read back with its pipeline, its values and its textures")
{
    const TestHelpers::ScopedLog log;
    const TestHelpers::TemporaryFolder folder;
    const MaterialDescription material{
        .Pipeline = "PBR",
        .Values = {{"Color", glm::vec4(1.0f, 0.8f, 0.6f, 1.0f)}, {"Emissive", glm::vec3(0.5f)}, {"Roughness", 0.25f}, {"Tiling", glm::vec2(4.0f, 2.0f)}},
        .Textures = {{"Texture", Quasar::AssetHandle<Quasar::Texture2D>(Quasar::UUID::Generate())},
                     {"NormalMap", Quasar::AssetHandle<Quasar::Texture2D>(Quasar::UUID::Generate())}}};

    REQUIRE(material.Save(folder.GetPath() / "Materials" / "Bricks.qmat"));
    const std::optional<MaterialDescription> read = MaterialDescription::Load(folder.GetPath() / "Materials" / "Bricks.qmat");

    REQUIRE(read.has_value());
    CHECK(*read == material);
    CHECK(material.Serialize().find("0.8") != std::string::npos);
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A material leaves out the values and the textures it cannot read, and needs a pipeline")
{
    const TestHelpers::ScopedLog log;
    const std::optional<MaterialDescription> material = MaterialDescription::Parse("Pipeline: Unlit\n"
                                                                                   "Values:\n"
                                                                                   "  Color: [1, 0, 0, 1]\n"
                                                                                   "  Name: red\n"
                                                                                   "  Matrix: [1, 2, 3, 4, 5]\n"
                                                                                   "Textures:\n"
                                                                                   "  Texture: 00000000000000b2\n"
                                                                                   "  Mask: none\n");

    REQUIRE(material.has_value());
    CHECK(material->Pipeline == "Unlit");
    CHECK(material->Values.size() == 1);
    CHECK(std::get<glm::vec4>(material->Values.at("Color")) == glm::vec4(1.0f, 0.0f, 0.0f, 1.0f));
    CHECK(material->Textures.size() == 1);
    CHECK(material->Textures.at("Texture").GetId() == Quasar::UUID(0xb2));
    CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));

    CHECK_FALSE(MaterialDescription::Parse("Values:\n  Roughness: 1\n").has_value());
    CHECK_FALSE(MaterialDescription::Parse("Pipeline: [").has_value());
    CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
}

TEST_CASE("A material writes its numbers in their shortest exact form, and its empty lists on one line")
{
    const MaterialDescription material{.Values = {{"Roughness", 0.1f}, {"Metallic", 1.0f / 3.0f}}};
    const std::string text = material.Serialize();

    CHECK(text.find("Roughness: 0.1\n") != std::string::npos);
    CHECK(text.find("Textures: {}") != std::string::npos);
    const std::optional<MaterialDescription> read = MaterialDescription::Parse(text);
    REQUIRE(read.has_value());
    CHECK(*read == material);
}
