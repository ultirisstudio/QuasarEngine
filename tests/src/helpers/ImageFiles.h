#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace TestHelpers
{
    using Rgba = std::array<std::uint8_t, 4>;

    inline void WriteTga(const std::filesystem::path& file, std::uint16_t width, std::uint16_t height, const std::vector<Rgba>& pixels)
    {
        constexpr char trueColor = 2;
        constexpr char bitsPerPixel = 32;
        constexpr char topLeftWithAlpha = 0x28;
        std::string bytes{0, 0, trueColor, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        for (const std::uint16_t size : {width, height})
        {
            bytes.push_back(static_cast<char>(size & 0xFFU));
            bytes.push_back(static_cast<char>(size >> 8U));
        }
        bytes.push_back(bitsPerPixel);
        bytes.push_back(topLeftWithAlpha);
        for (const Rgba& pixel : pixels)
        {
            for (const std::uint8_t channel : {pixel[2], pixel[1], pixel[0], pixel[3]})
            {
                bytes.push_back(static_cast<char>(channel));
            }
        }
        std::ofstream(file, std::ios::binary) << bytes;
    }

    inline void WriteGrayTga(const std::filesystem::path& file, std::uint8_t value, std::uint16_t size = 1)
    {
        WriteTga(file, size, size, std::vector<Rgba>(std::size_t{size} * size, Rgba{value, value, value, 255}));
    }
}
