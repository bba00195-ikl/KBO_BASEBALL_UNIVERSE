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
        KBU_F(allStarMmdd), KBU_F(allStarRosterSize), KBU_F(allStarFanShare), KBU_F(hrDerbySwings), KBU_F(hrDerbyEntrants),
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
    if (out.p.mvpVoters < 1 || out.p.allStarRosterSize < 12 || out.p.intlRosterSize < 10) {
        return Bad("값 범위 오류");
    }
    return out;
}

} // namespace kbu::universe