#pragma once

#include <yaml-cpp/yaml.h>

#include <charconv>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace Quasar
{
    std::optional<YAML::Node> ParseYaml(const std::string& text, std::string_view source);

    std::optional<std::string> ReadScalar(const YAML::Node& node);

    std::string FormatNumber(float number);

    template <typename Number>
    std::optional<Number> ReadNumber(const YAML::Node& node)
    {
        const std::optional<std::string> text = ReadScalar(node);
        if (!text)
        {
            return std::nullopt;
        }
        Number number{};
        const char* end = std::to_address(text->end());
        const auto [last, error] = std::from_chars(text->data(), end, number);
        return error == std::errc() && last == end ? std::optional(number) : std::nullopt;
    }
}
