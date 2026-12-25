#include "API/Endpoints/GenerationSettings.h"
#include "Generators/GenerationManager.h"

namespace tf3d::api::generation::settings
{

    ENDPOINT(Get, {
        ABOUT("Read tile resolution and size, current dirty scopes and causes, auto-update pause "
              "state, seed texture settings, and active versus requested field storage precision.",
              .readOnly = true);
        OUTPUT(SettingsState);
        HANDLER(GetSettings);
    });

    ENDPOINT(Update, {
        ABOUT("Update selected generation-wide settings. Tile resolution changes resize generation "
              "resources and must fit the active GPU's texture-size limit; tile size maps to an "
              "integer tile count. Seed source mainModel resolves the current application mainModel "
              "slot, not a GPU handle or file path. Field storage changes are saved and report when "
              "restart is required. Applying resource changes may wait for current generation work "
              "to finish.",
              .longRunning = true);
        INPUT(UpdateInput);
        OUTPUT(SettingsState);
        HANDLER(UpdateSettings);
    });

    std::vector<Endpoint> GetEndpoints()
    {
        return Endpoints<Get, Update>();
    }

    using exporters::SerializerNode;
    using generators::GenerationDirtyCause;
    using generators::GenerationDirtyScope;
    using generators::GenerationGlobalSettingsApplyResult;
    using generators::GenerationSeedTextureSource;
    using generators::GeneratorDataStorage;

    template <typename Flag>
    static std::vector<std::string> FlagNames(uint32_t mask, const std::vector<std::pair<Flag, std::string>> &flags)
    {
        std::vector<std::string> names;
        for (const auto &[flag, name] : flags) {
            if ((mask & static_cast<uint32_t>(flag)) != 0) {
                names.push_back(name);
            }
        }
        return names;
    }

    static FieldPrecision ToPrecision(GeneratorDataStorage storage)
    {
        return storage == GeneratorDataStorage::R16F ? FieldPrecision::R16F : FieldPrecision::R32F;
    }

    static DirtyState DescribeDirty(const SerializerNode &dirty)
    {
        const auto causeMask = dirty->Get<uint32_t>("causeMask");
        DirtyState state{
            dirty->Get<bool>("isDirty"),
            dirty->Get<std::string>("revision"),
            FlagNames<GenerationDirtyScope>(dirty->Get<uint32_t>("scopeMask"),
                                            {{GenerationDirtyScope::Biomes, "biomes"},
                                             {GenerationDirtyScope::Mixer, "mixer"},
                                             {GenerationDirtyScope::Force, "force"},
                                             {GenerationDirtyScope::AllBiomes, "allBiomes"}}),
            FlagNames<GenerationDirtyCause>(causeMask,
                                            {{GenerationDirtyCause::UiEdit, "uiEdit"},
                                             {GenerationDirtyCause::FileLoad, "fileLoad"},
                                             {GenerationDirtyCause::Resize, "resize"},
                                             {GenerationDirtyCause::External, "external"},
                                             {GenerationDirtyCause::Force, "force"}})};
        if (state.causes.empty() && causeMask != 0) {
            state.causes.push_back("unknown");
        }
        return state;
    }

    static SettingsState Describe(const generators::GenerationManager &generation)
    {
        const auto settings    = generation.SaveGlobalSettings();
        const auto status      = generation.GetGlobalSettingsStatus();
        const auto tile        = settings->Get<SerializerNode>("tile");
        const auto seed        = settings->Get<SerializerNode>("seedTexture");
        const auto tileStatus  = status->Get<SerializerNode>("tile");
        const auto limits      = status->Get<SerializerNode>("limits");
        const auto storage     = status->Get<SerializerNode>("fieldStorage");
        const bool isMainModel = seed->Get<GenerationSeedTextureSource>("source") == GenerationSeedTextureSource::MainModel;

        return {.tile             = {tile->Get<int32_t>("resolution"),
                                     tileStatus->Get<int32_t>("count"),
                                     tileStatus->Get<int32_t>("mapResolution"),
                                     tile->Get<double>("size")},
                .limits           = {limits->Get<int32_t>("maximumTextureSize")},
                .autoUpdatePaused = settings->Get<bool>("autoUpdatePaused"),
                .dirty            = DescribeDirty(status->Get<SerializerNode>("dirty")),
                .seedTexture      = {seed->Get<bool>("enabled"),
                                     seed->Get<int32_t>("resolution"),
                                isMainModel ? SeedSource::mainModel : SeedSource::none},
                .fieldStorage     = {ToPrecision(storage->Get<GeneratorDataStorage>("active")),
                                     ToPrecision(settings->Get<GeneratorDataStorage>("fieldStorage")),
                                     storage->Get<bool>("restartRequired")}};
    }

    static SerializerNode BuildUpdate(const UpdateInput &in)
    {
        const auto update = ToNode(in);
        if (in.seedTexture && in.seedTexture->source.value()) {
            update->Get<SerializerNode>("seedTexture")
                ->Set("source",
                      *in.seedTexture->source.value() == SeedSource::mainModel ? GenerationSeedTextureSource::MainModel
                                                                               : GenerationSeedTextureSource::None);
        }
        if (in.fieldStorage) {
            update->Set("fieldStorage",
                        *in.fieldStorage == FieldPrecision::R16F ? GeneratorDataStorage::R16F
                                                                 : GeneratorDataStorage::R32F);
        }
        return update;
    }

    Result<SettingsState> GetSettings(const App &app, const NoInput &)
    {
        return Describe(app.generation);
    }

    Result<SettingsState> UpdateSettings(const App &app, const UpdateInput &in)
    {
        std::string error;
        switch (app.generation.LoadGlobalSettings(BuildUpdate(in), error)) {
            case GenerationGlobalSettingsApplyResult::Invalid:
                return Rejected(error);
            case GenerationGlobalSettingsApplyResult::PersistenceFailed:
                return Broken(error);
            case GenerationGlobalSettingsApplyResult::Applied:
                break;
        }
        return Describe(app.generation);
    }

} // namespace tf3d::api::generation::settings
