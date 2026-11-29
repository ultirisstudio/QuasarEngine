#include <quasar/renderer/Image.h>
#include <quasar/renderer/lighting/Panorama.h>

#include <doctest/doctest.h>

#include <limits>
#include <vector>

TEST_CASE("A panorama keeps its values in the range of its textures, without numbers that are not numbers or negative")
{
    Quasar::HdrImage image{.Width = 2,
                           .Height = 1,
                           .Pixels = {std::numeric_limits<float>::quiet_NaN(), -1.0f, 1.0e6f, 1.0f, std::numeric_limits<float>::infinity(), 2.0f, 0.5f, 1.0f}};

    Quasar::PreparePanorama(image);

    CHECK(image.Pixels == std::vector<float>{0.0f, 0.0f, Quasar::MaxPanoramaValue, 1.0f, Quasar::MaxPanoramaValue, 2.0f, 0.5f, 1.0f});
}
