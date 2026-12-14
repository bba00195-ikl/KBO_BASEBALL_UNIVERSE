#include "kbu/persist/save.hpp"

#include "kbu/base/assert.hpp"
#include "kbu/match/event_io.hpp"
#include "kbu/persist/bytes.hpp"
#include "kbu/persist/event_codec.hpp"
#include "kbu/random/rng.hpp"

#include <sqlite3.h>

#include <algorithm>
#include <fstream>
#include <set>
#include <sstream>

namespace kbu::persist {

using calendar::Date;
using namespace kbu::universe;

// ---------- 직렬화 (구조체별 필드) ----------

namespace {

template <class A> void IoDate(A& a, Date& d)
{
    int v = d.Days();
    a(v);
    if constexpr (A::kReading) {
        d = Date(v);
    }
}

template <class A, class T, std::size_t N> void IoArr(A& a, std::array<T, N>& arr)
{
    for (auto& v : arr) {
        a(v);
    }
}

template <class A> void Io(A& a, match::PitcherUsage& u)
{
    a(u.pitcher), a(u.team), a(u.pitches), a(u.starter);
}

template <class A> void Io(A& a, league::ScheduledGame& g)
{
    a(g.id), a(g.league);
    IoDate(a, g.date);
    IoDate(a, g.originalDate);
    a(g.away), a(g.home), a(g.type), a(g.status), a(g.doubleheader);
    a.Str(g.roundId);
    a(g.seriesGame);
}

template <class A> void Io(A& a, league::SeriesState& s)
{
    a(s.higher), a(s.lower), a(s.higherSeed), a(s.lowerSeed), a(s.winsHigher), a(s.winsLower), a(s.gamesPlayed);
    a(s.ties), a(s.ready), a(s.done), a(s.winner);
}

template <class A> void Io(A& a, league::TiebreakResult& t)
{
    a(t.winner), a(t.loser);
}

template <class A> void Io(A& a, league::StandingRow& r)
{
    a(r.team), a(r.wins), a(r.losses), a(r.ties), a(r.runsFor), a(r.runsAgainst);
    a(r.homeW), a(r.homeL), a(r.homeT), a(r.awayW), a(r.awayL), a(r.awayT), a(r.last10W), a(r.last10L), a(r.last10T);
    a.Str(r.streak);
    a.Bits(r.pct);
    a.Bits(r.gamesBehind);
    a(r.displayRank), a(r.magicNumber), a(r.tragicNumber);
}

template <class A> void Io(A& a, LeagueSeason& s)
{
    a(s.league), a(s.year);
    a.Str(s.rulesetId);
    a.Str(s.postseasonRulesetId);
    IoVector(a, s.schedule, [](A& ar, league::ScheduledGame& g) { Io(ar, g); });
    IoDate(a, s.regularEnd);
    IoVector(a, s.tiebreaks, [](A& ar, league::TiebreakResult& t) { Io(ar, t); });
    IoVector(a, s.seeds, [](A& ar, TeamId& t) { ar(t); });
    IoVector(a, s.series, [](A& ar, league::SeriesState& x) { Io(ar, x); });
    a(s.champion), a(s.rainouts), a(s.doubleheaders);
}

template <class A> void Io(A& a, stats::BattingStats& b)
{
    a(b.g), a(b.gs), a(b.pa), a(b.ab), a(b.r), a(b.h), a(b.d2), a(b.d3), a(b.hr), a(b.rbi), a(b.bb), a(b.ibb);
    a(b.hbp), a(b.so), a(b.sf), a(b.sh), a(b.ci), a(b.gidp), a(b.roe), a(b.fc), a(b.sb), a(b.cs), a(b.gwrbi);
}

template <class A> void Io(A& a, stats::PitchingStats& p)
{
    a(p.g), a(p.gs), a(p.w), a(p.l), a(p.sv), a(p.hld), a(p.bs), a(p.cg), a(p.sho), a(p.outs), a(p.bf);
    a(p.pitches), a(p.strikes), a(p.h), a(p.r), a(p.er), a(p.bb), a(p.ibb), a(p.hbp), a(p.so), a(p.hr), a(p.wp);
    a(p.bk);
}

template <class A> void Io(A& a, stats::FieldingStats& f)
{
    IoArr(a, f.games);
    IoArr(a, f.outs);
    a(f.po), a(f.a), a(f.e);
    IoArr(a, f.chances);
    for (double& v : f.oaa) {
        a.Bits(v);
    }
}

template <class A> void Io(A& a, stats::SplitLine& s)
{
    a(s.pa), a(s.ab), a(s.h), a(s.d2), a(s.d3), a(s.hr), a(s.bb), a(s.hbp), a(s.so), a(s.sf), a(s.rbi);
}

template <class A> void Io(A& a, stats::PlayerLine& l)
{
    a(l.player), a(l.team);
    Io(a, l.bat);
    Io(a, l.pit);
    Io(a, l.fld);
    for (auto& s : l.batSplits) {
        Io(a, s);
    }
    for (auto& s : l.pitSplits) {
        Io(a, s);
    }
    IoArr(a, l.paByResult);
    IoArr(a, l.advOpp);
    IoArr(a, l.advBases);
    IoArr(a, l.advOuts);
}

template <class A> void Io(A& a, stats::LeagueAccum& L)
{
    for (double& v : L.reRuns) {
        a.Bits(v);
    }
    IoArr(a, L.reCount);
    for (auto& row : L.preState) {
        IoArr(a, row);
    }
    for (auto& row : L.postState) {
        IoArr(a, row);
    }
    IoArr(a, L.runsOnPlay);
    IoArr(a, L.count);
    IoArr(a, L.advOpp);
    IoArr(a, L.advBases);
    IoArr(a, L.advOuts);
    a(L.games), a(L.runs), a(L.outs);
}

template <class A> void Io(A& a, stats::SeasonStatBook& book)
{
    auto& lines = book.MutableLines();
    std::vector<stats::PlayerLine> v;
    if constexpr (!A::kReading) {
        for (auto& [k, l] : lines) {
            v.push_back(l);
        }
    }
    IoVector(a, v, [](A& ar, stats::PlayerLine& l) { Io(ar, l); });
    if constexpr (A::kReading) {
        lines.clear();
        for (auto& l : v) {
            lines[{l.player.value, l.team.value}] = l;
        }
    }
    Io(a, book.MutableLeague());
    auto& teams = book.MutableTeams();
    std::vector<stats::TeamAccum> t;
    if constexpr (!A::kReading) {
        for (auto& [k, x] : teams) {
            t.push_back(x);
        }
    }
    IoVector(a, t, [](A& ar, stats::TeamAccum& x) {
        ar(x.team), ar(x.home.g), ar(x.home.runsFor), ar(x.home.runsAgainst);
        ar(x.away.g), ar(x.away.runsFor), ar(x.away.runsAgainst);
    });
    if constexpr (A::kReading) {
        teams.clear();
        for (auto& x : t) {
            teams[x.team.value] = x;
        }
    }
}

template <class A> void Io(A& a, SeasonArchive& s)
{
    a(s.year), a(s.league);
    IoVector(a, s.standings, [](A& ar, league::StandingRow& r) { Io(ar, r); });
    IoVector(a, s.series, [](A& ar, league::SeriesState& x) { Io(ar, x); });
    a(s.champion);
    Io(a, s.regular);
    Io(a, s.postseason);
    a(s.hash);
}

// 유니버스 핵심 상태 (시즌·경기·보관 기록 제외)
template <class A> void IoCore(A& a, UniverseState& s)
{
    a(s.seed);
    IoDate(a, s.date);
    a(s.phase), a(s.year), a(s.nextGameId), a(s.hash), a(s.seasonHash);
    std::vector<std::pair<std::uint32_t, std::vector<PitcherOuting>>> log;
    if constexpr (!A::kReading) {
        for (auto& [k, v] : s.pitcherLog) {
            log.emplace_back(k, v);
        }
    }
    IoVector(a, log, [](A& ar, std::pair<std::uint32_t, std::vector<PitcherOuting>>& e) {
        ar(e.first);
        IoVector(ar, e.second, [](A& r2, PitcherOuting& o) {
            IoDate(r2, o.date);
            r2(o.pitches);
        });
    });
    std::vector<std::pair<std::uint32_t, int>> tg;
    if constexpr (!A::kReading) {
        for (auto& [k, v] : s.teamGamesThisSeason) {
            tg.emplace_back(k, v);
        }
    }
    IoVector(a, tg, [](A& ar, std::pair<std::uint32_t, int>& e) { ar(e.first), ar(e.second); });
    std::vector<std::pair<int, std::vector<TeamId>>> prev;
    if constexpr (!A::kReading) {
        for (auto& [k, v] : s.prevSeasonOrder) {
            prev.emplace_back(k, v);
        }
    }
    IoVector(a, prev, [](A& ar, std::pair<int, std::vector<TeamId>>& e) {
        ar(e.first);
        IoVector(ar, e.second, [](A& r2, TeamId& t) { r2(t); });
    });
    if constexpr (A::kReading) {
        s.pitcherLog.clear();
        for (auto& [k, v] : log) {
            s.pitcherLog[k] = v;
        }
        s.teamGamesThisSeason.clear();
        for (auto& [k, v] : tg) {
            s.teamGamesThisSeason[k] = v;
        }
        s.prevSeasonOrder.clear();
        for (auto& [k, v] : prev) {
            s.prevSeasonOrder[k] = v;
        }
    }
}

template <class T> std::string ToBlob(T& value)
{
    ByteWriter w;
    Io(w, value);
    return Compress(w.buf);
}

template <class T> Status FromBlob(const std::string& blob, T& value, const char* what)
{
    auto raw = Decompress(blob);
    if (!raw) {
        return MakeError(ErrorCode::ParseError, std::string(what) + ": " + raw.GetError().message);
    }
    ByteReader r(raw.Value());
    Io(r, value);
    if (!r.Ok() || !r.AtEnd()) {
        return MakeError(ErrorCode::ParseError, std::string(what) + ": 데이터 손상");
    }
    return Status::Success();
}

// ---------- SQLite 도우미 ----------

class Stmt
{
public:
    Stmt(sqlite3* db, const char* sql)
    {
        rc = sqlite3_prepare_v2(db, sql, -1, &st, nullptr);
        if (rc != SQLITE_OK) {
            error = sqlite3_errmsg(db);
        }
    }
    ~Stmt() { sqlite3_finalize(st); }
    bool Ok() const { return rc == SQLITE_OK; }
    void Int(int i, std::int64_t v) { sqlite3_bind_int64(st, i, v); }
    void Real(int i, double v) { sqlite3_bind_double(st, i, v); }
    void Text(int i, const std::string& s) { sqlite3_bind_text(st, i, s.data(), static_cast<int>(s.size()), SQLITE_TRANSIENT); }
    void Blob(int i, const std::string& s)
    {
        sqlite3_bind_blob(st, i, s.data(), static_cast<int>(s.size()), SQLITE_TRANSIENT);
    }
    void Null(int i) { sqlite3_bind_null(st, i); }
    int Step() { return sqlite3_step(st); }
    void Reset()
    {
        sqlite3_reset(st);
        sqlite3_clear_bindings(st);
    }
    std::int64_t ColInt(int c) { return sqlite3_column_int64(st, c); }
    double ColReal(int c) { return sqlite3_column_double(st, c); }
    std::string ColText(int c)
    {
        const auto* p = reinterpret_cast<const char*>(sqlite3_column_text(st, c));
        return p ? std::string(p, static_cast<std::size_t>(sqlite3_column_bytes(st, c))) : std::string();
    }
    std::string ColBlob(int c)
    {
        const auto* p = static_cast<const char*>(sqlite3_column_blob(st, c));
        return p ? std::string(p, static_cast<std::size_t>(sqlite3_column_bytes(st, c))) : std::string();
    }
    std::string error;

private:
    sqlite3_stmt* st = nullptr;
    int rc = SQLITE_OK;
};

Error DbError(sqlite3* db, const std::string& what)
{
    return MakeError(ErrorCode::IoError, what + ": " + sqlite3_errmsg(db));
}

const char* kSchemaV1 = R"SQL(
CREATE TABLE schema_version(version INTEGER NOT NULL);
CREATE TABLE meta(key TEXT PRIMARY KEY, value TEXT NOT NULL);
CREATE TABLE universe(id INTEGER PRIMARY KEY CHECK (id = 1), state BLOB NOT NULL);
CREATE TABLE team(id INTEGER PRIMARY KEY, source_id TEXT NOT NULL UNIQUE, name TEXT NOT NULL);
CREATE TABLE player(id INTEGER PRIMARY KEY, source_id TEXT NOT NULL UNIQUE, name TEXT NOT NULL,
                    team_id INTEGER REFERENCES team(id));
CREATE TABLE season(year INTEGER NOT NULL, league INTEGER NOT NULL, state BLOB NOT NULL, PRIMARY KEY (year, league));
CREATE TABLE game(id INTEGER PRIMARY KEY, year INTEGER NOT NULL, league INTEGER NOT NULL, date TEXT NOT NULL,
                  type INTEGER NOT NULL, round TEXT NOT NULL, series_game INTEGER NOT NULL, doubleheader INTEGER NOT NULL,
                  away_id INTEGER NOT NULL REFERENCES team(id), home_id INTEGER NOT NULL REFERENCES team(id),
                  away_runs INTEGER NOT NULL, home_runs INTEGER NOT NULL, tie INTEGER NOT NULL, innings INTEGER NOT NULL,
                  pitches INTEGER NOT NULL, duration REAL NOT NULL, usage BLOB NOT NULL, event_hash INTEGER NOT NULL,
                  events BLOB NOT NULL);
CREATE INDEX game_by_date ON game(year, date);
CREATE TABLE season_archive(year INTEGER NOT NULL, league INTEGER NOT NULL, champion_id INTEGER REFERENCES team(id),
                            data BLOB NOT NULL, PRIMARY KEY (year, league));
CREATE TABLE txn(id INTEGER PRIMARY KEY, date TEXT NOT NULL, type TEXT NOT NULL, content TEXT NOT NULL);
INSERT INTO schema_version(version) VALUES (1);
)SQL";

std::string EncodeUsage(const std::vector<match::PitcherUsage>& usage)
{
    ByteWriter w;
    auto v = usage;
    IoVector(w, v, [](ByteWriter& a, match::PitcherUsage& u) { Io(a, u); });
    return std::move(w.buf);
}

Result<std::vector<match::PitcherUsage>> DecodeUsage(const std::string& s)
{
    ByteReader r(s);
    std::vector<match::PitcherUsage> v;
    IoVector(r, v, [](ByteReader& a, match::PitcherUsage& u) { Io(a, u); });
    if (!r.Ok() || !r.AtEnd()) {
        return MakeError(ErrorCode::ParseError, "투수 사용 기록 손상");
    }
    return v;
}

Result<GameRecord> ReadGameRow(Stmt& q)
{
    GameRecord g;
    g.id = GameId(static_cast<std::uint32_t>(q.ColInt(0)));
    g.year = static_cast<int>(q.ColInt(1));
    g.league = static_cast<int>(q.ColInt(2));
    const auto d = Date::Parse(q.ColText(3));
    if (!d) {
        return MakeError(ErrorCode::ParseError, "경기 날짜 손상");
    }
    g.date = *d;
    g.type = static_cast<league::GameType>(q.ColInt(4));
    g.roundId = q.ColText(5);
    g.seriesGame = static_cast<int>(q.ColInt(6));
    g.doubleheader = static_cast<int>(q.ColInt(7));
    g.away = TeamId(static_cast<std::uint32_t>(q.ColInt(8)));
    g.home = TeamId(static_cast<std::uint32_t>(q.ColInt(9)));
    g.awayRuns = static_cast<int>(q.ColInt(10));
    g.homeRuns = static_cast<int>(q.ColInt(11));
    g.tie = q.ColInt(12) != 0;
    g.innings = static_cast<int>(q.ColInt(13));
    g.totalPitches = static_cast<int>(q.ColInt(14));
    g.durationMin = q.ColReal(15);
    auto usage = DecodeUsage(q.ColBlob(16));
    if (!usage) {
        return usage.GetError();
    }
    g.usage = std::move(usage).Value();
    g.eventHash = static_cast<std::uint64_t>(q.ColInt(17));
    g.eventBlob = q.ColBlob(18);
    return g;
}

constexpr const char* kGameColumns = "id, year, league, date, type, round, series_game, doubleheader, away_id, home_id, "
                                     "away_runs, home_runs, tie, innings, pitches, duration, usage, event_hash, events";

} // namespace

// ---------- Database ----------

Result<std::unique_ptr<Database>> Database::Open(const std::filesystem::path& file, bool create)
{
    std::unique_ptr<Database> d(new Database());
    const int flags = SQLITE_OPEN_READWRITE | (create ? SQLITE_OPEN_CREATE : 0);
    const std::string path = file.u8string().empty() ? std::string() : std::string(
        reinterpret_cast<const char*>(file.u8string().c_str()));
    if (sqlite3_open_v2(path.c_str(), &d->db, flags, nullptr) != SQLITE_OK) {
        const std::string msg = d->db ? sqlite3_errmsg(d->db) : "열 수 없음";
        return MakeError(ErrorCode::IoError, "저장 파일 열기 실패 (" + path + "): " + msg);
    }
    if (auto st = d->Exec("PRAGMA foreign_keys = ON;"); !st) {
        return st.GetError();
    }
    return d;
}

Database::~Database()
{
    sqlite3_close(db);
}

Status Database::Exec(const std::string& sql)
{
    char* err = nullptr;
    if (sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &err) != SQLITE_OK) {
        std::string msg = err ? err : "?";
        sqlite3_free(err);
        return MakeError(ErrorCode::IoError, "SQL 실행 실패: " + msg);
    }
    return Status::Success();
}

Result<int> Database::SchemaVersion()
{
    Stmt q(db, "SELECT version FROM schema_version");
    if (!q.Ok()) {
        return MakeError(ErrorCode::ValidationError, "저장 파일이 아님 (schema_version 없음)");
    }
    if (q.Step() != SQLITE_ROW) {
        return MakeError(ErrorCode::ValidationError, "schema_version 비어 있음");
    }
    return static_cast<int>(q.ColInt(0));
}

const std::vector<Migration>& Migrations()
{
    static const std::vector<Migration> list = {};
    return list;
}

Status RunMigrations(Database& db, int targetVersion, const std::vector<Migration>& migrations)
{
    auto v = db.SchemaVersion();
    if (!v) {
        return v.GetError();
    }
    int version = v.Value();
    if (version > targetVersion) {
        return MakeError(ErrorCode::ValidationError, "저장 파일 스키마(" + std::to_string(version) +
                                                         ")가 프로그램(" + std::to_string(targetVersion) + ")보다 새 버전");
    }
    if (version == targetVersion) {
        return Status::Success();
    }
    if (auto st = db.Exec("BEGIN IMMEDIATE;"); !st) {
        return st;
    }
    while (version < targetVersion) {
        const Migration* m = nullptr;
        for (const Migration& x : migrations) {
            m = x.fromVersion == version ? &x : m;
        }
        if (m == nullptr || m->apply == nullptr) {
            (void)db.Exec("ROLLBACK;");
            return MakeError(ErrorCode::NotFound, "마이그레이션 없음: 버전 " + std::to_string(version));
        }
        if (auto st = m->apply(db); !st) {
            (void)db.Exec("ROLLBACK;");
            return MakeError(ErrorCode::Internal, "마이그레이션 " + std::to_string(version) + " 실패: " +
                                                      st.GetError().message);
        }
        ++version;
        if (auto st = db.Exec("UPDATE schema_version SET version = " + std::to_string(version) + ";"); !st) {
            (void)db.Exec("ROLLBACK;");
            return st;
        }
    }
    return db.Exec("COMMIT;");
}

std::uint64_t PackContentHash(const std::filesystem::path& packDir)
{
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(packDir, ec)) {
        if (e.is_regular_file() && e.path().extension() == ".json") {
            files.push_back(e.path());
        }
    }
    std::sort(files.begin(), files.end());
    std::uint64_t h = 0;
    for (const auto& f : files) {
        std::ifstream in(f, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        const std::string name = f.filename().string();
        h = random::Mix64(h ^ random::Fnv1a64(name));
        h = random::Mix64(h ^ random::Fnv1a64(ss.str()));
    }
    return h;
}

// ---------- 저장 ----------

static void RotateBackups(const std::filesystem::path& file, int n)
{
    std::error_code ec;
    if (n <= 0 || !std::filesystem::exists(file, ec)) {
        return;
    }
    auto bak = [&](int i) {
        std::filesystem::path p = file;
        p += ".bak" + std::to_string(i);
        return p;
    };
    std::filesystem::remove(bak(n), ec);
    for (int i = n - 1; i >= 1; --i) {
        if (std::filesystem::exists(bak(i), ec)) {
            std::filesystem::rename(bak(i), bak(i + 1), ec);
        }
    }
    std::filesystem::copy_file(file, bak(1), std::filesystem::copy_options::overwrite_existing, ec);
}

Status SaveUniverse(Universe& u, const std::filesystem::path& file, const SaveOptions& opt)
{
    const bool exists = std::filesystem::exists(file);
    if (exists) {
        RotateBackups(file, opt.backups);
    }
    auto dbr = Database::Open(file, true);
    if (!dbr) {
        return dbr.GetError();
    }
    Database& db = *dbr.Value();
    sqlite3* h = db.Handle();
    if (!exists) {
        if (auto st = db.Exec(kSchemaV1); !st) {
            return st;
        }
    } else {
        auto v = db.SchemaVersion();
        if (!v) {
            return v.GetError();
        }
        if (v.Value() != kSchemaVersion) {
            return MakeError(ErrorCode::ValidationError, "저장 파일 스키마 버전 불일치 (불러온 뒤 저장하세요)");
        }
    }
    UniverseState& s = u.MutableState();
    const data::LoadedPack& pack = u.Pack();
    if (auto st = db.Exec("BEGIN IMMEDIATE;"); !st) {
        return st;
    }
    auto fail = [&](const std::string& what) -> Status {
        Error e = DbError(h, what);
        (void)db.Exec("ROLLBACK;");
        return e;
    };
    // 메타
    {
        Stmt q(h, "INSERT OR REPLACE INTO meta(key, value) VALUES (?, ?)");
        const std::pair<std::string, std::string> kv[] = {
            {"pack_dir", std::filesystem::absolute(u.PackDir()).string()},
            {"pack_id", pack.manifest.packId},
            {"pack_version", pack.manifest.version},
            {"pack_hash", std::to_string(PackContentHash(u.PackDir()))},
            {"seed", std::to_string(s.seed)},
            {"date", s.date.ToString()},
            {"phase", std::string(PhaseName(s.phase))},
            {"year", std::to_string(s.year)},
        };
        for (const auto& [k, v] : kv) {
            q.Text(1, k);
            q.Text(2, v);
            if (q.Step() != SQLITE_DONE) {
                return fail("meta");
            }
            q.Reset();
        }
    }
    // 구단·선수 (식별 정보; 능력치 변화는 M2 에서 player_attr 로)
    {
        Stmt q(h, "INSERT OR REPLACE INTO team(id, source_id, name) VALUES (?, ?, ?)");
        for (const auto& t : pack.teams) {
            q.Int(1, t.id.value);
            q.Text(2, t.sourceId);
            q.Text(3, t.nameKo);
            if (q.Step() != SQLITE_DONE) {
                return fail("team");
            }
            q.Reset();
        }
        Stmt p(h, "INSERT OR REPLACE INTO player(id, source_id, name, team_id) VALUES (?, ?, ?, ?)");
        for (const auto& t : pack.teams) {
            for (PlayerId pid : t.roster) {
                const auto& pl = pack.GetPlayer(pid);
                p.Int(1, pid.value);
                p.Text(2, pl.sourceId);
                p.Text(3, pl.nameKo);
                p.Int(4, t.id.value);
                if (p.Step() != SQLITE_DONE) {
                    return fail("player");
                }
                p.Reset();
            }
        }
    }
    // 핵심 상태
    {
        Stmt q(h, "INSERT OR REPLACE INTO universe(id, state) VALUES (1, ?)");
        ByteWriter w;
        IoCore(w, s);
        q.Blob(1, Compress(w.buf));
        if (q.Step() != SQLITE_DONE) {
            return fail("universe");
        }
    }
    // 이번 시즌 상태
    {
        Stmt q(h, "INSERT OR REPLACE INTO season(year, league, state) VALUES (?, ?, ?)");
        for (LeagueSeason& ls : s.seasons) {
            q.Int(1, ls.year);
            q.Int(2, ls.league);
            q.Blob(3, ToBlob(ls));
            if (q.Step() != SQLITE_DONE) {
                return fail("season");
            }
            q.Reset();
        }
    }
    // 경기 (추가만)
    {
        // 경기 ID 는 편성 순서라 우천 재편성 경기는 작은 ID 로 나중에 치러진다 → 저장된 ID 집합과 대조
        std::set<std::uint32_t> saved;
        {
            int minYear = s.year;
            for (const GameRecord& g : s.games) {
                minYear = std::min(minYear, g.year);
            }
            Stmt ids(h, "SELECT id FROM game WHERE year >= ?");
            ids.Int(1, minYear);
            while (ids.Step() == SQLITE_ROW) {
                saved.insert(static_cast<std::uint32_t>(ids.ColInt(0)));
            }
        }
        Stmt q(h, (std::string("INSERT INTO game(") + kGameColumns +
                   ") VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)")
                      .c_str());
        for (const GameRecord& g : s.games) {
            if (saved.count(g.id.value) != 0) {
                continue;
            }
            q.Int(1, g.id.value);
            q.Int(2, g.year);
            q.Int(3, g.league);
            q.Text(4, g.date.ToString());
            q.Int(5, static_cast<int>(g.type));
            q.Text(6, g.roundId);
            q.Int(7, g.seriesGame);
            q.Int(8, g.doubleheader);
            q.Int(9, g.away.value);
            q.Int(10, g.home.value);
            q.Int(11, g.awayRuns);
            q.Int(12, g.homeRuns);
            q.Int(13, g.tie ? 1 : 0);
            q.Int(14, g.innings);
            q.Int(15, g.totalPitches);
            q.Real(16, g.durationMin);
            q.Blob(17, EncodeUsage(g.usage));
            q.Int(18, static_cast<std::int64_t>(g.eventHash));
            q.Blob(19, g.eventBlob);
            if (q.Step() != SQLITE_DONE) {
                return fail("game");
            }
            q.Reset();
        }
    }
    // 끝난 시즌 보관
    {
        std::set<std::pair<int, int>> have;
        {
            Stmt e(h, "SELECT year, league FROM season_archive");
            while (e.Step() == SQLITE_ROW) {
                have.insert({static_cast<int>(e.ColInt(0)), static_cast<int>(e.ColInt(1))});
            }
        }
        Stmt q(h, "INSERT INTO season_archive(year, league, champion_id, data) VALUES (?, ?, ?, ?)");
        for (SeasonArchive& a : s.archives) {
            if (have.count({a.year, a.league}) != 0) {
                continue; // 보관 기록은 바뀌지 않는다
            }
            q.Int(1, a.year);
            q.Int(2, a.league);
            if (a.champion.IsValid()) {
                q.Int(3, a.champion.value);
            } else {
                q.Null(3);
            }
            q.Blob(4, ToBlob(a));
            if (q.Step() != SQLITE_DONE) {
                return fail("season_archive");
            }
            q.Reset();
        }
    }
    if (auto st = db.Exec("COMMIT;"); !st) {
        (void)db.Exec("ROLLBACK;");
        return st;
    }
    // 저장된 지난 시즌 경기는 메모리에서 내린다
    s.games.erase(std::remove_if(s.games.begin(), s.games.end(), [&](const GameRecord& g) { return g.year < s.year; }),
                  s.games.end());
    return Status::Success();
}

// ---------- 불러오기 ----------

static Result<std::string> MetaValue(sqlite3* h, const char* key)
{
    Stmt q(h, "SELECT value FROM meta WHERE key = ?");
    q.Text(1, key);
    if (q.Step() != SQLITE_ROW) {
        return MakeError(ErrorCode::ValidationError, std::string("meta 누락: ") + key);
    }
    return q.ColText(0);
}

Result<std::unique_ptr<Universe>> LoadUniverse(const std::filesystem::path& file, const LoadOptions& opt)
{
    if (!std::filesystem::exists(file)) {
        return MakeError(ErrorCode::NotFound, "저장 파일 없음: " + file.string());
    }
    auto dbr = Database::Open(file, false);
    if (!dbr) {
        return dbr.GetError();
    }
    Database& db = *dbr.Value();
    sqlite3* h = db.Handle();
    if (auto st = RunMigrations(db, kSchemaVersion, Migrations()); !st) {
        return st.GetError();
    }
    auto packDirText = MetaValue(h, "pack_dir");
    auto packHashText = MetaValue(h, "pack_hash");
    if (!packDirText || !packHashText) {
        return MakeError(ErrorCode::ValidationError, "저장 파일 meta 손상");
    }
    const std::filesystem::path packDir = opt.packDir.empty() ? std::filesystem::path(packDirText.Value()) : opt.packDir;
    if (!opt.allowPackChange && std::to_string(PackContentHash(packDir)) != packHashText.Value()) {
        return MakeError(ErrorCode::ValidationError,
                         "데이터 팩 내용이 저장 당시와 다름 (" + packDir.string() + "). 결과 재현이 깨질 수 있음");
    }
    UniverseState s;
    {
        Stmt q(h, "SELECT state FROM universe WHERE id = 1");
        if (q.Step() != SQLITE_ROW) {
            return MakeError(ErrorCode::ValidationError, "universe 상태 없음");
        }
        auto raw = Decompress(q.ColBlob(0));
        if (!raw) {
            return raw.GetError();
        }
        ByteReader r(raw.Value());
        IoCore(r, s);
        if (!r.Ok() || !r.AtEnd()) {
            return MakeError(ErrorCode::ParseError, "universe 상태 손상");
        }
    }
    {
        Stmt q(h, "SELECT state FROM season WHERE year = ? ORDER BY league");
        q.Int(1, s.year);
        while (q.Step() == SQLITE_ROW) {
            LeagueSeason ls;
            if (auto st = FromBlob(q.ColBlob(0), ls, "season"); !st) {
                return st.GetError();
            }
            s.seasons.push_back(std::move(ls));
        }
    }
    {
        Stmt q(h, (std::string("SELECT ") + kGameColumns + " FROM game WHERE year = ? ORDER BY id").c_str());
        q.Int(1, s.year);
        while (q.Step() == SQLITE_ROW) {
            auto g = ReadGameRow(q);
            if (!g) {
                return g.GetError();
            }
            s.games.push_back(std::move(g).Value());
        }
    }
    {
        Stmt q(h, "SELECT data FROM season_archive ORDER BY year, league");
        while (q.Step() == SQLITE_ROW) {
            SeasonArchive a;
            if (auto st = FromBlob(q.ColBlob(0), a, "season_archive"); !st) {
                return st.GetError();
            }
            s.archives.push_back(std::move(a));
        }
    }
    return Universe::FromState(packDir, std::move(s));
}

Result<GameRecord> LoadGame(const std::filesystem::path& file, GameId id)
{
    auto dbr = Database::Open(file, false);
    if (!dbr) {
        return dbr.GetError();
    }
    Stmt q(dbr.Value()->Handle(), (std::string("SELECT ") + kGameColumns + " FROM game WHERE id = ?").c_str());
    q.Int(1, id.value);
    if (q.Step() != SQLITE_ROW) {
        return MakeError(ErrorCode::NotFound, "경기 없음: " + std::to_string(id.value));
    }
    return ReadGameRow(q);
}

std::vector<std::string> CheckDatabase(const std::filesystem::path& file, bool full)
{
    std::vector<std::string> out;
    auto dbr = Database::Open(file, false);
    if (!dbr) {
        out.push_back(dbr.GetError().message);
        return out;
    }
    sqlite3* h = dbr.Value()->Handle();
    {
        Stmt q(h, "PRAGMA integrity_check");
        while (q.Step() == SQLITE_ROW) {
            const std::string r = q.ColText(0);
            if (r != "ok") {
                out.push_back("SQLite integrity: " + r);
            }
        }
    }
    {
        Stmt q(h, "PRAGMA foreign_key_check");
        while (q.Step() == SQLITE_ROW) {
            out.push_back("외래 키 위반: " + q.ColText(0) + " rowid " + std::to_string(q.ColInt(1)));
        }
    }
    if (full) {
        Stmt q(h, (std::string("SELECT ") + kGameColumns + " FROM game ORDER BY id").c_str());
        while (q.Step() == SQLITE_ROW) {
            auto g = ReadGameRow(q);
            if (!g) {
                out.push_back(g.GetError().message);
                continue;
            }
            auto ev = UnpackEvents(g.Value().eventBlob);
            if (!ev) {
                out.push_back("경기 " + std::to_string(g.Value().id.value) + " 이벤트 손상: " + ev.GetError().message);
            } else if (match::EventHash(ev.Value()) != g.Value().eventHash) {
                out.push_back("경기 " + std::to_string(g.Value().id.value) + " 이벤트 해시 불일치");
            }
        }
    }
    return out;
}

} // namespace kbu::persist
