#pragma once

#include "API/Api.h"

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace tf3d::api::generation
{

    enum class RequestStatus {
        queued,
        running,
        published,
        superseded,
        failed
    };

    enum class RequestStage {
        queued,
        generation,
        terminal
    };

    enum class GenerationState {
        idle,
        queued,
        running,
        failed
    };

    enum class GenerationStage {
        idle,
        queued,
        generation,
        failed
    };

    enum class Admission {
        accepted,
        busy
    };

    struct OutputInfo {
        std::string terrainRevision;
        std::string inputRevision;
        int32_t resolution;
        std::optional<double> tileSize;
        bool isCurrent;
        bool stale;
    };

    struct FailureInfo {
        std::string inputRevision;
        std::string code    = "generation_failed";
        std::string message = "Generation completed without publishing output.";
    };

    struct RequestProgress {
        RequestStage stage;
        std::optional<int32_t> percent;
    };

    struct RequestInfo {
        std::string requestId;
        RequestStatus status;
        std::string inputRevision;
        RequestProgress progress;
        std::optional<OutputInfo> output;
        std::optional<FailureInfo> failure;
        bool cancellationSupported = false;
    };

    struct StatisticsInfo {
        std::string terrainRevision;
        std::optional<double> minimum;
        std::optional<double> maximum;
        bool histogramValid;
        std::vector<std::optional<double>> histogram;
        std::vector<std::optional<double>> percentiles;
        std::optional<double> requestedPercentile;
    };

    struct Activity {
        GenerationState state;
        GenerationStage stage;
        std::optional<int32_t> progressPercent;
        std::optional<std::string> activeInputRevision;
        std::string inputRevision;
        bool paused;
    };

    struct Cancellation {
        bool supported           = false;
        std::string supersession = "Newer input revisions prevent stale worker results from being treated as current.";
    };

    struct GenerationStatus {
        bool available = true;
        Activity generation;
        std::optional<OutputInfo> output;
        std::optional<StatisticsInfo> statistics;
        std::optional<std::string> lastFailedRevision;
        std::optional<FailureInfo> lastFailure;
        std::optional<RequestInfo> latestRequest;
        Cancellation cancellation;
    };

    struct AdmissionResult {
        Admission admission;
        std::optional<std::string> requestId;
        std::string reason;
    };

    struct GetRequestInput {
        FIELD(RequestId, "ID returned by generation.request.", Text);
    };

    struct TrackedRequest {
        std::string id;
        uint64_t inputRevision;
        std::optional<RequestInfo> finished;
    };

    struct RequestHistory {
        std::deque<TrackedRequest> requests;
    };

    Result<GenerationStatus> GetStatus(const App &app, const NoInput &);
    Result<AdmissionResult> RequestGeneration(const App &app, const NoInput &);
    Result<RequestInfo> GetGenerationRequest(const App &app, const GetRequestInput &in);

    std::vector<Endpoint> GetEndpoints();

} // namespace tf3d::api::generation
