// 遊び手の人格と、門前払い・裏切りの別扱いの比較。題材と印は、式を見ていない書き手が作った。
#include "player.hpp"

#include "fixtures.hpp"

#include <map>
#include <set>

namespace hi::tools {
namespace {
constexpr int population = 300;
constexpr double leaning = .15;

struct Verdict {
    double position;
    double refusal;
    std::string lead;
};
using Grid = std::vector<std::vector<Verdict>>;  // [人格][施策]

int side(double value) { return value > leaning ? 1 : value < -leaning ? -1 : 0; }

/** 施策ごとの論点。label は関心の印の欄。severity を外すと、全部が普通の良し悪しになる。 */
Json claims_of(const Json& policies, const char* label, bool severity) {
    auto result = Json::array();
    for (const auto& policy : policies) {
        auto claims = Json::array();
        for (const auto& effect : policy.at("effects")) {
            if (field(effect, label) == "none") continue;
            Json claim{{"concern", effect.at(label)}, {"direction", effect.at("direction")}, {"strength", effect.at("strength")}};
            if (severity) claim["severity"] = effect.at("severity");
            claims.push_back(std::move(claim));
        }
        result.push_back(std::move(claims));
    }
    return result;
}

Grid ask(const Json& catalog, const Json& topics, const std::string& draw) {
    Grid grid;
    for (int i = 0; i < population; ++i) {
        const auto formed = build_constitution({{"id", "p"}, {"seed", draw + ":" + std::to_string(i)},
                                                {"standpoint", standpoint_of(catalog)}}, catalog);
        auto& row = grid.emplace_back();
        for (const auto& topic : topics) {
            const auto claims = extract_claims({{"text", "施策"}, {"claims", topic}}, catalog);
            const auto opinion = form_opinion(formed, nullptr, Json::array({claims}));
            const auto& reasons = opinion.at("reasons");
            row.push_back({opinion.at("position").get<double>(), opinion.value("refusal", 0.),
                           reasons.empty() ? "" : field(reasons.at(0), "concern")});
        }
    }
    return grid;
}

template <class Differs>
double share(const Grid& a, const Grid& b, const std::set<std::size_t>& topics, Differs differs) {
    int count = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
        for (const auto j : topics) count += differs(a[i][j], b[i][j]);
    return static_cast<double>(count) / static_cast<double>(a.size() * topics.size());
}

/** 賛成の人の割合 − 反対の人の割合 (ポイント)。 */
double balance(const Grid& grid, std::size_t topic) {
    int sum = 0;
    for (const auto& row : grid) sum += side(row[topic].position);
    return 100. * sum / static_cast<double>(grid.size());
}

/** 1 組あたり平均どれだけ違うか (大きさ)。 */
double drift(const Grid& a, const Grid& b, const std::set<std::size_t>& topics, double Verdict::* part) {
    double sum = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
        for (const auto j : topics) sum += std::abs(a[i][j].*part - b[i][j].*part);
    return sum / static_cast<double>(a.size() * topics.size());
}

double strong(const Grid& grid, const std::set<std::size_t>& topics) {
    int count = 0;
    for (const auto& row : grid)
        for (const auto j : topics) count += row[j].refusal >= .5;
    return static_cast<double>(count) / static_cast<double>(grid.size() * topics.size());
}

Json shape(const Grid& grid) {
    std::set<std::vector<int>> kinds;
    std::array<int, 3> sides{};
    std::map<std::string, int> leads;
    double spread = 0;
    const auto columns = grid.front().size();
    for (const auto& row : grid) {
        std::vector<int> kind;
        for (const auto& verdict : row) {
            kind.push_back(side(verdict.position));
            ++sides[static_cast<std::size_t>(kind.back() + 1)];
            ++leads[verdict.lead];
        }
        kinds.insert(std::move(kind));
    }
    for (std::size_t j = 0; j < columns; ++j) {
        double mean = 0;
        for (const auto& row : grid) mean += row[j].position / static_cast<double>(grid.size());
        for (const auto& row : grid) spread += std::pow(row[j].position - mean, 2) / static_cast<double>(grid.size() * columns);
    }
    const auto total = static_cast<double>(grid.size() * columns);
    return {{"distinct_opinion_sets", kinds.size()}, {"sd_between_personas", std::sqrt(spread)},
            {"against", sides[0] / total}, {"undecided", sides[1] / total}, {"for", sides[2] / total}, {"leading_concern", leads}};
}

Json tuned(Json catalog, std::initializer_list<std::pair<const char*, double>> changes) {
    for (const auto& [key, value] : changes) catalog["tuning"][key] = value;
    return catalog;
}
}

Json player_report(const std::string& draw) {
    const auto known = hi::test::catalogs();
    const auto& maker = known.at("maker");
    const auto& player = known.at("player");
    const auto policies = read_file(std::filesystem::path(HI_TEST_DATA).parent_path()
                                    / "tests/fixtures/opinion/player-policies.ja.json").at("policies").get<Json>();
    std::set<std::size_t> every;
    std::set<std::size_t> severe;
    std::map<std::string, int> labelled;
    std::map<std::string, int> labelled_of_8;
    int sentences = 0;
    for (std::size_t j = 0; j < policies.size(); ++j) {
        every.insert(j);
        for (const auto& effect : policies.at(j).at("effects")) {
            ++sentences;
            ++labelled[field(effect, "concern")];
            ++labelled_of_8[field(effect, "concern_of_8")];
            if (field(effect, "severity") != "ordinary") severe.insert(j);
        }
    }
    const auto topics = claims_of(policies, "concern", true);
    const auto added = claims_of(policies, "concern", false);
    const auto topics_of_8 = claims_of(policies, "concern_of_8", true);

    const auto before = ask(maker, claims_of(policies, "concern_of_8", false), draw);
    const auto after = ask(player, topics, draw);
    const auto sides_differ = [](const Verdict& a, const Verdict& b) { return side(a.position) != side(b.position); };
    const auto opposite = [](const Verdict& a, const Verdict& b) { return side(a.position) * side(b.position) < 0; };
    const auto leads_differ = [](const Verdict& a, const Verdict& b) { return a.lead != b.lead; };

    const auto without_experience = [](const Json& catalog) { return tuned(catalog, {{"loss_rate", 0}, {"gain_rate", 0}}); };
    auto blank_player = without_experience(player);
    auto no_scar = player;
    for (auto& episode : no_scar["episodes"]) episode.erase("once");
    for (auto& episode : blank_player["episodes"]) episode.erase("once");
    const auto blank_before = ask(without_experience(maker), claims_of(policies, "concern_of_8", false), draw);
    const auto blank_after = ask(blank_player, topics, draw);

    const auto removed = [&](const Grid& grid) {
        auto by_policy = Json::object();
        double sum = 0;
        double largest = 0;
        for (const auto j : severe) {
            const auto shift = balance(after, j) - balance(grid, j);
            by_policy[field(policies.at(j), "id")] = {{"with", balance(after, j)}, {"without", balance(grid, j)}};
            sum += shift;
            largest = std::max(largest, std::abs(shift));
        }
        return Json{{"side_changed", share(after, grid, severe, sides_differ)}, {"opposite", share(after, grid, severe, opposite)},
                    {"mean_position_change", drift(after, grid, severe, &Verdict::position)},
                    {"mean_refusal_change", drift(after, grid, severe, &Verdict::refusal)},
                    {"strong_refusal", {{"with", strong(after, severe)}, {"without", strong(grid, severe)}}},
                    {"mean_balance_shift", sum / static_cast<double>(severe.size())}, {"largest_balance_shift", largest},
                    {"balance", by_policy}};
    };
    auto tail = Json::object();
    for (const auto j : severe) tail[field(policies.at(j), "id")] = strong(after, {j});

    Json report{{"population", population}, {"draw", draw}, {"policies", policies.size()}, {"policies_with_severity", severe.size()},
                {"coverage", {{"sentences", sentences}, {"labels_13", labelled}, {"labels_8", labelled_of_8}}},
                {"before", shape(before)}, {"after", shape(after)},
                // 直す前から後へ、1 つずつ替える。
                {"steps", {{"player_personas_8_labels", shape(ask(player, claims_of(policies, "concern_of_8", false), draw))},
                           {"player_personas_13_labels", shape(ask(player, added, draw))}}},
                {"before_without_experience", shape(blank_before)}, {"after_without_experience", shape(blank_after)},
                {"side_moved_by_experience", {{"before", share(before, blank_before, every, sides_differ)},
                                              {"after", share(after, blank_after, every, sides_differ)}}},
                {"before_vs_after", {{"side_changed", share(before, after, every, sides_differ)}, {"opposite", share(before, after, every, opposite)}}},
                {"labels_13_vs_8_same_players", {
                    {"side_changed", share(after, ask(player, topics_of_8, draw), every, sides_differ)},
                    {"leading_reason_changed", share(after, ask(player, topics_of_8, draw), every, leads_differ)}}},
                {"without_refusal", removed(ask(player, added, draw))}, {"without_scar", removed(ask(no_scar, topics, draw))},
                {"strong_refusal", tail}};
    for (const auto* key : {"base_care", "loss_rate", "gain_rate", "carryover", "gain", "feedback", "inertia"}) {
        for (const auto scale : {.6, 1.4}) {
            const auto value = player.at("tuning").at(key).get<double>() * scale;
            const auto grid = ask(tuned(player, {{key, std::min(std::string_view(key) == "gain" ? 10. : 1., value)}}), topics, draw);
            report["sensitivity"][key][scale < 1 ? "-40%" : "+40%"] = {{"changed", share(after, grid, every, sides_differ)},
                                                                     {"opposite", share(after, grid, every, opposite)}};
        }
    }
    return report;
}
} // namespace hi::tools
