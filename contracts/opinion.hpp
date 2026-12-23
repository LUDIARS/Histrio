#pragma once
#include "experience.hpp"
#include "augur/contract_runtime.hpp"

namespace hi::contracts {
inline const auto opinion_check = augur::post_only(
    [](const Json& result, const Json&, const Json&, const Json&) {
        return std::abs(result.at("position").get<double>()) <= 1 && result.at("conflict").get<double>() >= 0
            && result.at("conflict").get<double>() <= 1 && result.at("reasons").size() <= 3
            && result.at("reasons").size() <= result.at("arguments").size();
    });
}
