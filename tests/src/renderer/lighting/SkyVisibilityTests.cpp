#include "helpers/MathHelpers.h"

#include <quasar/renderer/ShaderBindings.h>
#include <quasar/renderer/lighting/SkyVisibility.h>

#include <doctest/doctest.h>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

using Quasar::ComputeSkyVisibilityCamera;
using Quasar::SkyVisibilityCamera;
using TestHelpers::IsNear;

namespace
{
    glm::vec3 Project(const SkyVisibilityCamera& sky, const glm::vec3& point)
    {
        const glm::vec4 clip = sky.View.GetViewProjection() * glm::vec4(point, 1.0f);
        return glm::vec3(clip) / clip.w;
    }
}

TEST_CASE("The camera of the sky looks down at a square around a point, from above it to below it")
{
    const SkyVisibilityCamera sky = ComputeSkyVisibilityCamera({0.0f, 10.0f, 0.0f}, {.Resolution = 256, .Distance = 32.0f, .Height = 100.0f});
    CHECK(sky.Resolution == 256);
    CHECK(sky.TexelSize == doctest::Approx(0.25));
    CHECK(sky.Top == doctest::Approx(110.0));
    CHECK(sky.Depth == doctest::Approx(200.0));
    CHECK(IsNear(sky.View.GetForward(), {0.0f, -1.0f, 0.0f}));

    CHECK(IsNear(Project(sky, {31.9f, 10.0f, 0.0f}).x, 1.0f, 0.01f));
    CHECK(IsNear(Project(sky, {0.0f, 10.0f, -31.9f}).y, 1.0f, 0.01f));
    CHECK(IsNear(Project(sky, {0.0f, 109.0f, 0.0f}).z, 0.0f, 0.01f));
    CHECK(IsNear(Project(sky, {0.0f, -89.0f, 0.0f}).z, 1.0f, 0.01f));

    const SkyVisibilityCamera smallest = ComputeSkyVisibilityCamera({}, {.Resolution = 0, .Distance = 0.0f, .Height = 0.0f});
    CHECK(smallest.Resolution == 1);
    CHECK(smallest.TexelSize > 0.0f);
    CHECK(smallest.Depth > 0.0f);
}

TEST_CASE("The square of the sky moves by whole pixels, so that a small move of the camera keeps the same map")
{
    const Quasar::SkyVisibilitySettings settings{.Resolution = 64, .Distance = 8.0f};
    const SkyVisibilityCamera first = ComputeSkyVisibilityCamera({1.30f, 0.0f, -2.30f}, settings);
    const SkyVisibilityCamera moved = ComputeSkyVisibilityCamera({1.45f, 0.0f, -2.40f}, settings);
    REQUIRE(first.TexelSize == doctest::Approx(0.25));
    CHECK(IsNear(first.View.GetViewProjection(), moved.View.GetViewProjection()));

    const SkyVisibilityCamera next = ComputeSkyVisibilityCamera({1.55f, 0.0f, -2.30f}, settings);
    const glm::vec3 shift = Project(next, {0.0f, 0.0f, 0.0f}) - Project(first, {0.0f, 0.0f, 0.0f});
    CHECK(IsNear(shift.x * 0.5f * 64.0f, -1.0f, 1e-3f));
    CHECK(IsNear(shift.y, 0.0f, 1e-5f));
}

TEST_CASE("The heights of the sky have a texture slot of the renderer, which the materials cannot use")
{
    CHECK(Quasar::ShaderBindings::IsBoundByRenderer(Quasar::ShaderBindings::SkyHeightMap));
    CHECK_FALSE(Quasar::ShaderBindings::IsBoundByRenderer(Quasar::ShaderBindings::SkyHeightMap - 1));
    CHECK_FALSE(Quasar::ShaderBindings::IsBoundByRenderer(Quasar::ShaderBindings::SkyHeightMap + 1));
    CHECK(Quasar::ShaderBindings::IsBoundByRenderer(Quasar::ShaderBindings::FogVolumeMap));
}
