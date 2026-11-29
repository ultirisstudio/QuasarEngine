#include <quasar/renderer/material/PbrTextureFiles.h>

#include <quasar/log/Log.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace Quasar
{
    namespace
    {
        struct MapSuffix
        {
            std::string_view Suffix;
            std::filesystem::path PbrTextureFiles::*Map = nullptr;
        };

        constexpr std::array<MapSuffix, 16> MapSuffixes{{
            {.Suffix = "_orm", .Map = &PbrTextureFiles::MetallicRoughness},
            {.Suffix = "_orm", .Map = &PbrTextureFiles::Occlusion},
            {.Suffix = "_ambientocclusion", .Map = &PbrTextureFiles::Occlusion},
            {.Suffix = "_occlusion", .Map = &PbrTextureFiles::Occlusion},
            {.Suffix = "_ao", .Map = &PbrTextureFiles::Occlusion},
            {.Suffix = "_roughness", .Map = &PbrTextureFiles::Roughness},
            {.Suffix = "_metalness", .Map = &PbrTextureFiles::Metalness},
            {.Suffix = "_metallic", .Map = &PbrTextureFiles::Metalness},
            {.Suffix = "_normalgl", .Map = &PbrTextureFiles::Normal},
            {.Suffix = "_normal", .Map = &PbrTextureFiles::Normal},
            {.Suffix = "_basecolor", .Map = &PbrTextureFiles::Color},
            {.Suffix = "_color", .Map = &PbrTextureFiles::Color},
            {.Suffix = "_albedo", .Map = &PbrTextureFiles::Color},
            {.Suffix = "_diffuse", .Map = &PbrTextureFiles::Color},
            {.Suffix = "_emission", .Map = &PbrTextureFiles::Emissive},
            {.Suffix = "_emissive", .Map = &PbrTextureFiles::Emissive},
        }};

        constexpr std::array<std::string_view, 5> ImageExtensions{".png", ".jpg", ".jpeg", ".bmp", ".tga"};

        std::string ToLower(std::string text)
        {
            std::ranges::transform(text, text.begin(), [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
            return text;
        }

        std::string_view FindSuffix(std::string_view name)
        {
            for (const MapSuffix& map : MapSuffixes)
            {
                if (name.ends_with(map.Suffix))
                {
                    return map.Suffix;
                }
            }
            return {};
        }

        std::optional<std::vector<std::filesystem::path>> ListFiles(const std::filesystem::path& folder)
        {
            std::vector<std::filesystem::path> files;
            std::error_code error;
            for (auto entry = std::filesystem::directory_iterator(folder, error); !error && entry != std::filesystem::directory_iterator();
                 entry.increment(error))
            {
                if (entry->is_regular_file(error))
                {
                    files.push_back(entry->path());
                }
            }
            if (error)
            {
                QUASAR_ENGINE_ERROR("Cannot read the maps of the material folder '{}': {}", folder.generic_string(), error.message());
                return std::nullopt;
            }
            std::ranges::sort(files);
            return files;
        }

        PbrTextureFiles FindMaps(const std::filesystem::path& folder, std::optional<std::string_view> prefix)
        {
            const std::optional<std::vector<std::filesystem::path>> files = ListFiles(folder);
            if (!files)
            {
                return {};
            }

            PbrTextureFiles found;
            for (const std::filesystem::path& file : *files)
            {
                if (std::ranges::find(ImageExtensions, ToLower(file.extension().string())) == ImageExtensions.end())
                {
                    continue;
                }
                const std::string name = ToLower(file.stem().string());
                const std::string_view suffix = FindSuffix(name);
                if (suffix.empty() || (prefix && std::string_view(name).substr(0, name.size() - suffix.size()) != *prefix))
                {
                    continue;
                }
                for (const MapSuffix& map : MapSuffixes)
                {
                    if (map.Suffix == suffix && (found.*map.Map).empty())
                    {
                        found.*map.Map = file;
                    }
                }
            }
            return found;
        }
    }

    PbrTextureFiles PbrTextureFiles::FromFolder(const std::filesystem::path& folder)
    {
        return FindMaps(folder, std::nullopt);
    }

    PbrTextureFiles PbrTextureFiles::FromColorFile(const std::filesystem::path& color)
    {
        const std::string name = ToLower(color.stem().string());
        const std::string_view suffix = FindSuffix(name);
        const auto isColor = [suffix](const MapSuffix& map) { return map.Suffix == suffix && map.Map == &PbrTextureFiles::Color; };
        if (suffix.empty() || std::ranges::none_of(MapSuffixes, isColor))
        {
            return {};
        }
        PbrTextureFiles found = FindMaps(color.parent_path(), std::string_view(name).substr(0, name.size() - suffix.size()));
        found.Color = color;
        return found;
    }

    bool PbrTextureFiles::IsEmpty() const
    {
        return Color.empty() && Normal.empty() && MetallicRoughness.empty() && Roughness.empty() && Metalness.empty() && Occlusion.empty() && Emissive.empty();
    }
}
