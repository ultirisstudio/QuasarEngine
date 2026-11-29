#pragma once

/// \file
/// \brief Environments: the light that surrounds a scene, such as a sky, ready to light its surfaces.
/// \author Kurogenshi
/// \date 2026-11-28

#include <quasar/core/Base.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/lighting/Panorama.h>
#include <quasar/renderer/lighting/SphericalHarmonics.h>

#include <cstdint>
#include <filesystem>
#include <optional>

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
        /// @param sky The sky, with mipmaps, such as FromPanorama() makes it.
        /// @return The environment, or nullptr if the sky is null or has no mipmaps, or if the shader or the textures
        /// cannot be created. The reason is logged as an engine error.
        [[nodiscard]] static Scope<Environment> Create(GraphicsContext& context, Scope<TextureCube> sky);

        /// @brief Makes the sky of a panorama in equirectangular projection, such as the HDR image of a sky, and
        /// computes its light with Create().
        ///
        /// The width of the panorama makes a full turn around +Y, and its height goes from straight up at its top to
        /// straight down at its bottom. Its center is in the direction -Z, with +X on its right, so that a camera looking
        /// along -Z sees it upright and not mirrored. A compute shader of the engine resources writes the faces of the
        /// sky, of format TextureFormat::Rgba16F, then its mipmaps are computed.
        /// @param context The context that creates the textures.
        /// @param panorama The panorama, read with its filter at its full size, for example of format
        /// TextureFormat::Rgba16F and with the wrapping TextureWrap::Repeat so that its left and right edges meet.
        /// @param size The size of the faces of the sky, in pixels. A quarter of the width of the panorama keeps about
        /// all its detail.
        /// @return The environment, or nullptr if the sky or its light cannot be made. The reason is logged as an engine
        /// error.
        [[nodiscard]] static Scope<Environment> FromPanorama(GraphicsContext& context, Texture2D& panorama, std::uint32_t size);

        /// @brief Reads a panorama from an image file, usually a Radiance `.hdr` file, prepares it with PreparePanorama()
        /// and makes its environment with FromPanorama(), whose GetSun() is the sun taken out of the panorama. See
        /// HdrImage::FromFile().
        /// @param context The context that creates the textures.
        /// @param file The file.
        /// @param settings How the panorama becomes an environment.
        /// @return The environment, or nullptr if the file cannot be read or the environment cannot be made. The reason
        /// is logged as an engine error.
        [[nodiscard]] static Scope<Environment> Load(GraphicsContext& context, const std::filesystem::path& file, const PanoramaSettings& settings = {});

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

        /// @brief Returns the sun taken out of the sky by Load(), which a DirectionalLight should give, or nothing. Its
        /// direction is in the space of the sky, which turns with the SkyboxComponent that draws it.
        const std::optional<PanoramaSun>& GetSun() const { return m_Sun; }

    private:
        Environment(Scope<TextureCube> sky, Scope<TextureCube> reflections, const SphericalHarmonics& diffuse, std::uint32_t roughLevel);

        Scope<TextureCube> m_Sky;
        Scope<TextureCube> m_Reflections;
        SphericalHarmonics m_Diffuse;
        std::uint32_t m_RoughLevel;
        std::optional<PanoramaSun> m_Sun;
    };
}
