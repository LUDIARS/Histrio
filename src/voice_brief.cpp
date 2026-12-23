#include "service.hpp"

namespace hi {
Json voice_policy(const Json& profile, const Json& pattern, const Json& decision) {
    Json policy{{"speak", decision.at("speak")}, {"role", decision.at("role")}, {"operation", decision.at("operation")},
            {"stance", decision.at("stance")}, {"tone", decision.at("stressed").get<bool>() ? pattern.at("stress") : pattern.at("healthy")},
            {"egogram", profile.at("egogram")}, {"ask_situation", decision.at("situation_confidence").get<double>() < .5},
            {"ask_other", decision.at("other_confidence").get<double>() < .5}};
    // 経験エンジンの意見は、理由と元になった経験を言葉にできる。人生脚本の方針には何も足さない。
    if (decision.contains("opinion")) policy["reasons"] = decision.at("opinion").at("reasons");
    return policy;
}

Json voice_brief(const Json& persona, const Json& decision, const Json& reaction_examples) {
    const auto& reason = decision.at("reason");
    // 声色に要る人格の項目だけを返す。学習メモや作業の痕跡 (signals) は呼び出し側へ出さない。
    const Json voice{{"id", field(persona, "id")}, {"name", field(persona, "name")},
                     {"speech_style", field(persona, "speech_style")},
                     {"traits", persona.value("traits", Json::array())},
                     {"reaction_examples", reaction_examples}};
    return {{"decision_id", decision.at("decision_id")}, {"situation", decision.at("situation")},
            {"persona", voice}, {"policy", voice_policy(reason.at("profile"), reason.at("pattern"), decision)}};
}
} // namespace hi
