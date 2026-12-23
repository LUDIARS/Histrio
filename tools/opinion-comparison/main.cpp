// 人生脚本エンジンと経験エンジンへ同じ会話を渡し、意見の割れ方を比べて JSON で出す。
// 合否は付けない。仕組みを外した場合と、係数を振った場合の結果も一緒に出す。
// 引数: [母集団の名前] または --standpoint player [母集団の名前]
#include "experience.hpp"
#include "fixtures.hpp"
#include "player.hpp"

#include <iostream>
#include <map>
#include <set>

namespace {
using hi::Json;
constexpr int population = 300;
constexpr double leaning = .15;
using Grid = std::vector<std::vector<hi::Vector>>;  // [人格][会話] の立場 5 軸

const std::filesystem::path fixtures = std::filesystem::path(HI_TEST_DATA).parent_path() / "tests/fixtures/opinion";

std::string draw = "comparison";  // 母集団を引き直すときに引数で変える

Json persona(int index) { return {{"id", "p" + std::to_string(index)}, {"seed", draw + ":" + std::to_string(index)}}; }

Json messages_of(const Json& scenario, bool structured, bool reversed) {
    auto messages = scenario.at("messages").get<Json>();
    if (reversed) std::reverse(messages.begin(), messages.end());
    if (!structured) for (auto& message : messages) message.erase("claims");
    return messages;
}

Grid life_script(const Json& scenarios, bool reversed = false) {
    const auto patterns = hi::test::seed().at("patterns").get<Json>();
    Grid grid;
    for (int i = 0; i < population; ++i) {
        const auto profile = hi::derive_profile(persona(i));
        const auto pattern = *std::ranges::find_if(patterns, [&](const Json& p) { return p.at("id") == profile.at("script_pattern_id"); });
        auto& row = grid.emplace_back();
        for (const auto& scenario : scenarios) {
            const Json input{{"messages", messages_of(scenario, true, reversed)}};
            auto versioned = pattern;
            versioned["version"] = "comparison";
            row.push_back(hi::decision_record(persona(i), profile, versioned, input, {{"matrix", hi::test::roles()}}, 0)
                              .at("stance").get<hi::Vector>());
        }
    }
    return grid;
}

Grid experience(const Json& scenarios, const Json& catalog, bool structured = true, bool reversed = false) {
    Grid grid;
    for (int i = 0; i < population; ++i) {
        const auto constitution = hi::build_constitution(persona(i), catalog);
        const auto profile = hi::derive_profile(persona(i));
        auto& row = grid.emplace_back();
        for (const auto& scenario : scenarios) {
            const Json input{{"messages", messages_of(scenario, structured, reversed)}};
            row.push_back(hi::experience_record(persona(i), profile, constitution, catalog, input, {{"matrix", hi::test::roles()}}, 0)
                              .at("stance").get<hi::Vector>());
        }
    }
    return grid;
}

int side(double value) { return value > leaning ? 1 : value < -leaning ? -1 : 0; }

double changed(const Grid& a, const Grid& b) {
    int count = 0;
    int total = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
        for (std::size_t j = 0; j < a[i].size(); ++j, ++total) count += side(a[i][j][0]) != side(b[i][j][0]);
    return static_cast<double>(count) / total;
}

double reversed_sign(const Grid& a, const Grid& b) {
    int count = 0;
    int total = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
        for (std::size_t j = 0; j < a[i].size(); ++j, ++total) count += side(a[i][j][0]) * side(b[i][j][0]) < 0;
    return static_cast<double>(count) / total;
}

/** 賛否のばらつきを、人格の癖・会話の違い・両者の組み合わせへ分ける。 */
Json summary(const Grid& stances, const Json& scenarios) {
    const auto rows = stances.size();
    const auto columns = stances.front().size();
    std::vector<std::vector<double>> grid(rows, std::vector<double>(columns));
    std::set<std::vector<int>> stance_kinds;
    auto axes = Json::object();
    constexpr std::array names{"support", "act", "engage", "certainty", "focus"};
    for (std::size_t axis = 0; axis < names.size(); ++axis) {
        double spread = 0;
        for (std::size_t j = 0; j < columns; ++j) {
            double mean = 0;
            for (const auto& row : stances) mean += row[j][axis] / static_cast<double>(rows);
            for (const auto& row : stances) spread += std::pow(row[j][axis] - mean, 2) / static_cast<double>(rows * columns);
        }
        axes[names[axis]] = std::sqrt(spread);
    }
    for (std::size_t i = 0; i < rows; ++i) {
        std::vector<int> kind;
        for (std::size_t j = 0; j < columns; ++j) {
            grid[i][j] = stances[i][j][0];
            for (const auto value : stances[i][j]) kind.push_back(side(value));
        }
        stance_kinds.insert(kind);
    }
    std::vector<double> by_persona(rows);
    std::vector<double> by_topic(columns);
    double mean = 0;
    std::set<std::vector<int>> kinds;
    for (std::size_t i = 0; i < rows; ++i) {
        std::vector<int> kind;
        for (std::size_t j = 0; j < columns; ++j) {
            by_persona[i] += grid[i][j] / static_cast<double>(columns);
            by_topic[j] += grid[i][j] / static_cast<double>(rows);
            mean += grid[i][j] / static_cast<double>(rows * columns);
            kind.push_back(side(grid[i][j]));
        }
        kinds.insert(kind);
    }
    double person = 0;
    double topic = 0;
    double both = 0;
    for (std::size_t i = 0; i < rows; ++i) {
        for (std::size_t j = 0; j < columns; ++j) {
            person += std::pow(by_persona[i] - mean, 2);
            topic += std::pow(by_topic[j] - mean, 2);
            both += std::pow(grid[i][j] - by_persona[i] - by_topic[j] + mean, 2);
        }
    }
    const auto total = std::max(1e-12, person + topic + both);
    auto split = Json::object();
    for (std::size_t j = 0; j < columns; ++j) {
        std::array<int, 3> counts{};
        double spread = 0;
        for (const auto& row : grid) {
            ++counts[static_cast<std::size_t>(side(row[j]) + 1)];
            spread += std::pow(row[j] - by_topic[j], 2) / static_cast<double>(rows);
        }
        split[hi::field(scenarios.at(j), "id")] = {{"against", counts[0]}, {"undecided", counts[1]}, {"for", counts[2]},
                                                   {"mean", by_topic[j]}, {"sd", std::sqrt(spread)}};
    }
    return {{"distinct_opinion_sets", kinds.size()}, {"distinct_stance_sets", stance_kinds.size()},
            {"sd_between_personas", axes}, {"sd", std::sqrt(total / static_cast<double>(rows * columns))},
            {"variance_share", {{"persona", person / total}, {"topic", topic / total}, {"persona_x_topic", both / total}}},
            {"split", split}};
}

Json tuned(const Json& catalog, std::initializer_list<std::pair<const char*, double>> changes) {
    auto result = catalog;
    for (const auto& [key, value] : changes) result["tuning"][key] = value;
    return result;
}

Json extraction(const Json& catalog, const Json& labelled) {
    std::size_t truth = 0;
    std::size_t found = 0;
    int right = 0;
    int wrong_way = 0;
    int spurious = 0;
    int empty = 0;
    for (const auto& item : labelled) {
        std::map<std::string, int> expected;
        for (const auto& claim : item.at("claims")) expected[hi::field(claim, "concern")] = hi::field(claim, "direction") == "helps" ? 1 : -1;
        truth += expected.size();
        empty += expected.empty();
        const auto claims = hi::extract_claims({{"text", item.at("text")}}, catalog);
        found += claims.size();
        spurious += expected.empty() && !claims.empty();
        for (const auto& claim : claims) {
            const auto known = expected.find(hi::field(claim, "concern"));
            if (known == expected.end()) continue;
            (known->second == claim.at("direction").get<int>() ? right : wrong_way) += 1;
        }
    }
    return {{"sentences", labelled.size()}, {"labels", truth}, {"extracted", found}, {"correct", right},
            {"wrong_direction", wrong_way}, {"empty_sentences", empty}, {"claims_in_empty_sentences", spurious}};
}
}

int main(int argc, char** argv) {
    try {
        if (argc >= 3 && std::string_view(argv[1]) == "--standpoint" && std::string_view(argv[2]) == "player") {
            std::cout << hi::tools::player_report(argc > 3 ? argv[3] : draw).dump(2) << '\n';
            return 0;
        }
        if (argc == 2) draw = argv[1];
        const auto catalog = hi::review_concerns(hi::test::concerns());
        const auto document = hi::read_file(fixtures / "scenarios.ja.json");
        const auto scenarios = document.at("scenarios").get<Json>();
        const auto matched = document.at("matched").get<std::size_t>();
        const auto script = life_script(scenarios);
        const auto lived = experience(scenarios, catalog);
        const auto text_only = experience(scenarios, catalog, false);

        // 語の特徴が同じ会話どうしで、同じ人格の賛否が動くか。
        const auto moved = [&](const Grid& grid) {
            int count = 0;
            for (const auto& row : grid) {
                count += std::any_of(row.begin(), row.begin() + static_cast<std::ptrdiff_t>(matched),
                                     [&](const hi::Vector& stance) { return stance != row.front(); });
            }
            return static_cast<double>(count) / static_cast<double>(grid.size());
        };
        Json report{{"population", population}, {"draw", draw}, {"scenarios", scenarios.size()}, {"leaning_threshold", leaning},
                    {"life_script", summary(script, scenarios)}, {"experience", summary(lived, scenarios)},
                    {"experience_text_only", summary(text_only, scenarios)},
                    {"same_words_different_content", {{"life_script", moved(script)}, {"experience", moved(lived)}}},
                    {"reversed_order", {{"life_script_changed", changed(script, life_script(scenarios, true))},
                                        {"experience_changed", changed(lived, experience(scenarios, catalog, true, true))}}},
                    {"text_only_vs_structured", {{"changed", changed(lived, text_only)}, {"opposite", reversed_sign(lived, text_only)}}},
                    {"extraction", extraction(catalog, hi::read_file(fixtures / "claims-blind.ja.json"))}};

        const auto& tuning = catalog.at("tuning");
        const auto value = [&](const char* key) { return tuning.at(key).get<double>(); };
        const auto compare = [&](const Json& variant) {
            const auto grid = experience(scenarios, variant);
            const auto s = summary(grid, scenarios);
            return Json{{"changed", changed(lived, grid)}, {"opposite", reversed_sign(lived, grid)}, {"sd", s.at("sd")},
                        {"persona_x_topic", s.at("variance_share").at("persona_x_topic")},
                        {"distinct_opinion_sets", s.at("distinct_opinion_sets")},
                        {"order_changed", changed(grid, experience(scenarios, variant, true, true))}};
        };
        // 得と痛い目を同じ扱いにする。関心の平均の強さが元と大きく変わらない率にそろえる。
        const auto even = (value("loss_rate") + value("gain_rate")) / 2 * (1 + value("carryover")) / 2;
        report["ablation"] = {
            {"no_experience", compare(tuned(catalog, {{"loss_rate", 0}, {"gain_rate", 0}}))},
            {"no_mutual_adjustment", compare(tuned(catalog, {{"feedback", 0}}))},
            {"no_inertia", compare(tuned(catalog, {{"inertia", 0}}))},
            {"no_loss_gain_difference", compare(tuned(catalog, {{"loss_rate", even}, {"gain_rate", even}, {"carryover", 1}}))},
            {"no_change_reaction", compare(tuned(catalog, {{"change_evidence", 0}}))}};
        for (const auto* key : {"base_care", "loss_rate", "gain_rate", "carryover", "gain", "feedback", "inertia", "change_evidence"}) {
            for (const auto scale : {.6, 1.4}) {
                const auto limit = std::string_view(key) == "gain" ? 10. : 1.;
                const auto grid = experience(scenarios, tuned(catalog, {{key, std::min(limit, value(key) * scale)}}));
                report["sensitivity"][key][scale < 1 ? "-40%" : "+40%"] = {{"changed", changed(lived, grid)}, {"opposite", reversed_sign(lived, grid)}};
            }
        }
        std::cout << report.dump(2) << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
