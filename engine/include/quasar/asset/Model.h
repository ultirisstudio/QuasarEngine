#pragma once

/// \file
/// \brief Models: the nodes of a model file, such as a glTF file, with their meshes and their materials.
/// \author Kurogenshi
/// \date 2026-11-29

#include <quasar/asset/AssetHandle.h>

#include <glm/mat4x4.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace Quasar
{
    /// @brief A mesh of a node of a model, drawn with its material.
    struct ModelPart
    {
        AssetHandle<Quasar::Mesh> Mesh{};         ///< The mesh.
        AssetHandle<Quasar::Material> Material{}; ///< The material, or an empty handle if the file gives none.

        /// @brief Compares the handles.
        bool operator==(const ModelPart&) const = default;
    };

    /// @brief A node of a model: a name, a place relative to its parent, its meshes and its children.
    struct ModelNode
    {
        std::string Name{};                ///< The name of the node in the file.
        glm::mat4 Transform{1.0f};         ///< The matrix that places the node in the space of its parent.
        std::vector<ModelPart> Parts{};    ///< The meshes of the node.
        std::vector<std::size_t> Children; ///< The numbers of the children in Model::Nodes.
    };

    /// @brief The nodes of a model file, as an AssetManager reads them: a tree whose meshes and materials are assets,
    /// so that a scene can draw the model with entities. See CreateModelEntities().
    struct Model
    {
        /// The nodes, whose first one is the root of the tree, and whose children always come after their parent. The
        /// scale of the import is in the transform of the root.
        std::vector<ModelNode> Nodes{};
    };
}
