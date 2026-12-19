#include "kbu/universe/universe.hpp"

#include <yyjson.h>

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>

// 리그 소속·승강제, 에디터, 사용자 구단 (15 §7.5, §12.4, 5단계 M4)
namespace kbu::universe {

using calendar::Date;

namespace {

std::string Num(double v)
{
    if (v == static_cast<double>(static_cast<long long>(v))) {
        return std::to_string(static_cast<long long>(v));
    }
    std::ostringstream os;
    os << v;
    return os.str();
}

bool ParseNumber(const std::string& s, double& out)
{
    char* end = nullptr;
    out = std::strtod(s.c_str(), &end);
    return end != s.c_str() && *end == '\0';
}

} // namespace

// ---------- 리그 소속·승강제 ----------

void Universe::InitMembership()
{
    for (std::size_t li = state.membership.size(); li < pack.leagues.size(); ++li) {
        state.membership.push_back({pack.leagues[li].teams, pack.leagues[li].divisions});
    }
}

int Universe::LeagueOf(TeamId t) const
{
    for (std::size_t li = 0; li < state.membership.size(); ++li) {
        const auto& m = state.membership[li].teams;
        if (std::find(m.begin(), m.end(), t) != m.end()) {
            return static_cast<int>(li);
        }
    }
    return -1;
}

int Universe::LeagueIndex(std::string_view sourceId) const
{
    for (std::size_t li = 0; li < pack.leagues.size(); ++li) {
        if (pack.leagues[li].sourceId == sourceId) {
            return static_cast<int>(li);
        }
    }
    return -1;
}

void Universe::MoveTeamLeague(TeamId team, int to, Date when, const std::string& reason)
{
    const int from = LeagueOf(team);
    if (from == to) {
        return;
    }
    if (from >= 0) {
        auto& m = state.membership[static_cast<std::size_t>(from)];
        m.teams.erase(std::remove(m.teams.begin(), m.teams.end(), team), m.teams.end());
        for (auto& d : m.divisions) {
            d.erase(std::remove(d.begin(), d.end(), team), d.end());
        }
    }
    if (to >= 0) {
        auto& m = state.membership[static_cast<std::size_t>(to)];
        m.teams.push_back(team);
        if (!m.divisions.empty()) { // 지구가 있으면 가장 작은 지구로
            auto smallest = std::min_element(m.divisions.begin(), m.divisions.end(),
                                             [](const auto& a, const auto& b) { return a.size() < b.size(); });
            smallest->push_back(team);
        }
    }
    Transaction t;
    t.date = when;
    t.type = TxnType::LeagueChange;
    t.team = team;
    t.value = to;
    t.note = (from >= 0 ? pack.leagues[static_cast<std::size_t>(from)].nameKo : std::string("없음")) + " → " +
             (to >= 0 ? pack.leagues[static_cast<std::size_t>(to)].nameKo : std::string("없음")) + " (" + reason + ")";
    Record(std::move(t)); // 시즌 사이(규정 미확정)에도 기록만 한다 — 소속 변경은 위에서 직접
}

const SeasonArchive* Universe::Archive(int year, int league) const
{
    for (const SeasonArchive& a : state.archives) {
        if (a.year == year && a.league == league) {
            return &a;
        }
    }
    return nullptr;
}

// 직전 시즌 순위로 승격·강등 (PromotionRule). 지구가 있는 리그는 대상이 아니다 (로드 때 검사).
void Universe::ApplyPromotion(int year)
{
    for (const PromotionRule& r : leagueParams.promotion) {
        const int up = LeagueIndex(r.upper);
        const int lo = LeagueIndex(r.lower);
        if (up < 0 || lo < 0) {
            continue;
        }
        const SeasonArchive* au = Archive(year - 1, up);
        const SeasonArchive* al = Archive(year - 1, lo);
        if (au == nullptr || al == nullptr || au->standings.empty() || al->standings.empty()) {
            continue;
        }
        const std::size_t n = std::min({static_cast<std::size_t>(r.count), au->standings.size() - 1, al->standings.size() - 1});
        std::vector<TeamId> down;
        std::vector<TeamId> upTeams;
        for (std::size_t k = 0; k < n; ++k) {
            down.push_back(au->standings[au->standings.size() - 1 - k].team);
            upTeams.push_back(al->standings[k].team);
        }
        const Date when = Date::FromYmd(year, 1, 1);
        for (TeamId t : down) {
            MoveTeamLeague(t, lo, when, std::to_string(year - 1) + " 강등");
            notices.push_back(std::to_string(year) + " 강등: " + pack.teams[t.value].nameKo + " → " + pack.leagues[static_cast<std::size_t>(lo)].nameKo);
        }
        for (TeamId t : upTeams) {
            MoveTeamLeague(t, up, when, std::to_string(year - 1) + " 승격");
            notices.push_back(std::to_string(year) + " 승격: " + pack.teams[t.value].nameKo + " → " + pack.leagues[static_cast<std::size_t>(up)].nameKo);
        }
    }
}

double Universe::BroadcastWeight(TeamId t) const
{
    const int li = LeagueOf(t);
    for (const PromotionRule& r : leagueParams.promotion) {
        if (li >= 0 && LeagueIndex(r.lower) == li) {
            return r.lowerBroadcastShare;
        }
    }
    return 1.0;
}

// ---------- 규정 오버라이드 ----------

Status Universe::RebuildRuleSets()
{
    for (auto& [id, rs] : ruleSets) {
        if (id.size() > 3 && id.ends_with("#DH")) {
            continue;
        }
        auto r = rules::ResolveRuleSet(pack, id, state.ruleOverrides);
        if (!r) {
            return r.GetError();
        }
        rs = std::move(r).Value();
    }
    // 더블헤더 파생 규정은 다시 만든다
    for (auto it = ruleSets.begin(); it != ruleSets.end();) {
        it = it->first.ends_with("#DH") ? ruleSets.erase(it) : std::next(it);
    }
    return Status::Success();
}

// ---------- 에디터 (15 §12.4) ----------

// 팩에 있는 값을 바꾼다 (불러올 때 다시 적용하는 대상). 성공하면 변경 전 값을 before 에 채운다.
Status Universe::ApplyPackEdit(EditRecord& e)
{
    if (e.target == "team") {
        if (e.id >= pack.teams.size()) {
            return MakeError(ErrorCode::NotFound, "구단 없음");
        }
        domain::Team& t = pack.teams[e.id];
        std::string* f = e.field == "nameKo" ? &t.nameKo : e.field == "shortName" ? &t.shortName : nullptr;
        if (f == nullptr) {
            return MakeError(ErrorCode::InvalidArgument, "구단 필드는 nameKo, shortName: " + e.field);
        }
        e.before = *f;
        *f = e.after;
        return Status::Success();
    }
    if (e.target == "stadium") {
        if (e.id >= pack.stadiums.size()) {
            return MakeError(ErrorCode::NotFound, "구장 없음");
        }
        domain::Stadium& s = pack.stadiums[e.id];
        if (e.field == "nameKo") {
            e.before = s.nameKo;
            s.nameKo = e.after;
            return Status::Success();
        }
        double v = 0.0;
        if (!ParseNumber(e.after, v)) {
            return MakeError(ErrorCode::InvalidArgument, "숫자가 아님: " + e.after);
        }
        if (e.field == "capacity" && v >= 1000 && v <= 100000) {
            e.before = std::to_string(s.capacity);
            s.capacity = static_cast<int>(v);
            return Status::Success();
        }
        if (e.field == "fenceScale" && v >= 0.8 && v <= 1.2) { // 펜스 거리 배율 (구장 리모델링)
            e.before = "1";
            for (domain::FencePoint& p : s.fence) {
                p.distanceCm *= v;
            }
            return Status::Success();
        }
        return MakeError(ErrorCode::InvalidArgument, "구장 필드는 nameKo, capacity(1000~100000), fenceScale(0.8~1.2): " + e.field);
    }
    if (e.target == "league") {
        if (e.field == "create") { // 사용자 리그: after = "원본 리그 sourceId|새 이름" (원본의 규정·순위·포스트시즌 형식을 복제)
            const auto bar = e.after.find('|');
            const int src = LeagueIndex(bar == std::string::npos ? e.after : e.after.substr(0, bar));
            if (src < 0) {
                return MakeError(ErrorCode::NotFound, "원본 리그 없음: " + e.after);
            }
            domain::LeagueDef d = pack.leagues[static_cast<std::size_t>(src)];
            d.sourceId = "user:league_" + std::to_string(pack.leagues.size());
            d.nameKo = bar == std::string::npos ? d.nameKo + " (사용자)" : e.after.substr(bar + 1);
            d.teams.clear();
            d.divisions.clear();
            d.divisionNames.clear();
            // 지구 순위로 짠 브래킷은 지구가 없는 사용자 리그에서 쓸 수 없다 → 팀 수에 맞는 형식은 시즌마다 PostseasonFor 가 고른다
            e.id = static_cast<std::uint32_t>(pack.leagues.size());
            e.before = "";
            pack.leagues.push_back(std::move(d));
            return Status::Success();
        }
        if (e.field == "nameKo" && e.id < pack.leagues.size()) {
            e.before = pack.leagues[e.id].nameKo;
            pack.leagues[e.id].nameKo = e.after;
            return Status::Success();
        }
        return MakeError(ErrorCode::InvalidArgument, "리그 필드는 create, nameKo, addTeam(상태 변경): " + e.field);
    }
    return MakeError(ErrorCode::InvalidArgument, "팩 편집 대상 아님: " + e.target);
}

Status Universe::ReplayPackEdits()
{
    for (EditRecord e : state.edits) {
        if (e.target == "team" || e.target == "stadium" || (e.target == "league" && e.field != "addTeam")) {
            if (auto st = ApplyPackEdit(e); !st) {
                return MakeError(st.GetError().code, "에디터 기록 재적용 실패: " + st.GetError().message);
            }
        }
    }
    InitMembership();
    return Status::Success();
}

Result<std::uint32_t> Universe::ResolvePlayer(const std::string& key) const
{
    if (auto id = pack.FindPlayer(key)) {
        return id->value;
    }
    std::uint32_t found = UINT32_MAX;
    int hits = 0;
    for (std::size_t i = 0; i < pack.players.size(); ++i) {
        if (pack.players[i].nameKo == key && state.people[i].status != PlayerStatus::Retired) {
            found = static_cast<std::uint32_t>(i);
            ++hits;
        }
    }
    if (hits == 1) {
        return found;
    }
    double v = 0.0;
    if (hits == 0 && ParseNumber(key, v) && v >= 0 && v < static_cast<double>(pack.players.size())) {
        return static_cast<std::uint32_t>(v);
    }
    return MakeError(hits > 1 ? ErrorCode::InvalidArgument : ErrorCode::NotFound,
                     key + (hits > 1 ? ": 같은 이름 선수가 여럿 (sourceId 사용)" : ": 선수 없음"));
}

Result<std::uint32_t> Universe::ResolveTeam(const std::string& key) const
{
    if (auto t = pack.FindTeam(key)) {
        return t->value;
    }
    for (const domain::Team& t : pack.teams) {
        if (t.nameKo == key || t.shortName == key) {
            return t.id.value;
        }
    }
    double v = 0.0;
    if (ParseNumber(key, v) && v >= 0 && v < static_cast<double>(pack.teams.size())) {
        return static_cast<std::uint32_t>(v);
    }
    return MakeError(ErrorCode::NotFound, key + ": 구단 없음");
}

// 변경 하나 적용. 실패하면 아무것도 바꾸지 않는다.
Status Universe::ApplyEdit(const std::string& target, const std::string& idKey, const std::string& field,
                           const std::string& value)
{
    EditRecord e;
    e.date = state.date;
    e.target = target;
    e.field = field;
    e.after = value;
    double num = 0.0;
    const bool isNum = ParseNumber(value, num);
    if (target == "player") {
        auto pid = ResolvePlayer(idKey);
        if (!pid) {
            return pid.GetError();
        }
        e.id = pid.Value();
        Person& p = state.people[e.id];
        domain::Player& pl = pack.players[e.id];
        auto attr = [&](std::string_view prefix, auto& keys, auto& arr) -> int {
            if (field.rfind(prefix, 0) != 0) {
                return -1;
            }
            const std::string k = field.substr(prefix.size());
            for (std::size_t i = 0; i < keys.size(); ++i) {
                if (keys[i] == k) {
                    if (!isNum || num < domain::kAttrMin || num > domain::kAttrMax) {
                        return -2;
                    }
                    e.before = std::to_string(arr[i]);
                    arr[i] = static_cast<std::uint8_t>(num);
                    return 1;
                }
            }
            return -3;
        };
        int r = attr("bat.", domain::kBatAttrKeys, p.baseBat);
        r = r == -1 ? attr("pit.", domain::kPitAttrKeys, p.basePit) : r;
        r = r == -1 ? attr("potBat.", domain::kBatAttrKeys, p.potBat) : r;
        r = r == -1 ? attr("potPit.", domain::kPitAttrKeys, p.potPit) : r;
        if (r == -2) {
            return MakeError(ErrorCode::InvalidArgument, "능력치는 1~100: " + value);
        }
        if (r == -3) {
            return MakeError(ErrorCode::InvalidArgument, "능력치 키 없음: " + field);
        }
        if (r == -1) {
            if (field == "nameKo" && !value.empty()) {
                e.before = pl.nameKo;
                pl.nameKo = value;
            } else if (field == "birthYear" && isNum && num >= 1950 && num <= state.year - 15) {
                e.before = std::to_string(pl.birthYear);
                pl.birthYear = static_cast<int>(num);
            } else if (field == "morale" && isNum && num >= 0 && num <= 100) {
                e.before = std::to_string(p.morale);
                p.morale = static_cast<int>(num);
            } else if (field == "velo" && isNum && num >= 110 && num <= 170) {
                e.before = Num(p.baseVelo);
                p.baseVelo = num;
            } else if (field.rfind("pos.", 0) == 0 && isNum && num >= 0 && num <= 100) {
                const std::string k = field.substr(4);
                const auto it = std::find(domain::kPositionKeys.begin(), domain::kPositionKeys.end(), k);
                if (it == domain::kPositionKeys.end()) {
                    return MakeError(ErrorCode::InvalidArgument, "포지션 키 없음: " + k);
                }
                const std::size_t i = static_cast<std::size_t>(it - domain::kPositionKeys.begin());
                e.before = std::to_string(pl.positionSkill[i]);
                pl.positionSkill[i] = static_cast<std::uint8_t>(num);
            } else {
                return MakeError(ErrorCode::InvalidArgument,
                                 "선수 필드: bat.X, pit.X, potBat.X, potPit.X, pos.X, nameKo, birthYear, morale, velo — " + field);
            }
        }
        ApplyEffective(PlayerId(e.id));
    } else if (target == "rule") {
        if (!isNum) {
            return MakeError(ErrorCode::InvalidArgument, "규정 값은 숫자: " + value);
        }
        auto saved = state.ruleOverrides;
        auto it = std::find_if(state.ruleOverrides.begin(), state.ruleOverrides.end(), [&](const auto& o) { return o.key == field; });
        e.before = it == state.ruleOverrides.end() ? "(팩 값)" : Num(it->value);
        if (it == state.ruleOverrides.end()) {
            state.ruleOverrides.push_back({field, num});
        } else {
            it->value = num;
        }
        if (auto st = RebuildRuleSets(); !st) {
            state.ruleOverrides = std::move(saved);
            [[maybe_unused]] const Status restored = RebuildRuleSets();
            return MakeError(st.GetError().code, "규정 오버라이드 실패: " + st.GetError().message);
        }
    } else if (target == "league" && field == "addTeam") { // 다음 시즌부터 소속 변경
        const int li = LeagueIndex(idKey);
        auto tid = ResolveTeam(value);
        if (li < 0 || !tid) {
            return MakeError(ErrorCode::NotFound, "리그 또는 구단 없음");
        }
        const TeamId t(tid.Value());
        const auto lvl = pack.leagues[static_cast<std::size_t>(li)].level;
        if ((lvl == domain::LeagueLevel::First) != (pack.teams[t.value].level == domain::TeamLevel::First)) {
            return MakeError(ErrorCode::ValidationError, "리그 등급과 구단 등급이 다름");
        }
        e.id = static_cast<std::uint32_t>(li);
        const int from = LeagueOf(t);
        e.before = from >= 0 ? pack.leagues[static_cast<std::size_t>(from)].sourceId : "";
        MoveTeamLeague(t, li, state.date, "에디터");
    } else {
        if (target == "league" && field == "nameKo") {
            const int li = LeagueIndex(idKey);
            if (li < 0) {
                return MakeError(ErrorCode::NotFound, "리그 없음: " + idKey);
            }
            e.id = static_cast<std::uint32_t>(li);
        } else if (target == "team") {
            auto t = ResolveTeam(idKey);
            if (!t) {
                return t.GetError();
            }
            e.id = t.Value();
        } else if (target == "stadium") {
            auto t = ResolveTeam(idKey); // 구단의 홈 구장
            if (!t) {
                return t.GetError();
            }
            e.id = pack.teams[t.Value()].homeStadium.value;
        }
        if (auto st = ApplyPackEdit(e); !st) {
            return st;
        }
        if (target == "league" && field == "create") {
            InitMembership();
        }
    }
    Transaction t;
    t.type = TxnType::EditorChange;
    t.date = state.date;
    t.player = target == "player" ? PlayerId(e.id) : PlayerId{};
    t.note = target + ":" + std::to_string(e.id) + " " + field + " " + e.before + " → " + e.after;
    ApplyTransaction(std::move(t));
    state.edits.push_back(std::move(e));
    return Status::Success();
}

// JSON 변경 파일: {"changes": [{"target": "...", "id": "...", "field": "...", "value": ...}, ...]}
Result<int> Universe::ApplyEditFile(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return MakeError(ErrorCode::IoError, "파일을 열 수 없음: " + file.string());
    }
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    yyjson_doc* doc = yyjson_read(text.data(), text.size(), 0);
    if (doc == nullptr) {
        return MakeError(ErrorCode::ParseError, "JSON 오류: " + file.string());
    }
    yyjson_val* arr = yyjson_obj_get(yyjson_doc_get_root(doc), "changes");
    if (!yyjson_is_arr(arr)) {
        yyjson_doc_free(doc);
        return MakeError(ErrorCode::ParseError, "\"changes\" 배열 없음");
    }
    int applied = 0;
    std::size_t i = 0;
    std::size_t n = 0;
    yyjson_val* c = nullptr;
    yyjson_arr_foreach(arr, i, n, c)
    {
        auto str = [&](const char* k) -> std::string {
            yyjson_val* v = yyjson_obj_get(c, k);
            if (yyjson_is_str(v)) {
                return yyjson_get_str(v);
            }
            if (yyjson_is_num(v)) {
                return Num(yyjson_get_num(v));
            }
            return {};
        };
        if (auto st = ApplyEdit(str("target"), str("id"), str("field"), str("value")); !st) {
            yyjson_doc_free(doc);
            return MakeError(st.GetError().code, "변경 " + std::to_string(i + 1) + "번: " + st.GetError().message +
                                                     " (앞의 " + std::to_string(applied) + "건은 적용됨)");
        }
        ++applied;
    }
    yyjson_doc_free(doc);
    return applied;
}

// ---------- 사용자 구단 ----------

UserControl* Universe::User(TeamId t)
{
    for (UserControl& u : state.users) {
        if (u.team == t) {
            return &u;
        }
    }
    return nullptr;
}

const UserControl* Universe::User(TeamId t) const
{
    for (const UserControl& u : state.users) {
        if (u.team == t) {
            return &u;
        }
    }
    return nullptr;
}

bool Universe::AiHandles(TeamId t, int area) const
{
    const UserControl* u = User(t);
    if (u == nullptr) {
        return true;
    }
    switch (area) {
    case 0: return u->aiRoster;
    case 1: return u->aiContract;
    case 2: return u->aiDraft;
    default: return u->aiGame;
    }
}

void Universe::RecordUserCommand(TeamId t, PlayerId p, const std::string& note)
{
    Transaction tx;
    tx.type = TxnType::UserCommand;
    tx.date = state.date;
    tx.team = t;
    tx.player = p;
    tx.note = note;
    ApplyTransaction(std::move(tx));
}

// 사용자 명령 (15 §12.4). args: 명령별 인자. 결과 문구 또는 오류.
Result<std::string> Universe::UserCommandRun(TeamId team, const std::string& cmd, const std::vector<std::string>& args)
{
    if (pack.teams[team.value].level != domain::TeamLevel::First) {
        return MakeError(ErrorCode::InvalidArgument, "1군 구단만 사용자 구단이 될 수 있음");
    }
    auto arg = [&](std::size_t k) { return k < args.size() ? args[k] : std::string(); };
    if (cmd == "control") { // control on|off
        const bool on = arg(0) != "off";
        if (on && User(team) == nullptr) {
            state.users.push_back(UserControl{team});
        } else if (!on) {
            state.users.erase(std::remove_if(state.users.begin(), state.users.end(), [&](const UserControl& u) { return u.team == team; }),
                              state.users.end());
        }
        RecordUserCommand(team, {}, on ? "사용자 구단 지정" : "사용자 구단 해제");
        return std::string(on ? "사용자 구단으로 지정 (모든 영역 AI 위임 상태)" : "사용자 구단 해제");
    }
    UserControl* u = User(team);
    if (u == nullptr) {
        return MakeError(ErrorCode::InvalidArgument, "사용자 구단이 아님 (먼저 control on)");
    }
    if (cmd == "delegate") { // delegate roster|contract|draft|game ai|user
        bool* f = arg(0) == "roster" ? &u->aiRoster : arg(0) == "contract" ? &u->aiContract : arg(0) == "draft" ? &u->aiDraft
                : arg(0) == "game"   ? &u->aiGame : nullptr;
        if (f == nullptr || (arg(1) != "ai" && arg(1) != "user")) {
            return MakeError(ErrorCode::InvalidArgument, "delegate roster|contract|draft|game ai|user");
        }
        *f = arg(1) == "ai";
        RecordUserCommand(team, {}, "위임 " + arg(0) + " = " + arg(1));
        const char* area = f == &u->aiRoster ? "로스터" : f == &u->aiContract ? "계약" : f == &u->aiDraft ? "드래프트" : "경기";
        return std::string(area) + (arg(1) == "ai" ? " 업무를 AI 에게 맡겼습니다" : " 업무를 직접 맡았습니다");
    }
    auto player = [&]() -> Result<PlayerId> {
        auto r = ResolvePlayer(arg(0));
        if (!r) {
            return r.GetError();
        }
        return PlayerId(r.Value());
    };
    auto txn = [&](TxnType type, PlayerId id, int value = 0) -> Result<std::string> {
        Transaction t;
        t.type = type;
        t.player = id;
        t.team = team;
        t.value = value;
        t.note = "사용자 명령";
        const ValidationResult r = ApplyTransaction(std::move(t));
        if (!r.Ok()) {
            return MakeError(ErrorCode::ValidationError, r.ruleId + ": " + r.message);
        }
        if (type == TxnType::Register || type == TxnType::Deregister) {
            RebuildRosters(state.date);
        }
        return std::string(TxnTypeKo(type)) + " 완료: " + pack.players[id.value].nameKo;
    };
    if (cmd == "register" || cmd == "deregister" || cmd == "release") {
        auto id = player();
        if (!id) {
            return id.GetError();
        }
        if (state.people[id.Value().value].org != team) {
            return MakeError(ErrorCode::InvalidArgument, "우리 구단 선수가 아님");
        }
        return txn(cmd == "register" ? TxnType::Register : cmd == "deregister" ? TxnType::Deregister : TxnType::Release, id.Value());
    }
    if (cmd == "sign") { // 무소속 선수 계약
        auto id = player();
        if (!id) {
            return id.GetError();
        }
        const Person& p = state.people[id.Value().value];
        if (p.status == PlayerStatus::FreeAgent && p.econ.faFiled) {
            return MakeError(ErrorCode::InvalidArgument, "FA 시장 선수는 FA 제시로만 계약할 수 있음");
        }
        if (p.status == PlayerStatus::Drafted) {
            return MakeError(ErrorCode::InvalidArgument, "신인 드래프트 지원자는 지명으로만 데려올 수 있음");
        }
        if (pack.players[id.Value().value].origin != domain::Origin::Domestic) {
            return MakeError(ErrorCode::InvalidArgument, "외국인 선수는 foreign-offer 로 제시함 (다음 날 결정)");
        }
        return txn(TxnType::Sign, id.Value());
    }
    if (cmd == "foreign-offer") { // foreign-offer 선수 금액(만 달러): 외국인 시장 제시, 다음 날 결정 (docs/30 §7.2)
        auto id = player();
        double v = 0.0;
        if (!id || !ParseNumber(arg(1), v) || v <= 0) {
            return MakeError(ErrorCode::InvalidArgument, "foreign-offer 선수 금액(만 달러)");
        }
        const PlayerId pid = id.Value();
        const Person& p = state.people[pid.value];
        const domain::Player& pl = pack.players[pid.value];
        if (p.status != PlayerStatus::FreeAgent || pl.origin == domain::Origin::Domestic) {
            return MakeError(ErrorCode::InvalidArgument, "외국인 시장 후보가 아님");
        }
        if (!ForeignMarketOpen(state.date)) {
            return MakeError(ErrorCode::ValidationError, "외국인 계약 기간이 아님 (12/10 ~ 8/15)");
        }
        const bool asia = pl.origin == domain::Origin::AsiaQuota;
        const int usd = static_cast<int>(v);
        const int ask = ForeignAsk(pid);
        const int cap = ForeignCapLeft(team, asia);
        if (usd < ask) {
            return MakeError(ErrorCode::ValidationError, "요구 연봉(" + std::to_string(ask) + "만 달러)보다 적음");
        }
        if (usd > cap) {
            return MakeError(ErrorCode::ValidationError, "남은 상한(" + std::to_string(cap) + "만 달러)을 넘음");
        }
        std::string why;
        if (!ForeignSlotOpen(team, pid, &why)) {
            return MakeError(ErrorCode::ValidationError, why);
        }
        if (ForeignInSeasonChange(state.date) && ForeignChangesLeft(team, asia) <= 0) {
            return MakeError(ErrorCode::ValidationError, asia ? "아시아쿼터 교체(연 1회)를 다 썼음" : "외국인 교체(시즌 2회)를 다 썼음");
        }
        u->foreignOffers.erase(std::remove_if(u->foreignOffers.begin(), u->foreignOffers.end(),
                                              [&](const UserForeignOffer& o) { return o.player == pid; }),
                               u->foreignOffers.end());
        u->foreignOffers.push_back({pid, usd, state.date});
        RecordUserCommand(team, pid, "외국인 제시 " + std::to_string(usd) + "만 달러");
        return "외국인 제시 저장: " + pl.nameKo + " " + std::to_string(usd) + "만 달러 (요구 " + std::to_string(ask) +
               "만 달러) — 다음 날 결정";
    }
    if (cmd == "foreign-resign") { // foreign-resign 선수 yes|no|금액(만 달러): 외국인 재계약 수락·거절·협상 (12/20 까지)
        auto id = player();
        double usd = 0.0;
        const bool bid = arg(1) != "yes" && arg(1) != "no";
        if (!id || (bid && (!ParseNumber(arg(1), usd) || usd <= 0))) {
            return MakeError(ErrorCode::InvalidArgument, "foreign-resign 선수 yes|no|금액(만 달러)");
        }
        for (PendingDecision& d : state.decisions) {
            if (d.kind != "foreign_resign" || d.player != id.Value() || d.team != team || d.answer >= 0) {
                continue;
            }
            if (!bid) { // 수락(요구액으로 재계약) 또는 거절
                d.answer = arg(1) == "yes" ? 1 : 0;
                return ResolveDecision(d);
            }
            // 협상: 최저선 이상이면 그 금액으로 재계약, 아래면 결렬 (기한까지 다시 정할 수 있다)
            const PlayerId pid = id.Value();
            const int offer = static_cast<int>(usd);
            const int ask = ForeignResignAsk(pid);
            const std::string& name = pack.players[pid.value].nameKo;
            if (offer > ask) {
                return MakeError(ErrorCode::ValidationError, "요구액(" + std::to_string(ask) + "만 달러)보다 많음. 수락을 고르세요");
            }
            if (offer < ForeignResignFloor(pid)) {
                RecordUserCommand(team, pid, "외국인 재계약 협상 결렬 " + std::to_string(offer) + "만 달러");
                return "협상 결렬: " + name + " 선수가 " + std::to_string(offer) + "만 달러를 받아들이지 않았습니다 (요구 " + std::to_string(ask) + "만 달러)";
            }
            ResignForeign(team, pid, state.date, offer);
            d.answer = 1;
            RecordUserCommand(team, pid, "외국인 재계약 협상 " + std::to_string(offer) + "만 달러");
            return "재계약: " + name + " " + std::to_string(offer) + "만 달러 (요구 " + std::to_string(ask) + "만 달러)";
        }
        return MakeError(ErrorCode::NotFound, "재계약 결정을 기다리는 외국인 선수가 아님");
    }
    if (cmd == "draftlist") { // draftlist 선수1 선수2 ... (지명 희망 순서, 비우면 AI)
        u->draftList.clear();
        for (const std::string& k : args) {
            auto r = ResolvePlayer(k);
            if (!r) {
                return r.GetError();
            }
            u->draftList.emplace_back(r.Value());
        }
        RecordUserCommand(team, {}, "지명 목록 " + std::to_string(u->draftList.size()) + "명");
        return "지명 희망 목록 " + std::to_string(u->draftList.size()) + "명 저장";
    }
    if (cmd == "offer") { // offer 선수 금액(만원): 다음 연봉 협상의 구단 제시액
        auto id = player();
        double v = 0.0;
        if (!id || !ParseNumber(arg(1), v) || v <= 0) {
            return MakeError(ErrorCode::InvalidArgument, "offer 선수 금액(만 원)");
        }
        const Money m = static_cast<Money>(v);
        if (m < MinSalary(state.year + (state.date.Month() >= 11 ? 1 : 0))) {
            return MakeError(ErrorCode::ValidationError, "최저 연봉 미만");
        }
        Person& p = state.people[id.Value().value];
        if (p.org != team) {
            return MakeError(ErrorCode::InvalidArgument, "우리 구단 선수가 아님");
        }
        if (p.econ.demand > 0) { // 협상 중: 바로 새 금액을 낸다
            if (p.econ.arbitration) {
                return MakeError(ErrorCode::InvalidArgument, "연봉 조정 신청 중에는 금액을 바꿀 수 없음");
            }
            p.econ.offer = std::min(m, p.econ.demand);
            RecordUserCommand(team, id.Value(), "연봉 제시 " + MoneyKo(p.econ.offer));
            return "연봉 제시: " + pack.players[id.Value().value].nameKo + " " + MoneyKo(p.econ.offer) + " (요구 " + MoneyKo(p.econ.demand) + ")";
        }
        auto it = std::find_if(u->offers.begin(), u->offers.end(), [&](const auto& o) { return o.first == id.Value(); });
        if (it == u->offers.end()) {
            u->offers.emplace_back(id.Value(), m);
        } else {
            it->second = m;
        }
        RecordUserCommand(team, id.Value(), "연봉 제시 " + MoneyKo(m));
        return "연봉 제시 저장: " + pack.players[id.Value().value].nameKo + " " + MoneyKo(m);
    }
    if (cmd == "faoffer") { // faoffer 선수 연수 연봉(만원): FA 시장 제시 (선수가 여러 제시 중 선택)
        auto id = player();
        double y = 0.0;
        double v = 0.0;
        if (!id || !ParseNumber(arg(1), y) || !ParseNumber(arg(2), v) || y < 1 || y > econ.faMaxYears || v <= 0) {
            return MakeError(ErrorCode::InvalidArgument, "faoffer 선수 연수(1~최대) 연봉(만 원)");
        }
        const Person& p = state.people[id.Value().value];
        if (p.status != PlayerStatus::FreeAgent) {
            return MakeError(ErrorCode::InvalidArgument, "FA 시장 선수가 아님");
        }
        u->faOffers.erase(std::remove_if(u->faOffers.begin(), u->faOffers.end(), [&](const UserFaOffer& o) { return o.player == id.Value(); }),
                          u->faOffers.end());
        u->faOffers.push_back({id.Value(), static_cast<int>(y), static_cast<Money>(v)});
        RecordUserCommand(team, id.Value(), "FA 제시 " + std::to_string(static_cast<int>(y)) + "년 연 " + MoneyKo(static_cast<Money>(v)));
        return "FA 제시 저장: " + pack.players[id.Value().value].nameKo + " " + std::to_string(static_cast<int>(y)) + "년 연 " + MoneyKo(static_cast<Money>(v)) +
               " (시장 평가 연 " + MoneyKo(FaAnnualValue(id.Value(), state.date.Month() >= 7 ? state.date.Year() + 1 : state.date.Year())) + ")";
    }
    if (cmd == "trade") { // trade 상대구단 내줄선수[,..] 받을선수[,..]
        auto other = ResolveTeam(arg(0));
        if (!other) {
            return other.GetError();
        }
        auto split = [&](const std::string& s, std::vector<PlayerId>& out) -> Status {
            std::stringstream ss(s);
            std::string k;
            while (std::getline(ss, k, ',')) {
                auto r = ResolvePlayer(k);
                if (!r) {
                    return r.GetError();
                }
                out.emplace_back(r.Value());
            }
            return Status::Success();
        };
        std::vector<PlayerId> give;
        std::vector<PlayerId> get;
        if (auto st = split(arg(1), give); !st) {
            return st.GetError();
        }
        if (auto st = split(arg(2), get); !st) {
            return st.GetError();
        }
        return ProposeTrade(team, TeamId(other.Value()), give, get);
    }
    if (cmd == "answer") { // answer 결정번호 yes|no
        double v = 0.0;
        if (!ParseNumber(arg(0), v)) {
            return MakeError(ErrorCode::InvalidArgument, "answer 번호 yes|no");
        }
        for (PendingDecision& d : state.decisions) {
            if (d.id == static_cast<std::uint32_t>(v) && d.team == team && d.answer < 0) {
                d.answer = arg(1) == "yes" ? 1 : 0;
                return ResolveDecision(d);
            }
        }
        return MakeError(ErrorCode::NotFound, "대기 중인 결정 없음");
    }
    if (cmd == "rotation") { // rotation 선수1 .. 선수5 (비우거나 ai = AI 로테이션)
        u->rotation.clear();
        std::string names;
        for (const auto& a : args) {
            if (a == "ai") {
                break;
            }
            auto r = ResolvePlayer(a);
            if (!r) {
                return r.GetError();
            }
            const PlayerId id(r.Value());
            if (state.people[id.value].org != team || !pack.players[id.value].CanPitch()) {
                u->rotation.clear();
                return MakeError(ErrorCode::InvalidArgument, pack.players[id.value].nameKo + ": 우리 구단 투수가 아님");
            }
            u->rotation.push_back(id);
            names += " " + pack.players[id.value].nameKo;
        }
        RecordUserCommand(team, {}, u->rotation.empty() ? "선발 로테이션 AI" : "선발 로테이션:" + names);
        return u->rotation.empty() ? std::string("선발 로테이션: AI") : "선발 로테이션:" + names;
    }
    if (cmd == "lineup") { // lineup 선수:포지션 x9 (포지션 C 1B 2B 3B SS LF CF RF DH P), ai = AI 라인업
        if (args.empty() || arg(0) == "ai") {
            u->lineupSet = false;
            RecordUserCommand(team, {}, "라인업 AI");
            return std::string("라인업: AI");
        }
        if (args.size() != 9) {
            return MakeError(ErrorCode::InvalidArgument, "lineup 선수:포지션 9개 (투수 자리는 P)");
        }
        std::array<PlayerId, 9> order{};
        std::array<domain::Position, 9> pos{};
        std::string text;
        for (std::size_t k = 0; k < 9; ++k) {
            const auto colon = args[k].rfind(':');
            const std::string key = colon == std::string::npos ? args[k] : args[k].substr(0, colon);
            const std::string p = colon == std::string::npos ? "" : args[k].substr(colon + 1);
            std::optional<domain::Position> position;
            for (std::size_t i = 0; i < domain::kPositionCount; ++i) {
                if (domain::kPositionKeys[i] == p) {
                    position = static_cast<domain::Position>(i + 1);
                }
            }
            if (!position) {
                return MakeError(ErrorCode::InvalidArgument, "포지션 오류: " + args[k]);
            }
            pos[k] = *position;
            if (*position != domain::Position::Pitcher) {
                auto r = ResolvePlayer(key);
                if (!r) {
                    return r.GetError();
                }
                order[k] = PlayerId(r.Value());
                if (state.people[order[k].value].org != team) {
                    return MakeError(ErrorCode::InvalidArgument, pack.players[order[k].value].nameKo + ": 우리 구단 선수가 아님");
                }
                text += " " + pack.players[order[k].value].nameKo + "(" + p + ")";
            } else {
                text += " 투수";
            }
        }
        u->lineupSet = true;
        u->lineupOrder = order;
        u->lineupPositions = pos;
        RecordUserCommand(team, {}, "라인업:" + text);
        return "라인업:" + text + " (출전 불가 선수가 있는 날은 AI 라인업)";
    }
    return MakeError(ErrorCode::InvalidArgument, "명령: control on|off, delegate, register, deregister, release, sign, draftlist, "
                                                 "offer, faoffer, trade, answer, rotation, lineup");
}

const league::ScheduledGame* Universe::NextGameOf(TeamId team) const
{
    const league::ScheduledGame* best = nullptr;
    for (const LeagueSeason& ls : state.seasons) {
        for (const auto& g : ls.schedule) {
            if ((g.away != team && g.home != team) || g.date < state.date || g.status == league::GameStatus::Final) {
                continue;
            }
            if (best == nullptr || g.date < best->date || (g.date == best->date && g.id < best->id)) {
                best = &g;
            }
        }
    }
    return best;
}

// 사용자 제안 트레이드: 상대 AI 구단이 스카우팅 평가로 판단 (TryTrade 와 같은 가치 기준)
Result<Universe::TradeOpinion> Universe::JudgeTrade(TeamId team, TeamId other, const std::vector<PlayerId>& give,
                                                    const std::vector<PlayerId>& get) const
{
    if (give.empty() || get.empty() || other == team || pack.teams[other.value].level != domain::TeamLevel::First) {
        return MakeError(ErrorCode::InvalidArgument, "트레이드: 상대 1군 구단, 내줄 선수, 받을 선수 필요");
    }
    const int year = state.date.Month() >= 11 ? state.date.Year() + 1 : state.date.Year();
    if (!AiHandles(other, 1)) {
        return MakeError(ErrorCode::InvalidArgument, "상대도 사용자 구단 (AI 판단 불가)");
    }
    // 상대 구단 판단: 받는 패키지 가치(다수 할인) ≥ 내주는 선수 가치 × 여유 (TryTrade 와 같은 기준)
    TradeOpinion o;
    std::vector<double> recv;
    for (PlayerId id : give) {
        if (state.people[id.value].org != team) {
            return MakeError(ErrorCode::InvalidArgument, pack.players[id.value].nameKo + ": 우리 구단 선수가 아님");
        }
        recv.push_back(TradeValue(other, id, year));
    }
    for (PlayerId id : get) {
        if (state.people[id.value].org != other) {
            return MakeError(ErrorCode::InvalidArgument, pack.players[id.value].nameKo + ": 상대 구단 선수가 아님");
        }
        o.gives += TradeValue(other, id, year);
    }
    std::sort(recv.begin(), recv.end(), std::greater<>());
    double w = 1.0;
    for (double x : recv) {
        o.gets += x * w;
        w *= econ.tradeManyDiscount;
    }
    o.gives *= econ.tradeMargin;
    return o;
}

Result<std::string> Universe::ProposeTrade(TeamId team, TeamId other, const std::vector<PlayerId>& give,
                                           const std::vector<PlayerId>& get)
{
    const auto o = JudgeTrade(team, other, give, get);
    if (!o) {
        return o.GetError();
    }
    const std::string text = pack.teams[other.value].shortName + " 평가: 받는 가치 " + Num(static_cast<double>(static_cast<int>(o.Value().gets * 10)) / 10) +
                             " / 내주는 가치 " + Num(static_cast<double>(static_cast<int>(o.Value().gives * 10)) / 10);
    if (!o.Value().Accepts()) {
        RecordUserCommand(team, {}, "트레이드 제안 거절: " + pack.teams[other.value].shortName);
        return "거절 — " + text;
    }
    auto r = ExecuteTrade(team, other, give, get, state.date);
    if (!r.Ok()) {
        return MakeError(r.GetError().code, "규정 위반으로 실행 불가: " + r.GetError().message);
    }
    return "수락·실행 — " + text;
}

Result<std::string> Universe::ResolveDecision(PendingDecision& d)
{
    if (d.kind == "trade_offer") {
        if (d.answer == 1) {
            auto r = ExecuteTrade(d.team, d.other, d.give, d.get, state.date); // 사용자 구단이 give 를 내주고 get 을 받는다
            if (!r.Ok()) {
                d.answer = 0;
                return "실행 불가 (이미 상황이 바뀜): " + r.GetError().message;
            }
            return std::string("트레이드 수락·실행");
        }
        return std::string("트레이드 거절");
    }
    if (d.kind == "foreign_resign") { // 외국인 재계약 결정 (docs/30 §7.4)
        const Person& p = state.people[d.player.value];
        if (p.status != PlayerStatus::Active || p.org != d.team || p.econ.contract.Active(d.deadline.Year() + 1)) {
            return std::string("이미 처리됨");
        }
        if (d.answer == 1) {
            ResignForeign(d.team, d.player, state.date);
            return "재계약: " + pack.players[d.player.value].nameKo + " " + std::to_string(state.people[d.player.value].econ.contract.usdSalary) + "만 달러";
        }
        ReleaseForeign(d.team, d.player, state.date, "외국인 재계약 포기");
        return "재계약 포기: " + pack.players[d.player.value].nameKo;
    }
    return std::string("처리됨");
}

// 결정 기한 처리: 응답 없으면 위임 규칙 (AI 가 결정했을 답)
void Universe::DecisionsDaily(Date today)
{
    for (PendingDecision& d : state.decisions) {
        if (d.answer < 0 && today >= d.deadline) {
            d.answer = d.value >= 0 ? (d.value > 0 ? 1 : 0) : 0; // value = AI 기본 답 (1 수락)
            const auto r = ResolveDecision(d);
            notices.push_back("결정 기한 경과 — 위임 규칙 적용: " + d.text + " → " + (r ? r.Value() : r.GetError().message));
        }
    }
    // 1년 지난 결정 기록은 정리
    state.decisions.erase(std::remove_if(state.decisions.begin(), state.decisions.end(),
                                         [&](const PendingDecision& d) { return d.answer >= 0 && today - d.deadline > 365; }),
                          state.decisions.end());
}

void Universe::AddDecision(PendingDecision d)
{
    d.id = state.nextDecisionId++;
    d.created = state.date;
    notices.push_back("[결정 요청 #" + std::to_string(d.id) + "] " + d.text + " (기한 " + d.deadline.ToString() + ")");
    state.decisions.push_back(std::move(d));
}

// 선수 교환 실행: a 는 giveA 를 b 에게, b 는 giveB 를 a 에게. 모두 검증한 뒤 실행 (하나라도 위반이면 아무것도 안 함).
Status Universe::ExecuteTrade(TeamId a, TeamId b, const std::vector<PlayerId>& giveA, const std::vector<PlayerId>& giveB, Date today)
{
    const int maxContracted = TopRules().roster.contractedMax;
    const int na = static_cast<int>(giveA.size());
    const int nb = static_cast<int>(giveB.size());
    for (const auto& [team, change] : {std::pair<TeamId, int>{a, nb - na}, std::pair<TeamId, int>{b, na - nb}}) {
        if (ContractedCount(state, team, true) + change > maxContracted) {
            return MakeError(ErrorCode::ValidationError, pack.teams[team.value].shortName + " 소속선수가 정원(" + std::to_string(maxContracted) + "명)을 넘음");
        }
    }
    const std::uint32_t tradeId = state.nextTradeId;
    auto make = [&](PlayerId id, TeamId to, TeamId from) {
        Transaction t;
        t.date = today;
        t.type = TxnType::Trade;
        t.player = id;
        t.team = to;
        t.team2 = from;
        t.value = static_cast<int>(tradeId);
        t.note = "트레이드 #" + std::to_string(tradeId) + " (사용자 구단)";
        return t;
    };
    std::vector<Transaction> all;
    for (PlayerId id : giveA) {
        all.push_back(make(id, b, a));
    }
    for (PlayerId id : giveB) {
        all.push_back(make(id, a, b));
    }
    for (const Transaction& t : all) {
        if (state.people[t.player.value].org != t.team2) {
            return MakeError(ErrorCode::ValidationError, pack.players[t.player.value].nameKo + ": 소속이 바뀜");
        }
        const ValidationResult r = ValidateTransaction(t);
        if (!r.Ok()) {
            return MakeError(ErrorCode::ValidationError, pack.players[t.player.value].nameKo + " " + r.ruleId + ": " + r.message);
        }
    }
    ++state.nextTradeId;
    std::string desc = pack.teams[a.value].shortName + " ↔ " + pack.teams[b.value].shortName + ":";
    for (Transaction& t : all) {
        desc += " " + pack.players[t.player.value].nameKo;
        ApplyTransaction(std::move(t));
    }
    RebuildRosters(today);
    notices.push_back("트레이드 #" + std::to_string(tradeId) + " " + desc);
    return Status::Success();
}
// 이번 시즌 팀 구성에 맞는 포스트시즌 형식: 팩 형식이 지구·시드 수를 만족하지 못하면 1·2위 7전 4선승 결승 (사용자 리그·승강제)
const domain::PostseasonFormat& Universe::PostseasonFor(const LeagueSeason& ls) const
{
    const domain::PostseasonFormat& f = pack.leagues[static_cast<std::size_t>(ls.league)].postseason;
    bool ok = true;
    auto check = [&](const domain::BracketSlot& s) {
        if (s.kind == domain::BracketSlot::Kind::Seed && s.seed > static_cast<int>(ls.teams.size())) {
            ok = false;
        }
        if (s.kind == domain::BracketSlot::Kind::DivisionSeed &&
            (static_cast<std::size_t>(s.division) >= ls.divisions.size() ||
             s.seed > static_cast<int>(ls.divisions[static_cast<std::size_t>(s.division)].size()))) {
            ok = false;
        }
    };
    for (const domain::PostseasonRound& r : f.rounds) {
        check(r.slotA);
        check(r.slotB);
    }
    if (ok) {
        return f;
    }
    static const domain::PostseasonFormat simple = [] {
        domain::PostseasonFormat s;
        domain::PostseasonRound r;
        r.id = "FINAL";
        r.nameKo = "챔피언결정전";
        r.slotA.seed = 1;
        r.slotB.seed = 2;
        r.winsNeeded = 4;
        r.maxGames = 7;
        r.homePattern = "HHAAAHH";
        s.rounds.push_back(r);
        return s;
    }();
    return simple;
}
} // namespace kbu::universe
