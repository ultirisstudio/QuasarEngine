#include <quasar/renderer/lighting/FogHistory.h>

#include <quasar/renderer/lighting/Fog.h>

#include <utility>

namespace Quasar
{
    FogHistory::FogHistory(std::array<Scope<Texture3D>, 2> volumes) : m_Volumes(std::move(volumes)) {}

    Scope<FogHistory> FogHistory::Create(GraphicsContext& context)
    {
        const Texture3DSpecification size{.Width = FogVolumeSize.x, .Height = FogVolumeSize.y, .Depth = FogVolumeSize.z};
        std::array<Scope<Texture3D>, 2> volumes{context.CreateTexture3D(size), context.CreateTexture3D(size)};
        if (volumes[0] == nullptr || volumes[1] == nullptr)
        {
            return nullptr;
        }
        return Scope<FogHistory>(new FogHistory(std::move(volumes)));
    }
}
