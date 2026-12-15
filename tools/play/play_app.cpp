#include "play_app.hpp"
#include "live_bridge.hpp"

#include "kbu/match/event_io.hpp"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

namespace kbu::play {

using namespace kbu::match;

namespace {

float F(double v)
{
    return static_cast<float>(v);
}

ImU32 Col(int r, int g, int b, int a = 255)
{
    return IM_COL32(r, g, b, a);
}

const char* CallText(PitchCall c)
{
    switch (c) {
    case PitchCall::Ball: return "볼";
    case PitchCall::CalledStrike: return "루킹 스트라이크";
    case PitchCall::SwingingStrike: return "헛스윙";
    case PitchCall::Foul: return "파울";
    case PitchCall::FoulTip: return "파울팁";
    case PitchCall::FoulBunt: return "번트 파울";
    case PitchCall::HitByPitch: return "몸에 맞는 공";
    case PitchCall::InPlay: return "인플레이";
    }
    return "";
}

ImU32 CallColor(int call)
{
    switch (static_cast<PitchCall>(call)) {
    case PitchCall::Ball: return Col(90, 200, 110);
    case PitchCall::CalledStrike:
    case PitchCall::SwingingStrike: return Col(230, 80, 70);
    case PitchCall::Foul:
    case PitchCall::FoulTip:
    case PitchCall::FoulBunt: return Col(235, 200, 70);
    case PitchCall::HitByPitch: return Col(200, 120, 230);
    case PitchCall::InPlay: return Col(80, 150, 240);
    }
    return Col(200, 200, 200);
}

const char* ResultText(PaResult r)
{
    switch (r) {
    case PaResult::Single: return "안타";
    case PaResult::Double: return "2루타";
    case PaResult::Triple: return "3루타";
    case PaResult::HomeRun: return "홈런!";
    case PaResult::Walk: return "볼넷";
    case PaResult::IntentionalWalk: return "고의4구";
    case PaResult::HitByPitch: return "몸에 맞는 공";
    case PaResult::Strikeout: return "삼진";
    case PaResult::Out: return "아웃";
    case PaResult::DoublePlay: return "병살";
    case PaResult::SacrificeFly: return "희생플라이";
    case PaResult::SacrificeBunt: return "희생번트";
    case PaResult::FieldersChoice: return "야수선택";
    case PaResult::ReachedOnError: return "실책 출루";
    case PaResult::CatcherInterference: return "타격방해";
    }
    return "";
}

const char* PosText(domain::Position p)
{
    static const char* k[] = {"투", "포", "1루", "2루", "3루", "유", "좌", "중", "우", "지명"};
    return k[domain::PositionIndex(p)];
}

const char* kSlowLabels[] = {"실제 속도", "1.5배 느리게", "2배 느리게"};
const double kSlowFactor[] = {1.0, 1.5, 2.0};

void HintWrapped(const char* s)
{
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", s);
    ImGui::PopStyleColor();
}

// 구종 키: 레퍼토리 순서대로 W A S D Z X C
const ImGuiKey kPitchKeys[] = {ImGuiKey_W, ImGuiKey_A, ImGuiKey_S, ImGuiKey_D, ImGuiKey_Z, ImGuiKey_X, ImGuiKey_C};
const char* kPitchKeyNames[] = {"W", "A", "S", "D", "Z", "X", "C"};
constexpr std::size_t kPitchKeyCount = 7;

const char* kPitchKindNames[] = {"미터 2단계", "미터 3단계", "핀포인트", "클래식"};
const char* kBatKindNames[] = {"타이밍만", "커서 타격", "존 타격"};

// 핀포인트: 조준 원이 크게 → 작게 → 크게 한 번 순환. 가장 작을 때(가운데) 멈출수록 정확.
constexpr double kPinRMaxCm = 34.0;
constexpr double kPinRMinCm = 3.0;

double PinPhaseQuality(double t) // t: 0~1 순환 위치
{
    return std::clamp(1.0 - std::abs(t - 0.5) / 0.3, 0.0, 1.0);
}

double PinRadius(double t)
{
    return kPinRMinCm + (kPinRMaxCm - kPinRMinCm) * std::min(1.0, std::abs(t - 0.5) * 2.0);
}

// 존 타격: 스트라이크존 가로 3등분의 가운데 x (포수 시점)
double ZoneGuessX(int guess, double halfWidthCm)
{
    return (guess - 1) * halfWidthCm * 2.0 / 3.0;
}

} // namespace

PlayApp::PlayApp(const AppOptions& options) : opt(options), t0(Clock::now())
{
    loaded = LoadWorld();
    LoadInputLog();
    seed = static_cast<unsigned long long>(std::random_device{}()) % 1000000ULL + 1ULL;
    if (opt.scenario == "setup") {
        screen = Screen::Setup;
    }
    FranchiseScenarioStart();
    const std::string& s0 = opt.scenario;
    const bool scPitch = s0 == "pitch" || s0 == "pin";
    const bool scSwing = s0 == "swing" || s0 == "zoneswing" || s0 == "cursorswing";
    if (s0 == "watch" || scPitch || scSwing || s0 == "tactics") {
        seed = 2026;
        if (opt.scenario == "watch") {
            mySide = 3;
            speed = Speed::Instant;
        } else if (scPitch) {
            mySide = 1;
        } else if (scSwing) {
            mySide = 0;
        } else {
            mySide = 1;
            speed = Speed::Instant;
        }
        if (loaded) {
            StartGame();
        }
    }
}


double PlayApp::Now() const
{
    return std::chrono::duration<double>(Clock::now() - t0).count();
}

bool PlayApp::LoadWorld()
{
    std::vector<std::string> candidates;
    if (!opt.packDir.empty()) {
        candidates.push_back(opt.packDir);
    }
    candidates.push_back("data/packs/kbo_2026");
    candidates.push_back("../../../data/packs/kbo_2026");
    candidates.push_back("../../data/packs/kbo_2026");
    for (const auto& dir : candidates) {
        std::error_code ec;
        if (!std::filesystem::exists(std::filesystem::path(dir) / "teams.json", ec)) {
            continue;
        }
        auto p = data::LoadPack(dir);
        if (!p) {
            loadError = p.GetError().message;
            return false;
        }
        ownPack = std::move(p).Value();
        packDir = dir;
        auto rs = rules::ResolveRuleSet(ownPack, "KBO_2026");
        auto mp = LoadModelParams(ownPack);
        if (!rs || !mp) {
            loadError = "규정·보정 데이터를 읽을 수 없습니다";
            return false;
        }
        ruleSet = rs.Value();
        params = mp.Value();
        model = std::make_unique<StatisticalModel>(ownPack, params);
        teams = Pk().TopTeams();
        awayIdx = 0;
        homeIdx = teams.size() > 7 ? 7 : 1; // 기본: LG vs 롯데 순서와 무관하게 서로 다른 두 팀
        return true;
    }
    loadError = "데이터 팩(data/packs/kbo_2026)을 찾을 수 없습니다";
    return false;
}

std::string PlayApp::PlayerName(PlayerId id) const
{
    if (!id.IsValid()) {
        return "-";
    }
    return Pk().GetPlayer(id).nameKo;
}

std::string PlayApp::TeamName(int side) const
{
    const TeamId id = side == kAway ? setup.away.team : setup.home.team;
    return Pk().GetTeam(id).shortName.empty() ? Pk().GetTeam(id).nameKo : Pk().GetTeam(id).shortName;
}

std::string PlayApp::PlayerLine(PlayerId id) const
{
    if (!id.IsValid()) {
        return "-";
    }
    const auto& p = Pk().GetPlayer(id);
    char buf[256];
    if (p.CanPitch() && p.role != domain::RegisteredRole::Fielder) {
        std::snprintf(buf, sizeof(buf), "%s  %s투  구위 %d 제구 %d 변화 %d 체력 %d  (%.0fkm/h)", p.nameKo.c_str(),
                      p.throws == domain::Hand::Left ? "좌" : "우", p.Pit(domain::PitAttr::Stf),
                      p.Pit(domain::PitAttr::Ctl), p.Pit(domain::PitAttr::Brk), p.Pit(domain::PitAttr::Sta),
                      p.fastballKmh);
    } else {
        const int con = (p.Bat(domain::BatAttr::ConL) + p.Bat(domain::BatAttr::ConR)) / 2;
        const int pow = (p.Bat(domain::BatAttr::PowL) + p.Bat(domain::BatAttr::PowR)) / 2;
        const char* side = p.bats == domain::BatSide::Left ? "좌" : (p.bats == domain::BatSide::Switch ? "양" : "우");
        std::snprintf(buf, sizeof(buf), "%s  %s타  컨택 %d 파워 %d 선구 %d 주력 %d", p.nameKo.c_str(), side, con, pow,
                      p.Bat(domain::BatAttr::Eye), p.Bat(domain::BatAttr::Spd));
    }
    return buf;
}

bool PlayApp::UserSide(int side) const
{
    return mySide == 2 || (mySide == side);
}

// ------------------------------------------------------------------ 프레임

bool PlayApp::Frame()
{
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::Begin("main", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoSavedSettings);
    if (!loaded) {
        ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "시작할 수 없습니다: %s", loadError.c_str());
        ImGui::TextUnformatted("kbu_play.exe 는 프로젝트 폴더(또는 data 폴더가 있는 곳)에서 실행하세요.");
        if (ImGui::Button("종료")) {
            quit = true;
        }
    } else if (screen == Screen::Title) {
        TitleScreen();
    } else if (screen == Screen::Setup) {
        SetupScreen();
    } else if (screen == Screen::NewFranchise) {
        NewFranchiseScreen();
    } else if (screen == Screen::Franchise) {
        PollLive();
        if (screen == Screen::Franchise) {
            FranchiseScreen();
        }
    } else {
        PumpGame();
        AdvanceDisplay();
        ScenarioTick();
        GameScreen();
    }
    ImGui::End();
    if (opt.scenario == "live" && Now() > 90.0) {
        shotReady = true; // 진단용: 90초 안에 끝나지 않으면 그 시점 화면
    }
    return !quit;
}

// ------------------------------------------------------------------ 경기 설정

void PlayApp::SetupScreen()
{
    if (opt.bigFont != nullptr) {
        ImGui::PushFont(opt.bigFont);
    }
    ImGui::TextUnformatted("KBO BASEBALL UNIVERSE — 경기 설정");
    if (opt.bigFont != nullptr) {
        ImGui::PopFont();
    }
    if (opt.warp) {
        ImGui::TextColored(ImVec4(0.9f, 0.8f, 0.4f, 1), "GPU 가 없어 소프트웨어 렌더러로 동작 중입니다 (원격 데스크톱에서는 입력 지연이 있을 수 있습니다).");
    }
    ImGui::Separator();
    auto teamCombo = [&](const char* label, int& idx) {
        const std::string cur = Pk().GetTeam(teams[static_cast<std::size_t>(idx)]).nameKo;
        if (ImGui::BeginCombo(label, cur.c_str())) {
            for (std::size_t i = 0; i < teams.size(); ++i) {
                const bool sel = static_cast<int>(i) == idx;
                if (ImGui::Selectable(Pk().GetTeam(teams[i]).nameKo.c_str(), sel)) {
                    idx = static_cast<int>(i);
                }
            }
            ImGui::EndCombo();
        }
    };
    ImGui::SetNextItemWidth(260);
    teamCombo("원정 팀", awayIdx);
    ImGui::SetNextItemWidth(260);
    teamCombo("홈 팀", homeIdx);
    if (awayIdx == homeIdx) {
        ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "원정·홈 팀이 같습니다");
    }
    ImGui::Spacing();
    ImGui::TextUnformatted("내가 맡을 팀");
    ImGui::RadioButton("원정", &mySide, 0);
    ImGui::SameLine();
    ImGui::RadioButton("홈", &mySide, 1);
    ImGui::SameLine();
    ImGui::RadioButton("양 팀", &mySide, 2);
    ImGui::SameLine();
    ImGui::RadioButton("관전만", &mySide, 3);
    if (mySide != 3) {
        ImGui::TextUnformatted("직접 할 것");
        ImGui::Checkbox("투구", &ctlPitch);
        ImGui::SameLine();
        ImGui::Checkbox("타격", &ctlBat);
        ImGui::SameLine();
        ImGui::Checkbox("작전 (교체·대타·번트·도루·수비 대형)", &ctlTactics);
        ImGui::SameLine();
        ImGui::Checkbox("주루 (추가 진루·태그업)", &ctlRunning);
        ImGui::Checkbox("주요 상황만 직접 투구·타격 (득점권, 7회 이후 3점 차 이내)", &clutchOnly);
        ImGui::Spacing();
        ControlKindRadios(false);
        ImGui::SetNextItemWidth(200);
        ImGui::Combo("타격 시 공 속도", &slowIdx, kSlowLabels, 3);
    }
    ImGui::Spacing();
    int sp = static_cast<int>(speed);
    ImGui::TextUnformatted("관전 속도");
    ImGui::RadioButton("투구별", &sp, 0);
    ImGui::SameLine();
    ImGui::RadioButton("타석별", &sp, 1);
    ImGui::SameLine();
    ImGui::RadioButton("즉시", &sp, 2);
    speed = static_cast<Speed>(sp);
    ImGui::SetNextItemWidth(200);
    ImGui::InputScalar("시드", ImGuiDataType_U64, &seed);
    ImGui::Spacing();
    ImGui::BeginDisabled(awayIdx == homeIdx);
    if (ImGui::Button("경기 시작", ImVec2(200, 44))) {
        StartGame();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("첫 화면으로", ImVec2(140, 44))) {
        screen = Screen::Title;
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextUnformatted("조작");
    ImGui::BulletText("투구 구종 키: W A S D Z X C (레퍼토리 순서), F = 전력 투구, R = AI 추천대로");
    ImGui::BulletText("  미터: 존 클릭 = 목표, 스페이스 = 미터 (2단계: 시작·멈춤 / 3단계: 시작·파워·정확도)");
    ImGui::BulletText("  핀포인트: 존 클릭 = 목표, 스페이스 = 시작, 조준 원이 가장 작을 때 스페이스");
    ImGui::BulletText("  클래식: 마우스를 존 위에 두고 구종 키를 누르면 바로 던짐");
    ImGui::BulletText("타격: F = 번트 (마우스 왼쪽 = 3루 쪽, 가운데 = 투수 앞, 오른쪽 = 1루 쪽), R = AI 대로");
    ImGui::BulletText("  타이밍만: 1 일반 / 2 컨택 / 3 파워, 공이 올 때 스페이스");
    ImGui::BulletText("  커서 타격: 마우스로 공을 따라가며 A = 파워 히트, S = 일반 히트, D = 컨택 히트");
    ImGui::BulletText("  존 타격: ← 왼쪽 / ↑ 가운데 / → 오른쪽 칸을 노리고 스페이스 (1/2/3 스윙 종류)");
    ImGui::BulletText("작전은 오른쪽 '작전' 창에서 미리 지시합니다. AI 가 교체·번트·고의4구를 하려 할 때는 화면이 물어봅니다.");
    ImGui::BulletText("P = 일시정지, 남은 경기 위임 버튼으로 언제든 AI 에게 넘길 수 있습니다.");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextUnformatted("조작 방식 비교 기록 (직접 해 본 투구·스윙, 지난 실행 포함)");
    InputStatsPanel();
    if (opt.scenario == "setup" && Now() > 0.5) {
        shotReady = true;
    }
}

void PlayApp::StartGame()
{
    setup = GameSetup{};
    setup.seed = seed;
    setup.away.team = teams[static_cast<std::size_t>(awayIdx)];
    setup.home.team = teams[static_cast<std::size_t>(homeIdx)];
    ControlConfig ctl;
    for (int side = 0; side < 2; ++side) {
        const bool mine = mySide != 3 && UserSide(side);
        const auto s = static_cast<std::size_t>(side);
        ctl.pitching[s] = mine && ctlPitch;
        ctl.batting[s] = mine && ctlBat;
        ctl.tactics[s] = mine && ctlTactics;
        ctl.running[s] = mine && ctlRunning;
    }
    ctl.clutchOnly = clutchOnly;
    ctl.pace = true;
    ResetDisplay();
    liveGame = false;
    packPtr = &ownPack;
    game = std::make_unique<InteractiveGame>(Pk(), ruleSet, *model, params);
    if (auto st = game->Start(setup, ctl); !st) {
        loadError = st.GetError().message;
        loaded = false;
        return;
    }
    screen = Screen::Game;
}

void PlayApp::ResetDisplay()
{
    events.clear();
    shown = 0;
    nextShowAt = 0.0;
    paused = false;
    box = BoxScore{};
    logText.clear();
    derivedDirty = true;
    snap = EventSnapshot{};
    lastState.reset();
    paPitches.clear();
    flightPitch.reset();
    lastBall.reset();
    lastResult.clear();
    req.reset();
    uiSeq = 0;
    finished = false;
    summaryText.clear();
    meter = MeterPhase::Idle;
    swing = SwingPhase::Ready;
}

// ------------------------------------------------------------------ 진행

void PlayApp::PumpGame()
{
    auto batch = game->TakeEvents();
    events.insert(events.end(), batch.begin(), batch.end());
    req = game->Pending();
    if (req && req->seq != uiSeq) {
        uiSeq = req->seq;
        lastState = req->state;
        if (req->kind == RequestKind::Pitch) {
            pickArsenal = req->pitch.suggestion.arsenalIndex;
            targetX = req->pitch.suggestion.targetX;
            targetZ = req->pitch.suggestion.targetZ;
            fullEffort = false;
            meter = MeterPhase::Idle;
        } else if (req->kind == RequestKind::Swing) {
            swing = SwingPhase::Windup;
            swingType = 0;
            releaseAt = -1.0; // 화면이 따라잡은 뒤 시작
        } else if (req->kind == RequestKind::Pitching) {
            pickPitcher = 0;
        } else if (req->kind == RequestKind::Sub) {
            pickBench = 0;
        }
    }
    // 타석 시작 동기화: 화면이 따라잡고 일시정지가 아니면 진행
    if (req && req->kind == RequestKind::PaStart && CaughtUp() && !paused && Now() >= nextShowAt) {
        (void)game->SubmitAi(req->seq);
        req.reset();
    }
    if (game->Finished() && !finished) {
        game->Wait();
        auto rest = game->TakeEvents();
        events.insert(events.end(), rest.begin(), rest.end());
        finished = true;
        auto sum = game->Summary();
        if (!sum) {
            summaryText = "시뮬레이션 오류: " + sum.GetError().message;
        }
    }
}

double PlayApp::EventCost(const GameEvent& e) const
{
    if (speed == Speed::Instant) {
        return 0.0;
    }
    if (speed == Speed::PerPa) {
        switch (e.type) {
        case EventType::PlateAppearanceEnd: return 0.7;
        case EventType::InningStart: return 0.6;
        default: return 0.0;
        }
    }
    switch (e.type) {
    case EventType::PitchThrown: return flightPitch ? flightDur + 0.15 : 0.1;
    case EventType::PitchResult: return 0.55;
    case EventType::PlateAppearanceEnd: return 1.0;
    case EventType::InningStart: return 1.2;
    case EventType::RunnerAdvance:
    case EventType::Out:
    case EventType::Run: return 0.25;
    case EventType::Substitution: return 0.8;
    default: return 0.05;
    }
}

void PlayApp::OnDisplayed(const GameEvent& e)
{
    snap = e.snap;
    RecordInputResult(e);
    switch (e.type) {
    case EventType::PitchThrown: {
        const auto& d = std::get<PitchThrownData>(e.data);
        if (!paPitches.empty() && paPitches.back().call == -2) { // 직전 타석이 끝났으면 새 타석
            paPitches.clear();
        }
        paPitches.push_back(PitchMark{d.plateX, d.plateZ, -1, static_cast<int>(paPitches.size()) + 1});
        // 사람이 방금 타격한 공은 이미 날아가는 모습을 보여 줬다
        const bool userSwing = req && req->kind == RequestKind::Swing;
        if (speed == Speed::PerPitch && !userSwing) {
            flightPitch = d;
            flightStart = Now();
            flightDur = PitchFlightMs(d.speedKmh) / 1000.0 * 1.3;
        } else {
            flightPitch.reset();
        }
        lastBall.reset();
        break;
    }
    case EventType::PitchResult: {
        const auto& d = std::get<PitchResultData>(e.data);
        for (auto it = paPitches.rbegin(); it != paPitches.rend(); ++it) {
            if (it->call == -1) {
                it->call = static_cast<int>(d.call);
                break;
            }
        }
        lastZoneTop = d.zoneTopCm;
        lastZoneBottom = d.zoneBottomCm;
        lastResult = CallText(d.call);
        break;
    }
    case EventType::BattedBall: lastBall = std::get<BattedBallData>(e.data); break;
    case EventType::PlateAppearanceEnd: {
        const auto& d = std::get<PlateAppearanceEndData>(e.data);
        lastResult = PlayerName(d.batter) + " — " + ResultText(d.result);
        if (d.rbi > 0) {
            lastResult += " (" + std::to_string(d.rbi) + "타점)";
        }
        if (!paPitches.empty()) {
            paPitches.push_back(PitchMark{0, 0, -2, 0}); // 타석 끝 표시
        }
        break;
    }
    case EventType::InningStart:
        lastResult = std::to_string(e.snap.inning) + "회" + (e.snap.half == Half::Top ? "초" : "말") + " 시작";
        paPitches.clear();
        lastBall.reset();
        break;
    default: break;
    }
}

void PlayApp::AdvanceDisplay()
{
    if (paused) {
        return;
    }
    bool changed = false;
    while (shown < events.size() && Now() >= nextShowAt) {
        const GameEvent& e = events[shown++];
        OnDisplayed(e);
        nextShowAt = Now() + EventCost(e);
        changed = true;
        if (speed != Speed::Instant && nextShowAt > Now()) {
            break;
        }
    }
    if (changed) {
        derivedDirty = true;
    }
    if (derivedDirty) {
        RebuildDerived();
    }
}

void PlayApp::RebuildDerived()
{
    derivedDirty = false;
    const std::vector<GameEvent> part(events.begin(), events.begin() + static_cast<std::ptrdiff_t>(shown));
    box = BuildBoxScore(part);
    logText = RenderTextLog(Pk(), part);
}

// ------------------------------------------------------------------ 경기 화면

void PlayApp::GameScreen()
{
    if (ImGui::IsKeyPressed(ImGuiKey_P, false) && !ImGui::GetIO().WantTextInput) {
        paused = !paused;
    }
    Scoreboard();
    const float avail = ImGui::GetContentRegionAvail().y;
    const float leftW = 470.0f;
    const float midW = 470.0f;
    ImGui::BeginChild("left", ImVec2(leftW, avail), ImGuiChildFlags_Borders);
    ZoneView(ImVec2(leftW - 20.0f, 380.0f));
    ControlPanel();
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("mid", ImVec2(midW, avail), ImGuiChildFlags_Borders);
    FieldView(ImVec2(midW - 20.0f, 300.0f));
    TacticsPanel();
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("right", ImVec2(0, avail), ImGuiChildFlags_Borders);
    if (finished && CaughtUp()) {
        EndOfGame();
    } else {
        LogView(ImGui::GetContentRegionAvail());
    }
    ImGui::EndChild();
}

void PlayApp::Scoreboard()
{
    ImGui::BeginChild("score", ImVec2(0, 118), ImGuiChildFlags_Borders);
    const int innings = std::max(9, std::max(static_cast<int>(box.teams[0].lineScore.size()),
                                             static_cast<int>(box.teams[1].lineScore.size())));
    if (ImGui::BeginTable("line", innings + 4, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit,
                          ImVec2(760, 0))) {
        ImGui::TableSetupColumn("팀", ImGuiTableColumnFlags_WidthFixed, 110);
        for (int i = 0; i < innings; ++i) {
            ImGui::TableSetupColumn(std::to_string(i + 1).c_str(), ImGuiTableColumnFlags_WidthFixed, 30);
        }
        ImGui::TableSetupColumn("R", ImGuiTableColumnFlags_WidthFixed, 34);
        ImGui::TableSetupColumn("H", ImGuiTableColumnFlags_WidthFixed, 34);
        ImGui::TableSetupColumn("E", ImGuiTableColumnFlags_WidthFixed, 34);
        ImGui::TableHeadersRow();
        for (int side = 0; side < 2; ++side) {
            const TeamBox& tb = box.teams[static_cast<std::size_t>(side)];
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (UserSide(side) && mySide != 3) {
                ImGui::TextColored(ImVec4(0.5f, 0.85f, 1.0f, 1), "%s ★", TeamName(side).c_str());
            } else {
                ImGui::TextUnformatted(TeamName(side).c_str());
            }
            for (int i = 0; i < innings; ++i) {
                ImGui::TableNextColumn();
                if (static_cast<std::size_t>(i) < tb.lineScore.size()) {
                    ImGui::Text("%d", tb.lineScore[static_cast<std::size_t>(i)]);
                }
            }
            ImGui::TableNextColumn();
            ImGui::Text("%d", side == kAway ? snap.scoreAway : snap.scoreHome);
            ImGui::TableNextColumn();
            ImGui::Text("%d", tb.hits);
            ImGui::TableNextColumn();
            ImGui::Text("%d", tb.errors);
        }
        ImGui::EndTable();
    }
    ImGui::SameLine(800);
    ImGui::BeginGroup();
    if (opt.bigFont != nullptr) {
        ImGui::PushFont(opt.bigFont);
    }
    ImGui::Text("%d회%s", snap.inning, snap.half == Half::Top ? "초" : "말");
    if (opt.bigFont != nullptr) {
        ImGui::PopFont();
    }
    // 아웃·볼카운트 점
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    auto dots = [&](const char* label, int n, int max, ImU32 on, float y) {
        dl->AddText(ImVec2(p.x, p.y + y), Col(220, 220, 220), label);
        for (int i = 0; i < max; ++i) {
            dl->AddCircleFilled(ImVec2(p.x + 28.0f + F(i) * 20.0f, p.y + y + 10.0f), 7.0f, i < n ? on : Col(60, 60, 60));
        }
    };
    dots("B", snap.balls, 3, Col(90, 200, 110), 0.0f);
    dots("S", snap.strikes, 2, Col(235, 200, 70), 22.0f);
    dots("O", snap.outs, 2, Col(230, 80, 70), 44.0f);
    ImGui::Dummy(ImVec2(110, 66));
    ImGui::EndGroup();
    ImGui::SameLine(980);
    ImGui::BeginGroup();
    ImGui::Text("타자  %s", PlayerLine(snap.batter).c_str());
    if (const BatterLine* bl = box.FindBatter(snap.batter)) {
        ImGui::TextDisabled("      오늘 %d타수 %d안타 %d타점", bl->ab, bl->h, bl->rbi);
    } else {
        ImGui::TextDisabled(" ");
    }
    ImGui::Text("투수  %s", PlayerLine(snap.pitcher).c_str());
    if (const PitcherLine* pl = box.FindPitcher(snap.pitcher)) {
        ImGui::TextDisabled("      오늘 %d.%d이닝 %d구 %d실점 %d삼진", pl->outs / 3, pl->outs % 3, pl->pitches, pl->r, pl->so);
    }
    ImGui::EndGroup();
    ImGui::EndChild();
}

void PlayApp::ZoneView(ImVec2 size)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("zone", size);
    zoneOx = o.x;
    zoneOy = o.y;
    zoneW = size.x;
    zoneH = size.y;
    const bool hovered = ImGui::IsItemHovered();
    const bool clicked = ImGui::IsItemClicked();
    dl->AddRectFilled(o, ImVec2(o.x + size.x, o.y + size.y), Col(24, 34, 30));
    // 좌표: 포수 시점 x -70~70cm, z 0~180cm
    const double xr = 70.0;
    const double zTop = 180.0;
    auto toScreen = [&](double x, double z) {
        return ImVec2(o.x + F((x + xr) / (2.0 * xr)) * size.x, o.y + F(1.0 - z / zTop) * size.y);
    };
    auto fromScreen = [&](ImVec2 s, double& x, double& z) {
        x = (static_cast<double>(s.x - o.x) / size.x) * 2.0 * xr - xr;
        z = (1.0 - static_cast<double>(s.y - o.y) / size.y) * zTop;
    };
    double zt = lastZoneTop;
    double zb = lastZoneBottom;
    double hw = 23.0;
    if (req && req->kind == RequestKind::Pitch) {
        zt = req->pitch.zone.topCm;
        zb = req->pitch.zone.bottomCm;
        hw = req->pitch.zone.halfWidthCm;
    } else if (req && req->kind == RequestKind::Swing) {
        zt = req->swing.zone.topCm;
        zb = req->swing.zone.bottomCm;
        hw = req->swing.zone.halfWidthCm;
    }
    if (zt <= zb) {
        zt = 105.0;
        zb = 50.0;
    }
    // 타자 위치 (우타자 = 포수 시점 왼쪽)
    if (snap.batter.IsValid()) {
        const auto& b = Pk().GetPlayer(snap.batter);
        bool left = b.bats == domain::BatSide::Left;
        if (b.bats == domain::BatSide::Switch && snap.pitcher.IsValid()) {
            left = Pk().GetPlayer(snap.pitcher).throws == domain::Hand::Right;
        }
        const double bx = left ? 52.0 : -52.0;
        dl->AddRectFilled(toScreen(bx - 9.0, 150.0), toScreen(bx + 9.0, 0.0), Col(55, 70, 64));
        dl->AddText(toScreen(bx - 8.0, 165.0), Col(180, 190, 185), left ? "좌타" : "우타");
    }
    // 스트라이크존 9칸
    const ImVec2 z0 = toScreen(-hw, zt);
    const ImVec2 z1 = toScreen(hw, zb);
    dl->AddRect(z0, z1, Col(235, 235, 235), 0.0f, 0, 2.0f);
    for (int i = 1; i < 3; ++i) {
        const float fx = z0.x + (z1.x - z0.x) * F(i) / 3.0f;
        const float fy = z0.y + (z1.y - z0.y) * F(i) / 3.0f;
        dl->AddLine(ImVec2(fx, z0.y), ImVec2(fx, z1.y), Col(120, 120, 120));
        dl->AddLine(ImVec2(z0.x, fy), ImVec2(z1.x, fy), Col(120, 120, 120));
    }
    // 홈플레이트
    const ImVec2 hp = toScreen(0.0, 8.0);
    dl->AddTriangleFilled(ImVec2(hp.x - 40, hp.y), ImVec2(hp.x + 40, hp.y), ImVec2(hp.x, hp.y + 14), Col(220, 220, 220));
    // 이번 타석 투구
    for (const auto& m : paPitches) {
        if (m.call == -2) {
            continue;
        }
        const ImVec2 c = toScreen(m.x, m.z);
        dl->AddCircleFilled(c, 11.0f, m.call < 0 ? Col(200, 200, 200) : CallColor(m.call));
        char n[8];
        std::snprintf(n, sizeof(n), "%d", m.n);
        dl->AddText(ImVec2(c.x - 4, c.y - 9), Col(15, 15, 15), n);
    }
    const double now = Now();
    // 날아가는 공 (관전)
    if (flightPitch && now - flightStart < flightDur) {
        const double t = std::clamp((now - flightStart) / flightDur, 0.0, 1.0);
        const double x = flightPitch->plateX * t;
        const double z = 150.0 + (flightPitch->plateZ - 150.0) * t;
        dl->AddCircleFilled(toScreen(x, z), F(4.0 + 9.0 * t * t), Col(250, 250, 250));
    }
    // 직접 투구: 목표 설정
    if (req && req->kind == RequestKind::Pitch && CaughtUp()) {
        // 클래식은 마우스를 따라가고, 나머지는 클릭으로 목표를 정한다
        if (meter == MeterPhase::Idle && ((pitchKind == 3 && hovered) || clicked)) {
            fromScreen(ImGui::GetIO().MousePos, targetX, targetZ);
            targetX = std::clamp(targetX, -60.0, 60.0);
            targetZ = std::clamp(targetZ, 5.0, 170.0);
        }
        const ImVec2 t = toScreen(targetX, targetZ);
        dl->AddCircle(t, 14.0f, Col(80, 200, 255), 24, 2.5f);
        dl->AddLine(ImVec2(t.x - 18, t.y), ImVec2(t.x + 18, t.y), Col(80, 200, 255));
        dl->AddLine(ImVec2(t.x, t.y - 18), ImVec2(t.x, t.y + 18), Col(80, 200, 255));
        if (pitchKind == 2 && meter == MeterPhase::Power) {
            // 핀포인트 조준 원: 크기가 줄었다 커지며, 클수록 흔들린다
            const double period = fullEffort ? 0.85 : 1.15;
            const double ph = std::clamp((now - meterT0) / period, 0.0, 1.0);
            const double rc = PinRadius(ph);
            const double wob = (rc - kPinRMinCm) * 0.35;
            const double cx = targetX + wob * std::sin(now * 9.0);
            const double cz = targetZ + wob * std::cos(now * 7.0);
            const ImVec2 c = toScreen(cx, cz);
            const float rpx = F(rc / (2.0 * xr)) * size.x;
            const ImU32 col = PinPhaseQuality(ph) > 0.7 ? Col(90, 230, 120) : Col(255, 190, 70);
            dl->AddCircle(c, rpx, col, 40, 3.0f);
            dl->AddCircleFilled(c, 3.0f, col);
        }
        const ImVec2 s = toScreen(req->pitch.suggestion.targetX, req->pitch.suggestion.targetZ);
        dl->AddCircle(s, 6.0f, Col(255, 255, 255, 120), 16, 1.5f);
    }
    // 직접 타격: 공 비행·커서
    if (req && req->kind == RequestKind::Swing && CaughtUp() && releaseAt > 0.0) {
        const auto& sp = req->swing;
        if (now >= releaseAt && swing != SwingPhase::Done) {
            const double t = std::clamp((now - releaseAt) / (arriveAt - releaseAt), 0.0, 1.15);
            const double x = sp.pitch.plateX * t;
            const double z = 150.0 + (sp.pitch.plateZ - 150.0) * t;
            dl->AddCircleFilled(toScreen(x, z), F(3.0 + 10.0 * t * t), Col(250, 250, 250));
        }
        if (batKind == 1 && hovered) {
            const ImVec2 m = ImGui::GetIO().MousePos;
            dl->AddEllipse(m, ImVec2(26, 16), Col(255, 170, 60), 0.0f, 24, 2.0f);
        }
        if (batKind == 2) {
            // 존 타격: 노리는 3분의 1 칸을 위아래로 길게 표시
            const double cx = ZoneGuessX(zoneGuess, hw);
            const double third = hw * 2.0 / 3.0;
            dl->AddRectFilled(toScreen(cx - third / 2.0, zt + 20.0), toScreen(cx + third / 2.0, zb - 20.0),
                              Col(255, 170, 60, 50));
            dl->AddRect(toScreen(cx - third / 2.0, zt + 20.0), toScreen(cx + third / 2.0, zb - 20.0),
                        Col(255, 170, 60), 0.0f, 0, 2.0f);
        }
    }
    // 결과 문구
    if (!lastResult.empty()) {
        if (opt.bigFont != nullptr) {
            dl->AddText(opt.bigFont, 26.0f, ImVec2(o.x + 10, o.y + 8), Col(255, 255, 255), lastResult.c_str());
        } else {
            dl->AddText(ImVec2(o.x + 10, o.y + 8), Col(255, 255, 255), lastResult.c_str());
        }
    }
    if (paused) {
        dl->AddText(ImVec2(o.x + size.x - 90, o.y + size.y - 24), Col(255, 200, 80), "일시정지");
    }
}

void PlayApp::FieldView(ImVec2 size)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetCursorScreenPos();
    ImGui::Dummy(size);
    dl->AddRectFilled(o, ImVec2(o.x + size.x, o.y + size.y), Col(20, 60, 32));
    const float scale = size.y / 130.0f; // m → px
    const ImVec2 home(o.x + size.x * 0.5f, o.y + size.y - 14.0f);
    auto P = [&](double x, double y) { return ImVec2(home.x + F(x) * scale, home.y - F(y) * scale); };
    // 외야 펜스
    dl->PathArcTo(home, 118.0f * scale, -3.14159f * 0.75f, -3.14159f * 0.25f, 40);
    dl->PathStroke(Col(200, 200, 160), 0, 2.0f);
    dl->AddLine(home, P(-83.4, 83.4), Col(230, 230, 230));
    dl->AddLine(home, P(83.4, 83.4), Col(230, 230, 230));
    // 내야
    const double b = 19.4;
    dl->AddQuadFilled(home, P(b, b), P(0, 2 * b), P(-b, b), Col(150, 110, 70));
    const std::array<ImVec2, 3> bases = {P(b, b), P(0, 2 * b), P(-b, b)};
    for (std::size_t i = 0; i < 3; ++i) {
        const bool on = snap.bases[i].IsValid();
        const ImVec2 c = bases[i];
        dl->AddQuadFilled(ImVec2(c.x, c.y - 9), ImVec2(c.x + 9, c.y), ImVec2(c.x, c.y + 9), ImVec2(c.x - 9, c.y),
                          on ? Col(255, 210, 60) : Col(235, 235, 235));
        if (on) {
            const std::string n = PlayerName(snap.bases[i]);
            dl->AddText(ImVec2(c.x + (i == 2 ? -70.0f : 12.0f), c.y - 22.0f), Col(255, 230, 140), n.c_str());
        }
    }
    dl->AddCircleFilled(P(0, 18.4), 5.0f, Col(200, 160, 120));
    // 마지막 타구
    if (lastBall) {
        const ImVec2 c = P(lastBall->landingX / 100.0, lastBall->landingY / 100.0); // cm → m
        dl->AddLine(home, c, Col(255, 255, 255, 90), 1.5f);
        dl->AddCircleFilled(c, 6.0f, Col(255, 255, 255));
        char buf[96];
        std::snprintf(buf, sizeof(buf), "타구 %.0fkm/h  각도 %.0f°", lastBall->exitVeloKmh, lastBall->launchAngleDeg);
        dl->AddText(ImVec2(o.x + 8, o.y + 6), Col(230, 230, 230), buf);
    }
}

void PlayApp::LogView(ImVec2 size)
{
    ImGui::TextUnformatted("중계");
    ImGui::BeginChild("log", ImVec2(size.x, size.y - 30.0f), ImGuiChildFlags_None);
    ImGui::TextWrapped("%s", logText.c_str());
    if (derivedDirty || ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 40.0f) {
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
}

// ------------------------------------------------------------------ 조작 창

void PlayApp::ControlPanel()
{
    ImGui::Separator();
    // 진행 버튼
    int sp = static_cast<int>(speed);
    ImGui::RadioButton("투구별", &sp, 0);
    ImGui::SameLine();
    ImGui::RadioButton("타석별", &sp, 1);
    ImGui::SameLine();
    ImGui::RadioButton("즉시", &sp, 2);
    speed = static_cast<Speed>(sp);
    ImGui::SameLine();
    ImGui::Checkbox("일시정지(P)", &paused);
    if (!finished) {
        if (ImGui::Button("남은 경기 AI 에게 맡기기")) {
            game->DelegateAll();
            speed = Speed::Instant;
        }
        ImGui::SameLine();
    }
    if (!liveGame && ImGui::Button("설정 화면으로")) {
        game.reset();
        screen = Screen::Setup;
        return;
    }
    if (liveGame) {
        ImGui::TextDisabled("구단 운영 경기");
    }
    ImGui::Separator();
    if (ImGui::CollapsingHeader("조작 방식 바꾸기·비교 기록")) {
        if (meter == MeterPhase::Idle) {
            ControlKindRadios(true);
        } else {
            ImGui::TextDisabled("투구 중에는 방식을 바꿀 수 없습니다");
        }
        InputStatsPanel();
    }
    if (!req || !CaughtUp()) {
        ImGui::TextDisabled(finished ? "경기 종료" : "진행 중…");
        return;
    }
    switch (req->kind) {
    case RequestKind::Pitch: PitchControls(*req); break;
    case RequestKind::Swing: SwingControls(*req); break;
    case RequestKind::Pitching: PitchingControls(*req); break;
    case RequestKind::Sub: SubControls(*req); break;
    case RequestKind::IntentionalWalk:
    case RequestKind::Bunt:
    case RequestKind::Advance: FlagControls(*req); break;
    case RequestKind::PaStart: ImGui::TextDisabled(paused ? "일시정지 — 작전을 넣고 P 로 계속" : "진행 중…"); break;
    }
}

void PlayApp::PitchControls(const DecisionRequest& r)
{
    const PitchPrompt& p = r.pitch;
    ImGui::TextColored(ImVec4(0.5f, 0.85f, 1, 1), "투구 — %s 상대", PlayerName(p.batter).c_str());
    ImGui::Text("피로 %.0f%%", p.fatigue * 100.0);
    const double now = Now();
    auto submit = [&](double q) {
        HumanPitch h;
        h.decision = p.suggestion;
        h.decision.arsenalIndex = static_cast<std::uint16_t>(pickArsenal);
        h.decision.targetX = targetX;
        h.decision.targetZ = targetZ;
        h.input.meterQuality = std::clamp(q, 0.0, 1.0);
        h.input.fullEffort = fullEffort;
        meterQuality = h.input.meterQuality;
        meter = MeterPhase::Done;
        pendingUserPitch = pitchKind;
        pendingQuality = meterQuality;
        (void)game->SubmitPitch(r.seq, h);
    };

    // 구종: W A S D Z X C. 클래식은 키를 누르는 즉시 마우스 위치로 던진다.
    const std::size_t nArs = std::min(p.arsenal.size(), kPitchKeyCount);
    for (std::size_t i = 0; i < nArs; ++i) {
        const auto& def = Pk().pitchTypes[p.arsenal[i].typeIndex];
        char label[96];
        std::snprintf(label, sizeof(label), "%s %s %.0f%s", kPitchKeyNames[i], def.nameKo.c_str(),
                      p.fastballKmh * def.veloRatio, i == p.suggestion.arsenalIndex ? " *" : "");
        if (i % 3 != 0) {
            ImGui::SameLine();
        }
        if (ImGui::RadioButton(label, pickArsenal == static_cast<int>(i)) && meter == MeterPhase::Idle) {
            pickArsenal = static_cast<int>(i);
        }
        if (meter == MeterPhase::Idle && ImGui::IsKeyPressed(kPitchKeys[i], false)) {
            pickArsenal = static_cast<int>(i);
            if (pitchKind == 3) {
                submit(params.inputMeterRefQuality); // 클래식: 입력 실력 요소 없음 (능력치대로)
                return;
            }
        }
    }
    if (meter == MeterPhase::Idle && ImGui::IsKeyPressed(ImGuiKey_F, false)) {
        fullEffort = !fullEffort;
    }
    ImGui::Checkbox("전력 투구 (F)", &fullEffort);
    ImGui::SameLine();
    ImGui::TextDisabled("* = AI 추천, 흰 원 = 추천 목표");

    const bool space = ImGui::IsKeyPressed(ImGuiKey_Space, false);
    if (pitchKind == 3) {
        HintWrapped("클래식: 스트라이크존 위에서 마우스로 목표를 옮기고 구종 키(W A S D Z X C)를 누르면 바로 던집니다");
    } else if (pitchKind == 2) {
        // 핀포인트: 목표 위 조준 원이 크게 → 작게 → 크게. 가장 작을 때 스페이스.
        const double period = fullEffort ? 0.85 : 1.15;
        if (meter == MeterPhase::Idle && space) {
            meter = MeterPhase::Power;
            meterT0 = now;
        } else if (meter == MeterPhase::Power) {
            const double t = (now - meterT0) / period;
            if (space || t >= 1.0) {
                submit(space ? PinPhaseQuality(std::min(t, 1.0)) : 0.0);
            }
        }
        HintWrapped("핀포인트: 존 클릭 = 목표 → 구종 키 → 스페이스로 시작 → 조준 원이 가장 작을 때(초록) 스페이스");
    } else {
        // 미터 (2단계·3단계)
        const double period = fullEffort ? 0.8 : 1.05;
        const double sweet = 0.85;
        double pos = 0.0;
        if (meter == MeterPhase::Power || meter == MeterPhase::Start) {
            pos = std::min(1.0, (now - meterT0) / period);
        } else if (meter == MeterPhase::Accuracy) {
            pos = std::max(0.0, meterPower - (now - meterT0) / period);
        }
        if (meter == MeterPhase::Idle && space) {
            meter = MeterPhase::Power;
            meterT0 = now;
        } else if (meter == MeterPhase::Power) {
            if (space || pos >= 1.0) {
                const double hit = space ? pos : 1.0;
                if (pitchKind == 0) {
                    submit(space ? 1.0 - std::abs(hit - sweet) / 0.35 : 0.05);
                } else {
                    meterPower = hit;
                    meter = MeterPhase::Accuracy;
                    meterT0 = now;
                }
            }
        } else if (meter == MeterPhase::Accuracy) {
            if (space || pos <= 0.0) {
                const double acc = space ? 1.0 - std::abs(pos - 0.08) / 0.2 : 0.0;
                const double pow = 1.0 - std::abs(meterPower - sweet) / 0.35;
                submit(0.5 * std::clamp(pow, 0.0, 1.0) + 0.5 * std::clamp(acc, 0.0, 1.0));
            }
        }
        // 미터 그리기
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 o = ImGui::GetCursorScreenPos();
        const float w = 420.0f;
        ImGui::Dummy(ImVec2(w, 30));
        dl->AddRectFilled(o, ImVec2(o.x + w, o.y + 24), Col(45, 45, 45), 4.0f);
        const float sx = o.x + w * F(sweet);
        const float sw = w * 0.35f * (pitchKind == 0 ? 0.25f : 0.2f);
        dl->AddRectFilled(ImVec2(sx - sw, o.y), ImVec2(sx + sw, o.y + 24), Col(70, 160, 90, 160));
        if (pitchKind == 1) {
            const float ax = o.x + w * 0.08f;
            dl->AddRectFilled(ImVec2(ax - 10, o.y), ImVec2(ax + 10, o.y + 24), Col(70, 120, 200, 160));
        }
        if (meter != MeterPhase::Idle && meter != MeterPhase::Done) {
            const float mx = o.x + w * F(pos);
            dl->AddRectFilled(ImVec2(o.x, o.y + 6), ImVec2(mx, o.y + 18), fullEffort ? Col(240, 110, 60) : Col(240, 220, 90));
            dl->AddLine(ImVec2(mx, o.y - 2), ImVec2(mx, o.y + 26), Col(255, 255, 255), 2.0f);
        }
        if (pitchKind == 1 && meter == MeterPhase::Accuracy) {
            dl->AddLine(ImVec2(o.x + w * F(meterPower), o.y), ImVec2(o.x + w * F(meterPower), o.y + 24), Col(255, 120, 80), 2.0f);
        }
        ImGui::TextDisabled(pitchKind == 0 ? "스페이스: 시작 → 초록 칸에서 멈춤" : "스페이스: 시작 → 초록 칸(파워) → 파란 칸(정확도)");
    }
    if (meter == MeterPhase::Idle) {
        if (ImGui::Button("AI 추천대로 던지기 (R)") || ImGui::IsKeyPressed(ImGuiKey_R, false)) {
            (void)game->SubmitAi(r.seq);
        }
    }
}

void PlayApp::SwingControls(const DecisionRequest& r)
{
    const SwingPrompt& p = r.swing;
    const double now = Now();
    const double slow = mySide == 3 ? 1.0 : kSlowFactor[slowIdx];
    if (releaseAt < 0.0) {
        releaseAt = now + 0.9;
        arriveAt = releaseAt + p.flightMs / 1000.0 * slow;
        swing = SwingPhase::Windup;
    }
    if (swing == SwingPhase::Windup && now >= releaseAt) {
        swing = SwingPhase::Flight;
    }
    ImGui::TextColored(ImVec4(1, 0.8f, 0.5f, 1), "타격 — %s 상대", PlayerName(p.pitcher).c_str());
    if (batKind == 1) {
        HintWrapped("커서 타격: 마우스로 공 위치를 따라가며  A = 파워 히트,  S = 일반 히트,  D = 컨택 히트");
    } else {
        const char* types[] = {"일반 (1)", "컨택 (2)", "파워 (3)"};
        for (int i = 0; i < 3; ++i) {
            if (i > 0) {
                ImGui::SameLine();
            }
            if (ImGui::RadioButton(types[i], swingType == i)) {
                swingType = i;
            }
            if (ImGui::IsKeyPressed(static_cast<ImGuiKey>(ImGuiKey_1 + i), false)) {
                swingType = i;
            }
        }
    }
    if (batKind == 2) {
        const char* zn[] = {"왼쪽 (←)", "가운데 (↑)", "오른쪽 (→)"};
        ImGui::TextUnformatted("노리는 존:");
        for (int i = 0; i < 3; ++i) {
            ImGui::SameLine();
            if (ImGui::RadioButton(zn[i], zoneGuess == i) && swing != SwingPhase::Done) {
                zoneGuess = i;
            }
        }
        if (swing != SwingPhase::Done) {
            if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false)) {
                zoneGuess = 0;
            } else if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, false) || ImGui::IsKeyPressed(ImGuiKey_DownArrow, false)) {
                zoneGuess = 1;
            } else if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false)) {
                zoneGuess = 2;
            }
        }
    }
    // 번트 방향: 마우스가 스트라이크존 화면의 왼쪽(3루 쪽)·가운데(투수 앞)·오른쪽(1루 쪽)
    const double mouseCm =
        (static_cast<double>(ImGui::GetIO().MousePos.x - zoneOx) / std::max(1.0f, zoneW)) * 140.0 - 70.0;
    const int buntDir = mouseCm < -12.0 ? -1 : (mouseCm > 12.0 ? 1 : 0);
    const char* buntDirName[] = {"3루 쪽", "투수 앞", "1루 쪽"};
    if (p.buntAllowed) {
        ImGui::Text("F = 번트 → %s", buntDirName[buntDir + 1]);
        HintWrapped("번트 방향: 마우스 왼쪽 = 3루 쪽, 가운데 = 투수 앞, 오른쪽 = 1루 쪽");
    } else {
        ImGui::TextDisabled("번트: 1·2루 주자가 있고 3루가 비었을 때만 (F)");
    }
    const char* ai = p.aiChoice == SwingChoice::Bunt ? "번트" : (p.aiChoice == SwingChoice::Swing ? "스윙" : "지켜보기");
    ImGui::TextDisabled("AI 판단: %s   구속 %.0fkm/h", ai, p.pitch.speedKmh);

    auto submit = [&](SwingChoice c, double timingMs) {
        HumanSwing h;
        h.choice = c;
        h.input.type = static_cast<SwingType>(swingType);
        h.input.timingMs = timingMs;
        if (c == SwingChoice::Bunt) {
            h.input.buntDir = buntDir;
        }
        if (batKind == 2 && c == SwingChoice::Swing) {
            // 존 타격: 노린 칸의 가운데와 공의 가로 거리만 본다 (높이는 영향 없음)
            h.input.hasCursor = true;
            h.input.cursorDxCm = std::clamp(ZoneGuessX(zoneGuess, p.zone.halfWidthCm) - p.pitch.plateX, -80.0, 80.0);
            h.input.cursorDzCm = 0.0;
        }
        if (batKind == 1 && c == SwingChoice::Swing) {
            // 커서: 스트라이크존 화면에서의 마우스 위치 (ZoneView 와 같은 좌표계를 쓰기 위해 마지막 클릭 대신 현재 위치)
            const ImVec2 m = ImGui::GetIO().MousePos;
            const double cx = (static_cast<double>(m.x - zoneOx) / zoneW) * 140.0 - 70.0;
            const double cz = (1.0 - static_cast<double>(m.y - zoneOy) / zoneH) * 180.0;
            h.input.hasCursor = true;
            h.input.cursorDxCm = std::clamp(cx - p.pitch.plateX, -80.0, 80.0);
            h.input.cursorDzCm = std::clamp(cz - p.pitch.plateZ, -80.0, 80.0);
        }
        lastTimingMs = timingMs;
        lastSwung = c == SwingChoice::Swing;
        if (lastSwung) {
            pendingUserSwing = batKind;
            pendingTiming = timingMs;
        }
        swing = SwingPhase::Done;
        (void)game->SubmitSwing(r.seq, h);
    };
    if (swing == SwingPhase::Windup || swing == SwingPhase::Flight) {
        // 커서 타격은 A 파워 / S 일반 / D 컨택 키가 곧 스윙 (스페이스 = 일반)
        int hitKey = -1;
        if (batKind == 1) {
            if (ImGui::IsKeyPressed(ImGuiKey_A, false)) {
                hitKey = 2;
            } else if (ImGui::IsKeyPressed(ImGuiKey_S, false)) {
                hitKey = 0;
            } else if (ImGui::IsKeyPressed(ImGuiKey_D, false)) {
                hitKey = 1;
            }
        }
        if (hitKey >= 0) {
            swingType = hitKey;
        }
        if (p.buntAllowed && ImGui::IsKeyPressed(ImGuiKey_F, false)) {
            submit(SwingChoice::Bunt, 0.0);
        } else if (hitKey >= 0 || ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
            submit(SwingChoice::Swing, (now - arriveAt) * 1000.0 / slow);
        } else if (now > arriveAt + 0.25 * slow) {
            submit(SwingChoice::Take, 0.0);
        } else if (ImGui::IsKeyPressed(ImGuiKey_R, false)) {
            (void)game->SubmitAi(r.seq);
            swing = SwingPhase::Done;
        }
    }
    if (swing == SwingPhase::Windup) {
        ImGui::TextUnformatted(batKind == 1 ? "투구 동작…  A 파워 / S 일반 / D 컨택" : "투구 동작…  스페이스 = 스윙");
    } else if (swing == SwingPhase::Flight) {
        ImGui::TextUnformatted(batKind == 1 ? "공이 날아온다! A 파워 / S 일반 / D 컨택" : "공이 날아온다! 스페이스 = 스윙");
    }
    if (lastSwung) {
        ImGui::TextDisabled("직전 스윙 타이밍 %+.0fms (%s)", lastTimingMs,
                            std::abs(lastTimingMs) < 12.0 ? "정타" : (lastTimingMs < 0 ? "빠름" : "늦음"));
    }
}

void PlayApp::PitchingControls(const DecisionRequest& r)
{
    const PitchingPrompt& p = r.pitching;
    ImGui::TextColored(ImVec4(1, 0.7f, 0.5f, 1), "투수 운용 — %s", PlayerName(p.current).c_str());
    ImGui::Text("투구 수 %d, 피로 %.0f%%, 실점 %d", p.pitches, p.fatigue * 100.0, p.runsAllowed);
    if (p.mustChange) {
        ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "부상·퇴장으로 반드시 교체해야 합니다");
    } else if (p.aiChange) {
        ImGui::Text("AI 추천: %s 로 교체", PlayerName(p.aiReliever).c_str());
    } else if (p.aiMoundVisit) {
        ImGui::TextUnformatted("AI 추천: 마운드 방문");
    }
    if (!p.options.empty()) {
        pickPitcher = std::clamp(pickPitcher, 0, static_cast<int>(p.options.size()) - 1);
        const std::string cur = PlayerLine(p.options[static_cast<std::size_t>(pickPitcher)]);
        ImGui::SetNextItemWidth(430);
        if (ImGui::BeginCombo("##rel", cur.c_str())) {
            for (std::size_t i = 0; i < p.options.size(); ++i) {
                if (ImGui::Selectable(PlayerLine(p.options[i]).c_str(), static_cast<int>(i) == pickPitcher)) {
                    pickPitcher = static_cast<int>(i);
                }
            }
            ImGui::EndCombo();
        }
        if (ImGui::Button("이 투수로 교체")) {
            (void)game->SubmitPitching(r.seq, PitchingOrder{true, p.options[static_cast<std::size_t>(pickPitcher)], false});
        }
        ImGui::SameLine();
    }
    if (ImGui::Button("AI 추천대로")) {
        (void)game->SubmitAi(r.seq);
    }
    if (!p.mustChange) {
        ImGui::SameLine();
        if (ImGui::Button("그대로 간다")) {
            (void)game->SubmitPitching(r.seq, PitchingOrder{});
        }
        if (p.moundVisitAllowed) {
            ImGui::SameLine();
            if (ImGui::Button("마운드 방문")) {
                (void)game->SubmitPitching(r.seq, PitchingOrder{false, PlayerId{}, true});
            }
        }
    }
}

void PlayApp::SubControls(const DecisionRequest& r)
{
    const SubPrompt& p = r.sub;
    const bool runner = p.kind == SubKindPrompt::PinchRunner;
    if (runner) {
        ImGui::TextColored(ImVec4(1, 0.8f, 0.5f, 1), "대주자 — AI 추천: %d루 %s", p.base, PlayerName(p.aiChoice).c_str());
    } else {
        ImGui::TextColored(ImVec4(1, 0.8f, 0.5f, 1), "대타 — %s 대신 %s (AI 추천)", PlayerName(p.current).c_str(),
                           PlayerName(p.aiChoice).c_str());
    }
    if (!p.bench.empty()) {
        pickBench = std::clamp(pickBench, 0, static_cast<int>(p.bench.size()) - 1);
        ImGui::SetNextItemWidth(430);
        if (ImGui::BeginCombo("##bench", PlayerLine(p.bench[static_cast<std::size_t>(pickBench)]).c_str())) {
            for (std::size_t i = 0; i < p.bench.size(); ++i) {
                if (ImGui::Selectable(PlayerLine(p.bench[i]).c_str(), static_cast<int>(i) == pickBench)) {
                    pickBench = static_cast<int>(i);
                }
            }
            ImGui::EndCombo();
        }
        if (ImGui::Button("이 선수로")) {
            (void)game->SubmitSub(r.seq, SubOrder{p.base, p.bench[static_cast<std::size_t>(pickBench)]});
        }
        ImGui::SameLine();
    }
    if (ImGui::Button("AI 추천대로")) {
        (void)game->SubmitAi(r.seq);
    }
    ImGui::SameLine();
    if (ImGui::Button("교체 안 함")) {
        (void)game->SubmitSub(r.seq, SubOrder{});
    }
}

void PlayApp::FlagControls(const DecisionRequest& r)
{
    if (r.kind == RequestKind::IntentionalWalk) {
        ImGui::TextColored(ImVec4(1, 0.8f, 0.5f, 1), "AI 가 고의4구를 추천합니다");
    } else if (r.kind == RequestKind::Bunt) {
        ImGui::TextColored(ImVec4(1, 0.8f, 0.5f, 1), "AI 가 번트 작전을 추천합니다");
    } else {
        const AdvancePrompt& a = r.advance;
        ImGui::TextColored(ImVec4(1, 0.8f, 0.5f, 1), "주루 — %s: %d루 → %s", PlayerName(a.runner).c_str(), a.from,
                           a.target >= 4 ? "홈" : (std::to_string(a.target) + "루").c_str());
        ImGui::Text("%s, 세이프 확률 약 %.0f%%  (AI: %s)", a.kind == AdvanceKind::TagUp ? "태그업" : "한 베이스 더",
                    a.safeProb * 100.0, a.aiAttempt ? "간다" : "멈춘다");
    }
    const bool yesKey = ImGui::IsKeyPressed(ImGuiKey_Y, false);
    const bool noKey = ImGui::IsKeyPressed(ImGuiKey_N, false);
    if (ImGui::Button(r.kind == RequestKind::Advance ? "간다 (Y)" : "한다 (Y)") || yesKey) {
        (void)game->SubmitFlag(r.seq, true);
    }
    ImGui::SameLine();
    if (ImGui::Button(r.kind == RequestKind::Advance ? "멈춘다 (N)" : "안 한다 (N)") || noKey) {
        (void)game->SubmitFlag(r.seq, false);
    }
    ImGui::SameLine();
    if (ImGui::Button("AI 대로")) {
        (void)game->SubmitAi(r.seq);
    }
}

// ------------------------------------------------------------------ 작전 창 (미리 지시)

void PlayApp::TacticsPanel()
{
    ImGui::Separator();
    ImGui::TextUnformatted("작전");
    if (finished || mySide == 3 || !lastState || !game) {
        ImGui::TextDisabled(mySide == 3 ? "관전 중" : "-");
        return;
    }
    ControlConfig ctl = game->Control();
    const GameState& s = *lastState;
    const int off = s.BattingTeam();
    const int def = s.FieldingTeam();
    bool changed = false;
    // 수비 쪽
    if (UserSide(def) && ctl.tactics[static_cast<std::size_t>(def)]) {
        const TeamState& d = s.teams[static_cast<std::size_t>(def)];
        ImGui::TextColored(ImVec4(0.5f, 0.85f, 1, 1), "수비 (%s)", TeamName(def).c_str());
        int al = static_cast<int>(ctl.alignment[static_cast<std::size_t>(def)]);
        const char* alNames[] = {"정상 수비", "내야 전진", "병살 대형", "장타 방지"};
        ImGui::SetNextItemWidth(160);
        if (ImGui::Combo("수비 대형", &al, alNames, 4)) {
            ctl.alignment[static_cast<std::size_t>(def)] = static_cast<DefenseAlignment>(al);
            changed = true;
        }
        bool pk = ctl.pickoffAi[static_cast<std::size_t>(def)];
        ImGui::SameLine();
        if (ImGui::Checkbox("AI 견제 허용", &pk)) {
            ctl.pickoffAi[static_cast<std::size_t>(def)] = pk;
            changed = true;
        }
        if (ImGui::Button("고의4구")) {
            game->QueueOrder(TacticOrder{OrderKind::IntentionalWalk, def, PlayerId{}, 0});
        }
        ImGui::SameLine();
        if (ImGui::Button("견제")) {
            game->QueueOrder(TacticOrder{OrderKind::Pickoff, def, PlayerId{}, 0});
        }
        ImGui::SameLine();
        if (ImGui::Button("마운드 방문")) {
            game->QueueOrder(TacticOrder{OrderKind::MoundVisit, def, PlayerId{}, 0});
        }
        // 투수 교체 후보
        std::vector<PlayerId> pitchers;
        for (PlayerId id : Pk().GetTeam(d.team).roster) {
            if (!d.IsInGame(id) && !d.IsRemoved(id) && Pk().GetPlayer(id).CanPitch()) {
                pitchers.push_back(id);
            }
        }
        if (!pitchers.empty()) {
            pickPitcher = std::clamp(pickPitcher, 0, static_cast<int>(pitchers.size()) - 1);
            ImGui::SetNextItemWidth(330);
            if (ImGui::BeginCombo("##pc", PlayerLine(pitchers[static_cast<std::size_t>(pickPitcher)]).c_str())) {
                for (std::size_t i = 0; i < pitchers.size(); ++i) {
                    if (ImGui::Selectable(PlayerLine(pitchers[i]).c_str(), static_cast<int>(i) == pickPitcher)) {
                        pickPitcher = static_cast<int>(i);
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            if (ImGui::Button("투수 교체")) {
                game->QueueOrder(
                    TacticOrder{OrderKind::ChangePitcher, def, pitchers[static_cast<std::size_t>(pickPitcher)], 0});
            }
        }
    }
    // 공격 쪽
    if (UserSide(off) && ctl.tactics[static_cast<std::size_t>(off)]) {
        const TeamState& o = s.teams[static_cast<std::size_t>(off)];
        ImGui::TextColored(ImVec4(1, 0.8f, 0.5f, 1), "공격 (%s)", TeamName(off).c_str());
        bool st = ctl.stealAi[static_cast<std::size_t>(off)];
        if (ImGui::Checkbox("AI 도루 허용", &st)) {
            ctl.stealAi[static_cast<std::size_t>(off)] = st;
            changed = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("도루")) {
            game->QueueOrder(TacticOrder{OrderKind::Steal, off, PlayerId{}, 0});
        }
        ImGui::SameLine();
        if (ImGui::Button("번트")) {
            game->QueueOrder(TacticOrder{OrderKind::Bunt, off, PlayerId{}, 0});
        }
        std::vector<PlayerId> bench;
        for (PlayerId id : Pk().GetTeam(o.team).roster) {
            if (!o.IsInGame(id) && !o.IsRemoved(id) && Pk().GetPlayer(id).role != domain::RegisteredRole::Pitcher) {
                bench.push_back(id);
            }
        }
        if (!bench.empty()) {
            pickBench = std::clamp(pickBench, 0, static_cast<int>(bench.size()) - 1);
            ImGui::SetNextItemWidth(330);
            if (ImGui::BeginCombo("##bn", PlayerLine(bench[static_cast<std::size_t>(pickBench)]).c_str())) {
                for (std::size_t i = 0; i < bench.size(); ++i) {
                    if (ImGui::Selectable(PlayerLine(bench[i]).c_str(), static_cast<int>(i) == pickBench)) {
                        pickBench = static_cast<int>(i);
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            if (ImGui::Button("대타")) {
                game->QueueOrder(TacticOrder{OrderKind::PinchHit, off, bench[static_cast<std::size_t>(pickBench)], 0});
            }
            ImGui::SetNextItemWidth(80);
            const char* baseNames[] = {"1루", "2루", "3루"};
            int bi = pickRunBase - 1;
            ImGui::Combo("##rb", &bi, baseNames, 3);
            pickRunBase = bi + 1;
            ImGui::SameLine();
            if (ImGui::Button("대주자")) {
                game->QueueOrder(
                    TacticOrder{OrderKind::PinchRun, off, bench[static_cast<std::size_t>(pickBench)], pickRunBase});
            }
        }
    }
    if (changed) {
        game->SetControl(ctl);
    }
    // 대기 중인 지시
    const auto orders = game->Orders();
    if (!orders.empty()) {
        ImGui::TextDisabled("대기 중인 지시:");
        static const char* kOrder[] = {"투수 교체", "마운드 방문", "대타", "대주자", "고의4구", "번트", "도루", "견제"};
        for (const auto& o : orders) {
            ImGui::BulletText("%s %s %s", TeamName(o.team).c_str(), kOrder[static_cast<int>(o.kind)],
                              o.player.IsValid() ? PlayerName(o.player).c_str() : "");
        }
        if (ImGui::SmallButton("지시 취소")) {
            game->ClearOrders(kAway);
            game->ClearOrders(kHome);
        }
    }
    ImGui::TextDisabled("지시는 다음 타석·다음 투구 때 적용됩니다. 일시정지(P) 후 넣으면 확실합니다.");
}

void PlayApp::EndOfGame()
{
    if (summaryText.empty()) {
        summaryText = RenderBoxScore(Pk(), box);
    }
    if (opt.bigFont != nullptr) {
        ImGui::PushFont(opt.bigFont);
    }
    ImGui::Text("경기 종료  %s %d : %d %s", TeamName(kAway).c_str(), snap.scoreAway, snap.scoreHome,
                TeamName(kHome).c_str());
    if (opt.bigFont != nullptr) {
        ImGui::PopFont();
    }
    if (liveGame) {
        if (ImGui::Button("구단 화면으로 (진행 계속)", ImVec2(260, 36)) || opt.scenario == "live") {
            if (opt.scenario == "live") {
                shotReady = true;
                return;
            }
            FinishLiveGame();
            return;
        }
    } else {
        if (ImGui::Button("새 경기")) {
            game.reset();
            screen = Screen::Setup;
            return;
        }
        ImGui::SameLine();
        if (ImGui::Button("종료")) {
            quit = true;
        }
    }
    ImGui::BeginChild("box", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::TextUnformatted(summaryText.c_str());
    ImGui::EndChild();
}

// ------------------------------------------------------------------ 조작 방식 비교 기록 (18 M4)

void PlayApp::RecordInputResult(const GameEvent& e)
{
    if (e.type == EventType::PitchResult) {
        const auto call = std::get<PitchResultData>(e.data).call;
        const bool ball = call == PitchCall::Ball || call == PitchCall::HitByPitch;
        if (pendingUserPitch >= 0) {
            InputStats& s = pitchStats[static_cast<std::size_t>(pendingUserPitch)];
            ++s.pitches;
            s.qualitySum += pendingQuality;
            (ball ? s.balls : s.strikes) += 1;
            char line[96];
            std::snprintf(line, sizeof(line), "pitch,%d,%.3f,%d", pendingUserPitch, pendingQuality, ball ? 1 : 0);
            AppendInputLog(line);
            pendingUserPitch = -1;
        }
        if (pendingUserSwing >= 0) {
            InputStats& s = batStats[static_cast<std::size_t>(pendingUserSwing)];
            const bool whiff = call == PitchCall::SwingingStrike;
            ++s.swings;
            s.absTimingSum += std::abs(pendingTiming);
            (whiff ? s.whiffs : s.contacts) += 1;
            if (call != PitchCall::InPlay) {
                char line[96];
                std::snprintf(line, sizeof(line), "swing,%d,%.1f,%d,0", pendingUserSwing, pendingTiming, whiff ? 1 : 0);
                AppendInputLog(line);
                pendingUserSwing = -1;
            }
        }
    } else if (e.type == EventType::BattedBall && pendingUserSwing >= 0) {
        InputStats& s = batStats[static_cast<std::size_t>(pendingUserSwing)];
        const double ev = std::get<BattedBallData>(e.data).exitVeloKmh;
        s.evSum += ev;
        ++s.evN;
        char line[96];
        std::snprintf(line, sizeof(line), "swing,%d,%.1f,0,%.1f", pendingUserSwing, pendingTiming, ev);
        AppendInputLog(line);
        pendingUserSwing = -1;
    }
}

void PlayApp::AppendInputLog(const std::string& line)
{
    if (!opt.scenario.empty()) {
        return; // 자동 확인 실행은 기록하지 않는다
    }
    std::ofstream out("input_log.csv", std::ios::app | std::ios::binary);
    out << line << '\n';
}

void PlayApp::LoadInputLog()
{
    std::ifstream in("input_log.csv", std::ios::binary);
    std::string row;
    while (std::getline(in, row)) {
        std::istringstream ss(row);
        std::string kind;
        std::string field;
        std::vector<double> v;
        std::getline(ss, kind, ',');
        while (std::getline(ss, field, ',')) {
            v.push_back(std::atof(field.c_str()));
        }
        if (v.size() < 3 || (kind != "pitch" && kind != "swing")) {
            continue;
        }
        const int method = static_cast<int>(v[0]);
        const double a = v[1];
        const int b = static_cast<int>(v[2]);
        const double ev = v.size() > 3 ? v[3] : 0.0;
        if (method < 0 || (kind == "pitch" && method >= static_cast<int>(pitchStats.size())) ||
            (kind == "swing" && method >= static_cast<int>(batStats.size()))) {
            continue;
        }
        if (kind == "pitch") {
            InputStats& s = pitchStats[static_cast<std::size_t>(method)];
            ++s.pitches;
            s.qualitySum += a;
            (b != 0 ? s.balls : s.strikes) += 1;
        } else {
            InputStats& s = batStats[static_cast<std::size_t>(method)];
            ++s.swings;
            s.absTimingSum += std::abs(a);
            (b != 0 ? s.whiffs : s.contacts) += 1;
            if (ev > 0.0) {
                s.evSum += ev;
                ++s.evN;
            }
        }
    }
}

void PlayApp::ControlKindRadios(bool compact)
{
    ImGui::TextUnformatted(compact ? "투구" : "투구 방식");
    for (int i = 0; i < 4; ++i) {
        ImGui::SameLine();
        ImGui::RadioButton(kPitchKindNames[i], &pitchKind, i);
    }
    if (!compact) {
        const char* help[] = {"구종 키 → 존 클릭 → 스페이스 시작·멈춤", "구종 키 → 존 클릭 → 스페이스 시작·파워·정확도",
                              "구종 키 → 존 클릭 → 스페이스 → 조준 원이 가장 작을 때 스페이스",
                              "마우스로 위치 → 구종 키(W A S D Z X C)를 누르면 바로 투구 (입력 실력 요소 없음)"};
        ImGui::TextDisabled("  %s", help[pitchKind]);
    }
    ImGui::TextUnformatted(compact ? "타격" : "타격 방식");
    for (int i = 0; i < 3; ++i) {
        ImGui::SameLine();
        ImGui::RadioButton(kBatKindNames[i], &batKind, i);
    }
    if (!compact) {
        const char* help[] = {"1 일반 / 2 컨택 / 3 파워 고르고, 공이 올 때 스페이스",
                              "마우스로 공 위치를 맞추고 A 파워 / S 일반 / D 컨택 히트 (키가 곧 스윙)",
                              "← 왼쪽 / ↑ 가운데 / → 오른쪽 칸을 노리고 스페이스 (노린 칸에 오면 유리)"};
        ImGui::TextDisabled("  %s", help[batKind]);
    }
}

void PlayApp::InputStatsPanel()
{
    if (ImGui::BeginTable("inputstats", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit)) {
        for (const char* h : {"투구 방식", "투구 수", "평균 입력 품질", "볼 비율"}) {
            ImGui::TableSetupColumn(h);
        }
        ImGui::TableHeadersRow();
        for (std::size_t i = 0; i < pitchStats.size(); ++i) {
            const InputStats& s = pitchStats[i];
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(kPitchKindNames[i]);
            ImGui::TableNextColumn();
            ImGui::Text("%d", s.pitches);
            ImGui::TableNextColumn();
            ImGui::Text(s.pitches > 0 ? "%.2f" : "-", s.pitches > 0 ? s.qualitySum / s.pitches : 0.0);
            ImGui::TableNextColumn();
            ImGui::Text(s.pitches > 0 ? "%.1f%%" : "-", s.pitches > 0 ? 100.0 * s.balls / s.pitches : 0.0);
            ImGui::TableNextColumn();
        }
        ImGui::EndTable();
    }
    if (ImGui::BeginTable("inputstats2", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit)) {
        for (const char* h : {"타격 방식", "스윙 수", "평균 타이밍 오차", "헛스윙 비율", "평균 타구 속도"}) {
            ImGui::TableSetupColumn(h);
        }
        ImGui::TableHeadersRow();
        for (std::size_t i = 0; i < batStats.size(); ++i) {
            const InputStats& s = batStats[i];
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(kBatKindNames[i]);
            ImGui::TableNextColumn();
            ImGui::Text("%d", s.swings);
            ImGui::TableNextColumn();
            ImGui::Text(s.swings > 0 ? "%.0fms" : "-", s.swings > 0 ? s.absTimingSum / s.swings : 0.0);
            ImGui::TableNextColumn();
            ImGui::Text(s.swings > 0 ? "%.1f%%" : "-", s.swings > 0 ? 100.0 * s.whiffs / s.swings : 0.0);
            ImGui::TableNextColumn();
            ImGui::Text(s.evN > 0 ? "%.0fkm/h" : "-", s.evN > 0 ? s.evSum / s.evN : 0.0);
        }
        ImGui::EndTable();
    }
}

// ------------------------------------------------------------------ 자동 확인 (화면 캡처용)

void PlayApp::ScenarioTick()
{
    if (opt.scenario.empty() || shotReady) {
        return;
    }
    const std::string& sc = opt.scenario;
    if (sc == "watch") {
        if (finished && CaughtUp()) {
            shotReady = true;
        }
        return;
    }
    if (!req || !CaughtUp()) {
        return;
    }
    if (sc == "pin") {
        pitchKind = 2;
    } else if (sc == "zoneswing") {
        batKind = 2;
        zoneGuess = 2;
    } else if (sc == "cursorswing") {
        batKind = 1;
    }
    const bool scPitch = sc == "pitch" || sc == "pin";
    const bool scSwing = sc == "swing" || sc == "zoneswing" || sc == "cursorswing";
    // 원하는 화면이 아니면 AI 대로 넘긴다
    const bool want = (scPitch && req->kind == RequestKind::Pitch && snap.inning >= 2) ||
                      (scSwing && req->kind == RequestKind::Swing && snap.inning >= 2) ||
                      (sc == "tactics" && (req->kind == RequestKind::Pitching || req->kind == RequestKind::Sub ||
                                           req->kind == RequestKind::Advance || req->kind == RequestKind::Bunt ||
                                           req->kind == RequestKind::IntentionalWalk));
    if (!want) {
        if (req->kind != RequestKind::PaStart) {
            (void)game->SubmitAi(req->seq);
            req.reset();
        }
        return;
    }
    if (scPitch) {
        if (meter == MeterPhase::Idle) {
            meter = MeterPhase::Power;
            meterT0 = Now();
            targetX = 15.0;
            targetZ = 60.0;
        } else if (Now() - meterT0 > (sc == "pin" ? 0.3 : 0.6)) {
            paused = true;
            shotReady = true;
        }
    } else if (scSwing) {
        if (swing == SwingPhase::Flight && Now() > releaseAt + (arriveAt - releaseAt) * 0.6) {
            shotReady = true;
        }
    } else {
        shotReady = true;
    }
}

} // namespace kbu::play
