#pragma once

#include "experience.hpp"

namespace hi::tools {
/** 遊び手の施策 12 件を、直す前 (作り手の人格・8 関心・足し算だけ) と直した後で比べる。 */
Json player_report(const std::string& draw);
} // namespace hi::tools
