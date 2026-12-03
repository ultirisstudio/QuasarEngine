#include <quasar/renderer/lighting/IrradianceVolume.h>

#include <quasar/log/Log.h>
#include <quasar/renderer/EngineShaders.h>

#include <glm/common.hpp>
#include <glm/matrix.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cstddef>
#include <utility>

namespace Quasar
{
    namespace
    {
        constexpr std::uint32_t CaptureSize = 10;
        constexpr std::uint32_t FaceCount = 6;
        constexpr std::uint32_t BlockCount = 7;
        constexpr std::uint32_t StoreGroupSize = 64;
        constexpr std::uint32_t CapturesBinding = 0;
        constexpr std::uint32_t RadianceSlot = 0;
        constexpr std::uint32_t VisibilitySlot = 1;
        constexpr std::uint32_t ProbesUnit = 0;
        constexpr float SpacingGrowth = 1.25f;
        constexpr float SnapTolerance = 1e-3f;
    }

    IrradianceVolume::IrradianceVolume(GraphicsContext& context, const BoundingBox& bounds, const glm::uvec3& resolution, Scope<Shader> projection,
                                       Scope<Shader> store, Scope<StorageBuffer> captures, Scope<Texture3D> map)
        : m_Context(&context), m_Bounds(bounds), m_Resolution(resolution), m_Projection(std::move(projection)), m_Store(std::move(store)),
          m_Captures(std::move(captures)), m_Map(std::move(map))
    {
    }

    Scope<IrradianceVolume> IrradianceVolume::Create(GraphicsContext& context, const BoundingBox& bounds, const glm::uvec3& resolution)
    {
        if (!glm::all(glm::greaterThan(bounds.Max, bounds.Min)))
        {
            QUASAR_ENGINE_ERROR("Cannot create an irradiance volume of an empty box");
            return nullptr;
        }
        const std::uint64_t probes = std::uint64_t{resolution.x} * resolution.y * resolution.z;
        if (probes == 0 || probes > MaxProbes)
        {
            QUASAR_ENGINE_ERROR("Cannot create an irradiance volume of {}x{}x{} probes: it needs 1 to {} probes", resolution.x, resolution.y, resolution.z,
                                MaxProbes);
            return nullptr;
        }
        Scope<Shader> projection = LoadEngineShader(context, "IrradianceProjection");
        Scope<Shader> store = LoadEngineShader(context, "IrradianceStore");
        Scope<StorageBuffer> captures = context.CreateStorageBuffer(probes * FaceCount * CaptureSize * sizeof(glm::vec4), CapturesBinding);
        Scope<Texture3D> map = context.CreateTexture3D({.Width = resolution.x, .Height = resolution.y, .Depth = resolution.z * BlockCount});
        if (projection == nullptr || store == nullptr || captures == nullptr || map == nullptr)
        {
            QUASAR_ENGINE_ERROR("Cannot create an irradiance volume of {}x{}x{} probes", resolution.x, resolution.y, resolution.z);
            return nullptr;
        }
        return Scope<IrradianceVolume>(
            new IrradianceVolume(context, bounds, resolution, std::move(projection), std::move(store), std::move(captures), std::move(map)));
    }

    IrradianceGrid IrradianceVolume::Cover(const BoundingBox& box, float spacing)
    {
        float step = std::max(spacing, MinSpacing);
        while (true)
        {
            const glm::vec3 low = glm::floor((box.Min / step) + SnapTolerance) * step;
            const glm::vec3 high = glm::max(glm::ceil((box.Max / step) - SnapTolerance) * step, low + step);
            const glm::uvec3 cells(glm::max(glm::round((high - low) / step), glm::vec3(1.0f)));
            if (std::uint64_t{cells.x} * cells.y * cells.z <= MaxProbes)
            {
                const glm::vec3 inset = glm::vec3(glm::greaterThan(cells, glm::uvec3(1))) * (0.5f * step);
                return {.Bounds = {.Min = low + inset, .Max = high - inset}, .Resolution = cells, .Cells = {.Min = low, .Max = high}};
            }
            step *= SpacingGrowth;
        }
    }

    glm::vec3 IrradianceVolume::GetProbePosition(std::uint32_t probe) const
    {
        const glm::vec3 center = (m_Bounds.Min + m_Bounds.Max) * 0.5f;
        if (probe >= GetProbeCount())
        {
            return center;
        }
        const glm::uvec3 cell(probe % m_Resolution.x, (probe / m_Resolution.x) % m_Resolution.y, probe / (m_Resolution.x * m_Resolution.y));
        const glm::vec3 steps = glm::max(glm::vec3(m_Resolution) - 1.0f, glm::vec3(1.0f));
        const glm::vec3 position = m_Bounds.Min + ((m_Bounds.Max - m_Bounds.Min) * glm::vec3(cell) / steps);
        return glm::mix(position, center, glm::vec3(glm::equal(m_Resolution, glm::uvec3(1))));
    }

    glm::vec3 IrradianceVolume::GetCellSize() const
    {
        return (m_Bounds.Max - m_Bounds.Min) / glm::max(glm::vec3(m_Resolution) - 1.0f, glm::vec3(1.0f));
    }

    void IrradianceVolume::BeginCapture()
    {
        m_Store->SetInt("u_Clear", 1);
        m_Store->SetVec3("u_Resolution", glm::vec3(m_Resolution));
        m_Captures->Bind();
        m_Map->BindImage(ProbesUnit);
        m_Context->DispatchCompute(*m_Store, {(GetProbeCount() + StoreGroupSize - 1) / StoreGroupSize, 1, 1});
    }

    void IrradianceVolume::AddFace(std::uint32_t probe, std::uint32_t face, const Framebuffer& radiance, const Framebuffer& visibility,
                                   const glm::mat4& viewProjection)
    {
        if (probe >= GetProbeCount() || face >= FaceCount)
        {
            QUASAR_ENGINE_ERROR("Cannot add the face {} to the probe {}: the irradiance volume has {} probes of {} faces", face, probe, GetProbeCount(),
                                FaceCount);
            return;
        }
        radiance.BindColorTexture(0, RadianceSlot);
        visibility.BindColorTexture(0, VisibilitySlot);
        m_Captures->Bind();
        m_Projection->SetMat4("u_ClipToWorld", glm::inverse(viewProjection));
        m_Projection->SetInt("u_Capture", static_cast<int>((probe * FaceCount) + face));
        m_Context->DispatchCompute(*m_Projection, {1, 1, 1});
    }

    void IrradianceVolume::EndCapture()
    {
        m_Store->SetInt("u_Clear", 0);
        m_Store->SetVec3("u_Resolution", glm::vec3(m_Resolution));
        m_Captures->Bind();
        m_Map->BindImage(ProbesUnit);
        m_Context->DispatchCompute(*m_Store, {(GetProbeCount() + StoreGroupSize - 1) / StoreGroupSize, 1, 1});
        m_Baked = true;
    }
}
