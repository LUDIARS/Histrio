#pragma once

#include "service.hpp"

namespace hi {

inline constexpr std::string_view life_script_engine = "life-script";
inline constexpr std::string_view experience_engine = "experience";

/** 人格の意見形成エンジン。未指定は人生脚本。知らない名前は拒否する。 */
std::string_view opinion_engine(const Json& persona);

/** 関心カタログ (data/concerns.json) の決定的レビュー。 */
Json review_concerns(const Json& catalog);

/** 人格形成: 経験の列から、関心ごとの求める強さ・警戒の強さと、考えの固さを作る。
 *  episodes が無い人格は seed から経験を選ぶ。learned は関心ごとの学習補正 (上限付き)。 */
Json build_constitution(const Json& persona, const Json& catalog, const Json& learned = Json::object());

/** 発言 1 件から論点 (関心・向き・強さ) を取り出す。message.claims があれば本文を解析せずそれを使う。
 *  本文と話者は結果に残さない。 */
Json extract_claims(const Json& message, const Json& catalog);

/** 意見形成: 発言ごとの論点を順に受け取り、論点の採否と賛否を互いに合うところまで動かす。
 *  previous は前回の結果 (無ければ null)。続きから計算しても、最初から計算し直しても同じ値になる。 */
Json form_opinion(const Json& constitution, const Json& previous, const Json& batches);

/** 意見を既存の立場ベクトル (賛否・実行・関与・確信・向き) へ写す。 */
Vector opinion_stance(const Json& opinion);

/** 描画・象限・学習が脚本パターンの代わりに読む枠。反応表は空。 */
Json experience_frame(const Json& constitution, const Json& opinion);

Json experience_record(const Json& persona, const Json& profile, const Json& constitution, const Json& catalog,
                       const Json& input, const Json& settings, int stress_turns);

} // namespace hi
