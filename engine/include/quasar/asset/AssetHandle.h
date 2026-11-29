#pragma once

/// \file
/// \brief Handles of assets: the permanent identity of a texture, a material, an environment, a mesh or a model, saved
/// in files.
/// \author Kurogenshi
/// \date 2026-11-29

#include <quasar/core/UUID.h>

#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

namespace Quasar
{
    class Environment;
    class Material;
    class Mesh;
    class Texture2D;
    struct Model;

    /// @brief The kinds of assets.
    enum class AssetType : std::uint8_t
    {
        Texture,     ///< A Texture2D read from an image file.
        Material,    ///< A Material described by a material file, see MaterialDescription.
        Environment, ///< An Environment made from the panorama of an HDR file.
        Mesh,        ///< A Mesh of a model file, such as a glTF file, found by its number in the file.
        Model        ///< A Model file, such as a glTF file: its nodes, with their meshes and their materials.
    };

    /// @brief Returns the name of a type of asset, as it is written in the files: "Texture", "Material",
    /// "Environment", "Mesh" or "Model".
    std::string_view GetAssetTypeName(AssetType type);

    /// @brief Reads a type of asset from the name written by GetAssetTypeName().
    /// @return The type, or nothing if the name is not the one of a type.
    std::optional<AssetType> ParseAssetType(std::string_view name);

    /// @brief Gives the AssetType of a class of assets, in `AssetTraits<T>::Type`.
    template <typename T>
    struct AssetTraits;

    /// @brief The textures are assets of type AssetType::Texture.
    template <>
    struct AssetTraits<Texture2D>
    {
        static constexpr AssetType Type = AssetType::Texture; ///< The type of the assets.
    };

    /// @brief The materials are assets of type AssetType::Material.
    template <>
    struct AssetTraits<Material>
    {
        static constexpr AssetType Type = AssetType::Material; ///< The type of the assets.
    };

    /// @brief The environments are assets of type AssetType::Environment.
    template <>
    struct AssetTraits<Environment>
    {
        static constexpr AssetType Type = AssetType::Environment; ///< The type of the assets.
    };

    /// @brief The meshes are assets of type AssetType::Mesh.
    template <>
    struct AssetTraits<Mesh>
    {
        static constexpr AssetType Type = AssetType::Mesh; ///< The type of the assets.
    };

    /// @brief The models are assets of type AssetType::Model.
    template <>
    struct AssetTraits<Model>
    {
        static constexpr AssetType Type = AssetType::Model; ///< The type of the assets.
    };

    /// @brief The identity of an asset of a class, such as a `AssetHandle<Material>`, which the components and the
    /// files keep instead of a pointer. An AssetManager gives the asset of a handle, and loads it the first time.
    ///
    /// A handle is a UUID with the type of its asset, so a handle of a texture cannot be given where a material is
    /// expected. A default handle is empty: it refers to no asset. A handle can be used as a key in `std::map` and
    /// `std::unordered_map`.
    template <typename T>
    class AssetHandle
    {
    public:
        /// The type of the assets of the handle.
        static constexpr AssetType Type = AssetTraits<T>::Type;

        /// @brief Creates an empty handle.
        constexpr AssetHandle() = default;

        /// @brief Creates the handle of an asset from its UUID, for example read from a file.
        constexpr explicit AssetHandle(UUID id) : m_Id(id) {}

        /// @brief Returns the UUID of the asset, to save the handle.
        constexpr UUID GetId() const { return m_Id; }

        /// @brief Returns true if the handle refers to an asset, that is if its UUID is valid.
        constexpr bool IsValid() const { return m_Id.IsValid(); }

        /// @brief Compares two handles by their UUID.
        constexpr auto operator<=>(const AssetHandle&) const = default;

    private:
        UUID m_Id;
    };

    /// @brief Hashes a handle by its UUID, for the `std::hash` of the handles.
    template <typename T>
    struct AssetHandleHash
    {
        /// @brief Returns the hash of the UUID of the handle.
        std::size_t operator()(const AssetHandle<T>& handle) const noexcept { return std::hash<UUID>{}(handle.GetId()); }
    };
}

/// @brief Hashes a handle of a texture by its UUID, so that it can be a key of `std::unordered_map`.
template <>
struct std::hash<Quasar::AssetHandle<Quasar::Texture2D>> : Quasar::AssetHandleHash<Quasar::Texture2D>
{
};

/// @brief Hashes a handle of a material by its UUID, so that it can be a key of `std::unordered_map`.
template <>
struct std::hash<Quasar::AssetHandle<Quasar::Material>> : Quasar::AssetHandleHash<Quasar::Material>
{
};

/// @brief Hashes a handle of an environment by its UUID, so that it can be a key of `std::unordered_map`.
template <>
struct std::hash<Quasar::AssetHandle<Quasar::Environment>> : Quasar::AssetHandleHash<Quasar::Environment>
{
};

/// @brief Hashes a handle of a mesh by its UUID, so that it can be a key of `std::unordered_map`.
template <>
struct std::hash<Quasar::AssetHandle<Quasar::Mesh>> : Quasar::AssetHandleHash<Quasar::Mesh>
{
};

/// @brief Hashes a handle of a model by its UUID, so that it can be a key of `std::unordered_map`.
template <>
struct std::hash<Quasar::AssetHandle<Quasar::Model>> : Quasar::AssetHandleHash<Quasar::Model>
{
};
