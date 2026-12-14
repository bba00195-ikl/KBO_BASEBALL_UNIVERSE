#include "kbu/universe/league_params.hpp"

#include <yyjson.h>

#include <fstream>
#include <set>
#include <sstream>

namespace kbu::universe {

namespace {

using Member = double LeagueParams::*;
const std::vector<std::pair<std::string_view, Member>>& Fields()
{
    static const std::vector<std::pair<std::string_view, Member>> f = {
#define KBU_F(x) {#x, &LeagueParams::x}
        KBU_F(mvpVoters), KBU_F(voteNoiseSd), KBU_F(mvpTitleBonus), KBU_F(mvpTeamRankCoef),
        KBU_F(rookieMaxServiceYears), KBU_F(rookieMaxPriorPa), KBU_F(rookieMaxPriorOuts),
        KBU_F(ggMinGamesShare), KBU_F(ggPitcherMinIpShare), KBU_F(ggDhMinPaShare),
        KBU_F(defenseVoteShare), KBU_F(defenseMinInningsShare), KBU_F(awardMoraleBonus), KBU_F(awardPopularity),
        KBU_F(allStarMmdd), KBU_F(allStarRosterSize), KBU_F(allStarFanShare), KBU_F(hrDerbySwings), KBU_F(hrDerbyEntrants), KBU_F(hrDerbyExitBonusKmh), KBU_F(hrDerbyLaunchDeg),
        KBU_F(intlRosterSize), KBU_F(intlTeamCap), KBU_F(intlStrengthCoef), KBU_F(intlInjuryChance), KBU_F(intlServiceDaysAward),
#undef KBU_F
    };
    return f;
}

Error Bad(const std::string& what)
{
    return MakeError(ErrorCode::ValidationError, "league_params.json: " + what);
}

} // namespace

Result<LeagueParamsAll> LoadLeagueParams(const std::filesystem::path& packDir, const data::LoadedPack& pack)
{
    (void)pack;
    const auto file = packDir / "league_params.json";
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return MakeError(ErrorCode::NotFound, "league_params.json 이 필요함 (5단계 M4)");
    }
    std::stringstream ss;
    ss << in.rdbuf();
    std::string text = ss.str();
    yyjson_read_err err{};
    yyjson_doc* doc = yyjson_read_opts(text.data(), text.size(), YYJSON_READ_NOFLAG, nullptr, &err);
    if (doc == nullptr) {
        return Bad(std::string("JSON 오류: ") + err.msg);
    }
    struct DocGuard
    {
        yyjson_doc* d;
        ~DocGuard() { yyjson_doc_free(d); }
    } guard{doc};
    yyjson_val* root = yyjson_doc_get_root(doc);
    LeagueParamsAll out;
    yyjson_val* values = yyjson_obj_get(root, "values");
    if (!yyjson_is_obj(values)) {
        return Bad("values 없음");
    }
    std::set<std::string_view> known;
    for (const auto& [key, member] : Fields()) {
        known.insert(key);
        yyjson_val* v = yyjson_obj_getn(values, key.data(), key.size());
        if (!yyjson_is_num(v)) {
            return Bad("키 누락 '" + std::string(key) + "'");
        }
        out.p.*member = yyjson_get_num(v);
    }
    yyjson_obj_iter it = yyjson_obj_iter_with(values);
    for (yyjson_val* k = yyjson_obj_iter_next(&it); k != nullptr; k = yyjson_obj_iter_next(&it)) {
        if (known.count(yyjson_get_str(k)) == 0) {
            return Bad(std::string("알 수 없는 키 '") + yyjson_get_str(k) + "'");
        }
    }
    yyjson_val* tours = yyjson_obj_get(root, "tournaments");
    if (tours != nullptr) {
        if (!yyjson_is_arr(tours)) {
            return Bad("tournaments 는 배열");
        }
        std::size_t idx = 0;
        std::size_t max = 0;
        yyjson_val* t = nullptr;
        yyjson_arr_foreach(tours, idx, max, t)
        {
            TournamentDef d;
            auto str = [&](const char* k) { yyjson_val* v = yyjson_obj_get(t, k); return yyjson_is_str(v) ? std::string(yyjson_get_str(v)) : std::string(); };
            auto num = [&](const char* k, double def) { yyjson_val* v = yyjson_obj_get(t, k); return yyjson_is_num(v) ? yyjson_get_num(v) : def; };
            auto flag = [&](const char* k) { yyjson_val* v = yyjson_obj_get(t, k); return yyjson_is_bool(v) && yyjson_get_bool(v); };
            d.id = str("id");
            d.nameKo = str("nameKo");
            d.firstYear = static_cast<int>(num("firstYear", 0));
            d.cycleYears = static_cast<int>(num("cycleYears", 4));
            d.startMmdd = static_cast<int>(num("startMmdd", 0));
            d.days = static_cast<int>(num("days", 10));
            d.maxAge = static_cast<int>(num("maxAge", 0));
            d.overAgeSlots = static_cast<int>(num("overAgeSlots", 0));
            d.leagueBreak = flag("leagueBreak");
            d.exemptionOnGold = flag("exemptionOnGold");
            yyjson_val* opp = yyjson_obj_get(t, "opponents");
            if (yyjson_is_obj(opp)) {
                yyjson_obj_iter oi = yyjson_obj_iter_with(opp);
                for (yyjson_val* k = yyjson_obj_iter_next(&oi); k != nullptr; k = yyjson_obj_iter_next(&oi)) {
                    d.opponents.emplace_back(yyjson_get_str(k), yyjson_get_num(yyjson_obj_iter_get_val(k)));
                }
            }
            if (d.id.empty() || d.firstYear <= 0 || d.cycleYears <= 0 || d.startMmdd <= 0 || d.opponents.empty()) {
                return Bad("대회 정의 오류: " + d.id);
            }
            out.tournaments.push_back(std::move(d));
        }
    }
    yyjson_val* pr = yyjson_obj_get(root, "promotion");
    if (pr != nullptr) {
        if (!yyjson_is_arr(pr)) {
            return Bad("promotion 은 배열");
        }
        std::size_t pi = 0;
        std::size_t pm = 0;
        yyjson_val* r = nullptr;
        yyjson_arr_foreach(pr, pi, pm, r)
        {
            PromotionRule rule;
            yyjson_val* up = yyjson_obj_get(r, "upper");
            yyjson_val* lo = yyjson_obj_get(r, "lower");
            yyjson_val* cnt = yyjson_obj_get(r, "count");
            yyjson_val* sh = yyjson_obj_get(r, "lowerBroadcastShare");
            if (!yyjson_is_str(up) || !yyjson_is_str(lo) || !yyjson_is_int(cnt) || yyjson_get_int(cnt) < 1) {
                return Bad("promotion 항목에 upper, lower, count(≥1) 필요");
            }
            rule.upper = yyjson_get_str(up);
            rule.lower = yyjson_get_str(lo);
            rule.count = static_cast<int>(yyjson_get_int(cnt));
            if (yyjson_is_num(sh)) {
                rule.lowerBroadcastShare = yyjson_get_num(sh);
            }
            int ui = -1;
            int li = -1;
            for (std::size_t k = 0; k < pack.leagues.size(); ++k) {
                ui = pack.leagues[k].sourceId == rule.upper ? static_cast<int>(k) : ui;
                li = pack.leagues[k].sourceId == rule.lower ? static_cast<int>(k) : li;
            }
            if (ui < 0 || li < 0 || ui == li) {
                return Bad("promotion 리그 ID 오류 " + rule.upper + " / " + rule.lower);
            }
            if (!pack.leagues[static_cast<std::size_t>(ui)].divisions.empty() || !pack.leagues[static_cast<std::size_t>(li)].divisions.empty() ||
                pack.leagues[static_cast<std::size_t>(ui)].level != pack.leagues[static_cast<std::size_t>(li)].level) {
                return Bad("승강제는 지구 없는 같은 등급 리그끼리만");
            }
            out.promotion.push_back(std::move(rule));
        }
    }
    yyjson_val* as = yyjson_obj_get(root, "allStar");
    if (yyjson_is_obj(as)) {
        yyjson_val* groups = yyjson_obj_get(as, "groups");
        yyjson_val* names = yyjson_obj_get(as, "names");
        for (std::size_t k = 0; k < 2; ++k) {
            yyjson_val* g = yyjson_is_arr(groups) ? yyjson_arr_get(groups, k) : nullptr;
            std::size_t i2 = 0;
            std::size_t m2 = 0;
            yyjson_val* v = nullptr;
            if (yyjson_is_arr(g)) {
                yyjson_arr_foreach(g, i2, m2, v)
                {
                    if (yyjson_is_str(v)) {
                        out.allStarGroups[k].emplace_back(yyjson_get_str(v));
                    }
                }
            }
            yyjson_val* nm = yyjson_is_arr(names) ? yyjson_arr_get(names, k) : nullptr;
            if (yyjson_is_str(nm)) {
                out.allStarNames[k] = yyjson_get_str(nm);
            }
        }
    }
    if (out.p.mvpVoters < 1 || out.p.allStarRosterSize < 12 || out.p.intlRosterSize < 10) {
        return Bad("값 범위 오류");
    }
    return out;
}

} // namespace kbu::universe