#include <quasar/renderer/effects/AutoExposure.h>

#include <quasar/log/Log.h>
#include <quasar/renderer/EngineShaders.h>

#include <glm/vec2.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <utility>
#include <vector>

namespace Quasar
{
    namespace
    {
        constexpr std::uint32_t GroupSize = 16;
        constexpr std::uint32_t BinsBinding = 0;
        constexpr std::uint32_t ExposureBinding = 1;
        constexpr std::uint32_t ImageSlot = 0;

        std::array<float, 3> ReadValues(const StorageBuffer& buffer)
        {
            std::array<float, 3> values{};
            const std::vector<std::byte> bytes = buffer.Read();
            std::memcpy(values.data(), bytes.data(), std::min(bytes.size(), sizeof(values)));
            return values;
        }
    }

    AutoExposure::AutoExposure(GraphicsContext& context, Scope<Shader> histogram, Scope<Shader> average, Scope<StorageBuffer> bins,
                               Scope<StorageBuffer> exposure)
        : m_Context(&context), m_Histogram(std::move(histogram)), m_Average(std::move(average)), m_Bins(std::move(bins)), m_Exposure(std::move(exposure))
    {
    }

    Scope<AutoExposure> AutoExposure::Create(GraphicsContext& context)
    {
        Scope<Shader> histogram = LoadEngineShader(context, "AutoExposureHistogram");
        Scope<Shader> average = LoadEngineShader(context, "AutoExposureAverage");
        Scope<StorageBuffer> bins = context.CreateStorageBuffer(BinCount * sizeof(std::uint32_t), BinsBinding);
        Scope<StorageBuffer> exposure = context.CreateStorageBuffer(4 * sizeof(float), ExposureBinding);
        if (histogram == nullptr || average == nullptr || bins == nullptr || exposure == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot create an auto exposure");
            return nullptr;
        }
        return Scope<AutoExposure>(new AutoExposure(context, std::move(histogram), std::move(average), std::move(bins), std::move(exposure)));
    }

    void AutoExposure::Update(const Framebuffer& image, const AutoExposureSettings& settings, float deltaTime)
    {
        const FramebufferSpecification& specification = image.GetSpecification();
        const glm::vec2 logRange(MinLog2, MaxLog2);
        image.BindColorTexture(0, ImageSlot);
        m_Bins->Bind();
        m_Histogram->SetVec2("u_LogRange", logRange);
        m_Context->DispatchCompute(*m_Histogram, {(specification.Width + GroupSize - 1) / GroupSize, (specification.Height + GroupSize - 1) / GroupSize, 1});

        const float low = std::clamp(settings.LowPercentile, 0.0f, 1.0f);
        const float minLuminance = std::max(settings.MinLuminance, 1e-6f);
        m_Exposure->Bind();
        m_Average->SetVec2("u_LogRange", logRange);
        m_Average->SetVec2("u_Percentiles", {low, std::clamp(settings.HighPercentile, low, 1.0f)});
        m_Average->SetVec2("u_LuminanceRange", {minLuminance, std::max(settings.MaxLuminance, minLuminance)});
        m_Average->SetVec2("u_Speeds", {settings.BrightenSpeed, settings.DarkenSpeed});
        m_Average->SetFloat("u_Compensation", settings.Compensation);
        m_Average->SetFloat("u_DeltaTime", std::max(deltaTime, 0.0f));
        m_Average->SetInt("u_Reset", m_Reset ? 1 : 0);
        m_Context->DispatchCompute(*m_Average, {1, 1, 1});
        m_Reset = false;
    }

    float AutoExposure::ReadExposure() const
    {
        return ReadValues(*m_Exposure)[0];
    }

    float AutoExposure::ReadLuminance() const
    {
        return ReadValues(*m_Exposure)[1];
    }
}
