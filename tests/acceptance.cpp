#include "fixtures.hpp"

#include <iostream>
#include <map>

int main(int argc, char** argv) {
    using namespace hi::test;
    const std::map<std::string_view, void(*)()> tests{
        {"health", health_test}, {"personas", personas_test}, {"import", import_test},
        {"render", render_test}, {"rules", rules_test}, {"feed", feed_test},
        {"bootstrap_contract", bootstrap_contract_test}, {"profile", profile_test},
        {"situation", situation_test}, {"role", role_test}, {"observe", observe_test},
        {"learning", learning_test}, {"pattern", pattern_test}, {"stance", stance_test},
        {"corral", corral_test}, {"constructive", constructive_test}, {"privacy", privacy_test},
        {"audit", audit_test}, {"versions", versions_test},
        {"questionnaire_assignment", questionnaire_assignment_test}, {"questionnaire_replay", questionnaire_replay_test},
        {"questionnaire_scoring", questionnaire_scoring_test}, {"questionnaire_invalid", questionnaire_invalid_test},
        {"questionnaire_privacy", questionnaire_privacy_test}, {"questionnaire_followups", questionnaire_followups_test},
        {"claude_output", claude_output_test}, {"questionnaire_reply_json", questionnaire_reply_json_test},
        {"persona_delete", persona_delete_test}, {"voice_brief", voice_brief_test},
        {"constitution", constitution_test}, {"claims", claims_test}, {"opinion", opinion_test},
        {"opinion_replay", opinion_replay_test}, {"opinion_engine", opinion_engine_test}, {"opinion_api", opinion_api_test},
        {"opinion_learning", opinion_learning_test}, {"opinion_invalid", opinion_invalid_test},
        {"player_catalog", player_catalog_test}, {"player_persona", player_persona_test}, {"refusal", refusal_test},
        {"refusal_record", refusal_record_test}, {"evaluate", evaluate_test}, {"evaluate_invalid", evaluate_invalid_test},
        {"evaluate_stores_nothing", evaluate_stores_nothing_test}
    };
    if (argc != 2 || !tests.contains(argv[1])) return 2;
    try {
        tests.at(argv[1])();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
