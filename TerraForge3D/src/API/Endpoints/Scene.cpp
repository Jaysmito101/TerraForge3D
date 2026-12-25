#include "API/Endpoints/Scene.h"
#include "Renderer/RendererManager.h"

#include <filesystem>

namespace tf3d::api::scene
{

    namespace terrain
    {

        ENDPOINT(Get, {
            ABOUT("Return the settings shown by the Renderer Settings Terrain tab, including terrain "
                  "ambient occlusion, base-plane shadows, terrain global illumination, and "
                  "read-only GI progress.",
                  .readOnly = true);
            OUTPUT(Json, TerrainSchema);
            HANDLER(GetTerrain);
        });

        ENDPOINT(Update, {
            ABOUT("Update terrain renderer settings using a partial hierarchical State object. "
                  "Read-only GI progress fields are rejected.");
            INPUT(SettingsInput, UpdateSchema<TerrainSchema>);
            OUTPUT(Json, TerrainSchema);
            HANDLER(UpdateTerrain);
        });

    } // namespace terrain

    namespace lights
    {

        ENDPOINT(Get, {
            ABOUT("Return the current renderer lighting settings, including sky-light and primary "
                  "sun controls.",
                  .readOnly = true);
            OUTPUT(Json, LightsSchema);
            HANDLER(GetLights);
        });

        ENDPOINT(Update, {
            ABOUT("Update renderer lighting settings using a partial hierarchical State object.");
            INPUT(SettingsInput, UpdateSchema<LightsSchema>);
            OUTPUT(Json, LightsSchema);
            HANDLER(UpdateLights);
        });

    } // namespace lights

    namespace image
    {

        ENDPOINT(Get, {
            ABOUT("Return the current image settings: exposure, tone mapping, contrast, bloom, "
                  "vignette, edge blur, and grain.",
                  .readOnly = true);
            OUTPUT(Json, ImageSchema);
            HANDLER(GetImage);
        });

        ENDPOINT(Update, {
            ABOUT("Update image settings (exposure, tone mapping, contrast, bloom, vignette, edge "
                  "blur, and grain) using a partial hierarchical State object.");
            INPUT(SettingsInput, UpdateSchema<ImageSchema>);
            OUTPUT(Json, ImageSchema);
            HANDLER(UpdateImage);
        });

    } // namespace image

    namespace sky
    {

        ENDPOINT(Get, {
            ABOUT("Return the current sky renderer settings, including sky display, environment-map "
                  "resolutions, loaded map path, and read-only readiness state.",
                  .readOnly = true);
            OUTPUT(Json, SkySchema);
            HANDLER(GetSky);
        });

        ENDPOINT(Update, {
            ABOUT("Update writable sky renderer settings using a partial hierarchical State object. "
                  "Sky map loading is exposed separately through scene.sky.load_map.");
            INPUT(SettingsInput, UpdateSchema<SkySchema>);
            OUTPUT(Json, SkySchema);
            HANDLER(UpdateSky);
        });

        ENDPOINT(LoadMap, {
            ABOUT("Load an HDR or LDR equirectangular sky map from a filesystem path and rebuild the "
                  "generated environment lighting maps.");
            INPUT(LoadMapInput);
            OUTPUT(Json, SkySchema);
            HANDLER(LoadSkyMap);
        });

        ENDPOINT(ReloadShaders, {
            ABOUT("Reload the skybox and environment-map compute shaders.");
            OUTPUT(Json, SkySchema);
            HANDLER(ReloadSkyShaders);
        });

    } // namespace sky

    namespace sea
    {

        ENDPOINT(Get, {
            ABOUT("Return the current procedural sea renderer settings.",
                  .readOnly = true);
            OUTPUT(Json, SeaSchema);
            HANDLER(GetSea);
        });

        ENDPOINT(Update, {
            ABOUT("Update procedural sea renderer settings using a partial hierarchical State object.");
            INPUT(SettingsInput, UpdateSchema<SeaSchema>);
            OUTPUT(Json, SeaSchema);
            HANDLER(UpdateSea);
        });

        ENDPOINT(ReloadShaders, {
            ABOUT("Reload the sea vertex and fragment shaders.");
            OUTPUT(Json, SeaSchema);
            HANDLER(ReloadSeaShaders);
        });

        ENDPOINT(Reset, {
            ABOUT("Reset procedural sea renderer settings to the defaults defined by its inspector "
                  "metadata.");
            OUTPUT(Json, SeaSchema);
            HANDLER(ResetSea);
        });

    } // namespace sea

    namespace looks
    {

        ENDPOINT(List, {
            ABOUT("Return the available renderer looks and the name of the active one, or null when "
                  "the settings match no look. A look is a named set of terrain material, light, "
                  "sky, cloud, and image settings.",
                  .readOnly = true);
            OUTPUT(LookList);
            HANDLER(ListLooks);
        });

        ENDPOINT(Apply, {
            ABOUT("Apply a renderer look by name. Settings that the look does not mention keep their "
                  "values.");
            INPUT(ApplyInput);
            OUTPUT(AppliedLook);
            HANDLER(ApplyLook);
        });

    } // namespace looks

    std::vector<Endpoint> GetEndpoints()
    {
        return Endpoints<terrain::Get, terrain::Update,
                         lights::Get, lights::Update,
                         image::Get, image::Update,
                         sky::Get, sky::Update, sky::LoadMap, sky::ReloadShaders,
                         sea::Get, sea::Update, sea::ReloadShaders, sea::Reset,
                         looks::List, looks::Apply>();
    }

    template <typename Settings>
    static Result<Json> UpdateSettings(Settings &settings, const Json &changes)
    {
        return ApplySettings(
            changes,
            [&settings] { return settings.Save(); },
            [&settings](const auto &state) { return settings.Load(state); });
    }

    Json TerrainSchema(const App &app)
    {
        return app.renderer.GetTerrainSettingsSchema();
    }

    Json LightsSchema(const App &app)
    {
        return app.renderer.GetRendererLights()->GetSettingsSchema();
    }

    Json ImageSchema(const App &app)
    {
        return app.renderer.GetPostProcessor()->GetSettingsSchema();
    }

    Json SkySchema(const App &app)
    {
        return app.renderer.GetSkyRenderer()->GetSettingsSchema();
    }

    Json SeaSchema(const App &app)
    {
        return app.renderer.GetSeaRenderer()->GetSettingsSchema();
    }

    Result<Json> GetTerrain(const App &app, const NoInput &)
    {
        return app.renderer.SaveTerrainSettings()->ToJson();
    }

    Result<Json> UpdateTerrain(const App &app, const SettingsInput &in)
    {
        return ApplySettings(
            in.State.value(),
            [&app] { return app.renderer.SaveTerrainSettings(); },
            [&app](const auto &state) { return app.renderer.LoadTerrainSettings(state); });
    }

    Result<Json> GetLights(const App &app, const NoInput &)
    {
        return app.renderer.GetRendererLights()->Save()->ToJson();
    }

    Result<Json> UpdateLights(const App &app, const SettingsInput &in)
    {
        return UpdateSettings(*app.renderer.GetRendererLights(), in.State.value());
    }

    Result<Json> GetImage(const App &app, const NoInput &)
    {
        return app.renderer.GetPostProcessor()->Save()->ToJson();
    }

    Result<Json> UpdateImage(const App &app, const SettingsInput &in)
    {
        return UpdateSettings(*app.renderer.GetPostProcessor(), in.State.value());
    }

    static std::optional<ApiFailure> CheckSkyMap(const std::string &path)
    {
        std::error_code error;
        if (std::filesystem::is_regular_file(std::filesystem::path(path), error)) {
            return std::nullopt;
        }
        return Rejected("The sky map path must point to a readable file.", {{"Path", path}});
    }

    Result<Json> GetSky(const App &app, const NoInput &)
    {
        return app.renderer.GetSkyRenderer()->Save()->ToJson();
    }

    Result<Json> UpdateSky(const App &app, const SettingsInput &in)
    {
        const Json &changes = in.State.value();
        if (changes.contains("SkyMapPath")) {
            if (auto failure = CheckSkyMap(changes.at("SkyMapPath").get<std::string>())) {
                return *failure;
            }
        }
        return UpdateSettings(*app.renderer.GetSkyRenderer(), changes);
    }

    Result<Json> LoadSkyMap(const App &app, const LoadMapInput &in)
    {
        const std::string &path = in.Path->value();
        if (auto failure = CheckSkyMap(path)) {
            return *failure;
        }
        if (!app.renderer.GetSkyRenderer()->LoadSkyMap(path)) {
            return Rejected("TerraForge3D could not load the requested sky map.", {{"Path", path}});
        }
        return app.renderer.GetSkyRenderer()->Save()->ToJson();
    }

    Result<Json> ReloadSkyShaders(const App &app, const NoInput &)
    {
        app.renderer.GetSkyRenderer()->ReloadShaders();
        return app.renderer.GetSkyRenderer()->Save()->ToJson();
    }

    Result<Json> GetSea(const App &app, const NoInput &)
    {
        return app.renderer.GetSeaRenderer()->Save()->ToJson();
    }

    Result<Json> UpdateSea(const App &app, const SettingsInput &in)
    {
        return UpdateSettings(*app.renderer.GetSeaRenderer(), in.State.value());
    }

    Result<Json> ReloadSeaShaders(const App &app, const NoInput &)
    {
        app.renderer.GetSeaRenderer()->ReloadShaders();
        return app.renderer.GetSeaRenderer()->Save()->ToJson();
    }

    Result<Json> ResetSea(const App &app, const NoInput &)
    {
        if (!app.renderer.GetSeaRenderer()->ResetSettings()) {
            return Rejected("Reset is not enabled for TerraForge3D sea settings.");
        }
        return app.renderer.GetSeaRenderer()->Save()->ToJson();
    }

    Result<LookList> ListLooks(const App &app, const NoInput &)
    {
        LookList list;
        for (const auto &look : app.renderer.GetLooks()) {
            list.items.push_back({look.name, look.label, look.description, look.values});
        }
        if (const auto *active = app.renderer.GetActiveLook()) {
            list.active = active->name;
        }
        return list;
    }

    Result<AppliedLook> ApplyLook(const App &app, const ApplyInput &in)
    {
        const std::string &name = in.Name->value();
        if (!app.renderer.ApplyLook(name)) {
            return Rejected("The requested renderer look does not exist or was rejected.", {{"Name", name}});
        }
        return AppliedLook{name};
    }

} // namespace tf3d::api::scene
