#include "experience.hpp"

#include <set>
#include "augur/contract_runtime.hpp" /* augur-inject:import:f3b3c772 */
#include "../contracts/constitution.hpp" /* augur-inject:contract-predicate:62f922eb */

namespace hi {
namespace {
constexpr std::size_t max_episodes = 32;
constexpr std::size_t max_note = 600;

double unit(const Json& object, std::string_view key) {
    const auto it = object.find(std::string(key));
    if (it == object.end() || !it->is_number()) throw InputError("expected a number between 0 and 1");
    const auto value = it->get<double>();
    if (!std::isfinite(value) || value < 0 || value > 1) throw InputError("expected a number between 0 and 1");
    return value;
}

void review_words(const Json& words, std::size_t limit) {
    if (!words.is_array() || words.size() > limit) throw InputError("invalid cue list");
    for (const auto& word : words) {
        if (!word.is_string() || word.get_ref<const std::string&>().empty()
            || word.get_ref<const std::string&>().size() > 96) throw InputError("invalid cue");
    }
}

/** 印は true のときだけ残す。書かれていない経験は、印が無かったころと同じ形のままにする。 */
bool marked(const Json& object, const char* key) {
    if (!object.contains(key)) return false;
    if (!object.at(key).is_boolean()) throw InputError("expected a boolean mark");
    return object.at(key).get<bool>();
}

Json review_episode(const Json& episode, const std::set<std::string>& concerns) {
    if (!episode.is_object()) throw InputError("expected an episode object");
    const auto concern = required_string(episode, "concern");
    if (!concerns.contains(concern)) throw InputError("unknown concern in episode");
    const auto outcome = required_string(episode, "outcome");
    if (outcome != "gain" && outcome != "loss") throw InputError("episode outcome must be gain or loss");
    const auto note = field(episode, "note");
    if (note.size() > max_note) throw InputError("episode note too long");
    Json reviewed{{"concern", concern}, {"outcome", outcome}, {"intensity", unit(episode, "intensity")}, {"note", note}};
    if (marked(episode, "once")) {
        if (outcome != "loss") throw InputError("only a loss can happen once and for all");
        reviewed["once"] = true;
    }
    return reviewed;
}

std::set<std::string> concern_ids(const Json& catalog) {
    std::set<std::string> ids;
    for (const auto& concern : catalog.at("concerns")) ids.insert(required_string(concern, "id"));
    return ids;
}

Json seeded_episodes(const Json& persona, const Json& catalog) {
    const auto seed = persona.contains("seed") ? field(persona, "seed") : required_string(persona, "id");
    auto pool = catalog.at("episodes").get<Json>();
    auto chosen = Json::array();
    const auto range = catalog.value("seeded", Json{{"min", 3}, {"max", 5}, {"salt", ""}});
    const auto fewest = range.at("min").get<std::uint64_t>();
    const auto salted = seed + ":" + field(range, "salt");
    const auto count = fewest + stable_hash(salted + "episodes") % (range.at("max").get<std::uint64_t>() - fewest + 1);
    for (std::size_t i = 0; i < count && !pool.empty(); ++i) {
        const auto index = stable_hash(salted + "episode:" + std::to_string(i)) % pool.size();
        chosen.push_back(pool.at(index));
        pool.erase(index);
    }
    return chosen;
}
}

std::string_view opinion_engine(const Json& persona) {
    const auto engine = field(persona, "opinion_engine", std::string(life_script_engine));
    if (engine == life_script_engine) return life_script_engine;
    if (engine == experience_engine) return experience_engine;
    throw InputError("unknown opinion engine");
}

std::string standpoint_of(const Json& document) {
    if (!document.contains("standpoint")) return std::string(maker_standpoint);
    const auto standpoint = required_string(document, "standpoint");
    if (standpoint != maker_standpoint && standpoint != player_standpoint) throw InputError("unknown standpoint");
    return standpoint;
}

const Json& catalog_for(const Catalogs& catalogs, std::string_view standpoint) {
    const auto found = catalogs.find(std::string(standpoint));
    if (found == catalogs.end()) throw InputError("the experience engine requires a concern catalog");
    return found->second;
}

Catalogs review_catalogs(const std::vector<Json>& documents) {
    Catalogs catalogs;
    for (const auto& document : documents) {
        auto reviewed = review_concerns(document);
        for (const auto& [_, known] : catalogs)
            if (field(known, "version") == field(reviewed, "version")) throw InputError("duplicate concern catalog version");
        if (!catalogs.emplace(standpoint_of(reviewed), std::move(reviewed)).second)
            throw InputError("duplicate concern catalog standpoint");
    }
    return catalogs;
}

Json review_concerns(const Json& catalog) {
    check_key(required_string(catalog, "version"));
    (void)standpoint_of(catalog);
    const auto& concerns = catalog.at("concerns");
    if (!concerns.is_array() || concerns.empty() || concerns.size() > 32) throw InputError("expected concerns");
    std::set<std::string> ids;
    for (const auto& concern : concerns) {
        const auto id = required_string(concern, "id");
        check_key(id);
        if (!ids.insert(id).second) throw InputError("duplicate concern");
        if (required_string(concern, "label").size() > 96) throw InputError("concern label too long");
        if (field(concern, "meaning").size() > 200) throw InputError("concern meaning too long");
        if (!concern.at("serves_others").is_boolean()) throw InputError("serves_others must be boolean");
        review_words(concern.at("helps"), 128);
        review_words(concern.at("harms"), 128);
        const auto& quantities = concern.at("quantities");
        if (!quantities.is_array() || quantities.size() > 64) throw InputError("invalid quantities");
        for (const auto& quantity : quantities) {
            if (required_string(quantity, "text").size() > 96) throw InputError("invalid quantity");
            const auto effect = required_string(quantity, "effect");
            if (effect != "help_if_up" && effect != "harm_if_up" && effect != "harm_if_present")
                throw InputError("invalid quantity effect");
        }
    }
    for (const auto* key : {"up", "down", "negations", "negation_exceptions", "status_quo", "hedges", "data", "examples"})
        review_words(catalog.at("markers").at(key), 128);
    for (const auto* key : {"data", "example", "assertion", "hedge"}) (void)unit(catalog.at("evidence"), key);
    const auto& tuning = catalog.at("tuning");
    for (const auto* key : {"base_care", "loss_rate", "gain_rate", "carryover", "feedback", "inertia", "change_evidence"})
        (void)unit(tuning, key);
    const auto gain = tuning.at("gain").get<double>();
    if (!std::isfinite(gain) || gain <= 0 || gain > 10) throw InputError("invalid gain");
    const auto& episodes = catalog.at("episodes");
    if (!episodes.is_array() || episodes.size() < 5 || episodes.size() > 512) throw InputError("expected episode templates");
    for (const auto& episode : episodes) (void)review_episode(episode, ids);
    if (catalog.contains("seeded")) {
        const auto& range = catalog.at("seeded");
        const auto fewest = integer(range, "min", 0, 1, max_episodes);
        const auto most = integer(range, "max", 0, fewest, max_episodes);
        if (static_cast<std::size_t>(most) > episodes.size()) throw InputError("seeded range exceeds episode templates");
        if (required_string(range, "salt").size() > 32) throw InputError("seed salt too long");
    }
    return catalog;
}

Json build_constitution(const Json& persona, const Json& catalog, const Json& learned) { return ::augur::invoke_observed(::augur::ContractSpec{"C-22", "ec4d7d3b", "src/constitution.cpp:149"}, hi::contracts::constitution_check, [&]() -> Json { /* augur-inject:contract-wrap:ec4d7d3b */
    if (standpoint_of(persona) != standpoint_of(catalog)) throw InputError("persona and catalog standpoints differ");
    const auto ids = concern_ids(catalog);
    const auto given = persona.value("episodes", Json::array());
    if (!given.is_array() || given.size() > max_episodes) throw InputError("invalid episodes");
    auto episodes = Json::array();
    const bool seeded = given.empty();
    for (const auto& episode : seeded ? seeded_episodes(persona, catalog) : given)
        episodes.push_back(review_episode(episode, ids));

    const auto& tuning = catalog.at("tuning");
    const auto base = tuning.at("base_care").get<double>();
    const auto carryover = tuning.at("carryover").get<double>();
    auto concerns = Json::array();
    double total = 0;
    std::vector<double> lived;
    for (const auto& concern : catalog.at("concerns")) {
        const auto id = required_string(concern, "id");
        double without_loss = 1;
        double without_gain = 1;
        double trusting = 1;
        std::string note;
        double strongest = -1;
        for (const auto& episode : episodes) {
            if (field(episode, "concern") != id) continue;
            const auto intensity = episode.at("intensity").get<double>();
            const bool loss = field(episode, "outcome") == "loss";
            (loss ? without_loss : without_gain) *= 1 - tuning.at(loss ? "loss_rate" : "gain_rate").get<double>() * intensity;
            // 取り返しのつかなかった痛い目は割り引かず、学習の補正も掛けない。
            if (episode.contains("once")) trusting *= 1 - intensity;
            if (intensity > strongest) {
                strongest = intensity;
                note = field(episode, "note");
            }
        }
        const auto loss = 1 - without_loss;
        const auto gain = 1 - without_gain;
        // 得をした経験は求める強さを、痛い目は警戒を主に育て、もう片方へは一部だけ移る。
        const auto scale = 1 + std::clamp(learned.value(id, 0.), -1., 1.);
        const auto seek = std::clamp((1 - (1 - base) * (1 - gain) * (1 - carryover * loss)) * scale, 0., 1.);
        const auto guard = std::clamp((1 - (1 - base) * (1 - loss) * (1 - carryover * gain)) * scale, 0., 1.);
        lived.push_back(loss + gain);
        total += loss + gain;
        Json entry{{"id", id}, {"label", concern.at("label")}, {"serves_others", concern.at("serves_others")},
                   {"seek", seek}, {"guard", guard}, {"note", note}};
        if (trusting < 1) entry["scar"] = 1 - trusting;
        concerns.push_back(std::move(entry));
    }
    // 経験が少数の関心へ偏るほど考えが固く、幅があるほど動きやすい。
    double concentration = 0;
    for (const auto value : lived) concentration += total > 0 ? (value / total) * (value / total) : 0;
    Json formed{{"engine", experience_engine}, {"catalog_version", catalog.at("version")},
                {"source", seeded ? "seed" : "registered"}, {"episodes", episodes}, {"concerns", concerns},
                {"rigidity", std::clamp(.15 + .7 * concentration, 0., 1.)}, {"tuning", tuning}};
    if (const auto standpoint = standpoint_of(catalog); standpoint != maker_standpoint) formed["standpoint"] = standpoint;
    return formed;
}, persona, catalog, learned); /* augur-inject:contract-end:ec4d7d3b */ }
} // namespace hi
