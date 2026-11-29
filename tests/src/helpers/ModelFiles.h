#pragma once

#include "helpers/ImageFiles.h"

#include <quasar/io/File.h>
#include <quasar/renderer/Image.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace TestHelpers
{
    inline std::string EncodeBase64(std::span<const std::byte> bytes)
    {
        constexpr std::string_view digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string text;
        for (std::size_t index = 0; index < bytes.size(); index += 3)
        {
            const std::size_t count = std::min<std::size_t>(3, bytes.size() - index);
            std::uint32_t block = 0;
            for (std::size_t offset = 0; offset < 3; ++offset)
            {
                block = (block << 8U) | (offset < count ? std::to_integer<std::uint32_t>(bytes[index + offset]) : 0U);
            }
            for (std::size_t digit = 0; digit < 4; ++digit)
            {
                text += digit <= count ? digits[(block >> (18 - (6 * digit))) & 63U] : '=';
            }
        }
        return text;
    }

    template <typename Value>
    void AppendBytes(std::vector<std::byte>& bytes, std::initializer_list<Value> values)
    {
        for (const Value value : values)
        {
            std::array<std::byte, sizeof(Value)> raw{};
            std::memcpy(raw.data(), &value, sizeof(Value));
            bytes.insert(bytes.end(), raw.begin(), raw.end());
        }
    }

    inline void WriteQuadsGltf(const std::filesystem::path& file)
    {
        std::vector<std::byte> buffer;
        AppendBytes<float>(buffer, {-0.5f, -0.5f, 0.0f, 0.5f, -0.5f, 0.0f, 0.5f, 0.5f, 0.0f, -0.5f, 0.5f, 0.0f});
        AppendBytes<float>(buffer, {0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f});
        AppendBytes<float>(buffer, {0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f});
        AppendBytes<std::uint16_t>(buffer, {0, 1, 2, 0, 2, 3});

        WriteTga(file.parent_path() / "Color.tga", 1, 1, {{255, 255, 255, 255}});
        const std::optional<Quasar::Image> white = Quasar::Image::FromFile(file.parent_path() / "Color.tga");
        REQUIRE(white.has_value());
        REQUIRE(white->WritePng(file.parent_path() / "Color.png"));
        const std::optional<std::vector<std::byte>> png = Quasar::ReadBinaryFile(file.parent_path() / "Color.png");
        REQUIRE(png.has_value());

        const std::string primitive = R"("attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3)";
        const std::string text =
            R"({"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}],
"nodes": [{"name": "Root", "children": [1, 2]}, {"name": "Left", "mesh": 0, "translation": [-1, 0, 0]},
          {"name": "Right", "mesh": 1, "translation": [1, 0, 0], "scale": [2, 2, 2]}],
"meshes": [{"primitives": [{)" +
            primitive + R"(, "material": 0}]}, {"primitives": [{)" + primitive + R"(, "material": 1}]}],
"materials": [{"name": "Red", "pbrMetallicRoughness": {"baseColorFactor": [1, 0, 0, 1], "metallicFactor": 0.25, "roughnessFactor": 0.75,
               "baseColorTexture": {"index": 0}}},
              {"name": "Glow", "emissiveFactor": [0, 1, 0], "normalTexture": {"index": 1}, "alphaMode": "MASK", "alphaCutoff": 0.25,
               "doubleSided": true}],
"textures": [{"source": 0}, {"source": 1}],
"images": [{"uri": "Color.png"}, {"uri": "data:image/png;base64,)" +
            EncodeBase64(*png) + R"("}],
"buffers": [{"byteLength": )" +
            std::to_string(buffer.size()) + R"(, "uri": "data:application/octet-stream;base64,)" + EncodeBase64(buffer) + R"("}],
"bufferViews": [{"buffer": 0, "byteOffset": 0, "byteLength": 48}, {"buffer": 0, "byteOffset": 48, "byteLength": 48},
                {"buffer": 0, "byteOffset": 96, "byteLength": 32}, {"buffer": 0, "byteOffset": 128, "byteLength": 12}],
"accessors": [{"bufferView": 0, "componentType": 5126, "count": 4, "type": "VEC3", "min": [-0.5, -0.5, 0], "max": [0.5, 0.5, 0]},
              {"bufferView": 1, "componentType": 5126, "count": 4, "type": "VEC3"},
              {"bufferView": 2, "componentType": 5126, "count": 4, "type": "VEC2"},
              {"bufferView": 3, "componentType": 5123, "count": 6, "type": "SCALAR"}]})";
        REQUIRE(Quasar::WriteTextFile(file, text));
    }
}
