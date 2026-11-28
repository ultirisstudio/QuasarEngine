#include <quasar/renderer/lighting/Environment.h>

#include <quasar/io/EngineResources.h>
#include <quasar/log/Log.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/lighting/EnvironmentMap.h>

#include <glm/common.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

namespace Quasar
{
    namespace
    {
        constexpr std::uint32_t GroupSize = 8;
        constexpr std::uint32_t SkySlot = 0;
        constexpr std::uint32_t ReflectionsImageUnit = 0;
        constexpr std::uint32_t FaceCount = 6;
        constexpr std::uint32_t DiffuseSize = 32;

        SphericalHarmonics ComputeDiffuse(const TextureCube& sky)
        {
            std::uint32_t level = 0;
            std::uint32_t size = sky.GetSpecification().Size;
            while (size > DiffuseSize && level + 1 < sky.GetLevelCount())
            {
                size = std::max(size / 2, 1U);
                ++level;
            }
            return SphericalHarmonics::FromCube(sky.Read(level), size);
        }

        void ComputeReflections(GraphicsContext& context, Shader& shader, TextureCube& sky, TextureCube& reflections, std::uint32_t roughLevel)
        {
            sky.Bind(SkySlot);
            const std::uint32_t size = reflections.GetSpecification().Size;
            for (std::uint32_t level = 0; level < reflections.GetLevelCount(); ++level)
            {
                const float step = std::min(static_cast<float>(level) / static_cast<float>(roughLevel), 1.0f);
                const float perceptualRoughness = 1.0f - std::sqrt(1.0f - step);
                shader.SetFloat("u_Roughness", perceptualRoughness * perceptualRoughness);
                reflections.BindImage(ReflectionsImageUnit, level);
                const std::uint32_t groups = (std::max(size >> level, 1U) + GroupSize - 1) / GroupSize;
                context.DispatchCompute(shader, glm::uvec3(groups, groups, FaceCount));
            }
        }
    }

    Environment::Environment(Scope<TextureCube> sky, Scope<TextureCube> reflections, const SphericalHarmonics& diffuse, std::uint32_t roughLevel)
        : m_Sky(std::move(sky)), m_Reflections(std::move(reflections)), m_Diffuse(diffuse), m_RoughLevel(roughLevel)
    {
    }

    Scope<Environment> Environment::Create(GraphicsContext& context, Scope<TextureCube> sky)
    {
        if (sky == nullptr || sky->GetLevelCount() == 1)
        {
            QUASAR_ENGINE_ERROR("Cannot make an environment of a sky without mipmaps");
            return nullptr;
        }
        const std::optional<ShaderSpecification> specification =
            ShaderSpecification::FromFile(GetEngineResourcesDirectory() / "shaders" / "EnvironmentReflections.glsl");
        if (!specification)
        {
            QUASAR_ENGINE_ERROR("Cannot make an environment: the shader of the engine resources cannot be read");
            return nullptr;
        }
        const Scope<Shader> shader = context.CreateShader(*specification);
        const std::uint32_t size = std::min(sky->GetSpecification().Size, ReflectionSize);
        Scope<TextureCube> reflections = context.CreateTextureCube({.Size = size, .Format = TextureFormat::Rgba16F, .Mipmaps = true});
        if (shader == nullptr || reflections == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot make the reflections of an environment of faces of {}x{} pixels", size, size);
            return nullptr;
        }

        const std::uint32_t roughLevel = std::min(MaxRoughLevel, reflections->GetLevelCount() - 1);
        ComputeReflections(context, *shader, *sky, *reflections, roughLevel);
        const SphericalHarmonics diffuse = ComputeDiffuse(*sky);
        return Scope<Environment>(new Environment(std::move(sky), std::move(reflections), diffuse, roughLevel));
    }

    Scope<Environment> Environment::Load(GraphicsContext& context, const std::filesystem::path& file, std::uint32_t size)
    {
        Scope<TextureCube> sky = LoadEnvironmentMap(context, file, size);
        return sky != nullptr ? Create(context, std::move(sky)) : nullptr;
    }

    float Environment::GetReflectionLevel(float perceptualRoughness) const
    {
        const float roughness = glm::clamp(perceptualRoughness, 0.0f, 1.0f);
        return static_cast<float>(m_RoughLevel) * roughness * (2.0f - roughness);
    }
}
