#include <quasar/asset/AssetHandle.h>

#include <array>
#include <utility>

namespace Quasar
{
    namespace
    {
        constexpr std::array<std::pair<AssetType, std::string_view>, 3> TypeNames{
            {{AssetType::Texture, "Texture"}, {AssetType::Material, "Material"}, {AssetType::Environment, "Environment"}}};
    }

    std::string_view GetAssetTypeName(AssetType type)
    {
        for (const auto& [value, name] : TypeNames)
        {
            if (value == type)
            {
                return name;
            }
        }
        return "Unknown";
    }

    std::optional<AssetType> ParseAssetType(std::string_view name)
    {
        for (const auto& [value, typeName] : TypeNames)
        {
            if (typeName == name)
            {
                return value;
            }
        }
        return std::nullopt;
    }
}
