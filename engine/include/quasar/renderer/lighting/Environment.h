#pragma once

/// \file
/// \brief Environments: the light that surrounds a scene, such as a sky, ready to light its surfaces.
/// \author Kurogenshi
/// \date 2026-11-28

#include <quasar/core/Base.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/lighting/SphericalHarmonics.h>

#include <cstdint>
#include <filesystem>

namespace Quasar
{
    /// @brief The light that surrounds a scene: a sky in a cube texture, with what the shaders need to light the surfaces
    /// with it.
    ///
    /// The diffuse light is the sky projected on spherical harmonics. The reflections are a cube texture of at most
    /// ReflectionSize pixels per face, whose levels hold the sky blurred as a surface of growing roughness reflects it,
    /// with the GGX distribution of the PBR shading. They are computed once, by compute shaders of the engine resources.
    /// See GetReflectionLevel().
    class Environment
    {
    public:
        /// The largest size of the faces of the reflections, in pixels, enough for the reflections of smooth surfaces.
        static constexpr std::uint32_t ReflectionSize = 256;

        /// The level of the reflections that holds the roughest surfaces, for a sky of at least 32 pixels per face.
        static constexpr std::uint32_t MaxRoughLevel = 5;

        /// @brief Computes the light of a sky.
        /// @param context The context that creates the textures.
        /// @param sky The sky, with mipmaps, such as CreateEnvironmentMap() makes it.
        /// @return The environment, or nullptr if the sky is null or has no mipmaps, or if the shader or the textures
        /// cannot be created. The reason is logged as an engine error.
        [[nodiscard]] static Scope<Environment> Create(GraphicsContext& context, Scope<TextureCube> sky);

        /// @brief Reads a panorama from an image file, usually a Radiance `.hdr` file, and computes its light. See
        /// LoadEnvironmentMap().
        /// @param context The context that creates the textures.
        /// @param file The file.
        /// @param size The size of the faces of the sky, in pixels.
        /// @return The environment, or nullptr if the file cannot be read or the environment cannot be made. The reason
        /// is logged as an engine error.
        [[nodiscard]] static Scope<Environment> Load(GraphicsContext& context, const std::filesystem::path& file, std::uint32_t size = 1024);

        ~Environment() = default;

        Environment(const Environment&) = delete;
        Environment& operator=(const Environment&) = delete;
        Environment(Environment&&) = delete;
        Environment& operator=(Environment&&) = delete;

        /// @brief Returns the sky, as it is drawn behind the meshes.
        TextureCube& GetSky() { return *m_Sky; }

        /// @copydoc GetSky()
        const TextureCube& GetSky() const { return *m_Sky; }

        /// @brief Returns the reflections, whose level GetReflectionLevel() holds the sky as a surface of a perceptual
        /// roughness reflects it.
        TextureCube& GetReflections() { return *m_Reflections; }

        /// @copydoc GetReflections()
        const TextureCube& GetReflections() const { return *m_Reflections; }

        /// @brief Returns the diffuse light of the sky.
        const SphericalHarmonics& GetDiffuse() const { return m_Diffuse; }

        /// @brief Returns the level of the roughest surfaces in the reflections: MaxRoughLevel, or less for a small sky.
        /// The next levels hold them too.
        std::uint32_t GetRoughLevel() const { return m_RoughLevel; }

        /// @brief Returns the level of the reflections that holds the sky as a surface of a perceptual roughness reflects
        /// it, between two levels for most roughnesses. The levels go faster through the smooth roughnesses, whose
        /// reflections change the most: the level is GetRoughLevel() * r * (2 - r) for the roughness r.
        /// @param perceptualRoughness The perceptual roughness, from 0 to 1.
        float GetReflectionLevel(float perceptualRoughness) const;

    private:
        Environment(Scope<TextureCube> sky, Scope<TextureCube> reflections, const SphericalHarmonics& diffuse, std::uint32_t roughLevel);

        Scope<TextureCube> m_Sky;
        Scope<TextureCube> m_Reflections;
        SphericalHarmonics m_Diffuse;
        std::uint32_t m_RoughLevel;
    };
}
