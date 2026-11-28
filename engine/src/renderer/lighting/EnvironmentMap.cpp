#include <quasar/renderer/lighting/EnvironmentMap.h>

#include <quasar/io/EngineResources.h>
#include <quasar/log/Log.h>
#include <quasar/renderer/Image.h>
#include <quasar/renderer/api/Shader.h>

#include <glm/vec3.hpp>

#include <cstddef>
#include <optional>
#include <span>

namespace Quasar
{
    namespace
    {
        constexpr std::uint32_t GroupSize = 8;
        constexpr std::uint32_t PanoramaSlot = 0;
        constexpr std::uint32_t CubeImageUnit = 0;
        constexpr std::uint32_t FaceCount = 6;
    }

    Scope<TextureCube> CreateEnvironmentMap(GraphicsContext& context, Texture2D& panorama, std::uint32_t size)
    {
        const std::optional<ShaderSpecification> specification =
            ShaderSpecification::FromFile(GetEngineResourcesDirectory() / "shaders" / "EquirectangularToCube.glsl");
        if (!specification)
        {
            QUASAR_ENGINE_ERROR("Cannot make an environment map: the shader of the engine resources cannot be read");
            return nullptr;
        }
        const Scope<Shader> shader = context.CreateShader(*specification);
        Scope<TextureCube> cube = context.CreateTextureCube({.Size = size, .Format = TextureFormat::Rgba16F, .Mipmaps = true});
        if (shader == nullptr || cube == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot make an environment map of faces of {}x{} pixels", size, size);
            return nullptr;
        }

        panorama.Bind(PanoramaSlot);
        cube->BindImage(CubeImageUnit, 0);
        const std::uint32_t groups = (size + GroupSize - 1) / GroupSize;
        context.DispatchCompute(*shader, glm::uvec3(groups, groups, FaceCount));
        cube->GenerateMipmaps();
        return cube;
    }

    Scope<TextureCube> LoadEnvironmentMap(GraphicsContext& context, const std::filesystem::path& file, std::uint32_t size)
    {
        const std::optional<HdrImage> image = HdrImage::FromFile(file);
        if (!image)
        {
            return nullptr;
        }
        const Scope<Texture2D> panorama = context.CreateTexture2D({.Width = image->Width,
                                                                   .Height = image->Height,
                                                                   .Format = TextureFormat::Rgba16F,
                                                                   .Filter = TextureFilter::Linear,
                                                                   .Wrap = TextureWrap::Repeat,
                                                                   .Mipmaps = false},
                                                                  std::as_bytes(std::span(image->Pixels)));
        if (panorama == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot make the environment map of '{}': its panorama cannot be sent to the graphics card", file.generic_string());
            return nullptr;
        }
        return CreateEnvironmentMap(context, *panorama, size);
    }
}
