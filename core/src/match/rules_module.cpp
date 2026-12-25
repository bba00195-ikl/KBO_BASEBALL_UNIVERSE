#include "kbu/match/rules_module.hpp"

#include <algorithm>
#include <climits>
#include <set>

namespace kbu::match {
namespace {

using domain::Position;

Error Violation(std::string message)
{
    return MakeError(ErrorCode::RuleViolation, std::move(message));
}

Status ValidateLineup(const LineupData& l, bool dh)
{
    std::set<std::uint32_t> players;
    std::array<int, domain::kPositionCount> posCount{};
    for (std::size_t i = 0; i < 9; ++i) {
        if (!l.order[i].IsValid() || !players.insert(l.order[i].value).second) {
            return Violation("라인업: 타순 선수 누락 또는 중복");
        }
        ++posCount[domain::PositionIndex(l.positions[i])];
    }
    if (!l.pitcher.IsValid()) {
        return Violation("라인업: 선발 투수 누락");
    }
    for (std::size_t p = 1; p < 9; ++p) { // 포수 ~ 우익수
        if (posCount[p] != 1) {
            return Violation("라인업: 수비 위치 누락 또는 중복");
        }
    }
    const int pitcherSlotCount = posCount[domain::PositionIndex(Position::Pitcher)];
    const int dhCount = posCount[domain::PositionIndex(Position::DesignatedHitter)];
    if (dh) {
        if (dhCount != 1 || pitcherSlotCount != 0 || players.contains(l.pitcher.value)) {
            return Violation("라인업: DH 경기는 지명타자 1명, 투수는 타순 밖");
        }
    } else {
        if (dhCount != 0 || pitcherSlotCount != 1) {
            return Violation("라인업: DH 없는 경기는 투수가 타순에 포함");
        }
        for (std::size_t i = 0; i < 9; ++i) {
            if (l.positions[i] == Position::Pitcher && l.order[i] != l.pitcher) {
                return Violation("라인업: 투수 타순 선수와 선발 투수 불일치");
            }
        }
    }
    return Status::Success();
}

} // namespace

bool IsSaveSituationAtEntry(const PitcherAppearance& a)
{
    return a.entryLead > 0 && (a.entryLead <= 3 || a.entryLead <= a.entryRunnersOn + 2);
}

bool IsSaveEligible(const PitcherAppearance& a)
{
    if (a.starter || a.outsRecorded < 1 || a.entryLead <= 0 || a.leadLostWhilePitching) {
        return false;
    }
    return (a.entryLead <= 3 && a.outsRecorded >= 3) || a.entryLead <= a.entryRunnersOn + 2 || a.outsRecorded >= 9;
}

RulesModule::RulesModule(const rules::RuleSet& ruleSet, IEventSink* sink) : ruleSet(ruleSet), sink(sink) {}

void RulesModule::Emit(EventType type, EventPayload data)
{
    GameEvent e;
    e.seq = seq++;
    e.type = type;
    e.snap = state.Snapshot();
    e.data = std::move(data);
    QuantizeEvent(e);
    if (sink != nullptr) {
        sink->OnEvent(e);
    }
}

PitcherAppearance& RulesModule::CurrentAppearance(int team)
{
    KBU_ASSERT(state.currentAppearance[static_cast<std::size_t>(team)] >= 0);
    return state.appearances[static_cast<std::size_t>(state.currentAppearance[static_cast<std::size_t>(team)])];
}

void RulesModule::OpenAppearance(int team, PlayerId pitcher, bool starter)
{
    if (state.currentAppearance[static_cast<std::size_t>(team)] >= 0) {
        CurrentAppearance(team).active = false;
    }
    PitcherAppearance a;
    a.pitcher = pitcher;
    a.team = team;
    a.starter = starter;
    a.entryLead = state.Lead(team);
    a.entryRunnersOn = team == state.FieldingTeam() ? state.RunnersOn() : 0;
    a.entryHalfIndex = state.halfIndex;
    a.entryOuts = state.outs;
    a.entryEarnedOuts = state.earnedOuts;
    state.appearances.push_back(a);
    state.currentAppearance[static_cast<std::size_t>(team)] = static_cast<int>(state.appearances.size()) - 1;
}

Status RulesModule::StartGame(const GameStartData& start, const LineupData& away, const LineupData& home)
{
    if (state.started) {
        return Violation("이미 시작된 경기");
    }
    const bool dh = ruleSet.game.designatedHitter;
    for (const LineupData* l : {&away, &home}) {
        Status st = ValidateLineup(*l, dh);
        if (!st) {
            return st;
        }
    }
    std::set<std::uint32_t> awayPlayers{away.pitcher.value};
    for (const PlayerId p : away.order) {
        awayPlayers.insert(p.value);
    }
    if (awayPlayers.contains(home.pitcher.value)) {
        return Violation("라인업: 양 팀에 같은 선수");
    }
    for (const PlayerId p : home.order) {
        if (awayPlayers.contains(p.value)) {
            return Violation("라인업: 양 팀에 같은 선수");
        }
    }
    for (int t = 0; t < 2; ++t) {
        const LineupData& l = t == kAway ? away : home;
        TeamState& ts = state.teams[static_cast<std::size_t>(t)];
        ts.team = t == kAway ? start.away : start.home;
        ts.order = l.order;
        ts.positions = l.positions;
        ts.pitcher = l.pitcher;
        ts.dhActive = dh;
    }
    state.started = true;
    Emit(EventType::GameStart, start);
    LineupData a = away;
    a.team = kAway;
    LineupData h = home;
    h.team = kHome;
    Emit(EventType::LineupSet, a);
    Emit(EventType::LineupSet, h);
    OpenAppearance(kAway, away.pitcher, true);
    OpenAppearance(kHome, home.pitcher, true);
    if (ruleSet.game.homeBatsOnly) {
        state.half = Half::Bottom; // 쇼다운: 1회말부터 홈만 공격
    }
    StartHalfInning();
    return Status::Success();
}

Status RulesModule::CheckPlayable() const
{
    if (!state.started || state.final) {
        return Violation("진행 중인 경기가 아님");
    }
    if (awaitingPlay) {
        return Violation("인플레이 결과(ApplyPlay)가 먼저 필요함");
    }
    const TeamState& def = state.Defense();
    if (def.IsRemoved(def.pitcher)) {
        return Violation("수비 팀 투수 교체가 필요함 (교체된 투수)");
    }
    return Status::Success();
}

bool RulesModule::IsInfieldFlySituation() const
{
    return state.outs < 2 && state.bases[0].has_value() && state.bases[1].has_value();
}

bool RulesModule::CanBatterRunOnDroppedThirdStrike() const
{
    return !state.bases[0].has_value() || state.outs == 2;
}

Result<PitchApplied> RulesModule::ApplyPitch(const PitchResultData& pitch, bool thirdStrikeCaught)
{
    Status st = CheckPlayable();
    if (!st) {
        return st.GetError();
    }
    ++CurrentAppearance(state.FieldingTeam()).pitches;
    ++state.paPitches;
    Emit(EventType::PitchResult, pitch);

    PitchApplied applied;
    switch (pitch.call) {
    case PitchCall::Ball:
        if (++state.balls == 4) {
            st = ForcedAdvance(PaResult::Walk, true, {});
            applied.paEnded = true;
        }
        break;
    case PitchCall::CalledStrike:
    case PitchCall::SwingingStrike:
        st = ApplyStrike(thirdStrikeCaught, true, applied);
        break;
    case PitchCall::FoulTip:
    case PitchCall::FoulBunt:
        st = ApplyStrike(true, false, applied);
        break;
    case PitchCall::Foul:
        if (state.strikes < 2) {
            ++state.strikes;
        }
        break;
    case PitchCall::HitByPitch:
        st = ForcedAdvance(PaResult::HitByPitch, true, {});
        applied.paEnded = true;
        break;
    case PitchCall::InPlay:
        awaitingPlay = true;
        applied.awaitingPlay = true;
        break;
    }
    if (!st) {
        return st.GetError();
    }
    return applied;
}

Status RulesModule::ApplyStrike(bool thirdStrikeCaught, bool canDrop, PitchApplied& applied)
{
    if (++state.strikes < 3) {
        return Status::Success();
    }
    if (canDrop && !thirdStrikeCaught && CanBatterRunOnDroppedThirdStrike()) {
        awaitingPlay = true;
        awaitingDroppedThird = true;
        applied.awaitingPlay = true;
        return Status::Success();
    }
    // 삼진 아웃 (낫아웃 불가 상황이면 공을 놓쳐도 아웃, 06 §4.2.1)
    PlayResult k;
    k.kind = PlayKind::DroppedThirdStrike;
    k.moves.push_back(RunnerMove{kBatter, 1, true, OutKind::Strikeout, false, 0});
    k.credits.push_back(FieldingCredit{Position::Catcher, CreditKind::Putout});
    applied.paEnded = true;
    return ApplyMoves(k, true, PaResult::Strikeout);
}

Status RulesModule::ApplyClockViolation(rules::ClockPenalty penalty)
{
    Status st = CheckPlayable();
    if (!st) {
        return st;
    }
    ClockViolationData d;
    switch (penalty) {
    case rules::ClockPenalty::None:
        return Status::Success();
    case rules::ClockPenalty::Ball:
        d.byPitcher = true;
        d.penalty = PitchCall::Ball;
        Emit(EventType::PitchClockViolation, d);
        if (++state.balls == 4) {
            return ForcedAdvance(PaResult::Walk, true, {});
        }
        return Status::Success();
    case rules::ClockPenalty::Strike: {
        d.byPitcher = false;
        d.penalty = PitchCall::CalledStrike;
        Emit(EventType::PitchClockViolation, d);
        PitchApplied applied;
        return ApplyStrike(true, false, applied);
    }
    case rules::ClockPenalty::Balk:
        return ApplyBalk();
    }
    return Status::Success();
}

Status RulesModule::ApplyIntentionalWalk()
{
    Status st = CheckPlayable();
    if (!st) {
        return st;
    }
    return ForcedAdvance(PaResult::IntentionalWalk, true, {});
}

Status RulesModule::ApplyCatcherInterference()
{
    Status st = CheckPlayable();
    if (!st) {
        return st;
    }
    return ForcedAdvance(PaResult::CatcherInterference, false, {FieldingCredit{Position::Catcher, CreditKind::Error}});
}

Status RulesModule::ApplyBalk()
{
    Status st = CheckPlayable();
    if (!st) {
        return st;
    }
    if (state.RunnersOn() == 0) {
        // 주자 없을 때의 반칙 투구 = 볼
        auto r = ApplyPitch(PitchCall::Ball);
        return r ? Status::Success() : Status(r.GetError());
    }
    Emit(EventType::Balk, NoData{});
    PlayResult play;
    play.kind = PlayKind::Balk;
    for (int b = 3; b >= 1; --b) {
        if (state.bases[static_cast<std::size_t>(b - 1)]) {
            play.moves.push_back(RunnerMove{b, b + 1, false, OutKind::None, false, 0});
        }
    }
    return ApplyMoves(play, false, std::nullopt);
}

Status RulesModule::ForcedAdvance(PaResult result, bool batterEarned, std::vector<FieldingCredit> credits)
{
    PlayResult play;
    play.kind = PlayKind::ForcedAdvance;
    play.credits = std::move(credits);
    play.moves.push_back(RunnerMove{kBatter, 1, false, OutKind::None, false, 0});
    if (state.bases[0]) {
        play.moves.push_back(RunnerMove{1, 2, false, OutKind::None, false, 0});
        if (state.bases[1]) {
            play.moves.push_back(RunnerMove{2, 3, false, OutKind::None, false, 0});
            if (state.bases[2]) {
                play.moves.push_back(RunnerMove{3, kHomePlate, false, OutKind::None, false, 0});
            }
        }
    }
    return ApplyMoves(play, true, result, batterEarned);
}

Status RulesModule::ApplyPlay(const PlayResult& play)
{
    if (!state.started || state.final) {
        return Violation("진행 중인 경기가 아님");
    }
    const bool batterPlay = play.kind == PlayKind::InPlay || play.kind == PlayKind::DroppedThirdStrike;
    if (play.kind == PlayKind::Balk || play.kind == PlayKind::ForcedAdvance) {
        return Violation("보크·밀어내기는 전용 함수로 적용");
    }
    if (play.kind == PlayKind::InPlay && (!awaitingPlay || awaitingDroppedThird)) {
        return Violation("인플레이 판정(PitchCall::InPlay) 없이 인플레이 결과 적용");
    }
    if (play.kind == PlayKind::DroppedThirdStrike && !awaitingDroppedThird) {
        return Violation("낫아웃 상황이 아님");
    }
    if (!batterPlay) {
        Status st = CheckPlayable();
        if (!st) {
            return st;
        }
    }
    if (play.kind == PlayKind::DroppedThirdStrike) {
        return ApplyMoves(play, true, PaResult::Strikeout);
    }
    return ApplyMoves(play, batterPlay, std::nullopt);
}

Status RulesModule::ApplyMoves(const PlayResult& input, bool batterPlay, std::optional<PaResult> forcedResult,
                               bool batterEarned)
{
    PlayResult play = input;
    const int outsBefore = state.outs;
    const int earnedOutsBefore = state.earnedOuts;
    const PlayerId batter = state.CurrentBatter();
    const PlayerId pitcher = state.CurrentPitcher();

    // 1. 검증
    std::array<bool, 4> seen{};
    int batterMoveIdx = -1;
    for (std::size_t i = 0; i < play.moves.size(); ++i) {
        const RunnerMove& m = play.moves[i];
        if (m.from < 0 || m.from > 3 || m.to < 1 || m.to > kHomePlate) {
            return Violation("주자 이동: 루 번호 범위 오류");
        }
        if (seen[static_cast<std::size_t>(m.from)]) {
            return Violation("주자 이동: 같은 주자 중복");
        }
        seen[static_cast<std::size_t>(m.from)] = true;
        if (m.from == kBatter) {
            if (!batterPlay) {
                return Violation("주자 이동: 타석 플레이가 아닌데 타자 이동");
            }
            batterMoveIdx = static_cast<int>(i);
        } else if (!state.bases[static_cast<std::size_t>(m.from - 1)]) {
            return Violation("주자 이동: 빈 루에서 출발");
        }
        if (m.to < m.from) {
            return Violation("주자 이동: 역방향 이동");
        }
        if (m.out && m.outKind == OutKind::None) {
            return Violation("주자 이동: 아웃 종류 누락");
        }
        if (!m.out && m.outKind != OutKind::None) {
            return Violation("주자 이동: 세이프인데 아웃 종류 지정");
        }
    }
    if (batterPlay && batterMoveIdx < 0) {
        return Violation("타석 플레이에 타자 이동이 없음");
    }

    // 인필드 플라이 (06 §4.2.1): 타자 자동 아웃, 포스 상태 해제
    const bool infieldFly = batterPlay && play.kind == PlayKind::InPlay && play.infieldCatchable &&
                            (play.battedBall == BattedBallType::PopUp || play.battedBall == BattedBallType::FlyBall) &&
                            IsInfieldFlySituation();
    if (infieldFly) {
        RunnerMove& bm = play.moves[static_cast<std::size_t>(batterMoveIdx)];
        bm.out = true;
        bm.outKind = OutKind::InfieldFly;
        bm.to = 1;
        bm.onError = false;
        for (const RunnerMove& m : play.moves) {
            if (m.outKind == OutKind::Force) {
                return Violation("인필드 플라이 선언 후에는 포스 아웃 불가");
            }
        }
        play.cleanHitBases = 0;
        play.batterReachedOnError = false;
    }

    // 최종 위치 충돌·추월 검사 (세이프 주자 + 움직이지 않은 주자)
    struct Pos
    {
        int from;
        int to;
    };
    std::vector<Pos> safe;
    for (int b = 1; b <= 3; ++b) {
        if (state.bases[static_cast<std::size_t>(b - 1)] && !seen[static_cast<std::size_t>(b)]) {
            safe.push_back({b, b});
        }
    }
    for (const RunnerMove& m : play.moves) {
        if (!m.out) {
            safe.push_back({m.from, m.to});
        }
    }
    for (std::size_t i = 0; i < safe.size(); ++i) {
        for (std::size_t j = 0; j < safe.size(); ++j) {
            if (i == j) {
                continue;
            }
            if (safe[i].to == safe[j].to && safe[i].to != kHomePlate) {
                return Violation("주자 이동: 같은 루에 두 주자");
            }
            if (safe[i].from < safe[j].from && safe[i].to > safe[j].to) {
                return Violation("주자 이동: 앞 주자 추월");
            }
        }
    }

    // 2. 시간 순 처리: 세 번째 아웃 시각과 득점 인정 여부 (타임 플레이)
    std::vector<std::size_t> order(play.moves.size());
    for (std::size_t i = 0; i < order.size(); ++i) {
        order[i] = i;
    }
    // 같은 시각이면 앞 주자(높은 루)부터 처리한다.
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        const RunnerMove& ma = play.moves[a];
        const RunnerMove& mb = play.moves[b];
        return ma.timeMs != mb.timeMs ? ma.timeMs < mb.timeMs : ma.from > mb.from;
    });
    int outsCount = outsBefore;
    int thirdOutTime = INT_MAX;
    bool noRunsCount = false;
    for (std::size_t i : order) {
        const RunnerMove& m = play.moves[i];
        if (!m.out || outsCount >= 3) {
            continue;
        }
        if (++outsCount == 3) {
            thirdOutTime = m.timeMs;
            // 세 번째 아웃이 타자주자(1루 도달 전) 또는 포스 아웃이면 득점 없음 (5.08(a))
            noRunsCount = m.from == kBatter || m.outKind == OutKind::Force || m.outKind == OutKind::Appeal;
        }
    }
    const int playOuts = std::min(outsCount, 3) - outsBefore;

    std::vector<std::size_t> scoring;
    if (!noRunsCount) {
        for (std::size_t i : order) {
            const RunnerMove& m = play.moves[i];
            if (!m.out && m.to == kHomePlate && m.timeMs < thirdOutTime) {
                scoring.push_back(i);
            }
        }
    }

    // 끝내기: 결승 주자 득점까지만 인정, 홈런은 전부 인정 (06 §4.2.1)
    const bool batterHomeRun = batterPlay && batterMoveIdx >= 0 &&
                               !play.moves[static_cast<std::size_t>(batterMoveIdx)].out &&
                               play.moves[static_cast<std::size_t>(batterMoveIdx)].to == kHomePlate &&
                               play.cleanHitBases == 4;
    int winningRunnerFrom = -1;
    if (!ruleSet.game.homeBatsOnly && state.half == Half::Bottom && state.inning >= ruleSet.game.regulationInnings &&
        state.Lead(kHome) <= 0) {
        const std::size_t needed = static_cast<std::size_t>(-state.Lead(kHome) + 1);
        if (scoring.size() >= needed) {
            winningRunnerFrom = play.moves[scoring[needed - 1]].from;
            if (!batterHomeRun) {
                scoring.resize(needed);
            }
        }
    }

    // 3. 기록 분류 (Scorer)
    const bool anyForceOut =
        std::any_of(play.moves.begin(), play.moves.end(), [](const RunnerMove& m) {
            return m.out && m.outKind == OutKind::Force;
        });
    PaResult result = PaResult::Out;
    if (batterPlay) {
        const RunnerMove& bm = play.moves[static_cast<std::size_t>(batterMoveIdx)];
        if (forcedResult) {
            result = *forcedResult;
        } else if (bm.out) {
            const bool runnerAdvanced = std::any_of(play.moves.begin(), play.moves.end(), [](const RunnerMove& m) {
                return m.from > 0 && !m.out && m.to > m.from;
            });
            const bool flyCatch = bm.outKind == OutKind::Fly;
            if (playOuts >= 2) {
                result = PaResult::DoublePlay;
            } else if (play.bunt && outsBefore < 2 && runnerAdvanced) {
                result = PaResult::SacrificeBunt;
            } else if (flyCatch && !play.bunt && outsBefore < 2 && !scoring.empty() &&
                       (play.battedBall == BattedBallType::FlyBall || play.battedBall == BattedBallType::LineDrive)) {
                result = PaResult::SacrificeFly;
            } else {
                result = PaResult::Out;
            }
        } else if (play.cleanHitBases > 0) {
            int bases = std::min(play.cleanHitBases, 4);
            if (winningRunnerFrom >= 0 && !batterHomeRun) {
                bases = std::min(bases, std::max(1, 4 - winningRunnerFrom)); // 9.06(f)
            }
            result = bases == 1 ? PaResult::Single
                     : bases == 2 ? PaResult::Double
                     : bases == 3 ? PaResult::Triple
                                  : PaResult::HomeRun;
        } else if (play.batterReachedOnError) {
            result = PaResult::ReachedOnError;
        } else {
            result = PaResult::FieldersChoice;
        }
    }
    const bool gidp = batterPlay && result == PaResult::DoublePlay && play.battedBall == BattedBallType::GroundBall &&
                      (anyForceOut || play.moves[static_cast<std::size_t>(batterMoveIdx)].out);
    const bool rbiEligible = batterPlay && result != PaResult::ReachedOnError && result != PaResult::Strikeout &&
                             !(result == PaResult::DoublePlay && anyForceOut);

    // 타자 주자 정보: 9.16(g) 야수선택으로 포스 아웃된 주자의 책임 투수를 승계
    Runner batterRunner{batter, pitcher, batterEarned && !play.batterReachedOnError};
    if (batterPlay && batterMoveIdx >= 0 && play.moves[static_cast<std::size_t>(batterMoveIdx)].onError &&
        result == PaResult::Strikeout) {
        batterRunner.earned = false; // 포일·실책 낫아웃 출루
    }
    if (result == PaResult::FieldersChoice) {
        for (const RunnerMove& m : play.moves) {
            if (m.from > 0 && m.out && m.outKind == OutKind::Force) {
                batterRunner.responsiblePitcher = state.bases[static_cast<std::size_t>(m.from - 1)]->responsiblePitcher;
                break;
            }
        }
    }
    auto runnerFor = [&](int from) -> Runner {
        return from == kBatter ? batterRunner : *state.bases[static_cast<std::size_t>(from - 1)];
    };

    // 4. 새 베이스 상태 계산
    std::array<std::optional<Runner>, 3> newBases{};
    for (int b = 1; b <= 3; ++b) {
        if (state.bases[static_cast<std::size_t>(b - 1)] && !seen[static_cast<std::size_t>(b)]) {
            newBases[static_cast<std::size_t>(b - 1)] = state.bases[static_cast<std::size_t>(b - 1)];
        }
    }
    for (const RunnerMove& m : play.moves) {
        if (!m.out && m.to <= 3) {
            newBases[static_cast<std::size_t>(m.to - 1)] = runnerFor(m.from);
        }
    }

    // 5. 이벤트·득점·아웃 적용 (시간 순)
    int rbiCount = 0;
    int outsApplied = 0;
    for (std::size_t i : order) {
        const RunnerMove& m = play.moves[i];
        const Runner r = runnerFor(m.from);
        if (m.out) {
            if (outsBefore + outsApplied >= 3) {
                continue;
            }
            ++outsApplied;
            ++state.outs;
            Emit(EventType::Out, OutData{r.player, m.to, m.outKind});
            continue;
        }
        if (m.to == kHomePlate) {
            if (std::find(scoring.begin(), scoring.end(), i) == scoring.end()) {
                continue;
            }
            // 책임 투수 개인 기준 재구성 아웃 (9.16(i)): 이번 이닝 중간에 오른 투수는 등판 시점의 실제 아웃부터
            int personalOutsBefore = earnedOutsBefore;
            for (auto it = state.appearances.rbegin(); it != state.appearances.rend(); ++it) {
                if (it->pitcher == r.responsiblePitcher && it->team == state.FieldingTeam()) {
                    if (it->entryHalfIndex == state.halfIndex) {
                        personalOutsBefore = it->entryOuts + (earnedOutsBefore - it->entryEarnedOuts);
                    }
                    break;
                }
            }
            const bool earned =
                r.earned && !m.onError && personalOutsBefore < 3 && play.kind != PlayKind::PassedBall;
            const bool rbi = rbiEligible && !m.onError;
            rbiCount += rbi ? 1 : 0;
            ScoreRun(r, rbi, earned, rbi ? batter : PlayerId{});
        } else if (m.to > m.from) {
            Emit(EventType::RunnerAdvance, RunnerAdvanceData{r.player, m.from, m.to, m.onError, play.kind});
        }
    }
    if (state.outs < 3) {
        state.bases = newBases;
    }

    // 6. 수비 기록·자책점 재구성
    for (const FieldingCredit& c : play.credits) {
        if (c.kind == CreditKind::Error) {
            ++state.Defense().errors;
        }
        Emit(EventType::FieldingCredit,
             FieldingCreditData{state.FieldingTeam(), state.Defense().FielderAt(c.position), c.position, c.kind});
    }
    state.earnedOuts += playOuts + play.errorPreventedOuts + (play.batterReachedOnError ? 1 : 0);
    CurrentAppearance(state.FieldingTeam()).outsRecorded += playOuts;

    awaitingPlay = false;
    awaitingDroppedThird = false;
    if (batterPlay) {
        EndPlateAppearance(result, rbiCount, play.battedBall, gidp);
    }

    // 7. 경기·이닝 종료
    if (ruleSet.game.homeBatsOnly) {
        if (ShowdownDone()) {
            FinishGame();
        } else if (state.outs >= 3) {
            EndHalfInning();
        }
        return Status::Success();
    }
    if (state.half == Half::Bottom && state.inning >= ruleSet.game.regulationInnings && state.Lead(kHome) > 0) {
        FinishGame();
    } else if (state.outs >= 3) {
        EndHalfInning();
    }
    return Status::Success();
}

void RulesModule::ScoreRun(const Runner& runner, bool rbi, bool earned, PlayerId batter)
{
    const int team = state.BattingTeam();
    const int def = state.FieldingTeam();
    const int prevLead = state.Lead(team);
    TeamState& off = state.teams[static_cast<std::size_t>(team)];
    ++off.runs;
    ++off.lineScore.back();
    for (auto it = state.appearances.rbegin(); it != state.appearances.rend(); ++it) {
        if (it->team == def && it->pitcher == runner.responsiblePitcher) {
            ++it->runsAllowed;
            it->earnedRuns += earned ? 1 : 0;
            break;
        }
    }
    PitcherAppearance& cur = CurrentAppearance(def);
    if (cur.entryLead > 0 && state.Lead(def) <= 0) {
        cur.leadLostWhilePitching = true;
    }
    if (prevLead == 0 && state.Lead(team) == 1) {
        state.leadChanges.push_back(LeadChange{team, off.pitcher, runner.responsiblePitcher});
    }
    Emit(EventType::Run, RunData{runner.player, runner.responsiblePitcher, batter, rbi, earned});
}

void RulesModule::EndPlateAppearance(PaResult result, int rbi, BattedBallType battedBall, bool gidp)
{
    TeamState& off = state.Offense();
    if (IsHit(result)) {
        ++off.hits;
    }
    PlateAppearanceEndData d;
    d.batter = off.order[static_cast<std::size_t>(off.nextSlot)];
    d.pitcher = state.CurrentPitcher();
    d.result = result;
    d.rbi = rbi;
    d.pitches = state.paPitches;
    d.battedBall = battedBall;
    d.groundIntoDoublePlay = gidp;
    Emit(EventType::PlateAppearanceEnd, d);
    ++CurrentAppearance(state.FieldingTeam()).battersFaced;
    off.nextSlot = (off.nextSlot + 1) % 9;
    state.balls = 0;
    state.strikes = 0;
    state.paPitches = 0;
}

void RulesModule::StartHalfInning()
{
    state.Offense().lineScore.push_back(0);
    Emit(EventType::InningStart, NoData{});
    if (ruleSet.game.extraInningRunner && state.inning > ruleSet.game.regulationInnings) {
        // 승부치기: 직전 타순 타자가 2루 주자 (비자책)
        const TeamState& off = state.Offense();
        const PlayerId runner = off.order[static_cast<std::size_t>((off.nextSlot + 8) % 9)];
        state.bases[1] = Runner{runner, state.CurrentPitcher(), false};
        Emit(EventType::RunnerAdvance, RunnerAdvanceData{runner, 0, 2, false, PlayKind::ForcedAdvance});
    }
}

void RulesModule::EndHalfInning()
{
    Emit(EventType::InningEnd, NoData{});
    state.outs = 0;
    state.balls = 0;
    state.strikes = 0;
    state.paPitches = 0;
    state.earnedOuts = 0;
    state.bases = {};
    for (int t = 0; t < 2; ++t) {
        CurrentAppearance(t).visitsThisInning = 0;
    }
    const int reg = ruleSet.game.regulationInnings;
    if (ruleSet.game.homeBatsOnly) { // 쇼다운: 말만 이어서 친다
        const int limit = ruleSet.game.outsLimit;
        if (ShowdownDone() || (limit > 0 && 3 * state.inning >= limit) || state.inning >= ruleSet.game.maxInnings) {
            FinishGame();
            return;
        }
        ++state.inning;
        ++state.halfIndex;
        StartHalfInning();
        return;
    }
    if (state.half == Half::Top) {
        if (state.inning >= reg && state.Lead(kHome) > 0) {
            FinishGame(); // 말 공격 불필요
            return;
        }
        state.half = Half::Bottom;
    } else {
        if (state.inning >= reg && state.Lead(kHome) != 0) {
            FinishGame();
            return;
        }
        if (state.inning >= ruleSet.game.maxInnings) {
            state.tie = true; // 연장 상한 도달 무승부 (05 §3)
            FinishGame();
            return;
        }
        ++state.inning;
        state.half = Half::Top;
    }
    ++state.halfIndex;
    StartHalfInning();
}

bool RulesModule::ShowdownDone() const
{
    const rules::GameRules& g = ruleSet.game;
    if (g.runTarget > 0 && state.teams[kHome].runs >= g.runTarget) {
        return true;
    }
    // 이닝마다 3아웃: 지난 이닝 아웃 + 이번 이닝 아웃
    return g.outsLimit > 0 && 3 * (state.inning - 1) + state.outs >= g.outsLimit;
}

void RulesModule::FinishGame()
{
    state.final = true;
    GameEndData d;
    d.scoreAway = state.teams[kAway].runs;
    d.scoreHome = state.teams[kHome].runs;
    d.innings = state.inning;
    d.tie = state.tie || ((state.called || ruleSet.game.homeBatsOnly) && d.scoreAway == d.scoreHome);
    d.called = state.called;
    state.tie = d.tie;
    if (!d.tie && !state.noGame && !ruleSet.game.homeBatsOnly) { // 쇼다운은 승패 투수를 가리지 않는다
        d.decisions = DecidePitchers();
    }
    for (auto& a : state.appearances) {
        a.active = false;
    }
    Emit(EventType::GameEnd, d);
}

PitcherDecisions RulesModule::DecidePitchers() const
{
    PitcherDecisions out;
    const int winner = state.Lead(kHome) > 0 ? kHome : kAway;
    const LeadChange* lc = nullptr;
    for (const auto& c : state.leadChanges) {
        if (c.team == winner) {
            lc = &c;
        }
    }
    KBU_ASSERT(lc != nullptr);

    // 승리 투수: 리드를 잡을 때의 투수. 선발은 5이닝(경기 6이닝 미만이면 4이닝) 이상 필요 (9.17(b))
    const int requiredOuts = state.inning >= 6 ? 15 : 12;
    const PitcherAppearance* winApp = nullptr;
    for (const auto& a : state.appearances) {
        if (a.team == winner && a.pitcher == lc->pitcherOfRecord) {
            winApp = &a;
            break;
        }
    }
    KBU_ASSERT(winApp != nullptr);
    out.win = winApp->pitcher;
    // 구원 투수의 효과 점수 (기록원 판단의 대용): 잡은 아웃 - 내보낸 주자·실점 가중 (06 §4.3, 9.17(b)(c))
    auto effectiveness = [](const PitcherAppearance& a) {
        const int baserunners = std::max(0, a.battersFaced - a.outsRecorded);
        return a.outsRecorded * 1.0 - 0.5 * baserunners - 3.0 * a.runsAllowed;
    };
    if (winApp->starter && winApp->outsRecorded < requiredOuts) {
        // 9.17(b): 선발이 요건 미달 → 가장 효과적인 구원 투수 (동률이면 먼저 등판)
        const PitcherAppearance* best = nullptr;
        for (const auto& a : state.appearances) {
            if (a.team == winner && !a.starter && (best == nullptr || effectiveness(a) > effectiveness(*best))) {
                best = &a;
            }
        }
        if (best != nullptr) {
            out.win = best->pitcher;
        }
    } else if (!winApp->starter && (winApp->outsRecorded <= 1 || winApp->runsAllowed >= 2)) {
        // 9.17(c): 짧거나 비효율적으로 던진 구원 투수 뒤에 리드를 지킨 효과적인 구원 투수가 있으면 그에게
        const PitcherAppearance* best = nullptr;
        bool after = false;
        for (const auto& a : state.appearances) {
            if (&a == winApp) {
                after = true;
                continue;
            }
            if (!after || a.team != winner || a.outsRecorded < 3 || a.runsAllowed > 0) {
                continue;
            }
            if (best == nullptr || effectiveness(a) > effectiveness(*best)) {
                best = &a;
            }
        }
        if (best != nullptr && effectiveness(*best) > effectiveness(*winApp)) {
            out.win = best->pitcher;
        }
    }
    out.loss = lc->losingPitcher;

    std::array<int, 2> lastApp{-1, -1};
    for (std::size_t i = 0; i < state.appearances.size(); ++i) {
        lastApp[static_cast<std::size_t>(state.appearances[i].team)] = static_cast<int>(i);
    }
    // 세이브 (9.19)
    const PitcherAppearance& fin = state.appearances[static_cast<std::size_t>(lastApp[static_cast<std::size_t>(winner)])];
    if (fin.pitcher != out.win && IsSaveEligible(fin)) {
        out.save = fin.pitcher;
    }
    // 홀드·블론세이브
    for (std::size_t i = 0; i < state.appearances.size(); ++i) {
        const PitcherAppearance& a = state.appearances[i];
        if (a.starter || !IsSaveSituationAtEntry(a)) {
            continue;
        }
        if (a.leadLostWhilePitching) {
            out.blownSaves.push_back(a.pitcher);
            continue;
        }
        const bool finished = static_cast<int>(i) == lastApp[static_cast<std::size_t>(a.team)];
        if (!finished && a.outsRecorded >= 1 && a.pitcher != out.win) {
            out.holds.push_back(a.pitcher);
        }
    }
    return out;
}

Status RulesModule::Substitute(int team, SubKind kind, PlayerId out, PlayerId in, Position position, bool forced)
{
    if (!state.started || state.final) {
        return Violation("진행 중인 경기가 아님");
    }
    if (awaitingPlay) {
        return Violation("플레이 진행 중에는 교체 불가");
    }
    if (team != kAway && team != kHome) {
        return Violation("교체: 팀 번호 오류");
    }
    TeamState& t = state.teams[static_cast<std::size_t>(team)];
    SubstitutionData d{team, kind, out, in, -1, position};

    if (kind != SubKind::PositionSwitch) {
        if (!in.IsValid()) {
            return Violation("교체: 들어올 선수 없음");
        }
        if (t.IsRemoved(in)) {
            return Violation("교체: 재출전 금지 (이미 교체된 선수)");
        }
        const bool pitcherBatsForDh = kind == SubKind::PinchHitter && in == t.pitcher && t.dhActive;
        if (t.IsInGame(in) && !pitcherBatsForDh) {
            return Violation("교체: 이미 출전 중인 선수");
        }
    }

    switch (kind) {
    case SubKind::PinchHitter: {
        if (team != state.BattingTeam() || out != state.CurrentBatter()) {
            return Violation("대타: 현재 타자만 교체 가능");
        }
        const int slot = t.SlotOf(out);
        if (in == t.pitcher) {
            // 투수가 지명타자 대신 타석: DH 소멸 (06 §4.2.1)
            if (t.positions[static_cast<std::size_t>(slot)] != Position::DesignatedHitter) {
                return Violation("대타: 투수는 지명타자 타순에만 들어갈 수 있음");
            }
            t.positions[static_cast<std::size_t>(slot)] = Position::Pitcher;
            t.dhActive = false;
            d.position = Position::Pitcher;
        }
        t.order[static_cast<std::size_t>(slot)] = in;
        t.removed.push_back(out);
        d.battingSlot = slot;
        if (in != t.pitcher) {
            d.position = t.positions[static_cast<std::size_t>(slot)];
        }
        break;
    }
    case SubKind::PinchRunner: {
        if (team != state.BattingTeam()) {
            return Violation("대주자: 공격 팀만 가능");
        }
        bool found = false;
        for (auto& b : state.bases) {
            if (b && b->player == out) {
                b->player = in; // 책임 투수·자책 여부는 유지 (9.16)
                found = true;
            }
        }
        const int slot = t.SlotOf(out);
        if (!found || slot < 0) {
            return Violation("대주자: 루상 주자가 아님");
        }
        t.order[static_cast<std::size_t>(slot)] = in;
        t.removed.push_back(out);
        d.battingSlot = slot;
        d.position = t.positions[static_cast<std::size_t>(slot)];
        break;
    }
    case SubKind::Defensive: {
        const int slot = t.SlotOf(out);
        if (slot < 0 || out == t.pitcher) {
            return Violation("대수비: 타순의 야수만 교체 (투수는 Pitcher 교체)");
        }
        if (t.positions[static_cast<std::size_t>(slot)] != position) {
            return Violation("대수비: 나가는 선수의 수비 위치를 그대로 맡아야 함 (위치 변경은 PositionSwitch)");
        }
        t.order[static_cast<std::size_t>(slot)] = in;
        t.removed.push_back(out);
        d.battingSlot = slot;
        break;
    }
    case SubKind::Pitcher: {
        if (out != t.pitcher) {
            return Violation("투수 교체: 현재 투수가 아님");
        }
        const PitcherAppearance& cur = CurrentAppearance(team);
        if (!forced && team == state.FieldingTeam() && cur.battersFaced == 0 &&
            cur.entryHalfIndex == state.halfIndex && !t.IsRemoved(out)) {
            return Violation("투수 교체: 첫 타자 상대 전 교체 불가 (부상 등 예외는 forced)");
        }
        if (!t.dhActive) {
            int slot = -1;
            for (int i = 0; i < 9; ++i) {
                if (t.positions[static_cast<std::size_t>(i)] == Position::Pitcher) {
                    slot = i;
                }
            }
            KBU_ASSERT(slot >= 0);
            const PlayerId atSlot = t.order[static_cast<std::size_t>(slot)];
            if (!t.IsRemoved(atSlot)) {
                t.removed.push_back(atSlot);
            }
            t.order[static_cast<std::size_t>(slot)] = in;
            d.battingSlot = slot;
        }
        if (!t.IsRemoved(out)) {
            t.removed.push_back(out);
        }
        t.pitcher = in;
        d.position = Position::Pitcher;
        Emit(EventType::Substitution, d);
        OpenAppearance(team, in, false);
        return Status::Success();
    }
    case SubKind::PositionSwitch: {
        const int slotA = t.SlotOf(out);
        if (slotA < 0 || position == Position::DesignatedHitter || position == Position::Pitcher) {
            return Violation("수비 위치 변경: 대상 오류 (투수·지명타자 위치로는 이동 불가)");
        }
        int slotB = -1;
        for (int i = 0; i < 9; ++i) {
            if (t.positions[static_cast<std::size_t>(i)] == position) {
                slotB = i;
            }
        }
        if (slotB < 0 || slotB == slotA) {
            return Violation("수비 위치 변경: 해당 위치 선수 없음");
        }
        if (t.positions[static_cast<std::size_t>(slotA)] == Position::DesignatedHitter) {
            // 지명타자가 수비로 나가면 DH 소멸: 원래 수비수는 빠지고 투수가 그 타순에 들어간다 (5.11(a)(4))
            const PlayerId displaced = t.order[static_cast<std::size_t>(slotB)];
            t.removed.push_back(displaced);
            t.order[static_cast<std::size_t>(slotB)] = t.pitcher;
            t.positions[static_cast<std::size_t>(slotB)] = Position::Pitcher;
            t.positions[static_cast<std::size_t>(slotA)] = position;
            t.dhActive = false;
            d.in = displaced; // 기록용: 빠진 선수
        } else {
            std::swap(t.positions[static_cast<std::size_t>(slotA)], t.positions[static_cast<std::size_t>(slotB)]);
        }
        d.battingSlot = slotA;
        break;
    }
    }
    Emit(EventType::Substitution, d);
    return Status::Success();
}

Status RulesModule::DoubleSwitch(int team, PlayerId newPitcher, PlayerId outFielder, PlayerId newFielder)
{
    if (!state.started || state.final) {
        return Violation("진행 중인 경기가 아님");
    }
    if (awaitingPlay) {
        return Violation("플레이 진행 중에는 교체 불가");
    }
    if (team != kAway && team != kHome) {
        return Violation("교체: 팀 번호 오류");
    }
    TeamState& t = state.teams[static_cast<std::size_t>(team)];
    if (t.dhActive) {
        return Violation("더블 스위치: 지명타자가 있으면 불가 (투수가 타순에 없음)");
    }
    for (PlayerId in : {newPitcher, newFielder}) {
        if (!in.IsValid() || t.IsRemoved(in) || t.IsInGame(in)) {
            return Violation("더블 스위치: 들어올 선수가 출전 중이거나 이미 교체됨");
        }
    }
    if (newPitcher == newFielder) {
        return Violation("더블 스위치: 같은 선수");
    }
    const int fielderSlot = t.SlotOf(outFielder);
    if (fielderSlot < 0 || outFielder == t.pitcher) {
        return Violation("더블 스위치: 나가는 선수는 타순의 야수여야 함");
    }
    int pitcherSlot = -1;
    for (int i = 0; i < 9; ++i) {
        if (t.positions[static_cast<std::size_t>(i)] == Position::Pitcher) {
            pitcherSlot = i;
        }
    }
    KBU_ASSERT(pitcherSlot >= 0 && pitcherSlot != fielderSlot);
    const PitcherAppearance& cur = CurrentAppearance(team);
    if (team == state.FieldingTeam() && cur.battersFaced == 0 && cur.entryHalfIndex == state.halfIndex) {
        return Violation("투수 교체: 첫 타자 상대 전 교체 불가");
    }
    const PlayerId oldPitcher = t.pitcher;
    const Position pos = t.positions[static_cast<std::size_t>(fielderSlot)];
    const PlayerId atPitcherSlot = t.order[static_cast<std::size_t>(pitcherSlot)];
    if (!t.IsRemoved(atPitcherSlot)) {
        t.removed.push_back(atPitcherSlot);
    }
    if (!t.IsRemoved(oldPitcher)) {
        t.removed.push_back(oldPitcher);
    }
    t.removed.push_back(outFielder);
    t.order[static_cast<std::size_t>(fielderSlot)] = newPitcher;
    t.positions[static_cast<std::size_t>(fielderSlot)] = Position::Pitcher;
    t.order[static_cast<std::size_t>(pitcherSlot)] = newFielder;
    t.positions[static_cast<std::size_t>(pitcherSlot)] = pos;
    t.pitcher = newPitcher;
    Emit(EventType::Substitution, SubstitutionData{team, SubKind::Pitcher, oldPitcher, newPitcher, fielderSlot, Position::Pitcher});
    OpenAppearance(team, newPitcher, false);
    Emit(EventType::Substitution, SubstitutionData{team, SubKind::Defensive, outFielder, newFielder, pitcherSlot, pos});
    return Status::Success();
}

Result<bool> RulesModule::MoundVisit(int team)
{
    if (!state.started || state.final || team != state.FieldingTeam()) {
        return Violation("마운드 방문: 수비 팀만 가능");
    }
    PitcherAppearance& cur = CurrentAppearance(team);
    ++cur.visitsThisInning;
    Emit(EventType::MoundVisit, MoundVisitData{team, cur.pitcher, cur.visitsThisInning});
    return cur.visitsThisInning >= ruleSet.game.coachVisitsBeforeRemoval;
}

Status RulesModule::CallGame()
{
    if (!state.started || state.final) {
        return Violation("진행 중인 경기가 아님");
    }
    const int minInnings = ruleSet.game.calledGameMinInnings;
    const int completedInnings = state.inning - 1;
    const bool official = completedInnings >= minInnings ||
                          (state.half == Half::Bottom && state.inning >= minInnings && state.Lead(kHome) > 0);
    state.called = true;
    if (!official) {
        state.noGame = true;
    }
    awaitingPlay = false;
    awaitingDroppedThird = false;
    FinishGame();
    return Status::Success();
}

} // namespace kbu::match
