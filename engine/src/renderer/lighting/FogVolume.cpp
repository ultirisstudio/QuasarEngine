#include <renderer/lighting/FogVolume.h>

#include <quasar/renderer/Color.h>
#include <quasar/renderer/EngineShaders.h>
#include <quasar/renderer/FrameProfiler.h>
#include <quasar/renderer/ShaderBindings.h>
#include <quasar/renderer/lighting/Fog.h>
#include <quasar/renderer/lighting/FogHistory.h>

#include <glm/common.hpp>
#include <glm/mat4x4.hpp>
#include <glm/matrix.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>

namespace Quasar
{
    namespace
    {
        constexpr std::uint32_t GroupSize = 8;
        constexpr std::uint32_t ImageUnit = 1;
        constexpr float SmallestStart = 0.05f;
        constexpr float NewFrameShare = 0.05f;
        constexpr std::uint32_t JitterLength = 16;

        struct FogVolumeData
        {
            glm::mat4 ViewToWorld{1.0f};
            glm::vec4 Volume{0.0f};
            glm::vec4 Albedo{0.0f};
            glm::mat4 PreviousViewProjection{1.0f};
            glm::vec4 PreviousDepth{0.0f};
            glm::vec4 History{0.0f};
            glm::vec4 Jitter{0.0f};
        };

        static_assert(sizeof(FogVolumeData) == 208, "The FogVolume block follows std140");

        float GetHalton(std::uint32_t index, std::uint32_t base)
        {
            float value = 0.0f;
            float fraction = 1.0f;
            while (index > 0)
            {
                fraction /= static_cast<float>(base);
                value += fraction * static_cast<float>(index % base);
                index /= base;
            }
            return value;
        }

        glm::vec4 GetDepthRow(const glm::mat4& view)
        {
            return {view[0][2], view[1][2], view[2][2], view[3][2]};
        }

        float GetNear(const Camera& camera)
        {
            return camera.GetProjectionType() == ProjectionType::Perspective ? camera.GetPerspective().Near : camera.GetOrthographic().Near;
        }

        std::optional<FogVolumeData> ToFogVolumeData(const SceneLights& lights, const Camera& camera)
        {
            if (!lights.Fog || lights.Fog->Density <= 0.0f || lights.Fog->VolumeDistance <= 0.0f)
            {
                return std::nullopt;
            }
            const float start = std::max(GetNear(camera), SmallestStart);
            const float end = std::max(lights.Fog->VolumeDistance, start * 2.0f);
            const float scale = static_cast<float>(FogVolumeSize.z) / std::log(end / start);
            return FogVolumeData{.ViewToWorld = glm::inverse(camera.GetView()),
                                 .Volume = {1.0f, end, scale, -std::log(start) * scale},
                                 .Albedo = glm::vec4(SrgbToLinear(glm::max(lights.Fog->Color, glm::vec3(0.0f))), start)};
        }

        std::uint32_t GetGroups(std::uint32_t size)
        {
            return (size + GroupSize - 1) / GroupSize;
        }
    }

    FogVolume::FogVolume(GraphicsContext& context, Scope<Shader> scattering, Scope<Shader> integration, Scope<FrameUniformBuffer> grid,
                         Scope<Texture3D> scattered, Scope<Texture3D> integrated)
        : m_Context(&context), m_Scattering(std::move(scattering)), m_Integration(std::move(integration)), m_Grid(std::move(grid)),
          m_Scattered(std::move(scattered)), m_Integrated(std::move(integrated))
    {
    }

    Scope<FogVolume> FogVolume::Create(GraphicsContext& context)
    {
        Scope<Shader> scattering = LoadEngineShader(context, "FogScattering");
        Scope<Shader> integration = LoadEngineShader(context, "FogIntegration");
        Scope<FrameUniformBuffer> grid = context.CreateFrameUniformBuffer(sizeof(FogVolumeData), ShaderBindings::FogVolume);
        const Texture3DSpecification size{.Width = FogVolumeSize.x, .Height = FogVolumeSize.y, .Depth = FogVolumeSize.z};
        Scope<Texture3D> scattered = context.CreateTexture3D(size);
        Scope<Texture3D> integrated = context.CreateTexture3D(size);
        if (scattering == nullptr || integration == nullptr || grid == nullptr || scattered == nullptr || integrated == nullptr)
        {
            return nullptr;
        }
        return Scope<FogVolume>(
            new FogVolume(context, std::move(scattering), std::move(integration), std::move(grid), std::move(scattered), std::move(integrated)));
    }

    void FogVolume::Bind(const SceneLights& lights, const Camera& camera)
    {
        const auto bindData = [this](const FogVolumeData& data)
        {
            if (const std::optional<std::uint32_t> part = m_Grid->Add(data))
            {
                m_Grid->Bind(*part);
            }
        };
        const std::optional<FogVolumeData> volume = ToFogVolumeData(lights, camera);
        if (!volume.has_value() || !lights.Fog.has_value())
        {
            if (lights.FogHistory != nullptr)
            {
                lights.FogHistory->Reset();
            }
            bindData(FogVolumeData{});
            m_Integrated->Bind(ShaderBindings::FogVolumeMap);
            return;
        }

        FogVolumeData data = *volume;
        const HeightFog& fog = *lights.Fog;
        FogHistory* history = lights.FogHistory;
        if (history != nullptr && history->m_Valid && history->m_Fog == fog)
        {
            const std::uint32_t index = (history->m_Frame % JitterLength) + 1;
            data.Jitter = {GetHalton(index, 2) - 0.5f, GetHalton(index, 3) - 0.5f, GetHalton(index, 5) - 0.5f, 0.0f};
            data.PreviousViewProjection = history->m_ViewProjection;
            data.PreviousDepth = history->m_DepthRow;
            data.History = {1.0f, NewFrameShare, history->m_Slices.x, history->m_Slices.y};
        }
        bindData(data);

        const ProfilerSection section(&m_Context->GetProfiler(), "Fog volume");
        Texture3D& scattered = history != nullptr ? *history->m_Volumes.at(1 - history->m_Latest) : *m_Scattered;
        if (history != nullptr)
        {
            history->m_Volumes.at(history->m_Latest)->Bind(ShaderBindings::FogVolumeMap);
        }
        scattered.BindImage(ImageUnit);
        m_Context->DispatchCompute(*m_Scattering, {GetGroups(FogVolumeSize.x), GetGroups(FogVolumeSize.y), FogVolumeSize.z});
        scattered.Bind(ShaderBindings::FogVolumeMap);
        m_Integrated->BindImage(ImageUnit);
        m_Context->DispatchCompute(*m_Integration, {GetGroups(FogVolumeSize.x), GetGroups(FogVolumeSize.y), 1});
        m_Integrated->Bind(ShaderBindings::FogVolumeMap);
        if (history != nullptr)
        {
            history->m_Latest = 1 - history->m_Latest;
            history->m_Valid = true;
            ++history->m_Frame;
            history->m_ViewProjection = camera.GetViewProjection();
            history->m_DepthRow = GetDepthRow(camera.GetView());
            history->m_Slices = {data.Volume.z, data.Volume.w};
            history->m_Fog = fog;
        }
    }
}
