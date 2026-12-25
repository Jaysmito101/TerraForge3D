#pragma once

#include "API/OperationRegistry.h"
#include "API/Result.h"
#include "API/Schema.h"
#include "API/Types.h"
#include "Base/Base.h"

#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

TF3D_FWD_DEC_CLASS(GenerationManager, tf3d::generators)
TF3D_FWD_DEC_CLASS(ViewportManager, tf3d::misc)
TF3D_FWD_DEC_CLASS(RendererManager, tf3d::renderer)
TF3D_FWD_DEC_STRUCT(RequestHistory, tf3d::api::generation)

namespace tf3d::api
{

    struct App {
        generators::GenerationManager &generation;
        renderer::RendererManager &renderer;
        std::span<misc::ViewportManager *const> viewports;
        generation::RequestHistory &requests;
    };

    struct AboutInfo {
        std::string_view text;
        std::string_view file;
        int line;
        std::string_view title = {};
        bool readOnly          = false;
        bool destructive       = false;
        bool longRunning       = false;
    };

    struct NoInput {
    };

    using SchemaFunction = Json (*)(const App &);

    struct EndpointDefaults {
        using Input = NoInput;

        static constexpr SchemaFunction InputSchema  = nullptr;
        static constexpr SchemaFunction OutputSchema = nullptr;
    };

    struct Endpoint {
        std::string name;
        AboutInfo about;
        SchemaFunction input;
        SchemaFunction output;
        std::string_view outputType;
        ApiResult (*call)(const App &, const Json &);
    };

    std::string BuildName(std::string_view typeName);

    template <typename T>
    std::string NameOf()
    {
        return BuildName(rfl::type_name_t<T>().str());
    }

    struct OperationLink {
        std::string operationId;
        Json parameters;
    };

    template <typename T>
    OperationLink LinkTo(Json parameters)
    {
        return {NameOf<T>(), std::move(parameters)};
    }

    template <typename T>
    ApiResult Call(const App &app, const Json &request)
    {
        const auto input = rfl::json::read<typename T::Input, rfl::NoExtraFields>(request.dump());
        if (!input) {
            return Rejected(input.error().what());
        }

        auto result = T::Handler(app, *input);
        if (auto *failure = std::get_if<ApiFailure>(&result)) {
            return std::move(*failure);
        }

        auto &output = std::get<typename T::Output>(result);
        if constexpr (std::is_same_v<typename T::Output, JpegImage> || std::is_same_v<typename T::Output, Json>) {
            return std::move(output);
        } else {
            return Json::parse(rfl::json::write<rfl::NoOptionals>(output));
        }
    }

    template <typename T>
    Endpoint Build()
    {
        Endpoint endpoint{
            NameOf<T>(),
            T::About,
            T::InputSchema,
            T::OutputSchema,
            std::is_same_v<typename T::Output, JpegImage> ? "image/jpeg" : "application/json",
            Call<T>};
        if (endpoint.input == nullptr) {
            endpoint.input = [](const App &) { return InputSchemaOf<typename T::Input>(); };
        }
        if (endpoint.output == nullptr) {
            endpoint.output = [](const App &) { return OutputSchemaOf<typename T::Output>(); };
        }
        return endpoint;
    }

    template <typename... T>
    std::vector<Endpoint> Endpoints()
    {
        return {Build<T>()...};
    }

    bool RegisterEndpoints(OperationRegistry &operations, const App &app, const std::vector<Endpoint> &endpoints);

} // namespace tf3d::api

#define ENDPOINT(Name, ...) struct Name : ::tf3d::api::EndpointDefaults __VA_ARGS__

#define ABOUT(description, ...)                                              \
    static constexpr ::tf3d::api::AboutInfo About                            \
    {                                                                        \
        .text = description, .file = __FILE__, .line = __LINE__, __VA_ARGS__ \
    }

#define INPUT(Type, ...)                                     \
    using Input = Type;                                      \
    static constexpr ::tf3d::api::SchemaFunction InputSchema \
    {                                                        \
        __VA_ARGS__                                          \
    }

#define OUTPUT(Type, ...)                                     \
    using Output = Type;                                      \
    static constexpr ::tf3d::api::SchemaFunction OutputSchema \
    {                                                         \
        __VA_ARGS__                                           \
    }

#define HANDLER(function) \
    static constexpr ::tf3d::api::Result<Output> (*Handler)(const ::tf3d::api::App &, const Input &) = function

#define FIELD(name, doc, ...) rfl::Description<doc, __VA_ARGS__> name
