#include "panels/ContentBrowserPanel.h"

#include "EditorContext.h"
#include "EditorText.h"
#include "EditorUI.h"
#include "Project.h"

#include <quasar/io/File.h>
#include <quasar/io/Path.h>
#include <quasar/log/Log.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cfloat>
#include <cstddef>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

namespace Quasar::Editor
{
    namespace
    {
        constexpr ImVec2 InitialSize{640.0f, 320.0f};
        constexpr ImVec2 CardSize{96.0f, 112.0f};
        constexpr float TreeWidth = 200.0f;

        constexpr float ShownFolderAlpha = 0.35f;
        constexpr float ShownFolderHoveredAlpha = 0.5f;
        constexpr float ShownFolderMarkWidth = 3.0f;

        constexpr float TreeIconScale = 0.8f;

        constexpr float PopupWidth = 420.0f;
        constexpr float ButtonWidth = 110.0f;
        constexpr const char* NamePopupId = "###ContentBrowserName";

        std::string Quote(const std::filesystem::path& path)
        {
            return "\"" + PathToUtf8(path) + "\"";
        }

        void DrawMessage(std::string_view text)
        {
            UI::DrawWrappedText(ImGui::GetStyleColorVec4(ImGuiCol_Text), text);
        }

        bool DrawPopupButtons(const char* confirmKey)
        {
            const ImVec2 size{UI::Scaled(ButtonWidth), 0.0f};
            UI::AlignButtonsRight(2, size.x);
            if (ImGui::Button(TrLabel("project.new.cancel").c_str(), size) || UI::IsCancelPressed())
            {
                ImGui::CloseCurrentPopup();
                return false;
            }
            ImGui::SameLine();
            return ImGui::Button(TrLabel(confirmKey).c_str(), size) || UI::IsConfirmPressed();
        }

        ImVec4 WithAlpha(ImVec4 color, float alpha)
        {
            return {color.x, color.y, color.z, alpha};
        }

        void PushShownFolderColors(ImVec4 accent)
        {
            ImGui::PushStyleColor(ImGuiCol_Header, WithAlpha(accent, ShownFolderAlpha));
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, WithAlpha(accent, ShownFolderHoveredAlpha));
            ImGui::PushStyleColor(ImGuiCol_HeaderActive, WithAlpha(accent, ShownFolderHoveredAlpha));
        }

        void FinishShownFolder(ImVec4 accent, bool scrollToIt)
        {
            ImGui::PopStyleColor(3);
            const ImVec2 min = ImGui::GetItemRectMin();
            ImGui::GetWindowDrawList()->AddRectFilled(min, ImVec2{min.x + UI::Scaled(ShownFolderMarkWidth), ImGui::GetItemRectMax().y},
                                                      ImGui::GetColorU32(accent));
            if (scrollToIt)
            {
                ImGui::SetScrollHereY();
            }
        }

        bool IsInside(const std::filesystem::path& path, const std::filesystem::path& folder)
        {
            return MakeRelativePath(path, folder).has_value();
        }

        std::vector<ContentBrowserEntry> ReadEntries(const std::filesystem::path& directory, std::error_code& error)
        {
            std::vector<ContentBrowserEntry> entries;
            for (std::filesystem::directory_iterator it(directory, error), end; !error && it != end; it.increment(error))
            {
                std::error_code typeError;
                entries.push_back({it->path(), it->is_directory(typeError)});
            }
            if (error)
            {
                return {};
            }

            std::ranges::sort(entries,
                              [](const ContentBrowserEntry& left, const ContentBrowserEntry& right)
                              {
                                  if (left.IsDirectory != right.IsDirectory)
                                  {
                                      return left.IsDirectory;
                                  }
                                  return left.Path.filename() < right.Path.filename();
                              });
            return entries;
        }

        std::vector<ContentBrowserTreeNode> ReadTree(const std::filesystem::path& assets)
        {
            struct Level
            {
                std::vector<ContentBrowserEntry> Entries;
                std::size_t Next = 0;
            };

            std::vector<ContentBrowserTreeNode> tree{{.Path = assets, .IsDirectory = true}};
            std::error_code error;
            std::vector<Level> levels{{.Entries = ReadEntries(assets, error)}};
            while (!levels.empty())
            {
                if (levels.back().Next == levels.back().Entries.size())
                {
                    levels.pop_back();
                    continue;
                }

                const ContentBrowserEntry entry = levels.back().Entries[levels.back().Next++];
                tree.push_back({.Path = entry.Path, .Depth = static_cast<int>(levels.size()), .IsDirectory = entry.IsDirectory});

                std::error_code linkError;
                if (entry.IsDirectory && !std::filesystem::is_symlink(entry.Path, linkError))
                {
                    levels.push_back({.Entries = ReadEntries(entry.Path, error)});
                }
            }

            for (std::size_t index = 0; index + 1 < tree.size(); ++index)
            {
                tree[index].HasChildren = tree[index + 1].Depth > tree[index].Depth;
            }
            return tree;
        }

        ImGuiTreeNodeFlags GetNodeFlags(const ContentBrowserTreeNode& node, bool highlighted)
        {
            ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanFullWidth;
            if (!node.HasChildren)
            {
                flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
            }
            if (node.Depth == 0)
            {
                flags |= ImGuiTreeNodeFlags_DefaultOpen;
            }
            if (highlighted)
            {
                flags |= ImGuiTreeNodeFlags_Selected;
            }
            return flags;
        }

        void DrawNodeLabel(const ContentBrowserTreeNode& node)
        {
            const float size = ImGui::GetTextLineHeight();
            ImGui::SameLine();
            ImGui::Dummy(ImVec2{size, size});
            const ImVec2 min = ImGui::GetItemRectMin();
            const ImVec2 center{min.x + (size / 2.0f), min.y + (size / 2.0f)};
            ImDrawList* drawList = ImGui::GetWindowDrawList();
            if (node.IsDirectory)
            {
                UI::DrawFolderIcon(drawList, center, size * TreeIconScale, ImGui::GetColorU32(ImGuiCol_CheckMark));
            }
            else
            {
                UI::DrawFileIcon(drawList, center, size * TreeIconScale, ImGui::GetColorU32(ImGuiCol_TextDisabled));
            }
            ImGui::SameLine();
            ImGui::TextUnformatted(PathForDisplay(PathToUtf8(node.Path.filename())).c_str());
        }
    }

    ContentBrowserPanel::ContentBrowserPanel(EditorContext& context) : EditorPanel("panel.content_browser", context)
    {
        SetInitialSize(InitialSize);
    }

    void ContentBrowserPanel::OnUpdate([[maybe_unused]] Timestep timestep)
    {
        FollowProject();
    }

    bool ContentBrowserPanel::OpenDirectory(const std::filesystem::path& directory)
    {
        std::error_code error;
        if (m_AssetsDirectory.empty() || !IsInside(directory, m_AssetsDirectory) || !std::filesystem::is_directory(directory, error))
        {
            return false;
        }

        m_ShownDirectory = directory;
        m_RevealShownDirectory = true;
        ReadShownDirectory();
        return true;
    }

    void ContentBrowserPanel::Refresh()
    {
        if (m_AssetsDirectory.empty())
        {
            return;
        }

        m_Tree = ReadTree(m_AssetsDirectory);
        std::filesystem::path shown = IsInside(m_ShownDirectory, m_AssetsDirectory) ? m_ShownDirectory : m_AssetsDirectory;
        std::error_code error;
        while (shown != m_AssetsDirectory && !std::filesystem::is_directory(shown, error))
        {
            shown = shown.parent_path();
        }

        const std::filesystem::path selected = m_Selected;
        const bool moved = shown != m_ShownDirectory;
        m_ShownDirectory = shown;
        m_RevealShownDirectory = m_RevealShownDirectory || moved;
        ReadShownDirectory();
        if (!selected.empty() && std::filesystem::exists(selected, error))
        {
            m_Selected = selected;
        }
    }

    std::string ContentBrowserPanel::AddFolder(std::string_view name)
    {
        const std::filesystem::path folder = m_ShownDirectory / PathFromUtf8(name);
        if (std::string problem = CheckNewName(name, folder); !problem.empty())
        {
            return problem;
        }

        std::error_code error;
        if (!std::filesystem::create_directory(folder, error))
        {
            return Tr("project.error.create_folder", {{"path", Quote(folder)}, {"reason", error.message()}});
        }
        Refresh();
        m_Selected = folder;
        return {};
    }

    std::string ContentBrowserPanel::AddFile(std::string_view name)
    {
        const std::filesystem::path file = m_ShownDirectory / PathFromUtf8(name);
        if (std::string problem = CheckNewName(name, file); !problem.empty())
        {
            return problem;
        }

        std::string reason;
        if (!WriteTextFile(file, "", reason))
        {
            return Tr("content_browser.error.create_file", {{"name", Quote(file.filename())}, {"reason", reason}});
        }
        Refresh();
        m_Selected = file;
        return {};
    }

    std::string ContentBrowserPanel::RenameEntry(const std::filesystem::path& entry, std::string_view name)
    {
        if (!IsEntry(entry))
        {
            return Tr("content_browser.error.rename", {{"name", Quote(entry)}, {"reason", std::make_error_code(std::errc::invalid_argument).message()}});
        }

        const std::filesystem::path renamed = entry.parent_path() / PathFromUtf8(name);
        if (renamed == entry)
        {
            return {};
        }
        if (std::string problem = CheckNewName(name, renamed); !problem.empty())
        {
            return problem;
        }

        std::error_code error;
        std::filesystem::rename(entry, renamed, error);
        if (error)
        {
            return Tr("content_browser.error.rename", {{"name", Quote(entry.filename())}, {"reason", error.message()}});
        }
        Refresh();
        m_Selected = renamed;
        return {};
    }

    std::string ContentBrowserPanel::DeleteEntry(const std::filesystem::path& entry)
    {
        if (!IsEntry(entry))
        {
            return Tr("content_browser.error.delete", {{"name", Quote(entry)}, {"reason", std::make_error_code(std::errc::invalid_argument).message()}});
        }

        std::error_code error;
        std::filesystem::remove_all(entry, error);
        if (error)
        {
            return Tr("content_browser.error.delete", {{"name", Quote(entry.filename())}, {"reason", error.message()}});
        }
        Refresh();
        return {};
    }

    void ContentBrowserPanel::OnImGuiRender()
    {
        if (m_ShownDirectory.empty())
        {
            UI::DrawDisabledText(Tr("content_browser.no_project"));
            return;
        }

        if (IsFocused() && !m_WasFocused)
        {
            Refresh();
        }
        m_WasFocused = IsFocused();

        if (!ImGui::BeginTable("Layout", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV))
        {
            return;
        }
        ImGui::TableSetupColumn("Tree", ImGuiTableColumnFlags_WidthFixed, UI::Scaled(TreeWidth));
        ImGui::TableSetupColumn("Entries", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableNextRow();

        ImGui::TableSetColumnIndex(0);
        if (ImGui::BeginChild("Tree"))
        {
            DrawTree();
        }
        ImGui::EndChild();

        ImGui::TableSetColumnIndex(1);
        DrawToolbar();
        if (ImGui::BeginChild("Entries"))
        {
            if (m_Entries.empty())
            {
                UI::DrawDisabledText(Tr("content_browser.empty_folder"));
            }
            else
            {
                DrawEntries();
            }
            DrawEntriesMenu();
        }
        ImGui::EndChild();

        ImGui::EndTable();

        HandleShortcuts();
        DrawNamePopup();
        DrawDeletePopup();
    }

    void ContentBrowserPanel::FollowProject()
    {
        const std::filesystem::path& project = GetContext().ProjectDirectory;
        if (project == m_ProjectDirectory)
        {
            return;
        }

        m_ProjectDirectory = project;
        m_AssetsDirectory = project.empty() ? std::filesystem::path{} : GetAssetsDirectory(project);
        m_Tree = m_AssetsDirectory.empty() ? std::vector<ContentBrowserTreeNode>{} : ReadTree(m_AssetsDirectory);
        m_ShownDirectory = m_AssetsDirectory;
        m_RevealShownDirectory = true;
        ReadShownDirectory();
    }

    void ContentBrowserPanel::ReadShownDirectory()
    {
        m_Entries.clear();
        m_Selected.clear();
        if (m_ShownDirectory.empty())
        {
            return;
        }

        std::error_code error;
        m_Entries = ReadEntries(m_ShownDirectory, error);
        if (error)
        {
            QUASAR_WARN("Cannot read the folder {}: {}", PathToUtf8(m_ShownDirectory), error.message());
        }
    }

    bool ContentBrowserPanel::IsEntry(const std::filesystem::path& path) const
    {
        return !m_AssetsDirectory.empty() && path != m_AssetsDirectory && IsInside(path, m_AssetsDirectory);
    }

    std::string ContentBrowserPanel::CheckNewName(std::string_view name, const std::filesystem::path& target) const
    {
        if (m_ShownDirectory.empty())
        {
            return Tr("content_browser.no_project");
        }
        if (!IsValidFileName(name))
        {
            return Tr("content_browser.error.invalid_name", {{"name", "\"" + std::string(name) + "\""}});
        }
        std::error_code error;
        if (std::filesystem::exists(target, error) || error)
        {
            return Tr("content_browser.error.exists", {{"name", Quote(target.filename())}});
        }
        return {};
    }

    void ContentBrowserPanel::RequestName(NameAction action, std::filesystem::path renamed)
    {
        m_NameAction = action;
        m_Renamed = std::move(renamed);
        switch (action)
        {
            case NameAction::AddFolder:
                m_Name = Tr("content_browser.new_folder");
                break;
            case NameAction::AddFile:
                m_Name = Tr("content_browser.new_file");
                break;
            case NameAction::Rename:
                m_Name = PathToUtf8(m_Renamed.filename());
                break;
            case NameAction::None:
                return;
        }
        m_PopupError.clear();
        m_NameRequested = true;
    }

    void ContentBrowserPanel::RequestDelete(const std::filesystem::path& entry)
    {
        m_ToDelete = entry;
        m_PopupError.clear();
        m_DeleteRequested = true;
    }

    void ContentBrowserPanel::HandleShortcuts()
    {
        if (!IsFocused() || m_Selected.empty() || ImGui::GetIO().WantTextInput || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId))
        {
            return;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F2, false))
        {
            RequestName(NameAction::Rename, m_Selected);
        }
        else if (ImGui::IsKeyPressed(ImGuiKey_Delete, false))
        {
            RequestDelete(m_Selected);
        }
    }

    void ContentBrowserPanel::DrawToolbar()
    {
        ImGui::BeginDisabled(m_ShownDirectory == m_AssetsDirectory);
        if (ImGui::ArrowButton("##ParentFolder", ImGuiDir_Up))
        {
            OpenDirectory(m_ShownDirectory.parent_path());
        }
        ImGui::EndDisabled();
        if (ImGui::BeginItemTooltip())
        {
            ImGui::TextUnformatted(Tr("content_browser.parent_folder"));
            ImGui::EndTooltip();
        }

        ImGui::SameLine();
        if (m_Selected.empty())
        {
            if (ImGui::Button(TrLabel("content_browser.new_folder").c_str()))
            {
                RequestName(NameAction::AddFolder);
            }
            ImGui::SameLine();
            if (ImGui::Button(TrLabel("content_browser.new_file").c_str()))
            {
                RequestName(NameAction::AddFile);
            }
            return;
        }

        if (ImGui::Button(TrLabel("content_browser.rename").c_str()))
        {
            RequestName(NameAction::Rename, m_Selected);
        }
        ImGui::SameLine();
        if (ImGui::Button(TrLabel("content_browser.delete").c_str()))
        {
            RequestDelete(m_Selected);
        }
    }

    void ContentBrowserPanel::DrawEntries()
    {
        const ImVec2 cardSize = UI::Scaled(CardSize);
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const int columns = std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + spacing) / (cardSize.x + spacing)));

        const ImU32 folderColor = ImGui::GetColorU32(ImGuiCol_CheckMark);
        const ImU32 fileColor = ImGui::GetColorU32(ImGuiCol_TextDisabled);

        std::optional<std::filesystem::path> opened;
        int column = 0;
        for (const ContentBrowserEntry& entry : m_Entries)
        {
            if (column > 0)
            {
                ImGui::SameLine();
            }
            column = (column + 1) % columns;

            const std::string name = PathToUtf8(entry.Path.filename());
            const UI::CardIcon icon = entry.IsDirectory ? UI::CardIcon::Folder : UI::CardIcon::File;
            if (UI::DrawCard(name.c_str(), PathForDisplay(name), cardSize, icon, entry.IsDirectory ? folderColor : fileColor, entry.Path == m_Selected))
            {
                m_Selected = entry.Path;
            }
            if (entry.IsDirectory && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            {
                opened = entry.Path;
            }
            if (ImGui::BeginPopupContextItem())
            {
                m_Selected = entry.Path;
                if (ImGui::MenuItem(TrLabel("content_browser.rename").c_str(), "F2"))
                {
                    RequestName(NameAction::Rename, entry.Path);
                }
                if (ImGui::MenuItem(TrLabel("content_browser.delete").c_str(), "Del"))
                {
                    RequestDelete(entry.Path);
                }
                ImGui::EndPopup();
            }
        }

        if (opened)
        {
            OpenDirectory(*opened);
        }
    }

    void ContentBrowserPanel::DrawEntriesMenu()
    {
        if (ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            m_Selected.clear();
        }
        if (!ImGui::BeginPopupContextWindow("EntriesMenu", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
        {
            return;
        }
        if (ImGui::MenuItem(TrLabel("content_browser.new_folder").c_str()))
        {
            RequestName(NameAction::AddFolder);
        }
        if (ImGui::MenuItem(TrLabel("content_browser.new_file").c_str()))
        {
            RequestName(NameAction::AddFile);
        }
        ImGui::EndPopup();
    }

    void ContentBrowserPanel::DrawNamePopup()
    {
        const char* titleKey = "content_browser.rename";
        if (m_NameAction == NameAction::AddFolder)
        {
            titleKey = "content_browser.new_folder";
        }
        else if (m_NameAction == NameAction::AddFile)
        {
            titleKey = "content_browser.new_file";
        }
        const std::string label = std::string(Tr(titleKey)) + NamePopupId;
        if (m_NameRequested)
        {
            ImGui::OpenPopup(label.c_str());
            m_NameRequested = false;
        }
        if (!UI::BeginMessagePopup(label.c_str(), UI::Scaled(PopupWidth)))
        {
            return;
        }

        if (ImGui::IsWindowAppearing())
        {
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputText("##Name", &m_Name))
        {
            m_PopupError.clear();
        }
        if (!m_PopupError.empty())
        {
            UI::DrawWrappedText(UI::ErrorTextColor, m_PopupError);
        }
        UI::DrawSeparator();

        if (DrawPopupButtons(m_NameAction == NameAction::Rename ? "content_browser.rename" : "project.new.create"))
        {
            std::string error;
            if (m_NameAction == NameAction::AddFolder)
            {
                error = AddFolder(m_Name);
            }
            else if (m_NameAction == NameAction::AddFile)
            {
                error = AddFile(m_Name);
            }
            else
            {
                error = RenameEntry(m_Renamed, m_Name);
            }
            m_PopupError = std::move(error);
            if (m_PopupError.empty())
            {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }

    void ContentBrowserPanel::DrawDeletePopup()
    {
        const std::string label = TrLabel("content_browser.delete");
        if (m_DeleteRequested)
        {
            ImGui::OpenPopup(label.c_str());
            m_DeleteRequested = false;
        }
        if (!UI::BeginMessagePopup(label.c_str(), UI::Scaled(PopupWidth)))
        {
            return;
        }

        std::error_code error;
        const char* messageKey = std::filesystem::is_directory(m_ToDelete, error) ? "content_browser.delete_folder_confirm" : "content_browser.delete_confirm";
        DrawMessage(Tr(messageKey, {{"name", Quote(m_ToDelete.filename())}}));
        if (!m_PopupError.empty())
        {
            UI::DrawWrappedText(UI::ErrorTextColor, m_PopupError);
        }
        UI::DrawSeparator();

        if (DrawPopupButtons("content_browser.delete"))
        {
            m_PopupError = DeleteEntry(m_ToDelete);
            if (m_PopupError.empty())
            {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }

    void ContentBrowserPanel::DrawTree()
    {
        const ImVec4 accent = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
        std::optional<std::filesystem::path> clicked;
        int openDepth = 0;
        for (const ContentBrowserTreeNode& node : m_Tree)
        {
            while (openDepth > node.Depth)
            {
                ImGui::TreePop();
                --openDepth;
            }
            if (node.Depth > openDepth)
            {
                continue;
            }

            const bool shown = node.Path == m_ShownDirectory;
            if (shown)
            {
                PushShownFolderColors(accent);
            }

            if (m_RevealShownDirectory && node.HasChildren && IsInside(m_ShownDirectory, node.Path))
            {
                ImGui::SetNextItemOpen(true);
            }

            const std::string id = "##" + PathToUtf8(node.Path);
            const bool open = ImGui::TreeNodeEx(id.c_str(), GetNodeFlags(node, shown || node.Path == m_Selected));
            if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
            {
                clicked = node.Path;
            }
            if (shown)
            {
                FinishShownFolder(accent, m_RevealShownDirectory);
            }
            DrawNodeLabel(node);

            if (open && node.HasChildren)
            {
                ++openDepth;
            }
        }
        while (openDepth > 0)
        {
            ImGui::TreePop();
            --openDepth;
        }

        m_RevealShownDirectory = false;
        if (!clicked)
        {
            return;
        }
        if (!OpenDirectory(*clicked) && OpenDirectory(clicked->parent_path()))
        {
            m_Selected = *clicked;
        }
    }
}
