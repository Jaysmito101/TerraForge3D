#include "API/Schema.h"

#include <string>
#include <string_view>
#include <utility>

namespace
{
    using tf3d::api::Json;

    const Json NullSchema = {{"type", "null"}};

    bool IsNullable(const Json &alternatives)
    {
        return alternatives.size() == 2 && alternatives[1] == NullSchema;
    }

    Json Simplify(const Json &node, const Json &definitions, bool isOutput)
    {
        if (node.is_array()) {
            Json items = Json::array();
            for (const auto &item : node) {
                items.push_back(Simplify(item, definitions, isOutput));
            }
            return items;
        }
        if (!node.is_object()) {
            return node;
        }

        Json result = Json::object();
        for (const auto &[key, value] : node.items()) {
            if (key == "$ref") {
                constexpr std::string_view prefix = "#/$defs/";
                const std::string name            = value.get<std::string>().substr(prefix.size());
                if (name != "rfl__Generic") {
                    result.update(Simplify(definitions.at(name), definitions, isOutput));
                }
            } else if (key == "allOf") {
                for (const auto &part : value) {
                    result.update(Simplify(part, definitions, isOutput));
                }
            } else if (key == "anyOf" && !isOutput && IsNullable(value)) {
                result.update(Simplify(value[0], definitions, isOutput));
            } else if (key == "properties") {
                Json properties = Json::object();
                Json names      = Json::array();
                for (const auto &[name, property] : value.items()) {
                    properties[name] = Simplify(property, definitions, isOutput);
                    names.push_back(name);
                }
                result["properties"] = std::move(properties);
                if (isOutput) {
                    result["required"] = std::move(names);
                }
            } else if (key == "required" && isOutput) {
                continue;
            } else if (key != "$defs" && key != "$schema") {
                result[key] = Simplify(value, definitions, isOutput);
            }
        }
        return result;
    }
} // namespace

namespace tf3d::api
{

    Json SimplifyInputSchema(const Json &schema)
    {
        return Simplify(schema, schema.value("$defs", Json::object()), false);
    }

    Json SimplifyOutputSchema(const Json &schema)
    {
        return Simplify(schema, schema.value("$defs", Json::object()), true);
    }

} // namespace tf3d::api
