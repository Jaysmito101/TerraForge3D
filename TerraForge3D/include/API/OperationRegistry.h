#pragma once

#include "API/ApiResult.h"

#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace tf3d::api
{

    using ApiOperationHandler = std::function<ApiResult(const nlohmann::json &)>;

    struct OperationEntry {
        std::string name;
        std::string title;
        std::string description;
        std::string source;
        std::string path;
        std::string resourcePath;
        nlohmann::json inputSchema;
        nlohmann::json responseSchema;
        std::string responseType;
        bool readOnly    = false;
        bool destructive = false;
        bool longRunning = false;
        ApiOperationHandler invoke;
    };

    class OperationRegistry
    {
    public:
        bool Register(OperationEntry entry);
        std::optional<OperationEntry> Find(const std::string &name) const;
        std::vector<OperationEntry> Snapshot() const;

    private:
        mutable std::mutex mutex;
        std::map<std::string, OperationEntry> entries;
    };

} // namespace tf3d::api
