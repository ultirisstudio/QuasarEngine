#pragma once

#include <asset/ModelImporter.h>

#include <quasar/asset/AssetHandle.h>
#include <quasar/asset/MaterialDescription.h>

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace Quasar
{
    class Texture2D;

    std::filesystem::path GetModelMaterialFile(const std::filesystem::path& model, const ImportedModel& imported, std::size_t index);
    std::filesystem::path GetModelTextureFile(const std::filesystem::path& model, std::size_t index, const std::string& extension);
    std::filesystem::path GetModelOrmFile(const std::filesystem::path& model, const std::filesystem::path& color);
    bool WriteModelTexture(const ImportedTexture& texture, const std::filesystem::path& file);
    MaterialDescription DescribeModelMaterial(const ImportedMaterial& material, const std::vector<AssetHandle<Texture2D>>& textures);
}
