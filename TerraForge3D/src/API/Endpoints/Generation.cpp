#include "API/Endpoints/Generation.h"
#include "Generators/GenerationManager.h"

#include <cmath>

namespace tf3d::api::generation
{

    ENDPOINT(Status, {
        ABOUT("Return generation activity and input revisions, committed output metadata, available "
              "field statistics, and the latest API request. Progress is reported at the "
              "queue/generation level because the generation worker has no reliable per-stage "
              "counters.",
              .readOnly = true);
        OUTPUT(GenerationStatus);
        HANDLER(GetStatus);
    });

    ENDPOINT(Request, {
        ABOUT("Queue regeneration when the manager is idle. The response distinguishes accepted and "
              "busy admission. An accepted request ID is tied to its input revision and can be "
              "followed with generation.get_request. Requests are not cancellable; newer input "
              "revisions supersede stale results.",
              .longRunning = true);
        OUTPUT(AdmissionResult);
        HANDLER(RequestGeneration);
    });

    ENDPOINT(GetRequest, {
        ABOUT("Return the current or terminal state of an API generation request. Request status is "
              "retained in memory for the most recent requests. The terminal outcome is published, "
              "superseded, or failed.",
              .readOnly    = true,
              .longRunning = true);
        INPUT(GetRequestInput);
        OUTPUT(RequestInfo);
        HANDLER(GetGenerationRequest);
    });

    std::vector<Endpoint> GetEndpoints()
    {
        return Endpoints<Status, Request, GetRequest>();
    }

    using Snapshot = generators::GenerationLifecycleSnapshot;

    constexpr std::size_t MaxTrackedRequests = 128;

    static std::optional<double> Finite(float value)
    {
        return std::isfinite(value) ? std::optional<double>(value) : std::nullopt;
    }

    static std::optional<std::string> OptionalRevision(uint64_t revision)
    {
        return revision == 0 ? std::nullopt : std::optional(std::to_string(revision));
    }

    static std::optional<FailureInfo> DescribeFailure(uint64_t revision)
    {
        return revision == 0 ? std::nullopt : std::optional(FailureInfo{std::to_string(revision)});
    }

    static std::optional<OutputInfo> DescribeOutput(const Snapshot &snapshot)
    {
        if (!snapshot.canvas.hasOutput) {
            return std::nullopt;
        }
        return OutputInfo{std::to_string(snapshot.terrainRevision),
                          std::to_string(snapshot.outputInputRevision),
                          snapshot.outputTileResolution,
                          Finite(snapshot.outputTileSize),
                          snapshot.canvas.outputIsCurrent,
                          !snapshot.canvas.outputIsCurrent};
    }

    static std::optional<StatisticsInfo> DescribeStatistics(const Snapshot &snapshot)
    {
        const auto &statistics = snapshot.statistics;
        if (!snapshot.canvas.hasOutput || !statistics.valid) {
            return std::nullopt;
        }
        StatisticsInfo info{std::to_string(snapshot.terrainRevision),
                            Finite(statistics.minimum),
                            Finite(statistics.maximum),
                            statistics.histogramValid,
                            {},
                            {},
                            Finite(statistics.requestedPercentile)};
        for (const float bin : statistics.histogram) {
            info.histogram.push_back(Finite(bin));
        }
        for (const float percentile : statistics.percentiles) {
            info.percentiles.push_back(Finite(percentile));
        }
        return info;
    }

    static RequestStatus FindStatus(uint64_t inputRevision, const Snapshot &snapshot)
    {
        if (snapshot.canvas.hasOutput && snapshot.outputInputRevision == inputRevision) {
            return RequestStatus::published;
        }
        if (snapshot.lastFailedRevision == inputRevision) {
            return RequestStatus::failed;
        }
        if (snapshot.activeInputRevision == inputRevision) {
            return RequestStatus::running;
        }
        if (snapshot.inputRevision > inputRevision) {
            return RequestStatus::superseded;
        }
        return snapshot.inputIsDirty ? RequestStatus::queued : RequestStatus::failed;
    }

    static RequestInfo Describe(TrackedRequest &request, const Snapshot &snapshot)
    {
        if (request.finished) {
            return *request.finished;
        }

        const RequestStatus status = FindStatus(request.inputRevision, snapshot);
        RequestInfo info{request.id, status, std::to_string(request.inputRevision), {RequestStage::terminal}};
        switch (status) {
            case RequestStatus::queued:
                info.progress.stage = RequestStage::queued;
                return info;
            case RequestStatus::running:
                info.progress.stage = RequestStage::generation;
                return info;
            case RequestStatus::published:
                info.progress.percent = 100;
                info.output           = DescribeOutput(snapshot);
                break;
            case RequestStatus::failed:
                info.failure = DescribeFailure(request.inputRevision);
                break;
            case RequestStatus::superseded:
                break;
        }
        request.finished = info;
        return info;
    }

    static Activity DescribeActivity(const Snapshot &snapshot)
    {
        Activity activity{GenerationState::idle,
                          GenerationStage::idle,
                          std::nullopt,
                          OptionalRevision(snapshot.activeInputRevision),
                          std::to_string(snapshot.inputRevision),
                          snapshot.updatesPaused};
        if (snapshot.canvas.isGenerating) {
            activity.state = GenerationState::running;
            activity.stage = GenerationStage::generation;
        } else if (snapshot.inputIsDirty && snapshot.lastFailedRevision == snapshot.inputRevision) {
            activity.state = GenerationState::failed;
            activity.stage = GenerationStage::failed;
        } else if (snapshot.inputIsDirty) {
            activity.state           = GenerationState::queued;
            activity.stage           = GenerationStage::queued;
            activity.progressPercent = 0;
        }
        return activity;
    }

    Result<GenerationStatus> GetStatus(const App &app, const NoInput &)
    {
        const Snapshot snapshot = app.generation.GetLifecycleSnapshot();
        GenerationStatus status;
        status.generation         = DescribeActivity(snapshot);
        status.output             = DescribeOutput(snapshot);
        status.statistics         = DescribeStatistics(snapshot);
        status.lastFailedRevision = OptionalRevision(snapshot.lastFailedRevision);
        status.lastFailure        = DescribeFailure(snapshot.lastFailedRevision);
        if (!app.requests.requests.empty()) {
            status.latestRequest = Describe(app.requests.requests.back(), snapshot);
        }
        return status;
    }

    Result<AdmissionResult> RequestGeneration(const App &app, const NoInput &)
    {
        const Snapshot before = app.generation.GetLifecycleSnapshot();
        if (before.updatesPaused) {
            return AdmissionResult{Admission::busy, std::nullopt, "generation_updates_paused"};
        }
        const bool retriesFailure = before.lastFailedRevision == before.inputRevision;
        if (before.canvas.isGenerating || (before.inputIsDirty && !retriesFailure)) {
            return AdmissionResult{Admission::busy, std::nullopt, "generation_busy"};
        }

        app.generation.MarkForRegeneration();
        const uint64_t revision = app.generation.GetLifecycleSnapshot().inputRevision;
        const std::string id    = "generation-" + std::to_string(revision);

        auto &requests = app.requests.requests;
        requests.push_back({id, revision, std::nullopt});
        if (requests.size() > MaxTrackedRequests) {
            requests.pop_front();
        }
        return AdmissionResult{Admission::accepted, id, ""};
    }

    Result<RequestInfo> GetGenerationRequest(const App &app, const GetRequestInput &in)
    {
        for (TrackedRequest &request : app.requests.requests) {
            if (request.id == in.RequestId->value()) {
                return Describe(request, app.generation.GetLifecycleSnapshot());
            }
        }
        return NotFound(errors::GenerationRequestNotFound, "Generation request", in.RequestId->value());
    }

} // namespace tf3d::api::generation
