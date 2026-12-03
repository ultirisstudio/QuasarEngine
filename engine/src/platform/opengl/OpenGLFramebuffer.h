#pragma once

#include <quasar/core/Base.h>
#include <quasar/renderer/api/Framebuffer.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace Quasar
{
    class OpenGLDevice;
    class OpenGLState;

    void ClearOpenGLDepthStencil(OpenGLState& state, std::uint32_t framebuffer, float depth, std::uint8_t stencil);

    class OpenGLFramebuffer final : public Framebuffer
    {
    public:
        static Scope<OpenGLFramebuffer> Create(const FramebufferSpecification& specification, OpenGLDevice& device);

        ~OpenGLFramebuffer() override;

        OpenGLFramebuffer(const OpenGLFramebuffer&) = delete;
        OpenGLFramebuffer& operator=(const OpenGLFramebuffer&) = delete;
        OpenGLFramebuffer(OpenGLFramebuffer&&) = delete;
        OpenGLFramebuffer& operator=(OpenGLFramebuffer&&) = delete;

        void Bind() override;
        void Unbind() override;
        void Resize(std::uint32_t width, std::uint32_t height) override;

        void SetDrawAttachments(std::span<const std::uint32_t> attachments) override;
        void ClearColor(std::uint32_t attachment, glm::vec4 color) override;
        void ClearInteger(std::uint32_t attachment, int value) override;
        void ClearDepthStencil(float depth, std::uint8_t stencil) override;

        std::optional<int> ReadInteger(std::uint32_t attachment, std::uint32_t x, std::uint32_t y) override;
        void BindColorTexture(std::uint32_t attachment, std::uint32_t slot) const override;
        void BindDepthTexture(std::uint32_t slot) const override;
        void BindDepthValues(std::uint32_t slot) const override;
        void CopyDepth(Framebuffer& target) const override;
        ImTextureID GetImGuiTexture(std::uint32_t attachment) const override;

    private:
        OpenGLFramebuffer(const FramebufferSpecification& specification, OpenGLDevice& device);

        void ApplyDrawBuffers(const std::vector<std::uint32_t>& drawBuffers) const;
        void ClearAttachment(std::size_t index, const std::function<void()>& clear) const;

        bool CreateTargets();
        void DestroyTargets();
        void Resolve();
        bool IsMultisampled() const;
        bool HasDepthTexture() const;
        std::optional<std::size_t> FindColor(std::uint32_t attachment, bool integer, const char* action) const;
        std::uint32_t GetReadableTexture(std::size_t index) const;

        OpenGLDevice* m_Device;
        std::vector<FramebufferFormat> m_ColorFormats;
        std::optional<FramebufferFormat> m_DepthFormat;

        std::uint32_t m_Framebuffer = 0;
        std::vector<std::uint32_t> m_ColorTextures;
        std::vector<std::uint32_t> m_DrawBuffers;
        std::uint32_t m_DepthStencil = 0;
        std::uint32_t m_DepthTexture = 0;
        std::uint32_t m_DepthValues = 0;
        std::uint32_t m_ResolveFramebuffer = 0;
        std::vector<std::uint32_t> m_ResolvedTextures;
    };
}
