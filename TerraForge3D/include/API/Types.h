#pragma once

#include "Exporters/Serializer.h"

#include <nlohmann/json.hpp>
#include <rfl.hpp>
#include <rfl/json.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace rfl
{

    template <>
    struct Reflector<nlohmann::json> {
        using ReflType = rfl::Object<rfl::Generic>;

        static nlohmann::json to(const ReflType &value)
        {
            return nlohmann::json::parse(rfl::json::write(value));
        }

        static ReflType from(const nlohmann::json &value)
        {
            return rfl::json::read<ReflType>(value.dump()).value();
        }
    };

} // namespace rfl

namespace tf3d::api
{

    using Json = nlohmann::json;

    using Text = rfl::Validator<std::string, rfl::Size<rfl::Minimum<1>>>;

    template <std::size_t MaxLength>
    using ShortText = rfl::Validator<std::string, rfl::Size<rfl::Minimum<1>>, rfl::Size<rfl::Maximum<MaxLength>>>;

    template <auto Min, auto Max>
    using Range = rfl::Validator<decltype(Min), rfl::Minimum<Min>, rfl::Maximum<Max>>;

    template <typename T, std::size_t Min, std::size_t Max>
    using List = rfl::Validator<std::vector<T>, rfl::Size<rfl::Minimum<Min>>, rfl::Size<rfl::Maximum<Max>>>;

    using Positive = rfl::Validator<double, rfl::ExclusiveMinimum<0.0>>;

    template <typename T>
    Json ToJson(const T &value)
    {
        return Json::parse(rfl::json::write(value));
    }

    template <typename T>
    T FromJson(const Json &value)
    {
        return rfl::json::read<T>(value.dump()).value();
    }

    template <typename T>
    exporters::SerializerNode ToNode(const T &value)
    {
        return exporters::CreateSerializerNodeFromJson(ToJson(value));
    }

} // namespace tf3d::api
