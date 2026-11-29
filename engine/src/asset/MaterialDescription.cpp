#include <quasar/asset/MaterialDescription.h>

#include <io/YamlFile.h>

#include <quasar/core/UUID.h>
#include <quasar/io/File.h>
#include <quasar/io/Path.h>
#include <quasar/log/Log.h>

#include <cstddef>
#include <type_traits>
#include <vector>

namespace Quasar
{
    namespace
    {
        std::optional<MaterialValue> ReadValue(const YAML::Node& node)
        {
            if (const std::optional<float> number = ReadNumber<float>(node))
            {
                return *number;
            }
            if (!node.IsSequence() || node.size() < 2 || node.size() > 4)
            {
                return std::nullopt;
            }
            std::vector<float> numbers;
            for (const YAML::Node& item : node)
            {
                const std::optional<float> number = ReadNumber<float>(item);
                if (!number)
                {
                    return std::nullopt;
                }
                numbers.push_back(*number);
            }
            switch (numbers.size())
            {
                case 2:
                    return glm::vec2(numbers[0], numbers[1]);
                case 3:
                    return glm::vec3(numbers[0], numbers[1], numbers[2]);
                default:
                    return glm::vec4(numbers[0], numbers[1], numbers[2], numbers[3]);
            }
        }

        void WriteValue(YAML::Emitter& out, const MaterialValue& value)
        {
            std::visit(
                [&out]<typename Value>(const Value& vector)
                {
                    if constexpr (std::is_same_v<Value, float>)
                    {
                        out << FormatNumber(vector);
                    }
                    else
                    {
                        out << YAML::Flow << YAML::BeginSeq;
                        for (glm::length_t index = 0; index < Value::length(); ++index)
                        {
                            out << FormatNumber(vector[index]);
                        }
                        out << YAML::EndSeq;
                    }
                },
                value);
        }
    }

    std::string MaterialDescription::Serialize() const
    {
        YAML::Emitter out;
        out << YAML::BeginMap << YAML::Key << "Pipeline" << YAML::Value << Pipeline;
        out << YAML::Key << "Values" << YAML::Value;
        if (Values.empty())
        {
            out << YAML::Flow;
        }
        out << YAML::BeginMap;
        for (const auto& [name, value] : Values)
        {
            out << YAML::Key << name << YAML::Value;
            WriteValue(out, value);
        }
        out << YAML::EndMap << YAML::Key << "Textures" << YAML::Value;
        if (Textures.empty())
        {
            out << YAML::Flow;
        }
        out << YAML::BeginMap;
        for (const auto& [name, texture] : Textures)
        {
            out << YAML::Key << name << YAML::Value << texture.GetId().ToString();
        }
        out << YAML::EndMap << YAML::EndMap;
        return std::string(out.c_str()) + "\n";
    }

    std::optional<MaterialDescription> MaterialDescription::Parse(const std::string& text, std::string_view source)
    {
        const std::optional<YAML::Node> root = ParseYaml(text, source);
        if (!root)
        {
            return std::nullopt;
        }
        const std::optional<std::string> pipeline = root->IsMap() ? ReadScalar((*root)["Pipeline"]) : std::nullopt;
        if (!pipeline || pipeline->empty())
        {
            QUASAR_ENGINE_ERROR("Cannot read {}: it has no pipeline", source);
            return std::nullopt;
        }

        MaterialDescription description{.Pipeline = *pipeline};
        if (const YAML::Node values = (*root)["Values"]; values.IsDefined() && values.IsMap())
        {
            for (const auto& entry : values)
            {
                const std::string name = entry.first.Scalar();
                if (const std::optional<MaterialValue> value = ReadValue(entry.second))
                {
                    description.Values.emplace(name, *value);
                }
                else
                {
                    QUASAR_ENGINE_WARN("The value '{}' of {} is left out: it is not a number or a list of 2 to 4 numbers", name, source);
                }
            }
        }
        if (const YAML::Node textures = (*root)["Textures"]; textures.IsDefined() && textures.IsMap())
        {
            for (const auto& entry : textures)
            {
                const std::string name = entry.first.Scalar();
                const std::optional<std::string> id = ReadScalar(entry.second);
                if (const std::optional<UUID> uuid = id ? UUID::FromString(*id) : std::nullopt)
                {
                    description.Textures.emplace(name, AssetHandle<Texture2D>(*uuid));
                }
                else
                {
                    QUASAR_ENGINE_WARN("The texture '{}' of {} is left out: it is not the UUID of an asset", name, source);
                }
            }
        }
        return description;
    }

    bool MaterialDescription::Save(const std::filesystem::path& file) const
    {
        return WriteTextFile(file, Serialize());
    }

    std::optional<MaterialDescription> MaterialDescription::Load(const std::filesystem::path& file)
    {
        const std::optional<std::string> text = ReadTextFile(file);
        if (!text)
        {
            return std::nullopt;
        }
        return Parse(*text, "'" + PathToUtf8(file) + "'");
    }
}
