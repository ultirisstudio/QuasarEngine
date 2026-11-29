#pragma once

#include <quasar/core/UUID.h>
#include <quasar/scene/Entity.h>

#include <vector>

namespace Quasar
{
    class AssetManager;
    class Scene;
}

namespace Quasar::Sandbox
{
    class EntitiesPanel
    {
    public:
        void Draw(Scene& scene, AssetManager& assets);

    private:
        void DrawTree(Scene& scene, const std::vector<Entity>& roots);

        UUID m_Selected;
    };
}
