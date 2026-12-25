#pragma once

#include <nlohmann/json.hpp>

#include <concepts>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace tf3d::api
{

    struct ApiError {
        int status;
        std::string_view code;
    };

    namespace errors
    {
        inline constexpr ApiError InvalidArguments{400, "invalid_arguments"};
        inline constexpr ApiError ViewportNotFound{404, "viewport_not_found"};
        inline constexpr ApiError GenerationRequestNotFound{404, "generation_request_not_found"};
        inline constexpr ApiError BiomeNotFound{404, "biome_not_found"};
        inline constexpr ApiError FilterNotFound{404, "filter_not_found"};
        inline constexpr ApiError FilterDefinitionNotFound{404, "filter_definition_not_found"};
        inline constexpr ApiError InvalidTask{500, "invalid_task"};
        inline constexpr ApiError TaskException{500, "task_exception"};
        inline constexpr ApiError ViewportReadFailed{500, "viewport_read_failed"};
        inline constexpr ApiError JpegEncodeFailed{500, "jpeg_encode_failed"};
        inline constexpr ApiError Shutdown{503, "shutdown"};
        inline constexpr ApiError Cancelled{503, "cancelled"};
        inline constexpr ApiError Timeout{504, "timeout"};
    } // namespace errors

    struct ApiFailure {
        ApiError error;
        std::string message;
        nlohmann::json details = nlohmann::json::object();
    };

    struct JpegImage {
        std::vector<std::uint8_t> bytes;
        int width  = 0;
        int height = 0;
    };

    template <typename... T>
    struct OneOf : std::variant<T...> {
        template <typename U>
            requires(std::same_as<std::remove_cvref_t<U>, T> || ...)
        OneOf(U &&value)
            : std::variant<T...>(std::forward<U>(value))
        {
        }
    };

    template <typename T>
    using Result = OneOf<T, ApiFailure>;

    using ApiResult = OneOf<nlohmann::json, JpegImage, ApiFailure>;

} // namespace tf3d::api
