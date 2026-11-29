#pragma once

/// \file
/// \brief The textures of a physically based material: finding their files, loading them and giving them to a material.
/// \author Kurogenshi
/// \date 2026-11-28

#include <quasar/core/Base.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/material/Material.h>

#include <filesystem>

namespace Quasar
{
    /// @brief The image files of the maps of a physically based material, each of them optional: an empty path is a
    /// missing map.
    ///
    /// The roughness and the metalness are either in one MetallicRoughness file, as in glTF, or in two grayscale files,
    /// which PbrTextures packs. The occlusion is read in the red channel of its file, which can be the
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

        /// @brief Returns true if no map has a file.
        bool IsEmpty() const;
    };

    /// @brief The textures of a physically based material, loaded from its files, which a material of the `PBR`
    /// pipeline reads.
    ///
    /// The color and the emission are loaded as TextureFormat::Srgba8, and the other maps as TextureFormat::Rgba8.
    /// The grayscale roughness and metalness are packed into one texture as in glTF, with a grayscale occlusion in its
    /// red channel, and white where a map is missing, so that the shader reads one texture for the three of them. A
    /// file used for two maps is loaded once. PbrTextures owns its textures, so it must outlive the materials that read
    /// them.
    class PbrTextures
    {
    public:
        /// @brief Loads the textures of the maps that have a file.
        /// @param context The context that creates the textures.
        /// @param files The files of the maps.
        /// @param settings The settings of every texture, such as its filter or its wrapping, whose size and format
        /// are replaced.
        /// @return The textures. A map whose file cannot be loaded, or grayscale maps of different sizes, are left out
        /// and logged as engine errors, so that the material reads its default instead. The Roughness and the
        /// Metalness files are not read when there is a MetallicRoughness file.
        static PbrTextures Load(GraphicsContext& context, const PbrTextureFiles& files, const TextureSpecification& settings = {});

        /// @brief Gives the textures to a material of the `PBR` pipeline, and nullptr for the missing maps so that it
        /// reads their defaults.
        ///
        /// A map gives the values of its pixels, so the material gets a `Roughness` of 1 when there is a roughness map
        /// and a `Metallic` of 1 when there is a metalness map. Without them, the material keeps its own values.
        void ApplyTo(Material& material) const;

        Texture2D* GetColor() const { return m_Color.get(); }                         ///< Returns the base color, or nullptr.
        Texture2D* GetNormal() const { return m_Normal.get(); }                       ///< Returns the normal map, or nullptr.
        Texture2D* GetMetallicRoughness() const { return m_MetallicRoughness.get(); } ///< Returns the roughness and the metalness, or nullptr.
        Texture2D* GetEmissive() const { return m_Emissive.get(); }                   ///< Returns the emission, or nullptr.

        /// @brief Returns the texture of the occlusion, which can be the one of GetMetallicRoughness(), or nullptr.
        Texture2D* GetOcclusion() const { return m_OcclusionInMetallicRoughness ? m_MetallicRoughness.get() : m_Occlusion.get(); }

    private:
        Scope<Texture2D> m_Color;
        Scope<Texture2D> m_Normal;
        Scope<Texture2D> m_MetallicRoughness;
        Scope<Texture2D> m_Occlusion;
        Scope<Texture2D> m_Emissive;
        bool m_OcclusionInMetallicRoughness = false;
        bool m_HasRoughness = false;
        bool m_HasMetalness = false;
    };
}
