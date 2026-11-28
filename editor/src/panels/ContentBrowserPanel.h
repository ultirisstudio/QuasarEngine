#pragma once

#include <EditorPanel.h>

#include <quasar/time/Timestep.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace Quasar::Editor
{
    struct EditorContext;

    struct ContentBrowserEntry
    {
        std::filesystem::path Path;
        bool IsDirectory = false;
    };

    struct ContentBrowserTreeNode
    {
        std::filesystem::path Path;
        int Depth = 0;
        bool IsDirectory = false;
        bool HasChildren = false;
    };

    class ContentBrowserPanel final : public EditorPanel
    {
    public:
        explicit ContentBrowserPanel(EditorContext& context);

        void OnUpdate(Timestep timestep) override;

        bool OpenDirectory(const std::filesystem::path& directory);

        void Refresh();

        std::string AddFolder(std::string_view name);
        std::string AddFile(std::string_view name);
        std::string RenameEntry(const std::filesystem::path& entry, std::string_view name);

        std::string DeleteEntry(const std::filesystem::path& entry);

        const std::filesystem::path& GetShownDirectory() const { return m_ShownDirectory; }

        const std::vector<ContentBrowserEntry>& GetEntries() const { return m_Entries; }

        const std::filesystem::path& GetSelected() const { return m_Selected; }

        const std::vector<ContentBrowserTreeNode>& GetTree() const { return m_Tree; }

    protected:
        void OnImGuiRender() override;

    private:
        enum class NameAction : std::uint8_t
        {
            None,
            AddFolder,
            AddFile,
            Rename
        };

        void FollowProject();
        void ReadShownDirectory();
        bool IsEntry(const std::filesystem::path& path) const;
        std::string CheckNewName(std::string_view name, const std::filesystem::path& target) const;

        void RequestName(NameAction action, std::filesystem::path renamed = {});
        void RequestDelete(const std::filesystem::path& entry);
        void HandleShortcuts();

        void DrawToolbar();
        void DrawEntries();
        void DrawEntriesMenu();
        void DrawTree();
        void DrawNamePopup();
        void DrawDeletePopup();

        std::filesystem::path m_ProjectDirectory;
        std::filesystem::path m_AssetsDirectory;
        std::filesystem::path m_ShownDirectory;
        std::vector<ContentBrowserEntry> m_Entries;
        std::filesystem::path m_Selected;
        std::vector<ContentBrowserTreeNode> m_Tree;
        bool m_RevealShownDirectory = false;
        bool m_WasFocused = false;

        NameAction m_NameAction = NameAction::None;
        bool m_NameRequested = false;
        std::string m_Name;
        std::filesystem::path m_Renamed;
        std::filesystem::path m_ToDelete;
        bool m_DeleteRequested = false;
        std::string m_PopupError;
    };
}
