#include <quasar/renderer/lighting/Panorama.h>

#include <quasar/log/Log.h>
#include <quasar/renderer/Image.h>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace Quasar
{
    namespace
    {
        constexpr std::size_t Channels = 4;
        constexpr float SunRadius = 10.0f;
        constexpr glm::vec3 LuminanceWeights{0.2126f, 0.7152f, 0.0722f};

        struct SunPixel
        {
            std::size_t Pixel = 0;
            glm::vec3 Direction{0.0f};
            glm::dvec3 Light{0.0};
        };

        class PanoramaPixels
        {
        public:
            explicit PanoramaPixels(HdrImage& image) : m_Image(&image) {}

            std::size_t GetCount() const { return std::size_t{m_Image->Width} * m_Image->Height; }

            glm::vec3 GetColor(std::size_t pixel) const
            {
                const std::size_t first = pixel * Channels;
                return {m_Image->Pixels[first], m_Image->Pixels[first + 1], m_Image->Pixels[first + 2]};
            }

            void SetColor(std::size_t pixel, glm::vec3 color)
            {
                const std::size_t first = pixel * Channels;
                m_Image->Pixels[first] = color.x;
                m_Image->Pixels[first + 1] = color.y;
                m_Image->Pixels[first + 2] = color.z;
            }

            float GetPolarAngle(std::size_t pixel) const
            {
                const std::size_t row = pixel / m_Image->Width;
                return (static_cast<float>(row) + 0.5f) * std::numbers::pi_v<float> / static_cast<float>(m_Image->Height);
            }

            glm::vec3 GetDirection(std::size_t pixel) const
            {
                const std::size_t column = pixel % m_Image->Width;
                const float polar = GetPolarAngle(pixel);
                const float turn = (((static_cast<float>(column) + 0.5f) / static_cast<float>(m_Image->Width)) - 0.5f) * 2.0f * std::numbers::pi_v<float>;
                return {std::sin(polar) * std::sin(turn), std::cos(polar), -std::sin(polar) * std::cos(turn)};
            }

            double GetSolidAngle(std::size_t pixel) const
            {
                const double pixelAngle = 2.0 * std::numbers::pi * std::numbers::pi / static_cast<double>(GetCount());
                return pixelAngle * std::sin(static_cast<double>(GetPolarAngle(pixel)));
            }

        private:
            HdrImage* m_Image;
        };

        float GetLuminance(glm::vec3 color)
        {
            return glm::dot(color, LuminanceWeights);
        }

        float GetMedianSkyLuminance(const PanoramaPixels& pixels)
        {
            std::vector<float> luminances;
            for (std::size_t pixel = 0; pixel < pixels.GetCount(); ++pixel)
            {
                if (pixels.GetDirection(pixel).y > 0.0f)
                {
                    luminances.push_back(GetLuminance(pixels.GetColor(pixel)));
                }
            }
            if (luminances.empty())
            {
                return 0.0f;
            }
            const auto middle = luminances.begin() + static_cast<std::ptrdiff_t>(luminances.size() / 2);
            std::ranges::nth_element(luminances, middle);
            return *middle;
        }

        std::optional<PanoramaSun> TakeSun(PanoramaPixels& pixels, float thresholdFactor)
        {
            const float threshold = thresholdFactor * GetMedianSkyLuminance(pixels);
            if (threshold <= 0.0f)
            {
                return std::nullopt;
            }
            std::size_t brightest = 0;
            float brightestLuminance = 0.0f;
            for (std::size_t pixel = 0; pixel < pixels.GetCount(); ++pixel)
            {
                if (const float luminance = GetLuminance(pixels.GetColor(pixel)); luminance > brightestLuminance)
                {
                    brightest = pixel;
                    brightestLuminance = luminance;
                }
            }
            if (brightestLuminance <= threshold)
            {
                return std::nullopt;
            }

            const glm::vec3 center = pixels.GetDirection(brightest);
            const float nearCenter = std::cos(glm::radians(SunRadius));
            std::vector<SunPixel> sun;
            glm::dvec3 toward(0.0);
            for (std::size_t pixel = 0; pixel < pixels.GetCount(); ++pixel)
            {
                const glm::vec3 color = pixels.GetColor(pixel);
                const float luminance = GetLuminance(color);
                const glm::vec3 direction = pixels.GetDirection(pixel);
                if (luminance <= threshold || glm::dot(direction, center) < nearCenter)
                {
                    continue;
                }
                const glm::vec3 kept = color * (threshold / luminance);
                pixels.SetColor(pixel, kept);
                const glm::dvec3 light = glm::dvec3(color - kept) * pixels.GetSolidAngle(pixel);
                sun.push_back({.Pixel = pixel, .Direction = direction, .Light = light});
                toward += glm::dvec3(direction) * glm::dot(light, glm::dvec3(LuminanceWeights));
            }

            const glm::vec3 direction = glm::normalize(glm::vec3(toward));
            glm::dvec3 irradiance(0.0);
            for (const SunPixel& pixel : sun)
            {
                irradiance += pixel.Light * static_cast<double>(std::max(glm::dot(pixel.Direction, direction), 0.0f));
            }
            const glm::vec3 light(irradiance / std::numbers::pi);
            const float intensity = std::max({light.x, light.y, light.z});
            return PanoramaSun{.Direction = direction, .Color = light / intensity, .Intensity = intensity};
        }

        double GetLightFromAbove(const PanoramaPixels& pixels)
        {
            double irradiance = 0.0;
            for (std::size_t pixel = 0; pixel < pixels.GetCount(); ++pixel)
            {
                const float height = pixels.GetDirection(pixel).y;
                if (height > 0.0f)
                {
                    irradiance += static_cast<double>(GetLuminance(pixels.GetColor(pixel)) * height) * pixels.GetSolidAngle(pixel);
                }
            }
            return irradiance / std::numbers::pi;
        }

        void Normalize(PanoramaPixels& pixels, std::optional<PanoramaSun>& sun)
        {
            const double light = GetLightFromAbove(pixels);
            if (light <= 0.0)
            {
                QUASAR_ENGINE_WARN("Cannot normalize the light of a panorama that gives no light from above: it is kept as it is");
                return;
            }
            const auto scale = static_cast<float>(1.0 / light);
            for (std::size_t pixel = 0; pixel < pixels.GetCount(); ++pixel)
            {
                pixels.SetColor(pixel, pixels.GetColor(pixel) * scale);
            }
            if (sun)
            {
                sun->Intensity *= scale;
            }
        }
    }

    std::optional<PanoramaSun> PreparePanorama(HdrImage& image, const PanoramaSettings& settings)
    {
        for (float& value : image.Pixels)
        {
            if (std::isnan(value) || value < 0.0f)
            {
                value = 0.0f;
            }
            else if (std::isinf(value))
            {
                value = MaxPanoramaValue;
            }
        }
        PanoramaPixels pixels(image);
        std::optional<PanoramaSun> sun = settings.SunThreshold > 0.0f ? TakeSun(pixels, settings.SunThreshold) : std::nullopt;
        if (settings.Normalize)
        {
            Normalize(pixels, sun);
        }
        for (float& value : image.Pixels)
        {
            value = std::min(value, MaxPanoramaValue);
        }
        return sun;
    }
}
