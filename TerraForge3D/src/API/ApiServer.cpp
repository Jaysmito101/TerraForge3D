#include "API/ApiServer.h"

#include <httplib.h>

#include "API/Docs.h"
#include "API/Endpoints/BaseNoise.h"
#include "API/Endpoints/BaseShape.h"
#include "API/Endpoints/BaseShapeAlgorithms.h"
#include "API/Endpoints/Biomes.h"
#include "API/Endpoints/CustomBaseShape.h"
#include "API/Endpoints/FilterCatalog.h"
#include "API/Endpoints/Filters.h"
#include "API/Endpoints/Generation.h"
#include "API/Endpoints/GenerationSettings.h"
#include "API/Endpoints/Masks.h"
#include "API/Endpoints/Mixer.h"
#include "API/Endpoints/Scene.h"
#include "API/Endpoints/Status.h"
#include "API/Endpoints/Viewports.h"
#include "Base/Logging/Logger.h"
#include "Data/ApplicationState.h"
#include "Utils/Utils.h"

#include <fmt/chrono.h>
#include <spdlog/sinks/basic_file_sink.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <sstream>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace tf3d::api
{

    namespace
    {
        int ReadApiPort()
        {
            constexpr int defaultPort  = 9823;
            const char *configuredPort = std::getenv("TF3D_API_PORT");
            if (configuredPort == nullptr || configuredPort[0] == '\0') {
                return defaultPort;
            }

            char *end             = nullptr;
            const long parsedPort = std::strtol(configuredPort, &end, 10);
            if (end == configuredPort || *end != '\0' || parsedPort < 1 || parsedPort > 65535) {
                TF3D_LOG_WARN("Ignoring invalid TF3D_API_PORT='{}'; using {}", configuredPort, defaultPort);
                return defaultPort;
            }
            return static_cast<int>(parsedPort);
        }

        std::string EscapeRegexLiteral(std::string_view value)
        {
            constexpr std::string_view RegexCharacters = R"(\.^$|()[]{}*+?)";
            std::string escaped;
            escaped.reserve(value.size());
            for (const char character : value) {
                if (RegexCharacters.find(character) != std::string_view::npos) {
                    escaped.push_back('\\');
                }
                escaped.push_back(character);
            }
            return escaped;
        }

        std::string StaticRoutePattern(std::string_view path)
        {
            return "^" + EscapeRegexLiteral(path) + "$";
        }

        std::filesystem::path ApiDataDirectory()
        {
            return std::filesystem::path(GetExecutableDir()) / "Data" / "Api";
        }

        std::optional<std::string> ReadTextFile(const std::filesystem::path &path)
        {
            std::ifstream file(path, std::ios::binary);
            if (!file.is_open()) {
                return std::nullopt;
            }

            std::ostringstream content;
            content << file.rdbuf();
            if (file.bad()) {
                return std::nullopt;
            }
            return content.str();
        }

        bool HasJsonContentType(const httplib::Request &request)
        {
            std::string contentType      = request.get_header_value("Content-Type");
            const std::size_t parameters = contentType.find(';');
            if (parameters != std::string::npos) {
                contentType.resize(parameters);
            }
            std::transform(contentType.begin(), contentType.end(), contentType.begin(), [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            });

            const std::size_t first = contentType.find_first_not_of(" \t\r\n");
            if (first == std::string::npos) {
                return false;
            }
            const std::size_t last = contentType.find_last_not_of(" \t\r\n");
            return contentType.substr(first, last - first + 1) == "application/json";
        }

        std::shared_ptr<spdlog::logger> OpenRequestLogger(const std::string &logsDirectory)
        {
            try {
                const auto name = fmt::format("{:%Y-%m-%d_%H-%M-%S}.log", fmt::localtime(std::time(nullptr)));
                const auto path = (std::filesystem::path(logsDirectory).parent_path() / "ApiCalls" / name).string();
                auto logger     = std::make_shared<spdlog::logger>(
                    "api", std::make_shared<spdlog::sinks::basic_file_sink_mt>(path));
                logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] %v");
                logger->flush_on(spdlog::level::info);
                TF3D_LOG_INFO("API request log: {}", path);
                return logger;
            } catch (const std::exception &exception) {
                TF3D_LOG_ERROR("Could not open the API request log: {}", exception.what());
                return nullptr;
            }
        }

        struct ActiveRequestScope {
            explicit ActiveRequestScope(std::atomic<std::uint64_t> &requestCount)
                : count(requestCount)
            {
                count.fetch_add(1, std::memory_order_relaxed);
            }

            ~ActiveRequestScope()
            {
                count.fetch_sub(1, std::memory_order_relaxed);
            }

            std::atomic<std::uint64_t> &count;
        };

    } // namespace

    ApiServer::ApiServer(tf3d::data::ApplicationState *applicationState, std::string logsDirectory)
        : applicationState(applicationState),
          logsDirectory(std::move(logsDirectory)),
          port(ReadApiPort()),
          generationRequests(std::make_unique<generation::RequestHistory>())
    {
        endpoint = "http://" + host + ":" + std::to_string(port) + std::string(ApiPrefix);
        RegisterOperations();
        openApiDocument = BuildOpenApiDocument(operations.Snapshot());
    }

    ApiServer::~ApiServer()
    {
        Stop();
    }

    void ApiServer::RegisterOperations()
    {
        if (applicationState == nullptr || applicationState->generationManager == nullptr ||
            applicationState->rendererManager == nullptr) {
            TF3D_LOG_ERROR("The API needs the generation and renderer managers to be created first");
            return;
        }

        const App app{*applicationState->generationManager,
                      *applicationState->rendererManager,
                      applicationState->viewportManagers,
                      *generationRequests};

        operationRegistryComplete = true;
        for (const auto &endpoints : {GetStatusEndpoints(),
                                      biomes::GetEndpoints(),
                                      biomes::base_shape::GetEndpoints(),
                                      biomes::base_noise::GetEndpoints(),
                                      biomes::custom_base_shape::GetEndpoints(),
                                      biomes::filters::GetEndpoints(),
                                      biomes::masks::GetEndpoints(),
                                      base_shape_algorithms::GetEndpoints(),
                                      filter_catalog::GetEndpoints(),
                                      mixer::GetEndpoints(),
                                      generation::GetEndpoints(),
                                      generation::settings::GetEndpoints(),
                                      scene::GetEndpoints(),
                                      viewports::GetEndpoints()}) {
            operationRegistryComplete = RegisterEndpoints(operations, app, endpoints) && operationRegistryComplete;
        }
        TF3D_LOG_INFO("Registered {} API operations", operations.Snapshot().size());
    }

    void ApiServer::OnRequest(std::function<void(const ApiRequest &)> callback)
    {
        onRequest = std::move(callback);
    }

    bool ApiServer::Start()
    {
        if (!operationRegistryComplete) {
            TF3D_LOG_ERROR("API server will not start with an incomplete operation registry");
            return false;
        }

        if (server && server->is_running()) {
            return true;
        }

        startFailed.store(false, std::memory_order_release);
        server = std::make_unique<httplib::Server>();
        server->set_payload_max_length(2 * 1024 * 1024);
        server->set_read_timeout(5, 0);
        server->set_write_timeout(10, 0);
        RegisterRoutes();

        try {
            const auto apiDataDirectory = ApiDataDirectory();
            std::filesystem::create_directories(apiDataDirectory);
            std::ofstream specFile(apiDataDirectory / "openapi.json", std::ios::out | std::ios::trunc);
            if (specFile.is_open()) {
                specFile << openApiDocument.dump(2) << '\n';
            }
        } catch (const std::exception &exception) {
            TF3D_LOG_WARN("Could not write the generated OpenAPI document: {}", exception.what());
        }

        if (!server->bind_to_port(host, port)) {
            TF3D_LOG_ERROR("Could not bind the API server to http://{}:{}", host, port);
            server.reset();
            return false;
        }

        requestLogger = OpenRequestLogger(logsDirectory);
        serverThread  = std::thread([this]() {
            try {
                if (!server->listen_after_bind() && !requestQueue.IsShutdown()) {
                    startFailed.store(true, std::memory_order_release);
                    TF3D_LOG_ERROR("The API server stopped unexpectedly");
                }
            } catch (const std::exception &exception) {
                startFailed.store(true, std::memory_order_release);
                TF3D_LOG_ERROR("The API server failed: {}", exception.what());
            } catch (...) {
                startFailed.store(true, std::memory_order_release);
                TF3D_LOG_ERROR("The API server failed with an unknown error");
            }
        });

        for (int attempt = 0; attempt < 100; ++attempt) {
            if (server->is_running()) {
                TF3D_LOG_INFO("API server listening on {}", endpoint);
                return true;
            }
            if (startFailed.load(std::memory_order_acquire)) {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }

        TF3D_LOG_ERROR("The API server did not start listening on {}", endpoint);
        Stop();
        return false;
    }

    void ApiServer::RegisterRoutes()
    {
        const auto handle = [this](auto reply) {
            return [this, reply](const httplib::Request &request, httplib::Response &response) {
                ActiveRequestScope active(activeRequests);
                reply(request, response);
                ReportRequest(request, response);
            };
        };
        const auto get = [&](const std::string &path, std::string contentType, std::function<std::string()> build) {
            server->Get(StaticRoutePattern(path),
                        handle([contentType, build](const httplib::Request &, httplib::Response &response) {
                            response.set_content(build(), contentType);
                        }));
        };
        const auto getFile = [&](const std::string &path,
                                 std::filesystem::path file,
                                 std::string contentType,
                                 std::string missing) {
            server->Get(StaticRoutePattern(path),
                        handle([file, contentType, missing](const httplib::Request &, httplib::Response &response) {
                            const auto content = ReadTextFile(file);
                            if (!content) {
                                response.status = 404;
                                response.set_content(missing, "text/plain");
                                return;
                            }
                            response.set_content(*content, contentType);
                        }));
        };

        const auto data       = ApiDataDirectory();
        const auto playground = data / "Playground";
        getFile("/api/skill.md", data / "SKILL.md", "text/markdown; charset=utf-8", "The API skill guide is unavailable.");
        for (const char *path : {"/api/docs", "/api/docs/"}) {
            getFile(path, playground / "index.html", "text/html; charset=utf-8", "API playground assets are unavailable.");
        }
        for (const char *path : {"/api/docs/logo.png", "/favicon.ico"}) {
            getFile(path, playground / "logo.png", "image/png", "API playground logo is unavailable.");
        }

        const std::string prefix(ApiPrefix);
        get(prefix + "/openapi.json", "application/json", [this] { return openApiDocument.dump(2); });
        get(prefix + "/operations", "application/json", [this] {
            return BuildOperationsDocument(operations.Snapshot(), {}).dump(2);
        });
        get(prefix + "/skills", "application/json", [this] {
            return BuildSkillsDocument(operations.Snapshot(), {}).dump(2);
        });

        const std::vector<OperationEntry> entries = operations.Snapshot();
        for (const std::string &group : GroupPaths(entries)) {
            get(prefix + "/operations/" + group, "application/json", [this, group] {
                return BuildOperationsDocument(operations.Snapshot(), group).dump(2);
            });
            get(prefix + "/skills/" + group, "application/json", [this, group] {
                return BuildSkillsDocument(operations.Snapshot(), group).dump(2);
            });
        }

        for (const OperationEntry &entry : entries) {
            get(OperationDocumentPath(entry), "application/json", [entry] {
                return BuildOperationDocument(entry).dump(2);
            });
            get(OperationSchemaPath(entry), "application/schema+json", [entry] {
                return BuildOperationSchema(entry, "./schema").dump(2);
            });
            get(OperationResponseSchemaPath(entry), "application/schema+json", [entry] {
                return BuildOperationResponseSchema(entry, "./response-schema").dump(2);
            });
            get(OperationSkillPath(entry), "text/markdown; charset=utf-8", [entry] {
                return BuildOperationSkill(entry);
            });
            server->Post(StaticRoutePattern(entry.path),
                         handle([this, entry](const httplib::Request &request, httplib::Response &response) {
                             WriteResult(entry, InvokeOperation(entry, request), response);
                         }));
        }
    }

    void ApiServer::ReportRequest(const httplib::Request &request, const httplib::Response &response)
    {
        constexpr std::size_t maxBody = 2048;
        ApiRequest report{fmt::format("{:%H:%M:%S}", fmt::localtime(std::time(nullptr))),
                          request.method,
                          request.path,
                          request.body.substr(0, maxBody),
                          response.status == -1 ? 200 : response.status};
        if (request.body.size() > maxBody) {
            report.body += "...";
        }

        requestCount.fetch_add(1, std::memory_order_relaxed);
        if (requestLogger) {
            requestLogger->info("{} {} {} {}", report.status, report.method, report.path, report.body);
        }
        if (onRequest) {
            onRequest(report);
        }
    }

    ApiResult ApiServer::InvokeOperation(const OperationEntry &entry, const httplib::Request &request)
    {
        if (!request.params.empty()) {
            return Rejected("Operations do not accept query parameters.");
        }
        if (request.body.empty()) {
            return Rejected("Operations require a JSON request body.");
        }
        if (!HasJsonContentType(request)) {
            return Rejected("Operation request bodies must use application/json.");
        }

        nlohmann::json arguments = nlohmann::json::parse(request.body, nullptr, false);
        if (arguments.is_discarded()) {
            return Rejected("The request body is not valid JSON.");
        }
        if (!arguments.is_object()) {
            return Rejected("The request body must be a JSON object.");
        }
        if (auto failure = CheckSettings(
                arguments, entry.inputSchema, "The request arguments do not match the operation schema.")) {
            return *failure;
        }

        return requestQueue.Execute([invoke = entry.invoke, arguments = std::move(arguments)]() {
            return invoke(arguments);
        });
    }

    void ApiServer::WriteResult(const OperationEntry &entry, const ApiResult &result, httplib::Response &response)
    {
        if (const auto *failure = std::get_if<ApiFailure>(&result)) {
            const nlohmann::json problem = {
                {"type", "about:blank"},
                {"title", failure->error.code},
                {"status", failure->error.status},
                {"detail", failure->message},
                {"code", failure->error.code},
                {"details", failure->details}};
            response.status = failure->error.status;
            response.set_content(problem.dump(), "application/problem+json");
            return;
        }

        if (const auto *image = std::get_if<JpegImage>(&result)) {
            response.set_content(std::string(image->bytes.begin(), image->bytes.end()), "image/jpeg");
            response.set_header("X-Image-Width", std::to_string(image->width));
            response.set_header("X-Image-Height", std::to_string(image->height));
        } else {
            response.set_content(std::get<nlohmann::json>(result).dump(), "application/json");
        }
        response.set_header("X-Operation-Id", entry.name);
    }

    void ApiServer::Update()
    {
        requestQueue.Drain();
    }

    void ApiServer::Stop()
    {
        requestQueue.Shutdown();
        if (server) {
            server->stop();
        }
        if (serverThread.joinable()) {
            serverThread.join();
        }
        server.reset();
    }

    bool ApiServer::IsRunning() const
    {
        return server != nullptr && server->is_running();
    }

    ApiServerStats ApiServer::GetStats() const
    {
        ApiServerStats snapshot;
        snapshot.running        = IsRunning();
        snapshot.host           = host;
        snapshot.port           = port;
        snapshot.endpoint       = endpoint;
        snapshot.requestCount   = requestCount.load(std::memory_order_relaxed);
        snapshot.activeRequests = activeRequests.load(std::memory_order_relaxed);
        return snapshot;
    }

} // namespace tf3d::api
