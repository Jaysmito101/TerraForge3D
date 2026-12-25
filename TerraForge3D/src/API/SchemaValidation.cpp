#include "API/SchemaValidation.h"

#include "Base/Logging/Logger.h"

#include <algorithm>
#include <regex>
#include <string>
#include <string_view>
#include <utility>

namespace tf3d::api
{

    namespace
    {
        std::string ChildPath(std::string_view path, std::string_view child)
        {
            if (path.empty()) {
                return std::string(child);
            }
            return std::string(path) + "." + std::string(child);
        }

        bool ValidateWritableNode(const nlohmann::json &value,
                                  const nlohmann::json &schema,
                                  std::string_view path,
                                  std::string &error)
        {
            if (!schema.is_object()) {
                TF3D_LOG_ERROR("API writable validation schema must contain JSON objects");
                error = "The writable validation schema is invalid.";
                return false;
            }

            const auto readOnly = schema.find("readOnly");
            if (readOnly != schema.end()) {
                if (!readOnly->is_boolean()) {
                    TF3D_LOG_ERROR("API writable validation schema field 'readOnly' must be a boolean");
                    error = "The writable validation schema is invalid.";
                    return false;
                }

                if (readOnly->get<bool>()) {
                    const std::string field = path.empty() ? "value" : std::string(path);
                    TF3D_LOG_WARN("API update rejected read-only field '{}'", field);
                    error = "Field '" + field + "' is read-only.";
                    return false;
                }
            }

            const auto properties = schema.find("properties");
            if (properties != schema.end()) {
                if (!properties->is_object()) {
                    TF3D_LOG_ERROR("API writable validation schema field 'properties' must be an object");
                    error = "The writable validation schema is invalid.";
                    return false;
                }

                if (value.is_object()) {
                    for (const auto &[key, childValue] : value.items()) {
                        const auto childSchema = properties->find(key);
                        if (childSchema == properties->end()) {
                            continue;
                        }

                        if (!ValidateWritableNode(
                                childValue, *childSchema, ChildPath(path, key), error)) {
                            return false;
                        }
                    }
                }
            }

            const auto items = schema.find("items");
            if (items != schema.end()) {
                if (!items->is_object()) {
                    TF3D_LOG_ERROR("API writable validation schema field 'items' must be an object");
                    error = "The writable validation schema is invalid.";
                    return false;
                }

                if (value.is_array()) {
                    for (const auto &item : value) {
                        if (!ValidateWritableNode(item, *items, path, error)) {
                            return false;
                        }
                    }
                }
            }

            return true;
        }

        bool MatchesType(const nlohmann::json &value, std::string_view type)
        {
            if (type == "object") {
                return value.is_object();
            }
            if (type == "array") {
                return value.is_array();
            }
            if (type == "string") {
                return value.is_string();
            }
            if (type == "boolean") {
                return value.is_boolean();
            }
            if (type == "integer") {
                return value.is_number_integer() || value.is_number_unsigned();
            }
            if (type == "number") {
                return value.is_number();
            }
            if (type == "null") {
                return value.is_null();
            }
            return false;
        }

        void AddValidationError(
            nlohmann::json &errors,
            std::string_view path,
            std::string message)
        {
            errors.push_back({{"path", path.empty() ? "$" : std::string(path)},
                              {"message", std::move(message)}});
        }

        bool ValidateSchemaNode(
            const nlohmann::json &value,
            const nlohmann::json &schema,
            std::string_view path,
            nlohmann::json &errors)
        {
            const std::size_t initialErrorCount = errors.size();
            if (!schema.is_object()) {
                AddValidationError(errors, path, "The operation schema is invalid.");
                return false;
            }

            if (const auto type = schema.find("type"); type != schema.end()) {
                bool matches = false;
                if (type->is_string()) {
                    matches = MatchesType(value, type->get<std::string>());
                } else if (type->is_array()) {
                    for (const auto &candidate : *type) {
                        if (candidate.is_string() && MatchesType(value, candidate.get<std::string>())) {
                            matches = true;
                            break;
                        }
                    }
                }
                if (!matches) {
                    AddValidationError(errors, path, "The value has the wrong JSON type.");
                    return false;
                }
            }

            if (const auto enumValues = schema.find("enum"); enumValues != schema.end()) {
                if (!enumValues->is_array() ||
                    std::find(enumValues->begin(), enumValues->end(), value) == enumValues->end()) {
                    AddValidationError(errors, path, "The value is not one of the allowed values.");
                }
            }
            if (const auto constant = schema.find("const"); constant != schema.end() && value != *constant) {
                AddValidationError(errors, path, "The value does not match the required constant.");
            }

            if (value.is_object()) {
                if (const auto required = schema.find("required"); required != schema.end()) {
                    if (!required->is_array()) {
                        AddValidationError(errors, path, "The operation schema has an invalid required list.");
                    } else {
                        for (const auto &name : *required) {
                            if (!name.is_string()) {
                                AddValidationError(errors, path, "The operation schema has an invalid required field.");
                                continue;
                            }
                            const std::string field = name.get<std::string>();
                            if (!value.contains(field)) {
                                AddValidationError(errors, ChildPath(path, field), "This field is required.");
                            }
                        }
                    }
                }

                const auto properties = schema.find("properties");
                const auto additional = schema.find("additionalProperties");
                for (const auto &[field, fieldValue] : value.items()) {
                    bool foundProperty = false;
                    if (properties != schema.end() && properties->is_object()) {
                        const auto fieldSchema = properties->find(field);
                        if (fieldSchema != properties->end()) {
                            ValidateSchemaNode(fieldValue, *fieldSchema, ChildPath(path, field), errors);
                            foundProperty = true;
                        }
                    }
                    if (!foundProperty && additional != schema.end()) {
                        if (additional->is_boolean() && !additional->get<bool>()) {
                            AddValidationError(errors, ChildPath(path, field), "This field is not allowed.");
                        } else if (additional->is_object()) {
                            ValidateSchemaNode(fieldValue, *additional, ChildPath(path, field), errors);
                        }
                    }
                }
            }

            if (value.is_array()) {
                if (const auto items = schema.find("items"); items != schema.end()) {
                    if (!items->is_object()) {
                        AddValidationError(errors, path, "The operation schema has invalid array items.");
                    } else {
                        for (std::size_t index = 0; index < value.size(); ++index) {
                            ValidateSchemaNode(value[index], *items,
                                               std::string(path) + "[" + std::to_string(index) + "]", errors);
                        }
                    }
                }
                if (const auto minimum = schema.find("minItems"); minimum != schema.end() &&
                                                                  minimum->is_number_integer() && minimum->get<std::int64_t>() >= 0 &&
                                                                  value.size() < minimum->get<std::size_t>()) {
                    AddValidationError(errors, path, "The array contains too few items.");
                }
                if (const auto maximum = schema.find("maxItems"); maximum != schema.end() &&
                                                                  maximum->is_number_integer() && maximum->get<std::int64_t>() >= 0 &&
                                                                  value.size() > maximum->get<std::size_t>()) {
                    AddValidationError(errors, path, "The array contains too many items.");
                }
            }

            if (value.is_string()) {
                const std::size_t length = value.get_ref<const std::string &>().size();
                if (const auto minimum = schema.find("minLength"); minimum != schema.end() &&
                                                                   minimum->is_number_integer() && minimum->get<std::int64_t>() >= 0 &&
                                                                   length < minimum->get<std::size_t>()) {
                    AddValidationError(errors, path, "The string is shorter than allowed.");
                }
                if (const auto maximum = schema.find("maxLength"); maximum != schema.end() &&
                                                                   maximum->is_number_integer() && maximum->get<std::int64_t>() >= 0 &&
                                                                   length > maximum->get<std::size_t>()) {
                    AddValidationError(errors, path, "The string is longer than allowed.");
                }
                if (const auto pattern = schema.find("pattern"); pattern != schema.end() && pattern->is_string()) {
                    try {
                        if (!std::regex_search(value.get_ref<const std::string &>(), std::regex(pattern->get<std::string>()))) {
                            AddValidationError(errors, path, "The string does not match the required pattern.");
                        }
                    } catch (const std::regex_error &) {
                        AddValidationError(errors, path, "The operation schema has an invalid pattern.");
                    }
                }
            }

            if (value.is_number()) {
                const double number = value.get<double>();
                for (const auto &[keyword, message] : {
                         std::pair<std::string_view, std::string_view>{"minimum", "The number is below the allowed minimum."},
                         {"maximum", "The number is above the allowed maximum."},
                         {"exclusiveMinimum", "The number is below the allowed minimum."},
                         {"exclusiveMaximum", "The number is above the allowed maximum."}}) {
                    const auto bound = schema.find(keyword);
                    if (bound == schema.end() || !bound->is_number()) {
                        continue;
                    }
                    const double limit = bound->get<double>();
                    if ((keyword == "minimum" && number < limit) ||
                        (keyword == "maximum" && number > limit) ||
                        (keyword == "exclusiveMinimum" && number <= limit) ||
                        (keyword == "exclusiveMaximum" && number >= limit)) {
                        AddValidationError(errors, path, std::string(message));
                    }
                }
            }

            if (const auto allOf = schema.find("allOf"); allOf != schema.end() && allOf->is_array()) {
                for (const auto &child : *allOf) {
                    ValidateSchemaNode(value, child, path, errors);
                }
            }
            for (const auto &[keyword, requireExactlyOne] : {
                     std::pair<std::string_view, bool>{"anyOf", false}, {"oneOf", true}}) {
                const auto alternatives = schema.find(keyword);
                if (alternatives == schema.end() || !alternatives->is_array()) {
                    continue;
                }
                std::size_t matches = 0;
                for (const auto &alternative : *alternatives) {
                    nlohmann::json alternativeErrors = nlohmann::json::array();
                    if (ValidateSchemaNode(value, alternative, path, alternativeErrors)) {
                        ++matches;
                    }
                }
                if (matches == 0 || (requireExactlyOne && matches != 1)) {
                    AddValidationError(errors, path, "The value does not match the required schema alternatives.");
                }
            }

            return errors.size() == initialErrorCount;
        }
    } // namespace

    bool ValidateSchema(const nlohmann::json &value, const nlohmann::json &schema, nlohmann::json &errors)
    {
        errors = nlohmann::json::array();
        return ValidateSchemaNode(value, schema, {}, errors);
    }

    bool ValidateWritable(const nlohmann::json &value, const nlohmann::json &schema, std::string &error)
    {
        error.clear();
        return ValidateWritableNode(value, schema, {}, error);
    }

} // namespace tf3d::api
