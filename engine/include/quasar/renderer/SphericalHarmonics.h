#pragma once

/// \file
/// \brief Spherical harmonics: the light that comes from every direction, in a few numbers, for the diffuse light of an
/// environment.
/// \author Kurogenshi
/// \date 2026-11-28

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <array>
#include <cstdint>
#include <span>

namespace Quasar
{
    /// @brief The light that comes from every direction, as spherical harmonics of the bands 0 to 2: 9 coefficients per
    /// color, which hold the slow changes of the light, enough for the diffuse light that a surface receives.
    struct SphericalHarmonics
    {
        /// The radiance projected on the 9 real basis functions, in the order (0, 0), (1, -1), (1, 0), (1, 1), (2, -2),
        /// (2, -1), (2, 0), (2, 1) and (2, 2), where the band 1 follows y, z and x.
        std::array<glm::vec3, 9> Coefficients{};

        /// @brief Projects the light of the faces of a cube texture, each pixel weighted by the part of the sphere it
        /// covers.
        /// @param pixels The pixels of the 6 faces, as TextureCube::Read() gives them.
        /// @param size The size of the faces, in pixels.
        /// @return The spherical harmonics, or zero coefficients if the number of pixels is not 6 * size * size. The
        /// reason is logged as an engine error.
        static SphericalHarmonics FromCube(std::span<const glm::vec4> pixels, std::uint32_t size);

        /// @brief Returns the light that a white matte surface facing a direction reflects: the irradiance divided by
        /// pi, never below 0.
        glm::vec3 GetDiffuseLight(const glm::vec3& normal) const;

        /// @brief Returns the coefficients of GetDiffuseLight(), with the blur of the cosine and the constants of the
        /// basis applied, which a shader multiplies by 1, y, z, x, xy, yz, 3 z^2 - 1, xz and x^2 - y^2 and adds up.
        std::array<glm::vec3, 9> GetDiffuseCoefficients() const;
    };
}
