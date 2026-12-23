#include "experience.hpp"

#include <map>
#include <vector>
#include "augur/contract_runtime.hpp" /* augur-inject:import:5d40c68e */
#include "../contracts/claims.hpp" /* augur-inject:contract-predicate:f94b6785 */

namespace hi {
namespace {
bool has_any(std::string_view text, const Json& words) {
    return std::ranges::any_of(words, [text](const Json& word) { return text.contains(word.get_ref<const std::string&>()); });
}

std::vector<std::string_view> split(std::string_view text, std::initializer_list<std::string_view> marks, bool keep) {
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    std::size_t i = 0;
    while (i < text.size()) {
        const auto rest = text.substr(i);
        const auto mark = std::ranges::find_if(marks, [rest](auto m) { return rest.starts_with(m); });
        if (mark == marks.end()) {
            ++i;
            continue;
        }
        i += mark->size();
        parts.push_back(text.substr(start, (keep ? i : i - mark->size()) - start));
        start = i;
    }
    if (start < text.size()) parts.push_back(text.substr(start));
    return parts;
}

std::string without(std::string_view text, const Json& phrases) {
    std::string result(text);
    for (const auto& phrase : phrases) {
        const auto& word = phrase.get_ref<const std::string&>();
        for (auto at = result.find(word); at != std::string::npos; at = result.find(word, at)) result.erase(at, word.size());
    }
    return result;
}

struct Hit {
    std::size_t begin = std::string_view::npos;
    std::size_t end = 0;
};

Hit earliest(std::string_view text, const Json& words) {
    Hit best;
    for (const auto& entry : words) {
        const auto& word = entry.get_ref<const std::string&>();
        const auto at = text.find(word);
        if (at < best.begin) best = {at, at + word.size()};
    }
    return best;
}

struct ClauseView {
    const Json& markers;
    std::string_view clause;

    std::string after(std::size_t end) const {
        // 手がかりの直後、かな約 8 字までを見る。「かもしれない」などは打ち消しに数えない。
        constexpr std::size_t window = 24;
        return without(clause.substr(end, window), markers.at("negation_exceptions"));
    }

    int negated(std::string_view tail) const { return has_any(tail, markers.at("negations")) ? -1 : 1; }

    /** 「壊れることが減る」「楽しくない」は向きを返し、「減らない」は返さない。 */
    int polarity(std::size_t end) const {
        const auto tail = after(end);
        const auto down = earliest(tail, markers.at("down"));
        return down.begin == std::string_view::npos ? negated(tail) : -negated(std::string_view(tail).substr(down.end));
    }

    int cue(const Json& words, int direction) const {
        const auto hit = earliest(clause, words);
        return hit.begin == std::string_view::npos ? 0 : direction * polarity(hit.end);
    }

    int quantity(const Json& quantities) const {
        for (const auto& entry : quantities) {
            const auto word = field(entry, "text");
            const auto at = clause.find(word);
            if (at == std::string_view::npos) continue;
            const auto tail = after(at + word.size());
            const auto effect = field(entry, "effect");
            const int more = effect == "help_if_up" ? 1 : -1;
            const auto down = earliest(tail, markers.at("down"));
            const auto up = earliest(tail, markers.at("up"));
            if (down.begin < up.begin) return -more * negated(std::string_view(tail).substr(down.end));
            if (up.begin != std::string_view::npos) return more * negated(std::string_view(tail).substr(up.end));
            if (effect == "harm_if_present") return -negated(tail);
        }
        return 0;
    }
};

Json explicit_claims(const Json& claims, const Json& catalog) {
    if (!claims.is_array() || claims.size() > 32) throw InputError("invalid claims");
    auto result = Json::array();
    for (const auto& claim : claims) result.push_back(review_claim(claim, catalog));
    return result;
}
}

Json review_claim(const Json& claim, const Json& catalog) {
    if (!claim.is_object()) throw InputError("expected a claim object");
    const auto concern = required_string(claim, "concern");
    if (std::ranges::none_of(catalog.at("concerns"), [&](const Json& known) { return field(known, "id") == concern; }))
        throw InputError("unknown concern in claim");
    const auto direction = required_string(claim, "direction");
    if (direction != "helps" && direction != "harms") throw InputError("claim direction must be helps or harms");
    const auto kind = field(claim, "kind", "assertion");
    if (kind != "data" && kind != "example" && kind != "assertion") throw InputError("unknown claim kind");
    auto strength = catalog.at("evidence").at(kind).get<double>();
    if (claim.contains("strength")) {
        if (!claim.at("strength").is_number()) throw InputError("invalid claim strength");
        strength = claim.at("strength").get<double>();
        if (!std::isfinite(strength) || strength < 0 || strength > 1) throw InputError("invalid claim strength");
    }
    Json reviewed{{"concern", concern}, {"direction", direction == "helps" ? 1 : -1}, {"strength", strength}};
    if (claim.contains("severity")) {
        const auto severity = required_string(claim, "severity");
        if (std::ranges::find(severities, severity) == severities.end()) throw InputError("unknown claim severity");
        if (severity != severities.front()) {
            if (direction != "harms") throw InputError("only a harm can have a severity");
            reviewed["severity"] = severity;
        }
    }
    return reviewed;
}

Json extract_claims(const Json& message, const Json& catalog) { return ::augur::invoke_observed(::augur::ContractSpec{"C-23", "a16420cc", "src/claims.cpp:132"}, hi::contracts::claims_check, [&]() -> Json { /* augur-inject:contract-wrap:a16420cc */
    const auto text = required_string(message, "text");
    if (message.contains("claims")) return explicit_claims(message.at("claims"), catalog);
    const auto& markers = catalog.at("markers");
    const auto& evidence = catalog.at("evidence");
    const auto kind = has_any(text, markers.at("data")) ? "data" : has_any(text, markers.at("examples")) ? "example" : "assertion";
    std::map<std::pair<std::string, int>, double> found;
    for (const auto sentence : split(text, {"。", "！", "？", "!", "?", "\n"}, true)) {
        // 問いは論点を出しているだけで、良し悪しを述べていない。
        if (sentence.ends_with("？") || sentence.ends_with("?") || sentence.ends_with("か。")) continue;
        const int side = has_any(sentence, markers.at("status_quo")) ? -1 : 1;
        const auto strength = evidence.at(kind).get<double>()
                            * (has_any(sentence, markers.at("hedges")) ? evidence.at("hedge").get<double>() : 1.);
        for (const auto clause : split(sentence, {"、", "けど", "ので", "。"}, false)) {
            const ClauseView reader{markers, clause};
            for (const auto& concern : catalog.at("concerns")) {
                auto direction = reader.quantity(concern.at("quantities"));
                if (direction == 0) direction = reader.cue(concern.at("harms"), -1);
                if (direction == 0) direction = reader.cue(concern.at("helps"), 1);
                if (direction == 0) continue;
                auto& best = found[{field(concern, "id"), direction * side}];
                best = std::max(best, strength);
            }
        }
    }
    auto result = Json::array();
    for (const auto& [key, strength] : found)
        result.push_back({{"concern", key.first}, {"direction", key.second}, {"strength", strength}});
    return result;
}, message, catalog); /* augur-inject:contract-end:a16420cc */ }
} // namespace hi
