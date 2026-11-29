#pragma once

/// \file
/// \brief The mesh and the material that draw an entity.
/// \author Kurogenshi
/// \date 2026-11-19

#include <quasar/asset/AssetHandle.h>
#include <quasar/renderer/material/Material.h>
#include <quasar/renderer/mesh/Mesh.h>

namespace Quasar
{
    /// @brief Draws an entity with a mesh and a material, at its place in the world. See Entity::GetWorldMatrix().
    ///
    /// The mesh and the material are assets, which the AssetManager of the SceneRenderer gives, such as the meshes of the
    /// Primitives, see AssetManager::CubeMesh. An entity without a mesh or a material is not drawn.
    struct MeshRendererComponent
    {
        AssetHandle<Quasar::Mesh> Mesh{};         ///< The mesh to draw.
        AssetHandle<Quasar::Material> Material{}; ///< The material to draw it with.
        bool CastShadows = true;                  ///< Whether the mesh hides the directional light from the surfaces behind it.
    };
}
