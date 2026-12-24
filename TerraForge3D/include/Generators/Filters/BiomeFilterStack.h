#pragma once

#include "Base/RevisionTracker.h"
#include "Generators/Filters/BiomeFilter.h"
#include "Generators/Filters/BiomeFilterCatalog.h"
#include "Generators/Filters/Solver/BiomeFilterFieldSolver.h"
#include "Generators/GeneratorDataStatistics.h"
#include "Generators/GenerationContext.h"

#include <memory>
#include <string_view>
#include <vector>

TF3D_FWD_DEC_CLASS(ApplicationState, tf3d::data)

namespace tf3d::generators
{

    class BiomeFilterStack
    {
    private:
        struct RuntimeState;

    public:
        struct State {
            std::vector<BiomeFilter::State> filters;
        };

        struct Snapshot {
            using Revision = base::RevisionTracker::Revision;

            State value;
            Revision revision = 0;

        private:
            std::shared_ptr<const RuntimeState> runtime;
            friend class BiomeFilterStack;
        };

        BiomeFilterStack(ApplicationState *appState);
        ~BiomeFilterStack() = default;

        void Resize(size_t dataSize, int resolution);
        void Update(const Snapshot *state,
                    const GenerationContext *context,
                    GeneratorData *baseResult);
        bool ShowSettings(int filterIndex);
        int AddFilter(const std::shared_ptr<BiomeFilterDefinition> &definition);
        bool RemoveFilter(int filterIndex);
        std::shared_ptr<BiomeFilter> FindFilter(std::string_view filterId) const;
        bool PublishFilterMaskState(std::string_view filterId);
        bool ReorderFilter(std::string_view filterId, int targetIndex);
        bool LoadFilter(std::string_view filterId, const SerializerNode &settings);
        void Load(SerializerNode data);
        SerializerNode Save() const;

        Snapshot GetState() const;
        inline Snapshot::Revision GetStateRevision() const
        {
            return m_State.PublishedRevision();
        }
        inline bool RequireUpdation() const
        {
            return m_State.RequiresUpdate();
        }

        inline const std::vector<std::shared_ptr<BiomeFilter>> &GetFilters() const
        {
            return m_Filters;
        }
        inline const std::vector<std::shared_ptr<BiomeFilterDefinition>> &GetDefinitions() const
        {
            return m_Catalog->GetDefinitions();
        }
        inline bool IsUpdationRequired() const
        {
            return m_State.RequiresUpdate();
        }

    private:
        struct RuntimeState {
            std::vector<std::shared_ptr<BiomeFilter>> filters;
            std::vector<std::shared_ptr<GeneratorData>> tempBuffers;
            std::shared_ptr<GeneratorData> resultA;
            std::shared_ptr<GeneratorData> resultB;
            std::shared_ptr<GeneratorDataStatistics> statistics;
            std::shared_ptr<BiomeFilterFieldSolver> fieldSolver;
            int statisticsSampleStride = 4;
        };

        State CaptureState() const;
        void PublishState();
        void RunFilter(const RuntimeState &runtime,
                       const BiomeFilter &filter, const BiomeFilter::State &state,
                       const GenerationContext &context,
                       GeneratorData *input, GeneratorData *output);
        void RunFieldSolver(const RuntimeState &runtime,
                            const BiomeFilter &filter, const BiomeFilter::State &state,
                            const GenerationContext &context,
                            GeneratorData *input, GeneratorData *output);
        void ComputeFieldStatistics(const RuntimeState &runtime,
                                    const BiomeFilter &filter, const BiomeFilter::State &state,
                                    const GenerationContext &context,
                                    GeneratorData *input);
        void RunPhase(GeneratorDataStatistics *statistics,
                      const BiomeFilter &filter, const BiomeFilter::State &state,
                      const GenerationContext &context,
                      const nlohmann::json &pass,
                      GeneratorData *input, GeneratorData *output, GeneratorData *reference);
        void RunMergePhase(GeneratorDataStatistics *statistics,
                           const BiomeFilter &filter, const BiomeFilter::State &state,
                           const GenerationContext &context,
                           const nlohmann::json &merge,
                           GeneratorData *input, GeneratorData *operation, GeneratorData *output);
        void SetPassUniforms(const BiomeFilter &filter,
                             const BiomeFilter::State &state,
                             base::ComputeShader *shader,
                             const nlohmann::json &bindings);
        void BindFieldStatistics(GeneratorDataStatistics *statistics,
                                 const BiomeFilter &filter,
                                 base::ComputeShader *shader);
        void EnsureTempBufferCount(size_t count);

        static constexpr int FieldStatisticsBinding = 4;

        data::ApplicationState *m_AppState = nullptr;
        std::shared_ptr<BiomeFilterCatalog> m_Catalog;
        std::vector<std::shared_ptr<GeneratorData>> m_TempBuffers;
        std::shared_ptr<GeneratorData> m_ResultA;
        std::shared_ptr<GeneratorData> m_ResultB;
        std::shared_ptr<GeneratorDataStatistics> m_Statistics;
        std::shared_ptr<BiomeFilterFieldSolver> m_FieldSolver;
        std::vector<std::shared_ptr<BiomeFilter>> m_Filters;

        size_t m_DataSize            = 0;
        int m_Resolution             = 1;
        int m_StatisticsSampleStride = 4;
        base::GeneratorState<State> m_State;
    };

} // namespace tf3d::generators
