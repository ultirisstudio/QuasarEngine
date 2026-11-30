#pragma once

/// \file
/// \brief The asset manager: loads the textures, the materials and the environments of a project once, and gives them
/// by handle.
/// \author Kurogenshi
/// \date 2026-11-29

#include <quasar/asset/AssetHandle.h>
#include <quasar/asset/AssetRegistry.h>
#include <quasar/asset/MaterialDescription.h>
#include <quasar/asset/Model.h>
#include <quasar/core/Base.h>
#include <quasar/core/UUID.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/lighting/Environment.h>
#include <quasar/renderer/material/Material.h>
#include <quasar/renderer/material/PipelineLibrary.h>
#include <quasar/renderer/mesh/Mesh.h>

#include <filesystem>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace Quasar
{
    struct ImportedModel;
    struct PbrTextureFiles;

    /// @brief Loads the assets of a folder, such as the `Assets` folder of a project, and owns them.
    ///
    /// The folder holds an AssetRegistry in its file RegistryFileName, which gives each asset a UUID, so that the
    /// components and the files refer to an asset by an AssetHandle. The Import functions register a file, and the
    /// Get functions load an asset the first time it is asked for, then give the same one, so a file is loaded once.
    /// The loading is synchronous.
    ///
    /// An asset that cannot be loaded is reported once as an engine error. A texture is then replaced by a magenta and
    /// black checkerboard, see GetMissingTexture(), and a material by a `PBR` material with this checkerboard, so that
    /// the problem is seen at once. An environment, a mesh or a model that cannot be loaded gives nullptr.
    ///
    /// The meshes of the Primitives are given by every manager without a file, with the handles CubeMesh, SphereMesh
    /// and QuadMesh.
    ///
    /// Assets can also be added without a file, for example made by code: they have a handle, but they are not in the
    /// registry and are lost with the manager. The manager must outlive the uses of its assets, and Open() replaces all
    /// of them.
    class AssetManager
    {
    public:
        /// The name of the file of the registry, in the folder of the assets.
        static constexpr std::string_view RegistryFileName = "AssetRegistry.yaml";

        /// The mesh of Primitives::CreateCube().
        static constexpr AssetHandle<Mesh> CubeMesh{UUID(0x5155415341520001)};

        /// The mesh of Primitives::CreateSphere().
        static constexpr AssetHandle<Mesh> SphereMesh{UUID(0x5155415341520002)};

        /// The mesh of Primitives::CreateQuad().
        static constexpr AssetHandle<Mesh> QuadMesh{UUID(0x5155415341520003)};

        /// @brief Creates a manager without assets, whose folder is the current directory.
        /// @param context The context that creates the textures and the environments, which must outlive the manager.
        /// @param pipelines The pipelines of the materials, which must outlive the manager.
        AssetManager(GraphicsContext& context, const PipelineLibrary& pipelines);

        /// @brief Returns the library of the pipelines of the materials that the manager creates.
        const PipelineLibrary& GetPipelines() const { return *m_Pipelines; }

        ~AssetManager();

        AssetManager(const AssetManager&) = delete;
        AssetManager& operator=(const AssetManager&) = delete;
        AssetManager(AssetManager&&) = delete;
        AssetManager& operator=(AssetManager&&) = delete;

        /// @brief Forgets all the assets, then uses a folder of assets and reads its registry, or starts an empty one if
        /// the folder has no registry file yet.
        /// @return False if the registry file exists but cannot be read: the registry is then empty. The reason is
        /// logged as an engine error.
        bool Open(const std::filesystem::path& directory);

        /// @brief Writes the registry into its file in the folder of the assets.
        /// @return True if the file was written. The reason of a failure is logged as an engine error.
        bool Save() const;

        /// @brief Returns the folder of the assets, from which the paths of the registry start, or an empty path for the
        /// current directory.
        const std::filesystem::path& GetDirectory() const { return m_Directory; }

        /// @brief Returns the registry of the assets.
        const AssetRegistry& GetRegistry() const { return m_Registry; }

        /// @brief Registers the image file of a texture, without loading it.
        /// @param file The file, relative to the folder of the assets or absolute.
        /// @param settings How the image becomes a texture. A file already registered keeps its own settings.
        /// @return The handle of the texture, or an empty handle if the file does not exist or is registered as another
        /// type. The reason is logged as an engine error.
        AssetHandle<Texture2D> ImportTexture(const std::filesystem::path& file, const TextureImportSettings& settings = {});

        /// @brief Registers the HDR panorama of an environment, without loading it. See ImportTexture().
        AssetHandle<Environment> ImportEnvironment(const std::filesystem::path& file, const EnvironmentImportSettings& settings = {});

        /// @brief Registers a material file, without loading it. See ImportTexture() and MaterialDescription.
        AssetHandle<Material> ImportMaterial(const std::filesystem::path& file);

        /// @brief Makes the material of a folder of PBR maps, as PbrTextureFiles::FromFolder() finds them, and registers
        /// its textures and its material file.
        ///
        /// The material file is `<folder>/<folder name>.qmat`. When it already exists, it is imported as it is, so that
        /// the changes made to it are kept. Otherwise it is written, with the base color, the normal map, the emission
        /// and the maps of the roughness, the metalness and the occlusion. Grayscale roughness and metalness maps are
        /// packed with the occlusion into `<folder name>_ORM.png`, as in glTF, written once in the folder, and a map of a
        /// value gives a factor of 1, so that the map alone gives the value.
        /// @param folder The folder, relative to the folder of the assets or absolute.
        /// @return The handle of the material, or an empty handle if the folder has no maps or the files cannot be
        /// written. The reason is logged as an engine error.
        AssetHandle<Material> ImportPbrMaterial(const std::filesystem::path& folder);

        /// @brief Reads a model file, such as a glTF, GLB, FBX or OBJ file, and registers it with its meshes, its
        /// materials and its textures.
        ///
        /// Each material becomes a material file in the `Materials` folder next to the model, named
        /// `<model name>_<material name>.qmat`, written only if it does not exist yet, so that the changes made to it
        /// are kept. The textures inside the file, as in a GLB file, are written once into the `Textures` folder next to
        /// the model, named `<model name>_<number>.<format>`. The colors of the base color and of the emission become
        /// textures in sRGB, and the other maps textures of data. The tangents come from the file, or are computed with
        /// MeshData::GenerateTangents() when it has none.
        ///
        /// With ModelImportSettings::FindMaps, the maps that a material lacks are taken from the files next to its base
        /// color, as PbrTextureFiles::FromColorFile() finds them, for example the normal map of a model whose file lost
        /// it. The maps of the file are kept. Grayscale roughness and metalness maps are packed as by
        /// ImportPbrMaterial(), into `<base color name>_ORM.png` in the `Textures` folder.
        ///
        /// The file is read once: the model and its meshes are ready for Get() at once. A file already registered is not
        /// read again, and keeps its own settings, its materials and its textures.
        /// @param file The file, relative to the folder of the assets or absolute.
        /// @param settings How the file becomes a model.
        /// @return The handle of the model, whose meshes are found with AssetRegistry::FindMesh(), or an empty handle if
        /// the file cannot be read. The reason is logged as an engine error.
        AssetHandle<Model> ImportModel(const std::filesystem::path& file, const ModelImportSettings& settings = {});

        /// @brief Returns true if ImportModel() reads the files of the extension of a file, whatever its case, such as
        /// `.gltf`, `.glb`, `.fbx` or `.obj`. The file itself is not read.
        static bool CanImportModel(const std::filesystem::path& file);

        /// @brief Makes a material from its description and gives it a handle.
        /// @param description The description, whose pipeline must be in the PipelineLibrary.
        /// @param file The material file to write and register, relative to the folder of the assets or absolute, or an
        /// empty path for a material without a file.
        /// @return The handle of the material, or an empty handle if the material cannot be made or its file cannot be
        /// written. The reason is logged as an engine error.
        AssetHandle<Material> CreateMaterial(MaterialDescription description, const std::filesystem::path& file = {});

        /// @brief Gives a handle to a material without a file or a description, made by code, for example of a pipeline
        /// outside of the PipelineLibrary. The manager owns it, and GetDescription() gives nothing for it.
        /// @return The handle, or an empty handle for a null material.
        AssetHandle<Material> Add(Scope<Material> material);

        /// @brief Gives a handle to a texture without a file, made by code. The manager owns it.
        /// @return The handle, or an empty handle for a null texture.
        AssetHandle<Texture2D> Add(Scope<Texture2D> texture);

        /// @brief Gives a handle to an environment without a file, made by code. The manager owns it.
        /// @return The handle, or an empty handle for a null environment.
        AssetHandle<Environment> Add(Scope<Environment> environment);

        /// @brief Returns a texture, loaded the first time.
        /// @return The texture, GetMissingTexture() if it cannot be loaded, or nullptr for an empty handle.
        Texture2D* Get(AssetHandle<Texture2D> handle);

        /// @brief Returns a material, made the first time with its textures.
        /// @return The material, the material of the checkerboard if it cannot be made, or nullptr for an empty handle.
        Material* Get(AssetHandle<Material> handle);

        /// @brief Returns an environment, made the first time.
        /// @return The environment, or nullptr if it cannot be made or for an empty handle.
        Environment* Get(AssetHandle<Environment> handle);

        /// @brief Returns a mesh, read with all the meshes of its model file the first time, or one of the Primitives.
        /// @return The mesh, or nullptr if it cannot be read or for an empty handle.
        Mesh* Get(AssetHandle<Mesh> handle);

        /// @brief Returns a model, read from its file the first time, with its meshes.
        /// @return The model, or nullptr if it cannot be read or for an empty handle.
        const Model* Get(AssetHandle<Model> handle);

        /// @brief Returns the description of a material, read the first time, for example to edit it.
        /// @return The description, or nullptr if the material cannot be read or was added without a description.
        const MaterialDescription* GetDescription(AssetHandle<Material> handle);

        /// @brief Replaces the description of a material and makes its material again. Get() then gives the new
        /// material. The file is not written, see SaveMaterial().
        /// @return False if the handle is not the one of a material or if the new material cannot be made: the material
        /// is then unchanged. The reason is logged as an engine error.
        bool SetDescription(AssetHandle<Material> handle, MaterialDescription description);

        /// @brief Writes the description of a material into its file.
        /// @return False if the material has no file or the file cannot be written. The reason is logged as an engine
        /// error.
        bool SaveMaterial(AssetHandle<Material> handle);

        /// @brief Returns the magenta and black checkerboard that replaces the textures that cannot be loaded, made the
        /// first time, or nullptr if the graphics API cannot create it.
        Texture2D* GetMissingTexture();

    private:
        struct MaterialEntry
        {
            MaterialDescription Description;
            Scope<Quasar::Material> Material;
            bool Described = true;
        };

        std::filesystem::path Resolve(const std::filesystem::path& file) const;
        std::string ToRegistryPath(const std::filesystem::path& file) const;
        UUID Register(AssetType type, const std::filesystem::path& file, const AssetMetadata& settings);
        UUID GenerateMemoryId() const;
        const AssetMetadata* FindMetadata(UUID id, AssetType type);
        Scope<Quasar::Material> MakeMaterial(const MaterialDescription& description);
        MaterialEntry* FindMaterial(AssetHandle<Material> handle);
        Scope<Model> LoadModel(const AssetMetadata& metadata);
        Scope<Model> BuildModel(const AssetMetadata& metadata, const ImportedModel& imported);
        std::size_t AddMissingMaps(MaterialDescription& description, const PbrTextureFiles& files, const std::filesystem::path& packedFile);
        Scope<Mesh> MakeBuiltinMesh(AssetHandle<Mesh> handle) const;
        Material* GetMissingMaterial();
        void Clear();

        GraphicsContext* m_Context;
        const PipelineLibrary* m_Pipelines;
        std::filesystem::path m_Directory;
        AssetRegistry m_Registry;
        Scope<Texture2D> m_MissingTexture;
        std::unordered_map<UUID, Scope<Texture2D>> m_Textures;
        std::unordered_map<UUID, Scope<Environment>> m_Environments;
        std::unordered_map<UUID, Scope<Mesh>> m_Meshes;
        std::unordered_map<UUID, Scope<Model>> m_Models;
        Scope<Quasar::Material> m_MissingMaterial;
        std::unordered_map<UUID, MaterialEntry> m_Materials;
        std::unordered_set<UUID> m_Reported;
    };
}
