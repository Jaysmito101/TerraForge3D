#include "UI/ApiControlPanel.h"

#ifdef TF3D_ENABLE_API

#include "API/ApiServer.h"
#include "Data/ApplicationState.h"
#include "Data/ConfigManager.h"

#include "imgui/imgui.h"

#include <string_view>

namespace tf3d::ui
{

    ApiControlPanel::ApiControlPanel(tf3d::data::ApplicationState *appState)
        : m_AppState(appState), m_RuntimeEnabled(appState != nullptr && appState->apiEnabled)
    {
        if (m_AppState == nullptr || m_AppState->apiServer == nullptr) {
            return;
        }
        m_AppState->apiServer->OnRequest([this](const api::ApiRequest &request) {
            constexpr std::size_t maxRequests = 100;
            std::lock_guard<std::mutex> lock(m_RequestsMutex);
            m_Requests.push_back({m_NextRequestId++, request});
            if (m_Requests.size() > maxRequests) {
                m_Requests.pop_front();
            }
        });
    }

    bool *ApiControlPanel::IsWindowVisiblePtr()
    {
        return m_AppState != nullptr ? &m_AppState->windows.apiControlPanel : nullptr;
    }

    void ApiControlPanel::ShowSettings()
    {
        if (m_AppState == nullptr || !m_AppState->windows.apiControlPanel) {
            return;
        }

        ImGui::Begin("API Server", &m_AppState->windows.apiControlPanel);

        api::ApiServerStats stats;
        if (m_AppState->apiServer != nullptr) {
            stats = m_AppState->apiServer->GetStats();
        }

        const char *runtimeStatus = "Unavailable";
        if (stats.running) {
            runtimeStatus = "Running";
        } else if (m_RuntimeEnabled) {
            runtimeStatus = "Stopped";
        } else {
            runtimeStatus = "Disabled";
        }

        ImGui::Text("%s at http://%s:%d", runtimeStatus, stats.host.c_str(), stats.port);
        ImGui::Text("%llu requests, %llu active",
                    static_cast<unsigned long long>(stats.requestCount),
                    static_cast<unsigned long long>(stats.activeRequests));
        if (ImGui::Button("Copy API URL")) {
            ImGui::SetClipboardText(stats.endpoint.c_str());
            m_CopyMessage = "API URL copied.";
        }
        ImGui::SameLine();
        const std::string apiOrigin     = "http://" + stats.host + ":" + std::to_string(stats.port);
        const std::string playgroundUrl = apiOrigin + "/api/docs";
        if (ImGui::Button("Copy playground URL")) {
            ImGui::SetClipboardText(playgroundUrl.c_str());
            m_CopyMessage = "Playground URL copied.";
        }
        ImGui::SameLine();
        if (ImGui::Button("Copy agent prompt")) {
            const std::string skillGuideUrl = apiOrigin + "/api/skill.md";
            const std::string prompt =
                "To get started with TerraForge3D, fetch the API skill guide at " + skillGuideUrl + ".";
            ImGui::SetClipboardText(prompt.c_str());
            m_CopyMessage = "Agent prompt copied.";
        }
        if (!m_CopyMessage.empty()) {
            ImGui::TextDisabled("%s", m_CopyMessage.c_str());
        }

        ImGui::Separator();

        bool enabled = m_AppState->apiEnabled;
        if (ImGui::Checkbox("Enable API server on next restart", &enabled)) {
            if (m_AppState->configManager != nullptr &&
                m_AppState->configManager->SetBool("api", "enabled", enabled)) {
                m_AppState->apiEnabled = enabled;
                m_RestartRequired      = enabled != m_RuntimeEnabled;
                m_LastError.clear();
            } else {
                m_LastError = "Could not save the API setting to the user config.";
            }
        }

        if (m_RestartRequired) {
            ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f),
                               "Restart TerraForge3D for this change to take effect.");
        }
        if (!m_RuntimeEnabled) {
            ImGui::TextDisabled("The API is disabled for this process. Enable it above and restart to start the server.");
        }
        if (!m_LastError.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", m_LastError.c_str());
        }

        ImGui::Separator();
        ShowRequests();
        ImGui::End();
    }

    void ApiControlPanel::ShowRequests()
    {
        std::lock_guard<std::mutex> lock(m_RequestsMutex);

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Recent requests");
        ImGui::SameLine();
        if (ImGui::Button("Clear")) {
            m_Requests.clear();
        }
        if (m_Requests.empty()) {
            ImGui::TextDisabled("No API requests received yet.");
            return;
        }

        constexpr ImGuiTableFlags flags =
            ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit;
        if (!ImGui::BeginTable("##ApiRequests", 4, flags)) {
            return;
        }
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Time");
        ImGui::TableSetupColumn("Result");
        ImGui::TableSetupColumn("Call", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("##Copy");
        ImGui::TableHeadersRow();

        for (auto row = m_Requests.rbegin(); row != m_Requests.rend(); ++row) {
            const auto &request = row->request;

            constexpr std::string_view prefix = "/api/v1/";
            const bool isOperation            = request.method == "POST" && request.path.starts_with(prefix);
            const std::string call =
                isOperation ? request.path.substr(prefix.size()) : request.method + " " + request.path;

            ImGui::PushID(row->id);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(request.time.c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%d %s", request.status, request.status < 400 ? "OK" : "Failed");
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(call.c_str());
            ImGui::TableNextColumn();
            if (!request.body.empty() && ImGui::SmallButton("Copy")) {
                ImGui::SetClipboardText(request.body.c_str());
                m_CopyMessage = "Request body copied.";
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

} // namespace tf3d::ui
#endif
