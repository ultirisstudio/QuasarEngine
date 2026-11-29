#pragma once

/// \file
/// \brief Places a model in a scene, as a tree of entities.
/// \author Kurogenshi
/// \date 2026-11-29

#include <quasar/asset/Model.h>
#include <quasar/scene/Entity.h>
#include <quasar/scene/Scene.h>

#include <string>

namespace Quasar
{
    /// @brief Creates the entities of a model in a scene: one entity per node, with the same names, parents and
    /// transforms, and a MeshRendererComponent for each mesh of a node.
    ///
    /// A node with one mesh draws it itself. A node with several meshes gets a child entity per mesh, named after the
    /// node, so that each entity draws one mesh. The transform of a node is split into a position, a rotation and a
    /// scale, which loses the shear that some files have.
    /// @param scene The scene.
    /// @param model The model, such as AssetManager::Get() gives it.
    /// @param name The name of the root entity, for example the name of the model file.
    /// @return The root entity, at the root of the scene, which the other entities descend from.
    Entity CreateModelEntities(Scene& scene, const Model& model, std::string name);
}
