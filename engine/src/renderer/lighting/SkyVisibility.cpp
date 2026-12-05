#include <quasar/renderer/lighting/SkyVisibility.h>

#include <quasar/log/Log.h>
#include <quasar/renderer/EngineShaders.h>

#include <glm/common.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace Quasar
{
    namespace
    {
        constexpr std::uint32_t HeightsGroupSize = 8;
        constexpr float MinDistance = 0.01f;

        std::uint32_t DivideRoundingUp(std::uint32_t value, std::uint32_t divisor)
        {
            return (value + divisor - 1) / divisor;
        }
    }

    SkyVisibilityCamera ComputeSkyVisibilityCamera(const glm::vec3& position, const SkyVisibilitySettings& settings)
    {
        const std::uint32_t resolution = std::max(settings.Resolution, 1U);
        const float distance = std::max(settings.Distance, MinDistance);
        const float height = std::max(settings.Height, MinDistance);
        const float texel = 2.0f * distance / static_cast<float>(resolution);
        const glm::vec2 center = glm::floor(glm::vec2(position.x, position.z) / texel) * texel;

        SkyVisibilityCamera sky{.View = Camera(), .Resolution = resolution, .TexelSize = texel, .Top = position.y + height, .Depth = 2.0f * height};
        sky.View.SetViewportSize(resolution, resolution);
        sky.View.SetOrthographic({.Height = 2.0f * distance, .Near = 0.0f, .Far = sky.Depth});
        sky.View.SetPosition({center.x, sky.Top, center.y});
        sky.View.LookAt({center.x, position.y, center.y}, {0.0f, 0.0f, -1.0f});
        return sky;
    }

    SkyVisibility::SkyVisibility(GraphicsContext& context, Scope<Shader> heights, Scope<Framebuffer> depth)
        : m_Context(&context), m_HeightsShader(std::move(heights)), m_Depth(std::move(depth))
    {
    }

    Scope<SkyVisibility> SkyVisibility::Create(GraphicsContext& context)
    {
        Scope<Shader> heights = LoadEngineShader(context, "SkyHeights");
        Scope<Framebuffer> depth = context.CreateFramebuffer({.Width = 1, .Height = 1, .Attachments = {FramebufferFormat::Depth32F}});
        if (heights == nullptr || depth == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot create the visibility of the sky: its shader or its framebuffer cannot be created");
            return nullptr;
        }
        return Scope<SkyVisibility>(new SkyVisibility(context, std::move(heights), std::move(depth)));
    }

    Framebuffer& SkyVisibility::BeginDepth(const SkyVisibilityCamera& camera)
    {
        m_Depth->Resize(camera.Resolution, camera.Resolution);
        m_Depth->ClearDepthStencil();
        return *m_Depth;
    }

    void SkyVisibility::Build(const SkyVisibilityCamera& camera)
    {
        const std::uint32_t size = camera.Resolution;
        if (m_Heights == nullptr || m_Heights->GetSpecification().Width != size)
        {
            m_Result = {};
            m_Heights = m_Context->CreateTexture2D({.Width = size,
                                                    .Height = size,
                                                    .Format = TextureFormat::R32F,
                                                    .Filter = TextureFilter::Linear,
                                                    .Wrap = TextureWrap::ClampToEdge,
                                                    .Anisotropy = 1.0f},
                                                   {});
            if (m_Heights == nullptr)
            {
                QUASAR_ENGINE_ERROR("Cannot create the heights of the visibility of the sky, of {}x{} pixels", size, size);
                return;
            }
        }

        m_Depth->BindDepthValues(0);
        m_HeightsShader->SetVec4("u_Range", {camera.Top, camera.Depth, 0.0f, 0.0f});
        for (std::uint32_t level = 0; level < m_Heights->GetLevelCount(); ++level)
        {
            if (level > 0)
            {
                m_Heights->Bind(0);
            }
            m_HeightsShader->SetInt("u_SourceLevel", static_cast<int>(level) - 1);
            m_Heights->BindImage(0, level);
            const std::uint32_t levelSize = std::max(size >> level, 1U);
            m_Context->DispatchCompute(*m_HeightsShader, {DivideRoundingUp(levelSize, HeightsGroupSize), DivideRoundingUp(levelSize, HeightsGroupSize), 1});
        }
        m_Result = {.Heights = m_Heights.get(), .ViewProjection = camera.View.GetViewProjection(), .TexelSize = camera.TexelSize};
    }
}
