#pragma once
#include "experience.hpp"
#include "augur/contract_runtime.hpp"

namespace hi::contracts {
inline const auto evaluate_check = augur::post_only(
    [](const Json& result, const Json& request, const Catalogs&) {
        const auto items = request.at("items").size();
        return result.at("results").size() == request.at("personas").size()
            && std::ranges::all_of(result.at("results"), [&](const Json& row) {
                return row.size() == items && std::ranges::all_of(row, [](const Json& verdict) {
                    if (verdict.contains("undetermined")) return verdict.at("position") == 0;
                    const auto position = verdict.at("position").get<double>();
                    return std::abs(position) <= 1 && position <= verdict.at("lenient").get<double>()
                        && verdict.at("refusal").get<double>() >= 0 && verdict.at("refusal").get<double>() <= 1
                        && verdict.at("reasons").size() <= 2;
                });
            });
    });
}
