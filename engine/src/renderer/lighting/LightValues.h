#pragma once

#include <quasar/renderer/Color.h>

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>

namespace Quasar
{
    inline glm::vec3 NormalizeDirection(const glm::vec3& direction, const glm::vec3& fallback)
    {
        const float length = glm::length(direction);
        return length > 0.0f ? direction / length : fallback;
    }

    inline glm::vec3 ToRadiance(const glm::vec3& color, float intensity)
    {
        return SrgbToLinear(color) * intensity;
    }
}
