#include <quasar/asset/AssetManager.h>

#include <asset/ModelImporter.h>

#include <quasar/io/File.h>
#include <quasar/io/Path.h>
#include <quasar/log/Log.h>
#include <quasar/renderer/Color.h>
#include <quasar/renderer/Image.h>
#include <quasar/renderer/material/PbrTextureFiles.h>
#include <quasar/renderer/mesh/Primitives.h>

#include <glm/vec3.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace Quasar
{
    namespace
    {
        constexpr std::uint32_t CheckerboardSize = 8;
        constexpr std::array<std::uint8_t, 4> CheckerMagenta{255, 0, 255, 255};
        constexpr std::array<std::uint8_t, 4> CheckerBlack{0, 0, 0, 255};
        constexpr std::uint8_t HalfRough = 128;

        bool Exists(const std::filesystem::path& path)
        {
            std::error_code error;
            return std::filesystem::exists(path, error);
        }

        void SetValue(Material& material, const std::string& name, const MaterialValue& value)
        {
            std::visit(
                [&material, &name]<typename Value>(const Value& data)
                {
                    if constexpr (std::is_same_v<Value, float>)
                    {
                        const UniformBlockLayout& layout = material.GetSpecification().Uniforms;
                        const std::optional<std::size_t> member = layout.Find(name);
                        if (member && layout.GetMembers().at(*member).Type == UniformType::Int)
                        {
                            material.SetInt(name, static_cast<int>(data));
                        }
                        else
                        {
                            material.SetFloat(name, data);
                        }
                    }
                    else if constexpr (std::is_same_v<Value, glm::vec2>)
                    {
                        material.SetVec2(name, data);
                    }
                    else if constexpr (std::is_same_v<Value, glm::vec3>)
                    {
                        material.SetVec3(name, data);
                    }
                    else
                    {
                        material.SetVec4(name, data);
                    }
                },
                value);
        }

        std::optional<Image> PackMetallicRoughness(const PbrTextureFiles& files)
        {
            const auto read = [](const std::filesystem::path& file) { return file.empty() ? std::nullopt : Image::FromFile(file); };
            const std::optional<Image> occlusion = read(files.Occlusion);
            const std::optional<Image> roughness = read(files.Roughness);
            const std::optional<Image> metalness = read(files.Metalness);
            const auto channel = [](const std::optional<Image>& image, std::uint8_t value)
            { return image ? ImageChannel{.Source = &*image} : ImageChannel{.Value = value}; };
            return Image::CombineChannels({channel(occlusion, 255), channel(roughness, HalfRough), channel(metalness, 0), ImageChannel{}});
        }

        bool WritePackedMaps(const PbrTextureFiles& files, const std::filesystem::path& file)
        {
            const std::optional<Image> packed = PackMetallicRoughness(files);
            return packed && packed->WritePng(file);
        }

        std::filesystem::path GetMaterialFile(const std::filesystem::path& model, const ImportedModel& imported, std::size_t index)
        {
            const std::string& name = imported.Materials[index].Name;
            const bool unique = std::ranges::count(imported.Materials, name, &ImportedMaterial::Name) == 1;
            const std::string suffix = IsValidFileName(name) && unique ? name : std::to_string(index);
            return model.parent_path() / "Materials" / PathFromUtf8(PathToUtf8(model.stem()) + "_" + suffix + std::string(MaterialFileExtension));
        }

        std::filesystem::path GetTextureFile(const std::filesystem::path& model, std::size_t index, const std::string& extension)
        {
            return model.parent_path() / "Textures" / PathFromUtf8(PathToUtf8(model.stem()) + "_" + std::to_string(index) + "." + extension);
        }

        bool WriteTexture(const ImportedTexture& texture, const std::filesystem::path& file)
        {
            if (Exists(file))
            {
                return true;
            }
            return texture.Pixels ? texture.Pixels->WritePng(file) : WriteBinaryFile(file, texture.Encoded);
        }

        MaterialDescription Describe(const ImportedMaterial& material, const std::vector<AssetHandle<Texture2D>>& textures)
        {
            MaterialDescription description;
            if (material.BaseColor)
            {
                description.Values.insert_or_assign("Color", glm::vec4(LinearToSrgb(glm::vec3(*material.BaseColor)), material.BaseColor->w));
            }
            if (material.Metallic)
            {
                description.Values.insert_or_assign("Metallic", *material.Metallic);
            }
            if (material.Roughness)
            {
                description.Values.insert_or_assign("Roughness", *material.Roughness);
            }
            if (material.Emissive && *material.Emissive != glm::vec3(0.0f))
            {
                description.Values.insert_or_assign("Emissive", LinearToSrgb(*material.Emissive));
            }
            if (material.EmissiveIntensity)
            {
                description.Values.insert_or_assign("EmissiveIntensity", *material.EmissiveIntensity);
            }
            if (material.AlphaCutoff)
            {
                description.Values.insert_or_assign("AlphaCutoff", *material.AlphaCutoff);
            }
            if (material.DoubleSided)
            {
                description.Pipeline = PipelineLibrary::PbrDoubleSided;
            }
            const auto setTexture = [&description, &textures](std::string_view name, const std::optional<std::size_t>& texture)
            {
                if (texture && textures.at(*texture).IsValid())
                {
                    description.Textures.insert_or_assign(std::string(name), textures.at(*texture));
                }
            };
            setTexture("Texture", material.ColorTexture);
            setTexture("NormalMap", material.NormalTexture);
            setTexture("MetallicRoughnessMap", material.MetallicRoughnessTexture);
            setTexture("OcclusionMap", material.OcclusionTexture);
            setTexture("EmissiveMap", material.EmissiveTexture);
            return description;
        }
    }

    AssetManager::AssetManager(GraphicsContext& context, const PipelineLibrary& pipelines) : m_Context(&context), m_Pipelines(&pipelines) {}

    AssetManager::~AssetManager()
    {
        Clear();
    }

    bool AssetManager::Open(const std::filesystem::path& directory)
    {
        Clear();
        m_Directory = directory;
        m_Registry = {};
        const std::filesystem::path file = directory / RegistryFileName;
        if (!Exists(file))
        {
            return true;
        }
        std::optional<AssetRegistry> registry = AssetRegistry::Load(file);
        if (!registry)
        {
            return false;
        }
        m_Registry = std::move(*registry);
        return true;
    }

    bool AssetManager::Save() const
    {
        return m_Registry.Save(Resolve(std::filesystem::path(RegistryFileName)));
    }

    AssetHandle<Texture2D> AssetManager::ImportTexture(const std::filesystem::path& file, const TextureImportSettings& settings)
    {
        return AssetHandle<Texture2D>(Register(AssetType::Texture, file, {.Texture = settings}));
    }

    AssetHandle<Environment> AssetManager::ImportEnvironment(const std::filesystem::path& file, const EnvironmentImportSettings& settings)
    {
        return AssetHandle<Environment>(Register(AssetType::Environment, file, {.Environment = settings}));
    }

    AssetHandle<Material> AssetManager::ImportMaterial(const std::filesystem::path& file)
    {
        return AssetHandle<Material>(Register(AssetType::Material, file, {}));
    }

    AssetHandle<Material> AssetManager::ImportPbrMaterial(const std::filesystem::path& folder)
    {
        const std::filesystem::path directory = Resolve(folder).lexically_normal();
        const std::filesystem::path name = directory.has_filename() ? directory.filename() : directory.parent_path().filename();
        const std::filesystem::path materialFile = directory / (name.native() + PathFromUtf8(MaterialFileExtension).native());
        if (Exists(materialFile))
        {
            return ImportMaterial(materialFile);
        }

        const PbrTextureFiles files = PbrTextureFiles::FromFolder(directory);
        if (files.IsEmpty())
        {
            QUASAR_ENGINE_ERROR("Cannot import the PBR material of '{}': the folder has no maps", PathToUtf8(directory));
            return {};
        }
        MaterialDescription description;
        AddMissingMaps(description, files, directory / (name.native() + PathFromUtf8("_ORM.png").native()));
        return CreateMaterial(std::move(description), materialFile);
    }

    std::size_t AssetManager::AddMissingMaps(MaterialDescription& description, const PbrTextureFiles& files, const std::filesystem::path& packedFile)
    {
        std::size_t added = 0;
        const auto addMap = [this, &description, &added](std::string_view slot, const std::filesystem::path& file, bool color)
        {
            if (!file.empty() && !description.Textures.contains(slot))
            {
                description.Textures.insert_or_assign(std::string(slot), ImportTexture(file, {.Color = color}));
                ++added;
                return true;
            }
            return false;
        };
        addMap("Texture", files.Color, true);
        addMap("NormalMap", files.Normal, false);
        if (addMap("EmissiveMap", files.Emissive, true))
        {
            description.Values.insert_or_assign("Emissive", glm::vec3(1.0f));
        }
        std::filesystem::path metallicRoughness = files.MetallicRoughness;
        if (metallicRoughness.empty() && (!files.Roughness.empty() || !files.Metalness.empty()) && !description.Textures.contains("MetallicRoughnessMap"))
        {
            if (Exists(packedFile) || WritePackedMaps(files, packedFile))
            {
                metallicRoughness = packedFile;
            }
        }
        if (addMap("MetallicRoughnessMap", metallicRoughness, false))
        {
            description.Values.insert_or_assign("Roughness", 1.0f);
            description.Values.insert_or_assign("Metallic", 1.0f);
        }
        const bool packed = files.MetallicRoughness.empty() && !metallicRoughness.empty();
        addMap("OcclusionMap", packed && !files.Occlusion.empty() ? metallicRoughness : files.Occlusion, false);
        return added;
    }

    AssetHandle<Model> AssetManager::ImportModel(const std::filesystem::path& file, const ModelImportSettings& settings)
    {
        if (const std::optional<UUID> known = m_Registry.FindByPath(ToRegistryPath(file)); known && m_Registry.Find(*known)->Type == AssetType::Model)
        {
            return AssetHandle<Model>(*known);
        }
        const std::filesystem::path model = Resolve(file);
        const std::optional<ImportedModel> imported = ImportModelFile(model, settings.Scale);
        if (!imported)
        {
            return {};
        }
        const UUID id = Register(AssetType::Model, file, {.Model = settings});
        if (!id.IsValid())
        {
            return {};
        }

        const std::string path = m_Registry.Find(id)->Path;
        for (std::uint32_t index = 0; index < imported->Meshes.size(); ++index)
        {
            m_Registry.Add({.Type = AssetType::Mesh, .Path = path, .Index = index});
        }
        std::vector<AssetHandle<Texture2D>> textures;
        std::vector<std::filesystem::path> textureFiles;
        for (std::size_t index = 0; index < imported->Textures.size(); ++index)
        {
            const ImportedTexture& texture = imported->Textures[index];
            std::filesystem::path textureFile = texture.File;
            if (textureFile.empty())
            {
                textureFile = GetTextureFile(model, index, texture.Extension);
                if (!WriteTexture(texture, textureFile))
                {
                    textures.emplace_back();
                    textureFiles.emplace_back();
                    continue;
                }
            }
            textures.push_back(ImportTexture(textureFile, {.Color = texture.Color}));
            textureFiles.push_back(texture.File);
        }
        for (std::size_t index = 0; index < imported->Materials.size(); ++index)
        {
            const std::filesystem::path materialFile = GetMaterialFile(model, *imported, index);
            if (Exists(materialFile))
            {
                ImportMaterial(materialFile);
            }
            else
            {
                const ImportedMaterial& material = imported->Materials[index];
                MaterialDescription description = Describe(material, textures);
                if (settings.FindMaps && material.ColorTexture && !textureFiles.at(*material.ColorTexture).empty())
                {
                    const std::filesystem::path& color = textureFiles.at(*material.ColorTexture);
                    const std::filesystem::path packedFile = model.parent_path() / "Textures" / (color.stem().native() + PathFromUtf8("_ORM.png").native());
                    if (const std::size_t added = AddMissingMaps(description, PbrTextureFiles::FromColorFile(color), packedFile); added > 0)
                    {
                        QUASAR_ENGINE_INFO("The material '{}' of '{}' takes {} maps from the files next to its base color", material.Name, PathToUtf8(file),
                                           added);
                    }
                }
                CreateMaterial(std::move(description), materialFile);
            }
        }
        m_Models.insert_or_assign(id, BuildModel(*m_Registry.Find(id), *imported));
        return AssetHandle<Model>(id);
    }

    AssetHandle<Material> AssetManager::CreateMaterial(MaterialDescription description, const std::filesystem::path& file)
    {
        Scope<Quasar::Material> material = MakeMaterial(description);
        if (material == nullptr)
        {
            return {};
        }
        UUID id;
        if (file.empty())
        {
            id = GenerateMemoryId();
        }
        else
        {
            if (!description.Save(Resolve(file)))
            {
                return {};
            }
            id = Register(AssetType::Material, file, {});
            if (!id.IsValid())
            {
                return {};
            }
        }
        m_Materials.insert_or_assign(id, MaterialEntry{.Description = std::move(description), .Material = std::move(material)});
        return AssetHandle<Material>(id);
    }

    AssetHandle<Material> AssetManager::Add(Scope<Material> material)
    {
        if (material == nullptr)
        {
            return {};
        }
        const UUID id = GenerateMemoryId();
        m_Materials.emplace(id, MaterialEntry{.Description = {}, .Material = std::move(material), .Described = false});
        return AssetHandle<Material>(id);
    }

    AssetHandle<Texture2D> AssetManager::Add(Scope<Texture2D> texture)
    {
        if (texture == nullptr)
        {
            return {};
        }
        const UUID id = GenerateMemoryId();
        m_Textures.emplace(id, std::move(texture));
        return AssetHandle<Texture2D>(id);
    }

    AssetHandle<Environment> AssetManager::Add(Scope<Environment> environment)
    {
        if (environment == nullptr)
        {
            return {};
        }
        const UUID id = GenerateMemoryId();
        m_Environments.emplace(id, std::move(environment));
        return AssetHandle<Environment>(id);
    }

    Texture2D* AssetManager::Get(AssetHandle<Texture2D> handle)
    {
        if (!handle.IsValid())
        {
            return nullptr;
        }
        auto found = m_Textures.find(handle.GetId());
        if (found == m_Textures.end())
        {
            const AssetMetadata* metadata = FindMetadata(handle.GetId(), AssetType::Texture);
            Scope<Texture2D> texture =
                metadata != nullptr ? Texture2D::Load(*m_Context, Resolve(PathFromUtf8(metadata->Path)), metadata->Texture.ToSpecification()) : nullptr;
            if (metadata != nullptr && texture == nullptr)
            {
                QUASAR_ENGINE_ERROR("The texture '{}' cannot be loaded: a checkerboard replaces it", metadata->Path);
            }
            found = m_Textures.emplace(handle.GetId(), std::move(texture)).first;
        }
        return found->second != nullptr ? found->second.get() : GetMissingTexture();
    }

    Material* AssetManager::Get(AssetHandle<Material> handle)
    {
        if (!handle.IsValid())
        {
            return nullptr;
        }
        const MaterialEntry* entry = FindMaterial(handle);
        return entry != nullptr && entry->Material != nullptr ? entry->Material.get() : GetMissingMaterial();
    }

    Environment* AssetManager::Get(AssetHandle<Environment> handle)
    {
        if (!handle.IsValid())
        {
            return nullptr;
        }
        auto found = m_Environments.find(handle.GetId());
        if (found == m_Environments.end())
        {
            const AssetMetadata* metadata = FindMetadata(handle.GetId(), AssetType::Environment);
            Scope<Environment> environment =
                metadata != nullptr ? Environment::Load(*m_Context, Resolve(PathFromUtf8(metadata->Path)), metadata->Environment.Size) : nullptr;
            if (metadata != nullptr && environment == nullptr)
            {
                QUASAR_ENGINE_ERROR("The environment '{}' cannot be loaded", metadata->Path);
            }
            found = m_Environments.emplace(handle.GetId(), std::move(environment)).first;
        }
        return found->second.get();
    }

    Mesh* AssetManager::Get(AssetHandle<Mesh> handle)
    {
        if (!handle.IsValid())
        {
            return nullptr;
        }
        if (const auto found = m_Meshes.find(handle.GetId()); found != m_Meshes.end())
        {
            return found->second.get();
        }
        if (handle == CubeMesh || handle == SphereMesh || handle == QuadMesh)
        {
            return m_Meshes.emplace(handle.GetId(), MakeBuiltinMesh(handle)).first->second.get();
        }
        if (const AssetMetadata* metadata = FindMetadata(handle.GetId(), AssetType::Mesh); metadata != nullptr)
        {
            if (const std::optional<UUID> model = m_Registry.FindByPath(PathFromUtf8(metadata->Path)))
            {
                Get(AssetHandle<Model>(*model));
            }
        }
        return m_Meshes.try_emplace(handle.GetId()).first->second.get();
    }

    const Model* AssetManager::Get(AssetHandle<Model> handle)
    {
        if (!handle.IsValid())
        {
            return nullptr;
        }
        auto found = m_Models.find(handle.GetId());
        if (found == m_Models.end())
        {
            const AssetMetadata* metadata = FindMetadata(handle.GetId(), AssetType::Model);
            found = m_Models.emplace(handle.GetId(), metadata != nullptr ? LoadModel(*metadata) : nullptr).first;
        }
        return found->second.get();
    }

    const MaterialDescription* AssetManager::GetDescription(AssetHandle<Material> handle)
    {
        const MaterialEntry* entry = handle.IsValid() ? FindMaterial(handle) : nullptr;
        return entry != nullptr && entry->Material != nullptr && entry->Described ? &entry->Description : nullptr;
    }

    bool AssetManager::SetDescription(AssetHandle<Material> handle, MaterialDescription description)
    {
        MaterialEntry* entry = handle.IsValid() ? FindMaterial(handle) : nullptr;
        if (entry == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot change the material {}: it is not a material", handle.GetId());
            return false;
        }
        Scope<Quasar::Material> material = MakeMaterial(description);
        if (material == nullptr)
        {
            return false;
        }
        entry->Description = std::move(description);
        entry->Material = std::move(material);
        entry->Described = true;
        return true;
    }

    bool AssetManager::SaveMaterial(AssetHandle<Material> handle)
    {
        const AssetMetadata* metadata = m_Registry.Find(handle.GetId());
        const MaterialDescription* description = GetDescription(handle);
        if (metadata == nullptr || metadata->Type != AssetType::Material || description == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot save the material {}: it has no material file", handle.GetId());
            return false;
        }
        return description->Save(Resolve(PathFromUtf8(metadata->Path)));
    }

    Texture2D* AssetManager::GetMissingTexture()
    {
        if (m_MissingTexture == nullptr)
        {
            std::vector<std::uint8_t> pixels;
            pixels.reserve(std::size_t{CheckerboardSize} * CheckerboardSize * 4);
            for (std::uint32_t y = 0; y < CheckerboardSize; ++y)
            {
                for (std::uint32_t x = 0; x < CheckerboardSize; ++x)
                {
                    const std::array<std::uint8_t, 4>& color = (x + y) % 2 == 0 ? CheckerMagenta : CheckerBlack;
                    pixels.insert(pixels.end(), color.begin(), color.end());
                }
            }
            m_MissingTexture = m_Context->CreateTexture2D(
                {.Width = CheckerboardSize, .Height = CheckerboardSize, .Filter = TextureFilter::Nearest, .Mipmaps = false}, std::as_bytes(std::span(pixels)));
        }
        return m_MissingTexture.get();
    }

    std::filesystem::path AssetManager::Resolve(const std::filesystem::path& file) const
    {
        return file.is_absolute() || m_Directory.empty() ? file : m_Directory / file;
    }

    std::string AssetManager::ToRegistryPath(const std::filesystem::path& file) const
    {
        if (!file.is_absolute())
        {
            return NormalizePath(file);
        }
        std::error_code error;
        const std::filesystem::path root = m_Directory.empty() ? std::filesystem::current_path(error) : m_Directory;
        return MakeRelativePath(file, root).value_or(NormalizePath(file));
    }

    UUID AssetManager::Register(AssetType type, const std::filesystem::path& file, const AssetMetadata& settings)
    {
        if (!Exists(Resolve(file)))
        {
            QUASAR_ENGINE_ERROR("Cannot import the {} '{}': the file does not exist", GetAssetTypeName(type), PathToUtf8(Resolve(file)));
            return {};
        }
        AssetMetadata metadata = settings;
        metadata.Type = type;
        metadata.Path = ToRegistryPath(file);
        return m_Registry.Add(std::move(metadata));
    }

    UUID AssetManager::GenerateMemoryId() const
    {
        UUID id = UUID::Generate();
        const auto taken = [this](UUID candidate)
        {
            const bool builtin = candidate == CubeMesh.GetId() || candidate == SphereMesh.GetId() || candidate == QuadMesh.GetId();
            return builtin || m_Registry.Find(candidate) != nullptr || m_Textures.contains(candidate) || m_Environments.contains(candidate) ||
                   m_Materials.contains(candidate) || m_Meshes.contains(candidate) || m_Models.contains(candidate);
        };
        while (taken(id))
        {
            id = UUID::Generate();
        }
        return id;
    }

    const AssetMetadata* AssetManager::FindMetadata(UUID id, AssetType type)
    {
        const AssetMetadata* metadata = m_Registry.Find(id);
        if (metadata != nullptr && metadata->Type == type)
        {
            return metadata;
        }
        if (m_Reported.insert(id).second)
        {
            QUASAR_ENGINE_ERROR("The asset {} is not a {} of the registry", id, GetAssetTypeName(type));
        }
        return nullptr;
    }

    Scope<Material> AssetManager::MakeMaterial(const MaterialDescription& description)
    {
        Scope<Quasar::Material> material = m_Pipelines->CreateMaterial(description.Pipeline);
        if (material == nullptr)
        {
            return nullptr;
        }
        for (const auto& [name, value] : description.Values)
        {
            SetValue(*material, name, value);
        }
        for (const auto& [name, texture] : description.Textures)
        {
            material->SetTexture(name, Get(texture));
        }
        return material;
    }

    AssetManager::MaterialEntry* AssetManager::FindMaterial(AssetHandle<Material> handle)
    {
        auto found = m_Materials.find(handle.GetId());
        if (found != m_Materials.end())
        {
            return &found->second;
        }
        const AssetMetadata* metadata = FindMetadata(handle.GetId(), AssetType::Material);
        if (metadata == nullptr)
        {
            return nullptr;
        }
        std::optional<MaterialDescription> description = MaterialDescription::Load(Resolve(PathFromUtf8(metadata->Path)));
        MaterialEntry entry;
        if (description)
        {
            entry.Material = MakeMaterial(*description);
            entry.Description = std::move(*description);
        }
        if (entry.Material == nullptr)
        {
            QUASAR_ENGINE_ERROR("The material '{}' cannot be made: a checkerboard replaces it", metadata->Path);
        }
        return &m_Materials.emplace(handle.GetId(), std::move(entry)).first->second;
    }

    Scope<Model> AssetManager::LoadModel(const AssetMetadata& metadata)
    {
        const std::optional<ImportedModel> imported = ImportModelFile(Resolve(PathFromUtf8(metadata.Path)), metadata.Model.Scale);
        if (!imported)
        {
            return nullptr;
        }
        return BuildModel(metadata, *imported);
    }

    Scope<Model> AssetManager::BuildModel(const AssetMetadata& metadata, const ImportedModel& imported)
    {
        const std::filesystem::path file = Resolve(PathFromUtf8(metadata.Path));
        std::vector<AssetHandle<Mesh>> meshes;
        for (std::uint32_t index = 0; index < imported.Meshes.size(); ++index)
        {
            const std::optional<UUID> id = m_Registry.FindMesh(PathFromUtf8(metadata.Path), index);
            meshes.push_back(id ? AssetHandle<Mesh>(*id) : AssetHandle<Mesh>());
            if (id && !m_Meshes.contains(*id))
            {
                const MeshData& data = imported.Meshes[index].Data;
                m_Meshes.emplace(*id, data.Indices.empty() ? nullptr : Mesh::Create(*m_Context, data));
            }
        }
        std::vector<AssetHandle<Material>> materials;
        for (std::size_t index = 0; index < imported.Materials.size(); ++index)
        {
            const std::optional<UUID> id = m_Registry.FindByPath(ToRegistryPath(GetMaterialFile(file, imported, index)));
            materials.push_back(id ? AssetHandle<Material>(*id) : AssetHandle<Material>());
        }

        Scope<Model> model = CreateScope<Model>();
        for (const ImportedNode& node : imported.Nodes)
        {
            ModelNode& added = model->Nodes.emplace_back(ModelNode{.Name = node.Name, .Transform = node.Transform, .Parts = {}, .Children = node.Children});
            for (const std::size_t mesh : node.Meshes)
            {
                added.Parts.push_back({.Mesh = meshes.at(mesh), .Material = materials.at(imported.Meshes.at(mesh).Material)});
            }
        }
        return model;
    }

    Scope<Mesh> AssetManager::MakeBuiltinMesh(AssetHandle<Mesh> handle) const
    {
        if (handle == CubeMesh)
        {
            return Mesh::Create(*m_Context, Primitives::CreateCube());
        }
        if (handle == SphereMesh)
        {
            return Mesh::Create(*m_Context, Primitives::CreateSphere());
        }
        return Mesh::Create(*m_Context, Primitives::CreateQuad());
    }

    Material* AssetManager::GetMissingMaterial()
    {
        if (m_MissingMaterial == nullptr)
        {
            m_MissingMaterial = m_Pipelines->CreateMaterial(PipelineLibrary::Pbr);
            if (m_MissingMaterial != nullptr)
            {
                m_MissingMaterial->SetTexture("Texture", GetMissingTexture());
            }
        }
        return m_MissingMaterial.get();
    }

    void AssetManager::Clear()
    {
        m_Models.clear();
        m_Meshes.clear();
        m_Materials.clear();
        m_MissingMaterial.reset();
        m_Environments.clear();
        m_Textures.clear();
        m_MissingTexture.reset();
        m_Reported.clear();
    }
}
