#pragma once

#include "API/MainThreadRequestQueue.h"
#include "API/OperationRegistry.h"
#include "Base/Base.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <thread>

namespace httplib
{
    struct Request;
    struct Response;
    class Server;
} // namespace httplib

namespace spdlog
{
    class logger;
}

TF3D_FWD_DEC_CLASS(ApplicationState, tf3d::data)
TF3D_FWD_DEC_STRUCT(RequestHistory, tf3d::api::generation)

namespace tf3d::api
{

    struct ApiRequest {
        std::string time;
        std::string method;
        std::string path;
        std::string body;
        int status = 0;
    };

    struct ApiServerStats {
        bool running     = false;
        std::string host = "127.0.0.1";
        int port         = 9823;
        std::string endpoint;
        std::uint64_t requestCount   = 0;
        std::uint64_t activeRequests = 0;
    };

    class ApiServer
    {
    public:
        ApiServer(tf3d::data::ApplicationState *applicationState, std::string logsDirectory);
        ~ApiServer();

        ApiServer(const ApiServer &)            = delete;
        ApiServer &operator=(const ApiServer &) = delete;

        void OnRequest(std::function<void(const ApiRequest &)> callback);
        bool Start();
        void Update();
        void Stop();

        bool IsRunning() const;
        ApiServerStats GetStats() const;

    private:
        void RegisterOperations();
        void RegisterRoutes();
        void ReportRequest(const httplib::Request &request, const httplib::Response &response);
        ApiResult InvokeOperation(const OperationEntry &entry, const httplib::Request &request);
        void WriteResult(const OperationEntry &entry, const ApiResult &result, httplib::Response &response);

        tf3d::data::ApplicationState *applicationState = nullptr;
        std::string logsDirectory;
        const std::string host = "127.0.0.1";
        int port               = 9823;
        std::string endpoint;
        std::unique_ptr<generation::RequestHistory> generationRequests;
        OperationRegistry operations;
        bool operationRegistryComplete = false;
        nlohmann::json openApiDocument = nlohmann::json::object();
        MainThreadRequestQueue requestQueue;
        std::unique_ptr<httplib::Server> server;
        std::thread serverThread;
        std::atomic<bool> startFailed             = false;
        std::atomic<std::uint64_t> activeRequests = 0;
        std::atomic<std::uint64_t> requestCount   = 0;
        std::shared_ptr<spdlog::logger> requestLogger;
        std::function<void(const ApiRequest &)> onRequest;
    };

} // namespace tf3d::api
