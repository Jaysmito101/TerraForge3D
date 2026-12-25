#include "API/Endpoint.h"

#include "Base/Logging/Logger.h"

#include <algorithm>
#include <exception>

namespace
{
    std::string BuildTitle(std::string name)
    {
        const std::size_t action = name.rfind('.');
        std::replace(name.begin(), name.end(), '.', ' ');
        std::replace(name.begin(), name.end(), '_', ' ');
        if (action != std::string::npos) {
            name.insert(action, ":");
        }
        name.front() = static_cast<char>(name.front() - 'a' + 'A');
        return name;
    }

    std::string BuildSource(const tf3d::api::AboutInfo &about)
    {
        std::string file(about.file);
        std::replace(file.begin(), file.end(), '\\', '/');
        const std::size_t root = file.rfind("/src/");
        if (root != std::string::npos) {
            file.erase(0, root + 1);
        }
        return file + ":" + std::to_string(about.line);
    }
} // namespace

namespace tf3d::api
{

    std::string BuildName(std::string_view typeName)
    {
        constexpr std::string_view root = "tf3d::api::";
        if (typeName.starts_with(root)) {
            typeName.remove_prefix(root.size());
        }

        std::string name;
        for (const char character : typeName) {
            const bool startsPart = name.empty() || name.back() == '.';
            if (character == ':') {
                if (!startsPart) {
                    name.push_back('.');
                }
            } else if (character >= 'A' && character <= 'Z') {
                if (!startsPart) {
                    name.push_back('_');
                }
                name.push_back(static_cast<char>(character - 'A' + 'a'));
            } else {
                name.push_back(character);
            }
        }
        return name;
    }

    static bool RegisterEndpoint(OperationRegistry &operations, const App &app, const Endpoint &endpoint)
    {
        const std::string source = BuildSource(endpoint.about);
        try {
            OperationEntry entry;
            entry.name           = endpoint.name;
            entry.title          = endpoint.about.title.empty() ? BuildTitle(endpoint.name)
                                                                : std::string(endpoint.about.title);
            entry.description    = endpoint.about.text;
            entry.source         = source;
            entry.inputSchema    = endpoint.input(app);
            entry.responseSchema = endpoint.output(app);
            entry.responseType   = endpoint.outputType;
            entry.readOnly       = endpoint.about.readOnly;
            entry.destructive    = endpoint.about.destructive;
            entry.longRunning    = endpoint.about.longRunning;
            entry.invoke         = [app, call = endpoint.call](const Json &request) { return call(app, request); };
            if (operations.Register(std::move(entry))) {
                return true;
            }
            TF3D_LOG_ERROR("Could not register API endpoint '{}' from {}", endpoint.name, source);
        } catch (const std::exception &exception) {
            TF3D_LOG_ERROR("Could not build API endpoint '{}' from {}: {}", endpoint.name, source, exception.what());
        }
        return false;
    }

    bool RegisterEndpoints(OperationRegistry &operations, const App &app, const std::vector<Endpoint> &endpoints)
    {
        bool complete = true;
        for (const Endpoint &endpoint : endpoints) {
            complete = RegisterEndpoint(operations, app, endpoint) && complete;
        }
        return complete;
    }

} // namespace tf3d::api
