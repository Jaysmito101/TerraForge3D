#include "API/Result.h"

#include "API/SchemaValidation.h"

namespace tf3d::api
{

    std::optional<ApiFailure> CheckSettings(const Json &settings, const Json &schema, std::string message)
    {
        Json errors = Json::array();
        if (!ValidateSchema(settings, schema, errors)) {
            return Rejected(std::move(message), {{"errors", std::move(errors)}});
        }
        std::string error;
        if (!ValidateWritable(settings, schema, error)) {
            return Rejected(std::move(error));
        }
        return std::nullopt;
    }

    Result<Json> ApplySettings(const Json &changes,
                               const std::function<exporters::SerializerNode()> &save,
                               const std::function<bool(const exporters::SerializerNode &)> &load)
    {
        const auto settings = save();
        settings->Merge(*exporters::CreateSerializerNodeFromJson(changes));
        if (!load(settings)) {
            return Rejected("The requested settings were rejected.");
        }
        return save()->ToJson();
    }

} // namespace tf3d::api
