// 구단 운영 화면 (18 §5.3, 6단계 M3): 새 구단·불러오기·저장, 홈, 로스터, 라인업·로테이션, 일정, 순위, 기록,
// 선수 상세, 거래, 시즌 진행. 진행은 별도 스레드에서 하고, 우리 경기 날에는 경기 화면으로 넘어간다.
#include "play_app.hpp"
#include "live_bridge.hpp"

#include "kbu/persist/save.hpp"
#include "kbu/stats/stats.hpp"

#include "imgui.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <map>

namespace kbu::play {

using namespace kbu::match;
using universe::LeagueSeason;
using universe::Phase;
using universe::Universe;

namespace {

const char* kModeLabels[] = {"직접 플레이", "관전", "자동 (결과만)"};
const char* kPosShort[] = {"투", "포", "1루", "2루", "3루", "유", "좌", "중", "우", "지명"};

const char* PosName(domain::Position p)
{
    return kPosShort[domain::PositionIndex(p)];
}

ImVec4 Gray()
{
    return ImVec4(0.6f, 0.6f, 0.6f, 1.0f);
}

} // namespace

// ------------------------------------------------------------------ 우리 경기 연결 (진행 스레드 ↔ 화면)


PlayApp::~PlayApp()
{
    StopAdvanceThread();
    game.reset();
}

// ------------------------------------------------------------------ 첫 화면

void PlayApp::TitleScreen()
{
    if (opt.bigFont != nullptr) {
        ImGui::PushFont(opt.bigFont);
    }
    ImGui::TextUnformatted("KBO BASEBALL UNIVERSE");
    if (opt.bigFont != nullptr) {
        ImGui::PopFont();
    }
    if (opt.warp) {
        ImGui::TextColored(ImVec4(0.9f, 0.8f, 0.4f, 1), "GPU 가 없어 소프트웨어 렌더러로 동작 중입니다.");
    }
    ImGui::Separator();
    ImGui::Spacing();
    if (ImGui::Button("새 구단 운영 시작", ImVec2(280, 50))) {
        screen = Screen::NewFranchise;
    }
    ImGui::Spacing();
    ImGui::SetNextItemWidth(360);
    ImGui::InputText("##loadpath", savePathBuf, sizeof(savePathBuf));
    ImGui::SameLine();
    const bool exists = std::filesystem::exists(savePathBuf);
    ImGui::BeginDisabled(!exists);
    if (ImGui::Button("불러오기", ImVec2(120, 0))) {
        if (OpenFranchise(savePathBuf)) {
            screen = Screen::Franchise;
        }
    }
    ImGui::EndDisabled();
    if (!exists) {
        ImGui::SameLine();
        ImGui::TextDisabled("(저장 파일 없음)");
    }
    // 저장 폴더의 파일 목록
    std::error_code ec;
    if (std::filesystem::is_directory("saves", ec)) {
        for (const auto& e : std::filesystem::directory_iterator("saves", ec)) {
            if (e.path().extension() == ".kbu") {
                const std::string p = "saves/" + e.path().filename().string();
                if (ImGui::SmallButton(p.c_str())) {
                    std::snprintf(savePathBuf, sizeof(savePathBuf), "%s", p.c_str());
                }
            }
        }
    }
    ImGui::Spacing();
    if (ImGui::Button("친선 경기 (한 경기만)", ImVec2(280, 40))) {
        screen = Screen::Setup;
    }
    ImGui::Spacing();
    if (ImGui::Button("종료", ImVec2(120, 36))) {
        quit = true;
    }
    if (!frMessage.empty()) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(1, 0.6f, 0.4f, 1), "%s", frMessage.c_str());
    }
    if (opt.scenario == "title" && Now() > 0.5) {
        shotReady = true;
    }
}

void PlayApp::NewFranchiseScreen()
{
    if (opt.bigFont != nullptr) {
        ImGui::PushFont(opt.bigFont);
    }
    ImGui::TextUnformatted("새 구단 운영");
    if (opt.bigFont != nullptr) {
        ImGui::PopFont();
    }
    ImGui::Separator();
    ImGui::TextUnformatted("맡을 구단");
    for (std::size_t i = 0; i < teams.size(); ++i) {
        if (i % 5 != 0) {
            ImGui::SameLine();
        }
        const bool sel = static_cast<int>(i) == newTeamIdx;
        if (sel) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.45f, 0.8f, 1));
        }
        if (ImGui::Button(ownPack.GetTeam(teams[i]).nameKo.c_str(), ImVec2(170, 40))) {
            newTeamIdx = static_cast<int>(i);
        }
        if (sel) {
            ImGui::PopStyleColor();
        }
    }
    ImGui::Spacing();
    ImGui::SetNextItemWidth(200);
    ImGui::InputScalar("세계 시드", ImGuiDataType_U64, &worldSeed);
    ImGui::SetNextItemWidth(360);
    ImGui::InputText("저장 파일", savePathBuf, sizeof(savePathBuf));
    if (std::filesystem::exists(savePathBuf)) {
        ImGui::TextColored(ImVec4(1, 0.7f, 0.3f, 1), "같은 이름의 저장 파일이 있습니다. 만들면 덮어씁니다.");
    }
    ImGui::TextDisabled("경기 운영(라인업·선발·경기 지휘)은 직접, 로스터·계약·드래프트는 처음엔 AI 에 맡깁니다 (홈 화면에서 바꿀 수 있음).");
    ImGui::Spacing();
    if (ImGui::Button("시작", ImVec2(200, 44))) {
        if (CreateFranchise(teams[static_cast<std::size_t>(newTeamIdx)], worldSeed)) {
            screen = Screen::Franchise;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("뒤로", ImVec2(120, 44))) {
        screen = Screen::Title;
    }
    if (!frMessage.empty()) {
        ImGui::TextColored(ImVec4(1, 0.6f, 0.4f, 1), "%s", frMessage.c_str());
    }
}

// ------------------------------------------------------------------ 만들기·불러오기·저장

bool PlayApp::CreateFranchise(TeamId team, std::uint64_t seedValue)
{
    StopAdvanceThread();
    auto u = Universe::Create(packDir, seedValue, 0);
    if (!u) {
        frMessage = "유니버스 생성 실패: " + u.GetError().message;
        return false;
    }
    uni = std::move(u).Value();
    myTeam = team;
    for (const auto& cmd : std::vector<std::vector<std::string>>{{"control", "on"}, {"delegate", "game", "user"}}) {
        auto r = uni->UserCommandRun(team, cmd[0], std::vector<std::string>(cmd.begin() + 1, cmd.end()));
        if (!r) {
            frMessage = r.GetError().message;
            return false;
        }
    }
    savePath = savePathBuf;
    bridge = std::make_unique<LiveBridge>(*this);
    uni->SetLiveGame(bridge.get());
    edDirty = true;
    frNotices.clear();
    frNotices.push_back(uni->Pack().GetTeam(team).nameKo + " 감독으로 부임했습니다.");
    frMessage.clear();
    tab = FranchiseTab::Home;
    std::error_code ec;
    std::filesystem::remove(savePath, ec); // 새 세계는 같은 이름의 예전 저장을 덮어쓴다 (예비본 .bak 은 남김)
    if (!SaveFranchise()) {
        uni.reset();
        return false;
    }
    return true;
}

bool PlayApp::OpenFranchise(const std::string& file)
{
    StopAdvanceThread();
    persist::LoadOptions lo;
    lo.packDir = packDir;
    auto u = persist::LoadUniverse(file, lo);
    if (!u) {
        frMessage = "불러오기 실패: " + u.GetError().message;
        return false;
    }
    uni = std::move(u).Value();
    myTeam = TeamId();
    for (TeamId t : uni->Pack().TopTeams()) {
        if (static_cast<const Universe&>(*uni).User(t) != nullptr) {
            myTeam = t;
            break;
        }
    }
    if (!myTeam.IsValid()) {
        frMessage = "이 저장 파일에는 사용자 구단이 없습니다 (CLI 로 만든 세계). 맡을 구단을 정하려면 새로 만드세요.";
        uni.reset();
        return false;
    }
    savePath = file;
    bridge = std::make_unique<LiveBridge>(*this);
    uni->SetLiveGame(bridge.get());
    edDirty = true;
    frNotices.clear();
    frNotices.push_back("불러옴: " + file);
    frMessage.clear();
    tab = FranchiseTab::Home;
    return true;
}

bool PlayApp::SaveFranchise()
{
    if (!uni || advancing.load()) {
        return false;
    }
    std::error_code ec;
    const std::filesystem::path p(savePath);
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
    }
    auto st = persist::SaveUniverse(*uni, p);
    frMessage = st ? "저장했습니다: " + savePath : "저장 실패: " + st.GetError().message;
    return st.Ok();
}

// ------------------------------------------------------------------ 진행

void PlayApp::StopAdvanceThread()
{
    advCancel.store(true);
    {
        std::lock_guard<std::mutex> lock(liveMutex);
        liveAck = true;
    }
    liveCv.notify_all();
    if (bridge && bridge->game) {
        bridge->game->DelegateAll();
    }
    if (game && liveGame) {
        game->DelegateAll();
    }
    if (advThread.joinable()) {
        advThread.join();
    }
    advancing.store(false);
    advCancel.store(false);
}

void PlayApp::StartAdvance(int mode)
{
    if (!uni || advancing.load()) {
        return;
    }
    if (advThread.joinable()) {
        advThread.join();
    }
    advCancel.store(false);
    advancing.store(true);
    advStatus.clear();
    advThread = std::thread([this, mode] {
        Universe& u = *uni;
        std::vector<std::string> notes;
        const auto countOurs = [&] {
            std::size_t n = 0;
            for (const auto& g : u.State().games) {
                n += (g.away == myTeam || g.home == myTeam) ? 1u : 0u;
            }
            return n;
        };
        const int startYear = u.State().year;
        Status st = Status::Success();
        const std::size_t before = countOurs();
        for (int day = 0; day < 400 && st.Ok() && !advCancel.load(); ++day) {
            const std::size_t mark = u.State().games.size();
            st = u.AdvanceDay();
            for (const auto& n : u.Notices()) {
                if (n.find("우천") == std::string::npos) {
                    notes.push_back(n);
                }
            }
            for (std::size_t i = mark; i < u.State().games.size(); ++i) {
                const auto& g = u.State().games[i];
                if (g.away != myTeam && g.home != myTeam) {
                    continue;
                }
                const bool home = g.home == myTeam;
                const int mine = home ? g.homeRuns : g.awayRuns;
                const int theirs = home ? g.awayRuns : g.homeRuns;
                const std::string opp = u.Pack().GetTeam(home ? g.away : g.home).nameKo;
                char buf[200];
                std::snprintf(buf, sizeof(buf), "%s %s %s %d:%d %s", g.date.ToString().c_str(), home ? "vs" : "@",
                              opp.c_str(), mine, theirs, g.tie ? "무" : (mine > theirs ? "승" : "패"));
                notes.push_back(buf);
            }
            const LeagueSeason* ls = u.Season(0);
            const Phase ph = ls != nullptr ? ls->phase : Phase::Offseason;
            if (mode == 0) {
                break;
            }
            if (mode == 1 && countOurs() > before) {
                break;
            }
            if (mode == 2 && day >= 6) {
                break;
            }
            if (mode == 3 && ph != Phase::Preseason && ph != Phase::Regular) {
                break;
            }
            if (mode == 4 && u.State().year > startYear && ph == Phase::Regular) {
                break;
            }
        }
        // 경기 도중 저장은 하지 않고 하루 단위로 저장한다 (사용자 결정 2026-12-15): 진행이 끝날 때마다 자동 저장
        std::string saved;
        if (st.Ok()) {
            std::error_code ec;
            const std::filesystem::path p(savePath);
            if (p.has_parent_path()) {
                std::filesystem::create_directories(p.parent_path(), ec);
            }
            const Status ss = persist::SaveUniverse(u, p);
            saved = ss ? "자동 저장: " + savePath : "자동 저장 실패: " + ss.GetError().message;
        }
        std::lock_guard<std::mutex> lock(liveMutex);
        for (auto& n : notes) {
            frNotices.push_back(std::move(n));
        }
        if (frNotices.size() > 300) {
            frNotices.erase(frNotices.begin(), frNotices.end() - 300);
        }
        advStatus = st ? (advCancel.load() ? "진행을 멈췄습니다" : "") : "진행 오류: " + st.GetError().message;
        frMessage = saved;
        advancing.store(false);
    });
}

void PlayApp::PollLive()
{
    if (!liveReady.load() || !bridge) {
        return;
    }
    liveReady.store(false);
    // 진행 스레드가 우리 경기를 시작했다 → 경기 화면
    ResetDisplay();
    {
        std::lock_guard<std::mutex> lock(liveMutex);
        setup = bridge->liveSetup;
        mySide = bridge->liveSide;
    }
    game = std::move(bridge->game);
    packPtr = &uni->Pack();
    liveGame = true;
    if (opt.scenario == "live") {
        speed = Speed::Instant;
    }
    screen = Screen::Game;
}

void PlayApp::FinishLiveGame()
{
    {
        std::lock_guard<std::mutex> lock(liveMutex);
        liveAck = true;
    }
    liveCv.notify_all();
    game.reset();
    liveGame = false;
    packPtr = &ownPack;
    screen = Screen::Franchise;
    edDirty = true;
}

// ------------------------------------------------------------------ 구단 화면

std::string PlayApp::FrTeamName(TeamId t) const
{
    if (!t.IsValid()) {
        return "-";
    }
    return uni->Pack().GetTeam(t).nameKo;
}

const stats::SeasonReport& PlayApp::FrReport()
{
    const LeagueSeason* ls = uni->Season(0);
    const std::size_t n = uni->State().games.size();
    if (!repCache || repGames != n || repYear != uni->State().year) {
        repCache = ls != nullptr ? stats::BuildSeasonReport(ls->regularBook, uni->StatsParams()) : stats::SeasonReport{};
        repGames = n;
        repYear = uni->State().year;
    }
    return *repCache;
}

std::string PlayApp::FrResult(const Result<std::string>& r)
{
    frMessage = r ? r.Value() : r.GetError().message;
    edDirty = true;
    return frMessage;
}

void PlayApp::FranchiseScreen()
{
    if (!uni) {
        screen = Screen::Title;
        return;
    }
    if (advancing.load()) {
        if (opt.bigFont != nullptr) {
            ImGui::PushFont(opt.bigFont);
        }
        ImGui::TextUnformatted("시즌 진행 중…");
        if (opt.bigFont != nullptr) {
            ImGui::PopFont();
        }
        ImGui::TextDisabled("우리 경기가 있는 날에는 경기 화면으로 넘어갑니다 (우리 경기 방식: %s).",
                            kModeLabels[liveMode.load()]);
        int m = liveMode.load();
        ImGui::SetNextItemWidth(200);
        if (ImGui::Combo("우리 경기", &m, kModeLabels, 3)) {
            liveMode.store(m);
        }
        if (ImGui::Button("멈추기", ImVec2(140, 36))) {
            advCancel.store(true);
        }
        return;
    }
    FrHeader();
    ImGui::Separator();
    const char* tabs[] = {"홈", "로스터", "라인업·로테이션", "일정", "순위", "기록", "선수", "거래"};
    for (int i = 0; i < 8; ++i) {
        if (i > 0) {
            ImGui::SameLine();
        }
        const bool sel = static_cast<int>(tab) == i;
        if (sel) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.45f, 0.8f, 1));
        }
        if (ImGui::Button(tabs[i], ImVec2(0, 30))) {
            tab = static_cast<FranchiseTab>(i);
        }
        if (sel) {
            ImGui::PopStyleColor();
        }
    }
    ImGui::Separator();
    ImGui::BeginChild("frbody", ImVec2(0, 0));
    switch (tab) {
    case FranchiseTab::Home: FrHome(); break;
    case FranchiseTab::Roster: FrRoster(); break;
    case FranchiseTab::Lineup: FrLineup(); break;
    case FranchiseTab::Schedule: FrSchedule(); break;
    case FranchiseTab::Standings: FrStandings(); break;
    case FranchiseTab::Records: FrRecords(); break;
    case FranchiseTab::Player: FrPlayer(); break;
    case FranchiseTab::Transactions: FrTransactions(); break;
    }
    ImGui::EndChild();
    if (!opt.scenario.empty() && !shotReady && Now() > 1.0 &&
        (opt.scenario == "franchise" || opt.scenario == "roster" || opt.scenario == "lineup")) {
        shotReady = true;
    }
}

void PlayApp::FrHeader()
{
    const auto& st = uni->State();
    const LeagueSeason* ls = uni->Season(0);
    if (opt.bigFont != nullptr) {
        ImGui::PushFont(opt.bigFont);
    }
    ImGui::Text("%s  |  %s  |  %s", FrTeamName(myTeam).c_str(), st.date.ToString().c_str(),
                ls != nullptr ? std::string(universe::PhaseName(ls->phase)).c_str() : "");
    if (opt.bigFont != nullptr) {
        ImGui::PopFont();
    }
    for (const auto& r : uni->Standings(0)) {
        if (r.team == myTeam) {
            ImGui::SameLine();
            ImGui::Text("   %d위  %d승 %d패 %d무 (%.3f)", r.displayRank, r.wins, r.losses, r.ties, r.pct);
        }
    }
    // 진행 버튼
    if (ImGui::Button("하루", ImVec2(80, 34))) {
        StartAdvance(0);
    }
    ImGui::SameLine();
    if (ImGui::Button("다음 우리 경기까지", ImVec2(170, 34))) {
        StartAdvance(1);
    }
    ImGui::SameLine();
    if (ImGui::Button("일주일", ImVec2(90, 34))) {
        StartAdvance(2);
    }
    ImGui::SameLine();
    if (ImGui::Button("정규시즌 끝까지", ImVec2(150, 34))) {
        StartAdvance(3);
    }
    ImGui::SameLine();
    if (ImGui::Button("다음 시즌 개막까지", ImVec2(170, 34))) {
        StartAdvance(4);
    }
    ImGui::SameLine();
    int m = liveMode.load();
    ImGui::SetNextItemWidth(150);
    if (ImGui::Combo("우리 경기", &m, kModeLabels, 3)) {
        liveMode.store(m);
    }
    ImGui::SameLine();
    if (ImGui::Button("저장", ImVec2(80, 34))) {
        (void)SaveFranchise();
    }
    ImGui::SameLine();
    if (ImGui::Button("첫 화면", ImVec2(90, 34))) {
        (void)SaveFranchise();
        StopAdvanceThread();
        uni.reset();
        screen = Screen::Title;
        return;
    }
    if (!advStatus.empty()) {
        ImGui::TextColored(ImVec4(1, 0.6f, 0.4f, 1), "%s", advStatus.c_str());
    }
    if (!frMessage.empty()) {
        ImGui::TextColored(ImVec4(0.6f, 0.9f, 0.6f, 1), "%s", frMessage.c_str());
    }
}

void PlayApp::FrHome()
{
    const auto& st = uni->State();
    ImGui::BeginChild("homeL", ImVec2(560, 0), ImGuiChildFlags_Borders);
    // 다음 경기
    if (const league::ScheduledGame* g = uni->NextGameOf(myTeam); g != nullptr) {
        const bool home = g->home == myTeam;
        ImGui::Text("다음 경기: %s  %s %s", g->date.ToString().c_str(), home ? "홈 vs" : "원정 @",
                    FrTeamName(home ? g->away : g->home).c_str());
    } else {
        ImGui::TextDisabled("남은 경기 없음");
    }
    const universe::UserControl* uc = static_cast<const Universe&>(*uni).User(myTeam);
    ImGui::Spacing();
    ImGui::TextUnformatted("운영 위임 (체크 = AI 가 맡음)");
    if (uc != nullptr) {
        struct Area
        {
            const char* label;
            const char* key;
            bool ai;
        };
        Area areas[] = {{"로스터 (등록·말소)", "roster", uc->aiRoster},
                        {"계약 (연봉·FA·외국인)", "contract", uc->aiContract},
                        {"드래프트", "draft", uc->aiDraft},
                        {"경기 운영 (라인업·선발·지휘)", "game", uc->aiGame}};
        for (auto& a : areas) {
            bool ai = a.ai;
            if (ImGui::Checkbox(a.label, &ai)) {
                (void)FrResult(uni->UserCommandRun(myTeam, "delegate", {a.key, ai ? "ai" : "user"}));
            }
        }
    }
    ImGui::Spacing();
    // 결정 대기
    bool any = false;
    for (const auto& d : st.decisions) {
        if (d.team != myTeam || d.answer >= 0) {
            continue;
        }
        if (!any) {
            ImGui::Separator();
            ImGui::TextColored(ImVec4(1, 0.85f, 0.4f, 1), "결정 대기");
            any = true;
        }
        ImGui::PushID(static_cast<int>(d.id));
        ImGui::TextWrapped("[%s 까지] %s", d.deadline.ToString().c_str(), d.text.c_str());
        if (ImGui::SmallButton("수락")) {
            (void)FrResult(uni->UserCommandRun(myTeam, "answer", {std::to_string(d.id), "yes"}));
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("거절")) {
            (void)FrResult(uni->UserCommandRun(myTeam, "answer", {std::to_string(d.id), "no"}));
        }
        ImGui::PopID();
    }
    ImGui::Separator();
    ImGui::TextUnformatted("조작 설정 (직접 플레이 경기)");
    ImGui::Checkbox("투구", &ctlPitch);
    ImGui::SameLine();
    ImGui::Checkbox("타격", &ctlBat);
    ImGui::SameLine();
    ImGui::Checkbox("작전", &ctlTactics);
    ImGui::SameLine();
    ImGui::Checkbox("주루", &ctlRunning);
    ImGui::Checkbox("주요 상황만 직접 투구·타격", &clutchOnly);
    ImGui::RadioButton("투구 미터 2단계", &meterKind, 0);
    ImGui::SameLine();
    ImGui::RadioButton("3단계", &meterKind, 1);
    ImGui::RadioButton("타격 타이밍만", &batKind, 0);
    ImGui::SameLine();
    ImGui::RadioButton("타이밍 + 커서", &batKind, 1);
    ImGui::SetNextItemWidth(180);
    ImGui::Combo("타격 시 공 속도", &slowIdx, "실제 속도\0" "1.5배 느리게\0" "2배 느리게\0");
    ImGui::Spacing();
    ImGui::SetNextItemWidth(320);
    if (ImGui::InputText("저장 파일", savePathBuf, sizeof(savePathBuf))) {
        savePath = savePathBuf;
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("homeR", ImVec2(0, 0), ImGuiChildFlags_Borders);
    ImGui::TextUnformatted("소식");
    ImGui::Separator();
    for (auto it = frNotices.rbegin(); it != frNotices.rend(); ++it) {
        ImGui::TextWrapped("%s", it->c_str());
    }
    ImGui::EndChild();
}

void PlayApp::FrRoster()
{
    const bool aiRoster = uni->AiHandles(myTeam, 0);
    ImGui::RadioButton("1군", &frRosterFilter, 0);
    ImGui::SameLine();
    ImGui::RadioButton("퓨처스·육성", &frRosterFilter, 1);
    ImGui::SameLine();
    ImGui::RadioButton("전체 (군 복무·부상 포함)", &frRosterFilter, 2);
    if (aiRoster) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1, 0.8f, 0.4f, 1), "  로스터는 AI 위임 중 — 등록·말소하려면 홈에서 위임을 끄세요");
    }
    const auto& st = uni->State();
    std::vector<PlayerId> list = uni->OrgPlayers(myTeam);
    int registered = 0;
    for (PlayerId id : list) {
        registered += st.people[id.value].registered ? 1 : 0;
    }
    ImGui::Text("1군 등록 %d명 / 보유 %zu명", registered, list.size());
    std::sort(list.begin(), list.end(), [&](PlayerId a, PlayerId b) {
        const bool pa = uni->Pack().GetPlayer(a).CanPitch();
        const bool pb = uni->Pack().GetPlayer(b).CanPitch();
        if (pa != pb) {
            return pa;
        }
        return uni->Overall(a) > uni->Overall(b);
    });
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY |
                                  ImGuiTableFlags_SizingFixedFit;
    if (ImGui::BeginTable("roster", 8, flags, ImVec2(0, 0))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("번호");
        ImGui::TableSetupColumn("이름", ImGuiTableColumnFlags_WidthFixed, 130);
        ImGui::TableSetupColumn("포지션");
        ImGui::TableSetupColumn("나이");
        ImGui::TableSetupColumn("OVR");
        ImGui::TableSetupColumn("상태", ImGuiTableColumnFlags_WidthFixed, 260);
        ImGui::TableSetupColumn("올해 기록", ImGuiTableColumnFlags_WidthFixed, 260);
        ImGui::TableSetupColumn("조작", ImGuiTableColumnFlags_WidthFixed, 120);
        ImGui::TableHeadersRow();
        const stats::SeasonReport& rep = FrReport();
        for (PlayerId id : list) {
            const universe::Person& p = st.people[id.value];
            const bool futures = !p.registered && p.status == universe::PlayerStatus::Active;
            if ((frRosterFilter == 0 && !p.registered) || (frRosterFilter == 1 && !futures)) {
                continue;
            }
            const auto& pl = uni->Pack().GetPlayer(id);
            ImGui::PushID(static_cast<int>(id.value));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%d", p.uniform);
            ImGui::TableNextColumn();
            if (ImGui::Selectable(pl.nameKo.c_str(), false)) {
                frPlayer = id;
                tab = FranchiseTab::Player;
            }
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(pl.CanPitch() ? (pl.Pit(domain::PitAttr::Sta) >= 55 ? "선발" : "불펜")
                                                 : PosName(pl.primaryPosition));
            ImGui::TableNextColumn();
            ImGui::Text("%d", uni->Age(id, st.year));
            ImGui::TableNextColumn();
            ImGui::Text("%d", uni->Overall(id));
            ImGui::TableNextColumn();
            std::string state = p.registered ? "1군" : std::string(universe::PlayerStatusKo(p.status));
            if (p.developmental) {
                state += " 육성";
            }
            if (p.injury.Active(st.date)) {
                state += " 부상(" + p.injury.until.ToString() + ")";
            }
            if (p.il.active) {
                state += " IL";
            }
            if (pl.origin != domain::Origin::Domestic) {
                state += " 외국인";
            }
            ImGui::TextUnformatted(state.c_str());
            ImGui::TableNextColumn();
            if (const auto* pr = rep.Find(id); pr != nullptr && (pr->bat.pa > 0 || pr->pit.bf > 0)) {
                if (pl.CanPitch() && pr->pit.bf > 0) {
                    ImGui::Text("%d경기 %s이닝 %d승 %d패 %d세 %d홀 %.2f", pr->pit.g, pr->pit.IpText().c_str(), pr->pit.w,
                                pr->pit.l, pr->pit.sv, pr->pit.hld, pr->pit.Era());
                } else {
                    ImGui::Text("%d경기 %.3f %d홈런 %d타점 OPS %.3f", pr->bat.g, pr->bat.Avg(), pr->bat.hr, pr->bat.rbi,
                                pr->bat.Ops());
                }
            } else {
                ImGui::TextDisabled("-");
            }
            ImGui::TableNextColumn();
            ImGui::BeginDisabled(aiRoster);
            if (p.registered) {
                if (ImGui::SmallButton("말소")) {
                    (void)FrResult(uni->UserCommandRun(myTeam, "deregister", {pl.sourceId}));
                }
            } else if (p.status == universe::PlayerStatus::Active && !p.developmental) {
                if (ImGui::SmallButton("1군 등록")) {
                    (void)FrResult(uni->UserCommandRun(myTeam, "register", {pl.sourceId}));
                }
            }
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

void PlayApp::FrRefreshLineupEditor()
{
    edDirty = false;
    const universe::UserControl* uc = static_cast<const Universe&>(*uni).User(myTeam);
    if (uc == nullptr) {
        return;
    }
    edLineupAi = !uc->lineupSet;
    if (uc->lineupSet) {
        edOrder = uc->lineupOrder;
        for (std::size_t k = 0; k < 9; ++k) {
            edPos[k] = static_cast<int>(uc->lineupPositions[k]);
        }
    } else {
        // 기본: 마지막 우리 경기 라인업 (없으면 빈칸)
        edOrder = {};
        const int def[] = {7, 4, 9, 3, 10, 8, 5, 2, 6};
        for (std::size_t k = 0; k < 9; ++k) {
            edPos[k] = def[k];
        }
        const universe::GameRecord* last = nullptr;
        for (const auto& g : uni->State().games) {
            if (g.away == myTeam || g.home == myTeam) {
                last = &g;
            }
        }
        if (last != nullptr) {
            if (auto ev = uni->GameEvents(*last); ev) {
                for (const auto& e : ev.Value()) {
                    if (e.type != EventType::LineupSet) {
                        continue;
                    }
                    const auto& d = std::get<LineupData>(e.data);
                    if ((d.team == kAway) == (last->away == myTeam)) {
                        for (std::size_t k = 0; k < 9; ++k) {
                            edOrder[k] = d.order[k];
                            edPos[k] = static_cast<int>(d.positions[k]);
                        }
                    }
                }
            }
        }
    }
    edRotAi = uc->rotation.empty();
    edRot = {};
    for (std::size_t k = 0; k < uc->rotation.size() && k < 5; ++k) {
        edRot[k] = uc->rotation[k];
    }
}

void PlayApp::FrLineup()
{
    if (edDirty) {
        FrRefreshLineupEditor();
    }
    if (uni->AiHandles(myTeam, 3)) {
        ImGui::TextColored(ImVec4(1, 0.8f, 0.4f, 1), "경기 운영이 AI 위임 중입니다. 홈 화면에서 위임을 끄면 라인업·선발을 정할 수 있습니다.");
        return;
    }
    const auto& st = uni->State();
    std::vector<PlayerId> fielders;
    std::vector<PlayerId> pitchers;
    for (PlayerId id : uni->OrgPlayers(myTeam)) {
        const universe::Person& p = st.people[id.value];
        if (!p.registered) {
            continue;
        }
        (uni->Pack().GetPlayer(id).CanPitch() ? pitchers : fielders).push_back(id);
    }
    const auto byOvr = [&](PlayerId a, PlayerId b) { return uni->Overall(a) > uni->Overall(b); };
    std::sort(fielders.begin(), fielders.end(), byOvr);
    std::sort(pitchers.begin(), pitchers.end(), byOvr);
    const bool dh = uni->TopRules().game.designatedHitter;

    ImGui::BeginChild("lineupL", ImVec2(620, 0), ImGuiChildFlags_Borders);
    ImGui::TextUnformatted("타순");
    ImGui::Checkbox("AI 라인업 사용", &edLineupAi);
    ImGui::BeginDisabled(edLineupAi);
    const auto label = [&](PlayerId id) {
        if (!id.IsValid()) {
            return std::string("(선택)");
        }
        const auto& pl = uni->Pack().GetPlayer(id);
        return pl.nameKo + " (" + PosName(pl.primaryPosition) + ", OVR " + std::to_string(uni->Overall(id)) + ")";
    };
    for (std::size_t k = 0; k < 9; ++k) {
        ImGui::PushID(static_cast<int>(k));
        ImGui::Text("%zu번", k + 1);
        ImGui::SameLine(60);
        ImGui::SetNextItemWidth(110);
        const auto curPos = static_cast<domain::Position>(edPos[k]);
        if (ImGui::BeginCombo("##pos", PosName(curPos))) {
            for (int p = 1; p <= 10; ++p) {
                if ((p == 1 && dh) || (p == 10 && !dh)) {
                    continue;
                }
                if (ImGui::Selectable(kPosShort[p - 1], p == edPos[k])) {
                    edPos[k] = p;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(330);
        if (curPos == domain::Position::Pitcher) {
            ImGui::TextDisabled("선발 투수");
        } else if (ImGui::BeginCombo("##who", label(edOrder[k]).c_str())) {
            for (PlayerId id : fielders) {
                const auto& pl = uni->Pack().GetPlayer(id);
                const int skill = pl.PositionSkill(curPos == domain::Position::DesignatedHitter ? pl.primaryPosition : curPos);
                const std::string text = label(id) + (skill == 0 ? "  [포지션 불가]" : "  수비 " + std::to_string(skill));
                if (ImGui::Selectable(text.c_str(), id == edOrder[k])) {
                    edOrder[k] = id;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::PopID();
    }
    ImGui::EndDisabled();
    if (ImGui::Button("라인업 적용", ImVec2(160, 32))) {
        if (edLineupAi) {
            (void)FrResult(uni->UserCommandRun(myTeam, "lineup", {"ai"}));
        } else {
            std::vector<std::string> args;
            for (std::size_t k = 0; k < 9; ++k) {
                const auto pos = static_cast<domain::Position>(edPos[k]);
                const std::string key(domain::kPositionKeys[domain::PositionIndex(pos)]);
                if (pos == domain::Position::Pitcher) {
                    args.push_back("-:P");
                } else {
                    args.push_back((edOrder[k].IsValid() ? uni->Pack().GetPlayer(edOrder[k]).sourceId : std::string("?")) + ":" + key);
                }
            }
            (void)FrResult(uni->UserCommandRun(myTeam, "lineup", args));
        }
    }
    ImGui::TextDisabled("출전할 수 없는 선수(부상·말소·휴식)가 있거나 포지션이 겹치면 그날은 AI 라인업으로 나갑니다.");
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("lineupR", ImVec2(0, 0), ImGuiChildFlags_Borders);
    ImGui::TextUnformatted("선발 로테이션");
    ImGui::Checkbox("AI 로테이션 사용", &edRotAi);
    ImGui::BeginDisabled(edRotAi);
    for (std::size_t k = 0; k < 5; ++k) {
        ImGui::PushID(100 + static_cast<int>(k));
        ImGui::Text("%zu선발", k + 1);
        ImGui::SameLine(70);
        ImGui::SetNextItemWidth(340);
        const std::string cur = edRot[k].IsValid() ? uni->Pack().GetPlayer(edRot[k]).nameKo + " (OVR " +
                                                         std::to_string(uni->Overall(edRot[k])) + ")"
                                                   : "(없음)";
        if (ImGui::BeginCombo("##rot", cur.c_str())) {
            if (ImGui::Selectable("(없음)", !edRot[k].IsValid())) {
                edRot[k] = PlayerId();
            }
            for (PlayerId id : pitchers) {
                const auto& pl = uni->Pack().GetPlayer(id);
                char buf[160];
                std::snprintf(buf, sizeof(buf), "%s  OVR %d  체력 %d  피로 %d", pl.nameKo.c_str(), uni->Overall(id),
                              pl.Pit(domain::PitAttr::Sta), st.people[id.value].fatigue);
                if (ImGui::Selectable(buf, id == edRot[k])) {
                    edRot[k] = id;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::PopID();
    }
    ImGui::EndDisabled();
    if (ImGui::Button("로테이션 적용", ImVec2(160, 32))) {
        std::vector<std::string> args;
        if (!edRotAi) {
            for (PlayerId id : edRot) {
                if (id.IsValid()) {
                    args.push_back(uni->Pack().GetPlayer(id).sourceId);
                }
            }
        }
        if (args.empty()) {
            args.push_back("ai");
        }
        (void)FrResult(uni->UserCommandRun(myTeam, "rotation", args));
    }
    ImGui::TextDisabled("순서대로 돌아가며 선발로 나갑니다. 휴식이 부족하거나 출전할 수 없으면 그날은 AI 가 정합니다.");
    ImGui::EndChild();
}

void PlayApp::FrSchedule()
{
    const LeagueSeason* ls = uni->Season(0);
    if (ls == nullptr) {
        return;
    }
    std::vector<const league::ScheduledGame*> list;
    for (const auto& g : ls->schedule) {
        if (g.away == myTeam || g.home == myTeam) {
            list.push_back(&g);
        }
    }
    std::sort(list.begin(), list.end(), [](auto* a, auto* b) { return a->date < b->date || (a->date == b->date && a->id < b->id); });
    std::map<std::uint32_t, const universe::GameRecord*> results;
    for (const auto& r : uni->State().games) {
        if (r.away == myTeam || r.home == myTeam) {
            results[r.id.value] = &r;
        }
    }
    int scrollTo = -1;
    if (ImGui::BeginTable("sched", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("날짜");
        ImGui::TableSetupColumn("상대");
        ImGui::TableSetupColumn("구분");
        ImGui::TableSetupColumn("결과");
        ImGui::TableSetupColumn("비고");
        ImGui::TableHeadersRow();
        int row = 0;
        for (const auto* g : list) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(g->date.ToString().c_str());
            if (scrollTo < 0 && !(g->date < uni->State().date)) {
                scrollTo = row;
                if (ImGui::IsWindowAppearing()) {
                    ImGui::SetScrollHereY(0.3f);
                }
            }
            ImGui::TableNextColumn();
            const bool home = g->home == myTeam;
            ImGui::Text("%s %s", home ? "vs" : "@", FrTeamName(home ? g->away : g->home).c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(g->type == league::GameType::Postseason ? g->roundId.c_str()
                                   : g->type == league::GameType::Tiebreak ? "순위결정전"
                                                                           : "정규");
            ImGui::TableNextColumn();
            if (auto it = results.find(g->id.value); it != results.end()) {
                const auto& r = *it->second;
                const int mine = home ? r.homeRuns : r.awayRuns;
                const int theirs = home ? r.awayRuns : r.homeRuns;
                const ImVec4 c = r.tie ? Gray() : (mine > theirs ? ImVec4(0.5f, 0.9f, 0.5f, 1) : ImVec4(1, 0.5f, 0.45f, 1));
                ImGui::TextColored(c, "%s %d:%d", r.tie ? "무" : (mine > theirs ? "승" : "패"), mine, theirs);
            } else {
                ImGui::TextDisabled(g->status == league::GameStatus::Postponed ? "우천 취소" : "예정");
            }
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(g->doubleheader > 0 ? ("더블헤더 " + std::to_string(g->doubleheader) + "차전").c_str() : "");
            ++row;
        }
        ImGui::EndTable();
    }
}

void PlayApp::FrStandings()
{
    if (ImGui::BeginTable("stand", 9, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders)) {
        for (const char* h : {"순위", "팀", "경기", "승", "패", "무", "승률", "게임차", "연속"}) {
            ImGui::TableSetupColumn(h);
        }
        ImGui::TableHeadersRow();
        for (const auto& r : uni->Standings(0)) {
            ImGui::TableNextRow();
            if (r.team == myTeam) {
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(40, 70, 120, 255));
            }
            ImGui::TableNextColumn();
            ImGui::Text("%d", r.displayRank);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(FrTeamName(r.team).c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%d", r.Games());
            ImGui::TableNextColumn();
            ImGui::Text("%d", r.wins);
            ImGui::TableNextColumn();
            ImGui::Text("%d", r.losses);
            ImGui::TableNextColumn();
            ImGui::Text("%d", r.ties);
            ImGui::TableNextColumn();
            ImGui::Text("%.3f", r.pct);
            ImGui::TableNextColumn();
            ImGui::Text("%.1f", r.gamesBehind);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(r.streak.c_str());
        }
        ImGui::EndTable();
    }
    const LeagueSeason* ls = uni->Season(0);
    if (ls != nullptr && !ls->series.empty()) {
        ImGui::Spacing();
        ImGui::TextUnformatted("포스트시즌");
        const auto& def = uni->Pack().leagues[0];
        for (std::size_t r = 0; r < ls->series.size() && r < def.postseason.rounds.size(); ++r) {
            const auto& s = ls->series[r];
            if (!s.ready) {
                ImGui::TextDisabled("  %s 대기", def.postseason.rounds[r].nameKo.c_str());
                continue;
            }
            ImGui::Text("  %s  %s %d - %d %s%s", def.postseason.rounds[r].nameKo.c_str(), FrTeamName(s.higher).c_str(),
                        s.winsHigher, s.winsLower, FrTeamName(s.lower).c_str(),
                        s.done ? ("  → " + FrTeamName(s.winner)).c_str() : "");
        }
    }
}

void PlayApp::FrRecords()
{
    const LeagueSeason* ls = uni->Season(0);
    if (ls == nullptr) {
        return;
    }
    ImGui::RadioButton("우리 타자", &frRecordsWhat, 0);
    ImGui::SameLine();
    ImGui::RadioButton("우리 투수", &frRecordsWhat, 1);
    ImGui::SameLine();
    ImGui::RadioButton("리그 순위", &frRecordsWhat, 2);
    const stats::SeasonReport& rep = FrReport();
    if (frRecordsWhat == 2) {
        const char* keys[] = {"avg", "hr", "rbi", "ops", "sb", "war", "era", "w", "sv", "hld", "so_p", "war_p"};
        const char* names[] = {"타율", "홈런", "타점", "OPS", "도루", "타자 WAR", "평균자책", "승", "세이브", "홀드", "탈삼진", "투수 WAR"};
        if (ImGui::BeginTable("leaders", 4, ImGuiTableFlags_Borders)) {
            for (int i = 0; i < 12; ++i) {
                ImGui::TableNextColumn();
                ImGui::TextColored(ImVec4(0.6f, 0.85f, 1, 1), "%s", names[i]);
                auto l = stats::Leaders(rep, uni->StatsParams(), keys[i], 5);
                if (!l) {
                    continue;
                }
                int rank = 1;
                for (const auto& e : l.Value()) {
                    const std::string k = keys[i];
                    const bool rate = k == "avg" || k == "ops";
                    const bool two = k == "era" || k == "war" || k == "war_p";
                    char v[32];
                    std::snprintf(v, sizeof(v), rate ? "%.3f" : (two ? "%.2f" : "%.0f"), e.value);
                    const auto* pr = rep.Find(e.player);
                    const bool ours = pr != nullptr && !pr->teams.empty() && pr->teams.back() == myTeam;
                    ImGui::TextColored(ours ? ImVec4(1, 0.85f, 0.4f, 1) : ImVec4(0.9f, 0.9f, 0.9f, 1), "%d. %s %s", rank++,
                                       uni->Pack().GetPlayer(e.player).nameKo.c_str(), v);
                }
            }
            ImGui::EndTable();
        }
        return;
    }
    const bool bat = frRecordsWhat == 0;
    if (ImGui::BeginTable("teamrec", 12, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupScrollFreeze(0, 1);
        if (bat) {
            for (const char* h : {"이름", "경기", "타석", "타율", "출루", "장타", "OPS", "홈런", "타점", "도루", "wRC+", "WAR"}) {
                ImGui::TableSetupColumn(h);
            }
        } else {
            for (const char* h : {"이름", "경기", "선발", "이닝", "승", "패", "세", "홀", "평균자책", "탈삼진", "FIP", "WAR"}) {
                ImGui::TableSetupColumn(h);
            }
        }
        ImGui::TableHeadersRow();
        std::vector<const stats::PlayerReport*> rows;
        for (const auto& pr : rep.players) {
            if (pr.teams.empty() || pr.teams.back() != myTeam) {
                continue;
            }
            if ((bat && pr.bat.pa > 0) || (!bat && pr.pit.bf > 0)) {
                rows.push_back(&pr);
            }
        }
        std::sort(rows.begin(), rows.end(), [&](auto* a, auto* b) { return bat ? a->bat.pa > b->bat.pa : a->pit.outs > b->pit.outs; });
        for (const auto* pr : rows) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (ImGui::Selectable(uni->Pack().GetPlayer(pr->player).nameKo.c_str(), false)) {
                frPlayer = pr->player;
                tab = FranchiseTab::Player;
            }
            if (bat) {
                const auto& b = pr->bat;
                ImGui::TableNextColumn(); ImGui::Text("%d", b.g);
                ImGui::TableNextColumn(); ImGui::Text("%d", b.pa);
                ImGui::TableNextColumn(); ImGui::Text("%.3f", b.Avg());
                ImGui::TableNextColumn(); ImGui::Text("%.3f", b.Obp());
                ImGui::TableNextColumn(); ImGui::Text("%.3f", b.Slg());
                ImGui::TableNextColumn(); ImGui::Text("%.3f", b.Ops());
                ImGui::TableNextColumn(); ImGui::Text("%d", b.hr);
                ImGui::TableNextColumn(); ImGui::Text("%d", b.rbi);
                ImGui::TableNextColumn(); ImGui::Text("%d", b.sb);
                ImGui::TableNextColumn(); ImGui::Text("%.0f", pr->wrcPlus);
                ImGui::TableNextColumn(); ImGui::Text("%.2f", pr->batterWar);
            } else {
                const auto& p = pr->pit;
                ImGui::TableNextColumn(); ImGui::Text("%d", p.g);
                ImGui::TableNextColumn(); ImGui::Text("%d", p.gs);
                ImGui::TableNextColumn(); ImGui::TextUnformatted(p.IpText().c_str());
                ImGui::TableNextColumn(); ImGui::Text("%d", p.w);
                ImGui::TableNextColumn(); ImGui::Text("%d", p.l);
                ImGui::TableNextColumn(); ImGui::Text("%d", p.sv);
                ImGui::TableNextColumn(); ImGui::Text("%d", p.hld);
                ImGui::TableNextColumn(); ImGui::Text("%.2f", p.Era());
                ImGui::TableNextColumn(); ImGui::Text("%d", p.so);
                ImGui::TableNextColumn(); ImGui::Text("%.2f", pr->fip);
                ImGui::TableNextColumn(); ImGui::Text("%.2f", pr->pitcherWar);
            }
        }
        ImGui::EndTable();
    }
}

void PlayApp::FrPlayer()
{
    if (!frPlayer.IsValid()) {
        ImGui::TextDisabled("로스터나 기록 화면에서 선수 이름을 누르세요.");
        return;
    }
    const auto& pl = uni->Pack().GetPlayer(frPlayer);
    const universe::Person& p = uni->GetPerson(frPlayer);
    const auto& st = uni->State();
    if (opt.bigFont != nullptr) {
        ImGui::PushFont(opt.bigFont);
    }
    ImGui::Text("%s  #%d  OVR %d", pl.nameKo.c_str(), p.uniform, uni->Overall(frPlayer));
    if (opt.bigFont != nullptr) {
        ImGui::PopFont();
    }
    ImGui::Text("%s | %d세 (%d년생) | %s%s | %s투 %s타 | 주 포지션 %s", FrTeamName(p.org).c_str(), uni->Age(frPlayer, st.year),
                pl.birthYear, std::string(universe::PlayerStatusKo(p.status)).c_str(), p.registered ? " (1군)" : "",
                pl.throws == domain::Hand::Left ? "좌" : "우",
                pl.bats == domain::BatSide::Left ? "좌" : (pl.bats == domain::BatSide::Switch ? "양" : "우"),
                PosName(pl.primaryPosition));
    ImGui::Text("컨디션 %+d  사기 %d  피로 %d  | 1군 등록일수 %d (올해 %d)", p.condition, p.morale, p.fatigue, p.serviceDays,
                p.serviceThisSeason);
    if (p.injury.Active(st.date)) {
        ImGui::TextColored(ImVec4(1, 0.5f, 0.45f, 1), "부상: %s 까지", p.injury.until.ToString().c_str());
    }
    ImGui::Separator();
    if (pl.CanPitch()) {
        ImGui::Text("구위 %d  제구 %d  커맨드 %d  변화 %d  체력 %d  |  직구 %.0f km/h", pl.Pit(domain::PitAttr::Stf),
                    pl.Pit(domain::PitAttr::Ctl), pl.Pit(domain::PitAttr::Cmd), pl.Pit(domain::PitAttr::Brk),
                    pl.Pit(domain::PitAttr::Sta), pl.fastballKmh);
        std::string ars = "구종: ";
        for (const auto& a : pl.arsenal) {
            ars += uni->Pack().pitchTypes[a.typeIndex].nameKo + " ";
        }
        ImGui::TextUnformatted(ars.c_str());
    }
    if (pl.role != domain::RegisteredRole::Pitcher) {
        ImGui::Text("컨택 좌 %d 우 %d  파워 좌 %d 우 %d  선구 %d  주력 %d", pl.Bat(domain::BatAttr::ConL),
                    pl.Bat(domain::BatAttr::ConR), pl.Bat(domain::BatAttr::PowL), pl.Bat(domain::BatAttr::PowR),
                    pl.Bat(domain::BatAttr::Eye), pl.Bat(domain::BatAttr::Spd));
        std::string fl = "수비: ";
        for (std::size_t i = 1; i < domain::kPositionCount - 1; ++i) {
            if (pl.positionSkill[i] > 0) {
                fl += std::string(kPosShort[i]) + " " + std::to_string(pl.positionSkill[i]) + "  ";
            }
        }
        ImGui::TextUnformatted(fl.c_str());
    }
    ImGui::Separator();
    const LeagueSeason* ls = uni->Season(0);
    if (ls != nullptr) {
        const stats::SeasonReport& rep = FrReport();
        if (const auto* pr = rep.Find(frPlayer); pr != nullptr) {
            ImGui::Text("%d 시즌", st.year);
            if (pr->bat.pa > 0) {
                const auto& b = pr->bat;
                ImGui::Text("  타격: %d경기 %d타석 타율 %.3f 출루 %.3f 장타 %.3f  %d홈런 %d타점 %d도루  wRC+ %.0f  WAR %.2f", b.g,
                            b.pa, b.Avg(), b.Obp(), b.Slg(), b.hr, b.rbi, b.sb, pr->wrcPlus, pr->batterWar);
            }
            if (pr->pit.bf > 0) {
                const auto& q = pr->pit;
                ImGui::Text("  투구: %d경기(선발 %d) %s이닝 %d승 %d패 %d세 %d홀  평균자책 %.2f  탈삼진 %d  FIP %.2f  WAR %.2f", q.g,
                            q.gs, q.IpText().c_str(), q.w, q.l, q.sv, q.hld, q.Era(), q.so, pr->fip, pr->pitcherWar);
            }
        } else {
            ImGui::TextDisabled("올해 1군 기록 없음");
        }
    }
    if (p.org == myTeam && !uni->AiHandles(myTeam, 0)) {
        ImGui::Separator();
        if (p.registered) {
            if (ImGui::Button("1군 말소")) {
                (void)FrResult(uni->UserCommandRun(myTeam, "deregister", {pl.sourceId}));
            }
        } else if (p.status == universe::PlayerStatus::Active) {
            if (ImGui::Button("1군 등록")) {
                (void)FrResult(uni->UserCommandRun(myTeam, "register", {pl.sourceId}));
            }
        }
    }
}

void PlayApp::FrTransactions()
{
    ImGui::RadioButton("우리 구단", &frTxnFilter, 0);
    ImGui::SameLine();
    ImGui::RadioButton("전체", &frTxnFilter, 1);
    const auto& txns = uni->State().txns;
    if (ImGui::BeginTable("txn", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("날짜");
        ImGui::TableSetupColumn("구분");
        ImGui::TableSetupColumn("선수·구단");
        ImGui::TableSetupColumn("내용");
        ImGui::TableHeadersRow();
        int shownRows = 0;
        for (auto it = txns.rbegin(); it != txns.rend() && shownRows < 500; ++it) {
            const auto& t = *it;
            if (frTxnFilter == 0 && t.team != myTeam && t.team2 != myTeam) {
                continue;
            }
            ++shownRows;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(t.date.ToString().c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(std::string(universe::TxnTypeKo(t.type)).c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%s %s%s", t.player.IsValid() ? uni->Pack().GetPlayer(t.player).nameKo.c_str() : "",
                        FrTeamName(t.team).c_str(), t.team2.IsValid() ? (" → " + FrTeamName(t.team2)).c_str() : "");
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(t.note.c_str());
        }
        ImGui::EndTable();
    }
}

// ------------------------------------------------------------------ 자동 확인 시나리오 (화면 캡처용)

void PlayApp::FranchiseScenarioStart()
{
    const std::string& sc = opt.scenario;
    if (!loaded || (sc != "title" && sc != "franchise" && sc != "roster" && sc != "lineup" && sc != "live")) {
        return;
    }
    if (sc == "title") {
        screen = Screen::Title;
        return;
    }
    std::snprintf(savePathBuf, sizeof(savePathBuf), "%s", "saves/_scenario.kbu");
    if (!CreateFranchise(teams[teams.size() > 7 ? 7 : 0], 2026)) {
        return;
    }
    screen = Screen::Franchise;
    if (sc == "live") {
        liveMode.store(1);
        StartAdvance(1);
        return;
    }
    // 화면 스레드에서 직접 진행하므로 우리 경기는 자동으로 (경기 화면 없이)
    uni->SetLiveGame(nullptr);
    (void)uni->AdvanceTo(calendar::Date::FromYmd(uni->State().year, 4, 20));
    uni->SetLiveGame(bridge.get());
    tab = sc == "roster" ? FranchiseTab::Roster : (sc == "lineup" ? FranchiseTab::Lineup : FranchiseTab::Home);
    for (const auto& r : uni->Notices()) {
        frNotices.push_back(r);
    }
}

} // namespace kbu::play
