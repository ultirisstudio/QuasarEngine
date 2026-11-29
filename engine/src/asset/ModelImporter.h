#pragma once

#include <quasar/renderer/Image.h>
#include <quasar/renderer/mesh/Mesh.h>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace Quasar
{
    struct ImportedTexture
    {
        std::filesystem::path File{};
        std::vector<std::byte> Encoded{};
        std::string Extension{};
        std::optional<Image> Pixels{};
        bool Color = true;
    };

    struct ImportedMaterial
    {
        std::string Name{};
        std::optional<glm::vec4> BaseColor{};
        std::optional<float> Metallic{};
        std::optional<float> Roughness{};
        std::optional<glm::vec3> Emissive{};
        std::optional<float> EmissiveIntensity{};
        std::optional<float> AlphaCutoff{};
        bool DoubleSided = false;
        std::optional<std::size_t> ColorTexture{};
        std::optional<std::size_t> NormalTexture{};
        std::optional<std::size_t> MetallicRoughnessTexture{};
        std::optional<std::size_t> OcclusionTexture{};
        std::optional<std::size_t> EmissiveTexture{};
    };

    struct ImportedMesh
    {
        MeshData Data{};
        std::size_t Material = 0;
    };

    struct ImportedNode
    {
        std::string Name{};
        glm::mat4 Transform{1.0f};
        std::vector<std::size_t> Meshes{};
        std::vector<std::size_t> Children{};
    };

    struct ImportedModel
    {
        std::vector<ImportedMesh> Meshes{};
        std::vector<ImportedMaterial> Materials{};
        std::vector<ImportedTexture> Textures{};
        std::vector<ImportedNode> Nodes{};
    };

    std::optional<ImportedModel> ImportModelFile(const std::filesystem::path& file, float scale);
    bool CanImportModelFile(const std::filesystem::path& file);
}
