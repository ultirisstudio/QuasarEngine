#pragma once

/// \file
/// \brief The description of a material saved in a material file: its pipeline, its values and its textures.
/// \author Kurogenshi
/// \date 2026-11-29

#include <quasar/asset/AssetHandle.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace Quasar
{
    /// The extension of the material files.
    inline constexpr std::string_view MaterialFileExtension = ".qmat";

    /// @brief A value of a material: a number, which also fills a member of type UniformType::Int, or a vector.
    using MaterialValue = std::variant<float, glm::vec2, glm::vec3, glm::vec4>;

    /// @brief What a material file holds: the name of the pipeline of the material in the PipelineLibrary, the values
    /// it sets by name, and its textures by handle. The values and the textures that it does not set keep the defaults
    /// of the pipeline.
    ///
    /// It is the saved form of a material, as an Image is the saved form of a texture: an AssetManager makes the
    /// Material. The file is YAML, with the vectors as lists of numbers and the textures as the UUIDs of their assets:
    /// ```yaml
    /// Pipeline: PBR
    /// Values:
    ///   Color: [1, 0.8, 0.6, 1]
    ///   Roughness: 1
    ///   Tiling: [4, 4]
    /// Textures:
    ///   Texture: 00ab3f9c12e45d07
    ///   NormalMap: 3f51c08e2d97ab64
    /// ```
    struct MaterialDescription
    {
        std::string Pipeline = "PBR";                                          ///< The name of the pipeline.
        std::map<std::string, MaterialValue, std::less<>> Values{};            ///< The values, by the names of the members.
        std::map<std::string, AssetHandle<Texture2D>, std::less<>> Textures{}; ///< The textures, by the names of the textures.

        /// @brief Returns the YAML text of the material, as Save() writes it.
        std::string Serialize() const;

        /// @brief Reads a material from the YAML text written by Serialize().
        /// @param text The text.
        /// @param source What the text comes from, such as the name of its file, for the messages.
        /// @return The material, or nothing if the text is not YAML or has no pipeline. A value that is not a number or
        /// a list of 2 to 4 numbers, or a texture that is not a UUID, is left out with an engine warning.
        static std::optional<MaterialDescription> Parse(const std::string& text, std::string_view source = "a material");

        /// @brief Writes the material to a file, creating its folders.
        /// @return True if the file was written. The reason of a failure is logged as an engine error.
        bool Save(const std::filesystem::path& file) const;

        /// @brief Reads a material from a file written by Save(). See Parse().
        /// @return The material, or nothing if the file cannot be read. The reason is logged as an engine error.
        static std::optional<MaterialDescription> Load(const std::filesystem::path& file);

        /// @brief Compares the pipelines, the values and the textures.
        bool operator==(const MaterialDescription&) const = default;
    };
}
