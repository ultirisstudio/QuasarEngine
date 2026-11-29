#include <quasar/asset/AssetRegistry.h>

#include <io/YamlFile.h>

#include <quasar/io/File.h>
#include <quasar/io/Path.h>
#include <quasar/log/Log.h>

#include <array>
#include <cstdint>
#include <string>
#include <utility>

namespace Quasar
{
    namespace
    {
        std::string GetKey(AssetType type, const std::string& path, std::uint32_t index)
        {
            return type == AssetType::Mesh ? path + "#" + std::to_string(index) : path;
        }

        std::string GetKey(const AssetMetadata& metadata)
        {
            return GetKey(metadata.Type, metadata.Path, metadata.Index);
        }

        constexpr std::array<std::pair<TextureFilter, std::string_view>, 2> FilterNames{
            {{TextureFilter::Nearest, "Nearest"}, {TextureFilter::Linear, "Linear"}}};
        constexpr std::array<std::pair<TextureWrap, std::string_view>, 3> WrapNames{
            {{TextureWrap::Repeat, "Repeat"}, {TextureWrap::MirroredRepeat, "MirroredRepeat"}, {TextureWrap::ClampToEdge, "ClampToEdge"}}};

        template <typename Value, std::size_t Count>
        std::string_view ToName(const std::array<std::pair<Value, std::string_view>, Count>& names, Value value)
        {
            for (const auto& [entry, name] : names)
            {
                if (entry == value)
                {
                    return name;
                }
            }
            return names.front().second;
        }

        template <typename Value, std::size_t Count>
        void ReadName(const std::array<std::pair<Value, std::string_view>, Count>& names, const YAML::Node& node, Value& value)
        {
            const std::optional<std::string> text = ReadScalar(node);
            for (const auto& [entry, name] : names)
            {
                if (text == name)
                {
                    value = entry;
                }
            }
        }

        void ReadBool(const YAML::Node& node, bool& value)
        {
            if (const std::optional<std::string> text = ReadScalar(node); text == "true" || text == "false")
            {
                value = *text == "true";
            }
        }

        void ReadSettings(const YAML::Node& node, AssetMetadata& metadata)
        {
            if (metadata.Type == AssetType::Texture)
            {
                ReadBool(node["Color"], metadata.Texture.Color);
                ReadName(FilterNames, node["Filter"], metadata.Texture.Filter);
                ReadName(WrapNames, node["Wrap"], metadata.Texture.Wrap);
                ReadBool(node["Mipmaps"], metadata.Texture.Mipmaps);
            }
            else if (metadata.Type == AssetType::Environment)
            {
                if (const std::optional<std::uint32_t> size = ReadNumber<std::uint32_t>(node["Size"]); size && *size > 0)
                {
                    metadata.Environment.Size = *size;
                }
                if (const std::optional<float> threshold = ReadNumber<float>(node["SunThreshold"]); threshold && *threshold >= 0.0f)
                {
                    metadata.Environment.SunThreshold = *threshold;
                }
                ReadBool(node["Normalize"], metadata.Environment.Normalize);
            }
            else if (metadata.Type == AssetType::Model)
            {
                if (const std::optional<float> scale = ReadNumber<float>(node["Scale"]); scale && *scale > 0.0f)
                {
                    metadata.Model.Scale = *scale;
                }
                ReadBool(node["FindMaps"], metadata.Model.FindMaps);
            }
            else if (metadata.Type == AssetType::Mesh)
            {
                metadata.Index = ReadNumber<std::uint32_t>(node["Index"]).value_or(0);
            }
        }

        void WriteSettings(YAML::Emitter& out, const AssetMetadata& metadata)
        {
            if (metadata.Type == AssetType::Texture)
            {
                out << YAML::Key << "Color" << YAML::Value << metadata.Texture.Color;
                out << YAML::Key << "Filter" << YAML::Value << std::string(ToName(FilterNames, metadata.Texture.Filter));
                out << YAML::Key << "Wrap" << YAML::Value << std::string(ToName(WrapNames, metadata.Texture.Wrap));
                out << YAML::Key << "Mipmaps" << YAML::Value << metadata.Texture.Mipmaps;
            }
            else if (metadata.Type == AssetType::Environment)
            {
                out << YAML::Key << "Size" << YAML::Value << metadata.Environment.Size;
                out << YAML::Key << "SunThreshold" << YAML::Value << FormatNumber(metadata.Environment.SunThreshold);
                out << YAML::Key << "Normalize" << YAML::Value << metadata.Environment.Normalize;
            }
            else if (metadata.Type == AssetType::Model)
            {
                out << YAML::Key << "Scale" << YAML::Value << FormatNumber(metadata.Model.Scale);
                out << YAML::Key << "FindMaps" << YAML::Value << metadata.Model.FindMaps;
            }
            else if (metadata.Type == AssetType::Mesh)
            {
                out << YAML::Key << "Index" << YAML::Value << metadata.Index;
            }
        }
    }

    TextureSpecification TextureImportSettings::ToSpecification() const
    {
        return {.Format = Color ? TextureFormat::Srgba8 : TextureFormat::Rgba8, .Filter = Filter, .Wrap = Wrap, .Mipmaps = Mipmaps};
    }

    UUID AssetRegistry::Add(AssetMetadata metadata)
    {
        metadata.Path = NormalizePath(PathFromUtf8(metadata.Path));
        if (const auto found = m_Paths.find(GetKey(metadata)); found != m_Paths.end())
        {
            if (m_Assets.at(found->second).Type != metadata.Type)
            {
                QUASAR_ENGINE_ERROR("Cannot register '{}' as a {}: it is already registered as a {}", metadata.Path, GetAssetTypeName(metadata.Type),
                                    GetAssetTypeName(m_Assets.at(found->second).Type));
                return {};
            }
            return found->second;
        }
        UUID id = UUID::Generate();
        while (m_Assets.contains(id))
        {
            id = UUID::Generate();
        }
        return Add(id, std::move(metadata)) ? id : UUID();
    }

    bool AssetRegistry::Add(UUID id, AssetMetadata metadata)
    {
        metadata.Path = NormalizePath(PathFromUtf8(metadata.Path));
        if (!id.IsValid() || m_Assets.contains(id))
        {
            QUASAR_ENGINE_ERROR("Cannot register '{}' with the UUID {}: it is invalid or already used", metadata.Path, id);
            return false;
        }
        if (metadata.Path.empty() || m_Paths.contains(GetKey(metadata)))
        {
            QUASAR_ENGINE_ERROR("Cannot register the asset {} at '{}': its path is empty or already registered", id, metadata.Path);
            return false;
        }
        m_Paths.emplace(GetKey(metadata), id);
        m_Assets.emplace(id, std::move(metadata));
        return true;
    }

    const AssetMetadata* AssetRegistry::Find(UUID id) const
    {
        const auto found = m_Assets.find(id);
        return found != m_Assets.end() ? &found->second : nullptr;
    }

    std::optional<UUID> AssetRegistry::FindByPath(const std::filesystem::path& path) const
    {
        const auto found = m_Paths.find(NormalizePath(path));
        return found != m_Paths.end() ? std::optional(found->second) : std::nullopt;
    }

    std::optional<UUID> AssetRegistry::FindMesh(const std::filesystem::path& path, std::uint32_t index) const
    {
        const auto found = m_Paths.find(GetKey(AssetType::Mesh, NormalizePath(path), index));
        return found != m_Paths.end() ? std::optional(found->second) : std::nullopt;
    }

    bool AssetRegistry::Remove(UUID id)
    {
        const auto found = m_Assets.find(id);
        if (found == m_Assets.end())
        {
            return false;
        }
        m_Paths.erase(GetKey(found->second));
        m_Assets.erase(found);
        return true;
    }

    std::string AssetRegistry::Serialize() const
    {
        YAML::Emitter out;
        out << YAML::BeginMap << YAML::Key << "Assets" << YAML::Value << YAML::BeginSeq;
        for (const auto& [id, metadata] : m_Assets)
        {
            out << YAML::BeginMap;
            out << YAML::Key << "Id" << YAML::Value << id.ToString();
            out << YAML::Key << "Type" << YAML::Value << std::string(GetAssetTypeName(metadata.Type));
            out << YAML::Key << "Path" << YAML::Value << metadata.Path;
            WriteSettings(out, metadata);
            out << YAML::EndMap;
        }
        out << YAML::EndSeq << YAML::EndMap;
        return std::string(out.c_str()) + "\n";
    }

    std::optional<AssetRegistry> AssetRegistry::Parse(const std::string& text, std::string_view source)
    {
        const std::optional<YAML::Node> root = ParseYaml(text, source);
        if (!root)
        {
            return std::nullopt;
        }
        const YAML::Node assets = root->IsMap() ? (*root)["Assets"] : YAML::Node();
        if (!assets.IsDefined() || !assets.IsSequence())
        {
            QUASAR_ENGINE_ERROR("Cannot read {}: it has no list of assets", source);
            return std::nullopt;
        }

        AssetRegistry registry;
        for (const YAML::Node& node : assets)
        {
            const std::optional<std::string> idText = ReadScalar(node["Id"]);
            const std::optional<UUID> id = idText ? UUID::FromString(*idText) : std::nullopt;
            const std::optional<std::string> typeName = ReadScalar(node["Type"]);
            const std::optional<AssetType> type = typeName ? ParseAssetType(*typeName) : std::nullopt;
            const std::optional<std::string> path = ReadScalar(node["Path"]);
            if (!id || !type || !path)
            {
                QUASAR_ENGINE_WARN("An asset of {} is left out: it needs an Id, a Type and a Path", source);
                continue;
            }
            AssetMetadata metadata{.Type = *type, .Path = *path};
            ReadSettings(node, metadata);
            registry.Add(*id, std::move(metadata));
        }
        return registry;
    }

    bool AssetRegistry::Save(const std::filesystem::path& file) const
    {
        return WriteTextFile(file, Serialize());
    }

    std::optional<AssetRegistry> AssetRegistry::Load(const std::filesystem::path& file)
    {
        const std::optional<std::string> text = ReadTextFile(file);
        if (!text)
        {
            return std::nullopt;
        }
        return Parse(*text, "'" + PathToUtf8(file) + "'");
    }
}
