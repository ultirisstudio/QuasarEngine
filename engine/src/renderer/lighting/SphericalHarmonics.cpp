#include <quasar/renderer/lighting/SphericalHarmonics.h>

#include <quasar/log/Log.h>
#include <quasar/renderer/api/Texture.h>

#include <glm/common.hpp>

#include <cmath>
#include <cstddef>
#include <numbers>

namespace Quasar
{
    namespace
    {
        constexpr std::array<float, 9> BasisScales{0.282095f, 0.488603f, 0.488603f, 0.488603f, 1.092548f, 1.092548f, 0.315392f, 1.092548f, 0.546274f};
        constexpr std::array<float, 9> CosineBlur{1.0f, 2.0f / 3.0f, 2.0f / 3.0f, 2.0f / 3.0f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f};

        std::array<float, 9> GetBasis(const glm::vec3& direction)
        {
            const float x = direction.x;
            const float y = direction.y;
            const float z = direction.z;
            return {1.0f, y, z, x, x * y, y * z, (3.0f * z * z) - 1.0f, x * z, (x * x) - (y * y)};
        }
    }

    SphericalHarmonics SphericalHarmonics::FromCube(std::span<const glm::vec4> pixels, std::uint32_t size)
    {
        const std::size_t faceSize = std::size_t{size} * size;
        if (size == 0 || pixels.size() != faceSize * 6)
        {
            QUASAR_ENGINE_ERROR("Cannot project {} pixels on spherical harmonics: 6 faces of {}x{} pixels have {}", pixels.size(), size, size, faceSize * 6);
            return {};
        }

        SphericalHarmonics harmonics;
        float totalSolidAngle = 0.0f;
        for (std::uint32_t face = 0; face < 6; ++face)
        {
            for (std::uint32_t y = 0; y < size; ++y)
            {
                for (std::uint32_t x = 0; x < size; ++x)
                {
                    const float u = (2.0f * (static_cast<float>(x) + 0.5f) / static_cast<float>(size)) - 1.0f;
                    const float v = (2.0f * (static_cast<float>(y) + 0.5f) / static_cast<float>(size)) - 1.0f;
                    const float solidAngle = 1.0f / std::pow((u * u) + (v * v) + 1.0f, 1.5f);
                    const glm::vec3 radiance(pixels[(face * faceSize) + (std::size_t{y} * size) + x]);
                    const std::array<float, 9> basis = GetBasis(GetTextureCubeDirection(face, x, y, size));
                    for (std::size_t index = 0; index < basis.size(); ++index)
                    {
                        harmonics.Coefficients.at(index) += radiance * (BasisScales.at(index) * basis.at(index) * solidAngle);
                    }
                    totalSolidAngle += solidAngle;
                }
            }
        }
        const float normalization = 4.0f * std::numbers::pi_v<float> / totalSolidAngle;
        for (glm::vec3& coefficient : harmonics.Coefficients)
        {
            coefficient *= normalization;
        }
        return harmonics;
    }

    glm::vec3 SphericalHarmonics::GetDiffuseLight(const glm::vec3& normal) const
    {
        const std::array<glm::vec3, 9> coefficients = GetDiffuseCoefficients();
        const std::array<float, 9> basis = GetBasis(normal);
        glm::vec3 light(0.0f);
        for (std::size_t index = 0; index < basis.size(); ++index)
        {
            light += coefficients.at(index) * basis.at(index);
        }
        return glm::max(light, glm::vec3(0.0f));
    }

    std::array<glm::vec3, 9> SphericalHarmonics::GetDiffuseCoefficients() const
    {
        std::array<glm::vec3, 9> coefficients{};
        for (std::size_t index = 0; index < coefficients.size(); ++index)
        {
            coefficients.at(index) = Coefficients.at(index) * (CosineBlur.at(index) * BasisScales.at(index));
        }
        return coefficients;
    }
}
