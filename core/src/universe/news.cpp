#include "kbu/domain/uniform.hpp"
#include "kbu/universe/news.hpp"

#include <yyjson.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace kbu::universe {

using calendar::Date;
using league::GameType;

namespace {

// 부문별 달성 기록: first 부터 step 마다. near = 이만큼 남으면 "곧 달성"
struct StatRule
{
    RecordStat stat;
    const char* ko;
    const char* unit;
    const char* seasonKey; // 한 시즌 최고 기록의 키 (없으면 "")
    int first;
    int step;
    int near;
};
constexpr StatRule kRules[kRecordStats] = {
    {RecordStat::Hits, "안타", "안타", "h", 1000, 500, 25},
    {RecordStat::HomeRuns, "홈런", "홈런", "hr", 100, 50, 5},
    {RecordStat::Rbi, "타점", "타점", "rbi", 500, 500, 20},
    {RecordStat::Runs, "득점", "득점", "r", 500, 500, 20},
    {RecordStat::Steals, "도루", "도루", "sb", 100, 100, 5},
    {RecordStat::BatterGames, "경기 출장", "경기 출장", "", 1000, 500, 15},
    {RecordStat::Wins, "승리", "승", "w", 50, 50, 3},
    {RecordStat::Saves, "세이브", "세이브", "sv", 50, 50, 5},
    {RecordStat::Holds, "홀드", "홀드", "hld", 50, 50, 5},
    {RecordStat::Strikeouts, "탈삼진", "탈삼진", "so_p", 500, 500, 30},
    {RecordStat::Outs, "이닝", "이닝", "", 1500, 1500, 60}, // 아웃 수 (500이닝마다)
    {RecordStat::PitcherGames, "경기 등판", "경기 등판", "", 500, 100, 8},
};

const StatRule& Rule(RecordStat s)
{
    return kRules[static_cast<std::size_t>(s)];
}

bool ForBatter(RecordStat s)
{
    return s <= RecordStat::BatterGames;
}

int DaysBetween(Date a, Date b)
{
    return static_cast<int>(b - a);
}

// 한글 조사: 받침이 있으면 with, 없으면 without
std::string Josa(const std::string& word, const char* with, const char* without)
{
    if (word.size() < 3) {
        return word + without;
    }
    const auto* p = reinterpret_cast<const unsigned char*>(word.data() + word.size() - 3);
    const int code = ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
    if (code < 0xAC00 || code > 0xD7A3) {
        return word + without;
    }
    const int last = (code - 0xAC00) % 28;
    const bool ro = std::string(without) == "로"; // "으로/로" 는 ㄹ 받침도 받침 없는 쪽
    return word + (last != 0 && !(ro && last == 8) ? with : without);
}

std::string Join(const std::vector<std::string>& parts, const char* sep = ", ")
{
    std::string out;
    for (const std::string& p : parts) {
        out += (out.empty() ? "" : sep) + p;
    }
    return out;
}

void Accumulate(std::map<std::uint32_t, CareerLine>& to, const stats::SeasonStatBook& book)
{
    for (const auto& [key, line] : book.Lines()) {
        CareerLine& c = to[key.first];
        c.bat.Add(line.bat);
        c.pit.Add(line.pit);
    }
}

// 같은 순위는 같은 번호
void Number(std::vector<RecordRank>& list, std::size_t n)
{
    std::stable_sort(list.begin(), list.end(), [](const RecordRank& a, const RecordRank& b) { return a.value > b.value; });
    if (list.size() > n) {
        list.resize(n);
    }
    for (std::size_t i = 0; i < list.size(); ++i) {
        list[i].rank = i > 0 && list[i].value == list[i - 1].value ? list[i - 1].rank : static_cast<int>(i) + 1;
    }
}

int ReadInt(yyjson_val* obj, const char* key)
{
    yyjson_val* v = yyjson_obj_get(obj, key);
    return yyjson_is_int(v) ? static_cast<int>(yyjson_get_sint(v)) : 0;
}

std::string ReadText(yyjson_val* obj, const char* key)
{
    const char* s = yyjson_get_str(yyjson_obj_get(obj, key));
    return s != nullptr ? s : "";
}

CareerLine ReadLine(yyjson_val* p)
{
    CareerLine c;
    if (yyjson_val* b = yyjson_obj_get(p, "bat"); b != nullptr) {
        c.bat.g = ReadInt(b, "g"), c.bat.pa = ReadInt(b, "pa"), c.bat.ab = ReadInt(b, "ab"), c.bat.r = ReadInt(b, "r");
        c.bat.h = ReadInt(b, "h"), c.bat.d2 = ReadInt(b, "d2"), c.bat.d3 = ReadInt(b, "d3"), c.bat.hr = ReadInt(b, "hr");
        c.bat.rbi = ReadInt(b, "rbi"), c.bat.sb = ReadInt(b, "sb"), c.bat.bb = ReadInt(b, "bb"), c.bat.hbp = ReadInt(b, "hbp");
        c.bat.so = ReadInt(b, "so");
    }
    if (yyjson_val* q = yyjson_obj_get(p, "pit"); q != nullptr) {
        c.pit.g = ReadInt(q, "g"), c.pit.w = ReadInt(q, "w"), c.pit.l = ReadInt(q, "l"), c.pit.sv = ReadInt(q, "sv");
        c.pit.hld = ReadInt(q, "hld"), c.pit.outs = ReadInt(q, "outs"), c.pit.so = ReadInt(q, "so"), c.pit.er = ReadInt(q, "er");
        c.pit.bb = ReadInt(q, "bb"), c.pit.h = ReadInt(q, "h");
    }
    return c;
}

} // namespace

std::string_view RecordStatKo(RecordStat s)
{
    return Rule(s).ko;
}

std::string RecordText(RecordStat s, int value)
{
    return std::to_string(s == RecordStat::Outs ? value / 3 : value) + Rule(s).unit;
}

int RecordValue(const CareerLine& c, RecordStat s)
{
    switch (s) {
    case RecordStat::Hits: return c.bat.h;
    case RecordStat::HomeRuns: return c.bat.hr;
    case RecordStat::Rbi: return c.bat.rbi;
    case RecordStat::Runs: return c.bat.r;
    case RecordStat::Steals: return c.bat.sb;
    case RecordStat::BatterGames: return c.bat.pa > 0 ? c.bat.g : 0;
    case RecordStat::Wins: return c.pit.w;
    case RecordStat::Saves: return c.pit.sv;
    case RecordStat::Holds: return c.pit.hld;
    case RecordStat::Strikeouts: return c.pit.so;
    case RecordStat::Outs: return c.pit.outs;
    case RecordStat::PitcherGames: return c.pit.g;
    case RecordStat::Count: break;
    }
    return 0;
}

Result<RealHistory> LoadRealHistory(const std::filesystem::path& file, const data::LoadedPack& pack)
{
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return MakeError(ErrorCode::NotFound, "실제 통산 기록 파일 없음: " + file.string());
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    const std::string text = buffer.str();
    yyjson_doc* doc = yyjson_read(text.data(), text.size(), 0);
    yyjson_val* root = yyjson_doc_get_root(doc);
    if (!yyjson_is_obj(yyjson_obj_get(root, "players")) || !yyjson_is_arr(yyjson_obj_get(root, "legends"))) {
        yyjson_doc_free(doc);
        return MakeError(ErrorCode::ParseError, "실제 통산 기록 파일 형식 오류: " + file.string());
    }
    RealHistory out;
    std::size_t i = 0;
    std::size_t n = 0;
    yyjson_val* key = nullptr;
    yyjson_val* val = nullptr;
    yyjson_obj_foreach(yyjson_obj_get(root, "players"), i, n, key, val)
    {
        const CareerLine line = ReadLine(val);
        if (const auto id = pack.FindPlayer(yyjson_get_str(key)); id) {
            out.players[id->value] = line;
        } else {
            out.others.push_back({ReadText(val, "name"), ReadText(val, "team"), line});
        }
    }
    yyjson_arr_foreach(yyjson_obj_get(root, "legends"), i, n, val)
    {
        out.others.push_back({ReadText(val, "name"), ReadText(val, "team"), ReadLine(val)});
    }
    yyjson_obj_foreach(yyjson_obj_get(root, "season"), i, n, key, val)
    {
        auto& list = out.season[yyjson_get_str(key)];
        std::size_t k = 0;
        std::size_t m = 0;
        yyjson_val* e = nullptr;
        yyjson_arr_foreach(val, k, m, e)
        {
            list.push_back({ReadText(e, "name"), ReadText(e, "team"), ReadInt(e, "value"), ReadInt(e, "year")});
        }
    }
    yyjson_doc_free(doc);
    return out;
}

Result<RealSeasons> LoadRealSeasons(const std::filesystem::path& file, const data::LoadedPack& pack)
{
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return MakeError(ErrorCode::NotFound, "연도별 실제 기록 파일 없음: " + file.string());
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    const std::string text = buffer.str();
    yyjson_doc* doc = yyjson_read(text.data(), text.size(), 0);
    yyjson_val* root = yyjson_doc_get_root(doc);
    if (!yyjson_is_obj(yyjson_obj_get(root, "years")) || !yyjson_is_obj(yyjson_obj_get(root, "names"))) {
        yyjson_doc_free(doc);
        return MakeError(ErrorCode::ParseError, "연도별 실제 기록 파일 형식 오류: " + file.string());
    }
    RealSeasons out;
    std::size_t i = 0;
    std::size_t n = 0;
    yyjson_val* key = nullptr;
    yyjson_val* val = nullptr;
    yyjson_arr_foreach(yyjson_obj_get(root, "teams"), i, n, val)
    {
        out.teams.push_back(yyjson_get_str(val) != nullptr ? yyjson_get_str(val) : "");
    }
    std::map<std::string, std::uint32_t> ids;
    yyjson_obj_foreach(yyjson_obj_get(root, "names"), i, n, key, val)
    {
        const std::string id = yyjson_get_str(key);
        ids[id] = static_cast<std::uint32_t>(out.people.size());
        out.people.push_back({yyjson_get_str(val) != nullptr ? yyjson_get_str(val) : "", pack.FindPlayer("kbo:p" + id).value_or(PlayerId())});
    }
    // 칸 이름 → 기록
    using Setter = int* (*)(CareerLine&);
    static const std::map<std::string, Setter> bat = {
        {"G", [](CareerLine& c) { return &c.bat.g; }},     {"PA", [](CareerLine& c) { return &c.bat.pa; }},   {"AB", [](CareerLine& c) { return &c.bat.ab; }},
        {"H", [](CareerLine& c) { return &c.bat.h; }},     {"2B", [](CareerLine& c) { return &c.bat.d2; }},   {"3B", [](CareerLine& c) { return &c.bat.d3; }},
        {"HR", [](CareerLine& c) { return &c.bat.hr; }},   {"RBI", [](CareerLine& c) { return &c.bat.rbi; }}, {"SB", [](CareerLine& c) { return &c.bat.sb; }},
        {"CS", [](CareerLine& c) { return &c.bat.cs; }},   {"BB", [](CareerLine& c) { return &c.bat.bb; }},   {"HBP", [](CareerLine& c) { return &c.bat.hbp; }},
        {"SO", [](CareerLine& c) { return &c.bat.so; }},   {"R", [](CareerLine& c) { return &c.bat.r; }},     {"SF", [](CareerLine& c) { return &c.bat.sf; }},
    };
    static const std::map<std::string, Setter> pit = {
        {"G", [](CareerLine& c) { return &c.pit.g; }},     {"W", [](CareerLine& c) { return &c.pit.w; }},     {"L", [](CareerLine& c) { return &c.pit.l; }},
        {"SV", [](CareerLine& c) { return &c.pit.sv; }},   {"HLD", [](CareerLine& c) { return &c.pit.hld; }}, {"CG", [](CareerLine& c) { return &c.pit.cg; }},
        {"SHO", [](CareerLine& c) { return &c.pit.sho; }}, {"IP", [](CareerLine& c) { return &c.pit.outs; }}, {"H", [](CareerLine& c) { return &c.pit.h; }},
        {"HR", [](CareerLine& c) { return &c.pit.hr; }},   {"BB", [](CareerLine& c) { return &c.pit.bb; }},   {"HBP", [](CareerLine& c) { return &c.pit.hbp; }},
        {"SO", [](CareerLine& c) { return &c.pit.so; }},   {"R", [](CareerLine& c) { return &c.pit.r; }},     {"ER", [](CareerLine& c) { return &c.pit.er; }},
    };
    auto read = [&](const char* kind, const std::map<std::string, Setter>& setters, std::map<int, std::vector<RealSeasons::Line>>& to) {
        std::vector<Setter> columns;
        std::size_t a = 0;
        std::size_t b = 0;
        yyjson_val* v = nullptr;
        yyjson_arr_foreach(yyjson_obj_get(root, kind), a, b, v)
        {
            const auto it = setters.find(yyjson_get_str(v) != nullptr ? yyjson_get_str(v) : "");
            columns.push_back(it != setters.end() ? it->second : nullptr);
        }
        yyjson_val* year = nullptr;
        yyjson_obj_foreach(yyjson_obj_get(root, "years"), a, b, year, v)
        {
            const int y = std::atoi(yyjson_get_str(year));
            auto& list = to[y];
            std::size_t c = 0;
            std::size_t d = 0;
            yyjson_val* row = nullptr;
            yyjson_arr_foreach(yyjson_obj_get(v, kind), c, d, row)
            {
                RealSeasons::Line l;
                l.year = y;
                const auto who = ids.find(std::to_string(yyjson_get_sint(yyjson_arr_get(row, 0))));
                l.team = static_cast<std::uint32_t>(yyjson_get_sint(yyjson_arr_get(row, 1)));
                if (who == ids.end() || l.team >= out.teams.size()) {
                    continue;
                }
                l.person = who->second;
                const std::size_t cells = yyjson_arr_size(row);
                l.runs = cells >= columns.size() + 2;
                for (std::size_t k = 0; k < columns.size() && k + 2 < cells; ++k) {
                    if (columns[k] != nullptr) {
                        *columns[k](l.line) = static_cast<int>(yyjson_get_sint(yyjson_arr_get(row, k + 2)));
                    }
                }
                list.push_back(l);
            }
        }
    };
    read("bat", bat, out.batters);
    read("pit", pit, out.pitchers);
    yyjson_doc_free(doc);
    return out;
}

std::vector<RealSeasons::Line> RealSeasons::Of(std::uint32_t person, bool pitching) const
{
    std::vector<Line> out;
    for (const auto& [year, list] : pitching ? pitchers : batters) {
        for (const Line& l : list) {
            if (l.person == person) {
                out.push_back(l);
            }
        }
    }
    return out;
}

std::vector<RealSeasons::Line> RealSeasons::Of(PlayerId player, bool pitching) const
{
    for (std::size_t i = 0; i < people.size(); ++i) {
        if (people[i].player == player && player.IsValid()) {
            return Of(static_cast<std::uint32_t>(i), pitching);
        }
    }
    return {};
}

NewsDesk::NewsDesk(std::shared_ptr<const RealHistory> in) : real(in ? std::move(in) : std::make_shared<const RealHistory>()) {}

NewsItem& NewsDesk::Post(Date date, NewsKind kind, int weight, std::vector<TeamId> who, std::string title)
{
    NewsItem n;
    n.date = date;
    n.kind = kind;
    n.weight = weight;
    n.teams = std::move(who);
    n.title = std::move(title);
    items.push_back(std::move(n));
    return items.back();
}

bool NewsDesk::Known(PlayerId id) const
{
    const auto it = base.find(id.value);
    return it != base.end() && (it->second.bat.pa >= 1200 || it->second.pit.outs >= 900 || it->second.pit.g >= 200);
}

// 새 시즌: 지난 시즌까지의 통산을 다시 만든다
void NewsDesk::StartYear(const Universe& u)
{
    const UniverseState& st = u.State();
    year = st.year;
    games = 0;
    nextTxn = 0;
    injuries = 0;
    awards = 0;
    cups = 0;
    told.clear();
    forms.clear();
    teams.clear();
    lastOfRound.clear();
    lastRegular = lastGame = Date();
    // 지난겨울 거래 소식은 시즌 준비 기간에도 볼 수 있게 남긴다
    items.erase(std::remove_if(items.begin(), items.end(),
                               [&](const NewsItem& n) { return n.kind != NewsKind::Deal || n.date < Date::FromYmd(year - 1, 11, 1); }),
                items.end());

    base = real->players;
    achieved.clear();
    best.fill(0);
    for (const StatRule& r : kRules) {
        if (const auto it = real->season.find(r.seasonKey); it != real->season.end() && !it->second.empty()) {
            best[static_cast<std::size_t>(r.stat)] = it->second.front().value;
        }
    }
    std::vector<const SeasonArchive*> past;
    for (const SeasonArchive& a : st.archives) {
        if (a.league == 0 && a.year < year) {
            past.push_back(&a);
        }
    }
    std::sort(past.begin(), past.end(), [](const auto* a, const auto* b) { return a->year < b->year; });
    for (const SeasonArchive* a : past) {
        std::map<std::uint32_t, CareerLine> season;
        Accumulate(season, a->regular);
        std::map<std::uint32_t, TeamId> club;
        for (const auto& [key, line] : a->regular.Lines()) {
            club[key.first] = line.team;
        }
        for (const auto& [id, line] : season) {
            CareerLine& total = base[id];
            const CareerLine before = total;
            total.bat.Add(line.bat);
            total.pit.Add(line.pit);
            for (const StatRule& r : kRules) {
                const auto s = static_cast<std::size_t>(r.stat);
                best[s] = std::max(best[s], RecordValue(line, r.stat));
                const int x = RecordValue(before, r.stat);
                const int y = RecordValue(total, r.stat);
                for (int goal = r.first; goal <= y; goal += r.step) {
                    if (goal > x) {
                        achieved.push_back({a->year, Date(), PlayerId(id), club[id], r.stat, goal});
                    }
                }
            }
        }
    }
    for (const StatRule& r : kRules) {
        const auto top = CareerTop(u, r.stat, 10);
        tenth[static_cast<std::size_t>(r.stat)] = top.size() == 10 ? top.back().value : 1;
    }
}

void NewsDesk::Update(const Universe& u)
{
    const UniverseState& st = u.State();
    if (year != st.year || games > st.games.size()) {
        StartYear(u);
    }
    const std::size_t known = items.size();
    // 불러온 저장은 경기 ID 순이라 날짜 순으로 다시 세운다. 하루 안에서는 늘 ID 순으로 본다
    std::vector<const GameRecord*> played;
    std::size_t count = 0;
    for (const GameRecord& g : st.games) {
        if (g.year != year) {
            continue;
        }
        if (++count > games && g.league == 0) {
            played.push_back(&g);
        }
    }
    games = count;
    std::sort(played.begin(), played.end(), [](const GameRecord* a, const GameRecord* b) { return a->date != b->date ? a->date < b->date : a->id < b->id; });
    for (const GameRecord* g : played) {
        if (g->eventBlob.empty()) {
            continue;
        }
        if (const auto events = u.GameEvents(*g)) {
            AddGame(u, *g, events.Value());
        }
    }
    AddSeason(u);
    std::size_t from = 0;
    while (from < st.txns.size() && (st.txns[from].id < nextTxn || st.txns[from].date.Year() != year)) {
        ++from;
    }
    AddDeals(u, st.txns, from);
    if (!st.txns.empty()) {
        nextTxn = std::max(nextTxn, st.txns.back().id + 1);
    }
    AddInjuries(u);
    AddAwards(u);
    fresh.assign(items.begin() + static_cast<std::ptrdiff_t>(known), items.end());
    Sort();
}

void NewsDesk::AddPastDeals(const Universe& u, const std::vector<Transaction>& txns)
{
    AddDeals(u, txns, 0);
    Sort();
}

void NewsDesk::Sort()
{
    std::stable_sort(items.begin(), items.end(), [](const NewsItem& a, const NewsItem& b) {
        return a.date != b.date ? a.date < b.date : a.kind != b.kind ? a.kind < b.kind : a.title < b.title;
    });
}

std::vector<NewsItem> NewsDesk::Preview(const Universe& u, const GameRecord& g, const std::vector<match::GameEvent>& events) const
{
    NewsDesk copy = *this;
    copy.items.clear();
    copy.fresh.clear();
    if (copy.year != u.State().year) {
        copy.StartYear(u);
        copy.items.clear();
    }
    copy.AddGame(u, g, events);
    return copy.items;
}

CareerLine NewsDesk::Career(PlayerId id) const
{
    CareerLine out;
    if (const auto it = base.find(id.value); it != base.end()) {
        out = it->second;
    }
    if (const auto it = forms.find(id.value); it != forms.end()) {
        out.bat.Add(it->second.season.bat);
        out.pit.Add(it->second.season.pit);
    }
    return out;
}

std::vector<RecordRank> NewsDesk::CareerTop(const Universe& u, RecordStat s, std::size_t n) const
{
    std::vector<RecordRank> list;
    for (const RealHistory::Other& o : real->others) {
        if (const int v = RecordValue(o.line, s); v > 0) {
            list.push_back({0, PlayerId(), o.name, o.team, v, 0});
        }
    }
    std::set<std::uint32_t> ids;
    for (const auto& [id, line] : base) {
        ids.insert(id);
    }
    for (const auto& [id, form] : forms) {
        ids.insert(id);
    }
    for (const std::uint32_t id : ids) {
        if (const int v = RecordValue(Career(PlayerId(id)), s); v > 0 && id < u.Pack().players.size()) {
            list.push_back({0, PlayerId(id), u.Pack().players[id].nameKo, "", v, 0});
        }
    }
    Number(list, n);
    return list;
}

std::vector<RecordRank> NewsDesk::SeasonTop(const Universe& u, RecordStat s, std::size_t n) const
{
    std::vector<RecordRank> list;
    if (const auto it = real->season.find(Rule(s).seasonKey); it != real->season.end()) {
        for (const RealHistory::Mark& m : it->second) {
            list.push_back({0, PlayerId(), m.name, m.team, m.value, m.year});
        }
    }
    auto add = [&](std::uint32_t id, const CareerLine& line, int when) {
        if (const int v = RecordValue(line, s); v > 0 && id < u.Pack().players.size()) {
            list.push_back({0, PlayerId(id), u.Pack().players[id].nameKo, "", v, when});
        }
    };
    for (const SeasonArchive& a : u.State().archives) {
        if (a.league == 0 && a.year < year) {
            std::map<std::uint32_t, CareerLine> season;
            Accumulate(season, a.regular);
            for (const auto& [id, line] : season) {
                add(id, line, a.year);
            }
        }
    }
    for (const auto& [id, form] : forms) {
        add(id, form.season, year);
    }
    Number(list, n);
    return list;
}

std::vector<RecordChase> NewsDesk::Chases(const Universe& u, TeamId team) const
{
    std::vector<RecordChase> out;
    for (const StatRule& r : kRules) {
        const std::vector<RecordRank> top = CareerTop(u, r.stat, 10);
        for (const PlayerId id : u.OrgPlayers(team)) {
            const Person& p = u.GetPerson(id);
            const bool pitcher = u.Pack().players[id.value].role == domain::RegisteredRole::Pitcher;
            if (p.status != PlayerStatus::Active || ForBatter(r.stat) == pitcher) {
                continue;
            }
            const int v = RecordValue(Career(id), r.stat);
            if (v <= 0) {
                continue;
            }
            int goal = r.first;
            while (goal <= v) {
                goal += r.step;
            }
            if (goal - v <= r.near) {
                out.push_back({id, r.stat, v, goal, ""});
            }
            // 통산 10위 안의 바로 윗사람
            const RecordRank* above = nullptr;
            for (const RecordRank& k : top) {
                if (k.value >= v && k.player != id) {
                    above = &k;
                }
            }
            if (above != nullptr && above->value + 1 - v <= r.near) {
                out.push_back({id, r.stat, v, above->value + 1, "통산 " + std::to_string(above->rank) + "위 " + above->name});
            }
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const RecordChase& a, const RecordChase& b) {
        return static_cast<double>(a.goal - a.value) / Rule(a.stat).near < static_cast<double>(b.goal - b.value) / Rule(b.stat).near;
    });
    return out;
}

// ---------------------------------------------------------------- 경기

void NewsDesk::CheckCareer(const Universe& u, const GameRecord& g, PlayerId id, TeamId team, const CareerLine& before, const CareerLine& after)
{
    const std::string who = u.Pack().GetTeam(team).shortName + " " + u.Pack().players[id.value].nameKo;
    for (const StatRule& r : kRules) {
        const int x = RecordValue(before, r.stat);
        const int y = RecordValue(after, r.stat);
        if (y <= x) {
            continue;
        }
        for (int goal = r.first; goal <= y; goal += r.step) {
            if (goal <= x) {
                continue;
            }
            NewsItem& n = Post(g.date, NewsKind::Record, goal >= r.first + r.step ? 2 : 1, {team}, who + ", 통산 " + RecordText(r.stat, goal) + " 달성");
            n.player = id;
            n.game = g.id;
            n.achievement = true;
            achieved.push_back({year, g.date, id, team, r.stat, goal});
        }
        // 통산 10위 안에서 누군가를 넘어섰을 때. 실제 기록이 없는 세계에서는 순위가 뜻이 없어 알리지 않는다
        if (y <= std::max(tenth[static_cast<std::size_t>(r.stat)], r.first)) {
            continue;
        }
        int above = 0;
        const RealHistory::Other* passedOther = nullptr;
        std::uint32_t passedPlayer = PlayerId::kInvalidValue;
        int passed = 0;
        auto look = [&](int v) {
            above += v > y ? 1 : 0;
            return v >= x && v < y && v >= passed;
        };
        for (const RealHistory::Other& o : real->others) {
            if (const int v = RecordValue(o.line, r.stat); look(v)) {
                passed = v;
                passedOther = &o;
            }
        }
        for (const auto& [other, line] : base) {
            if (other == id.value) {
                continue;
            }
            if (const int v = RecordValue(Career(PlayerId(other)), r.stat); look(v)) {
                passed = v;
                passedOther = nullptr;
                passedPlayer = other;
            }
        }
        if (above >= 10 || (passedOther == nullptr && passedPlayer == PlayerId::kInvalidValue)) {
            continue;
        }
        const std::string over = passedOther != nullptr ? passedOther->name : u.Pack().players[passedPlayer].nameKo;
        NewsItem& n = Post(g.date, NewsKind::Record, above == 0 ? 3 : 2, {team},
                           above == 0 ? who + ", KBO 통산 최다 " + std::string(r.ko) + " 신기록"
                                      : who + ", 통산 " + std::string(r.ko) + " " + std::to_string(above + 1) + "위로");
        n.body = Josa(over, "을", "를") + " 넘어섰습니다. 지금까지 " + RecordText(r.stat, y) + ".";
        n.player = id;
        n.game = g.id;
        n.achievement = true;
    }
}

void NewsDesk::CheckSeason(const Universe& u, const GameRecord& g, PlayerId id, TeamId team, const CareerLine& before, const CareerLine& after)
{
    const std::string who = u.Pack().GetTeam(team).shortName + " " + u.Pack().players[id.value].nameKo;
    struct Goal
    {
        RecordStat stat;
        std::vector<int> at;
        int big; // 이 값부터 리그 소식
    };
    static const std::vector<Goal> goals = {
        {RecordStat::Hits, {150, 200}, 200},      {RecordStat::HomeRuns, {20, 30, 40, 50}, 30}, {RecordStat::Rbi, {100, 130}, 100},
        {RecordStat::Steals, {30, 50}, 50},       {RecordStat::Wins, {10, 15, 20}, 15},         {RecordStat::Saves, {20, 30, 40}, 30},
        {RecordStat::Holds, {20, 30}, 30},        {RecordStat::Strikeouts, {100, 150, 200}, 200},
    };
    for (const Goal& goal : goals) {
        const int x = RecordValue(before, goal.stat);
        const int y = RecordValue(after, goal.stat);
        for (const int v : goal.at) {
            if (x < v && y >= v) {
                NewsItem& n = Post(g.date, NewsKind::Record, v >= goal.big ? 2 : 1, {team}, who + ", 시즌 " + RecordText(goal.stat, v));
                n.player = id;
                n.game = g.id;
                n.achievement = true;
            }
        }
    }
    for (const int v : {20, 30, 40}) {
        const bool had = before.bat.hr >= v && before.bat.sb >= v;
        if (!had && after.bat.hr >= v && after.bat.sb >= v) {
            const std::string pair = std::to_string(v) + "홈런-" + std::to_string(v) + "도루";
            NewsItem& n = Post(g.date, NewsKind::Record, v >= 30 ? 3 : 2, {team}, who + ", " + pair + " 달성");
            n.player = id;
            n.game = g.id;
            n.achievement = true;
        }
    }
    for (const StatRule& r : kRules) {
        int& top = best[static_cast<std::size_t>(r.stat)];
        const int mark = top;
        if (r.seasonKey[0] == '\0' || mark <= 0 || RecordValue(after, r.stat) <= mark) {
            continue;
        }
        top = RecordValue(after, r.stat);
        if (told.insert("mark:" + std::string(r.seasonKey) + ":" + std::to_string(id.value)).second) {
            NewsItem& n = Post(g.date, NewsKind::Record, 3, {team}, who + ", KBO 한 시즌 최다 " + std::string(r.ko) + " 신기록");
            n.body = "종전 기록은 " + RecordText(r.stat, mark) + "입니다.";
            n.player = id;
            n.game = g.id;
            n.achievement = true;
        }
    }
}

void NewsDesk::AddGame(const Universe& u, const GameRecord& g, const std::vector<match::GameEvent>& events)
{
    const data::LoadedPack& pack = u.Pack();
    const match::BoxScore box = match::BuildBoxScore(events);
    const stats::GameStats gs = stats::BuildGameStats(pack, events, box, g.date.Month());
    const bool regular = g.type != GameType::Postseason;
    const TeamId side[2] = {g.away, g.home};
    const int runs[2] = {g.awayRuns, g.homeRuns};
    auto club = [&](TeamId t) { return pack.GetTeam(t).shortName; };
    const std::string score = club(g.away) + " " + std::to_string(g.awayRuns) + " : " + std::to_string(g.homeRuns) + " " + club(g.home);
    auto post = [&](int weight, TeamId t, PlayerId p, std::string title, std::string body) {
        NewsItem& n = Post(g.date, NewsKind::Record, weight, {t}, std::move(title));
        n.player = p;
        n.game = g.id;
        n.body = std::move(body);
    };

    for (const stats::PlayerLine& line : gs.players) {
        const PlayerId id = line.player;
        const TeamId team = line.team;
        const std::string who = club(team) + " " + pack.players[id.value].nameKo;
        const std::string rival = club(team == g.home ? g.away : g.home) + "전";
        const stats::BattingStats& b = line.bat;
        const stats::PitchingStats& p = line.pit;
        if (b.Singles() > 0 && b.d2 > 0 && b.d3 > 0 && b.hr > 0) {
            post(3, team, id, who + ", 사이클링 히트", rival + "에서 1루타, 2루타, 3루타, 홈런을 모두 쳤습니다.");
        }
        if (b.hr >= 3) {
            post(2, team, id, who + ", 한 경기 " + std::to_string(b.hr) + "홈런", rival + " " + std::to_string(b.h) + "안타 " + std::to_string(b.rbi) + "타점.");
        } else if (b.rbi >= 6) {
            post(2, team, id, who + ", 한 경기 " + std::to_string(b.rbi) + "타점", rival + " " + std::to_string(b.h) + "안타 " + std::to_string(b.hr) + "홈런.");
        } else if (b.h >= 5) {
            post(2, team, id, who + ", 한 경기 " + std::to_string(b.h) + "안타", rival + "에서 " + std::to_string(b.ab) + "타수 " + std::to_string(b.h) + "안타를 쳤습니다.");
        }
        if (p.so >= 13) {
            post(2, team, id, who + ", 한 경기 " + std::to_string(p.so) + "탈삼진", rival + " " + p.IpText() + "이닝 " + std::to_string(p.r) + "실점.");
        }
        if (p.sho > 0 && p.h > 0) {
            post(2, team, id, who + ", 완봉승", rival + " " + std::to_string(p.h) + "피안타 " + std::to_string(p.so) + "탈삼진 무실점.");
        }
        if (!regular) {
            continue;
        }
        const CareerLine careerBefore = Career(id);
        Form& form = forms[id.value];
        const CareerLine before = form.season;
        form.season.bat.Add(b);
        form.season.pit.Add(p);
        CheckCareer(u, g, id, team, careerBefore, Career(id));
        CheckSeason(u, g, id, team, before, form.season);
        // 연속 안타: 볼넷·사구·희생번트뿐인 경기는 건너뛴다 (야구 규칙 9.23)
        if (b.h > 0) {
            ++form.hitStreak;
            if (form.hitStreak >= 15 && form.hitStreak % 5 == 0) {
                post(form.hitStreak >= 20 ? 2 : 1, team, id, who + ", " + std::to_string(form.hitStreak) + "경기 연속 안타", "");
            }
        } else if (b.ab > 0 || b.sf > 0) {
            if (form.hitStreak >= 20) {
                post(1, team, id, who + ", 연속 안타 " + std::to_string(form.hitStreak) + "경기에서 멈춰", "");
            }
            form.hitStreak = 0;
        }
    }

    // 노히트노런
    for (int t = 0; t < 2; ++t) {
        const int rival = 1 - t;
        if (box.teams[static_cast<std::size_t>(rival)].hits > 0 || box.innings < 9 || box.called || runs[t] <= runs[rival]) {
            continue;
        }
        std::vector<const match::PitcherLine*> arms;
        for (const match::PitcherLine& p : box.pitchers) {
            if (p.team == t) {
                arms.push_back(&p);
            }
        }
        if (arms.size() == 1 && runs[rival] == 0) {
            const match::PitcherLine& p = *arms.front();
            const bool perfect = p.bf == p.outs && p.bb + p.ibb + p.hbp == 0 && box.teams[static_cast<std::size_t>(t)].errors == 0;
            post(3, side[t], p.player, club(side[t]) + " " + pack.players[p.player.value].nameKo + (perfect ? ", 퍼펙트게임" : ", 노히트노런"), score);
        } else if (runs[rival] == 0) {
            post(3, side[t], PlayerId(), club(side[t]) + ", 투수 " + std::to_string(arms.size()) + "명이 팀 노히트노런", score);
        }
    }

    // 끝내기: 홈 팀이 9회 이후 말 공격에서 이겼다
    if (g.homeRuns > g.awayRuns && !box.called) {
        for (auto e = events.rbegin(); e != events.rend(); ++e) {
            if (const auto* pa = std::get_if<match::PlateAppearanceEndData>(&e->data); pa != nullptr) {
                if (e->snap.half != match::Half::Bottom || e->snap.inning < 9) {
                    break; // 9회말을 치르지 않고 이겼다
                }
                const bool homer = pa->result == match::PaResult::HomeRun;
                const bool hit = match::IsHit(pa->result);
                if (pa->rbi > 0 && (homer || hit)) {
                    post(homer ? 2 : 1, g.home, pa->batter, club(g.home) + " " + pack.players[pa->batter.value].nameKo + (homer ? ", 끝내기 홈런" : ", 끝내기 안타"), score);
                } else {
                    post(1, g.home, PlayerId(), club(g.home) + ", " + club(g.away) + "에 끝내기 승리", score);
                }
                break;
            }
        }
    }

    if (g.date > lastGame || lastGame <= Date()) {
        lastGame = g.date;
    }
    if (!regular) {
        lastOfRound[g.roundId] = {g.date, g.id};
        return;
    }
    if (g.date > lastRegular || lastRegular <= Date()) {
        lastRegular = g.date;
    }
    if (g.type != GameType::Regular) {
        return;
    }
    // 연승·연패 (순위표와 같이 무승부면 끊긴다)
    for (int t = 0; t < 2; ++t) {
        int& streak = teams[side[t].value].streak;
        const int was = streak;
        const int won = runs[t] > runs[1 - t] ? 1 : runs[t] < runs[1 - t] ? -1 : 0;
        streak = won == 0 ? 0 : won * was > 0 ? was + won : won;
        const int n = std::abs(streak);
        if (n == 5 || (n >= 7 && n % 2 == 1) || n == 10) {
            NewsItem& item = Post(g.date, NewsKind::Team, n >= 7 ? 2 : 1, {side[t]}, club(side[t]) + ", " + std::to_string(n) + (streak > 0 ? "연승" : "연패"));
            item.game = g.id;
            item.body = score;
        }
        if (std::abs(was) >= 5 && streak * was <= 0) {
            NewsItem& item = Post(g.date, NewsKind::Team, 1, {side[t]}, club(side[t]) + ", " + std::to_string(std::abs(was)) + (was > 0 ? "연승 마감" : "연패 탈출"));
            item.game = g.id;
            item.body = score;
        }
    }
}

// ---------------------------------------------------------------- 시즌

void NewsDesk::AddSeason(const Universe& u)
{
    const LeagueSeason* ls = u.Season(0);
    if (ls == nullptr || ls->year != year) {
        return;
    }
    const data::LoadedPack& pack = u.Pack();
    if (!ls->seeds.empty() && (lastRegular > Date()) && told.insert("regular").second) {
        const TeamId first = ls->seeds.front();
        NewsItem& n = Post(lastRegular, NewsKind::Team, 3, {first}, pack.GetTeam(first).shortName + ", 정규시즌 1위 확정");
        std::vector<std::string> rest;
        for (std::size_t i = 1; i < ls->seeds.size() && i < 5; ++i) {
            rest.push_back(std::to_string(i + 1) + "위 " + pack.GetTeam(ls->seeds[i]).shortName);
            n.teams.push_back(ls->seeds[i]);
        }
        n.body = "포스트시즌: " + Join(rest) + ".";
    }
    const domain::PostseasonFormat& format = u.PostseasonFor(*ls);
    for (std::size_t i = 0; i < ls->series.size() && i < format.rounds.size(); ++i) {
        const league::SeriesState& s = ls->series[i];
        const domain::PostseasonRound& round = format.rounds[i];
        const auto last = lastOfRound.find(round.id);
        if (!s.done || !s.winner.IsValid() || last == lastOfRound.end() || !told.insert("series:" + round.id).second) {
            continue;
        }
        const bool final = i + 1 == format.rounds.size();
        const TeamId loser = s.winner == s.higher ? s.lower : s.higher;
        const int high = s.winsHigher - round.higherStartWins; // 안고 시작한 1승은 뺀다
        const int won = s.winner == s.higher ? high : s.winsLower;
        const int lost = s.winner == s.higher ? s.winsLower : high;
        NewsItem& n = Post(last->second.first, NewsKind::Team, final ? 3 : 2, {s.winner, loser},
                           pack.GetTeam(s.winner).shortName + ", " + round.nameKo + (final ? " 우승" : " 승리"));
        n.body = Josa(pack.GetTeam(loser).shortName, "을", "를") + " " + std::to_string(won) + "승 " + std::to_string(lost) + "패로 꺾었습니다.";
        n.game = last->second.second;
    }
}

// ---------------------------------------------------------------- 거래

void NewsDesk::AddDeals(const Universe& u, const std::vector<Transaction>& txns, std::size_t from)
{
    const data::LoadedPack& pack = u.Pack();
    auto club = [&](TeamId t) { return t.IsValid() ? pack.GetTeam(t).shortName : std::string("무소속"); };
    auto name = [&](PlayerId id) { return id.IsValid() ? pack.players[id.value].nameKo : std::string(); };
    auto one = [&](const Transaction& t, NewsKind kind, int weight, std::string title, std::string body = {}) {
        std::vector<TeamId> who;
        for (const TeamId x : {t.team, t.team2}) {
            if (x.IsValid()) {
                who.push_back(x);
            }
        }
        NewsItem& n = Post(t.date, kind, weight, std::move(who), std::move(title));
        n.player = t.player;
        n.body = std::move(body);
    };
    // 같은 날 같은 구단의 같은 일은 한 줄로 묶는다
    std::map<std::tuple<std::int64_t, int, std::uint32_t>, std::vector<const Transaction*>> groups;
    std::map<int, std::vector<const Transaction*>> trades;
    const Date epoch = Date::FromYmd(2000, 1, 1);
    for (std::size_t i = from; i < txns.size(); ++i) {
        const Transaction& t = txns[i];
        const int star = t.player.IsValid() && Known(t.player) ? 2 : 1;
        switch (t.type) {
        case TxnType::Trade:
            trades[t.value].push_back(&t);
            break;
        case TxnType::Draft:
        case TxnType::Release:
        case TxnType::Enlist:
        case TxnType::Discharge:
        case TxnType::SecondDraft:
        case TxnType::FaFile:
            if (t.team.IsValid()) {
                groups[{static_cast<std::int64_t>(t.date - epoch), static_cast<int>(t.type), t.team.value}].push_back(&t);
            }
            break;
        case TxnType::FaSign:
            one(t, NewsKind::Deal, star, "FA " + name(t.player) + ", " + club(t.team) + (t.team == t.team2 ? " 잔류" : "행"),
                t.note + (t.team2.IsValid() && t.team != t.team2 ? ". 원소속 " + club(t.team2) : "") + ".");
            break;
        case TxnType::FaCompensation:
            one(t, NewsKind::Deal, star, name(t.player) + ", FA 보상 선수로 " + club(t.team) + "행", t.note + ".");
            break;
        case TxnType::ContractExtend:
            one(t, NewsKind::Deal, 2, club(t.team) + ", " + Josa(name(t.player), "과", "와") + " 다년 계약", "총액 " + MoneyKo(t.value) + ".");
            break;
        case TxnType::Sign:
            one(t, NewsKind::Deal, star, club(t.team) + ", " + name(t.player) + " 영입", t.note.empty() || t.note.find("사용자 명령") != std::string::npos ? "" : t.note + ".");
            break;
        case TxnType::Posting:
            one(t, NewsKind::Deal, 2, club(t.team2) + " " + name(t.player) + (t.value == 1 ? ", 메이저리그 진출" : ", 일본 프로야구 진출"));
            break;
        case TxnType::OverseasReturn:
            one(t, NewsKind::Deal, 2, name(t.player) + ", KBO 리그 복귀", t.team.IsValid() ? club(t.team) + " 소속으로 뜁니다." : "FA 시장에 나왔습니다.");
            break;
        case TxnType::Retire: {
            const CareerLine c = Career(t.player);
            std::string body;
            if (c.bat.pa > 0) {
                body = "통산 " + std::to_string(c.bat.g) + "경기 " + std::to_string(c.bat.h) + "안타 " + std::to_string(c.bat.hr) + "홈런 " + std::to_string(c.bat.rbi) + "타점.";
            } else if (c.pit.g > 0) {
                body = "통산 " + std::to_string(c.pit.g) + "경기 " + std::to_string(c.pit.w) + "승 " + std::to_string(c.pit.sv) + "세이브 " + std::to_string(c.pit.hld) + "홀드.";
            }
            if (star == 2 || t.team.IsValid()) {
                one(t, NewsKind::Deal, star, (t.team.IsValid() ? club(t.team) + " " : "") + name(t.player) + ", " + std::to_string(t.value) + "세로 은퇴", body);
            }
            break;
        }
        case TxnType::RetireNumber:
            one(t, NewsKind::Deal, 3, club(t.team) + ", " + name(t.player) + "의 " + domain::UniformText(t.value) + "번 영구결번");
            break;
        case TxnType::HallOfFame:
            one(t, NewsKind::Award, 3, name(t.player) + ", 명예의 전당 헌액");
            break;
        case TxnType::RoleChange:
            one(t, NewsKind::Deal, 1, name(t.player) + (t.value == static_cast<int>(domain::RegisteredRole::Pitcher) ? ", 투수로 전향" : ", 타자로 전향"));
            break;
        case TxnType::StaffHire:
            if (t.note.rfind(std::string(StaffRoleKo(StaffRole::Manager)), 0) == 0) {
                std::string who;
                for (const Staff& s : u.State().staff) {
                    who = s.id == static_cast<std::uint32_t>(t.value) ? s.name : who;
                }
                one(t, NewsKind::Deal, 2, club(t.team) + ", 새 감독에 " + who);
            }
            break;
        default:
            break;
        }
    }
    for (const auto& [number, list] : trades) {
        std::map<std::uint32_t, std::vector<std::string>> got;
        std::map<std::uint32_t, std::string> face; // 제목에 쓸 이름: 많이 뛴 선수 먼저
        for (const Transaction* t : list) {
            got[t->team.value].push_back(name(t->player));
            got[t->team2.value];
            if (Known(t->player)) {
                face.emplace(t->team.value, name(t->player));
            }
        }
        std::vector<std::string> names;
        std::vector<std::string> lines;
        std::vector<TeamId> who;
        for (const auto& [team, gain] : got) {
            who.push_back(TeamId(team));
            if (!gain.empty()) {
                const auto known = face.find(team);
                names.push_back((known != face.end() ? known->second : gain.front()) +
                                (gain.size() > 1 ? " 외 " + std::to_string(gain.size() - 1) + "명" : "") + " " + club(TeamId(team)) + "행");
            }
            lines.push_back(club(TeamId(team)) + " ← " + (gain.empty() ? "지명권이나 현금" : Join(gain)));
        }
        NewsItem& n = Post(list.front()->date, NewsKind::Deal, 2, who, "트레이드: " + Join(names));
        n.body = Join(lines, " / ");
        n.player = list.front()->player;
    }
    for (const auto& [key, list] : groups) {
        const Transaction& t = *list.front();
        std::vector<std::string> names;
        bool star = false;
        for (const Transaction* x : list) {
            names.push_back(name(x->player));
            star = star || Known(x->player);
            if (t.type == TxnType::Draft && x->value == 1) {
                NewsItem& n = Post(x->date, NewsKind::Deal, 3, {x->team}, "전체 1순위 " + name(x->player) + ", " + club(x->team) + " 유니폼");
                n.player = x->player;
            }
        }
        const std::string many = std::to_string(list.size()) + "명";
        const bool single = list.size() == 1;
        std::string title;
        NewsKind kind = NewsKind::Deal;
        switch (t.type) {
        case TxnType::Draft: title = club(t.team) + ", 신인 드래프트에서 " + many + " 지명"; break;
        case TxnType::Release: title = club(t.team) + ", " + (single ? names.front() : many) + " 방출"; break;
        case TxnType::SecondDraft: title = club(t.team) + ", 2차 드래프트로 " + (single ? names.front() : many) + " 영입"; break;
        case TxnType::FaFile: title = club(t.team) + " " + (single ? names.front() : many) + ", FA 시장으로"; break;
        case TxnType::Enlist: title = club(t.team) + " " + (single ? names.front() : many) + ", 입대"; kind = NewsKind::Health; break;
        default: title = club(t.team) + " " + (single ? names.front() : many) + ", 전역"; kind = NewsKind::Health; break;
        }
        NewsItem& n = Post(t.date, kind, star && t.type != TxnType::Draft ? 2 : 1, {t.team}, std::move(title));
        n.body = single ? "" : Join(names);
        n.player = single ? t.player : PlayerId();
    }
}

// ---------------------------------------------------------------- 부상, 시상

void NewsDesk::AddInjuries(const Universe& u)
{
    const UniverseState& st = u.State();
    const data::LoadedPack& pack = u.Pack();
    if (injuries > st.injuryLog.size()) {
        injuries = 0; // 지난해 것이 빠졌다
        while (injuries < st.injuryLog.size() && st.injuryLog[injuries].start.Year() < year) {
            ++injuries;
        }
    }
    for (; injuries < st.injuryLog.size(); ++injuries) {
        const InjuryRecord& r = st.injuryLog[injuries];
        const int days = DaysBetween(r.start, r.until);
        if (r.start.Year() != year || !r.team.IsValid() || days < 14) {
            continue;
        }
        // 2군 선수까지 다 알리면 묻힌다: 1군에서 뛰어 본 선수와 외국인 선수만
        const auto past = base.find(r.player.value);
        const bool seen = past != base.end() && (past->second.bat.pa >= 300 || past->second.pit.g >= 40 || past->second.pit.outs >= 150);
        if (!seen && pack.players[r.player.value].origin == domain::Origin::Domestic) {
            continue;
        }
        const TeamId org = pack.GetTeam(r.team).parent.IsValid() ? pack.GetTeam(r.team).parent : r.team;
        NewsItem& n = Post(r.start, NewsKind::Health, days >= 60 ? 2 : 1, {org}, pack.GetTeam(org).shortName + " " + pack.players[r.player.value].nameKo + ", 부상으로 " + (days >= 60 ? "장기 결장" : "이탈"));
        const std::string what = r.def >= 0 && r.def < static_cast<int>(pack.injuries.size()) ? pack.injuries[static_cast<std::size_t>(r.def)].nameKo : "부상";
        n.body = what + ". 돌아오기까지 " + (days >= 60 ? "약 " + std::to_string((days + 15) / 30) + "개월" : "약 " + std::to_string((days + 3) / 7) + "주") + ".";
        n.player = r.player;
    }
}

void NewsDesk::AddAwards(const Universe& u)
{
    const UniverseState& st = u.State();
    const data::LoadedPack& pack = u.Pack();
    auto who = [&](const AwardRecord& a) { return (a.team.IsValid() ? pack.GetTeam(a.team).shortName + " " : "") + pack.players[a.player.value].nameKo; };
    std::vector<std::string> titles;
    std::vector<std::string> gloves;
    std::vector<TeamId> titleTeams;
    std::vector<TeamId> gloveTeams;
    const int mmdd = static_cast<int>(u.LeagueSettings().p.allStarMmdd);
    const Date star = Date::FromYmd(year, mmdd / 100, mmdd % 100);
    const Date end = (lastGame > Date()) ? lastGame : star;
    for (; awards < st.awards.size(); ++awards) {
        const AwardRecord& a = st.awards[awards];
        if (a.year != year || a.league != 0 || !a.player.IsValid()) {
            continue;
        }
        std::vector<TeamId> team;
        if (a.team.IsValid()) {
            team.push_back(a.team);
        }
        switch (a.type) {
        case AwardType::Title:
            titles.push_back(std::string(TitleKo(a.key)) + " " + who(a));
            titleTeams.insert(titleTeams.end(), team.begin(), team.end());
            break;
        case AwardType::GoldenGlove:
            gloves.push_back(who(a));
            gloveTeams.insert(gloveTeams.end(), team.begin(), team.end());
            break;
        case AwardType::Defense:
            break;
        default: {
            const bool summer = a.type == AwardType::AllStarMvp || a.type == AwardType::HrDerby;
            NewsItem& n = Post(summer ? star : end, NewsKind::Award, a.type == AwardType::Mvp ? 3 : 2, team, who(a) + ", " + std::string(AwardTypeKo(a.type)));
            n.player = a.player;
            break;
        }
        }
    }
    if (!titles.empty()) {
        Post(end, NewsKind::Award, 2, titleTeams, std::to_string(year) + " 개인 타이틀").body = Join(titles) + ".";
    }
    for (; cups < st.tournaments.size(); ++cups) {
        const TournamentResult& r = st.tournaments[cups];
        for (const TournamentDef& d : u.LeagueSettings().tournaments) {
            if (r.year != year || d.id != r.id) {
                continue;
            }
            const char* medals[] = {"메달 없이 마감", "금메달", "은메달", "동메달"};
            const int kind = std::clamp(r.medal, 0, 3);
            std::vector<std::string> mine;
            for (const PlayerId id : r.roster) {
                mine.push_back(pack.players[id.value].nameKo);
            }
            NewsItem& n = Post(Date::FromMmdd(year, d.startMmdd), NewsKind::Award, kind == 1 ? 3 : 2, {},
                               "대표팀, " + d.nameKo + " " + medals[kind]);
            n.body = std::to_string(r.wins) + "승 " + std::to_string(r.losses) + "패. 대표: " + Join(mine) + ".";
        }
    }
    if (!gloves.empty()) {
        Post(end, NewsKind::Award, 2, gloveTeams, std::to_string(year) + " 골든글러브").body = Join(gloves) + ".";
    }
}

} // namespace kbu::universe
