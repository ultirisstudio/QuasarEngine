#include <renderer/lighting/LightClusters.h>

#include <renderer/lighting/LightValues.h>

#include <quasar/renderer/EngineShaders.h>
#include <quasar/renderer/FrameProfiler.h>
#include <quasar/renderer/ShaderBindings.h>

#include <glm/mat4x4.hpp>
#include <glm/matrix.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace Quasar
{
    namespace
    {
        constexpr std::uint32_t CullingGroupSize = 64;
        constexpr float SmallestSliceDepth = 0.01f;
        constexpr float PointLightInner = -1.0f;
        constexpr float PointLightOuter = -2.0f;

        struct LocalLightData
        {
            glm::vec4 PositionRange{0.0f};
            glm::vec4 ColorInner{0.0f};
            glm::vec4 DirectionOuter{0.0f};
        };

        static_assert(sizeof(LocalLightData) == 48, "The elements of the LocalLights block follow std430");

        struct GridData
        {
            glm::mat4 InverseProjection{1.0f};
            glm::uvec4 Count{0};
            glm::vec4 Slices{0.0f};
            glm::vec4 Depth{0.0f};
            glm::uvec4 Lights{0};
        };

        static_assert(sizeof(GridData) == 128, "The LightGrid block follows std140");

        constexpr std::uint32_t ClusterTotal = LightClusterCount.x * LightClusterCount.y * LightClusterCount.z;

        LocalLightData ToLocalLight(const PointLight& light)
        {
            return {.PositionRange = glm::vec4(light.Position, light.Range),
                    .ColorInner = glm::vec4(ToRadiance(light.Color, light.Intensity), PointLightInner),
                    .DirectionOuter = glm::vec4(glm::vec3(0.0f), PointLightOuter)};
        }

        LocalLightData ToLocalLight(const SpotLight& light)
        {
            const float outer = std::cos(light.OuterAngle);
            const float inner = std::max(std::cos(light.InnerAngle), outer + 1e-4f);
            return {.PositionRange = glm::vec4(light.Position, light.Range),
                    .ColorInner = glm::vec4(ToRadiance(light.Color, light.Intensity), inner),
                    .DirectionOuter = glm::vec4(NormalizeDirection(light.Direction, glm::vec3(0.0f, 0.0f, -1.0f)), outer)};
        }

        glm::vec2 GetDepthRange(const Camera& camera)
        {
            if (camera.GetProjectionType() == ProjectionType::Perspective)
            {
                return {camera.GetPerspective().Near, camera.GetPerspective().Far};
            }
            return {camera.GetOrthographic().Near, camera.GetOrthographic().Far};
        }

        GridData ToGridData(const Camera& camera, glm::uvec2 targetSize, std::uint32_t first, std::uint32_t count)
        {
            const glm::vec2 depth = GetDepthRange(camera);
            const float near = std::max(depth.x, SmallestSliceDepth);
            const float far = std::max(depth.y, near * 2.0f);
            const float scale = static_cast<float>(LightClusterCount.z) / std::log(far / near);
            const glm::vec2 tile = glm::vec2(glm::max(targetSize, glm::uvec2(1))) / glm::vec2(LightClusterCount.x, LightClusterCount.y);
            return {.InverseProjection = glm::inverse(camera.GetProjection()),
                    .Count = glm::uvec4(LightClusterCount, MaxLightsPerCluster),
                    .Slices = {scale, -std::log(near) * scale, tile.x, tile.y},
                    .Depth = {std::min(depth.x, near), std::max(depth.y, far), 0.0f, 0.0f},
                    .Lights = {first, count, 0, 0}};
        }
    }

    LightClusters::LightClusters(GraphicsContext& context, Scope<Shader> culling, Scope<FrameUniformBuffer> grid, Scope<FrameStorageBuffer> lights,
                                 Scope<StorageBuffer> clusters)
        : m_Context(&context), m_Culling(std::move(culling)), m_Grid(std::move(grid)), m_Lights(std::move(lights)), m_Clusters(std::move(clusters))
    {
    }

    Scope<LightClusters> LightClusters::Create(GraphicsContext& context)
    {
        Scope<Shader> culling = LoadEngineShader(context, "LightCulling");
        Scope<FrameUniformBuffer> grid = context.CreateFrameUniformBuffer(sizeof(GridData), ShaderBindings::LightGrid);
        Scope<FrameStorageBuffer> lights = context.CreateFrameStorageBuffer(sizeof(LocalLightData), ShaderBindings::LocalLights);
        Scope<StorageBuffer> clusters =
            context.CreateStorageBuffer(std::size_t{ClusterTotal} * (1 + MaxLightsPerCluster) * sizeof(std::uint32_t), ShaderBindings::LightClusters);
        if (culling == nullptr || grid == nullptr || lights == nullptr || clusters == nullptr)
        {
            return nullptr;
        }
        return Scope<LightClusters>(new LightClusters(context, std::move(culling), std::move(grid), std::move(lights), std::move(clusters)));
    }

    void LightClusters::Bind(const SceneLights& lights, const Camera& camera, glm::uvec2 targetSize)
    {
        const std::uint32_t first = m_Lights->GetCount();
        const std::uint32_t count = AddLights(lights);
        if (const std::optional<std::uint32_t> part = m_Grid->Add(ToGridData(camera, targetSize, first, count)))
        {
            m_Grid->Bind(*part);
        }
        m_Lights->Bind();
        m_Clusters->Bind();
        if (count > 0)
        {
            const ProfilerSection section(&m_Context->GetProfiler(), "Light culling");
            m_Context->DispatchCompute(*m_Culling, {(ClusterTotal + CullingGroupSize - 1) / CullingGroupSize, 1, 1});
        }
    }

    std::uint32_t LightClusters::AddLights(const SceneLights& lights)
    {
        std::uint32_t count = 0;
        for (const PointLight& light : lights.Points)
        {
            if (!m_Lights->Add(ToLocalLight(light)))
            {
                return count;
            }
            ++count;
        }
        for (const SpotLight& light : lights.Spots)
        {
            if (!m_Lights->Add(ToLocalLight(light)))
            {
                return count;
            }
            ++count;
        }
        return count;
    }
}
