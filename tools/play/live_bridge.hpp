#pragma once
// 진행 스레드 ↔ 화면: 사용자 구단 경기를 경기 화면으로 넘기는 연결 (18 M3)
#include "play_app.hpp"

namespace kbu::play {

using namespace kbu::match;

class PlayApp::LiveBridge : public universe::ILiveGame
{
public:
    explicit LiveBridge(PlayApp& a) : app(a) {}

    // 진행 스레드: 경기 객체를 만들고 화면에 알린 뒤, 엔진에 사람 입력 창구를 넘긴다
    IHumanController* BeginLiveGame(const GameSetup& setup, const league::ScheduledGame&) override
    {
        const int mode = app.liveMode.load();
        if (mode == 2 || app.advCancel.load()) {
            return nullptr; // 자동
        }
        const int side = setup.away.team == app.myTeam ? kAway : kHome;
        ControlConfig ctl;
        if (mode == 0) {
            const auto s = static_cast<std::size_t>(side);
            ctl.pitching[s] = app.ctlPitch;
            ctl.batting[s] = app.ctlBat;
            ctl.tactics[s] = app.ctlTactics;
            ctl.running[s] = app.ctlRunning;
            ctl.clutchOnly = app.clutchOnly;
        }
        ctl.pace = true;
        game = std::make_unique<InteractiveGame>(app.uni->Pack(), app.ruleSet, *app.model, app.params);
        game->BeginExternal(setup, ctl);
        active = game.get(); // 화면이 소유권을 가져가도 진행 스레드는 이 포인터로 쓴다 (경기 끝·확인까지 살아 있음)
        {
            std::lock_guard<std::mutex> lock(app.liveMutex);
            app.liveAck = false;
            liveSetup = setup;
            liveSide = side;
        }
        app.liveReady.store(true);
        return game->Human();
    }

    IEventSink* LiveSink() override { return active != nullptr ? active->Sink() : nullptr; }

    // 화면이 경기를 다 보여 줄 때까지 다음 진행을 멈춘다
    void EndLiveGame(const Result<GameSummary>& result) override
    {
        if (active == nullptr) {
            return;
        }
        active->EndExternal(result);
        std::unique_lock<std::mutex> lock(app.liveMutex);
        app.liveCv.wait(lock, [&] { return app.liveAck || app.advCancel.load(); });
        active = nullptr;
    }

    std::unique_ptr<InteractiveGame> game; // 화면이 가져간다 (liveReady 이후)
    InteractiveGame* active = nullptr;     // 진행 스레드가 쓰는 지금 경기
    GameSetup liveSetup;
    int liveSide = kHome;

private:
    PlayApp& app;
};

} // namespace kbu::play
