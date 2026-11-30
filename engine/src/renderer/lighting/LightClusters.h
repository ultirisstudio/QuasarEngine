#pragma once

#include <quasar/core/Base.h>
#include <quasar/renderer/Camera.h>
#include <quasar/renderer/api/Buffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/lighting/Lights.h>

#include <glm/vec2.hpp>

#include <cstdint>

namespace Quasar
{
    class LightClusters
    {
    public:
        static Scope<LightClusters> Create(GraphicsContext& context);

        void Bind(const SceneLights& lights, const Camera& camera, glm::uvec2 targetSize);

    private:
        LightClusters(GraphicsContext& context, Scope<Shader> culling, Scope<FrameUniformBuffer> grid, Scope<FrameStorageBuffer> lights,
                      Scope<StorageBuffer> clusters);

        std::uint32_t AddLights(const SceneLights& lights);

        GraphicsContext* m_Context;
        Scope<Shader> m_Culling;
        Scope<FrameUniformBuffer> m_Grid;
        Scope<FrameStorageBuffer> m_Lights;
        Scope<StorageBuffer> m_Clusters;
    };
}
