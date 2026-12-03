#include "helpers/MathHelpers.h"

#include <quasar/renderer/BoundingBox.h>
#include <quasar/renderer/lighting/IrradianceVolume.h>

#include <doctest/doctest.h>

#include <glm/vec3.hpp>

#include <cstdint>

using Quasar::BoundingBox;
using Quasar::IrradianceGrid;
using Quasar::IrradianceVolume;

TEST_CASE("A grid of probes covers a box with cells aligned on the spacing, past the rounding errors, with a probe at the center of each cell")
{
    const IrradianceGrid grid = IrradianceVolume::Cover({.Min = {-3.2f, 0.0f, -1.0f}, .Max = {3.2f, 0.0f, 1.0f}}, 2.0f);
    CHECK(grid.Resolution == glm::uvec3(4, 1, 2));
    CHECK(grid.Cells == BoundingBox{.Min = {-4.0f, 0.0f, -2.0f}, .Max = {4.0f, 2.0f, 2.0f}});
    CHECK(grid.Bounds == BoundingBox{.Min = {-3.0f, 0.0f, -1.0f}, .Max = {3.0f, 2.0f, 1.0f}});
    CHECK(IrradianceVolume::Cover({.Min = {-3.5f, 0.5f, -1.5f}, .Max = {3.5f, 1.5f, 1.5f}}, 2.0f) == grid);
    CHECK(IrradianceVolume::Cover({.Min = {-4.000001f, -1e-6f, -2.0f}, .Max = {4.000001f, 1e-6f, 2.000001f}}, 2.0f) == grid);

    const IrradianceGrid finest = IrradianceVolume::Cover({.Min = glm::vec3(0.0f), .Max = glm::vec3(1.0f)}, 0.0f);
    CHECK(finest.Resolution == glm::uvec3(4));
    CHECK(TestHelpers::IsNear(finest.Bounds.Min, glm::vec3(0.125f)));
    CHECK(TestHelpers::IsNear(finest.Bounds.Max, glm::vec3(0.875f)));
}

TEST_CASE("A box too large for the probes gets a longer spacing, with cubic cells that still hold it")
{
    const BoundingBox box{.Min = {-500.0f, 0.0f, -500.0f}, .Max = {500.0f, 10.0f, 500.0f}};
    const IrradianceGrid grid = IrradianceVolume::Cover(box, 1.0f);
    CHECK(std::uint64_t{grid.Resolution.x} * grid.Resolution.y * grid.Resolution.z <= IrradianceVolume::MaxProbes);
    const glm::vec3 cell = (grid.Cells.Max - grid.Cells.Min) / glm::vec3(grid.Resolution);
    CHECK(cell.x > 1.0f);
    CHECK(TestHelpers::IsNear(cell, glm::vec3(cell.x), 1e-3f));
    CHECK(glm::all(glm::lessThanEqual(grid.Cells.Min, box.Min)));
    CHECK(glm::all(glm::greaterThanEqual(grid.Cells.Max, box.Max)));
}
