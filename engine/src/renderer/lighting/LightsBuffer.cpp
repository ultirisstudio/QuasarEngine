#include <renderer/lighting/LightsBuffer.h>

#include <renderer/lighting/LightValues.h>

#include <quasar/renderer/Color.h>
#include <quasar/renderer/ShaderBindings.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/lighting/Environment.h>

#include <glm/common.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace Quasar
{
    namespace
    {
        struct LightsData
        {
            glm::vec3 DirectionalDirection{0.0f, -1.0f, 0.0f};
            float DirectionPadding = 0.0f;
            glm::vec3 DirectionalColor{0.0f};
            float ColorPadding = 0.0f;
            glm::mat4 ShadowViewProjection{1.0f};
            glm::vec4 Shadow{0.0f};
            glm::vec4 AmbientOcclusion{0.0f};
            glm::mat4 WorldToEnvironment{1.0f};
            glm::vec4 Environment{0.0f};
            std::array<glm::vec4, 9> EnvironmentDiffuse{};
            glm::vec4 Fog{0.0f};
            glm::vec4 FogColor{0.0f};
            glm::vec4 FogSun{0.0f};
            glm::mat4 SkyViewProjection{1.0f};
            glm::vec4 Sky{0.0f};
        };

        static_assert(sizeof(LightsData) == 480, "The Lights block follows std140");

        void SetDirectional(LightsData& data, const std::optional<DirectionalLight>& light)
        {
            if (light)
            {
                data.DirectionalDirection = NormalizeDirection(light->Direction, glm::vec3(0.0f, -1.0f, 0.0f));
                data.DirectionalColor = ToRadiance(light->Color, light->Intensity);
            }
        }

        void SetEnvironment(LightsData& data, const SceneLights& lights)
        {
            if (lights.Environment.Map == nullptr)
            {
                if (lights.Directional)
                {
                    data.EnvironmentDiffuse[0] = glm::vec4(data.DirectionalColor * lights.Directional->Ambient, 0.0f);
                }
                return;
            }
            const Environment& environment = *lights.Environment.Map;
            const float intensity = lights.Environment.Intensity;
            const std::array<glm::vec3, 9> coefficients = environment.GetDiffuse().GetDiffuseCoefficients();
            for (std::size_t index = 0; index < coefficients.size(); ++index)
            {
                data.EnvironmentDiffuse.at(index) = glm::vec4(coefficients.at(index) * intensity, 0.0f);
            }
            data.WorldToEnvironment = lights.Environment.WorldToEnvironment;
            data.Environment = {1.0f, static_cast<float>(environment.GetRoughLevel()), intensity, 0.0f};
        }

        void SetFog(LightsData& data, const std::optional<HeightFog>& fog)
        {
            if (!fog || fog->Density <= 0.0f)
            {
                return;
            }
            const glm::vec3 color = SrgbToLinear(glm::max(fog->Color, glm::vec3(0.0f)));
            data.Fog = {fog->Density, std::max(fog->Falloff, 0.0f), fog->Height, std::clamp(fog->MaxOpacity, 0.0f, 1.0f)};
            data.FogColor = glm::vec4(color, 0.0f);
            data.FogSun = glm::vec4(color * data.DirectionalColor * std::max(fog->SunScattering, 0.0f), std::clamp(fog->Anisotropy, -0.9f, 0.9f));
        }

        LightsData ToLightsData(const SceneLights& lights)
        {
            LightsData data;
            SetDirectional(data, lights.Directional);
            SetEnvironment(data, lights);
            SetFog(data, lights.Fog);
            if (lights.Shadow.Map != nullptr)
            {
                data.ShadowViewProjection = lights.Shadow.ViewProjection;
                data.Shadow = {1.0f, lights.Shadow.DepthBias, lights.Shadow.NormalBias,
                               1.0f / static_cast<float>(std::max(lights.Shadow.Map->GetSpecification().Width, 1U))};
            }
            if (lights.AmbientOcclusion.Map != nullptr)
            {
                data.AmbientOcclusion = {1.0f, std::clamp(lights.AmbientOcclusion.DirectLightingStrength, 0.0f, 1.0f), 0.0f, 0.0f};
            }
            if (lights.SkyVisibility.Heights != nullptr)
            {
                data.SkyViewProjection = lights.SkyVisibility.ViewProjection;
                data.Sky = {1.0f, lights.SkyVisibility.TexelSize, static_cast<float>(lights.SkyVisibility.Heights->GetLevelCount()), 0.0f};
            }
            return data;
        }
    }

    Scope<LightsBuffer> LightsBuffer::Create(GraphicsContext& context)
    {
        Scope<FrameUniformBuffer> buffer = context.CreateFrameUniformBuffer(sizeof(LightsData), ShaderBindings::Lights);
        return buffer != nullptr ? Scope<LightsBuffer>(new LightsBuffer(std::move(buffer))) : nullptr;
    }

    void LightsBuffer::Bind(const SceneLights& lights)
    {
        if (const std::optional<std::uint32_t> part = m_Buffer->Add(ToLightsData(lights)))
        {
            m_Buffer->Bind(*part);
        }
    }
}
