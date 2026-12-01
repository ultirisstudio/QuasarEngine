#include <platform/opengl/OpenGLTexture.h>

#include <platform/opengl/OpenGLDevice.h>

#include <quasar/log/Log.h>

#include <glad/gl.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Quasar
{
    namespace
    {
        struct PixelFormat
        {
            GLenum Internal = GL_RGBA8;
            GLenum Format = GL_RGBA;
            GLenum Type = GL_UNSIGNED_BYTE;
        };

        PixelFormat GetPixelFormat(TextureFormat format)
        {
            switch (format)
            {
                case TextureFormat::R8:
                    return {.Internal = GL_R8, .Format = GL_RED, .Type = GL_UNSIGNED_BYTE};
                case TextureFormat::Rgba8:
                    return {.Internal = GL_RGBA8, .Format = GL_RGBA, .Type = GL_UNSIGNED_BYTE};
                case TextureFormat::Srgba8:
                    return {.Internal = GL_SRGB8_ALPHA8, .Format = GL_RGBA, .Type = GL_UNSIGNED_BYTE};
                case TextureFormat::Rgba16F:
                    return {.Internal = GL_RGBA16F, .Format = GL_RGBA, .Type = GL_FLOAT};
                case TextureFormat::R32F:
                    return {.Internal = GL_R32F, .Format = GL_RED, .Type = GL_FLOAT};
            }
            return {};
        }

        GLint GetMinFilter(TextureFilter filter, bool mipmaps)
        {
            if (filter == TextureFilter::Nearest)
            {
                return mipmaps ? GL_NEAREST_MIPMAP_NEAREST : GL_NEAREST;
            }
            return mipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR;
        }

        bool CanBindImage(const OpenGLDevice& device, std::uint32_t unit, std::uint32_t level, std::uint32_t levels, TextureFormat format)
        {
            const std::uint32_t unitCount = device.GetLimits().ImageUnits;
            if (unit >= unitCount)
            {
                QUASAR_ENGINE_ERROR("Cannot bind a texture to the image unit {}: OpenGL has the units 0 to {}", unit, unitCount - 1);
                return false;
            }
            if (level >= levels)
            {
                QUASAR_ENGINE_ERROR("Cannot bind the level {} of a texture of {} levels as an image", level, levels);
                return false;
            }
            if (format == TextureFormat::Srgba8)
            {
                QUASAR_ENGINE_ERROR("Cannot bind a texture of format Srgba8 as an image: the shaders cannot write sRGB");
                return false;
            }
            return true;
        }

        GLint GetWrap(TextureWrap wrap)
        {
            switch (wrap)
            {
                case TextureWrap::Repeat:
                    return GL_REPEAT;
                case TextureWrap::MirroredRepeat:
                    return GL_MIRRORED_REPEAT;
                case TextureWrap::ClampToEdge:
                    return GL_CLAMP_TO_EDGE;
            }
            return GL_REPEAT;
        }
    }

    OpenGLTexture2D::OpenGLTexture2D(const TextureSpecification& specification, OpenGLDevice& device)
        : Texture2D(specification), m_Device(&device), m_Levels(GetLevelCount())
    {
        glCreateTextures(GL_TEXTURE_2D, 1, &m_Texture);
        glTextureStorage2D(m_Texture, static_cast<GLsizei>(m_Levels), GetPixelFormat(specification.Format).Internal, static_cast<GLsizei>(specification.Width),
                           static_cast<GLsizei>(specification.Height));
        glTextureParameteri(m_Texture, GL_TEXTURE_MIN_FILTER, GetMinFilter(specification.Filter, specification.Mipmaps));
        glTextureParameteri(m_Texture, GL_TEXTURE_MAG_FILTER, specification.Filter == TextureFilter::Nearest ? GL_NEAREST : GL_LINEAR);
        glTextureParameteri(m_Texture, GL_TEXTURE_WRAP_S, GetWrap(specification.Wrap));
        glTextureParameteri(m_Texture, GL_TEXTURE_WRAP_T, GetWrap(specification.Wrap));
        const float maxAnisotropy = device.GetLimits().Anisotropy;
        if (maxAnisotropy > 1.0f && specification.Filter == TextureFilter::Linear && specification.Mipmaps)
        {
            glTextureParameterf(m_Texture, GL_TEXTURE_MAX_ANISOTROPY,
                                specification.Anisotropy > 1.0f ? std::min(specification.Anisotropy, maxAnisotropy) : 1.0f);
        }
    }

    OpenGLTexture2D::~OpenGLTexture2D()
    {
        m_Device->GetState().ForgetTexture(m_Texture);
        glDeleteTextures(1, &m_Texture);
    }

    Scope<OpenGLTexture2D> OpenGLTexture2D::Create(const TextureSpecification& specification, std::span<const std::byte> pixels, OpenGLDevice& device)
    {
        if (!IsValid(specification))
        {
            return nullptr;
        }

        const std::uint32_t maxSize = device.GetLimits().TextureSize;
        if (specification.Width > maxSize || specification.Height > maxSize)
        {
            QUASAR_ENGINE_ERROR("Cannot create a texture of {}x{} pixels: OpenGL allows at most {}x{}", specification.Width, specification.Height, maxSize,
                                maxSize);
            return nullptr;
        }

        const std::size_t size = std::size_t{specification.Width} * specification.Height * GetTexturePixelSize(specification.Format);
        if (!pixels.empty() && pixels.size() != size)
        {
            QUASAR_ENGINE_ERROR("Cannot create a texture of {}x{} pixels from {} bytes: it needs {}", specification.Width, specification.Height, pixels.size(),
                                size);
            return nullptr;
        }

        Scope<OpenGLTexture2D> texture(new OpenGLTexture2D(specification, device));
        if (pixels.empty())
        {
            texture->Clear();
        }
        else
        {
            texture->Write(pixels);
        }
        return texture;
    }

    void OpenGLTexture2D::Bind(std::uint32_t slot)
    {
        const std::uint32_t slotCount = m_Device->GetLimits().TextureSlots;
        if (slot >= slotCount)
        {
            QUASAR_ENGINE_ERROR("Cannot bind a texture to the slot {}: OpenGL has the slots 0 to {}", slot, slotCount - 1);
            return;
        }
        m_Device->GetState().BindTexture(slot, m_Texture);
    }

    void OpenGLTexture2D::BindImage(std::uint32_t unit, std::uint32_t level)
    {
        if (!CanBindImage(*m_Device, unit, level, m_Levels, GetSpecification().Format))
        {
            return;
        }
        ++m_Device->GetStatistics().TextureBinds;
        glBindImageTexture(unit, m_Texture, static_cast<GLint>(level), GL_FALSE, 0, GL_READ_WRITE, GetPixelFormat(GetSpecification().Format).Internal);
    }

    std::vector<glm::vec4> OpenGLTexture2D::Read(std::uint32_t level) const
    {
        if (level >= m_Levels)
        {
            QUASAR_ENGINE_ERROR("Cannot read the level {} of a texture of {} levels", level, m_Levels);
            return {};
        }
        const std::size_t width = std::max(GetSpecification().Width >> level, 1U);
        const std::size_t height = std::max(GetSpecification().Height >> level, 1U);
        std::vector<glm::vec4> pixels(width * height);
        glGetTextureImage(m_Texture, static_cast<GLint>(level), GL_RGBA, GL_FLOAT, static_cast<GLsizei>(pixels.size() * sizeof(glm::vec4)), pixels.data());
        return pixels;
    }

    ImTextureID OpenGLTexture2D::GetImGuiTexture() const
    {
        return static_cast<ImTextureID>(m_Texture);
    }

    void OpenGLTexture2D::Write(std::span<const std::byte> pixels)
    {
        const TextureSpecification& specification = GetSpecification();
        const PixelFormat format = GetPixelFormat(specification.Format);
        ++m_Device->GetStatistics().Uploads;
        m_Device->GetStatistics().UploadedBytes += pixels.size();

        // The rows of the pixels follow each other without padding, which OpenGL only assumes with an alignment of 1
        GLint alignment = 4;
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTextureSubImage2D(m_Texture, 0, 0, 0, static_cast<GLsizei>(specification.Width), static_cast<GLsizei>(specification.Height), format.Format,
                            format.Type, pixels.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);

        if (m_Levels > 1)
        {
            glGenerateTextureMipmap(m_Texture);
        }
    }

    void OpenGLTexture2D::Clear()
    {
        const PixelFormat format = GetPixelFormat(GetSpecification().Format);
        for (std::uint32_t level = 0; level < m_Levels; ++level)
        {
            glClearTexImage(m_Texture, static_cast<GLint>(level), format.Format, format.Type, nullptr);
        }
    }

    OpenGLTextureCube::OpenGLTextureCube(const TextureCubeSpecification& specification, OpenGLDevice& device) : TextureCube(specification), m_Device(&device)
    {
        const auto size = static_cast<GLsizei>(specification.Size);
        if (specification.Layers > 1)
        {
            glCreateTextures(GL_TEXTURE_CUBE_MAP_ARRAY, 1, &m_Texture);
            glTextureStorage3D(m_Texture, static_cast<GLsizei>(GetLevelCount()), GetPixelFormat(specification.Format).Internal, size, size,
                               static_cast<GLsizei>(specification.Layers * 6));
        }
        else
        {
            glCreateTextures(GL_TEXTURE_CUBE_MAP, 1, &m_Texture);
            glTextureStorage2D(m_Texture, static_cast<GLsizei>(GetLevelCount()), GetPixelFormat(specification.Format).Internal, size, size);
        }
        glTextureParameteri(m_Texture, GL_TEXTURE_MIN_FILTER, GetMinFilter(TextureFilter::Linear, specification.Mipmaps));
        glTextureParameteri(m_Texture, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        for (const GLenum wrap : std::array<GLenum, 3>{GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R})
        {
            glTextureParameteri(m_Texture, wrap, GL_CLAMP_TO_EDGE);
        }
    }

    OpenGLTextureCube::~OpenGLTextureCube()
    {
        m_Device->GetState().ForgetTexture(m_Texture);
        glDeleteTextures(1, &m_Texture);
    }

    Scope<OpenGLTextureCube> OpenGLTextureCube::Create(const TextureCubeSpecification& specification, OpenGLDevice& device)
    {
        if (!IsValid(specification))
        {
            return nullptr;
        }
        const std::uint32_t maxSize = device.GetLimits().CubeTextureSize;
        if (specification.Size > maxSize)
        {
            QUASAR_ENGINE_ERROR("Cannot create a cube texture of faces of {}x{} pixels: OpenGL allows at most {}x{}", specification.Size, specification.Size,
                                maxSize, maxSize);
            return nullptr;
        }
        const std::uint32_t maxLayers = device.GetLimits().ArrayTextureLayers / 6;
        if (specification.Layers > 1 && specification.Layers > maxLayers)
        {
            QUASAR_ENGINE_ERROR("Cannot create a cube texture of {} layers: OpenGL allows at most {}", specification.Layers, maxLayers);
            return nullptr;
        }

        Scope<OpenGLTextureCube> texture(new OpenGLTextureCube(specification, device));
        const PixelFormat format = GetPixelFormat(specification.Format);
        for (std::uint32_t level = 0; level < texture->GetLevelCount(); ++level)
        {
            glClearTexImage(texture->m_Texture, static_cast<GLint>(level), format.Format, format.Type, nullptr);
        }
        return texture;
    }

    void OpenGLTextureCube::Bind(std::uint32_t slot)
    {
        const std::uint32_t slotCount = m_Device->GetLimits().TextureSlots;
        if (slot >= slotCount)
        {
            QUASAR_ENGINE_ERROR("Cannot bind a cube texture to the slot {}: OpenGL has the slots 0 to {}", slot, slotCount - 1);
            return;
        }
        m_Device->GetState().BindTexture(slot, m_Texture);
    }

    void OpenGLTextureCube::BindImage(std::uint32_t unit, std::uint32_t level)
    {
        if (!CanBindImage(*m_Device, unit, level, GetLevelCount(), GetSpecification().Format))
        {
            return;
        }
        ++m_Device->GetStatistics().TextureBinds;
        glBindImageTexture(unit, m_Texture, static_cast<GLint>(level), GL_TRUE, 0, GL_WRITE_ONLY, GetPixelFormat(GetSpecification().Format).Internal);
    }

    void OpenGLTextureCube::CopyFrom(const TextureCube& source, std::uint32_t layer)
    {
        const TextureCubeSpecification& specification = GetSpecification();
        const TextureCubeSpecification& copied = source.GetSpecification();
        if (layer >= specification.Layers)
        {
            QUASAR_ENGINE_ERROR("Cannot copy a cube texture into the layer {} of a cube texture of {} layers", layer, specification.Layers);
            return;
        }
        if (copied.Layers != 1 || copied.Size != specification.Size || copied.Format != specification.Format || source.GetLevelCount() != GetLevelCount())
        {
            QUASAR_ENGINE_ERROR("Cannot copy a cube texture of faces of {}x{} pixels into one of {}x{}: they need one layer, the same size, format and levels",
                                copied.Size, copied.Size, specification.Size, specification.Size);
            return;
        }
        const GLenum target = specification.Layers > 1 ? GL_TEXTURE_CUBE_MAP_ARRAY : GL_TEXTURE_CUBE_MAP;
        const GLuint name = dynamic_cast<const OpenGLTextureCube&>(source).m_Texture;
        for (std::uint32_t level = 0; level < GetLevelCount(); ++level)
        {
            const auto size = static_cast<GLsizei>(std::max(specification.Size >> level, 1U));
            glCopyImageSubData(name, GL_TEXTURE_CUBE_MAP, static_cast<GLint>(level), 0, 0, 0, m_Texture, target, static_cast<GLint>(level), 0, 0,
                               static_cast<GLint>(layer * 6), size, size, 6);
        }
    }

    void OpenGLTextureCube::GenerateMipmaps()
    {
        if (GetLevelCount() > 1)
        {
            glGenerateTextureMipmap(m_Texture);
        }
    }

    std::vector<glm::vec4> OpenGLTextureCube::Read(std::uint32_t level) const
    {
        if (level >= GetLevelCount())
        {
            QUASAR_ENGINE_ERROR("Cannot read the level {} of a cube texture of {} levels", level, GetLevelCount());
            return {};
        }
        const std::size_t size = std::max(GetSpecification().Size >> level, 1U);
        std::vector<glm::vec4> pixels(size * size * 6 * GetSpecification().Layers);
        glGetTextureImage(m_Texture, static_cast<GLint>(level), GL_RGBA, GL_FLOAT, static_cast<GLsizei>(pixels.size() * sizeof(glm::vec4)), pixels.data());
        return pixels;
    }

    OpenGLTexture3D::OpenGLTexture3D(const Texture3DSpecification& specification, OpenGLDevice& device) : Texture3D(specification), m_Device(&device)
    {
        glCreateTextures(GL_TEXTURE_3D, 1, &m_Texture);
        glTextureStorage3D(m_Texture, 1, GetPixelFormat(specification.Format).Internal, static_cast<GLsizei>(specification.Width),
                           static_cast<GLsizei>(specification.Height), static_cast<GLsizei>(specification.Depth));
        glTextureParameteri(m_Texture, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTextureParameteri(m_Texture, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        for (const GLenum wrap : std::array<GLenum, 3>{GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R})
        {
            glTextureParameteri(m_Texture, wrap, GL_CLAMP_TO_EDGE);
        }
    }

    OpenGLTexture3D::~OpenGLTexture3D()
    {
        m_Device->GetState().ForgetTexture(m_Texture);
        glDeleteTextures(1, &m_Texture);
    }

    Scope<OpenGLTexture3D> OpenGLTexture3D::Create(const Texture3DSpecification& specification, OpenGLDevice& device)
    {
        if (!IsValid(specification))
        {
            return nullptr;
        }
        const std::uint32_t maxSize = device.GetLimits().Texture3DSize;
        if (std::max({specification.Width, specification.Height, specification.Depth}) > maxSize)
        {
            QUASAR_ENGINE_ERROR("Cannot create a 3D texture of {}x{}x{} pixels: OpenGL allows at most {} along each axis", specification.Width,
                                specification.Height, specification.Depth, maxSize);
            return nullptr;
        }

        Scope<OpenGLTexture3D> texture(new OpenGLTexture3D(specification, device));
        const PixelFormat format = GetPixelFormat(specification.Format);
        glClearTexImage(texture->m_Texture, 0, format.Format, format.Type, nullptr);
        return texture;
    }

    void OpenGLTexture3D::Bind(std::uint32_t slot)
    {
        const std::uint32_t slotCount = m_Device->GetLimits().TextureSlots;
        if (slot >= slotCount)
        {
            QUASAR_ENGINE_ERROR("Cannot bind a 3D texture to the slot {}: OpenGL has the slots 0 to {}", slot, slotCount - 1);
            return;
        }
        m_Device->GetState().BindTexture(slot, m_Texture);
    }

    void OpenGLTexture3D::BindImage(std::uint32_t unit)
    {
        if (!CanBindImage(*m_Device, unit, 0, 1, GetSpecification().Format))
        {
            return;
        }
        ++m_Device->GetStatistics().TextureBinds;
        glBindImageTexture(unit, m_Texture, 0, GL_TRUE, 0, GL_WRITE_ONLY, GetPixelFormat(GetSpecification().Format).Internal);
    }

    std::vector<glm::vec4> OpenGLTexture3D::Read() const
    {
        const Texture3DSpecification& specification = GetSpecification();
        std::vector<glm::vec4> pixels(std::size_t{specification.Width} * specification.Height * specification.Depth);
        glGetTextureImage(m_Texture, 0, GL_RGBA, GL_FLOAT, static_cast<GLsizei>(pixels.size() * sizeof(glm::vec4)), pixels.data());
        return pixels;
    }
}
