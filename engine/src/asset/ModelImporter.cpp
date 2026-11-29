#include <asset/ModelImporter.h>

#include <quasar/io/Path.h>
#include <quasar/log/Log.h>

#include <assimp/GltfMaterial.h>
#include <assimp/Importer.hpp>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/matrix.hpp>
#include <glm/vec2.hpp>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <span>
#include <string_view>
#include <utility>

namespace Quasar
{
    namespace
    {
        constexpr unsigned int PostProcessing = aiProcess_Triangulate | aiProcess_GenSmoothNormals | aiProcess_JoinIdenticalVertices | aiProcess_FlipUVs |
                                                aiProcess_SortByPType | aiProcess_ImproveCacheLocality | aiProcess_ValidateDataStructure;
        constexpr float DefaultAlphaCutoff = 0.5f;

        class TextureList
        {
        public:
            TextureList(const aiScene& scene, std::filesystem::path folder) : m_Scene(&scene), m_Folder(std::move(folder)) {}

            std::optional<std::size_t> Find(const aiMaterial& material, std::initializer_list<aiTextureType> types, bool color)
            {
                for (const aiTextureType type : types)
                {
                    aiString path;
                    if (material.GetTexture(type, 0, &path) == aiReturn_SUCCESS && path.length > 0)
                    {
                        return Add(path.C_Str(), color);
                    }
                }
                return std::nullopt;
            }

            std::vector<ImportedTexture> Take() { return std::move(m_Textures); }

        private:
            std::size_t Add(const std::string& path, bool color)
            {
                for (std::size_t index = 0; index < m_Paths.size(); ++index)
                {
                    if (m_Paths[index] == path)
                    {
                        m_Textures[index].Color = m_Textures[index].Color && color;
                        return index;
                    }
                }
                ImportedTexture texture{.Color = color};
                if (const aiTexture* embedded = m_Scene->GetEmbeddedTexture(path.c_str()); embedded != nullptr)
                {
                    ReadEmbedded(*embedded, texture);
                }
                else
                {
                    texture.File = (m_Folder / PathFromUtf8(path)).lexically_normal();
                }
                m_Paths.push_back(path);
                m_Textures.push_back(std::move(texture));
                return m_Textures.size() - 1;
            }

            static void ReadEmbedded(const aiTexture& embedded, ImportedTexture& texture)
            {
                if (embedded.mHeight == 0)
                {
                    const std::size_t texelCount = (std::size_t{embedded.mWidth} + sizeof(aiTexel) - 1) / sizeof(aiTexel);
                    const std::span<const std::byte> bytes = std::as_bytes(std::span(embedded.pcData, texelCount)).first(embedded.mWidth);
                    texture.Encoded.assign(bytes.begin(), bytes.end());
                    const std::string hint(std::begin(embedded.achFormatHint), std::ranges::find(embedded.achFormatHint, '\0'));
                    texture.Extension = hint.empty() ? "png" : hint;
                    return;
                }
                Image image{.Width = embedded.mWidth, .Height = embedded.mHeight, .Pixels = {}};
                const std::span<const aiTexel> texels(embedded.pcData, std::size_t{embedded.mWidth} * embedded.mHeight);
                image.Pixels.reserve(texels.size() * 4);
                for (const aiTexel& texel : texels)
                {
                    for (const unsigned char channel : {texel.r, texel.g, texel.b, texel.a})
                    {
                        image.Pixels.push_back(static_cast<std::byte>(channel));
                    }
                }
                texture.Pixels = std::move(image);
                texture.Extension = "png";
            }

            const aiScene* m_Scene;
            std::filesystem::path m_Folder;
            std::vector<std::string> m_Paths;
            std::vector<ImportedTexture> m_Textures;
        };

        std::optional<float> ReadFloat(const aiMaterial& material, const char* key, unsigned int type, unsigned int index)
        {
            float value = 0.0f;
            return material.Get(key, type, index, value) == aiReturn_SUCCESS ? std::optional(value) : std::nullopt;
        }

        std::optional<glm::vec4> ReadColor(const aiMaterial& material, const char* key, unsigned int type, unsigned int index)
        {
            aiColor4D color;
            return material.Get(key, type, index, color) == aiReturn_SUCCESS ? std::optional(glm::vec4(color.r, color.g, color.b, color.a)) : std::nullopt;
        }

        ImportedMaterial ReadMaterial(const aiMaterial& material, TextureList& textures)
        {
            ImportedMaterial imported{.Name = material.GetName().C_Str()};
            imported.BaseColor = ReadColor(material, AI_MATKEY_BASE_COLOR);
            if (!imported.BaseColor)
            {
                imported.BaseColor = ReadColor(material, AI_MATKEY_COLOR_DIFFUSE);
            }
            imported.Metallic = ReadFloat(material, AI_MATKEY_METALLIC_FACTOR);
            imported.Roughness = ReadFloat(material, AI_MATKEY_ROUGHNESS_FACTOR);
            if (const std::optional<glm::vec4> emissive = ReadColor(material, AI_MATKEY_COLOR_EMISSIVE))
            {
                imported.Emissive = glm::vec3(*emissive);
            }
            imported.EmissiveIntensity = ReadFloat(material, AI_MATKEY_EMISSIVE_INTENSITY);
            aiString alphaMode;
            if (material.Get(AI_MATKEY_GLTF_ALPHAMODE, alphaMode) == aiReturn_SUCCESS && std::string_view(alphaMode.C_Str()) != "OPAQUE")
            {
                imported.AlphaCutoff = ReadFloat(material, AI_MATKEY_GLTF_ALPHACUTOFF).value_or(DefaultAlphaCutoff);
            }
            int twoSided = 0;
            imported.DoubleSided = material.Get(AI_MATKEY_TWOSIDED, twoSided) == aiReturn_SUCCESS && twoSided != 0;
            imported.ColorTexture = textures.Find(material, {aiTextureType_BASE_COLOR, aiTextureType_DIFFUSE}, true);
            imported.NormalTexture = textures.Find(material, {aiTextureType_NORMALS}, false);
            imported.MetallicRoughnessTexture = textures.Find(material, {aiTextureType_GLTF_METALLIC_ROUGHNESS}, false);
            imported.OcclusionTexture = textures.Find(material, {aiTextureType_LIGHTMAP, aiTextureType_AMBIENT_OCCLUSION}, false);
            imported.EmissiveTexture = textures.Find(material, {aiTextureType_EMISSIVE}, true);
            return imported;
        }

        ImportedMesh ReadMesh(const aiMesh& mesh)
        {
            ImportedMesh imported{.Data = {}, .Material = mesh.mMaterialIndex};
            if ((mesh.mPrimitiveTypes & aiPrimitiveType_TRIANGLE) == 0 || !mesh.HasNormals())
            {
                return imported;
            }
            const std::span<const aiVector3D> positions(mesh.mVertices, mesh.mNumVertices);
            const std::span<const aiVector3D> normals(mesh.mNormals, mesh.mNumVertices);
            const std::span<const aiVector3D> texCoords(mesh.mTextureCoords[0], mesh.HasTextureCoords(0) ? mesh.mNumVertices : 0);
            const bool hasTangents = mesh.HasTangentsAndBitangents();
            const std::span<const aiVector3D> tangents(mesh.mTangents, hasTangents ? mesh.mNumVertices : 0);
            const std::span<const aiVector3D> bitangents(mesh.mBitangents, hasTangents ? mesh.mNumVertices : 0);
            imported.Data.Vertices.reserve(mesh.mNumVertices);
            for (std::size_t index = 0; index < positions.size(); ++index)
            {
                Vertex vertex{.Position = {positions[index].x, positions[index].y, positions[index].z},
                              .Normal = glm::normalize(glm::vec3(normals[index].x, normals[index].y, normals[index].z))};
                if (!texCoords.empty())
                {
                    vertex.TexCoord = {texCoords[index].x, texCoords[index].y};
                }
                if (hasTangents)
                {
                    const glm::vec3 tangent(tangents[index].x, tangents[index].y, tangents[index].z);
                    const glm::vec3 bitangent(bitangents[index].x, bitangents[index].y, bitangents[index].z);
                    vertex.Tangent = glm::vec4(tangent, glm::dot(glm::cross(vertex.Normal, tangent), bitangent) < 0.0f ? -1.0f : 1.0f);
                }
                imported.Data.Vertices.push_back(vertex);
            }
            for (const aiFace& face : std::span(mesh.mFaces, mesh.mNumFaces))
            {
                if (face.mNumIndices == 3)
                {
                    imported.Data.Indices.insert(imported.Data.Indices.end(), face.mIndices, std::next(face.mIndices, 3));
                }
            }
            if (!hasTangents)
            {
                imported.Data.GenerateTangents();
            }
            return imported;
        }

        glm::mat4 ToMatrix(const aiMatrix4x4& matrix)
        {
            return glm::transpose(glm::make_mat4(&matrix.a1));
        }

        void ReadNodes(const aiNode& root, std::vector<ImportedNode>& nodes)
        {
            std::vector<std::pair<const aiNode*, std::size_t>> pending{{&root, 0}};
            nodes.push_back({});
            while (!pending.empty())
            {
                const auto [node, slot] = pending.back();
                pending.pop_back();
                ImportedNode& imported = nodes[slot];
                imported.Name = node->mName.C_Str();
                imported.Transform = ToMatrix(node->mTransformation);
                imported.Meshes.assign(node->mMeshes, std::next(node->mMeshes, node->mNumMeshes));
                for (const aiNode* child : std::span(node->mChildren, node->mNumChildren))
                {
                    nodes[slot].Children.push_back(nodes.size());
                    pending.emplace_back(child, nodes.size());
                    nodes.push_back({});
                }
            }
        }
    }

    bool CanImportModelFile(const std::filesystem::path& file)
    {
        const Assimp::Importer importer;
        return file.has_extension() && importer.IsExtensionSupported(PathToUtf8(file.extension()));
    }

    std::optional<ImportedModel> ImportModelFile(const std::filesystem::path& file, float scale)
    {
        Assimp::Importer importer;
        const aiScene* scene = importer.ReadFile(PathToUtf8(file), PostProcessing);
        if (scene == nullptr || scene->mRootNode == nullptr || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE) != 0)
        {
            QUASAR_ENGINE_ERROR("Cannot read the model '{}': {}", PathToUtf8(file), importer.GetErrorString());
            return std::nullopt;
        }

        ImportedModel model;
        TextureList textures(*scene, file.parent_path());
        for (const aiMaterial* material : std::span(scene->mMaterials, scene->mNumMaterials))
        {
            model.Materials.push_back(ReadMaterial(*material, textures));
        }
        model.Textures = textures.Take();
        for (const aiMesh* mesh : std::span(scene->mMeshes, scene->mNumMeshes))
        {
            model.Meshes.push_back(ReadMesh(*mesh));
        }
        ReadNodes(*scene->mRootNode, model.Nodes);
        model.Nodes.front().Transform = glm::scale(glm::mat4(1.0f), glm::vec3(scale)) * model.Nodes.front().Transform;
        return model;
    }
}
