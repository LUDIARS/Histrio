#include "experience.hpp"

#include <set>
#include "augur/contract_runtime.hpp" /* augur-inject:import:e7bd5a15 */
#include "../contracts/evaluate.hpp" /* augur-inject:contract-predicate:556ad358 */

namespace hi {
namespace {
constexpr std::size_t max_personas = 32;
constexpr std::size_t max_items = 32;
constexpr std::size_t max_pairs = 512;
constexpr std::size_t max_claims = 16;
constexpr std::size_t max_reasons = 2;

/** どこが不正かを添えて投げ直す。中身の文字列は入れない。 */
template <class Action>
auto located(const std::string& place, Action&& action) {
    try {
        return action();
    } catch (const InputError& error) {
        throw InputError(std::string(error.what()) + " (" + place + ")");
    } catch (const Json::exception&) {
        throw InputError("invalid document (" + place + ")");
    }
}

std::string at(std::string_view list, std::size_t index) {
    return std::string(list) + "[" + std::to_string(index) + "]";
}

const Json& listed(const Json& request, const char* key, std::size_t limit) {
    if (!request.contains(key) || !request.at(key).is_array() || request.at(key).empty() || request.at(key).size() > limit)
        throw InputError(std::string("expected 1 to ") + std::to_string(limit) + " " + key);
    return request.at(key);
}

std::string unique_key(const Json& entry, std::set<std::string>& seen) {
    if (!entry.is_object()) throw InputError("expected an object");
    auto key = required_string(entry, "key");
    check_key(key);
    if (!seen.insert(key).second) throw InputError("duplicate key");
    return key;
}

Json formed_persona(const Json& persona, const Catalogs& catalogs) {
    // 保存された状態に依ると同じ要求が同じ結果にならないので、登録済みの人格は指せない。
    if (persona.contains("id") || persona.contains("persona_id")) throw InputError("registered personas are not accepted");
    if (field(persona, "opinion_engine", std::string(experience_engine)) != experience_engine)
        throw InputError("only the experience engine can be evaluated");
    if (field(persona, "seed").empty() && persona.value("episodes", Json::array()).empty())
        throw InputError("expected a seed or episodes");
    return build_constitution(persona, catalog_for(catalogs, standpoint_of(persona)));
}

Json summary(const std::string& key, const Json& formed) {
    auto concerns = Json::array();
    for (const auto& concern : formed.at("concerns")) {
        Json entry{{"id", concern.at("id")}, {"seek", concern.at("seek")}, {"guard", concern.at("guard")}};
        if (concern.contains("scar")) entry["scar"] = concern.at("scar");
        concerns.push_back(std::move(entry));
    }
    Json result{{"key", key}, {"standpoint", standpoint_of(formed)}, {"source", formed.at("source")},
                {"rigidity", formed.at("rigidity")}, {"concerns", concerns}};
    // 書かれた経験は呼び出し側が持っている。seed から選んだ経験だけを返す。
    if (field(formed, "source") == "seed") result["episodes"] = formed.at("episodes");
    return result;
}

std::optional<std::size_t> strongest_episode(const Json& formed, std::string_view concern) {
    std::optional<std::size_t> best;
    const auto& episodes = formed.at("episodes");
    for (std::size_t i = 0; i < episodes.size(); ++i) {
        if (field(episodes.at(i), "concern") != concern) continue;
        if (!best || episodes.at(i).at("intensity").get<double>() > episodes.at(*best).at("intensity").get<double>()) best = i;
    }
    return best;
}

Json verdict(const Json& formed, const Json& claims) {
    if (claims.empty()) return {{"undetermined", true}, {"position", 0}, {"reasons", Json::array()}};
    const auto opinion = form_opinion(formed, nullptr, Json::array({claims}));
    auto reasons = Json::array();
    for (const auto& reason : opinion.at("reasons")) {
        if (reasons.size() == max_reasons) break;
        Json entry{{"concern", reason.at("concern")}, {"effect", reason.at("effect")}, {"pull", reason.at("pull")}};
        if (const auto episode = strongest_episode(formed, field(reason, "concern"))) entry["episode"] = *episode;
        if (reason.contains("refused")) entry["refused"] = true;
        reasons.push_back(std::move(entry));
    }
    return {{"position", opinion.at("position")}, {"lenient", opinion.value("lenient", opinion.at("position").get<double>())},
            {"refusal", opinion.value("refusal", 0.)}, {"conflict", opinion.at("conflict")}, {"stake", opinion.at("stake")},
            {"reasons", reasons}};
}
}

Json evaluate(const Json& request, const Catalogs& catalogs) { return ::augur::invoke_observed(::augur::ContractSpec{"C-26", "f855a60c", "src/evaluate.cpp:94"}, hi::contracts::evaluate_check, [&]() -> Json { /* augur-inject:contract-wrap:f855a60c */
    const auto& given_personas = listed(request, "personas", max_personas);
    const auto& given_items = listed(request, "items", max_items);
    if (given_personas.size() * given_items.size() > max_pairs)
        throw InputError("expected at most " + std::to_string(max_pairs) + " persona and item pairs");

    auto used = Json::object();
    auto personas = Json::array();
    std::vector<Json> formed;
    std::set<std::string> keys;
    for (std::size_t i = 0; i < given_personas.size(); ++i) {
        located(at("personas", i), [&] {
            const auto key = unique_key(given_personas.at(i), keys);
            formed.push_back(formed_persona(given_personas.at(i), catalogs));
            personas.push_back(summary(key, formed.back()));
            used[standpoint_of(formed.back())] = formed.back().at("catalog_version");
        });
    }

    auto items = Json::array();
    // 立場ごとに関心の一覧が違うので、論点は使う立場の全部で確かめる。
    std::vector<std::map<std::string, Json>> claims(given_items.size());
    keys.clear();
    for (std::size_t i = 0; i < given_items.size(); ++i) {
        const auto place = at("items", i);
        const auto& given = given_items.at(i);
        const auto key = located(place, [&] {
            auto name = unique_key(given, keys);
            // 本文の読み取りは外れやすい。読めなかった 0 を「どちらでもない」に混ぜさせない。
            if (given.contains("text")) throw InputError("text is not read here; expected claims");
            if (!given.contains("claims") || !given.at("claims").is_array() || given.at("claims").size() > max_claims)
                throw InputError("expected at most " + std::to_string(max_claims) + " claims");
            return name;
        });
        const auto& listed_claims = given.at("claims");
        for (const auto& [standpoint, _] : used.items()) {
            auto reviewed = Json::array();
            for (std::size_t j = 0; j < listed_claims.size(); ++j)
                reviewed.push_back(located(place + "." + at("claims", j), [&] {
                    return review_claim(listed_claims.at(j), catalog_for(catalogs, standpoint));
                }));
            claims[i].emplace(standpoint, std::move(reviewed));
        }
        const auto& any = claims[i].begin()->second;
        const bool one_sided = !any.empty() && std::ranges::all_of(any, [&](const Json& claim) {
            return claim.at("direction") == any.at(0).at("direction");
        });
        items.push_back({{"key", key}, {"one_sided", one_sided}});
    }

    auto results = Json::array();
    for (const auto& persona : formed) {
        auto row = Json::array();
        for (const auto& by_standpoint : claims) row.push_back(verdict(persona, by_standpoint.at(standpoint_of(persona))));
        results.push_back(std::move(row));
    }
    return {{"engine", experience_engine}, {"catalogs", used}, {"personas", personas}, {"items", items}, {"results", results}};
}, request, catalogs); /* augur-inject:contract-end:f855a60c */ }

Json list_concerns(std::string_view standpoint, const Catalogs& catalogs) {
    const auto found = catalogs.find(std::string(standpoint));
    if (found == catalogs.end()) return {};
    auto concerns = Json::array();
    for (const auto& concern : found->second.at("concerns")) {
        Json entry{{"id", concern.at("id")}, {"label", concern.at("label")}};
        if (concern.contains("meaning")) entry["meaning"] = concern.at("meaning");
        concerns.push_back(std::move(entry));
    }
    return {{"standpoint", standpoint}, {"version", found->second.at("version")}, {"concerns", concerns},
            {"severities", severities}};
}
} // namespace hi
