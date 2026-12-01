#pragma once

/// \file
/// \brief The bindings of the blocks and the texture slots that the shaders share with the Renderer.
/// \author Kurogenshi
/// \date 2026-11-20

#include <cstdint>

/// @brief The bindings of the blocks and the texture slots that the shaders share with the Renderer.
///
/// The Renderer fills the uniform blocks Camera, Lights, LightGrid and FogVolume, the storage blocks Objects, LocalLights
/// and LightClusters, and the slots FogVolumeMap, ReflectionMap, ReflectionLookup, AmbientOcclusionMap and ShadowMap, so a
/// Material cannot use them. See Renderer for the content of the blocks.
namespace Quasar::ShaderBindings
{
    inline constexpr std::uint32_t Camera = 0;               ///< The `Camera` block, filled by the Renderer for each scene.
    inline constexpr std::uint32_t Material = 1;             ///< The block of the values of a Material, by default.
    inline constexpr std::uint32_t Objects = 2;              ///< The `Objects` storage block, filled by the Renderer for each frame.
    inline constexpr std::uint32_t Lights = 3;               ///< The `Lights` block, filled by the Renderer for each scene.
    inline constexpr std::uint32_t LightGrid = 5;            ///< The `LightGrid` block, filled by the Renderer for each scene.
    inline constexpr std::uint32_t FogVolume = 6;            ///< The `FogVolume` block, filled by the Renderer for each scene.
    inline constexpr std::uint32_t LightProbes = 7;          ///< The `LightProbes` block, filled by the Renderer for each scene.
    inline constexpr std::uint32_t LocalLights = 3;          ///< The `LocalLights` storage block, filled by the Renderer for each scene.
    inline constexpr std::uint32_t LightClusters = 4;        ///< The `LightClusters` storage block, written by the Renderer for each scene.
    inline constexpr std::uint32_t IrradianceMap = 9;        ///< The texture slot of the `u_IrradianceMap`, bound by the Renderer.
    inline constexpr std::uint32_t ReflectionProbeMap = 10;  ///< The texture slot of the `u_ReflectionProbeMap`, bound by the Renderer.
    inline constexpr std::uint32_t FogVolumeMap = 11;        ///< The texture slot of the `u_FogVolumeMap`, bound by the Renderer.
    inline constexpr std::uint32_t ReflectionMap = 12;       ///< The texture slot of the `u_ReflectionMap`, bound by the Renderer.
    inline constexpr std::uint32_t ReflectionLookup = 13;    ///< The texture slot of the `u_ReflectionLookup`, bound by the Renderer.
    inline constexpr std::uint32_t AmbientOcclusionMap = 14; ///< The texture slot of the `u_AmbientOcclusionMap`, bound by the Renderer.
    inline constexpr std::uint32_t ShadowMap = 15;           ///< The texture slot of the `u_ShadowMap`, bound by the Renderer.

    /// @brief Returns true if the Renderer fills the uniform block of this binding. The storage blocks have their own
    /// bindings, apart from the uniform blocks.
    constexpr bool IsFilledByRenderer(std::uint32_t binding)
    {
        return binding == Camera || binding == Lights || binding == LightGrid || binding == FogVolume || binding == LightProbes;
    }

    /// @brief Returns true if the Renderer binds a texture to this slot.
    constexpr bool IsBoundByRenderer(std::uint32_t slot)
    {
        return slot >= IrradianceMap && slot <= ShadowMap;
    }
}
