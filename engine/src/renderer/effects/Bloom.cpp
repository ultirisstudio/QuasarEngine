#include <quasar/renderer/effects/Bloom.h>

#include <quasar/log/Log.h>
#include <quasar/renderer/api/Buffer.h>

#include <glm/vec4.hpp>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

namespace Quasar
{
    namespace
    {
        constexpr std::uint32_t AutoExposureBinding = 0;
        glm::vec2 GetTexel(const Framebuffer& framebuffer)
        {
            const FramebufferSpecification& specification = framebuffer.GetSpecification();
            return {1.0f / static_cast<float>(specification.Width), 1.0f / static_cast<float>(specification.Height)};
        }
    }

    Bloom::Bloom(const BloomSettings& settings, Resources resources)
        : PostProcessEffect("Bloom", PostProcessStage::BeforeToneMapping), m_Settings(settings), m_Resources(std::move(resources))
    {
    }

    Scope<Bloom> Bloom::Create(GraphicsContext& context, const BloomSettings& settings)
    {
        Resources resources;
        resources.Pass = FullscreenPass::Create(context);
        resources.Downsample = FullscreenProgram::Load(context, "BloomDownsample");
        resources.Upsample = FullscreenProgram::Load(context, "BloomUpsample", BlendMode::Additive);
        resources.Composite = FullscreenProgram::Load(context, "BloomComposite");
        bool created = resources.Pass != nullptr && resources.Downsample.IsValid() && resources.Upsample.IsValid() && resources.Composite.IsValid();
        for (Scope<Framebuffer>& level : resources.Levels)
        {
            level = context.CreateFramebuffer({.Width = 1, .Height = 1, .Attachments = {FramebufferFormat::Rgba16F}});
            created = created && level != nullptr;
        }
        if (!created)
        {
            QUASAR_ENGINE_ERROR("Cannot create a bloom: its shaders, its pipelines or its framebuffers cannot be created");
            return nullptr;
        }
        return Scope<Bloom>(new Bloom(settings, std::move(resources)));
    }

    void Bloom::ResizeLevels(glm::uvec2 size)
    {
        m_LevelCount = 0;
        while (m_LevelCount < MaxLevels && (m_LevelCount == 0 || size.x > 1 || size.y > 1))
        {
            size = glm::max(size / 2U, glm::uvec2(1));
            m_Resources.Levels.at(m_LevelCount)->Resize(size.x, size.y);
            ++m_LevelCount;
        }
    }

    void Bloom::Apply(const PostProcessInput& input, Framebuffer* target)
    {
        ResizeLevels(input.Size);
        const auto& levels = m_Resources.Levels;
        const float threshold = std::max(m_Settings.Threshold, 0.0f);
        const float knee = threshold * std::clamp(m_Settings.SoftKnee, 0.0f, 1.0f);
        const float radius = std::max(m_Settings.Radius, 0.0f);

        Shader& downsample = *m_Resources.Downsample.Shader;
        downsample.SetVec4("u_Threshold", {threshold, threshold - knee, 2.0f * knee, 0.25f / (knee + 1e-5f)});
        downsample.SetFloat("u_Exposure", input.Exposure);
        downsample.SetInt("u_UseAutoExposure", input.AutoExposure != nullptr ? 1 : 0);
        if (input.AutoExposure != nullptr)
        {
            input.AutoExposure->BindTo(AutoExposureBinding);
        }
        const Framebuffer* source = input.Source;
        for (std::size_t index = 0; index < m_LevelCount; ++index)
        {
            downsample.SetInt("u_Prefilter", index == 0 ? 1 : 0);
            downsample.SetVec2("u_TargetTexel", GetTexel(*levels.at(index)));
            source->BindColorTexture(0, 0);
            m_Resources.Pass->Draw(*m_Resources.Downsample.Pipeline, levels.at(index).get());
            source = levels.at(index).get();
        }

        Shader& upsample = *m_Resources.Upsample.Shader;
        upsample.SetFloat("u_Radius", radius);
        for (std::size_t index = m_LevelCount - 1; index > 0; --index)
        {
            upsample.SetVec2("u_TargetTexel", GetTexel(*levels.at(index - 1)));
            levels.at(index)->BindColorTexture(0, 0);
            m_Resources.Pass->Draw(*m_Resources.Upsample.Pipeline, levels.at(index - 1).get());
        }

        Shader& composite = *m_Resources.Composite.Shader;
        composite.SetVec2("u_TargetTexel", {1.0f / static_cast<float>(input.Size.x), 1.0f / static_cast<float>(input.Size.y)});
        composite.SetFloat("u_Radius", radius);
        composite.SetFloat("u_Intensity", std::max(m_Settings.Intensity, 0.0f) / static_cast<float>(m_LevelCount));
        input.Source->BindColorTexture(0, 0);
        levels.front()->BindColorTexture(0, 1);
        m_Resources.Pass->Draw(*m_Resources.Composite.Pipeline, target);
    }
}
