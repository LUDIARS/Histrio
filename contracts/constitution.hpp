#pragma once
#include "experience.hpp"
#include "augur/contract_runtime.hpp"

namespace hi::contracts {
inline const auto constitution_check = augur::post_only(
    [](const Json& result, const Json&, const Json& catalog, const Json&) {
        const auto unit = [](const Json& value) { return value.get<double>() >= 0 && value.get<double>() <= 1; };
        return unit(result.at("rigidity")) && !result.at("episodes").empty()
            && result.at("concerns").size() == catalog.at("concerns").size()
            && std::ranges::all_of(result.at("concerns"), [&](const Json& concern) {
                return unit(concern.at("seek")) && unit(concern.at("guard")) && (!concern.contains("scar") || unit(concern.at("scar")));
            });
    });
}
