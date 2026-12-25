#include "API/SchemaValidation.h"

#include <algorithm>
#include <string>
#include <string_view>

namespace tf3d::api
{

    namespace
    {
        using Json = nlohmann::json;

        bool HasType(const Json &value, std::string_view type)
        {
            return (type == "object" && value.is_object()) ||
                   (type == "array" && value.is_array()) ||
                   (type == "string" && value.is_string()) ||
                   (type == "boolean" && value.is_boolean()) ||
                   (type == "integer" && value.is_number_integer()) ||
                   (type == "number" && value.is_number());
        }

        bool IsOutside(double number, const Json &schema, const char *minimum, const char *maximum)
        {
            return (schema.contains(minimum) && number < schema[minimum].get<double>()) ||
                   (schema.contains(maximum) && number > schema[maximum].get<double>());
        }

        void Check(const Json &value, const Json &schema, const std::string &path, Json &errors)
        {
            const auto fail = [&](const std::string &where, const char *message) {
                errors.push_back({{"path", where.empty() ? "$" : where}, {"message", message}});
            };
            const auto child = [&](const std::string &name) { return path.empty() ? name : path + "." + name; };

            if (schema.contains("type") && !HasType(value, schema["type"].get<std::string>())) {
                return fail(path, "The value has the wrong JSON type.");
            }
            if (schema.value("readOnly", false)) {
                return fail(path, "This field is read-only.");
            }
            if (schema.contains("enum") && std::ranges::find(schema["enum"], value) == schema["enum"].end()) {
                fail(path, "The value is not one of the allowed values.");
            }

            if (value.is_number()) {
                const double number = value.get<double>();
                if (IsOutside(number, schema, "minimum", "maximum") ||
                    (schema.contains("exclusiveMinimum") && number <= schema["exclusiveMinimum"].get<double>())) {
                    fail(path, "The number is outside the allowed range.");
                }
            } else if (value.is_string()) {
                const auto length = static_cast<double>(value.get_ref<const std::string &>().size());
                if (IsOutside(length, schema, "minLength", "maxLength")) {
                    fail(path, "The text is too short or too long.");
                }
            } else if (value.is_array()) {
                if (IsOutside(static_cast<double>(value.size()), schema, "minItems", "maxItems")) {
                    fail(path, "The array has too few or too many items.");
                }
                for (std::size_t index = 0; schema.contains("items") && index < value.size(); ++index) {
                    Check(value[index], schema["items"], path + "[" + std::to_string(index) + "]", errors);
                }
            } else if (value.is_object()) {
                for (const auto &name : schema.value("required", Json::array())) {
                    if (!value.contains(name)) {
                        fail(child(name), "This field is required.");
                    }
                }
                const Json properties = schema.value("properties", Json::object());
                const Json additional = schema.value("additionalProperties", Json(true));
                for (const auto &[name, field] : value.items()) {
                    if (properties.contains(name)) {
                        Check(field, properties[name], child(name), errors);
                    } else if (additional.is_object()) {
                        Check(field, additional, child(name), errors);
                    } else if (additional == false) {
                        fail(child(name), "This field is not allowed.");
                    }
                }
            }
        }
    } // namespace

    nlohmann::json CheckSchema(const nlohmann::json &value, const nlohmann::json &schema)
    {
        Json errors = Json::array();
        Check(value, schema, {}, errors);
        return errors;
    }

} // namespace tf3d::api
