#pragma once

#include <quasar/core/Base.h>
#include <quasar/renderer/Camera.h>
#include <quasar/renderer/api/Buffer.h>
#include <quasar/renderer/api/GraphicsContext.h>
#include <quasar/renderer/api/Shader.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/lighting/Lights.h>

namespace Quasar
{
    class FogVolume
    {
    public:
        static Scope<FogVolume> Create(GraphicsContext& context);

        void Bind(const SceneLights& lights, const Camera& camera);

    private:
        FogVolume(GraphicsContext& context, Scope<Shader> scattering, Scope<Shader> integration, Scope<FrameUniformBuffer> grid, Scope<Texture3D> scattered,
                  Scope<Texture3D> integrated);

        GraphicsContext* m_Context;
        Scope<Shader> m_Scattering;
        Scope<Shader> m_Integration;
        Scope<FrameUniformBuffer> m_Grid;
        Scope<Texture3D> m_Scattered;
        Scope<Texture3D> m_Integrated;
    };
}
