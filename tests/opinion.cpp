#include "experience.hpp"
#include "fixtures.hpp"

namespace hi::test {
namespace {
Json lived(std::string id, Json episodes) {
    return {{"id", std::move(id)}, {"opinion_engine", "experience"}, {"episodes", std::move(episodes)}};
}

Json episode(std::string concern, std::string outcome, double intensity, std::string note = "") {
    return {{"concern", std::move(concern)}, {"outcome", std::move(outcome)}, {"intensity", intensity}, {"note", std::move(note)}};
}

/** 夜通しの障害対応で懲りた人格と、早く出して報われた人格。 */
Json burned() { return lived("burned", Json::array({episode("safety", "loss", .9, "軽い変更のはずが、夜通しの障害対応になった")})); }
Json swift() { return lived("swift", Json::array({episode("speed", "gain", .9, "早く出して、もらった反応で良くなった")})); }

Json said(std::string text, Json claims) { return {{"speaker", "s"}, {"text", std::move(text)}, {"claims", std::move(claims)}}; }

Json rush() {
    return Json::array({said("今日中に出しましょう", Json::array({{{"concern", "speed"}, {"direction", "helps"}, {"kind", "example"}}})),
                        said("確認が足りません", Json::array({{{"concern", "safety"}, {"direction", "harms"}, {"kind", "example"}}}))});
}

const Json& concern(const Json& constitution, std::string_view id) {
    for (const auto& entry : constitution.at("concerns")) if (field(entry, "id") == id) return entry;
    throw std::runtime_error("missing concern");
}

double value(const Json& object, const char* key) { return object.at(key).get<double>(); }

Json batches(std::initializer_list<std::tuple<const char*, int, double>> claims) {
    auto result = Json::array();
    for (const auto& [id, direction, strength] : claims)
        result.push_back(Json::array({{{"concern", id}, {"direction", direction}, {"strength", strength}}}));
    return result;
}

bool rejects(const std::function<void()>& action) {
    try { action(); } catch (const InputError&) { return true; }
    return false;
}

int direction_of(std::string text, std::string_view id) {
    for (const auto& claim : extract_claims({{"text", std::move(text)}}, concerns()))
        if (field(claim, "concern") == id) return claim.at("direction").get<int>();
    return 0;
}
}

void constitution_test() {
    const auto catalog = concerns();
    const Json persona{{"id", "alice"}, {"seed", "fixed"}, {"opinion_engine", "experience"}};
    auto renamed = persona;
    renamed["id"] = "bob";
    const auto first = build_constitution(persona, catalog);
    require(first == build_constitution(renamed, catalog), "seed alone drives the drawn experiences");
    renamed["seed"] = "other";
    require(first.at("episodes") != build_constitution(renamed, catalog).at("episodes"), "another seed lives another life");
    require(field(first, "source") == "seed" && first.at("episodes").size() >= 3, "seeded persona has experiences");

    const auto loss = concern(build_constitution(lived("a", Json::array({episode("safety", "loss", .8)})), catalog), "safety");
    const auto gain = concern(build_constitution(lived("b", Json::array({episode("safety", "gain", .8)})), catalog), "safety");
    require(value(loss, "guard") > value(loss, "seek") && value(gain, "seek") > value(gain, "guard"), "loss guards, gain seeks");
    require(value(loss, "guard") > value(gain, "seek"), "an equally strong loss weighs more than a gain");
    const auto broad = build_constitution(lived("c", Json::array({episode("safety", "loss", .8), episode("speed", "gain", .8),
                                                                 episode("people", "gain", .8), episode("cost", "loss", .8)})), catalog);
    require(value(build_constitution(burned(), catalog), "rigidity") > value(broad, "rigidity"), "one-sided experience hardens");
}

void claims_test() {
    require(direction_of("手間が減ります。", "cost") == 1 && direction_of("手間が増えます。", "cost") == -1, "quantity direction");
    require(direction_of("手間は減らないです。", "cost") == -1, "negated decrease");
    require(direction_of("事故を防げます。", "safety") == 1 && direction_of("事故が怖いです。", "safety") == -1, "harmful things");
    require(direction_of("データが消えることは減ります。", "safety") == 1, "a harm that shrinks is a help");
    require(direction_of("これなら遅れないです。", "speed") == 1, "negated harm");
    require(direction_of("遅れるかもしれない。", "speed") == -1, "hedge is not a negation");
    require(direction_of("今のままだと遅れます。", "speed") == 1, "a flaw of the status quo speaks for the change");
    require(direction_of("安全ですか？", "safety") == 0, "a question takes no side");
    const auto catalog = concerns();
    const auto firm = extract_claims({{"text", "手間が減ります。"}}, catalog).at(0);
    require(value(firm, "strength") > value(extract_claims({{"text", "手間が減るかも。"}}, catalog).at(0), "strength"), "hedge weakens");
    require(value(firm, "strength") < value(extract_claims({{"text", "実測で手間が減りました。"}}, catalog).at(0), "strength"), "data strengthens");
    const auto given = extract_claims(said("手間が減ります。", Json::array({{{"concern", "delight"}, {"direction", "harms"}}})), catalog);
    require(given.size() == 1 && field(given.at(0), "concern") == "delight", "given claims replace text reading");
}

void opinion_test() {
    const auto catalog = concerns();
    const auto careful = build_constitution(burned(), catalog);
    const auto eager = build_constitution(swift(), catalog);
    const auto topic = batches({{"speed", 1, .6}, {"safety", -1, .6}});
    const auto against = form_opinion(careful, nullptr, topic);
    const auto in_favor = form_opinion(eager, nullptr, topic);
    require(value(against, "position") < -.15 && value(in_favor, "position") > .15, "the same talk splits two personas");
    require(field(against.at("reasons").at(0), "concern") == "safety" && field(in_favor.at("reasons").at(0), "concern") == "speed",
            "each opinion names its own reason");
    require(field(against.at("reasons").at(0), "experience").contains("障害"), "a reason points at the experience behind it");
    for (const auto& argument : against.at("arguments")) {
        const bool agrees = argument.at("direction").get<int>() < 0;
        require((value(argument, "acceptance") > .5) == agrees, "arguments that fit the position are taken more readily");
    }

    const auto none = form_opinion(careful, nullptr, Json::array());
    require(value(none, "position") == 0 && field(experience_frame(careful, none), "healthy").contains("安全"),
            "without arguments the persona asks about what it cares for");
    const auto once = form_opinion(eager, nullptr, batches({{"speed", 1, .4}}));
    const auto many = form_opinion(eager, nullptr, batches({{"speed", 1, .4}, {"speed", 1, .4}, {"speed", 1, .4}, {"speed", 1, .4}}));
    const auto twice = form_opinion(eager, nullptr, batches({{"speed", 1, .4}, {"speed", 1, .4}}));
    require(value(twice, "position") > value(once, "position")
                && value(many, "position") - value(twice, "position") < 2 * (value(twice, "position") - value(once, "position")),
            "repetition saturates");
    const auto turned = form_opinion(eager, once, batches({{"safety", -1, .9}, {"people", -1, .9}, {"cost", -1, .9}, {"quality", -1, .9}}));
    require(value(turned, "position") < value(once, "position"), "strong counterarguments move even a set mind");
}

void opinion_replay_test() {
    Fixture fixture;
    fixture.store.put_persona("di", burned());
    const auto messages = rush();
    const auto full = fixture.store.decide("di", "burned", {{"topic", "whole"}, {"messages", messages}});
    Json last;
    for (const auto& message : messages)
        last = fixture.store.decide("di", "burned", {{"topic", "parts"}, {"incremental", true}, {"messages", Json::array({message})}});
    require(full.at("opinion") == last.at("opinion"), "continuing equals recomputing from the start");

    const auto saved = fixture.store.audit("di", last.at("decision_id").get<std::int64_t>());
    const auto& reason = saved.at("reason");
    const auto replayed = form_opinion(reason.at("constitution"), reason.at("previous_opinion"), reason.at("claims"));
    require(replayed == saved.at("opinion") && Json(opinion_stance(replayed)) == saved.at("stance"), "record replays opinion and stance");
    require(!saved.dump().contains("今日中に") && !saved.dump().contains("speaker"), "no raw message or speaker saved");
}

void opinion_engine_test() {
    Fixture fixture;
    fixture.store.put_persona("di", {{"id", "plain"}, {"script_pattern_id", "never"}});
    const auto plain = fixture.store.decide("di", "plain", {{"messages", rush()}});
    require(!plain.contains("opinion") && !plain.contains("opinion_engine") && field(plain, "script_pattern_id") == "never",
            "a persona that does not opt in keeps the life script record");
    require(!fixture.store.profile("di", "plain").contains("constitution"), "life script profile is unchanged");

    auto persona = burned();
    Json stances = Json::array();
    for (const auto* script : {"never", "open_ended"}) {
        persona["script_pattern_id"] = script;
        fixture.store.put_persona("di", persona);
        const auto decision = fixture.store.decide("di", "burned", {{"messages", rush()}});
        require(decision.at("script_pattern_id").is_null() && field(decision, "opinion_engine") == "experience", "engine is recorded");
        stances.push_back(decision.at("stance"));
        require(field(fixture.store.profile("di", "burned"), "script_pattern_id") == script, "Discutere still finds a script id");
    }
    require(stances.at(0) == stances.at(1), "the life script does not touch an experience opinion");
    fixture.store.put_persona("di", {{"id", "burned"}, {"opinion_engine", "life-script"}});
    require(field(fixture.store.decide("di", "burned", {{"messages", rush()}}), "script_pattern_id") == "open_ended", "can switch back");
}

void opinion_api_test() {
    Fixture fixture;
    std::string prompt;
    Api api(fixture.store, [&](std::string_view text) {
        prompt = text;
        return R"({"text":"先に確認しませんか。","objection":"risks"})";
    }, 12345);
    require(send(api, "POST", "/v1/personas?namespace=io", burned()).status == 200, "register with experiences");
    const auto profile = read_json(send(api, "GET", "/v1/personas/burned/profile?namespace=io").body);
    require(field(profile, "opinion_engine") == "experience" && profile.at("constitution").at("episodes").size() == 1, "profile shows experiences");
    const auto brief = read_json(send(api, "POST", "/v1/personas/burned/voice-brief?namespace=io", {{"messages", rush()}}).body);
    require(field(brief.at("policy").at("reasons").at(0), "concern") == "safety", "voice brief carries the reason");
    const Json request{{"persona_id", "burned"}, {"intent", "reply"}, {"context", {{"messages", rush()}}}};
    require(send(api, "POST", "/v1/render?namespace=io", request).status == 200, "render works for the experience engine");
    require(prompt.contains("安全・壊れにくさ") && prompt.contains("夜通しの障害対応"), "render prompt carries reason and experience");
}

void opinion_learning_test() {
    Fixture fixture;
    fixture.store.put_persona("cc", burned());
    const Json request{{"messages", rush()}};
    const auto before = fixture.store.decide("cc", "burned", request);
    const auto id = before.at("decision_id").get<std::int64_t>();
    for (int i = 0; i < 5; ++i) fixture.store.feedback("cc", id, {{"id", "f" + std::to_string(i)}, {"kind", "like"}}, 1);
    const auto learned = fixture.store.learning("cc", "burned");
    require(value(learned.at("weights").at("concern"), "safety") == .1 && !learned.contains("script_pattern_id"), "capped concern learning");
    const auto after = fixture.store.decide("cc", "burned", request);
    const auto guard = [](const Json& decision) { return value(concern(decision.at("reason").at("constitution"), "safety"), "guard"); };
    require(guard(after) > guard(before), "what was welcomed is cared for more");
    require(fixture.store.profile("cc", "burned").at("constitution").at("episodes") == before.at("reason").at("constitution").at("episodes"),
            "learning does not rewrite the experiences");
}

void opinion_invalid_test() {
    Fixture fixture;
    const auto put = [&](const Json& persona) { return rejects([&] { fixture.store.put_persona("di", persona); }); };
    require(put({{"id", "x"}, {"opinion_engine", "astrology"}}), "unknown engine");
    require(put({{"id", "x"}, {"episodes", Json::array({episode("safety", "loss", .5)})}}), "episodes need the experience engine");
    require(put(lived("x", Json::array({episode("weather", "loss", .5)}))), "unknown concern");
    require(put(lived("x", Json::array({episode("safety", "draw", .5)}))), "unknown outcome");
    require(put(lived("x", Json::array({episode("safety", "loss", 1.5)}))), "intensity out of range");
    auto crowd = Json::array();
    for (int i = 0; i < 33; ++i) crowd.push_back(episode("safety", "loss", .5));
    require(put(lived("x", crowd)), "too many episodes");
    require(fixture.store.persona("di", "x").is_null(), "rejected personas are not stored");

    fixture.store.put_persona("di", burned());
    for (const auto& claim : {Json{{"concern", "weather"}, {"direction", "helps"}}, Json{{"concern", "safety"}, {"direction", "up"}},
                              Json{{"concern", "safety"}, {"direction", "helps"}, {"strength", 2}}}) {
        require(rejects([&] { fixture.store.decide("di", "burned", {{"messages", Json::array({said("例", Json::array({claim}))})}}); }),
                "invalid claim");
    }
    auto broken = concerns();
    broken["concerns"][1]["id"] = broken["concerns"][0]["id"];
    require(rejects([&] { (void)review_concerns(broken); }), "duplicate concern");
    Temp temp;
    Store bare(temp.path / "bare.sqlite", seed(), roles());
    require(rejects([&] { bare.put_persona("di", burned()); }), "engine needs its catalog");
}
} // namespace hi::test
