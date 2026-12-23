#pragma once
#include "experience.hpp"
#include "augur/contract_runtime.hpp"

namespace hi::contracts {
inline const auto claims_check = augur::post_only(
    [](const Json& result, const Json&, const Json&) {
        return std::ranges::all_of(result, [](const Json& claim) {
            const auto strength = claim.at("strength").get<double>();
            return claim.size() == (claim.contains("severity") ? 4 : 3)
                && (!claim.contains("severity") || claim.at("direction").get<int>() == -1) && std::abs(claim.at("direction").get<int>()) == 1 && strength >= 0 && strength <= 1;
        });
    });
}
