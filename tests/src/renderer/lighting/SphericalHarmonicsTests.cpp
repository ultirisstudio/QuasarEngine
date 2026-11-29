#include "helpers/LogHelpers.h"
#include "helpers/MathHelpers.h"

#include <quasar/log/MemoryLogSink.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/lighting/SphericalHarmonics.h>

#include <doctest/doctest.h>

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

using Quasar::SphericalHarmonics;
using TestHelpers::IsNear;

namespace
{
    constexpr std::uint32_t Size = 16;

    std::vector<glm::vec4> MakeCube(const std::function<glm::vec3(const glm::vec3&)>& radiance)
    {
        std::vector<glm::vec4> pixels;
        for (std::uint32_t face = 0; face < 6; ++face)
        {
            for (std::uint32_t y = 0; y < Size; ++y)
            {
                for (std::uint32_t x = 0; x < Size; ++x)
                {
                    pixels.emplace_back(radiance(Quasar::GetTextureCubeDirection(face, x, y, Size)), 1.0f);
                }
            }
        }
        return pixels;
    }
}

TEST_CASE("The pixels of a cube texture face the directions of their faces, with the top row of +Y toward -Z")
{
    CHECK(IsNear(Quasar::GetTextureCubeDirection(0, 7, 7, 15), {1.0f, 0.0f, 0.0f}));
    CHECK(IsNear(Quasar::GetTextureCubeDirection(1, 7, 7, 15), {-1.0f, 0.0f, 0.0f}));
    CHECK(IsNear(Quasar::GetTextureCubeDirection(2, 7, 7, 15), {0.0f, 1.0f, 0.0f}));
    CHECK(IsNear(Quasar::GetTextureCubeDirection(3, 7, 7, 15), {0.0f, -1.0f, 0.0f}));
    CHECK(IsNear(Quasar::GetTextureCubeDirection(4, 7, 7, 15), {0.0f, 0.0f, 1.0f}));
    CHECK(IsNear(Quasar::GetTextureCubeDirection(5, 7, 7, 15), {0.0f, 0.0f, -1.0f}));
    CHECK(Quasar::GetTextureCubeDirection(2, 7, 0, 15).z < -0.6f);
    CHECK(Quasar::GetTextureCubeDirection(5, 14, 7, 15).x < -0.6f);
    CHECK(Quasar::GetTextureCubeDirection(4, 7, 0, 15).y > 0.6f);
    CHECK(IsNear(glm::length(Quasar::GetTextureCubeDirection(0, 0, 0, 2)), 1.0f));
}

TEST_CASE("A sky of the same light everywhere gives that light to every surface")
{
    const TestHelpers::ScopedLog log;
    const glm::vec3 light(1.0f, 0.5f, 0.25f);
    const SphericalHarmonics harmonics = SphericalHarmonics::FromCube(MakeCube([&light](const glm::vec3&) { return light; }), Size);

    for (const glm::vec3& normal : {glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f), glm::normalize(glm::vec3(-1.0f, -2.0f, 3.0f))})
    {
        CAPTURE(normal.x);
        CHECK(IsNear(harmonics.GetDiffuseLight(normal), light, 1e-3f));
    }
    CHECK(IsNear(harmonics.Coefficients[1], glm::vec3(0.0f), 1e-3f));
    CHECK_FALSE(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Warning));
}

TEST_CASE("A sky lit only from above lights fully the surfaces that face up, half the vertical ones and none of the ones that face down")
{
    const SphericalHarmonics harmonics =
        SphericalHarmonics::FromCube(MakeCube([](const glm::vec3& direction) { return glm::vec3(direction.y > 0.0f ? 1.0f : 0.0f); }), Size);

    CHECK(IsNear(harmonics.GetDiffuseLight({0.0f, 1.0f, 0.0f}).x, 1.0f, 0.02f));
    CHECK(IsNear(harmonics.GetDiffuseLight({1.0f, 0.0f, 0.0f}).x, 0.5f, 0.02f));
    CHECK(IsNear(harmonics.GetDiffuseLight({0.0f, 0.0f, -1.0f}).x, 0.5f, 0.02f));
    CHECK(IsNear(harmonics.GetDiffuseLight({0.0f, -1.0f, 0.0f}).x, 0.0f, 0.02f));
}

TEST_CASE("The diffuse coefficients give the diffuse light, never below 0, and pixels of the wrong count give no light")
{
    SphericalHarmonics harmonics;
    harmonics.Coefficients[0] = glm::vec3(1.0f);
    harmonics.Coefficients[3] = glm::vec3(4.0f);
    const auto coefficients = harmonics.GetDiffuseCoefficients();
    CHECK(IsNear(coefficients[0], glm::vec3(0.282095f)));
    CHECK(IsNear(coefficients[3], glm::vec3(4.0f * 0.488603f * 2.0f / 3.0f)));
    CHECK(IsNear(harmonics.GetDiffuseLight({1.0f, 0.0f, 0.0f}), coefficients[0] + coefficients[3]));
    CHECK(harmonics.GetDiffuseLight({-1.0f, 0.0f, 0.0f}) == glm::vec3(0.0f));

    const TestHelpers::ScopedLog log;
    const SphericalHarmonics empty = SphericalHarmonics::FromCube(std::vector<glm::vec4>(10), Size);
    CHECK(empty.Coefficients[0] == glm::vec3(0.0f));
    CHECK(TestHelpers::HasLogAtLeast(Quasar::LogLevel::Error));
}
