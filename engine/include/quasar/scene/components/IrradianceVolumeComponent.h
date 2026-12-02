#pragma once

/// \file
/// \brief A grid of probes of the diffuse light of a scene, which lights the meshes inside its box.
/// \author Kurogenshi
/// \date 2026-12-01

#include <glm/vec3.hpp>

#include <cstdint>

namespace Quasar
{
    /// @brief A grid of light probes in a box, which lights the meshes inside it with the light that surrounds them in the
    /// scene, so that the inside of a building is darker than the open sky and a colored wall tints what is next to it.
    /// See IrradianceVolume.
    ///
    /// The box is the cube of size 1 centered on the entity, moved and scaled by its transform in the world, without its
    /// rotation: the scale gives the size of the box, which should be a little smaller than the room it lights, so that
    /// its probes are not inside the walls. The SceneRenderer uses the first one it finds, and bakes its probes when the
    /// component or its box changes, or when SceneRenderer::BakeLightProbes() asks for it. A scene does not need one:
    /// without it, the SceneRenderer places a volume over all the meshes, see LightProbeSettings::AutomaticVolume.
    struct IrradianceVolumeComponent
    {
        glm::uvec3 Resolution{4, 2, 4}; ///< The number of probes along each axis, at most IrradianceVolume::MaxProbes in all.
        /// The number of bakes in a row, each of which sees the light that the previous one gives to the meshes, as the
        /// light that bounces once more. 1 gives only the light that comes straight from the lights and the sky.
        std::uint32_t Bounces = 2;

        /// @brief Compares all the settings.
        bool operator==(const IrradianceVolumeComponent&) const = default;
    };
}
