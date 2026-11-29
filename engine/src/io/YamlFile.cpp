#include <io/YamlFile.h>

#include <quasar/log/Log.h>

namespace Quasar
{
    std::optional<YAML::Node> ParseYaml(const std::string& text, std::string_view source)
    {
        try
        {
            return YAML::Load(text);
        }
        catch (const YAML::Exception& exception)
        {
            QUASAR_ENGINE_ERROR("Cannot read {}: it is not valid YAML: {}", source, exception.msg);
            return std::nullopt;
        }
    }

    std::optional<std::string> ReadScalar(const YAML::Node& node)
    {
        return node.IsDefined() && node.IsScalar() ? std::optional(node.Scalar()) : std::nullopt;
    }
}
