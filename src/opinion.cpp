#include "experience.hpp"

#include <map>
#include <vector>
#include "augur/contract_runtime.hpp" /* augur-inject:import:ec71d56a */
#include "../contracts/opinion.hpp" /* augur-inject:contract-predicate:8ef0d2c2 */
#include "../contracts/opinion_stance.hpp" /* augur-inject:contract-predicate:a45719e3 */

namespace hi {
namespace {
struct Argument {
    int direction;
    double care;
    double evidence;
    double acceptance = .5;
    double weight() const { return care * evidence; }
};
using Arguments = std::map<std::pair<std::string, int>, Argument>;

struct Dynamics {
    double gain;
    double feedback;
    double inertia;
};

/** 論点の採否と賛否を、互いに合うところまで動かす。採った論点が賛否を動かし、賛否が論点の採り方を動かす。 */
double settle(Arguments& arguments, double position, const Dynamics& d) {
    const auto before = position;
    for (int step = 0; step < 256; ++step) {
        double drive = 0;
        for (auto& [_, argument] : arguments) {
            argument.acceptance = std::clamp(.5 + .5 * d.feedback * argument.direction * position, 0., 1.);
            drive += argument.direction * argument.weight() * argument.acceptance;
        }
        const auto next = position + .5 * (std::tanh(d.gain * drive + d.inertia * before) - position);
        const bool settled = std::abs(next - position) < 1e-12;
        position = next;
        if (settled) break;
    }
    return position;
}

const Json& concern_of(const Json& constitution, std::string_view id) {
    for (const auto& concern : constitution.at("concerns")) {
        if (concern.at("id").get_ref<const std::string&>() == id) return concern;
    }
    throw InputError("unknown concern");
}

double care_for(const Json& concern, int direction) {
    return concern.at(direction > 0 ? "seek" : "guard").get<double>();
}

Json describe(const Json& constitution, const Arguments& arguments, double position) {
    std::vector<std::pair<double, Json>> ranked;
    double helps = 0;
    double harms = 0;
    double untouched = 1;
    double others = 0;
    auto list = Json::array();
    auto discounted = Json::array();
    for (const auto& [key, argument] : arguments) {
        const auto& concern = concern_of(constitution, key.first);
        const auto pull = argument.weight() * argument.acceptance;
        (argument.direction > 0 ? helps : harms) += pull;
        untouched *= 1 - argument.weight();
        if (concern.at("serves_others").get<bool>()) others += pull;
        list.push_back({{"concern", key.first}, {"direction", key.second}, {"evidence", argument.evidence},
                        {"care", argument.care}, {"acceptance", argument.acceptance}});
        Json reason{{"concern", key.first}, {"label", concern.at("label")},
                    {"effect", argument.direction > 0 ? "helps" : "harms"}, {"pull", pull}};
        if (!field(concern, "note").empty()) reason["experience"] = concern.at("note");
        if (argument.direction * position < -.15 && argument.weight() >= .1) discounted.push_back(concern.at("label"));
        ranked.emplace_back(pull, std::move(reason));
    }
    std::ranges::stable_sort(ranked, std::ranges::greater{}, &std::pair<double, Json>::first);
    auto reasons = Json::array();
    for (std::size_t i = 0; i < ranked.size() && i < 3; ++i) reasons.push_back(std::move(ranked[i].second));
    const auto total = helps + harms;
    return {{"position", position}, {"conflict", total > 0 ? 2 * std::min(helps, harms) / total : 0.},
            {"stake", 1 - untouched}, {"others", total > 0 ? others / total : 0.}, {"arguments", list},
            {"reasons", reasons}, {"discounted", discounted}};
}
}

Json form_opinion(const Json& constitution, const Json& previous, const Json& batches) { return ::augur::invoke_observed(::augur::ContractSpec{"C-24", "1a7caeec", "src/opinion.cpp:83"}, hi::contracts::opinion_check, [&]() -> Json { /* augur-inject:contract-wrap:1a7caeec */
    const auto& tuning = constitution.at("tuning");
    const auto rigidity = constitution.at("rigidity").get<double>();
    const Dynamics dynamics{tuning.at("gain").get<double>(),
                            tuning.at("feedback").get<double>() * (.5 + .5 * rigidity),
                            tuning.at("inertia").get<double>() * rigidity};
    Arguments arguments;
    double position = 0;
    if (!previous.is_null()) {
        position = previous.at("position").get<double>();
        for (const auto& known : previous.at("arguments")) {
            const auto id = field(known, "concern");
            const auto direction = known.at("direction").get<int>();
            arguments.emplace(std::pair{id, direction},
                              Argument{direction, care_for(concern_of(constitution, id), direction),
                                       known.at("evidence").get<double>(), known.at("acceptance").get<double>()});
        }
    }
    for (const auto& batch : batches) {
        for (const auto& claim : batch) {
            const auto id = field(claim, "concern");
            const auto direction = claim.at("direction").get<int>();
            auto& argument = arguments.try_emplace({id, direction},
                Argument{direction, care_for(concern_of(constitution, id), direction), 0.}).first->second;
            const auto strength = claim.at("strength").get<double>();
            // 同じ論点の繰り返しは頭打ちになる。変更そのものへの構え (floor) は積み上がらない。
            argument.evidence = claim.value("floor", false) ? std::max(argument.evidence, strength)
                                                            : 1 - (1 - argument.evidence) * (1 - strength);
        }
        if (!batch.empty()) position = settle(arguments, position, dynamics);
    }
    return describe(constitution, arguments, position);
}, constitution, previous, batches); /* augur-inject:contract-end:1a7caeec */ }

Vector opinion_stance(const Json& opinion) { return ::augur::invoke_observed(::augur::ContractSpec{"C-25", "1ca4bf66", "src/opinion.cpp:117"}, hi::contracts::opinion_stance_check, [&]() -> Vector { /* augur-inject:contract-wrap:1ca4bf66 */
    const auto position = opinion.at("position").get<double>();
    const auto conflict = opinion.at("conflict").get<double>();
    const auto stake = opinion.at("stake").get<double>();
    const auto others = opinion.at("others").get<double>();
    Vector stance{position, position * (1 - conflict) - .3 * conflict, 1.2 * stake - .2,
                  std::abs(position) - conflict, stake * (2 * others - 1)};
    std::ranges::transform(stance, stance.begin(), [](double value) { return std::clamp(value, -1., 1.); });
    return stance;
}, opinion); /* augur-inject:contract-end:1ca4bf66 */ }

Json experience_frame(const Json& constitution, const Json& opinion) {
    const auto quote = [](const Json& label) { return "「" + label.get<std::string>() + "」"; };
    const auto& reasons = opinion.at("reasons");
    const auto position = opinion.at("position").get<double>();
    std::string healthy;
    std::string stress;
    if (reasons.empty()) {
        const auto& concerns = constitution.at("concerns");
        const auto dearest = std::ranges::max_element(concerns, {}, [](const Json& concern) {
            return concern.at("seek").get<double>() + concern.at("guard").get<double>();
        });
        healthy = "まだ賛否を決める材料が無い。" + quote(dearest->at("label")) + "への影響を一つ尋ねる";
        stress = healthy;
    } else {
        const auto lead = position >= 0 ? "helps" : "harms";
        const auto main = std::ranges::find_if(reasons, [&](const Json& reason) { return field(reason, "effect") == lead; });
        const auto& reason = main == reasons.end() ? reasons.at(0) : *main;
        const auto topic = quote(reason.at("label"));
        const bool helps = field(reason, "effect") == "helps";
        healthy = topic + (helps ? "が良くなる点" : "が損なわれる点") + "を重く見て、"
                + (position > .15 ? "賛成寄り" : position < -.15 ? "慎重寄り" : "まだ迷っている");
        if (!opinion.at("discounted").empty()) healthy += "。" + quote(opinion.at("discounted").at(0)) + "の話は軽く見ている";
        stress = healthy + "。言い切る前に裏付けを一つ確認する";
    }
    // 固い人格は押されると根拠付きで言い返し、動きやすい人格は一歩引く。
    const bool rigid = constitution.at("rigidity").get<double>() >= .45;
    return {{"id", experience_engine}, {"version", constitution.at("catalog_version")}, {"namespace", "shared"},
            {"label", "経験整合"}, {"healthy", healthy}, {"stress", stress},
            {"stress_quadrant", rigid ? "I+U-" : "I-U+"}, {"base", Vector{}}, {"reactions", Json::object()}};
}

Json experience_record(const Json& persona, const Json& profile, const Json& constitution, const Json& catalog,
                       const Json& input, const Json& settings, int stress_turns) {
    const auto messages = input.value("messages", Json::array());
    const auto signals = classify(messages, field(input, "event"));
    auto batches = Json::array();
    for (const auto& message : messages) {
        auto claims = extract_claims(message, catalog);
        if (classify(Json::array({message}), "").features.at("proposal").get<int>() > 0) {
            // 提案は、中身を聞く前でも「変わること」自体の良し悪しを含む。
            const auto evidence = constitution.at("tuning").at("change_evidence");
            for (const auto& [concern, direction] : {std::pair{"novelty", 1}, std::pair{"continuity", -1}}) {
                if (std::ranges::any_of(catalog.at("concerns"), [&](const Json& known) { return field(known, "id") == concern; }))
                    claims.push_back({{"concern", concern}, {"direction", direction}, {"strength", evidence}, {"floor", true}});
            }
        }
        batches.push_back(std::move(claims));
    }
    const auto previous = settings.value("previous_opinion", Json{});
    const auto opinion = form_opinion(constitution, previous, batches);
    auto record = conclude_decision(persona, profile, experience_frame(constitution, opinion), input, settings, stress_turns,
                                    signals, opinion_stance(opinion));
    record["opinion_engine"] = experience_engine;
    record["script_pattern_id"] = nullptr;
    record["script_pattern_version"] = nullptr;
    record["opinion"] = opinion;
    record["reason"]["constitution"] = constitution;
    record["reason"]["previous_opinion"] = previous;
    record["reason"]["claims"] = batches;
    record["reason"]["pattern"] = experience_frame(constitution, opinion);
    return record;
}
} // namespace hi
