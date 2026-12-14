#include "kbu/data/pack.hpp"

#include <yyjson.h>

#include <algorithm>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>

namespace kbu::data {
namespace {

using domain::BatAttr;
using domain::Hand;
using domain::PitAttr;
using domain::Player;
using domain::Position;
using domain::RegisteredRole;

struct DocDeleter
{
    void operator()(yyjson_doc* doc) const { yyjson_doc_free(doc); }
};
using DocPtr = std::unique_ptr<yyjson_doc, DocDeleter>;

// 오류 위치(파일·경로)를 담아 메시지를 만드는 도우미.
class Ctx
{
public:
    explicit Ctx(std::string file) : file(std::move(file)) {}

    bool Fail(const std::string& path, const std::string& message)
    {
        if (error.empty()) {
            error = file + " " + path + ": " + message;
        }
        return false;
    }
    bool HasError() const { return !error.empty(); }
    const std::string& Message() const { return error; }

private:
    std::string file;
    std::string error;
};

Result<DocPtr> ReadJson(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return MakeError(ErrorCode::IoError, "파일을 열 수 없음: " + path.string());
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    const std::string text = buffer.str();
    yyjson_read_err err{};
    yyjson_doc* doc = yyjson_read_opts(const_cast<char*>(text.data()), text.size(), YYJSON_READ_NOFLAG, nullptr, &err);
    if (doc == nullptr) {
        return MakeError(ErrorCode::ParseError, path.filename().string() + " JSON 파싱 실패 (위치 " +
                                                    std::to_string(err.pos) + "): " + (err.msg ? err.msg : ""));
    }
    return DocPtr(doc);
}

bool GetString(Ctx& ctx, yyjson_val* obj, const char* key, const std::string& path, std::string& out)
{
    yyjson_val* v = yyjson_obj_get(obj, key);
    if (!yyjson_is_str(v)) {
        return ctx.Fail(path + "." + key, "문자열 필드가 필요함");
    }
    out = yyjson_get_str(v);
    return true;
}

bool GetNumber(Ctx& ctx, yyjson_val* obj, const char* key, const std::string& path, double& out, double lo, double hi)
{
    yyjson_val* v = yyjson_obj_get(obj, key);
    if (!yyjson_is_num(v)) {
        return ctx.Fail(path + "." + key, "숫자 필드가 필요함");
    }
    out = yyjson_get_num(v);
    if (out < lo || out > hi) {
        return ctx.Fail(path + "." + key, "범위 초과 (" + std::to_string(lo) + "~" + std::to_string(hi) + ")");
    }
    return true;
}

bool GetInt(Ctx& ctx, yyjson_val* obj, const char* key, const std::string& path, int& out, int lo, int hi)
{
    double d = 0.0;
    if (!GetNumber(ctx, obj, key, path, d, lo, hi)) {
        return false;
    }
    out = static_cast<int>(d);
    if (static_cast<double>(out) != d) {
        return ctx.Fail(path + "." + key, "정수가 필요함");
    }
    return true;
}

yyjson_val* GetArray(Ctx& ctx, yyjson_val* obj, const char* key, const std::string& path)
{
    yyjson_val* v = yyjson_obj_get(obj, key);
    if (!yyjson_is_arr(v)) {
        ctx.Fail(path + "." + key, "배열이 필요함");
        return nullptr;
    }
    return v;
}

bool ParseManifest(Ctx& ctx, yyjson_val* root, PackManifest& m)
{
    return GetString(ctx, root, "packId", "", m.packId) && GetString(ctx, root, "name", "", m.name) &&
           GetString(ctx, root, "version", "", m.version) &&
           GetInt(ctx, root, "schemaVersion", "", m.schemaVersion, 1, 1000) &&
           GetString(ctx, root, "license", "", m.license);
}

bool ParsePitchTypes(Ctx& ctx, yyjson_val* root, std::vector<domain::PitchTypeDef>& out)
{
    yyjson_val* arr = GetArray(ctx, root, "pitchTypes", "");
    if (arr == nullptr) {
        return false;
    }
    size_t idx = 0;
    size_t max = 0;
    yyjson_val* item = nullptr;
    yyjson_arr_foreach(arr, idx, max, item)
    {
        const std::string path = "pitchTypes[" + std::to_string(idx) + "]";
        domain::PitchTypeDef def;
        if (!GetString(ctx, item, "key", path, def.key) || !GetString(ctx, item, "nameKo", path, def.nameKo) ||
            !GetNumber(ctx, item, "veloRatio", path, def.veloRatio, 0.5, 1.1) ||
            !GetNumber(ctx, item, "breakXCm", path, def.breakXCm, -100.0, 100.0) ||
            !GetNumber(ctx, item, "breakZCm", path, def.breakZCm, -100.0, 100.0) ||
            !GetNumber(ctx, item, "staminaCost", path, def.staminaCost, 0.1, 5.0)) {
            return false;
        }
        def.isFastball = yyjson_get_bool(yyjson_obj_get(item, "isFastball"));
        for (const auto& existing : out) {
            if (existing.key == def.key) {
                return ctx.Fail(path, "구종 키 중복: " + def.key);
            }
        }
        out.push_back(std::move(def));
    }
    return true;
}

bool ParseStadiums(Ctx& ctx, yyjson_val* root, LoadedPack& pack)
{
    yyjson_val* arr = GetArray(ctx, root, "stadiums", "");
    if (arr == nullptr) {
        return false;
    }
    size_t idx = 0;
    size_t max = 0;
    yyjson_val* item = nullptr;
    yyjson_arr_foreach(arr, idx, max, item)
    {
        const std::string path = "stadiums[" + std::to_string(idx) + "]";
        domain::Stadium s;
        s.id = StadiumId(static_cast<std::uint32_t>(pack.stadiums.size()));
        std::string surface;
        std::string roof;
        if (!GetString(ctx, item, "id", path, s.sourceId) || !GetString(ctx, item, "nameKo", path, s.nameKo) ||
            !GetNumber(ctx, item, "foulTerritory", path, s.foulTerritory, 0.5, 1.5) ||
            !GetString(ctx, item, "surface", path, surface) || !GetString(ctx, item, "roof", path, roof) ||
            !GetInt(ctx, item, "capacity", path, s.capacity, 1000, 200000)) {
            return false;
        }
        if (surface == "grass") {
            s.surface = domain::Surface::Grass;
        } else if (surface == "turf") {
            s.surface = domain::Surface::Turf;
        } else {
            return ctx.Fail(path + ".surface", "grass 또는 turf");
        }
        if (roof == "open") {
            s.roof = domain::Roof::Open;
        } else if (roof == "dome") {
            s.roof = domain::Roof::Dome;
        } else {
            return ctx.Fail(path + ".roof", "open 또는 dome");
        }
        yyjson_val* fence = GetArray(ctx, item, "fence", path);
        if (fence == nullptr) {
            return false;
        }
        size_t fi = 0;
        size_t fmax = 0;
        yyjson_val* fp = nullptr;
        yyjson_arr_foreach(fence, fi, fmax, fp)
        {
            const std::string fpath = path + ".fence[" + std::to_string(fi) + "]";
            domain::FencePoint p;
            if (!GetNumber(ctx, fp, "angleDeg", fpath, p.angleDeg, -45.0, 45.0) ||
                !GetNumber(ctx, fp, "distanceCm", fpath, p.distanceCm, 6000.0, 16000.0) ||
                !GetNumber(ctx, fp, "heightCm", fpath, p.heightCm, 50.0, 2000.0)) {
                return false;
            }
            if (!s.fence.empty() && p.angleDeg <= s.fence.back().angleDeg) {
                return ctx.Fail(fpath, "펜스 각도는 오름차순이어야 함");
            }
            s.fence.push_back(p);
        }
        if (s.fence.size() < 5 || s.fence.front().angleDeg != -45.0 || s.fence.back().angleDeg != 45.0) {
            return ctx.Fail(path + ".fence", "5개 이상, -45도와 45도 지점을 포함해야 함");
        }
        for (const char* key : {"monthlyTempC", "monthlyRainProb"}) {
            yyjson_val* months = GetArray(ctx, item, key, path);
            if (months == nullptr) {
                return false;
            }
            if (yyjson_arr_size(months) != 12) {
                return ctx.Fail(path + "." + key, "12개월 값이 필요함");
            }
            auto& target = std::string_view(key) == "monthlyTempC" ? s.monthlyTempC : s.monthlyRainProb;
            for (size_t m = 0; m < 12; ++m) {
                yyjson_val* v = yyjson_arr_get(months, m);
                if (!yyjson_is_num(v)) {
                    return ctx.Fail(path + "." + key, "숫자가 필요함");
                }
                target[m] = yyjson_get_num(v);
            }
        }
        if (pack.stadiumIndex.contains(s.sourceId)) {
            return ctx.Fail(path + ".id", "구장 ID 중복: " + s.sourceId);
        }
        pack.stadiumIndex.emplace(s.sourceId, s.id.value);
        pack.stadiums.push_back(std::move(s));
    }
    return true;
}

template <typename Enum, std::size_t N, typename ParseFn>
bool ParseAttrBlock(Ctx& ctx, yyjson_val* block, const std::string& path,
                    std::array<std::uint8_t, N>& out, bool required, std::uint8_t defaultValue, ParseFn parse)
{
    out.fill(0);
    if (block == nullptr || yyjson_is_null(block)) {
        if (required) {
            return ctx.Fail(path, "능력치 블록이 필요함");
        }
        out.fill(defaultValue);
        return true;
    }
    if (!yyjson_is_obj(block)) {
        return ctx.Fail(path, "객체가 필요함");
    }
    size_t idx = 0;
    size_t max = 0;
    yyjson_val* key = nullptr;
    yyjson_val* val = nullptr;
    yyjson_obj_foreach(block, idx, max, key, val)
    {
        const std::string_view k = yyjson_get_str(key);
        const auto attr = parse(k);
        if (!attr) {
            return ctx.Fail(path + "." + std::string(k), "알 수 없는 능력치 키");
        }
        if (!yyjson_is_int(val)) {
            return ctx.Fail(path + "." + std::string(k), "정수가 필요함");
        }
        const auto v = yyjson_get_int(val);
        if (v < domain::kAttrMin || v > domain::kAttrMax) {
            return ctx.Fail(path + "." + std::string(k), "1~100 범위여야 함");
        }
        out[static_cast<std::size_t>(*attr)] = static_cast<std::uint8_t>(v);
    }
    for (std::size_t i = 0; i < N; ++i) {
        if (out[i] == 0) {
            if (required) {
                return ctx.Fail(path, "누락된 능력치 인덱스 " + std::to_string(i));
            }
            out[i] = defaultValue;
        }
    }
    return true;
}

bool ParsePlayers(Ctx& ctx, yyjson_val* root, LoadedPack& pack)
{
    yyjson_val* arr = GetArray(ctx, root, "players", "");
    if (arr == nullptr) {
        return false;
    }
    size_t idx = 0;
    size_t max = 0;
    yyjson_val* item = nullptr;
    yyjson_arr_foreach(arr, idx, max, item)
    {
        const std::string path = "players[" + std::to_string(idx) + "]";
        Player p;
        p.id = PlayerId(static_cast<std::uint32_t>(pack.players.size()));
        std::string birth;
        std::string throws;
        std::string bats;
        std::string role;
        std::string primary;
        if (!GetString(ctx, item, "id", path, p.sourceId) || !GetString(ctx, item, "nameKo", path, p.nameKo) ||
            !GetString(ctx, item, "birthDate", path, birth) || !GetString(ctx, item, "throws", path, throws) ||
            !GetString(ctx, item, "bats", path, bats) || !GetString(ctx, item, "role", path, role) ||
            !GetString(ctx, item, "primaryPosition", path, primary) ||
            !GetInt(ctx, item, "heightCm", path, p.heightCm, 150, 220) ||
            !GetInt(ctx, item, "weightKg", path, p.weightKg, 50, 160)) {
            return false;
        }
        auto digits = [&birth](std::size_t from, std::size_t count, int& out) {
            out = 0;
            for (std::size_t i = from; i < from + count; ++i) {
                if (birth[i] < '0' || birth[i] > '9') {
                    return false;
                }
                out = out * 10 + (birth[i] - '0');
            }
            return true;
        };
        if (birth.size() != 10 || birth[4] != '-' || birth[7] != '-' || !digits(0, 4, p.birthYear) ||
            !digits(5, 2, p.birthMonth) || !digits(8, 2, p.birthDay) || p.birthMonth < 1 || p.birthMonth > 12 ||
            p.birthDay < 1 || p.birthDay > 31) {
            return ctx.Fail(path + ".birthDate", "YYYY-MM-DD 형식이 필요함");
        }
        if (throws == "R") {
            p.throws = Hand::Right;
        } else if (throws == "L") {
            p.throws = Hand::Left;
        } else {
            return ctx.Fail(path + ".throws", "R 또는 L");
        }
        if (bats == "R") {
            p.bats = domain::BatSide::Right;
        } else if (bats == "L") {
            p.bats = domain::BatSide::Left;
        } else if (bats == "S") {
            p.bats = domain::BatSide::Switch;
        } else {
            return ctx.Fail(path + ".bats", "R, L, S 중 하나");
        }
        if (role == "pitcher") {
            p.role = RegisteredRole::Pitcher;
        } else if (role == "fielder") {
            p.role = RegisteredRole::Fielder;
        } else if (role == "twoway") {
            p.role = RegisteredRole::TwoWay;
        } else {
            return ctx.Fail(path + ".role", "pitcher, fielder, twoway 중 하나");
        }
        const auto primaryPos = domain::ParsePosition(primary);
        if (!primaryPos) {
            return ctx.Fail(path + ".primaryPosition", "알 수 없는 포지션");
        }
        p.primaryPosition = *primaryPos;

        yyjson_val* positions = yyjson_obj_get(item, "positions");
        if (!yyjson_is_obj(positions)) {
            return ctx.Fail(path + ".positions", "객체가 필요함");
        }
        size_t pi = 0;
        size_t pmax = 0;
        yyjson_val* pk = nullptr;
        yyjson_val* pv = nullptr;
        yyjson_obj_foreach(positions, pi, pmax, pk, pv)
        {
            const auto pos = domain::ParsePosition(yyjson_get_str(pk));
            if (!pos || !yyjson_is_int(pv) || yyjson_get_int(pv) < 1 || yyjson_get_int(pv) > 100) {
                return ctx.Fail(path + ".positions", std::string("잘못된 포지션 숙련도: ") + yyjson_get_str(pk));
            }
            p.positionSkill[domain::PositionIndex(*pos)] = static_cast<std::uint8_t>(yyjson_get_int(pv));
        }
        if (p.PositionSkill(p.primaryPosition) == 0) {
            return ctx.Fail(path + ".positions", "주 포지션 숙련도가 필요함");
        }

        const bool pitches = p.role != RegisteredRole::Fielder;
        const bool fields = p.role != RegisteredRole::Pitcher;
        if (!ParseAttrBlock<BatAttr>(ctx, yyjson_obj_get(item, "batting"), path + ".batting", p.bat, fields, 20,
                                     domain::ParseBatAttr) ||
            !ParseAttrBlock<PitAttr>(ctx, yyjson_obj_get(item, "pitching"), path + ".pitching", p.pit, pitches, 1,
                                     domain::ParsePitAttr) ||
            !ParseAttrBlock<domain::HiddenAttr>(ctx, yyjson_obj_get(item, "hidden"), path + ".hidden", p.hidden,
                                                false, domain::kAttrAverage, domain::ParseHiddenAttr)) {
            return false;
        }
        if (pitches) {
            if (!GetNumber(ctx, item, "fastballKmh", path, p.fastballKmh, 100.0, 170.0)) {
                return false;
            }
            yyjson_val* arsenal = GetArray(ctx, item, "arsenal", path);
            if (arsenal == nullptr) {
                return false;
            }
            size_t ai = 0;
            size_t amax = 0;
            yyjson_val* a = nullptr;
            yyjson_arr_foreach(arsenal, ai, amax, a)
            {
                const std::string apath = path + ".arsenal[" + std::to_string(ai) + "]";
                std::string type;
                int prof = 0;
                if (!GetString(ctx, a, "type", apath, type) || !GetInt(ctx, a, "proficiency", apath, prof, 1, 100)) {
                    return false;
                }
                const auto typeIndex = pack.FindPitchType(type);
                if (!typeIndex) {
                    return ctx.Fail(apath + ".type", "정의되지 않은 구종: " + type);
                }
                p.arsenal.push_back(domain::PitchSkill{*typeIndex, prof});
            }
            if (p.arsenal.empty()) {
                return ctx.Fail(path + ".arsenal", "투수는 구종이 1개 이상 필요함");
            }
        }
        yyjson_val* tend = yyjson_obj_get(item, "tendencies");
        if (yyjson_is_obj(tend)) {
            yyjson_val* tempo = yyjson_obj_get(tend, "tempo");
            if (yyjson_is_num(tempo)) {
                p.tendencies.tempo = yyjson_get_num(tempo);
            }
        }
        if (pack.playerIndex.contains(p.sourceId)) {
            return ctx.Fail(path + ".id", "선수 ID 중복: " + p.sourceId);
        }
        pack.playerIndex.emplace(p.sourceId, p.id.value);
        pack.players.push_back(std::move(p));
    }
    return true;
}

bool ParseTeams(Ctx& ctx, yyjson_val* root, LoadedPack& pack)
{
    yyjson_val* arr = GetArray(ctx, root, "teams", "");
    if (arr == nullptr) {
        return false;
    }
    std::vector<int> owner(pack.players.size(), -1);
    size_t idx = 0;
    size_t max = 0;
    yyjson_val* item = nullptr;
    yyjson_arr_foreach(arr, idx, max, item)
    {
        const std::string path = "teams[" + std::to_string(idx) + "]";
        domain::Team t;
        t.id = TeamId(static_cast<std::uint32_t>(pack.teams.size()));
        std::string stadium;
        if (!GetString(ctx, item, "id", path, t.sourceId) || !GetString(ctx, item, "nameKo", path, t.nameKo) ||
            !GetString(ctx, item, "shortName", path, t.shortName) ||
            !GetString(ctx, item, "homeStadium", path, stadium)) {
            return false;
        }
        const auto it = pack.stadiumIndex.find(stadium);
        if (it == pack.stadiumIndex.end()) {
            return ctx.Fail(path + ".homeStadium", "존재하지 않는 구장: " + stadium);
        }
        t.homeStadium = StadiumId(it->second);
        yyjson_val* mgr = yyjson_obj_get(item, "manager");
        if (!yyjson_is_obj(mgr) ||
            !GetNumber(ctx, mgr, "aggression", path + ".manager", t.manager.aggression, 0.0, 1.0) ||
            !GetNumber(ctx, mgr, "buntTendency", path + ".manager", t.manager.buntTendency, 0.0, 1.0) ||
            !GetNumber(ctx, mgr, "quickHook", path + ".manager", t.manager.quickHook, 0.0, 1.0) ||
            !GetInt(ctx, mgr, "starterPitchLimit", path + ".manager", t.manager.starterPitchLimit, 50, 150)) {
            return ctx.Fail(path + ".manager", "감독 성향 객체가 필요함");
        }
        yyjson_val* roster = GetArray(ctx, item, "roster", path);
        if (roster == nullptr) {
            return false;
        }
        size_t ri = 0;
        size_t rmax = 0;
        yyjson_val* r = nullptr;
        yyjson_arr_foreach(roster, ri, rmax, r)
        {
            if (!yyjson_is_str(r)) {
                return ctx.Fail(path + ".roster", "선수 ID 문자열이 필요함");
            }
            const auto pid = pack.FindPlayer(yyjson_get_str(r));
            if (!pid) {
                return ctx.Fail(path + ".roster", std::string("존재하지 않는 선수: ") + yyjson_get_str(r));
            }
            if (owner[pid->value] >= 0) {
                return ctx.Fail(path + ".roster", std::string("다른 구단에 이미 소속된 선수: ") + yyjson_get_str(r));
            }
            owner[pid->value] = static_cast<int>(t.id.value);
            t.roster.push_back(*pid);
        }
        if (pack.teamIndex.contains(t.sourceId)) {
            return ctx.Fail(path + ".id", "구단 ID 중복: " + t.sourceId);
        }
        pack.teamIndex.emplace(t.sourceId, t.id.value);
        pack.teams.push_back(std::move(t));
    }
    return true;
}

bool ParseRuleSets(Ctx& ctx, yyjson_val* root, LoadedPack& pack)
{
    yyjson_val* arr = GetArray(ctx, root, "rulesets", "");
    if (arr == nullptr) {
        return false;
    }
    size_t idx = 0;
    size_t max = 0;
    yyjson_val* item = nullptr;
    yyjson_arr_foreach(arr, idx, max, item)
    {
        const std::string path = "rulesets[" + std::to_string(idx) + "]";
        RuleSetDef def;
        if (!GetString(ctx, item, "id", path, def.id)) {
            return false;
        }
        yyjson_val* ext = yyjson_obj_get(item, "extends");
        if (yyjson_is_str(ext)) {
            def.extends = yyjson_get_str(ext);
        } else if (ext != nullptr && !yyjson_is_null(ext)) {
            return ctx.Fail(path + ".extends", "문자열 또는 null");
        }
        yyjson_val* values = yyjson_obj_get(item, "values");
        if (!yyjson_is_obj(values)) {
            return ctx.Fail(path + ".values", "객체가 필요함");
        }
        size_t vi = 0;
        size_t vmax = 0;
        yyjson_val* vk = nullptr;
        yyjson_val* vv = nullptr;
        yyjson_obj_foreach(values, vi, vmax, vk, vv)
        {
            RuleValueDef rv;
            rv.key = yyjson_get_str(vk);
            const std::string vpath = path + ".values." + rv.key;
            if (yyjson_is_num(vv)) {
                rv.value = yyjson_get_num(vv);
            } else if (yyjson_is_bool(vv)) {
                rv.value = yyjson_get_bool(vv) ? 1.0 : 0.0;
            } else if (yyjson_is_obj(vv)) {
                yyjson_val* v = yyjson_obj_get(vv, "value");
                if (yyjson_is_num(v)) {
                    rv.value = yyjson_get_num(v);
                } else if (yyjson_is_bool(v)) {
                    rv.value = yyjson_get_bool(v) ? 1.0 : 0.0;
                } else {
                    return ctx.Fail(vpath, "value 는 숫자 또는 불리언");
                }
                rv.assumed = yyjson_get_bool(yyjson_obj_get(vv, "assumed"));
                yyjson_val* src = yyjson_obj_get(vv, "source");
                if (yyjson_is_str(src)) {
                    rv.source = yyjson_get_str(src);
                }
            } else {
                return ctx.Fail(vpath, "숫자, 불리언, 또는 {value, assumed, source} 객체");
            }
            def.values.push_back(std::move(rv));
        }
        if (pack.FindRuleSet(def.id) != nullptr) {
            return ctx.Fail(path + ".id", "RuleSet ID 중복: " + def.id);
        }
        pack.rulesets.push_back(std::move(def));
    }
    for (const auto& rs : pack.rulesets) {
        if (!rs.extends.empty() && pack.FindRuleSet(rs.extends) == nullptr) {
            return ctx.Fail("rulesets." + rs.id, "상속 대상 없음: " + rs.extends);
        }
        // 순환 상속 검사
        std::set<std::string> seen;
        const RuleSetDef* cur = &rs;
        while (cur != nullptr && !cur->extends.empty()) {
            if (!seen.insert(cur->id).second) {
                return ctx.Fail("rulesets." + rs.id, "순환 상속");
            }
            cur = pack.FindRuleSet(cur->extends);
        }
    }
    return true;
}

bool ParseCalibration(Ctx& ctx, yyjson_val* root, LoadedPack& pack)
{
    yyjson_val* values = yyjson_obj_get(root, "values");
    if (!yyjson_is_obj(values)) {
        return ctx.Fail("values", "객체가 필요함");
    }
    size_t idx = 0;
    size_t max = 0;
    yyjson_val* k = nullptr;
    yyjson_val* v = nullptr;
    yyjson_obj_foreach(values, idx, max, k, v)
    {
        if (!yyjson_is_num(v)) {
            return ctx.Fail(std::string("values.") + yyjson_get_str(k), "숫자가 필요함");
        }
        pack.calibration.emplace_back(yyjson_get_str(k), yyjson_get_num(v));
    }
    std::sort(pack.calibration.begin(), pack.calibration.end());
    for (std::size_t i = 1; i < pack.calibration.size(); ++i) {
        if (pack.calibration[i].first == pack.calibration[i - 1].first) {
            return ctx.Fail("values." + pack.calibration[i].first, "키 중복");
        }
    }
    return true;
}

template <typename Fn>
Status LoadFile(const std::filesystem::path& dir, const char* fileName, Fn parse)
{
    auto doc = ReadJson(dir / fileName);
    if (!doc) {
        return doc.GetError();
    }
    Ctx ctx(fileName);
    yyjson_val* root = yyjson_doc_get_root(doc.Value().get());
    if (!yyjson_is_obj(root)) {
        return MakeError(ErrorCode::ValidationError, std::string(fileName) + ": 최상위는 객체여야 함");
    }
    if (!parse(ctx, root)) {
        return MakeError(ErrorCode::ValidationError, ctx.Message());
    }
    return Status::Success();
}

} // namespace

const domain::Player& LoadedPack::GetPlayer(PlayerId id) const
{
    KBU_ASSERT(id.IsValid() && id.value < players.size());
    return players[id.value];
}

const domain::Team& LoadedPack::GetTeam(TeamId id) const
{
    KBU_ASSERT(id.IsValid() && id.value < teams.size());
    return teams[id.value];
}

const domain::Stadium& LoadedPack::GetStadium(StadiumId id) const
{
    KBU_ASSERT(id.IsValid() && id.value < stadiums.size());
    return stadiums[id.value];
}

std::optional<PlayerId> LoadedPack::FindPlayer(std::string_view sourceId) const
{
    const auto it = playerIndex.find(std::string(sourceId));
    return it == playerIndex.end() ? std::nullopt : std::optional<PlayerId>(PlayerId(it->second));
}

std::optional<TeamId> LoadedPack::FindTeam(std::string_view sourceId) const
{
    const auto it = teamIndex.find(std::string(sourceId));
    return it == teamIndex.end() ? std::nullopt : std::optional<TeamId>(TeamId(it->second));
}

std::optional<std::uint16_t> LoadedPack::FindPitchType(std::string_view key) const
{
    for (std::size_t i = 0; i < pitchTypes.size(); ++i) {
        if (pitchTypes[i].key == key) {
            return static_cast<std::uint16_t>(i);
        }
    }
    return std::nullopt;
}

const RuleSetDef* LoadedPack::FindRuleSet(std::string_view id) const
{
    for (const auto& rs : rulesets) {
        if (rs.id == id) {
            return &rs;
        }
    }
    return nullptr;
}

std::optional<double> LoadedPack::FindCalibration(std::string_view key) const
{
    const auto it = std::lower_bound(calibration.begin(), calibration.end(), key,
                                     [](const auto& entry, std::string_view k) { return entry.first < k; });
    if (it != calibration.end() && it->first == key) {
        return it->second;
    }
    return std::nullopt;
}

Result<LoadedPack> LoadPack(const std::filesystem::path& directory)
{
    LoadedPack pack;
    Status st = LoadFile(directory, "manifest.json",
                         [&](Ctx& ctx, yyjson_val* root) { return ParseManifest(ctx, root, pack.manifest); });
    if (!st) {
        return st.GetError();
    }
    if (pack.manifest.schemaVersion != kSupportedSchemaVersion) {
        return MakeError(ErrorCode::ValidationError,
                         "지원하지 않는 스키마 버전: " + std::to_string(pack.manifest.schemaVersion));
    }
    const std::pair<const char*, bool (*)(Ctx&, yyjson_val*, LoadedPack&)> steps[] = {
        {"definitions.json",
         [](Ctx& ctx, yyjson_val* root, LoadedPack& p) { return ParsePitchTypes(ctx, root, p.pitchTypes); }},
        {"stadiums.json", ParseStadiums},
        {"players.json", ParsePlayers},
        {"teams.json", ParseTeams},
        {"rulesets.json", ParseRuleSets},
        {"calibration.json", ParseCalibration},
    };
    for (const auto& [file, fn] : steps) {
        st = LoadFile(directory, file, [&](Ctx& ctx, yyjson_val* root) { return fn(ctx, root, pack); });
        if (!st) {
            return st.GetError();
        }
    }
    return pack;
}

} // namespace kbu::data
