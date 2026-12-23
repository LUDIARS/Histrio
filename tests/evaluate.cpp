#include "fixtures.hpp"

#include <map>
#include <set>

namespace hi::test {
namespace {
double value(const Json& object, const char* key) { return object.at(key).get<double>(); }

Json episode(std::string concern, std::string outcome, double intensity, bool once = false) {
    Json result{{"concern", std::move(concern)}, {"outcome", std::move(outcome)}, {"intensity", intensity}, {"note", ""}};
    if (once) result["once"] = true;
    return result;
}

Json player(std::string key, Json episodes) {
    return {{"key", std::move(key)}, {"standpoint", "player"}, {"episodes", std::move(episodes)}};
}

Json seeded(const std::string& seed) { return {{"key", seed}, {"standpoint", "player"}, {"seed", seed}}; }

Json claim(std::string concern, std::string direction, double strength, std::string severity = "") {
    Json result{{"concern", std::move(concern)}, {"direction", std::move(direction)}, {"strength", strength}};
    if (!severity.empty()) result["severity"] = std::move(severity);
    return result;
}

Json item(std::string key, Json claims) { return {{"key", std::move(key)}, {"claims", std::move(claims)}}; }

Json one(const Json& persona, const Json& claims) {
    static const auto known = catalogs();
    return evaluate({{"personas", Json::array({persona})}, {"items", Json::array({item("only", claims)})}}, known)
        .at("results").at(0).at(0);
}

/** 最初の壁を越えられなかった人。 */
Json walled() { return player("walled", Json::array({episode("access", "loss", .8)})); }

std::string error_of(const std::function<void()>& action) {
    try { action(); } catch (const InputError& error) { return error.what(); }
    return {};
}

const Json& concern(const Json& constitution, std::string_view id) {
    for (const auto& entry : constitution.at("concerns")) if (field(entry, "id") == id) return entry;
    throw std::runtime_error("missing concern");
}

/** 人格・関心・向き・強さ・重さを機械的に散らした論点。決まった並びなので毎回同じ。 */
Json scattered(int i) {
    const auto catalog = player_concerns();
    auto claims = Json::array();
    for (int j = 0; j < 1 + i % 5; ++j) {
        const auto pick = stable_hash(std::to_string(i) + "/" + std::to_string(j));
        const bool harm = pick / 13 % 2 == 0;
        claims.push_back(claim(field(catalog.at("concerns").at(pick % 13), "id"), harm ? "harms" : "helps",
                               .2 + .1 * static_cast<double>(pick / 26 % 8), harm ? std::string(severities[pick / 208 % 4]) : ""));
    }
    return claims;
}
}

void player_catalog_test() {
    const auto catalog = player_concerns();
    require(catalog.at("concerns").size() == 13 && catalog.at("episodes").size() == 52, "13 concerns and 52 experiences");
    require(catalog.at("tuning") == concerns().at("tuning"), "no coefficient of its own");
    std::map<std::string, std::pair<int, int>> balance;
    std::map<std::string, int> genres;
    for (const auto& entry : catalog.at("episodes")) {
        auto& [gains, losses] = balance[field(entry, "concern")];
        ++(field(entry, "outcome") == "gain" ? gains : losses);
        ++genres[required_string(entry, "genre")];
    }
    for (const auto& entry : catalog.at("concerns")) {
        require((balance.at(field(entry, "id")) == std::pair{2, 2}), "two gains and two losses for each concern");
        require(!field(entry, "meaning").empty(), "a caller can read what a concern means");
    }
    for (const auto& [_, count] : genres) require(count * 100 <= 15 * 52, "no genre dominates");
    // 今の呼び出し側が知っている 8 つの id は、遊び手でも同じ名前で届く。
    const auto maker = concerns();
    for (const auto& entry : maker.at("concerns")) require(balance.contains(field(entry, "id")), "the maker ids remain");

    auto broken = catalog;
    broken["seeded"]["max"] = 53;
    require(!error_of([&] { (void)review_concerns(broken); }).empty(), "seeded range within the pool");
    broken = catalog;
    broken["episodes"][0]["once"] = true;
    require(field(broken["episodes"][0], "outcome") == "gain" && !error_of([&] { (void)review_concerns(broken); }).empty(),
            "a gain is never once and for all");
    broken = catalog;
    broken["version"] = concerns().at("version");
    require(!error_of([&] { (void)review_catalogs({concerns(), broken}); }).empty(), "learning needs distinct versions");
    require(!error_of([&] { (void)review_catalogs({catalog, catalog}); }).empty(), "one catalog for a standpoint");
}

void player_persona_test() {
    const auto known = catalogs();
    const auto& catalog = known.at("player");
    const Json persona{{"id", "p"}, {"seed", "di-survey-01"}, {"standpoint", "player"}, {"opinion_engine", "experience"}};
    require(build_constitution(persona, catalog) == build_constitution(persona, catalog), "same seed, same person");
    std::map<std::string, int> moved;
    for (int i = 0; i < 2000; ++i) {
        const auto formed = build_constitution({{"id", "p"}, {"seed", "s" + std::to_string(i)}, {"standpoint", "player"}}, catalog);
        const auto& episodes = formed.at("episodes");
        require(episodes.size() >= 7 && episodes.size() <= 10, "7 to 10 experiences");
        std::set<std::string> notes;
        for (const auto& entry : episodes) notes.insert(field(entry, "note"));
        require(notes.size() == episodes.size(), "no experience twice");
        for (const auto& entry : formed.at("concerns")) moved[field(entry, "id")] += value(entry, "seek") > .2 || value(entry, "guard") > .2;
    }
    for (const auto& [_, count] : moved) require(count >= 800 && count <= 1200, "each concern moves 40 to 60 percent of people");

    // 立場を書かない人格は、立場が無かったころと 1 つも変わらない (1 体目は Discutere の写しにある値)。
    const auto maker = build_constitution({{"id", "m"}, {"seed", "di-survey-01"}}, known.at("maker"));
    require(!maker.contains("standpoint") && std::abs(value(maker, "rigidity") - .3985) < 1e-4
                && std::abs(value(concern(maker, "quality"), "guard") - .616) < 1e-4, "makers stay as they were");
    for (const auto& entry : maker.at("concerns")) require(!entry.contains("scar") && entry.size() == 6, "no new field for makers");

    Fixture fixture;
    const auto refuses = [&](const Json& input) { return error_of([&] { fixture.store.put_persona("di", input); }); };
    require(refuses({{"id", "x"}, {"opinion_engine", "experience"}, {"standpoint", "critic"}}) == "unknown standpoint", "unknown standpoint");
    require(!refuses({{"id", "x"}, {"standpoint", "player"}}).empty(), "a standpoint needs the experience engine");
    fixture.store.put_persona("di", persona);
    const auto profile = fixture.store.profile("di", "p").at("constitution");
    require(field(profile, "standpoint") == "player" && profile.at("concerns").size() == 13, "profile shows the standpoint");
    const auto decision = fixture.store.decide("di", "p", {{"messages", Json::array({{{"text", "例"}, {"claims",
        Json::array({claim("fairness", "harms", .8)})}}})}});
    require(field(decision.at("opinion").at("reasons").at(0), "concern") == "fairness", "players hear about fairness");
}

void refusal_test() {
    // 良い点を足しても、足切りの損は埋まらない。
    auto claims = Json::array({claim("access", "harms", 1., "exclusion")});
    for (const auto* good : {"speed", "quality", "safety", "cost", "novelty", "continuity", "people", "delight", "mastery",
                             "autonomy", "fairness", "access", "standing", "speed", "quality"})
        claims.push_back(claim(good, "helps", 1.));
    const auto kept = one(walled(), claims);
    require(value(kept, "refusal") >= .5 && value(kept, "position") <= 0 && value(kept, "lenient") > .5, "a refusal is not bought off");
    require(kept.at("reasons").at(0).contains("refused") && kept.at("reasons").at(0).at("episode") == 0, "the refusal names its experience");

    auto plain = claims;
    plain[0].erase("severity");
    require(one(walled(), plain).at("position") == kept.at("lenient"), "lenient is the same request without severity");
    plain[0]["severity"] = "ordinary";
    require(value(one(walled(), plain), "refusal") == 0, "ordinary is the default");

    int swayed = 0;
    for (int i = 0; i < 400; ++i) {
        const auto person = seeded("s" + std::to_string(i % 40));
        const auto given = scattered(i);
        const auto strict = one(person, given);
        require(value(strict, "position") <= value(strict, "lenient"), "never softer than adding up");
        auto softened = given;
        for (auto& entry : softened) entry.erase("severity");
        require(value(one(person, softened), "position") == value(strict, "lenient"), "lenient ignores severity");
        for (std::size_t j = 0; j < given.size(); ++j) {
            if (field(given.at(j), "severity", "helps") != "ordinary") continue;
            auto harsher = given;
            harsher[j]["severity"] = "exclusion";
            require(value(one(person, harsher), "position") <= value(strict, "position") + 1e-9, "severity never raises an opinion");
            ++swayed;
        }
    }
    require(swayed > 20, "the comparison was exercised");

    // 一度きりの裏切りは、同じ関心の不便とは別に残る。普通の論点の受け方は変えない。
    const auto cheated = player("cheated", Json::array({episode("continuity", "loss", .9, true)}));
    const auto annoyed = player("annoyed", Json::array({episode("continuity", "loss", .9)}));
    const auto betrayal = Json::array({claim("continuity", "harms", .8, "betrayal")});
    const auto change = Json::array({claim("continuity", "harms", .8)});
    require(value(one(cheated, betrayal), "refusal") > value(one(annoyed, betrayal), "refusal"), "a scar refuses harder");
    require(one(cheated, change) == one(annoyed, change), "a scar leaves ordinary talk alone");

    // 運の 2 面: 同じ施策が、誰に効くかで割れる。
    const auto luck = Json::array({claim("access", "helps", .6), claim("mastery", "harms", .6)});
    require(value(one(walled(), luck), "position") > 0
                && value(one(player("skilled", Json::array({episode("mastery", "gain", .9)})), luck), "position") < 0, "luck splits people");
}

void refusal_record_test() {
    Fixture fixture;
    fixture.store.put_persona("di", {{"id", "p"}, {"opinion_engine", "experience"}, {"standpoint", "player"},
                                     {"episodes", Json::array({episode("continuity", "loss", .9, true), episode("people", "gain", .6)})}});
    const auto messages = Json::array({
        Json{{"text", "一"}, {"claims", Json::array({claim("people", "helps", .6)})}},
        Json{{"text", "二"}, {"claims", Json::array({claim("continuity", "harms", .8, "betrayal"), claim("cost", "harms", .4)})}},
        Json{{"text", "三"}, {"claims", Json::array({claim("continuity", "harms", .5, "betrayal")})}},
        Json{{"text", "四"}, {"claims", Json::array({claim("delight", "helps", .9)})}}});
    const auto whole = fixture.store.decide("di", "p", {{"topic", "whole"}, {"messages", messages}});
    Json last;
    for (const auto& message : messages)
        last = fixture.store.decide("di", "p", {{"topic", "parts"}, {"incremental", true}, {"messages", Json::array({message})}});
    require(whole.at("opinion") == last.at("opinion"), "a refusal survives an incremental talk");
    const auto& reason = last.at("reason");
    require(form_opinion(reason.at("constitution"), reason.at("previous_opinion"), reason.at("claims")) == last.at("opinion"),
            "the record replays a refusal");
    require(field(reason.at("pattern"), "healthy").contains("埋め合わせにならない"), "the voice says it is not for trade");

    const auto id = last.at("decision_id").get<std::int64_t>();
    const auto before = concern(fixture.store.profile("di", "p").at("constitution"), "continuity");
    for (int i = 0; i < 8; ++i) fixture.store.feedback("di", id, {{"id", "f" + std::to_string(i)}, {"kind", "unanswered"}}, 1);
    const auto after = concern(fixture.store.profile("di", "p").at("constitution"), "continuity");
    require(value(after, "guard") < value(before, "guard") && after.at("scar") == before.at("scar"), "daily reactions do not wear a scar down");
}

void evaluate_test() {
    const auto known = catalogs();
    const Json request{
        {"personas", Json::array({seeded("di-survey-01"), walled(), {{"key", "maker"}, {"seed", "di-survey-01"}}})},
        {"items", Json::array({item("both", Json::array({claim("quality", "helps", .6), claim("cost", "harms", .4)})),
                               item("gate", Json::array({claim("safety", "harms", .8, "exclusion")})), item("none", Json::array())})}};
    const auto result = evaluate(request, known);
    require(evaluate(request, known).dump() == result.dump(), "same request, same bytes");
    require(field(result.at("catalogs"), "player") == field(known.at("player"), "version") && result.at("catalogs").size() == 2, "names its catalogs");
    require(!result.at("items").at(0).at("one_sided").get<bool>() && result.at("items").at(1).at("one_sided").get<bool>(), "marks one-sided topics");
    require(result.at("results").at(0).at(2).at("undetermined").get<bool>(), "no claim is not a neutral opinion");
    require(result.at("personas").at(0).contains("episodes") && !result.at("personas").at(1).contains("episodes"),
            "only drawn experiences are news to the caller");

    auto turned = request;
    std::ranges::reverse(turned["personas"]);
    std::ranges::reverse(turned["items"]);
    const auto other = evaluate(turned, known);
    for (std::size_t i = 0; i < 3; ++i)
        for (std::size_t j = 0; j < 3; ++j)
            require(result.at("results").at(i).at(j) == other.at("results").at(2 - i).at(2 - j), "order does not matter");

    // 登録して decide した意見と、同じ値になる。
    Fixture fixture;
    for (int i = 0; i < 24; ++i) {
        const auto seed_text = "di-survey-" + std::to_string(i);
        fixture.store.put_persona("di", {{"id", "p"}, {"seed", seed_text}, {"standpoint", "player"}, {"opinion_engine", "experience"}});
        const auto decided = fixture.store.decide("di", "p", {{"messages", Json::array({{{"text", "例"}, {"claims", scattered(i)}}})}});
        require(decided.at("opinion").at("position") == one(seeded(seed_text), scattered(i)).at("position"), "agrees with decide");
    }

    // 上限いっぱいの応答も、呼び出し側の読み取りの上限 (512 KB、JSON の要素 32,768 個) に収まる。
    auto busy = Json::array();
    for (const auto& entry : known.at("player").at("concerns")) busy.push_back(claim(field(entry, "id"), "harms", .987654321, "betrayal"));
    for (const auto* good : {"speed", "quality", "safety"}) busy.push_back(claim(good, "helps", .123456789));
    for (const auto& [people, topics] : {std::pair{32, 16}, std::pair{16, 32}}) {
        Json full{{"personas", Json::array()}, {"items", Json::array()}};
        for (int i = 0; i < people; ++i) full["personas"].push_back(seeded("s" + std::to_string(i)));
        for (int i = 0; i < topics; ++i) full["items"].push_back(item("i" + std::to_string(i), busy));
        const auto text = evaluate(full, known).dump();
        require(text.size() < 512 * 1024 && read_json(text).at("results").size() == static_cast<std::size_t>(people), "largest answer is readable");
    }
}

void evaluate_invalid_test() {
    const auto known = catalogs();
    const Json good{{"personas", Json::array({walled()})}, {"items", Json::array({item("a", Json::array({claim("access", "helps", .5)}))})}};
    const auto fails = [&](const std::function<void(Json&)>& change) {
        auto request = good;
        change(request);
        return error_of([&] { (void)evaluate(request, known); });
    };
    require(fails([](Json&) {}).empty(), "the base request is valid");
    require(fails([](Json& r) { r["items"][0]["claims"].push_back(claim("weather", "helps", .5)); })
                == "unknown concern in claim (items[0].claims[1])", "says where");
    require(fails([](Json& r) { r["personas"].push_back({{"key", "b"}, {"standpoint", "critic"}, {"seed", "s"}}); })
                == "unknown standpoint (personas[1])", "says which persona");
    require(fails([](Json& r) { r["personas"].push_back({{"key", "b"}, {"seed", "s"}}); }).contains("unknown concern"),
            "every standpoint in use must know the concern");
    require(!fails([](Json& r) { r["items"][0]["text"] = "本文"; }).empty(), "text is not read");
    require(!fails([](Json& r) { r["items"][0].erase("claims"); }).empty(), "claims are required");
    require(!fails([](Json& r) { r["personas"][0]["id"] = "p"; }).empty(), "registered personas are not accepted");
    require(!fails([](Json& r) { r["personas"][0] = {{"key", "x"}, {"standpoint", "player"}}; }).empty(), "needs a seed or experiences");
    require(!fails([](Json& r) { r["personas"].push_back(r["personas"][0]); }).empty(), "duplicate key");
    require(!fails([](Json& r) { r["personas"][0]["episodes"][0]["intensity"] = 2; }).empty(), "intensity range");
    require(!fails([](Json& r) { r["personas"][0]["episodes"] = 3; }).empty(), "malformed experiences");
    require(!fails([](Json& r) { r["items"][0]["claims"][0]["severity"] = "exclusion"; }).empty(), "a help has no severity");
    require(!fails([](Json& r) { r["items"][0]["claims"][0] = claim("access", "harms", .5, "awful"); }).empty(), "unknown severity");
    require(!fails([](Json& r) { r["items"][0]["claims"][0]["strength"] = "strong"; }).empty(), "strength type");
    require(!fails([](Json& r) { r["items"] = Json::array(); }).empty(), "no items");
    require(!fails([](Json& r) { r["items"][0]["claims"] = Json(17, r["items"][0]["claims"][0]); }).empty(), "too many claims");
    require(!fails([](Json& r) {
        for (int i = 0; i < 32; ++i) r["personas"].push_back(seeded("s" + std::to_string(i)));
    }).empty(), "too many personas");
    require(!fails([](Json& r) {
        for (int i = 0; i < 24; ++i) r["personas"].push_back(seeded("s" + std::to_string(i)));
        for (int i = 0; i < 24; ++i) r["items"].push_back(item("i" + std::to_string(i), Json::array()));
    }).empty(), "too many pairs");
}

void evaluate_stores_nothing_test() {
    Fixture fixture;
    Api api(fixture.store, nullptr, 12345);
    require(send(api, "POST", "/v1/personas", {{"id", "kept"}, {"seed", "s"}}).status == 200, "one registered persona");
    const auto rows = [&] {
        Database db(fixture.temp.path / "local.sqlite");
        std::vector<std::string> tables;
        auto names = db.query("SELECT name FROM sqlite_master WHERE type='table' ORDER BY name");
        while (names.step()) tables.push_back(names.text(0));
        std::map<std::string, std::int64_t> counts;
        for (const auto& table : tables) {
            auto count = db.query("SELECT count(*) FROM \"" + table + "\"");
            if (count.step()) counts[table] = count.number(0);
        }
        return counts;
    };
    const auto before = rows();
    const auto listed = send(api, "GET", "/v1/personas").body;
    for (int i = 0; i < 100; ++i) {
        Json request{{"personas", Json::array({seeded("s" + std::to_string(i))})}, {"items", Json::array({item("a", scattered(i))})}};
        if (i % 4 == 0) request["items"][0]["claims"][0]["concern"] = "weather";
        const auto answer = send(api, "POST", "/v1/evaluate", request);
        require(answer.status == (i % 4 == 0 ? 400 : 200) && !answer.body.contains("decision_id"), "evaluates or explains");
    }
    require(before.size() > 5 && rows() == before && send(api, "GET", "/v1/personas").body == listed, "nothing is stored");

    const auto known = read_json(send(api, "GET", "/v1/concerns/player").body);
    require(known.at("concerns").size() == 13 && known.at("severities").size() == 4 && known.at("concerns").at(0).contains("meaning"),
            "a caller can ask what players care about");
    require(read_json(send(api, "GET", "/v1/concerns/maker").body).at("concerns").size() == 8
                && send(api, "GET", "/v1/concerns/critic").status == 404, "one list for each standpoint");
}
} // namespace hi::test
