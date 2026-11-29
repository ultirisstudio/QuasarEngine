#pragma once

/// \file
/// \brief The image files of the maps of a physically based material, found in a folder.
/// \author Kurogenshi
/// \date 2026-11-28

#include <filesystem>

namespace Quasar
{
    /// @brief The image files of the maps of a physically based material, each of them optional: an empty path is a
    /// missing map.
    ///
    /// The roughness and the metalness are either in one MetallicRoughness file, as in glTF, or in two grayscale files,
    /// which AssetManager::ImportPbrMaterial() packs. The occlusion is read in the red channel of its file, which can be the
    /// MetallicRoughness file when it holds the three of them, as an ORM texture. See PipelineLibrary for what each map
    /// does.
    struct PbrTextureFiles
    {
        std::filesystem::path Color{};             ///< The base color, in sRGB.
        std::filesystem::path Normal{};            ///< The normal map, with green toward the top of the image as in OpenGL.
        std::filesystem::path MetallicRoughness{}; ///< The roughness in green and the metalness in blue.
        std::filesystem::path Roughness{};         ///< The roughness, in gray, used when there is no MetallicRoughness file.
        std::filesystem::path Metalness{};         ///< The metalness, in gray, used when there is no MetallicRoughness file.
        std::filesystem::path Occlusion{};         ///< The ambient occlusion, in red, or in gray.
        std::filesystem::path Emissive{};          ///< The emission, in sRGB.

        /// @brief Finds the maps of a folder by the end of their names, whatever their case, as the materials of
        /// ambientCG or Poly Haven name them: `_Color`, `_BaseColor`, `_Albedo` or `_Diffuse`, `_NormalGL` or `_Normal`,
        /// `_ORM`, `_AmbientOcclusion`, `_Occlusion` or `_AO`, `_Roughness`, `_Metalness` or `_Metallic`, and
        /// `_Emission` or `_Emissive`.
        ///
        /// For example `Bricks_1K-JPG_Color.jpg` is the Color, and an `_ORM` file is both the MetallicRoughness and
        /// the Occlusion. Only the PNG, JPEG, BMP and TGA files are read, the first one in the order of the names wins
        /// when two files give the same map, and the DirectX normal maps (`_NormalDX`) are left out.
        /// @return The files found, or no files if the folder cannot be read. The reason is logged as an engine error.
        static PbrTextureFiles FromFolder(const std::filesystem::path& folder);

        /// @brief Finds the maps next to a base color whose names are its name with another end, as FromFolder() finds
        /// them.
        ///
        /// For example the maps of `Door_BaseColor.png` are `Door_Normal.png` or `Door_Roughness.png` in its folder, and
        /// not `Window_Normal.png`.
        /// @return The files found, with the base color as Color, or no files if the name of the base color does not
        /// end as the name of a base color, or if the folder cannot be read. The reason is logged as an engine error.
        static PbrTextureFiles FromColorFile(const std::filesystem::path& color);

        /// @brief Returns true if no map has a file.
        bool IsEmpty() const;
    };
}
