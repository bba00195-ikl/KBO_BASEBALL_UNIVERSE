// kbu play — 텍스트 모드 직접 플레이 (18 §4, 6단계 M1). 2D 화면(kbu_play.exe) 전에 판정·흐름을 확인하는 용도.
//   kbu play [--away 팀] [--home 팀] [--seed N] [--pitch away|home|none] [--bat away|home|none] [--clutch]
//            [--script 파일]  (입력을 파일에서 한 줄씩 읽는다 — 자동 확인용)
#include "kbu/data/pack.hpp"
#include "kbu/match/box_score.hpp"
#include "kbu/match/engine.hpp"
#include "kbu/match/event_io.hpp"
#include "kbu/match/interactive.hpp"
#include "kbu/random/rng.hpp"
#include "kbu/rules/ruleset.hpp"

#include <cmath>
#include <cstdio>
#include <thread>
#include <cstdlib>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace kbu::cli {

namespace {

using namespace kbu::match;

struct PlayIo
{
    FILE* script = nullptr;

    bool ReadLine(std::string& out)
    {
        char buf[512];
        FILE* src = script != nullptr ? script : stdin;
        if (std::fgets(buf, sizeof(buf), src) == nullptr) {
            return false;
        }
        out = buf;
        while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) {
            out.pop_back();
        }
        if (script != nullptr) {
            std::printf("%s\n", out.c_str());
        }
        return true;
    }
};

const char* CountText(const GameState& s, char* buf, std::size_t n)
{
    std::snprintf(buf, n, "%d회%s %d아웃 B%d S%d 주자[%c%c%c] %d:%d", s.inning, s.half == Half::Top ? "초" : "말", s.outs,
                  s.balls, s.strikes, s.bases[0] ? '1' : '-', s.bases[1] ? '2' : '-', s.bases[2] ? '3' : '-',
                  s.teams[kAway].runs, s.teams[kHome].runs);
    return buf;
}

std::vector<std::string> Split(const std::string& line)
{
    std::istringstream in(line);
    std::vector<std::string> out;
    std::string w;
    while (in >> w) {
        out.push_back(w);
    }
    return out;
}

// 투구 입력: [구종번호] [미터 0~1] [f(전력투구)] [x,z(목표 cm)]. 빈 줄 = AI 추천 그대로(기준 입력).
HumanPitch AskPitch(const data::LoadedPack& pack, const DecisionRequest& r, PlayIo& io, bool& quit)
{
    const PitchPrompt& p = r.pitch;
    char cb[128];
    std::printf("\n[투구] %s | 투수 %s vs 타자 %s(%s) 피로 %.0f%%\n", CountText(r.state, cb, sizeof(cb)),
                pack.GetPlayer(p.pitcher).nameKo.c_str(), pack.GetPlayer(p.batter).nameKo.c_str(),
                p.batterLeft ? "좌" : "우", p.fatigue * 100.0);
    for (std::size_t i = 0; i < p.arsenal.size(); ++i) {
        const auto& def = pack.pitchTypes[p.arsenal[i].typeIndex];
        std::printf("  %zu) %s %.0fkm/h 숙련 %d%s\n", i + 1, def.nameKo.c_str(), p.fastballKmh * def.veloRatio,
                    p.arsenal[i].proficiency, i == p.suggestion.arsenalIndex ? "  ← 추천" : "");
    }
    std::printf("  추천 목표 x=%.0f z=%.0f (존 %.0f~%.0fcm, 폭 ±%.0f)\n", p.suggestion.targetX, p.suggestion.targetZ,
                p.zone.bottomCm, p.zone.topCm, p.zone.halfWidthCm);
    std::printf("  입력: [구종번호] [미터품질 0~1] [f=전력] [x,z]  (빈 줄=추천, auto=남은 경기 위임) > ");
    std::fflush(stdout);
    HumanPitch h;
    h.decision = p.suggestion;
    std::string line;
    if (!io.ReadLine(line)) {
        quit = true;
        return h;
    }
    if (line == "auto" || line == "q") {
        quit = true;
        return h;
    }
    for (const auto& w : Split(line)) {
        if (w == "f") {
            h.input.fullEffort = true;
        } else if (w.find(',') != std::string::npos) {
            h.decision.targetX = std::atof(w.substr(0, w.find(',')).c_str());
            h.decision.targetZ = std::atof(w.substr(w.find(',') + 1).c_str());
        } else if (w.find('.') != std::string::npos) {
            h.input.meterQuality = std::atof(w.c_str());
        } else {
            const int k = std::atoi(w.c_str());
            if (k >= 1 && static_cast<std::size_t>(k) <= p.arsenal.size()) {
                h.decision.arsenalIndex = static_cast<std::uint16_t>(k - 1);
            }
        }
    }
    return h;
}

// 타격 입력: t(지켜보기) | s [타이밍ms, 음수=빠름] [c|p] | b(번트). 빈 줄 = AI 추천(기준 입력).
HumanSwing AskSwing(const data::LoadedPack& pack, const DecisionRequest& r, PlayIo& io, bool& quit)
{
    const SwingPrompt& p = r.swing;
    char cb[128];
    std::printf("\n[타격] %s | 타자 %s vs 투수 %s\n", CountText(r.state, cb, sizeof(cb)),
                pack.GetPlayer(p.batter).nameKo.c_str(), pack.GetPlayer(p.pitcher).nameKo.c_str());
    std::printf("  투구: %s %.0fkm/h 도달 %.0fms, 위치 x=%.0f z=%.0f  AI: %s\n",
                pack.pitchTypes[p.pitch.pitchType].nameKo.c_str(), p.pitch.speedKmh, p.flightMs, p.pitch.plateX,
                p.pitch.plateZ,
                p.aiChoice == SwingChoice::Bunt ? "번트" : (p.aiChoice == SwingChoice::Swing ? "스윙" : "지켜보기"));
    std::printf("  입력: t | s [타이밍ms(0=정타, -=빠름)] [c=컨택|p=파워]%s  (빈 줄=추천, auto=위임) > ",
                p.buntAllowed ? " | b" : "");
    std::fflush(stdout);
    HumanSwing h;
    h.choice = p.aiChoice;
    std::string line;
    if (!io.ReadLine(line)) {
        quit = true;
        return h;
    }
    if (line == "auto" || line == "q") {
        quit = true;
        return h;
    }
    const auto w = Split(line);
    if (w.empty()) {
        return h;
    }
    if (w[0] == "t") {
        h.choice = SwingChoice::Take;
    } else if (w[0] == "b") {
        h.choice = SwingChoice::Bunt;
    } else if (w[0] == "s") {
        h.choice = SwingChoice::Swing;
        for (std::size_t i = 1; i < w.size(); ++i) {
            if (w[i] == "c") {
                h.input.type = SwingType::Contact;
            } else if (w[i] == "p") {
                h.input.type = SwingType::Power;
            } else {
                h.input.timingMs = std::atof(w[i].c_str());
            }
        }
    }
    return h;
}

} // namespace

TeamId FindTeamId(const data::LoadedPack& pack, const std::string& key, std::size_t fallback); // serve_cmd.cpp 와 공용
TeamId FindTeamId(const data::LoadedPack& pack, const std::string& key, std::size_t fallback)
{
    if (!key.empty()) {
        for (const auto& t : pack.teams) {
            if (t.sourceId == key || t.shortName == key || t.nameKo == key || std::to_string(t.id.value) == key) {
                return t.id;
            }
        }
    }
    const auto top = pack.TopTeams();
    return top[fallback % top.size()];
}

namespace {

std::string Opt(const std::map<std::string, std::string>& o, const char* k, const char* def)
{
    const auto it = o.find(k);
    return it == o.end() ? def : it->second;
}

// --- kbu play --replay 파일: 3D 화면에서 사람이 치른 경기의 입력 기록을 그대로 넣어 같은 경기가 되는지 본다 (20 §5 7-3) ---
// 첫 줄: KBUINPUT 1 시드 원정 홈 원정로테이션 홈로테이션 해시. 그 뒤 한 줄에 응답 하나 (없는 요청은 AI 추천).
int ReplayInputs(const data::LoadedPack& pack, const rules::RuleSet& rs, const IPlayModel& model,
                 const ModelParams& params, const std::string& path)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "rb") != 0 || f == nullptr) {
        std::fprintf(stderr, "입력 기록을 열 수 없습니다: %s\n", path.c_str());
        return 1;
    }
    std::string text;
    char buf[4096];
    for (std::size_t n = 0; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) {
        text.append(buf, n);
    }
    std::fclose(f);
    std::istringstream in(text);
    std::string magic;
    std::string hash;
    int version = 0;
    GameSetup setup;
    std::uint32_t away = 0;
    std::uint32_t home = 0;
    in >> magic >> version >> setup.seed >> away >> home >> setup.away.rotationSlot >> setup.home.rotationSlot >> hash;
    if (!in || magic != "KBUINPUT" || version != 1) {
        std::fprintf(stderr, "입력 기록 형식이 아닙니다\n");
        return 2;
    }
    setup.away.team = TeamId(away);
    setup.home.team = TeamId(home);
    std::map<std::uint32_t, InputRecord> records;
    for (;;) {
        InputRecord r;
        int kind = 0;
        int intent = 0;
        int choice = 0;
        int type = 0;
        std::uint32_t reliever = 0;
        std::uint32_t sub = 0;
        in >> r.seq >> kind >> r.pitch.decision.arsenalIndex >> intent >> r.pitch.decision.targetX >>
            r.pitch.decision.targetZ >> r.pitch.input.meterQuality >> r.pitch.input.fullEffort >> choice >> type >>
            r.swing.input.timingMs >> r.swing.input.hasCursor >> r.swing.input.cursorDxCm >> r.swing.input.cursorDzCm >>
            r.swing.input.buntDir >> r.pitching.change >> reliever >> r.pitching.moundVisit >> r.sub.base >> sub >> r.flag;
        if (!in) {
            break;
        }
        r.kind = static_cast<RequestKind>(kind);
        r.pitch.decision.intent = static_cast<PitchIntent>(intent);
        r.swing.choice = static_cast<SwingChoice>(choice);
        r.swing.input.type = static_cast<SwingType>(type);
        r.pitching.reliever = PlayerId(reliever);
        r.sub.player = PlayerId(sub);
        records[r.seq] = r;
    }

    ControlConfig ctl;
    ctl.pitching = ctl.batting = ctl.tactics = ctl.running = {true, true};
    ctl.pace = true;
    InteractiveGame game(pack, rs, model, params);
    if (auto st = game.Start(setup, ctl); !st) {
        std::fprintf(stderr, "%s\n", st.GetError().message.c_str());
        return 3;
    }
    std::size_t used = 0;
    bool kindOk = true;
    while (!game.Finished()) {
        const auto req = game.WaitPending(200);
        if (!req) {
            continue;
        }
        const auto it = records.find(req->seq);
        if (it == records.end()) {
            (void)game.SubmitAi(req->seq);
            continue;
        }
        const InputRecord& r = it->second;
        if (r.kind != req->kind) {
            kindOk = false;
            game.DelegateAll();
            continue;
        }
        ++used;
        switch (r.kind) {
        case RequestKind::Pitch: (void)game.SubmitPitch(r.seq, r.pitch); break;
        case RequestKind::Swing: (void)game.SubmitSwing(r.seq, r.swing); break;
        case RequestKind::Pitching: (void)game.SubmitPitching(r.seq, r.pitching); break;
        case RequestKind::Sub: (void)game.SubmitSub(r.seq, r.sub); break;
        case RequestKind::PaStart: (void)game.SubmitAi(r.seq); break;
        default: (void)game.SubmitFlag(r.seq, r.flag); break;
        }
    }
    game.Wait();
    char now[17];
    std::snprintf(now, sizeof(now), "%016llx", static_cast<unsigned long long>(EventHash(game.TakeEvents())));
    const bool same = kindOk && hash == now && used == records.size();
    std::printf("입력 %zu / %zu, 3D 해시 %s, 다시 치른 해시 %s: %s\n", used, records.size(), hash.c_str(), now,
                same ? "같음" : "다름");
    return same ? 0 : 3;
}

} // namespace

int CmdPlay(const std::map<std::string, std::string>& opts)
{
    auto packR = data::LoadPack(Opt(opts, "pack", "data/packs/kbo_2026"));
    if (!packR) {
        std::fprintf(stderr, "데이터 팩 오류: %s\n", packR.GetError().message.c_str());
        return 2;
    }
    static data::LoadedPack pack;
    pack = std::move(packR).Value();
    auto rs = rules::ResolveRuleSet(pack, Opt(opts, "ruleset", "KBO_2026"));
    auto mp = LoadModelParams(pack);
    if (!rs || !mp) {
        std::fprintf(stderr, "규정·보정 데이터 오류\n");
        return 2;
    }
    const ModelParams params = mp.Value();
    StatisticalModel model(pack, params);
    if (opts.count("replay") != 0) {
        return ReplayInputs(pack, rs.Value(), model, params, Opt(opts, "replay", ""));
    }

    GameSetup setup;
    setup.seed = std::strtoull(Opt(opts, "seed", "1").c_str(), nullptr, 10);
    setup.away.team = FindTeamId(pack, Opt(opts, "away", ""), 0);
    setup.home.team = FindTeamId(pack, Opt(opts, "home", ""), 1);
    if (setup.away.team == setup.home.team) {
        std::fprintf(stderr, "원정·홈 팀이 같습니다\n");
        return 1;
    }
    ControlConfig ctl;
    const std::string pitchSide = Opt(opts, "pitch", "home");
    const std::string batSide = Opt(opts, "bat", "home");
    ctl.pitching[kAway] = pitchSide == "away" || pitchSide == "both";
    ctl.pitching[kHome] = pitchSide == "home" || pitchSide == "both";
    ctl.batting[kAway] = batSide == "away" || batSide == "both";
    ctl.batting[kHome] = batSide == "home" || batSide == "both";
    ctl.clutchOnly = opts.count("clutch") != 0;

    PlayIo io;
    if (opts.count("script") != 0 && fopen_s(&io.script, Opt(opts, "script", "").c_str(), "rb") != 0) {
        std::fprintf(stderr, "입력 파일을 열 수 없습니다\n");
        return 1;
    }
    std::printf("%s(원정) vs %s(홈) — 직접 투구: %s, 직접 타격: %s%s\n", pack.GetTeam(setup.away.team).nameKo.c_str(),
                pack.GetTeam(setup.home.team).nameKo.c_str(), pitchSide.c_str(), batSide.c_str(),
                ctl.clutchOnly ? " (주요 상황만)" : "");

    InteractiveGame game(pack, rs.Value(), model, params);
    if (auto st = game.Start(setup, ctl); !st) {
        std::fprintf(stderr, "%s\n", st.GetError().message.c_str());
        return 3;
    }
    std::vector<GameEvent> all;
    std::size_t printed = 0;
    bool quit = false;
    auto flush = [&] {
        auto batch = game.TakeEvents();
        if (batch.empty()) {
            return;
        }
        if (!quit) {
            for (const auto& e : batch) {
                if (e.type == EventType::PitchResult) {
                    static const char* kCall[] = {"볼", "스트라이크(루킹)", "헛스윙", "파울", "파울팁", "번트 파울", "몸에 맞는 공", "인플레이"};
                    const auto& d = std::get<PitchResultData>(e.data);
                    std::printf("  → %s\n", kCall[static_cast<int>(d.call)]);
                }
            }
        }
        all.insert(all.end(), batch.begin(), batch.end());
        const std::string text = RenderTextLog(pack, all);
        if (text.size() > printed) {
            std::fwrite(text.data() + printed, 1, text.size() - printed, stdout);
            printed = text.size();
        }
    };
    while (!game.Finished()) {
        const auto req = game.WaitPending(200);
        flush();
        if (!req) {
            continue;
        }
        if (quit) {
            game.DelegateAll();
            continue;
        }
        if (req->kind == RequestKind::Pitch) {
            const HumanPitch h = AskPitch(pack, *req, io, quit);
            if (quit) {
                game.DelegateAll();
            } else {
                (void)game.SubmitPitch(req->seq, h);
            }
        } else {
            const HumanSwing h = AskSwing(pack, *req, io, quit);
            if (quit) {
                game.DelegateAll();
            } else {
                (void)game.SubmitSwing(req->seq, h);
            }
        }
    }
    game.Wait();
    flush();
    if (io.script != nullptr) {
        std::fclose(io.script);
    }
    auto sum = game.Summary();
    if (!sum) {
        std::fprintf(stderr, "시뮬레이션 오류: %s\n", sum.GetError().message.c_str());
        return 3;
    }
    const BoxScore box = BuildBoxScore(all);
    const std::string boxText = RenderBoxScore(pack, box);
    std::fwrite(boxText.data(), 1, boxText.size(), stdout);
    const auto issues = CheckConsistency(box, all);
    std::printf("\n직접 입력 %zu회, 해시 %016llx\n", game.Inputs().size(),
                static_cast<unsigned long long>(EventHash(all)));
    for (const auto& i : issues) {
        std::fprintf(stderr, "정합성 위반: %s\n", i.c_str());
    }
    return issues.empty() ? 0 : 3;
}

// --- kbu inputcheck: 완료 조건 2 (18 §1.2) ---
// AI 기준 입력(미터 = 기준 품질, 타이밍 ~ 정규(0, 기준 ms))으로 양 팀 투구·타격을 모두 사람 통로로 치른 경기와
// 자동 경기의 리그 지표를 비교한다. 판정: 차이가 보정 허용 오차의 절반 이내.
namespace {

class ReferenceHuman : public IHumanController
{
public:
    explicit ReferenceHuman(std::uint64_t seed, double timingSdMs) : rng(seed), sd(timingSdMs) {}
    bool ControlsPitching(const GameState&, int) override { return true; }
    bool ControlsBatting(const GameState&, int) override { return true; }
    HumanPitch ChoosePitch(const PitchPrompt& p) override
    {
        HumanPitch h;
        h.decision = p.suggestion;
        return h; // meterQuality 기본값 = 기준 품질
    }
    HumanSwing ChooseSwing(const SwingPrompt& p) override
    {
        HumanSwing h;
        h.choice = p.aiChoice;
        h.input.timingMs = rng.Normal(0.0, sd);
        return h;
    }

private:
    random::Rng rng;
    double sd;
};

struct LeagueTotals
{
    double games = 0, runs = 0, pa = 0, ab = 0, h = 0, d2 = 0, d3 = 0, hr = 0, bb = 0, hbp = 0, so = 0, sf = 0;
    void Add(const GameSummary& s, const BoxScore& box)
    {
        games += 1;
        runs += s.awayRuns + s.homeRuns;
        for (const auto& b : box.batters) {
            pa += b.pa; ab += b.ab; h += b.h; d2 += b.d2; d3 += b.d3; hr += b.hr; bb += b.bb + b.ibb; hbp += b.hbp;
            so += b.so; sf += b.sf;
        }
    }
    void Merge(const LeagueTotals& o)
    {
        games += o.games; runs += o.runs; pa += o.pa; ab += o.ab; h += o.h; d2 += o.d2; d3 += o.d3; hr += o.hr;
        bb += o.bb; hbp += o.hbp; so += o.so; sf += o.sf;
    }
};

struct MetricRow
{
    const char* name;
    double autoV;
    double refV;
    double halfTol;
};

} // namespace

int CmdInputCheck(const std::map<std::string, std::string>& opts)
{
    auto packR = data::LoadPack(Opt(opts, "pack", "data/packs/kbo_2026"));
    if (!packR) {
        std::fprintf(stderr, "데이터 팩 오류: %s\n", packR.GetError().message.c_str());
        return 2;
    }
    static data::LoadedPack pack;
    pack = std::move(packR).Value();
    auto rs = rules::ResolveRuleSet(pack, Opt(opts, "ruleset", "KBO_2026"));
    auto mp = LoadModelParams(pack);
    if (!rs || !mp) {
        std::fprintf(stderr, "규정·보정 데이터 오류\n");
        return 2;
    }
    const ModelParams params = mp.Value();
    const StatisticalModel model(pack, params);
    const MatchEngine engine(pack, rs.Value(), model, params);
    const int games = std::atoi(Opt(opts, "games", "40000").c_str());
    const std::uint64_t seed = std::strtoull(Opt(opts, "seed", "606").c_str(), nullptr, 10);
    const auto teams = pack.TopTeams();
    const int threads = 8;

    auto runAll = [&](bool human, LeagueTotals& total) -> bool {
        std::vector<LeagueTotals> part(threads);
        std::vector<int> fail(threads, 0);
        std::vector<std::thread> pool;
        for (int t = 0; t < threads; ++t) {
            pool.emplace_back([&, t] {
                ReferenceHuman ref(random::DeriveSeed(seed ^ 0x5157ULL, static_cast<std::uint64_t>(t)),
                                   params.inputTimingRefMs);
                for (int g = t; g < games; g += threads) {
                    const std::size_t a = static_cast<std::size_t>(g) % teams.size();
                    std::size_t hm = (static_cast<std::size_t>(g) / teams.size() + 1 + a) % teams.size();
                    if (hm == a) {
                        hm = (a + 1) % teams.size();
                    }
                    GameSetup s;
                    s.away.team = teams[a];
                    s.home.team = teams[hm];
                    s.away.rotationSlot = g % 5;
                    s.home.rotationSlot = (g + 2) % 5;
                    s.seed = random::DeriveSeed(seed, static_cast<std::uint64_t>(g));
                    s.human = human ? &ref : nullptr;
                    EventLog log;
                    auto r = engine.Play(s, &log);
                    if (!r) {
                        ++fail[static_cast<std::size_t>(t)];
                        continue;
                    }
                    const BoxScore box = BuildBoxScore(log.events);
                    if (!CheckConsistency(box, log.events).empty()) {
                        ++fail[static_cast<std::size_t>(t)];
                    }
                    part[static_cast<std::size_t>(t)].Add(r.Value(), box);
                }
            });
        }
        for (auto& th : pool) {
            th.join();
        }
        int bad = 0;
        for (int t = 0; t < threads; ++t) {
            total.Merge(part[static_cast<std::size_t>(t)]);
            bad += fail[static_cast<std::size_t>(t)];
        }
        if (bad > 0) {
            std::fprintf(stderr, "오류·정합성 위반 %d경기\n", bad);
        }
        return bad == 0;
    };

    LeagueTotals a;
    LeagueTotals h;
    const bool okA = runAll(false, a);
    const bool okH = runAll(true, h);
    auto rate = [](const LeagueTotals& t, int which) {
        switch (which) {
        case 0: return t.runs / (2.0 * t.games);
        case 1: return t.h / t.ab;
        case 2: return (t.h + t.bb + t.hbp) / (t.ab + t.bb + t.hbp + t.sf);
        case 3: return (t.h + t.d2 + 2 * t.d3 + 3 * t.hr) / t.ab;
        case 4: return 100.0 * t.so / t.pa;
        case 5: return 100.0 * t.bb / t.pa;
        case 6: return 100.0 * t.hr / t.pa;
        default: return 0.0;
        }
    };
    const MetricRow rows[] = {
        {"득점/팀경기", rate(a, 0), rate(h, 0), 0.075}, {"타율", rate(a, 1), rate(h, 1), 0.0025},
        {"출루율", rate(a, 2), rate(h, 2), 0.0025},       {"장타율", rate(a, 3), rate(h, 3), 0.0025},
        {"삼진%", rate(a, 4), rate(h, 4), 0.25},          {"볼넷%", rate(a, 5), rate(h, 5), 0.25},
        {"홈런%", rate(a, 6), rate(h, 6), 0.10},
    };
    std::printf("경기 %d × 2 (자동 / 사람 통로 + AI 기준 입력), 시드 %llu\n", games, static_cast<unsigned long long>(seed));
    std::printf("%-12s %10s %10s %9s %9s  판정\n", "지표", "자동", "기준입력", "차이", "허용(½)");
    int pass = 0;
    for (const auto& r : rows) {
        const double d = r.refV - r.autoV;
        const bool ok = std::abs(d) <= r.halfTol;
        pass += ok ? 1 : 0;
        std::printf("%-12s %10.4f %10.4f %+9.4f %9.4f  %s\n", r.name, r.autoV, r.refV, d, r.halfTol, ok ? "통과" : "초과");
    }
    const int n = static_cast<int>(sizeof(rows) / sizeof(rows[0]));
    std::printf("통과 %d / %d\n", pass, n);
    return (okA && okH && pass == n) ? 0 : 3;
}

} // namespace kbu::cli
