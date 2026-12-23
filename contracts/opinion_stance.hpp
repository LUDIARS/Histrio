#pragma once
#include "experience.hpp"
#include "augur/contract_runtime.hpp"

namespace hi::contracts {
inline const auto opinion_stance_check = augur::post_only(
    [](const Vector& result, const Json&) { return std::ranges::all_of(result, [](double v) { return v >= -1 && v <= 1; }); });
}
