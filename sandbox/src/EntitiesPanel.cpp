#include "EntitiesPanel.h"

#include <quasar/asset/AssetManager.h>
#include <quasar/asset/AssetRegistry.h>
#include <quasar/asset/MaterialDescription.h>
#include <quasar/renderer/api/Buffer.h>
#include <quasar/renderer/api/Texture.h>
#include <quasar/renderer/api/VertexArray.h>
#include <quasar/renderer/mesh/Mesh.h>
#include <quasar/scene/Scene.h>
#include <quasar/scene/components/MeshRendererComponent.h>
#include <quasar/scene/components/RelationshipComponent.h>
#include <quasar/scene/components/TransformComponent.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <imgui.h>
#include <spdlog/fmt/fmt.h>

#include <ranges>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

namespace Quasar::Sandbox
{
    namespace
    {
        constexpr float TreeShare = 0.4f;
        constexpr float ThumbnailSize = 64.0f;

        void Text(const std::string& text)
        {
            ImGui::TextUnformatted(text.c_str());
        }

        void DisabledText(const char* text)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextUnformatted(text);
            ImGui::PopStyleColor();
        }

        std::string FormatVector(glm::vec3 vector)
        {
            return fmt::format("{:.3f}, {:.3f}, {:.3f}", vector.x, vector.y, vector.z);
        }

        std::string FormatValue(const MaterialValue& value)
        {
            return std::visit(
                [](const auto& member) -> std::string
                {
                    using Value = std::decay_t<decltype(member)>;
                    if constexpr (std::is_same_v<Value, float>)
                    {
                        return fmt::format("{:.3f}", member);
                    }
                    else if constexpr (std::is_same_v<Value, glm::vec2>)
                    {
                        return fmt::format("{:.3f}, {:.3f}", member.x, member.y);
                    }
                    else if constexpr (std::is_same_v<Value, glm::vec3>)
                    {
                        return FormatVector(member);
                    }
                    else
                    {
                        return fmt::format("{:.3f}, {:.3f}, {:.3f}, {:.3f}", member.x, member.y, member.z, member.w);
                    }
                },
                value);
        }

        std::string DescribeAsset(const AssetManager& assets, UUID id)
        {
            const AssetMetadata* metadata = assets.GetRegistry().Find(id);
            if (metadata == nullptr)
            {
                return "Built in or made in memory";
            }
            return metadata->Type == AssetType::Mesh ? fmt::format("{} #{}", metadata->Path, metadata->Index) : metadata->Path;
        }

        void DrawMesh(const MeshRendererComponent& renderer, AssetManager& assets)
        {
            ImGui::SeparatorText("Mesh");
            Text(DescribeAsset(assets, renderer.Mesh.GetId()));
            Text(fmt::format("Casts shadows: {}", renderer.CastShadows ? "yes" : "no"));
            const Mesh* mesh = assets.Get(renderer.Mesh);
            if (mesh == nullptr)
            {
                DisabledText("Not loaded");
                return;
            }
            if (const IndexBuffer* indices = mesh->GetVertexArray().GetIndexBuffer(); indices != nullptr)
            {
                Text(fmt::format("{} triangles", indices->GetCount() / 3));
            }
            if (const auto& bounds = mesh->GetBounds(); bounds)
            {
                Text(fmt::format("Bounds {} to {}", FormatVector(bounds->Min), FormatVector(bounds->Max)));
            }
        }

        void DrawMaterial(const MeshRendererComponent& renderer, AssetManager& assets)
        {
            ImGui::SeparatorText("Material");
            Text(DescribeAsset(assets, renderer.Material.GetId()));
            const MaterialDescription* description = assets.GetDescription(renderer.Material);
            if (description == nullptr)
            {
                DisabledText("No description");
                return;
            }
            Text(fmt::format("Pipeline {}", description->Pipeline));
            if (ImGui::BeginTable("Values", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV))
            {
                for (const auto& [name, value] : description->Values)
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(name.c_str());
                    ImGui::TableNextColumn();
                    Text(FormatValue(value));
                }
                ImGui::EndTable();
            }
            for (const auto& [name, handle] : description->Textures)
            {
                ImGui::PushID(name.c_str());
                const Texture2D* texture = assets.Get(handle);
                if (texture != nullptr)
                {
                    ImGui::Image(texture->GetImGuiTexture(), {ThumbnailSize, ThumbnailSize});
                    ImGui::SameLine();
                }
                ImGui::BeginGroup();
                ImGui::TextUnformatted(name.c_str());
                Text(DescribeAsset(assets, handle.GetId()));
                if (texture != nullptr)
                {
                    const TextureSpecification& specification = texture->GetSpecification();
                    Text(
                        fmt::format("{}x{}, {}", specification.Width, specification.Height, specification.Format == TextureFormat::Srgba8 ? "sRGB" : "linear"));
                }
                ImGui::EndGroup();
                ImGui::PopID();
            }
        }

        void DrawSelection(Entity entity, AssetManager& assets)
        {
            ImGui::SeparatorText(entity.GetName().c_str());
            Text(fmt::format("UUID {}", entity.GetUUID().ToString()));
            if (const auto* transform = entity.TryGet<TransformComponent>(); transform != nullptr)
            {
                Text(fmt::format("Position {}", FormatVector(transform->Position)));
                Text(fmt::format("Rotation {}", FormatVector(glm::degrees(glm::eulerAngles(transform->Rotation)))));
                Text(fmt::format("Scale {}", FormatVector(transform->Scale)));
            }
            const auto* renderer = entity.TryGet<MeshRendererComponent>();
            if (renderer == nullptr)
            {
                DisabledText("No mesh");
                return;
            }
            DrawMesh(*renderer, assets);
            DrawMaterial(*renderer, assets);
        }
    }

    void EntitiesPanel::Draw(Scene& scene, AssetManager& assets)
    {
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos({viewport->WorkPos.x + 10.0f, viewport->WorkPos.y + viewport->WorkSize.y - 10.0f}, ImGuiCond_FirstUseEver, {0.0f, 1.0f});
        ImGui::SetNextWindowSize({420.0f, viewport->WorkSize.y * 0.6f}, ImGuiCond_FirstUseEver);
        if (!ImGui::Begin("Entities"))
        {
            ImGui::End();
            return;
        }

        Text(fmt::format("{} entities", scene.GetEntityCount()));
        std::vector<Entity> roots;
        scene.ForEach<RelationshipComponent>(
            [&roots](Entity entity, const RelationshipComponent& relationship)
            {
                if (!relationship.Parent.IsValid())
                {
                    roots.push_back(entity);
                }
            });
        if (ImGui::BeginChild("Tree", {0.0f, ImGui::GetContentRegionAvail().y * TreeShare}, ImGuiChildFlags_Borders))
        {
            DrawTree(scene, roots);
        }
        ImGui::EndChild();

        const Entity selected = m_Selected.IsValid() ? scene.FindEntity(m_Selected) : Entity();
        if (!selected.IsValid())
        {
            DisabledText("Select an entity to see its mesh and its material");
            ImGui::End();
            return;
        }
        const bool primaryCamera = selected == scene.FindPrimaryCamera();
        ImGui::BeginDisabled(primaryCamera);
        const bool destroy = ImGui::Button("Delete") || (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Delete));
        ImGui::EndDisabled();
        if (primaryCamera)
        {
            ImGui::SameLine();
            DisabledText("The primary camera is kept");
        }
        if (ImGui::BeginChild("Selection"))
        {
            DrawSelection(selected, assets);
        }
        ImGui::EndChild();
        if (destroy && !primaryCamera)
        {
            scene.DestroyEntity(selected);
            m_Selected = UUID();
        }
        ImGui::End();
    }

    void EntitiesPanel::DrawTree(Scene& scene, const std::vector<Entity>& roots)
    {
        struct Step
        {
            Entity Node;
            bool Close = false;
        };
        std::vector<Step> steps;
        for (const Entity root : std::views::reverse(roots))
        {
            steps.push_back({.Node = root});
        }
        while (!steps.empty())
        {
            const Step step = steps.back();
            steps.pop_back();
            if (step.Close)
            {
                ImGui::TreePop();
                continue;
            }
            const std::vector<UUID>& children = step.Node.Get<RelationshipComponent>().Children;
            ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
            if (children.empty())
            {
                flags |= ImGuiTreeNodeFlags_Leaf;
            }
            if (step.Node.GetUUID() == m_Selected)
            {
                flags |= ImGuiTreeNodeFlags_Selected;
            }
            const std::string label = step.Node.GetName() + "##" + step.Node.GetUUID().ToString();
            const bool open = ImGui::TreeNodeEx(label.c_str(), flags);
            if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
            {
                m_Selected = step.Node.GetUUID();
            }
            if (!open)
            {
                continue;
            }
            steps.push_back({.Node = step.Node, .Close = true});
            for (const UUID child : std::views::reverse(children))
            {
                if (const Entity found = scene.FindEntity(child); found.IsValid())
                {
                    steps.push_back({.Node = found});
                }
            }
        }
    }
}
