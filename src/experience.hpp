#pragma once

#include "service.hpp"

#include <map>
#include <vector>

namespace hi {

inline constexpr std::string_view life_script_engine = "life-script";
inline constexpr std::string_view experience_engine = "experience";

/** 人格の意見形成エンジン。未指定は人生脚本。知らない名前は拒否する。 */
std::string_view opinion_engine(const Json& persona);

/** 立場。何を経験してきた人として考えるか。未指定は作り手。立場ごとに関心カタログを持つ。 */
inline constexpr std::string_view maker_standpoint = "maker";
inline constexpr std::string_view player_standpoint = "player";
using Catalogs = std::map<std::string, Json>;

/** 人格またはカタログの立場。知らない名前は拒否する。 */
std::string standpoint_of(const Json& document);

/** 関心カタログ (data/concerns.json、data/concerns-player.json) の決定的レビュー。 */
Json review_concerns(const Json& catalog);
/** 立場ごとに 1 つのカタログへまとめる。版は立場をまたいでも重ならない (学習を版ごとに分けるため)。 */
Catalogs review_catalogs(const std::vector<Json>& documents);
const Json& catalog_for(const Catalogs& catalogs, std::string_view standpoint);

/** 人格形成: 経験の列から、関心ごとの求める強さ・警戒の強さと、考えの固さを作る。
 *  episodes が無い人格は seed から経験を選ぶ。learned は関心ごとの学習補正 (上限付き)。
 *  once の痛い目は、減らない不信 (scar) を別に残す。scar は普通の論点には使わない。 */
Json build_constitution(const Json& persona, const Json& catalog, const Json& learned = Json::object());

/** 論点の重さ。先頭 (普通の良し悪し) が既定。残りは、ほかの良い点と足し引きしない損。
 *  exclusion: 参加の機会が無くなる / uncontrollable: 他人や仕組みのせいで努力が無効になる / betrayal: 一度で信頼を壊す。 */
inline constexpr std::array<std::string_view, 4> severities{"ordinary", "exclusion", "uncontrollable", "betrayal"};

/** 呼び出し側が書いた論点 1 件のレビュー。普通の論点には severity を残さない。 */
Json review_claim(const Json& claim, const Json& catalog);

/** 発言 1 件から論点 (関心・向き・強さ) を取り出す。message.claims があれば本文を解析せずそれを使う。
 *  本文と話者は結果に残さない。 */
Json extract_claims(const Json& message, const Json& catalog);

/** 意見形成: 発言ごとの論点を順に受け取り、論点の採否と賛否を互いに合うところまで動かす。
 *  previous は前回の結果 (無ければ null)。続きから計算しても、最初から計算し直しても同じ値になる。
 *  severity の付いた損は足し算に入れず、拒否 (refusal) として賛否の上限を下げる。足し算だけの賛否は lenient に残す。 */
Json form_opinion(const Json& constitution, const Json& previous, const Json& batches);

/** 続きの計算に要る分だけを意見から取り出す。form_opinion の previous に渡す。 */
Json opinion_state(const Json& opinion);

/** 意見を既存の立場ベクトル (賛否・実行・関与・確信・向き) へ写す。 */
Vector opinion_stance(const Json& opinion);

/** 描画・象限・学習が脚本パターンの代わりに読む枠。反応表は空。 */
Json experience_frame(const Json& constitution, const Json& opinion);

Json experience_record(const Json& persona, const Json& profile, const Json& constitution, const Json& catalog,
                       const Json& input, const Json& settings, int stress_turns);

/** 登録も記録もせず、人格の束 × 議題の束の賛否と理由を返す。同じ要求と同じカタログなら同じ結果。 */
Json evaluate(const Json& request, const Catalogs& catalogs);

/** 呼び出し側が論点を書くための、立場ごとの関心と重さの一覧。知らない立場は null。 */
Json list_concerns(std::string_view standpoint, const Catalogs& catalogs);

} // namespace hi
