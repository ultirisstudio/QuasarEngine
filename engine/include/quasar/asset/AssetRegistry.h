#pragma once

/// \file
/// \brief The registry of the assets of a project: where the file of each asset is and how it is imported.
/// \author Kurogenshi
/// \date 2026-11-29

#include <quasar/asset/AssetHandle.h>
#include <quasar/core/UUID.h>
#include <quasar/renderer/api/Texture.h>

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace Quasar
{
    /// @brief How the image file of a texture asset becomes a texture.
    struct TextureImportSettings
    {
        /// True for an image of colors, read as TextureFormat::Srgba8, false for data read as stored, such as a normal
        /// map, read as TextureFormat::Rgba8.
        bool Color = true;

        TextureFilter Filter = TextureFilter::Linear; ///< How the texture is read between its pixels.
        TextureWrap Wrap = TextureWrap::Repeat;       ///< How the texture is read outside of the coordinates 0 to 1.
        bool Mipmaps = true;                          ///< Keeps smaller copies of the image for the far surfaces.

        /// @brief Returns the settings of the texture, whose size is the one of its image.
        TextureSpecification ToSpecification() const;

        /// @brief Compares the settings one by one.
        bool operator==(const TextureImportSettings&) const = default;
    };

    /// @brief How the HDR panorama of an environment asset becomes an environment. See Environment::Load().
    struct EnvironmentImportSettings
    {
        std::uint32_t Size = 1024; ///< The size of the faces of the sky, in pixels.

        /// @brief Compares the settings one by one.
        bool operator==(const EnvironmentImportSettings&) const = default;
    };

    /// @brief How a model file, such as a glTF file, becomes a model with its meshes.
    struct ModelImportSettings
    {
        float Scale = 1.0f; ///< The factor of the size of the model, for example 0.01 for a model in centimeters.

        /// Whether the maps that a material of the file lacks are taken from the files next to its base color, see
        /// PbrTextureFiles::FromColorFile().
        bool FindMaps = true;

        /// @brief Compares the settings one by one.
        bool operator==(const ModelImportSettings&) const = default;
    };

    /// @brief What the registry knows about an asset: its type, its file and how it is imported.
    struct AssetMetadata
    {
        AssetType Type = AssetType::Texture; ///< The type of the asset.

        /// The file of the asset, relative to the folder of the registry, in the form of NormalizePath(), for example
        /// `Textures/Bricks_Color.png`.
        std::string Path{};

        /// The number of a mesh in its model file, from 0, unused by the other types. The meshes of a file share its
        /// path, so a mesh is found by its path and its number.
        std::uint32_t Index = 0;

        TextureImportSettings Texture{};         ///< The settings of a texture, unused by the other types.
        EnvironmentImportSettings Environment{}; ///< The settings of an environment, unused by the other types.
        ModelImportSettings Model{};             ///< The settings of a model, unused by the other types.

        /// @brief Compares the metadata member by member.
        bool operator==(const AssetMetadata&) const = default;
    };

    /// @brief The assets of a project, each with its UUID and its AssetMetadata, saved in a YAML file.
    ///
    /// The registry only describes the assets: an AssetManager loads them. Each file is registered once, so
    /// registering a file again gives the UUID it already has, except the meshes of a model file, which are registered
    /// once each by their number. The file of the registry lists its assets by UUID:
    /// ```yaml
    /// Assets:
    ///   - Id: 00ab3f9c12e45d07
    ///     Type: Texture
    ///     Path: Bricks/Bricks_Color.jpg
    ///     Color: true
    ///     Filter: Linear
    ///     Wrap: Repeat
    ///     Mipmaps: true
    ///   - Id: 5e1c40aa9b7f2d13
    ///     Type: Environment
    ///     Path: Skies/Sky.hdr
    ///     Size: 1024
    ///   - Id: 7d02b6e1fa94c358
    ///     Type: Material
    ///     Path: Bricks/Bricks.qmat
    ///   - Id: 2a9c51e07b3d48f6
    ///     Type: Model
    ///     Path: Models/Helmet.glb
    ///     Scale: 1
    ///     FindMaps: true
    ///   - Id: 64e0f3c9a1b25d87
    ///     Type: Mesh
    ///     Path: Models/Helmet.glb
    ///     Index: 0
    /// ```
    class AssetRegistry
    {
    public:
        /// @brief Registers an asset with a new UUID, or gives the UUID of the asset already registered for its file.
        /// @param metadata The asset, whose path is normalized with NormalizePath().
        /// @return The UUID of the asset, or an invalid UUID if its path is empty or if its file is registered with
        /// another type. The reason is logged as an engine error.
        UUID Add(AssetMetadata metadata);

        /// @brief Registers an asset with a known UUID, for example read from a file.
        /// @return True if the asset was added, false if the UUID is invalid or already used, if the path is empty, or
        /// if its file is already registered. The reason is logged as an engine error.
        bool Add(UUID id, AssetMetadata metadata);

        /// @brief Returns the asset of a UUID, or nullptr if it is not registered.
        const AssetMetadata* Find(UUID id) const;

        /// @brief Returns the UUID of the asset of a file, or nothing if the file is not registered. The meshes of a
        /// model file are found with FindMesh().
        /// @param path The file, relative to the folder of the registry. It is normalized with NormalizePath().
        std::optional<UUID> FindByPath(const std::filesystem::path& path) const;

        /// @brief Returns the UUID of a mesh of a model file, or nothing if it is not registered.
        /// @param path The model file, relative to the folder of the registry. It is normalized with NormalizePath().
        /// @param index The number of the mesh in the file.
        std::optional<UUID> FindMesh(const std::filesystem::path& path, std::uint32_t index) const;

        /// @brief Forgets an asset. Its file is not removed.
        /// @return True if the asset was registered.
        bool Remove(UUID id);

        /// @brief Returns the assets, sorted by UUID.
        const std::map<UUID, AssetMetadata>& GetAssets() const { return m_Assets; }

        /// @brief Returns the YAML text of the registry, as Save() writes it.
        std::string Serialize() const;

        /// @brief Reads a registry from the YAML text written by Serialize().
        /// @param text The text.
        /// @param source What the text comes from, such as the name of its file, for the messages.
        /// @return The registry, or nothing if the text is not YAML or has no list of assets. An asset that cannot be
        /// read, such as one of an unknown type, is left out with an engine warning.
        static std::optional<AssetRegistry> Parse(const std::string& text, std::string_view source = "an asset registry");

        /// @brief Writes the registry to a YAML file, creating its folders.
        /// @return True if the file was written. The reason of a failure is logged as an engine error.
        bool Save(const std::filesystem::path& file) const;

        /// @brief Reads a registry from a file written by Save(). See Parse().
        /// @return The registry, or nothing if the file cannot be read. The reason is logged as an engine error.
        static std::optional<AssetRegistry> Load(const std::filesystem::path& file);

    private:
        std::map<UUID, AssetMetadata> m_Assets;
        std::map<std::string, UUID, std::less<>> m_Paths;
    };
}
