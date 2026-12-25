#pragma once

#include "API/Api.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace tf3d::api::generation::settings
{

    enum class SeedSource {
        none,
        mainModel
    };

    enum class FieldPrecision {
        R32F,
        R16F
    };

    struct TileState {
        int32_t resolution;
        int32_t count;
        int32_t mapResolution;
        double size;
    };

    struct LimitsState {
        int32_t maximumTextureSize;
    };

    struct DirtyState {
        bool isDirty;
        std::string revision;
        std::vector<std::string> scopes;
        std::vector<std::string> causes;
    };

    struct SeedTextureState {
        bool enabled;
        int32_t resolution;
        SeedSource source;
    };

    struct FieldStorageState {
        FieldPrecision active;
        FieldPrecision requested;
        bool restartRequired;
    };

    struct SettingsState {
        TileState tile;
        LimitsState limits;
        bool autoUpdatePaused;
        DirtyState dirty;
        SeedTextureState seedTexture;
        FieldStorageState fieldStorage;
    };

    struct TileChanges {
        FIELD(resolution,
              "Power-of-two tile resolution, limited at runtime by the active GPU texture-size "
              "limit. Applying a change resizes generation resources and schedules generation.",
              std::optional<Range<16, 1048576>>);
        FIELD(size,
              "Normalized tile size; must be the reciprocal of an integer tile count from 1 "
              "through 1000000.",
              std::optional<Range<0.000001, 1.0>>);
    };

    struct SeedTextureChanges {
        std::optional<bool> enabled;
        FIELD(resolution, "Power-of-two resolution.", std::optional<Range<4, 1048576>>);
        FIELD(source,
              "mainModel resolves the application's stable mainModel resource slot at apply time.",
              std::optional<SeedSource>);
    };

    struct UpdateInput {
        std::optional<TileChanges> tile;
        std::optional<bool> autoUpdatePaused;
        std::optional<SeedTextureChanges> seedTexture;
        std::optional<FieldPrecision> fieldStorage;
    };

    Result<SettingsState> GetSettings(const App &app, const NoInput &);
    Result<SettingsState> UpdateSettings(const App &app, const UpdateInput &in);

    std::vector<Endpoint> GetEndpoints();

} // namespace tf3d::api::generation::settings
