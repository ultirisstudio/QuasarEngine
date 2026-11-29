#include <quasar/renderer/lighting/Environment.h>

#include <quasar/log/Log.h>
#include <quasar/renderer/EngineShaders.h>
#include <quasar/renderer/Image.h>
#include <quasar/renderer/api/Shader.h>

#include <glm/common.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace Quasar
{
    namespace
    {
        constexpr std::uint32_t GroupSize = 8;
        constexpr std::uint32_t SkySlot = 0;
        constexpr std::uint32_t PanoramaSlot = 0;
        constexpr std::uint32_t CubeImageUnit = 0;
        constexpr std::uint32_t FaceCount = 6;
        constexpr std::uint32_t DiffuseSize = 32;

        std::uint32_t GetGroupCount(std::uint32_t size)
        {
            return (size + GroupSize - 1) / GroupSize;
        }

        Scope<TextureCube> CreateSky(GraphicsContext& context, Texture2D& panorama, std::uint32_t size)
        {
            const Scope<Shader> shader = LoadEngineShader(context, "EquirectangularToCube");
            Scope<TextureCube> sky = context.CreateTextureCube({.Size = size, .Format = TextureFormat::Rgba16F, .Mipmaps = true});
            if (shader == nullptr || sky == nullptr)
            {
                QUASAR_ENGINE_ERROR("Cannot make the sky of an environment of faces of {}x{} pixels", size, size);
                return nullptr;
            }
            panorama.Bind(PanoramaSlot);
            sky->BindImage(CubeImageUnit, 0);
            context.DispatchCompute(*shader, glm::uvec3(GetGroupCount(size), GetGroupCount(size), FaceCount));
            sky->GenerateMipmaps();
            return sky;
        }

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
                reflections.BindImage(CubeImageUnit, level);
                const std::uint32_t groups = GetGroupCount(std::max(size >> level, 1U));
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
        const Scope<Shader> shader = LoadEngineShader(context, "EnvironmentReflections");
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

    Scope<Environment> Environment::FromPanorama(GraphicsContext& context, Texture2D& panorama, std::uint32_t size)
    {
        Scope<TextureCube> sky = CreateSky(context, panorama, size);
        if (sky == nullptr)
        {
            return nullptr;
        }
        return Create(context, std::move(sky));
    }

    Scope<Environment> Environment::Load(GraphicsContext& context, const std::filesystem::path& file, const PanoramaSettings& settings)
    {
        std::optional<HdrImage> image = HdrImage::FromFile(file);
        if (!image)
        {
            return nullptr;
        }
        const std::optional<PanoramaSun> sun = PreparePanorama(*image, settings);
        const Scope<Texture2D> panorama = context.CreateTexture2D({.Width = image->Width,
                                                                   .Height = image->Height,
                                                                   .Format = TextureFormat::Rgba16F,
                                                                   .Filter = TextureFilter::Linear,
                                                                   .Wrap = TextureWrap::Repeat,
                                                                   .Mipmaps = false},
                                                                  std::as_bytes(std::span(image->Pixels)));
        if (panorama == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot make the environment of '{}': its panorama cannot be sent to the graphics card", file.generic_string());
            return nullptr;
        }
        Scope<Environment> environment = FromPanorama(context, *panorama, settings.Size);
        if (environment != nullptr)
        {
            environment->m_Sun = sun;
        }
        return environment;
    }

    float Environment::GetReflectionLevel(float perceptualRoughness) const
    {
        const float roughness = glm::clamp(perceptualRoughness, 0.0f, 1.0f);
        return static_cast<float>(m_RoughLevel) * roughness * (2.0f - roughness);
    }
}
