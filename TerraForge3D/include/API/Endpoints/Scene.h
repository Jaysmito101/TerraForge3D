#pragma once

#include "API/Api.h"

#include <optional>
#include <string>
#include <vector>

namespace tf3d::api::scene
{

    struct SettingsInput {
        FIELD(State, "Settings to change. Omitted fields keep their value.", Json);
    };

    struct LoadMapInput {
        FIELD(Path, "HDR or LDR equirectangular image on this computer.", Text);
    };

    struct LookInfo {
        std::string Name;
        std::string Label;
        std::string Description;
        Json Values;
    };

    struct LookList {
        std::vector<LookInfo> items;
        std::optional<std::string> active;
    };

    struct AppliedLook {
        std::string Name;
    };

    struct ApplyInput {
        FIELD(Name, "Look to apply. Find names with scene.looks.list.", Text);
    };

    Json TerrainSchema(const App &app);
    Json LightsSchema(const App &app);
    Json ImageSchema(const App &app);
    Json SkySchema(const App &app);
    Json SeaSchema(const App &app);

    template <SchemaFunction StateSchema>
    Json UpdateSchema(const App &app)
    {
        Json schema                   = InputSchemaOf<SettingsInput>();
        schema["properties"]["State"] = StateSchema(app);
        return schema;
    }

    Result<Json> GetTerrain(const App &app, const NoInput &);
    Result<Json> UpdateTerrain(const App &app, const SettingsInput &in);

    Result<Json> GetLights(const App &app, const NoInput &);
    Result<Json> UpdateLights(const App &app, const SettingsInput &in);

    Result<Json> GetImage(const App &app, const NoInput &);
    Result<Json> UpdateImage(const App &app, const SettingsInput &in);

    Result<Json> GetSky(const App &app, const NoInput &);
    Result<Json> UpdateSky(const App &app, const SettingsInput &in);
    Result<Json> LoadSkyMap(const App &app, const LoadMapInput &in);
    Result<Json> ReloadSkyShaders(const App &app, const NoInput &);

    Result<Json> GetSea(const App &app, const NoInput &);
    Result<Json> UpdateSea(const App &app, const SettingsInput &in);
    Result<Json> ReloadSeaShaders(const App &app, const NoInput &);
    Result<Json> ResetSea(const App &app, const NoInput &);

    Result<LookList> ListLooks(const App &app, const NoInput &);
    Result<AppliedLook> ApplyLook(const App &app, const ApplyInput &in);

    std::vector<Endpoint> GetEndpoints();

} // namespace tf3d::api::scene
