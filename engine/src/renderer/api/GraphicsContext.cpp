#include <quasar/renderer/api/GraphicsContext.h>

#include <quasar/log/Log.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace Quasar
{
    Texture2D* GraphicsContext::GetDefaultTexture(DefaultTexture texture)
    {
        Scope<Texture2D>& made = m_DefaultTextures.at(static_cast<std::size_t>(texture));
        if (made == nullptr)
        {
            const bool white = texture == DefaultTexture::White;
            const std::array<std::uint8_t, 4> pixel = white ? std::array<std::uint8_t, 4>{255, 255, 255, 255} : std::array<std::uint8_t, 4>{128, 128, 255, 255};
            made = CreateTexture2D({.Width = 1, .Height = 1, .Format = white ? TextureFormat::Srgba8 : TextureFormat::Rgba8, .Mipmaps = false},
                                   std::as_bytes(std::span(pixel)));
        }
        return made.get();
    }

    FrameProfiler& GraphicsContext::GetProfiler()
    {
        if (m_Profiler == nullptr)
        {
            m_Profiler = CreateScope<FrameProfiler>([this] { return CreateTimestampQuery(); });
        }
        return *m_Profiler;
    }

    void GraphicsContext::EndFrame()
    {
        m_FrameStatistics = m_CurrentStatistics;
        m_CurrentStatistics = {};
        ++m_FrameNumber;
        OnEndFrame();
    }

    void GraphicsContext::ReleaseResources()
    {
        for (Scope<Texture2D>& texture : m_DefaultTextures)
        {
            texture.reset();
        }
        m_Profiler.reset();
    }
}
