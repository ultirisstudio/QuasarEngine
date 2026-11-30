#include <quasar/renderer/api/Texture.h>

#include <quasar/log/Log.h>
#include <quasar/renderer/Image.h>
#include <quasar/renderer/api/GraphicsContext.h>

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace Quasar
{
    std::uint32_t GetTexturePixelSize(TextureFormat format)
    {
        switch (format)
        {
            case TextureFormat::R8:
                return 1;
            case TextureFormat::Rgba8:
            case TextureFormat::Srgba8:
            case TextureFormat::R32F:
                return 4;
            case TextureFormat::Rgba16F:
                return 16;
        }
        return 4;
    }

    Scope<Texture2D> Texture2D::Load(GraphicsContext& context, const std::filesystem::path& file, TextureSpecification settings)
    {
        if (settings.Format != TextureFormat::Rgba8 && settings.Format != TextureFormat::Srgba8)
        {
            QUASAR_ENGINE_ERROR("Cannot load the texture '{}': an image fills only a texture of format Rgba8 or Srgba8", file.generic_string());
            return nullptr;
        }
        const std::optional<Image> image = Image::FromFile(file);
        if (!image)
        {
            return nullptr;
        }
        settings.Width = image->Width;
        settings.Height = image->Height;
        return context.CreateTexture2D(settings, image->Pixels);
    }

    Texture2D::Texture2D(const TextureSpecification& specification) : m_Specification(specification) {}

    bool Texture2D::IsValid(const TextureSpecification& specification)
    {
        if (specification.Width == 0 || specification.Height == 0)
        {
            QUASAR_ENGINE_ERROR("Cannot create a texture of {}x{} pixels", specification.Width, specification.Height);
            return false;
        }
        return true;
    }

    std::size_t Texture2D::GetDataSize() const
    {
        return std::size_t{m_Specification.Width} * m_Specification.Height * GetTexturePixelSize(m_Specification.Format);
    }

    void Texture2D::SetData(std::span<const std::byte> pixels)
    {
        if (pixels.size() != GetDataSize())
        {
            QUASAR_ENGINE_ERROR("Cannot fill a texture of {}x{} pixels with {} bytes: it needs {}", m_Specification.Width, m_Specification.Height,
                                pixels.size(), GetDataSize());
            return;
        }
        Write(pixels);
    }

    glm::vec3 GetTextureCubeDirection(std::uint32_t face, std::uint32_t x, std::uint32_t y, std::uint32_t size)
    {
        const auto side = static_cast<float>(size);
        const float u = (2.0f * (static_cast<float>(x) + 0.5f) / side) - 1.0f;
        const float v = (2.0f * (static_cast<float>(y) + 0.5f) / side) - 1.0f;
        switch (face)
        {
            case 0:
                return glm::normalize(glm::vec3(1.0f, -v, -u));
            case 1:
                return glm::normalize(glm::vec3(-1.0f, -v, u));
            case 2:
                return glm::normalize(glm::vec3(u, 1.0f, v));
            case 3:
                return glm::normalize(glm::vec3(u, -1.0f, -v));
            case 4:
                return glm::normalize(glm::vec3(u, -v, 1.0f));
            default:
                return glm::normalize(glm::vec3(-u, -v, -1.0f));
        }
    }

    TextureCube::TextureCube(const TextureCubeSpecification& specification) : m_Specification(specification) {}

    bool TextureCube::IsValid(const TextureCubeSpecification& specification)
    {
        if (specification.Size == 0)
        {
            QUASAR_ENGINE_ERROR("Cannot create a cube texture of faces of 0x0 pixels");
            return false;
        }
        if (specification.Layers == 0)
        {
            QUASAR_ENGINE_ERROR("Cannot create a cube texture of 0 layers");
            return false;
        }
        return true;
    }

    std::uint32_t Texture2D::GetLevelCount() const
    {
        return m_Specification.Mipmaps ? static_cast<std::uint32_t>(std::bit_width(std::max(m_Specification.Width, m_Specification.Height))) : 1;
    }

    std::uint32_t TextureCube::GetLevelCount() const
    {
        return m_Specification.Mipmaps ? static_cast<std::uint32_t>(std::bit_width(m_Specification.Size)) : 1;
    }

    Texture3D::Texture3D(const Texture3DSpecification& specification) : m_Specification(specification) {}

    bool Texture3D::IsValid(const Texture3DSpecification& specification)
    {
        if (specification.Width == 0 || specification.Height == 0 || specification.Depth == 0)
        {
            QUASAR_ENGINE_ERROR("Cannot create a 3D texture of {}x{}x{} pixels", specification.Width, specification.Height, specification.Depth);
            return false;
        }
        return true;
    }
}
