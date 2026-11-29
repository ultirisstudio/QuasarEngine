#include <quasar/renderer/Color.h>

#include <cmath>

namespace Quasar
{
    float SrgbToLinear(float value)
    {
        if (value <= 0.04045f)
        {
            return value > 0.0f ? value / 12.92f : 0.0f;
        }
        return static_cast<float>(std::pow((static_cast<double>(value) + 0.055) / 1.055, 2.4));
    }

    float LinearToSrgb(float value)
    {
        if (value <= 0.0031308f)
        {
            return value > 0.0f ? value * 12.92f : 0.0f;
        }
        return static_cast<float>((1.055 * std::pow(static_cast<double>(value), 1.0 / 2.4)) - 0.055);
    }

    glm::vec3 SrgbToLinear(const glm::vec3& color)
    {
        return {SrgbToLinear(color.x), SrgbToLinear(color.y), SrgbToLinear(color.z)};
    }

    glm::vec4 SrgbToLinear(const glm::vec4& color)
    {
        return {SrgbToLinear(glm::vec3(color)), color.w};
    }

    glm::vec3 LinearToSrgb(const glm::vec3& color)
    {
        return {LinearToSrgb(color.x), LinearToSrgb(color.y), LinearToSrgb(color.z)};
    }

    glm::vec4 LinearToSrgb(const glm::vec4& color)
    {
        return {LinearToSrgb(glm::vec3(color)), color.w};
    }
}
