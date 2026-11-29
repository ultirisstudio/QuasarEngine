#include <quasar/renderer/lighting/Panorama.h>

#include <quasar/renderer/Image.h>

#include <algorithm>
#include <cmath>

namespace Quasar
{
    void PreparePanorama(HdrImage& image)
    {
        for (float& value : image.Pixels)
        {
            value = std::isnan(value) ? 0.0f : std::clamp(value, 0.0f, MaxPanoramaValue);
        }
    }
}
