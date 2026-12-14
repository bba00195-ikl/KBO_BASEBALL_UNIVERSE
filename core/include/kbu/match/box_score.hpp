#pragma once

#include "kbu/base/result.hpp"
#include "kbu/match/events.hpp"

#include <string>
#include <vector>

// 박스스코어 (12 §4.9). 이벤트 스트림만으로 집계한다 — 이벤트가 기록의 원본이다.
namespace kbu::match {

struct BatterLine
{
    PlayerId player;
    int team = kAway;
    int slot = -1;
    domain::Position position = domain::Position::DesignatedHitter;
    int pa = 0, ab = 0, r = 0, h = 0, d2 = 0, d3 = 0, hr = 0, rbi = 0;
    int bb = 0, ibb = 0, hbp = 0, so = 0, sf = 0, sh = 0, ci = 0, gidp = 0, roe = 0, fc = 0;
    int sb = 0, cs = 0;
};

struct PitcherLine
{
    PlayerId player;
    int team = kAway;
    bool starter = false;
    int outs = 0, bf = 0, pitches = 0, strikes = 0, h = 0, r = 0, er = 0, bb = 0, ibb = 0, hbp = 0, so = 0, hr = 0;
    int wp = 0, bk = 0;
    bool win = false, loss = false, save = false, hold = false, blownSave = false;
};

struct FielderLine
{
    PlayerId player;
    int team = kAway;
    int po = 0, a = 0, e = 0;
};

struct TeamBox
{
    TeamId team;
    int runs = 0;
    int hits = 0;
    int errors = 0;
    std::vector<int> lineScore; // 이닝별 득점
};

struct BoxScore
{
    std::array<TeamBox, 2> teams;
    std::vector<BatterLine> batters;   // 등장 순서
    std::vector<PitcherLine> pitchers; // 등판 순서
    std::vector<FielderLine> fielders;
    int innings = 0;
    bool tie = false;
    bool called = false;
    bool finished = false;
    std::uint64_t seed = 0;
    double temperatureC = 0.0;

    const BatterLine* FindBatter(PlayerId id) const;
    const PitcherLine* FindPitcher(PlayerId id) const;
};

// 이벤트 → 박스스코어
class BoxScoreBuilder : public IEventSink
{
public:
    void OnEvent(const GameEvent& e) override;
    const BoxScore& Box() const { return box; }

private:
    BatterLine& Batter(PlayerId id, int team);
    PitcherLine& Pitcher(PlayerId id, int team);
    FielderLine& Fielder(PlayerId id, int team);

    BoxScore box;
};

BoxScore BuildBoxScore(const std::vector<GameEvent>& events);

// 기록 정합성 검사 (12 §4.9). 위반 목록을 돌려준다 (비어 있으면 정상).
std::vector<std::string> CheckConsistency(const BoxScore& box, const std::vector<GameEvent>& events);

} // namespace kbu::match
