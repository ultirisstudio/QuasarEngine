#pragma once

#include <quasar/core/Base.h>
#include <quasar/renderer/api/Texture.h>

#include <glm/vec4.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Quasar
{
    class OpenGLDevice;

    class OpenGLTexture2D final : public Texture2D
    {
    public:
        static Scope<OpenGLTexture2D> Create(const TextureSpecification& specification, std::span<const std::byte> pixels, OpenGLDevice& device);

        ~OpenGLTexture2D() override;

        OpenGLTexture2D(const OpenGLTexture2D&) = delete;
        OpenGLTexture2D& operator=(const OpenGLTexture2D&) = delete;
        OpenGLTexture2D(OpenGLTexture2D&&) = delete;
        OpenGLTexture2D& operator=(OpenGLTexture2D&&) = delete;

        void Bind(std::uint32_t slot) override;
        void BindImage(std::uint32_t unit, std::uint32_t level) override;
        std::vector<glm::vec4> Read(std::uint32_t level) const override;
        ImTextureID GetImGuiTexture() const override;

    private:
        OpenGLTexture2D(const TextureSpecification& specification, OpenGLDevice& device);

        void Write(std::span<const std::byte> pixels) override;
        void Clear();

        OpenGLDevice* m_Device;
        std::uint32_t m_Texture = 0;
        std::uint32_t m_Levels = 1;
    };

    class OpenGLTextureCube final : public TextureCube
    {
    public:
        static Scope<OpenGLTextureCube> Create(const TextureCubeSpecification& specification, OpenGLDevice& device);

        ~OpenGLTextureCube() override;

        OpenGLTextureCube(const OpenGLTextureCube&) = delete;
        OpenGLTextureCube& operator=(const OpenGLTextureCube&) = delete;
        OpenGLTextureCube(OpenGLTextureCube&&) = delete;
        OpenGLTextureCube& operator=(OpenGLTextureCube&&) = delete;

        void Bind(std::uint32_t slot) override;
        void BindImage(std::uint32_t unit, std::uint32_t level) override;
        void CopyFrom(const TextureCube& source, std::uint32_t layer) override;
        void GenerateMipmaps() override;
        std::vector<glm::vec4> Read(std::uint32_t level) const override;

    private:
        OpenGLTextureCube(const TextureCubeSpecification& specification, OpenGLDevice& device);

        OpenGLDevice* m_Device;
        std::uint32_t m_Texture = 0;
    };

    class OpenGLTexture3D final : public Texture3D
    {
    public:
        static Scope<OpenGLTexture3D> Create(const Texture3DSpecification& specification, OpenGLDevice& device);

        ~OpenGLTexture3D() override;

        OpenGLTexture3D(const OpenGLTexture3D&) = delete;
        OpenGLTexture3D& operator=(const OpenGLTexture3D&) = delete;
        OpenGLTexture3D(OpenGLTexture3D&&) = delete;
        OpenGLTexture3D& operator=(OpenGLTexture3D&&) = delete;

        void Bind(std::uint32_t slot) override;
        void BindImage(std::uint32_t unit) override;
        std::vector<glm::vec4> Read() const override;

    private:
        OpenGLTexture3D(const Texture3DSpecification& specification, OpenGLDevice& device);

        OpenGLDevice* m_Device;
        std::uint32_t m_Texture = 0;
    };
}
