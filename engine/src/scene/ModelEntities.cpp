#include <quasar/scene/ModelEntities.h>

#include <quasar/scene/components/MeshRendererComponent.h>
#include <quasar/scene/components/TransformComponent.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/matrix_decompose.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace Quasar
{
    namespace
    {
        TransformComponent ToTransform(const glm::mat4& matrix)
        {
            TransformComponent transform;
            glm::vec3 skew(0.0f);
            glm::vec4 perspective(0.0f);
            if (!glm::decompose(matrix, transform.Scale, transform.Rotation, transform.Position, skew, perspective))
            {
                return {};
            }
            return transform;
        }

        void AddPart(Entity entity, const ModelPart& part)
        {
            entity.Add<MeshRendererComponent>(MeshRendererComponent{.Mesh = part.Mesh, .Material = part.Material});
        }
    }

    Entity CreateModelEntities(Scene& scene, const Model& model, std::string name)
    {
        const Entity root = scene.CreateEntity(std::move(name));
        std::vector<Entity> entities;
        entities.reserve(model.Nodes.size());
        std::vector<std::optional<std::size_t>> parents(model.Nodes.size());
        for (std::size_t index = 0; index < model.Nodes.size(); ++index)
        {
            const ModelNode& node = model.Nodes[index];
            Entity entity = index == 0 ? root : scene.CreateEntity(node.Name);
            entity.Get<TransformComponent>() = ToTransform(node.Transform);
            if (const std::optional<std::size_t> parent = parents[index])
            {
                entity.SetParent(entities.at(*parent), false);
            }
            for (const std::size_t child : node.Children)
            {
                if (child > index && child < parents.size())
                {
                    parents[child] = index;
                }
            }
            if (node.Parts.size() == 1)
            {
                AddPart(entity, node.Parts.front());
            }
            else
            {
                for (const ModelPart& part : node.Parts)
                {
                    Entity child = scene.CreateEntity(node.Name);
                    child.SetParent(entity, false);
                    AddPart(child, part);
                }
            }
            entities.push_back(entity);
        }
        return root;
    }
}
