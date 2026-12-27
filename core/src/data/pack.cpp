#include "kbu/data/pack.hpp"
#include "kbu/domain/uniform.hpp"

#include <yyjson.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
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
    if (!(GetString(ctx, root, "packId", "", m.packId) && GetString(ctx, root, "name", "", m.name) &&
          GetString(ctx, root, "version", "", m.version) &&
          GetInt(ctx, root, "schemaVersion", "", m.schemaVersion, 1, 1000) &&
          GetString(ctx, root, "license", "", m.license))) {
        return false;
    }
    // 선택: 이 팩으로 새 유니버스를 만들 때의 기본 시작 연도
    return yyjson_obj_get(root, "startYear") == nullptr || GetInt(ctx, root, "startYear", "", m.startYear, 1982, 2200);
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

// 외국인 시장 후보 정보 (docs/30): 리그·국적은 한글로, 기록은 한 줄 요약으로
domain::MarketInfo ReadMarketInfo(yyjson_val* mk)
{
    auto str = [&](const char* k) {
        yyjson_val* v = yyjson_obj_get(mk, k);
        return yyjson_is_str(v) ? std::string(yyjson_get_str(v)) : std::string();
    };
    domain::MarketInfo m;
    const std::string league = str("league");
    m.league = league == "AAA" ? "트리플A" : league == "NPB1" ? "NPB 1군" : league == "NPB2" ? "NPB 2군" : league == "ABL" ? "호주리그" : league;
    m.team = str("team");
    static const std::pair<const char*, const char*> kCountry[] = {
        {"USA", "미국"}, {"Japan", "일본"}, {"Australia", "호주"}, {"Dominican Republic", "도미니카공화국"}, {"Venezuela", "베네수엘라"},
        {"Puerto Rico", "푸에르토리코"}, {"Cuba", "쿠바"}, {"Canada", "캐나다"}, {"Mexico", "멕시코"}, {"Nicaragua", "니카라과"},
        {"Taiwan", "대만"}, {"Bahamas", "바하마"}, {"Panama", "파나마"}, {"Colombia", "콜롬비아"}, {"Korea", "한국"},
        {"Netherlands", "네덜란드"}, {"Curacao", "퀴라소"}, {"Aruba", "아루바"}, {"Brazil", "브라질"}, {"Germany", "독일"},
        {"United Kingdom", "영국"}, {"South Africa", "남아공"}, {"New Zealand", "뉴질랜드"}, {"Honduras", "온두라스"}};
    m.country = str("country");
    for (const auto& [en, ko] : kCountry) {
        if (m.country == en) {
            m.country = ko;
        }
    }
    yyjson_val* line = yyjson_obj_get(mk, "line");
    auto num = [&](const char* k, double& out) {
        yyjson_val* v = yyjson_obj_get(line, k);
        if (!yyjson_is_num(v)) {
            return false;
        }
        out = yyjson_get_num(v);
        return true;
    };
    char buf[160];
    double pa = 0, avg = 0, obp = 0, slg = 0, hr = 0, ip = 0, era = 0, so = 0, bb = 0, g = 0;
    if (yyjson_is_obj(line) && num("PA", pa) && num("AVG", avg) && num("OBP", obp) && num("SLG", slg)) {
        num("HR", hr);
        auto rate = [](double v) {
            char b[8];
            std::snprintf(b, sizeof(b), "%.3f", v);
            return std::string(b[0] == '0' ? b + 1 : b); // .340
        };
        std::snprintf(buf, sizeof(buf), "%d타석 %s/%s/%s, %d홈런", static_cast<int>(pa), rate(avg).c_str(), rate(obp).c_str(), rate(slg).c_str(), static_cast<int>(hr));
        m.line = buf;
    } else if (yyjson_is_obj(line) && num("IP", ip) && num("ERA", era)) {
        num("SO", so);
        num("BB", bb);
        num("G", g);
        const int whole = static_cast<int>(ip + 1e-6);
        const int third = static_cast<int>((ip - whole) * 3.0 + 0.5); // 38.3 → 38⅓
        static const char* kThird[] = {"", "⅓", "⅔", ""};
        std::snprintf(buf, sizeof(buf), "%d경기 %d%s이닝, 평균자책 %.2f, 삼진 %d, 볼넷 %d", static_cast<int>(g), whole + (third == 3 ? 1 : 0), kThird[third],
                      era, static_cast<int>(so), static_cast<int>(bb));
        m.line = buf;
    }
    return m;
}

// players.json 의 career.org (구단 ID) — teams.json 을 읽은 뒤 해석
thread_local std::vector<std::pair<std::uint32_t, std::string>> pendingOrgs;

bool ParsePlayers(Ctx& ctx, yyjson_val* root, LoadedPack& pack)
{
    pendingOrgs.clear();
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
        InitialCareer career;
        if (yyjson_val* o = yyjson_obj_get(item, "origin"); o != nullptr) {
            const std::string_view s = yyjson_is_str(o) ? yyjson_get_str(o) : "";
            if (s == "domestic") {
                p.origin = domain::Origin::Domestic;
            } else if (s == "foreign") {
                p.origin = domain::Origin::Foreign;
            } else if (s == "asia") {
                p.origin = domain::Origin::AsiaQuota;
            } else {
                return ctx.Fail(path + ".origin", "domestic, foreign, asia 중 하나");
            }
        }
        if (yyjson_val* e = yyjson_obj_get(item, "entryPath"); e != nullptr) {
            const std::string_view s = yyjson_is_str(e) ? yyjson_get_str(e) : "";
            if (s == "highschool") {
                p.entryPath = domain::EntryPath::HighSchool;
            } else if (s == "college") {
                p.entryPath = domain::EntryPath::College;
            } else if (s == "overseas") {
                p.entryPath = domain::EntryPath::Overseas;
            } else if (s == "independent") {
                p.entryPath = domain::EntryPath::Independent;
            } else if (s == "foreign") {
                p.entryPath = domain::EntryPath::Foreign;
            } else {
                return ctx.Fail(path + ".entryPath", "highschool, college, overseas, independent, foreign 중 하나");
            }
        }
        if (yyjson_obj_get(item, "entryYear") != nullptr && !GetInt(ctx, item, "entryYear", path, p.entryYear, 1900, 3000)) {
            return false;
        }
        if (yyjson_val* c = yyjson_obj_get(item, "career"); c != nullptr) {
            const std::string cpath = path + ".career";
            if (!yyjson_is_obj(c)) {
                return ctx.Fail(cpath, "객체가 필요함");
            }
            career.developmental = yyjson_get_bool(yyjson_obj_get(c, "developmental"));
            if (yyjson_obj_get(c, "serviceDays") != nullptr &&
                !GetInt(ctx, c, "serviceDays", cpath, career.serviceDays, 0, 20000)) {
                return false;
            }
            if (yyjson_val* u = yyjson_obj_get(c, "uniformNumber"); yyjson_is_str(u)) { // "0", "02"
                career.uniformNumber = domain::ParseUniform(yyjson_get_str(u));
                if (career.uniformNumber < 0) {
                    return ctx.Fail(cpath + ".uniformNumber", "등번호를 읽을 수 없음");
                }
            } else if (u != nullptr &&
                !GetInt(ctx, c, "uniformNumber", cpath, career.uniformNumber, 0, 199)) { // KBO 육성선수는 100번대
                return false;
            }
            if (yyjson_val* m = yyjson_obj_get(c, "military"); m != nullptr) {
                const std::string_view s = yyjson_is_str(m) ? yyjson_get_str(m) : "";
                if (s == "pending") {
                    career.military = MilitaryStatus::Pending;
                } else if (s == "sangmu") {
                    career.military = MilitaryStatus::ServingSangmu;
                } else if (s == "active") {
                    career.military = MilitaryStatus::ServingActive;
                } else if (s == "completed") {
                    career.military = MilitaryStatus::Completed;
                } else if (s == "exempt") {
                    career.military = MilitaryStatus::Exempt;
                } else {
                    return ctx.Fail(cpath + ".military", "pending, sangmu, active, completed, exempt 중 하나");
                }
            }
            if (career.military == MilitaryStatus::ServingSangmu || career.military == MilitaryStatus::ServingActive) {
                if (!GetString(ctx, c, "enlistDate", cpath, career.enlistDate) ||
                    !GetString(ctx, c, "dischargeDate", cpath, career.dischargeDate)) {
                    return false;
                }
            }
            if (yyjson_val* org = yyjson_obj_get(c, "org"); org != nullptr) {
                if (!yyjson_is_str(org)) {
                    return ctx.Fail(cpath + ".org", "구단 ID 문자열");
                }
                // 구단은 teams.json 에서 읽으므로 이름만 보관해 두고 ParseTeams 뒤에 해석한다
                pendingOrgs.emplace_back(p.id.value, yyjson_get_str(org));
            }
        }
        yyjson_val* tend = yyjson_obj_get(item, "tendencies");
        if (yyjson_is_obj(tend)) {
            yyjson_val* tempo = yyjson_obj_get(tend, "tempo");
            if (yyjson_is_num(tempo)) {
                p.tendencies.tempo = yyjson_get_num(tempo);
            }
        }
        if (yyjson_val* mk = yyjson_obj_get(item, "market"); yyjson_is_obj(mk)) {
            p.market = ReadMarketInfo(mk);
        }
        if (pack.playerIndex.contains(p.sourceId)) {
            return ctx.Fail(path + ".id", "선수 ID 중복: " + p.sourceId);
        }
        pack.playerIndex.emplace(p.sourceId, p.id.value);
        pack.players.push_back(std::move(p));
        pack.careers.push_back(career);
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
        if (yyjson_val* lv = yyjson_obj_get(item, "level"); lv != nullptr) {
            const std::string_view s = yyjson_is_str(lv) ? yyjson_get_str(lv) : "";
            if (s == "first") {
                t.level = domain::TeamLevel::First;
            } else if (s == "futures") {
                t.level = domain::TeamLevel::Futures;
            } else if (s == "military") {
                t.level = domain::TeamLevel::Military;
            } else if (s == "independent") {
                t.level = domain::TeamLevel::Independent;
            } else {
                return ctx.Fail(path + ".level", "first, futures, military, independent 중 하나");
            }
        }
        if (yyjson_val* pr = yyjson_obj_get(item, "parent"); pr != nullptr) {
            const auto pid = yyjson_is_str(pr) ? pack.FindTeam(yyjson_get_str(pr)) : std::nullopt;
            if (!pid || pack.GetTeam(*pid).level != domain::TeamLevel::First) {
                return ctx.Fail(path + ".parent", "앞에 정의된 1군 구단 ID 가 필요함");
            }
            t.parent = *pid;
        }
        if ((t.level == domain::TeamLevel::Futures) != t.parent.IsValid()) {
            return ctx.Fail(path + ".parent", "퓨처스 팀은 모구단이 필요하고, 다른 팀은 모구단이 없어야 함");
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
    // 보유 구단: career.org 가 우선, 없으면 로스터 (퓨처스 팀은 모구단, 독립 구단은 자기 자신)
    for (const auto& team : pack.teams) {
        const TeamId org = team.level == domain::TeamLevel::Futures ? team.parent : team.id;
        for (PlayerId pid : team.roster) {
            if (team.level != domain::TeamLevel::Military) {
                pack.careers[pid.value].org = org;
            }
        }
    }
    for (const auto& [pidx, orgId] : pendingOrgs) {
        const auto tid = pack.FindTeam(orgId);
        if (!tid || (pack.GetTeam(*tid).level != domain::TeamLevel::First &&
                     pack.GetTeam(*tid).level != domain::TeamLevel::Independent)) {
            return ctx.Fail("players " + pack.players[pidx].sourceId, "career.org 는 1군 또는 독립 구단: " + orgId);
        }
        pack.careers[pidx].org = *tid;
    }
    for (const auto& team : pack.teams) {
        if (team.level == domain::TeamLevel::Military) {
            for (PlayerId pid : team.roster) {
                if (pack.careers[pid.value].military != MilitaryStatus::ServingSangmu ||
                    !pack.careers[pid.value].org.IsValid()) {
                    return ctx.Fail(team.sourceId, "군 팀 선수는 상무 복무 중 + 원소속 구단 필요: " +
                                                       pack.players[pid.value].sourceId);
                }
            }
        }
    }
    pendingOrgs.clear();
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

bool ParseNumberMap(Ctx& ctx, yyjson_val* root, std::vector<std::pair<std::string, double>>& out)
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
        out.emplace_back(yyjson_get_str(k), yyjson_get_num(v));
    }
    std::sort(out.begin(), out.end());
    for (std::size_t i = 1; i < out.size(); ++i) {
        if (out[i].first == out[i - 1].first) {
            return ctx.Fail("values." + out[i].first, "키 중복");
        }
    }
    return true;
}

bool ParseSlot(Ctx& ctx, yyjson_val* v, const std::string& path, domain::BracketSlot& slot)
{
    if (!yyjson_is_str(v)) {
        return ctx.Fail(path, "\"seed:N\" 또는 \"winner:라운드ID\" 문자열이 필요함");
    }
    const std::string s = yyjson_get_str(v);
    if (s.rfind("seed:", 0) == 0) {
        slot.kind = domain::BracketSlot::Kind::Seed;
        slot.seed = std::atoi(s.c_str() + 5);
        if (slot.seed < 1 || slot.seed > 64) {
            return ctx.Fail(path, "시드 범위 1~64");
        }
        return true;
    }
    if (s.rfind("div:", 0) == 0) { // div:지구번호:순위 (0부터 지구, 1부터 순위)
        slot.kind = domain::BracketSlot::Kind::DivisionSeed;
        const auto colon = s.find(':', 4);
        if (colon == std::string::npos) {
            return ctx.Fail(path, "\"div:지구:순위\" 형식");
        }
        slot.division = std::atoi(s.c_str() + 4);
        slot.seed = std::atoi(s.c_str() + colon + 1);
        if (slot.division < 0 || slot.seed < 1 || slot.seed > 64) {
            return ctx.Fail(path, "지구·순위 범위 오류");
        }
        return true;
    }
    if (s.rfind("winner:", 0) == 0 && s.size() > 7) {
        slot.kind = domain::BracketSlot::Kind::Winner;
        slot.roundId = s.substr(7);
        return true;
    }
    return ctx.Fail(path, "알 수 없는 참가자 지정: " + s);
}

bool ParseLeagues(Ctx& ctx, yyjson_val* root, LoadedPack& pack)
{
    yyjson_val* arr = GetArray(ctx, root, "leagues", "");
    if (arr == nullptr) {
        return false;
    }
    size_t idx = 0;
    size_t max = 0;
    yyjson_val* item = nullptr;
    std::vector<int> owner(pack.teams.size(), -1);
    yyjson_arr_foreach(arr, idx, max, item)
    {
        const std::string path = "leagues[" + std::to_string(idx) + "]";
        domain::LeagueDef def;
        std::string level;
        if (!GetString(ctx, item, "id", path, def.sourceId) || !GetString(ctx, item, "nameKo", path, def.nameKo) ||
            !GetString(ctx, item, "level", path, level) ||
            !GetString(ctx, item, "rulesetPrefix", path, def.rulesetPrefix) ||
            !GetString(ctx, item, "postseasonRulesetSuffix", path, def.postseasonRulesetSuffix)) {
            return false;
        }
        if (level == "first") {
            def.level = domain::LeagueLevel::First;
        } else if (level == "futures") {
            def.level = domain::LeagueLevel::Futures;
        } else if (level == "custom") {
            def.level = domain::LeagueLevel::Custom;
        } else {
            return ctx.Fail(path + ".level", "first, futures, custom 중 하나");
        }
        yyjson_val* teams = GetArray(ctx, item, "teams", path);
        if (teams == nullptr) {
            return false;
        }
        size_t ti = 0;
        size_t tmax = 0;
        yyjson_val* t = nullptr;
        yyjson_arr_foreach(teams, ti, tmax, t)
        {
            const auto id = yyjson_is_str(t) ? pack.FindTeam(yyjson_get_str(t)) : std::nullopt;
            if (!id) {
                return ctx.Fail(path + ".teams[" + std::to_string(ti) + "]", "존재하지 않는 구단");
            }
            if (owner[id->value] >= 0) {
                return ctx.Fail(path + ".teams", "한 구단은 한 리그에만 소속 (07 §3.10)");
            }
            owner[id->value] = static_cast<int>(idx);
            def.teams.push_back(*id);
        }
        if (def.teams.size() < 2) {
            return ctx.Fail(path + ".teams", "2팀 이상 필요");
        }
        if (yyjson_val* divs = yyjson_obj_get(item, "divisions"); divs != nullptr) {
            if (!yyjson_is_arr(divs) || yyjson_arr_size(divs) < 2) {
                return ctx.Fail(path + ".divisions", "지구 2개 이상의 배열");
            }
            std::set<std::uint32_t> seen;
            size_t di = 0;
            size_t dmax = 0;
            yyjson_val* d = nullptr;
            yyjson_arr_foreach(divs, di, dmax, d)
            {
                const std::string dpath = path + ".divisions[" + std::to_string(di) + "]";
                std::string name;
                yyjson_val* dteams = yyjson_is_obj(d) ? GetArray(ctx, d, "teams", dpath) : nullptr;
                if (dteams == nullptr || !GetString(ctx, d, "nameKo", dpath, name)) {
                    return ctx.Fail(dpath, "nameKo, teams 가 필요함");
                }
                std::vector<TeamId> members;
                size_t ki = 0;
                size_t kmax = 0;
                yyjson_val* k = nullptr;
                yyjson_arr_foreach(dteams, ki, kmax, k)
                {
                    const auto id = yyjson_is_str(k) ? pack.FindTeam(yyjson_get_str(k)) : std::nullopt;
                    if (!id || std::find(def.teams.begin(), def.teams.end(), *id) == def.teams.end() ||
                        !seen.insert(id->value).second) {
                        return ctx.Fail(dpath + ".teams", "리그 소속 팀을 한 번씩만");
                    }
                    members.push_back(*id);
                }
                def.divisionNames.push_back(name);
                def.divisions.push_back(std::move(members));
            }
            if (seen.size() != def.teams.size()) {
                return ctx.Fail(path + ".divisions", "모든 팀이 한 지구에 속해야 함");
            }
        }
        // 순위 규칙
        yyjson_val* st = yyjson_obj_get(item, "standings");
        if (!yyjson_is_obj(st)) {
            return ctx.Fail(path + ".standings", "객체가 필요함");
        }
        yyjson_val* ranks = GetArray(ctx, st, "tiebreakGameRanks", path + ".standings");
        yyjson_val* tbs = GetArray(ctx, st, "tiebreakers", path + ".standings");
        if (ranks == nullptr || tbs == nullptr) {
            return false;
        }
        size_t ri = 0;
        size_t rmax = 0;
        yyjson_val* r = nullptr;
        yyjson_arr_foreach(ranks, ri, rmax, r)
        {
            if (!yyjson_is_int(r) || yyjson_get_int(r) < 1 || yyjson_get_int(r) > static_cast<int>(def.teams.size())) {
                return ctx.Fail(path + ".standings.tiebreakGameRanks", "1~팀 수 범위 정수");
            }
            def.standings.tiebreakGameRanks.push_back(yyjson_get_int(r));
        }
        yyjson_arr_foreach(tbs, ri, rmax, r)
        {
            const std::string_view s = yyjson_is_str(r) ? yyjson_get_str(r) : "";
            if (s == "HEAD_TO_HEAD_WINPCT") {
                def.standings.tiebreakers.push_back(domain::Tiebreaker::HeadToHeadWinPct);
            } else if (s == "HEAD_TO_HEAD_RUNS") {
                def.standings.tiebreakers.push_back(domain::Tiebreaker::HeadToHeadRuns);
            } else if (s == "PREV_SEASON_RANK") {
                def.standings.tiebreakers.push_back(domain::Tiebreaker::PrevSeasonRank);
            } else if (s == "RUN_DIFFERENTIAL") {
                def.standings.tiebreakers.push_back(domain::Tiebreaker::RunDifferential);
            } else {
                return ctx.Fail(path + ".standings.tiebreakers", "알 수 없는 동률 규칙: " + std::string(s));
            }
        }
        // 포스트시즌
        yyjson_val* ps = yyjson_obj_get(item, "postseason");
        yyjson_val* rounds = yyjson_is_obj(ps) ? GetArray(ctx, ps, "rounds", path + ".postseason") : nullptr;
        if (rounds == nullptr) {
            return ctx.Fail(path + ".postseason.rounds", "배열이 필요함");
        }
        size_t pi = 0;
        size_t pmax = 0;
        yyjson_val* rd = nullptr;
        yyjson_arr_foreach(rounds, pi, pmax, rd)
        {
            const std::string rpath = path + ".postseason.rounds[" + std::to_string(pi) + "]";
            domain::PostseasonRound round;
            yyjson_val* slots = GetArray(ctx, rd, "slots", rpath);
            if (!GetString(ctx, rd, "id", rpath, round.id) || !GetString(ctx, rd, "nameKo", rpath, round.nameKo) ||
                !GetInt(ctx, rd, "winsNeeded", rpath, round.winsNeeded, 1, 10) ||
                !GetInt(ctx, rd, "higherStartWins", rpath, round.higherStartWins, 0, 9) ||
                !GetInt(ctx, rd, "maxGames", rpath, round.maxGames, 1, 19) ||
                !GetString(ctx, rd, "homePattern", rpath, round.homePattern) || slots == nullptr) {
                return false;
            }
            round.tieAdvancesHigher = yyjson_get_bool(yyjson_obj_get(rd, "tieAdvancesHigher"));
            if (yyjson_arr_size(slots) != 2 || !ParseSlot(ctx, yyjson_arr_get(slots, 0), rpath + ".slots[0]", round.slotA) ||
                !ParseSlot(ctx, yyjson_arr_get(slots, 1), rpath + ".slots[1]", round.slotB)) {
                return ctx.Fail(rpath + ".slots", "참가자 2개가 필요함");
            }
            if (static_cast<int>(round.homePattern.size()) != round.maxGames ||
                round.homePattern.find_first_not_of("HA") != std::string::npos) {
                return ctx.Fail(rpath + ".homePattern", "maxGames 길이의 H/A 문자열");
            }
            if (round.higherStartWins >= round.winsNeeded) {
                return ctx.Fail(rpath, "어드밴티지가 필요 승수 이상");
            }
            for (const auto* s : {&round.slotA, &round.slotB}) {
                if (s->kind == domain::BracketSlot::Kind::Seed &&
                    s->seed > static_cast<int>(def.teams.size())) {
                    return ctx.Fail(rpath + ".slots", "시드가 팀 수보다 큼");
                }
                if (s->kind == domain::BracketSlot::Kind::DivisionSeed &&
                    (static_cast<std::size_t>(s->division) >= def.divisions.size() ||
                     s->seed > static_cast<int>(def.divisions[static_cast<std::size_t>(s->division)].size()))) {
                    return ctx.Fail(rpath + ".slots", "없는 지구 또는 지구 팀 수보다 큰 순위");
                }
                if (s->kind == domain::BracketSlot::Kind::Winner) {
                    bool found = false;
                    for (const auto& prev : def.postseason.rounds) {
                        found = found || prev.id == s->roundId;
                    }
                    if (!found) {
                        return ctx.Fail(rpath + ".slots", "앞선 라운드가 아님: " + s->roundId);
                    }
                }
            }
            def.postseason.rounds.push_back(std::move(round));
        }
        for (const auto& other : pack.leagues) {
            if (other.sourceId == def.sourceId) {
                return ctx.Fail(path + ".id", "리그 ID 중복: " + def.sourceId);
            }
        }
        pack.leagues.push_back(std::move(def));
    }
    return true;
}

bool GetStringList(Ctx& ctx, yyjson_val* obj, const char* key, const std::string& path, std::vector<std::string>& out)
{
    yyjson_val* arr = GetArray(ctx, obj, key, path);
    if (arr == nullptr) {
        return false;
    }
    size_t i = 0;
    size_t n = 0;
    yyjson_val* v = nullptr;
    yyjson_arr_foreach(arr, i, n, v)
    {
        if (!yyjson_is_str(v)) {
            return ctx.Fail(path + "." + key, "문자열 배열이 필요함");
        }
        out.emplace_back(yyjson_get_str(v));
    }
    if (out.empty()) {
        return ctx.Fail(path + "." + key, "비어 있음");
    }
    return true;
}

bool ParseInjuries(Ctx& ctx, yyjson_val* root, std::vector<InjuryDef>& out)
{
    yyjson_val* arr = GetArray(ctx, root, "injuries", "");
    if (arr == nullptr) {
        return false;
    }
    std::set<std::string> ids;
    size_t idx = 0;
    size_t max = 0;
    yyjson_val* item = nullptr;
    yyjson_arr_foreach(arr, idx, max, item)
    {
        const std::string path = "injuries[" + std::to_string(idx) + "]";
        InjuryDef d;
        std::string cause;
        std::string role = "any";
        if (!GetString(ctx, item, "id", path, d.id) || !GetString(ctx, item, "nameKo", path, d.nameKo) ||
            !GetString(ctx, item, "bodyPart", path, d.bodyPart) || !GetString(ctx, item, "cause", path, cause) ||
            !GetNumber(ctx, item, "weight", path, d.weight, 0.0, 1000.0) ||
            !GetInt(ctx, item, "minDays", path, d.minDays, 1, 1000) ||
            !GetInt(ctx, item, "maxDays", path, d.maxDays, 1, 1000) ||
            !GetNumber(ctx, item, "reinjuryRisk", path, d.reinjuryRisk, 0.0, 20.0) ||
            !GetNumber(ctx, item, "permanentChance", path, d.permanentChance, 0.0, 1.0) ||
            !GetInt(ctx, item, "permanentLoss", path, d.permanentLoss, 0, 50)) {
            return false;
        }
        if (d.maxDays < d.minDays) {
            return ctx.Fail(path, "maxDays < minDays");
        }
        static const std::pair<std::string_view, InjuryCause> causes[] = {
            {"pitching", InjuryCause::Pitching}, {"hbp", InjuryCause::HitByPitch}, {"fielding", InjuryCause::Fielding},
            {"running", InjuryCause::Running},   {"nongame", InjuryCause::NonGame}};
        bool found = false;
        for (const auto& [k, v] : causes) {
            if (k == cause) {
                d.cause = v;
                found = true;
            }
        }
        if (!found) {
            return ctx.Fail(path + ".cause", "pitching, hbp, fielding, running, nongame 중 하나");
        }
        if (yyjson_val* r = yyjson_obj_get(item, "role"); yyjson_is_str(r)) {
            role = yyjson_get_str(r);
        }
        if (role == "pitcher") {
            d.pitcherOnly = true;
        } else if (role == "fielder") {
            d.fielderOnly = true;
        } else if (role != "any") {
            return ctx.Fail(path + ".role", "pitcher, fielder, any 중 하나");
        }
        if (yyjson_obj_get(item, "permanentAttrs") != nullptr) {
            yyjson_val* pa = GetArray(ctx, item, "permanentAttrs", path);
            size_t i = 0;
            size_t n = 0;
            yyjson_val* v = nullptr;
            yyjson_arr_foreach(pa, i, n, v)
            {
                const std::string_view k = yyjson_is_str(v) ? yyjson_get_str(v) : "";
                if (!domain::ParseBatAttr(k) && !domain::ParsePitAttr(k)) {
                    return ctx.Fail(path + ".permanentAttrs", "알 수 없는 능력치 키");
                }
                d.permanentAttrs.emplace_back(k);
            }
        }
        if (!ids.insert(d.id).second) {
            return ctx.Fail(path + ".id", "부상 ID 중복");
        }
        out.push_back(std::move(d));
    }
    return true;
}

bool ParseGenerators(Ctx& ctx, yyjson_val* root, GeneratorPools& g)
{
    return GetStringList(ctx, root, "surnames", "", g.surnames) &&
           GetStringList(ctx, root, "givenSyllables", "", g.givenSyllables) &&
           GetStringList(ctx, root, "foreignGiven", "", g.foreignGiven) &&
           GetStringList(ctx, root, "foreignFamily", "", g.foreignFamily) &&
           GetStringList(ctx, root, "asiaGiven", "", g.asiaGiven) &&
           GetStringList(ctx, root, "asiaFamily", "", g.asiaFamily);
}

bool GetColor(Ctx& ctx, yyjson_val* obj, const char* key, const std::string& path, std::uint32_t& out)
{
    std::string s;
    if (!GetString(ctx, obj, key, path, s)) {
        return false;
    }
    if (s.size() != 7 || s[0] != '#' || s.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos) {
        return ctx.Fail(path + "." + key, "색은 #RRGGBB 형식이어야 함");
    }
    out = static_cast<std::uint32_t>(std::strtoul(s.c_str() + 1, nullptr, 16));
    return true;
}

bool GetOptionalInt(Ctx& ctx, yyjson_val* obj, const char* key, const std::string& path, std::optional<int>& out, int hi)
{
    if (yyjson_obj_get(obj, key) == nullptr) {
        return true;
    }
    int v = 0;
    if (!GetInt(ctx, obj, key, path, v, 0, hi)) {
        return false;
    }
    out = v;
    return true;
}

bool ParseAppearance(Ctx& ctx, yyjson_val* root, LoadedPack& pack)
{
    yyjson_val* players = GetArray(ctx, root, "players", "");
    yyjson_val* kits = players != nullptr ? GetArray(ctx, root, "teamKits", "") : nullptr;
    if (kits == nullptr) {
        return false;
    }
    std::size_t i = 0;
    std::size_t n = 0;
    yyjson_val* item = nullptr;
    yyjson_arr_foreach(players, i, n, item) {
        const std::string path = "players[" + std::to_string(i) + "]";
        domain::PlayerLookOverride o;
        if (!GetString(ctx, item, "id", path, o.playerId)) {
            return false;
        }
        if (!pack.FindPlayer(o.playerId)) {
            return ctx.Fail(path + ".id", "선수 없음: " + o.playerId);
        }
        std::string text;
        if (yyjson_obj_get(item, "face") != nullptr) {
            if (!GetString(ctx, item, "face", path, text)) {
                return false;
            }
            o.faceAsset = text;
        }
        if (yyjson_obj_get(item, "throwSlot") != nullptr) {
            if (!GetString(ctx, item, "throwSlot", path, text)) {
                return false;
            }
            o.throwSlot = domain::ParseThrowSlot(text);
            if (!o.throwSlot) {
                return ctx.Fail(path + ".throwSlot", "알 수 없는 투구 폼: " + text);
            }
        }
        if (yyjson_obj_get(item, "stance") != nullptr) {
            if (!GetString(ctx, item, "stance", path, text)) {
                return false;
            }
            o.stance = domain::ParseBatStance(text);
            if (!o.stance) {
                return ctx.Fail(path + ".stance", "알 수 없는 타격 자세: " + text);
            }
        }
        if (!GetOptionalInt(ctx, item, "facePreset", path, o.facePreset, domain::kFacePresets - 1) ||
            !GetOptionalInt(ctx, item, "skinTone", path, o.skinTone, domain::kSkinTones - 1) ||
            !GetOptionalInt(ctx, item, "hairStyle", path, o.hairStyle, domain::kHairStyles - 1) ||
            !GetOptionalInt(ctx, item, "beardStyle", path, o.beardStyle, domain::kBeardStyles - 1)) {
            return false;
        }
        pack.appearance.players.push_back(std::move(o));
    }
    yyjson_arr_foreach(kits, i, n, item) {
        const std::string path = "teamKits[" + std::to_string(i) + "]";
        domain::TeamKit k;
        if (!GetString(ctx, item, "team", path, k.teamId) || !GetColor(ctx, item, "primary", path, k.primary) ||
            !GetColor(ctx, item, "secondary", path, k.secondary) || !GetColor(ctx, item, "accent", path, k.accent)) {
            return false;
        }
        if (!pack.FindTeam(k.teamId)) {
            return ctx.Fail(path + ".team", "구단 없음: " + k.teamId);
        }
        pack.appearance.kits.push_back(std::move(k));
    }
    auto& ps = pack.appearance.players;
    auto& ks = pack.appearance.kits;
    std::sort(ps.begin(), ps.end(), [](const auto& a, const auto& b) { return a.playerId < b.playerId; });
    std::sort(ks.begin(), ks.end(), [](const auto& a, const auto& b) { return a.teamId < b.teamId; });
    for (std::size_t k = 1; k < ps.size(); ++k) {
        if (ps[k].playerId == ps[k - 1].playerId) {
            return ctx.Fail("players", "중복: " + ps[k].playerId);
        }
    }
    for (std::size_t k = 1; k < ks.size(); ++k) {
        if (ks[k].teamId == ks[k - 1].teamId) {
            return ctx.Fail("teamKits", "중복: " + ks[k].teamId);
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
        {"calibration.json", [](Ctx& c, yyjson_val* r, LoadedPack& p) { return ParseNumberMap(c, r, p.calibration); }},
    };
    for (const auto& [file, fn] : steps) {
        st = LoadFile(directory, file, [&](Ctx& ctx, yyjson_val* root) { return fn(ctx, root, pack); });
        if (!st) {
            return st.GetError();
        }
    }
    // 5단계: 리그 정의 (선택 파일 — 4단계 팩과 호환)
    if (std::filesystem::exists(directory / "leagues.json")) {
        st = LoadFile(directory, "leagues.json",
                      [&](Ctx& ctx, yyjson_val* root) { return ParseLeagues(ctx, root, pack); });
        if (!st) {
            return st.GetError();
        }
    }
    // 5단계: 기록 계수 (선택 파일)
    if (std::filesystem::exists(directory / "stats_params.json")) {
        st = LoadFile(directory, "stats_params.json",
                      [&](Ctx& ctx, yyjson_val* root) { return ParseNumberMap(ctx, root, pack.statsParams); });
        if (!st) {
            return st.GetError();
        }
    }
    // 5단계 M2: 선수 생애 계수 (선택 파일)
    if (std::filesystem::exists(directory / "career_params.json")) {
        st = LoadFile(directory, "career_params.json",
                      [&](Ctx& ctx, yyjson_val* root) { return ParseNumberMap(ctx, root, pack.careerParams); });
        if (!st) {
            return st.GetError();
        }
    }
    // 5단계 M3: 경제 계수 (선택 파일)
    if (std::filesystem::exists(directory / "economy_params.json")) {
        st = LoadFile(directory, "economy_params.json",
                      [&](Ctx& ctx, yyjson_val* root) { return ParseNumberMap(ctx, root, pack.economyParams); });
        if (!st) {
            return st.GetError();
        }
    }
    if (std::filesystem::exists(directory / "injuries.json")) {
        st = LoadFile(directory, "injuries.json",
                      [&](Ctx& ctx, yyjson_val* root) { return ParseInjuries(ctx, root, pack.injuries); });
        if (!st) {
            return st.GetError();
        }
    }
    if (std::filesystem::exists(directory / "generators.json")) {
        st = LoadFile(directory, "generators.json",
                      [&](Ctx& ctx, yyjson_val* root) { return ParseGenerators(ctx, root, pack.generators); });
        if (!st) {
            return st.GetError();
        }
    }
    // 다이아몬드 클럽 카드 OVR 기준선 (선택 파일, 2026-12-21): 시즌 OVR 을 카드 그림과 같은 기준으로 시작한다
    if (std::filesystem::exists(directory / "cards" / "ovr_curve.json")) {
        st = LoadFile(directory / "cards", "ovr_curve.json", [&](Ctx& ctx, yyjson_val* root) {
            yyjson_val* knots = yyjson_obj_get(root, "knots");
            if (!yyjson_is_arr(knots)) {
                return ctx.Fail("knots", "배열이 필요함");
            }
            size_t idx = 0;
            size_t max = 0;
            yyjson_val* k = nullptr;
            yyjson_arr_foreach(knots, idx, max, k)
            {
                if (!yyjson_is_arr(k) || yyjson_arr_size(k) != 2 || !yyjson_is_num(yyjson_arr_get(k, 0)) || !yyjson_is_num(yyjson_arr_get(k, 1))) {
                    return ctx.Fail("knots", "[가치, OVR] 숫자 두 개가 필요함");
                }
                const double x = yyjson_get_num(yyjson_arr_get(k, 0));
                if (!pack.ovrKnots.empty() && x <= pack.ovrKnots.back().first) {
                    return ctx.Fail("knots", "가치 오름차순이어야 함");
                }
                pack.ovrKnots.emplace_back(x, yyjson_get_num(yyjson_arr_get(k, 1)));
            }
            return true;
        });
        if (!st) {
            return st.GetError();
        }
    }
    // 7단계: 3D 외형 (선택 파일)
    if (std::filesystem::exists(directory / "appearance.json")) {
        st = LoadFile(directory, "appearance.json",
                      [&](Ctx& ctx, yyjson_val* root) { return ParseAppearance(ctx, root, pack); });
        if (!st) {
            return st.GetError();
        }
    }
    return pack;
}

std::vector<TeamId> LoadedPack::TopTeams() const
{
    std::vector<TeamId> out;
    for (const auto& t : teams) {
        if (t.level == domain::TeamLevel::First) {
            out.push_back(t.id);
        }
    }
    return out;
}

std::optional<double> LoadedPack::FindNumber(const std::vector<std::pair<std::string, double>>& table,
                                             std::string_view key)
{
    const auto it = std::lower_bound(table.begin(), table.end(), key,
                                     [](const auto& entry, std::string_view k) { return entry.first < k; });
    if (it != table.end() && it->first == key) {
        return it->second;
    }
    return std::nullopt;
}

} // namespace kbu::data