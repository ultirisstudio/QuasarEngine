#pragma once

/// \file
/// \brief A reflection probe, which the smooth meshes inside its box reflect.
/// \author Kurogenshi
/// \date 2026-12-01

namespace Quasar
{
    /// @brief A reflection probe at the position of its entity, which the meshes inside its box reflect instead of the
    /// sky alone, so that a polished floor reflects the walls of its room. See ReflectionProbes.
    ///
    /// The box is the cube of size 1 centered on the entity, moved and scaled by its transform in the world, without its
    /// rotation, and should follow the walls of the room. The SceneRenderer uses the ReflectionProbes::MaxProbes of
    /// smallest boxes, the smaller boxes first, and bakes them when one of them changes, or when
    /// SceneRenderer::BakeLightProbes() asks for it.
    struct ReflectionProbeComponent
    {
        float BlendDistance = 1.0f; ///< The distance outside the box over which the probe fades out.
        float Intensity = 1.0f;     ///< The factor of the reflected light.

        /// @brief Compares all the settings.
        bool operator==(const ReflectionProbeComponent&) const = default;
    };
}
