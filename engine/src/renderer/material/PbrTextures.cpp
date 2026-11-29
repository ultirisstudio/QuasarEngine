#include <quasar/renderer/material/PbrTextures.h>

#include <quasar/log/Log.h>
#include <quasar/renderer/Image.h>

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

        Scope<Texture2D> LoadMap(GraphicsContext& context, const std::filesystem::path& file, TextureSpecification settings, TextureFormat format)
        {
            if (file.empty())
            {
                return nullptr;
            }
            settings.Format = format;
            return Texture2D::Load(context, file, settings);
        }

        std::optional<Image> ReadGrayMap(const std::filesystem::path& file)
        {
            return file.empty() ? std::nullopt : Image::FromFile(file);
        }

        ImageChannel ChannelOf(const std::optional<Image>& image)
        {
            return {.Source = image ? &*image : nullptr};
        }
    }

    PbrTextureFiles PbrTextureFiles::FromFolder(const std::filesystem::path& folder)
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
            if (suffix.empty())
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

    bool PbrTextureFiles::IsEmpty() const
    {
        return Color.empty() && Normal.empty() && MetallicRoughness.empty() && Roughness.empty() && Metalness.empty() && Occlusion.empty() && Emissive.empty();
    }

    PbrTextures PbrTextures::Load(GraphicsContext& context, const PbrTextureFiles& files, const TextureSpecification& settings)
    {
        PbrTextures textures;
        textures.m_Color = LoadMap(context, files.Color, settings, TextureFormat::Srgba8);
        textures.m_Normal = LoadMap(context, files.Normal, settings, TextureFormat::Rgba8);
        textures.m_Emissive = LoadMap(context, files.Emissive, settings, TextureFormat::Srgba8);

        if (!files.MetallicRoughness.empty())
        {
            textures.m_MetallicRoughness = LoadMap(context, files.MetallicRoughness, settings, TextureFormat::Rgba8);
            textures.m_HasRoughness = textures.m_MetallicRoughness != nullptr;
            textures.m_HasMetalness = textures.m_MetallicRoughness != nullptr;
            textures.m_OcclusionInMetallicRoughness = textures.m_MetallicRoughness != nullptr && files.Occlusion == files.MetallicRoughness;
            if (files.Occlusion != files.MetallicRoughness)
            {
                textures.m_Occlusion = LoadMap(context, files.Occlusion, settings, TextureFormat::Rgba8);
            }
            return textures;
        }

        const std::optional<Image> roughness = ReadGrayMap(files.Roughness);
        const std::optional<Image> metalness = ReadGrayMap(files.Metalness);
        if (!roughness && !metalness)
        {
            textures.m_Occlusion = LoadMap(context, files.Occlusion, settings, TextureFormat::Rgba8);
            return textures;
        }

        const std::optional<Image> occlusion = ReadGrayMap(files.Occlusion);
        const std::optional<Image> packed = Image::CombineChannels({ChannelOf(occlusion), ChannelOf(roughness), ChannelOf(metalness), ImageChannel{}});
        if (!packed)
        {
            return textures;
        }
        TextureSpecification specification = settings;
        specification.Width = packed->Width;
        specification.Height = packed->Height;
        specification.Format = TextureFormat::Rgba8;
        textures.m_MetallicRoughness = context.CreateTexture2D(specification, packed->Pixels);
        textures.m_HasRoughness = textures.m_MetallicRoughness != nullptr && roughness.has_value();
        textures.m_HasMetalness = textures.m_MetallicRoughness != nullptr && metalness.has_value();
        textures.m_OcclusionInMetallicRoughness = textures.m_MetallicRoughness != nullptr && occlusion.has_value();
        return textures;
    }

    void PbrTextures::ApplyTo(Material& material) const
    {
        material.SetTexture("Texture", GetColor());
        material.SetTexture("NormalMap", GetNormal());
        material.SetTexture("MetallicRoughnessMap", GetMetallicRoughness());
        material.SetTexture("OcclusionMap", GetOcclusion());
        material.SetTexture("EmissiveMap", GetEmissive());
        if (m_HasRoughness)
        {
            material.SetFloat("Roughness", 1.0f);
        }
        if (m_HasMetalness)
        {
            material.SetFloat("Metallic", 1.0f);
        }
    }
}
