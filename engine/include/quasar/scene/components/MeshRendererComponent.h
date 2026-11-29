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
    /// The component does not own the mesh, which must stay alive while the scene uses it. The material is an asset,
    /// which the AssetManager of the SceneRenderer gives. An entity without a mesh or a material is not drawn.
    struct MeshRendererComponent
    {
        const Quasar::Mesh* Mesh = nullptr;       ///< The mesh to draw.
        AssetHandle<Quasar::Material> Material{}; ///< The material to draw it with.
        bool CastShadows = true;                  ///< Whether the mesh hides the directional light from the surfaces behind it.
    };
}
