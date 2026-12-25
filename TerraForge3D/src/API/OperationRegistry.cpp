#include "API/OperationRegistry.h"

#include <algorithm>
#include <string_view>
#include <utility>

namespace
{
    std::string ResourceGroupPath(std::string_view resourcePath)
    {
        const std::size_t separator = resourcePath.rfind('/');
        return separator == std::string_view::npos ? std::string{} : std::string(resourcePath.substr(0, separator));
    }
} // namespace

namespace tf3d::api
{

    bool OperationRegistry::Register(OperationEntry entry)
    {
        if (entry.name.empty() || !entry.invoke) {
            return false;
        }

        entry.path         = "/api/v1/" + entry.name;
        entry.resourcePath = entry.name;
        std::replace(entry.resourcePath.begin(), entry.resourcePath.end(), '.', '/');
        std::replace(entry.resourcePath.begin(), entry.resourcePath.end(), '_', '-');

        std::lock_guard<std::mutex> lock(mutex);
        const std::string group = ResourceGroupPath(entry.resourcePath);
        for (const auto &[name, registered] : entries) {
            if (registered.resourcePath == entry.resourcePath || registered.resourcePath == group ||
                ResourceGroupPath(registered.resourcePath) == entry.resourcePath) {
                return false;
            }
        }

        std::string name = entry.name;
        return entries.emplace(std::move(name), std::move(entry)).second;
    }

    std::optional<OperationEntry> OperationRegistry::Find(const std::string &name) const
    {
        std::lock_guard<std::mutex> lock(mutex);
        const auto found = entries.find(name);
        if (found == entries.end()) {
            return std::nullopt;
        }
        return found->second;
    }

    std::vector<OperationEntry> OperationRegistry::Snapshot() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        std::vector<OperationEntry> snapshot;
        snapshot.reserve(entries.size());
        for (const auto &[name, entry] : entries) {
            snapshot.push_back(entry);
        }
        return snapshot;
    }

} // namespace tf3d::api
