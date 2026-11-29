#include <asset/ModelAssets.h>

#include <quasar/io/File.h>
#include <quasar/io/Path.h>
#include <quasar/renderer/Color.h>
#include <quasar/renderer/material/PipelineLibrary.h>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <optional>
#include <string_view>

namespace Quasar
{
    std::filesystem::path GetModelMaterialFile(const std::filesystem::path& model, const ImportedModel& imported, std::size_t index)
    {
        const std::string& name = imported.Materials[index].Name;
        const bool unique = std::ranges::count(imported.Materials, name, &ImportedMaterial::Name) == 1;
        const std::string suffix = IsValidFileName(name) && unique ? name : std::to_string(index);
        return model.parent_path() / "Materials" / PathFromUtf8(PathToUtf8(model.stem()) + "_" + suffix + std::string(MaterialFileExtension));
    }

    std::filesystem::path GetModelTextureFile(const std::filesystem::path& model, std::size_t index, const std::string& extension)
    {
        return model.parent_path() / "Textures" / PathFromUtf8(PathToUtf8(model.stem()) + "_" + std::to_string(index) + "." + extension);
    }

    std::filesystem::path GetModelOrmFile(const std::filesystem::path& model, const std::filesystem::path& color)
    {
        return model.parent_path() / "Textures" / PathFromUtf8(PathToUtf8(color.stem()) + "_ORM.png");
    }

    bool WriteModelTexture(const ImportedTexture& texture, const std::filesystem::path& file)
    {
        return texture.Pixels ? texture.Pixels->WritePng(file) : WriteBinaryFile(file, texture.Encoded);
    }

    MaterialDescription DescribeModelMaterial(const ImportedMaterial& material, const std::vector<AssetHandle<Texture2D>>& textures)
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
