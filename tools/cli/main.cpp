// kbu — 4단계 명령줄 실행기 (12 문서 §8)
//   kbu verify  [--pack DIR] [--ruleset ID]
//   kbu game    [--seed N] [--away TEAM] [--home TEAM] [--jsonl FILE] [--log FILE] [--quiet]
//   kbu season  [--seed N] [--games-per-team N] [--threads N]
//   kbu batch   [--seed N] [--games N] [--threads N]
//   kbu hash    [--seed N] [--games N]
//   kbu bench   [--seed N] [--repeat N]
//   kbu calib   [--seed N] [--seasons N] [--targets FILE]   보정 목표 대비 리그 지표 표
//   kbu respond [--seed N] [--games N] [--out FILE]          능력치 반응성·극단값 (06 §9.2)
// 종료 코드: 0 정상, 1 사용법 오류, 2 데이터 오류, 3 시뮬레이션·정합성 오류
#include "kbu/base/version.hpp"
#include "kbu/data/pack.hpp"
#include "kbu/match/box_score.hpp"
#include "kbu/match/engine.hpp"
#include "kbu/match/event_io.hpp"
#include "kbu/random/rng.hpp"
#include "kbu/rules/ruleset.hpp"
#include "kbu/season/calibration.hpp"
#include "kbu/season/responsiveness.hpp"
#include "kbu/season/season_lite.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>

namespace kbu::cli {
bool RunUniverseCommand(const std::string& cmd, const std::map<std::string, std::string>& opts, int& rc);
int CmdPlay(const std::map<std::string, std::string>& opts);
int CmdClubPace(const std::map<std::string, std::string>& opts);
int CmdClubPrices(const std::map<std::string, std::string>& opts);
int CmdClubMini(const std::map<std::string, std::string>& opts);
int CmdInputCheck(const std::map<std::string, std::string>& opts);
int CmdServe(const std::map<std::string, std::string>& opts);
int CmdConnect(const std::map<std::string, std::string>& opts);
}

namespace {

using namespace kbu;

enum Exit : int
{
    kOk = 0,
    kUsage = 1,
    kData = 2,
    kSim = 3,
};

struct Args
{
    std::string command;
    std::map<std::string, std::string> opts;

    std::string Get(const std::string& k, const std::string& def) const
    {
        const auto it = opts.find(k);
        return it == opts.end() ? def : it->second;
    }
    long long Int(const std::string& k, long long def) const
    {
        const auto it = opts.find(k);
        return it == opts.end() ? def : std::strtoll(it->second.c_str(), nullptr, 10);
    }
    std::uint64_t U64(const std::string& k, std::uint64_t def) const
    {
        const auto it = opts.find(k);
        return it == opts.end() ? def : std::strtoull(it->second.c_str(), nullptr, 10);
    }
    bool Has(const std::string& k) const { return opts.count(k) != 0; }
};

void Usage()
{
    std::printf("사용법: kbu <명령> [옵션]\n"
                "  공통: --pack DIR (기본 data/packs/kbo_2026 실제 KBO, 테스트용 data/packs/test_league)  --ruleset ID (기본 KBO_2026)\n"
                "  game:   --seed N --away 팀ID --home 팀ID --jsonl 파일 --log 파일 --quiet\n"
                "  season: --seed N --games-per-team N --threads N\n"
                "  batch:  --seed N --games N --threads N\n"
                "  hash:   --seed N --games N\n"
                "  bench:  --seed N --repeat N\n"
                "  calib:  --seed N --seasons N --targets 파일 (기본 data/calibration/kbo_targets_2026.json)\n"
                "  respond: --seed N --games N(수준별 경기 수, 기본 600) --out 파일\n"
                "  play:   --away 팀 --home 팀 [--seed N] [--pitch away|home|both|none] [--bat away|home|both|none]\n"
                "          [--clutch(주요 상황만)] [--script 입력파일]   텍스트 모드 직접 플레이 (6단계)\n"
                "          [--replay 입력기록]   3D 화면에서 친 경기를 같은 입력으로 다시 치러 비교\n"
                "  inputcheck: --games N(기본 40000) --seed N   사람 통로 + AI 기준 입력 vs 자동 경기 분포 비교\n"
                "  serve:   --port N(기본 7310) --away 팀 --home 팀 --seed N [--pitch|--bat|--tactics|--running away|home|both|none]\n"
                "           [--pace] [--clutch]   3D 클라이언트용 경기 서버 (127.0.0.1 전용, 디버그)\n"
                "  connect: --port N [--drop N] [--quiet]   serve 시험용 클라이언트\n"
                "유니버스 (5단계):\n"
                "  new       --out 저장파일 [--pack DIR] [--seed N] [--year Y(기본: 팩 시작 연도)] [--force]\n"
                "  advance   --save 저장파일 (--days N | --to YYYY-MM-DD | --to-phase 단계 | --seasons N) [--threads N]\n"
                "            단계: preseason regular tiebreak postseason offseason\n"
                "  standings --save 저장파일 [--year Y] [--league N(0=1군, 1=퓨처스)]\n"
                "  schedule  --save 저장파일 [--team 팀] [--date YYYY-MM-DD] [--days N] [--league N]\n"
                "  leaders   --save 저장파일 [--stat 부문] [--limit N] [--year Y] [--post] [--league N]\n"
                "  player    --save 저장파일 --id 선수ID|이름 [--splits] [--attrs]\n"
                "  roster    --save 저장파일 --team 팀\n"
                "  txn       --save 저장파일 [--team 팀] [--player 선수] [--type 유형] [--limit N]\n"
                "  staff     --save 저장파일 [--team 팀]\n"
                "  dist      --save 저장파일 (능력치 분포)\n"
                "  ovr       --save 저장파일 [--top N] (오버롤 40~99 분포와 상위 선수)\n"
                "  box       --save 저장파일 --game 경기ID [--log]\n"
                "  export    --save 저장파일 --game 경기ID --jsonl 파일\n"
                "  check     --save 저장파일 [--full]\n"
                "  rebuild-stats --save 저장파일\n"
                "  club-prices [--seeds 200] (카드마다 이적시장 평균 값 표)\n"
                "  club-pace [--hours 300] [--seed 1] [--team kbo:team_lotte] [--every 10] [--buy 1] (카드 모드 보상 속도 자동 시험)\n"
                "  club-mini [--runs 1] [--seed 1] [--team kbo:team_lotte] [--length 9] [--innings 3] (첫 미니시즌 미션 보상 시뮬레이션)\n");
}

struct World
{
    data::LoadedPack pack;
    rules::RuleSet rs;
    match::ModelParams params;
};

int Load(const Args& a, World& w)
{
    auto pack = data::LoadPack(a.Get("pack", "data/packs/kbo_2026"));
    if (!pack) {
        std::fprintf(stderr, "데이터 팩 오류: %s\n", pack.GetError().message.c_str());
        return kData;
    }
    w.pack = std::move(pack).Value();
    auto rs = rules::ResolveRuleSet(w.pack, a.Get("ruleset", "KBO_2026"));
    if (!rs) {
        std::fprintf(stderr, "규정 오류: %s\n", rs.GetError().message.c_str());
        return kData;
    }
    w.rs = std::move(rs).Value();
    auto mp = match::LoadModelParams(w.pack);
    if (!mp) {
        std::fprintf(stderr, "보정 데이터 오류: %s\n", mp.GetError().message.c_str());
        return kData;
    }
    w.params = mp.Value();
    return kOk;
}

bool WriteFile(const std::string& path, const std::string& text)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "wb") != 0 || f == nullptr) {
        return false;
    }
    std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
    return true;
}

TeamId FindTeam(const data::LoadedPack& pack, const std::string& key, std::size_t fallback)
{
    if (!key.empty()) {
        for (const auto& t : pack.teams) {
            if (t.sourceId == key || t.shortName == key || std::to_string(t.id.value) == key) {
                return t.id;
            }
        }
    }
    const auto top = pack.TopTeams();
    return top[fallback % top.size()];
}

int CmdVerify(const World& w)
{
    std::printf("데이터 팩 '%s': 팀 %zu, 선수 %zu, 구장 %zu, 구종 %zu, 규정 %zu\n", w.pack.manifest.packId.c_str(),
                w.pack.teams.size(), w.pack.players.size(), w.pack.stadiums.size(), w.pack.pitchTypes.size(),
                w.pack.rulesets.size());
    std::printf("규정 %s: 가정값 %zu개\n", w.rs.id.c_str(), w.rs.AssumedKeys().size());
    std::printf("보정 데이터: 정상\n");
    return kOk;
}

int CmdGame(const Args& a, const World& w)
{
    season::SeasonRunner runner(w.pack, w.rs, w.params);
    match::GameSetup setup;
    setup.seed = a.U64("seed", 1);
    setup.away.team = FindTeam(w.pack, a.Get("away", ""), 0);
    setup.home.team = FindTeam(w.pack, a.Get("home", ""), 1);
    if (setup.away.team == setup.home.team) {
        std::fprintf(stderr, "원정·홈 팀이 같습니다\n");
        return kUsage;
    }
    match::EventLog log;
    auto r = runner.PlayOne(setup, &log);
    if (!r) {
        std::fprintf(stderr, "시뮬레이션 오류: %s\n", r.GetError().message.c_str());
        return kSim;
    }
    const match::BoxScore box = match::BuildBoxScore(log.events);
    const auto issues = match::CheckConsistency(box, log.events);
    const std::string text = match::RenderTextLog(w.pack, log.events) + "\n" + match::RenderBoxScore(w.pack, box);
    if (a.Has("jsonl") && !WriteFile(a.Get("jsonl", ""), match::EventsToJsonl(log.events))) {
        std::fprintf(stderr, "파일 쓰기 실패: %s\n", a.Get("jsonl", "").c_str());
        return kData;
    }
    if (a.Has("log") && !WriteFile(a.Get("log", ""), text)) {
        std::fprintf(stderr, "파일 쓰기 실패: %s\n", a.Get("log", "").c_str());
        return kData;
    }
    if (!a.Has("quiet")) {
        std::fwrite(text.data(), 1, text.size(), stdout);
    }
    std::printf("\n이벤트 %zu개, 투구 %d, 경기 시간 %.0f분, 해시 %016llx\n", log.events.size(), r.Value().totalPitches,
                r.Value().durationMin, static_cast<unsigned long long>(match::EventHash(log.events)));
    for (const auto& i : issues) {
        std::fprintf(stderr, "정합성 위반: %s\n", i.c_str());
    }
    return issues.empty() ? kOk : kSim;
}

int RunSeasonLike(const Args& a, const World& w, int gamesPerTeam, bool printStandings)
{
    season::SeasonRunner runner(w.pack, w.rs, w.params);
    season::SeasonConfig cfg;
    cfg.seed = a.U64("seed", 1);
    cfg.gamesPerTeam = gamesPerTeam;
    cfg.threads = static_cast<int>(a.Int("threads", 0));
    const auto t0 = std::chrono::steady_clock::now();
    auto r = runner.Run(cfg);
    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (!r) {
        std::fprintf(stderr, "시뮬레이션 오류: %s\n", r.GetError().message.c_str());
        return kSim;
    }
    const auto& s = r.Value();
    if (printStandings) {
        std::printf("순위  팀          경기   승   패  무   승률   득점  실점\n");
        int rank = 1;
        for (const auto& t : s.standings) {
            std::printf("%3d   %-8s  %5d %4d %4d %3d  %.3f  %5d %5d\n", rank++, w.pack.GetTeam(t.team).shortName.c_str(),
                        t.wins + t.losses + t.ties, t.wins, t.losses, t.ties, t.WinPct(), t.runsFor, t.runsAgainst);
        }
        std::printf("\n");
    }
    std::printf("%s", s.totals.Describe().c_str());
    std::printf("정합성 위반 %zu건 | 해시 %016llx | 소요 %.2f초 (%.1f경기/초)\n", s.problems.size(),
                static_cast<unsigned long long>(s.hash), sec, s.gamesPlayed / sec);
    for (std::size_t i = 0; i < s.problems.size() && i < 20; ++i) {
        std::fprintf(stderr, "  %s\n", s.problems[i].c_str());
    }
    return s.problems.empty() ? kOk : kSim;
}

int CmdHash(const Args& a, const World& w)
{
    season::SeasonRunner runner(w.pack, w.rs, w.params);
    season::SeasonConfig cfg;
    cfg.seed = a.U64("seed", 1);
    cfg.gamesPerTeam = static_cast<int>(a.Int("games-per-team", 18));
    cfg.checkConsistency = false;
    auto r = runner.Run(cfg);
    if (!r) {
        std::fprintf(stderr, "시뮬레이션 오류: %s\n", r.GetError().message.c_str());
        return kSim;
    }
    std::printf("%016llx\n", static_cast<unsigned long long>(r.Value().hash));
    return kOk;
}

int CmdBench(const Args& a, const World& w)
{
    season::SeasonRunner runner(w.pack, w.rs, w.params);
    const int repeat = static_cast<int>(a.Int("repeat", 3));
    double best = 1e9;
    for (int i = 0; i < repeat; ++i) {
        season::SeasonConfig cfg;
        cfg.seed = a.U64("seed", 1) + static_cast<std::uint64_t>(i);
        cfg.checkConsistency = false;
        cfg.hashEvents = false;
        cfg.threads = static_cast<int>(a.Int("threads", 0));
        const auto t0 = std::chrono::steady_clock::now();
        auto r = runner.Run(cfg);
        const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (!r) {
            std::fprintf(stderr, "시뮬레이션 오류: %s\n", r.GetError().message.c_str());
            return kSim;
        }
        std::printf("시즌 %d: %d경기 %.2f초\n", i + 1, r.Value().gamesPlayed, sec);
        best = sec < best ? sec : best;
    }
    std::printf("최고 기록 %.2f초 (목표 10초 이내)\n", best);
    return kOk;
}

int CmdRespond(const Args& a, const World& w)
{
    const auto t0 = std::chrono::steady_clock::now();
    const auto report = season::RunResponsiveness(w.pack, w.rs, w.params, static_cast<int>(a.Int("games", 600)),
                                                  a.U64("seed", 1), static_cast<int>(a.Int("threads", 0)));
    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const std::string text = report.Render();
    std::fwrite(text.data(), 1, text.size(), stdout);
    std::printf("소요 %.1f초 | 전체 %s\n", sec, report.AllPass() ? "통과" : "미달 있음");
    if (a.Has("out")) {
        WriteFile(a.Get("out", ""), text);
    }
    return report.AllPass() ? kOk : kSim;
}

int CmdCalib(const Args& a, const World& w)
{
    auto targets = season::LoadCalibrationTargets(a.Get("targets", "data/calibration/kbo_targets_2026.json"));
    if (!targets) {
        std::fprintf(stderr, "보정 목표 오류: %s\n", targets.GetError().message.c_str());
        return kData;
    }
    season::SeasonRunner runner(w.pack, w.rs, w.params);
    season::SeasonConfig cfg;
    cfg.seed = a.U64("seed", 1);
    cfg.gamesPerTeam = 144 * static_cast<int>(a.Int("seasons", 3));
    cfg.hashEvents = false;
    cfg.threads = static_cast<int>(a.Int("threads", 0));
    auto r = runner.Run(cfg);
    if (!r) {
        std::fprintf(stderr, "시뮬레이션 오류: %s\n", r.GetError().message.c_str());
        return kSim;
    }
    std::printf("목표: %s\n%s\n", targets.Value().season.c_str(), r.Value().totals.Describe().c_str());
    const auto rows = season::CompareToTargets(r.Value().totals, targets.Value());
    const std::string table = season::RenderCalibrationTable(rows);
    std::fwrite(table.data(), 1, table.size(), stdout);
    if (a.Has("out")) {
        WriteFile(a.Get("out", ""), table);
    }
    if (a.Has("csv")) { // 보정 스크립트용: key,sim,target,tol
        std::string csv = "key,sim,target,tol\n";
        for (const auto& row : rows) {
            char line[160];
            std::snprintf(line, sizeof(line), "%s,%.6f,%.6f,%.6f\n", row.target.key.c_str(), row.sim, row.target.value,
                          row.target.tol);
            csv += line;
        }
        WriteFile(a.Get("csv", ""), csv);
    }
    return r.Value().problems.empty() ? kOk : kSim;
}

} // namespace

// Windows 명령줄 인자를 UTF-8 로 (한글 선수 이름 등). argv 는 시스템 코드 페이지라 깨진다.
std::vector<std::string> Utf8Args(int argc, char** argv)
{
    std::vector<std::string> out;
    int n = 0;
    LPWSTR* w = CommandLineToArgvW(GetCommandLineW(), &n);
    if (w == nullptr || n != argc) {
        for (int i = 0; i < argc; ++i) {
            out.emplace_back(argv[i]);
        }
    } else {
        for (int i = 0; i < n; ++i) {
            const int len = WideCharToMultiByte(CP_UTF8, 0, w[i], -1, nullptr, 0, nullptr, nullptr);
            std::string s(static_cast<std::size_t>(len > 0 ? len - 1 : 0), '\0');
            if (len > 1) {
                WideCharToMultiByte(CP_UTF8, 0, w[i], -1, s.data(), len, nullptr, nullptr);
            }
            out.push_back(std::move(s));
        }
    }
    if (w != nullptr) {
        LocalFree(w);
    }
    return out;
}

int main(int argc, char** argv)
{
    SetConsoleOutputCP(65001);
    const std::vector<std::string> args = Utf8Args(argc, argv);
    Args a;
    if (argc >= 2) {
        a.command = args[1];
    }
    for (int i = 2; i < argc; ++i) {
        std::string k = args[static_cast<std::size_t>(i)];
        if (k.rfind("--", 0) != 0) {
            std::fprintf(stderr, "알 수 없는 인자: %s\n", k.c_str());
            Usage();
            return kUsage;
        }
        k = k.substr(2);
        if (i + 1 < argc && args[static_cast<std::size_t>(i + 1)].rfind("--", 0) != 0) {
            a.opts[k] = args[static_cast<std::size_t>(++i)];
        } else {
            a.opts[k] = "";
        }
    }
    if (a.command.empty() || a.command == "help" || a.command == "--help") {
        const auto v = kbu::CoreVersion();
        std::printf("KBO Prime core %.*s\n", static_cast<int>(v.size()), v.data());
        Usage();
        return a.command.empty() ? kUsage : kOk;
    }
    if (a.command == "play") {
        return kbu::cli::CmdPlay(a.opts);
    }
    if (a.command == "club-prices") {
        return kbu::cli::CmdClubPrices(a.opts);
    }
    if (a.command == "club-mini") {
        return kbu::cli::CmdClubMini(a.opts);
    }
    if (a.command == "club-pace") {
        return kbu::cli::CmdClubPace(a.opts);
    }
    if (a.command == "serve") {
        return kbu::cli::CmdServe(a.opts);
    }
    if (a.command == "connect") {
        return kbu::cli::CmdConnect(a.opts);
    }
    if (a.command == "inputcheck") {
        return kbu::cli::CmdInputCheck(a.opts);
    }
    if (int rc = 0; kbu::cli::RunUniverseCommand(a.command, a.opts, rc)) {
        return rc;
    }
    static World w; // 크기가 커서 정적 저장
    if (const int rc = Load(a, w); rc != kOk) {
        return rc;
    }
    if (a.command == "verify") {
        return CmdVerify(w);
    }
    if (a.command == "game") {
        return CmdGame(a, w);
    }
    if (a.command == "season") {
        return RunSeasonLike(a, w, static_cast<int>(a.Int("games-per-team", 144)), true);
    }
    if (a.command == "batch") {
        // N경기 ≈ 팀 수/2 × 팀당 경기 수
        const long long games = a.Int("games", 1000);
        const long long nTeams = static_cast<long long>(w.pack.TopTeams().size());
        const long long perTeam = games * 2 / nTeams;
        const long long perCycle = nTeams - 1;
        const long long rounded = ((perTeam + perCycle - 1) / perCycle) * perCycle;
        return RunSeasonLike(a, w, static_cast<int>(rounded), false);
    }
    if (a.command == "hash") {
        return CmdHash(a, w);
    }
    if (a.command == "respond") {
        return CmdRespond(a, w);
    }
    if (a.command == "calib") {
        return CmdCalib(a, w);
    }
    if (a.command == "bench") {
        return CmdBench(a, w);
    }
    std::fprintf(stderr, "알 수 없는 명령: %s\n", a.command.c_str());
    Usage();
    return kUsage;
}
