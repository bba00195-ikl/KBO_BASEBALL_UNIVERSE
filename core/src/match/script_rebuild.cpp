#include "kbu/match/play_script.hpp"

#include <algorithm>
#include <array>
#include <optional>

// 저장된 이벤트만으로 연출 자료를 다시 만든다 (지난 경기 다시 보기).
namespace kbu::match {
namespace {

using domain::Position;

bool IsOutcome(EventType t)
{
    return t == EventType::Out || t == EventType::RunnerAdvance || t == EventType::Run ||
           t == EventType::FieldingCredit || t == EventType::PlateAppearanceEnd;
}

// 이벤트에 남지 않는 값: 안타를 처리한 야수. 판정기(ResolveFielding)가 고르는 규칙과 같다
Position HitFielder(const BattedBallData& ball)
{
    const bool ground = ball.type == BattedBallType::GroundBall;
    if (ball.fieldable && !ground) {
        return ball.responsibleFielder;
    }
    const double edge = ground ? 15.0 : 12.0;
    return ball.sprayDeg < -edge  ? Position::LeftField
           : ball.sprayDeg > edge ? Position::RightField
                                  : Position::CenterField;
}

class Rebuilder
{
public:
    Rebuilder(const data::LoadedPack& pk, const std::vector<GameEvent>& ev) : pack(pk), events(ev) {}

    std::vector<PlayScript> Run()
    {
        for (std::size_t i = 0; i < events.size();) {
            if (IsOutcome(events[i].type)) {
                i = Group(i);
            } else {
                Follow(events[i]);
                ++i;
            }
        }
        return std::move(out);
    }

private:
    // 결과가 아닌 이벤트: 수비 위치와 지금 벌어진 일을 기억한다
    void Follow(const GameEvent& e)
    {
        switch (e.type) {
        case EventType::GameStart:
            stadium = &pack.GetStadium(std::get<GameStartData>(e.data).stadium);
            break;
        case EventType::LineupSet: {
            const auto& d = std::get<LineupData>(e.data);
            for (std::size_t i = 0; i < 9; ++i) {
                Put(d.team, d.positions[i], d.order[i]);
            }
            Put(d.team, Position::Pitcher, d.pitcher);
            break;
        }
        case EventType::Substitution: {
            const auto& d = std::get<SubstitutionData>(e.data);
            Put(d.team, d.position, d.in);
            break;
        }
        case EventType::PitchThrown: Clear(); break;
        case EventType::InningStart: Clear(); break;
        case EventType::PitchResult: call = std::get<PitchResultData>(e.data).call; break;
        case EventType::BattedBall: ball = std::get<BattedBallData>(e.data); break;
        case EventType::StolenBaseAttempt: steal = std::get<StolenBaseData>(e.data); break;
        case EventType::Balk: balk = true; break;
        case EventType::PickoffAttempt:
            pickoff = std::get<PickoffData>(e.data).out;
            if (!pickoff) {
                PlayResult safe;
                safe.kind = PlayKind::Pickoff;
                Build(e.snap, safe, nullptr, 0, e.seq);
            }
            break;
        default: break;
        }
    }

    void Clear()
    {
        call.reset();
        ball.reset();
        steal.reset();
        balk = false;
        pickoff = false;
    }

    void Put(int team, Position pos, PlayerId id)
    {
        if (pos != Position::DesignatedHitter) {
            defense[static_cast<std::size_t>(team)][domain::PositionIndex(pos)] = id;
        }
    }

    // 한 플레이의 결과 이벤트 묶음을 읽고 다음 위치를 돌려준다
    std::size_t Group(std::size_t first)
    {
        const bool running = steal.has_value() || pickoff;
        std::size_t last = first;
        const PlateAppearanceEndData* end = nullptr;
        for (; last < events.size() && IsOutcome(events[last].type) && end == nullptr; ++last) {
            const GameEvent& e = events[last];
            if (running && last > first && e.type == EventType::RunnerAdvance &&
                std::get<RunnerAdvanceData>(e.data).cause == PlayKind::ForcedAdvance) {
                break; // 도루 직후의 고의4구
            }
            end = e.type == EventType::PlateAppearanceEnd ? &std::get<PlateAppearanceEndData>(e.data) : nullptr;
        }
        Read(first, last, end);
        if (end != nullptr) {
            Clear();
        }
        steal.reset();
        pickoff = false;
        return last;
    }

    void Read(std::size_t first, std::size_t last, const PlateAppearanceEndData* end)
    {
        const EventSnapshot& snap = events[first].snap;
        auto from = [&snap](PlayerId id) {
            const auto it = std::find(snap.bases.begin(), snap.bases.end(), id);
            return it == snap.bases.end() ? kBatter : static_cast<int>(it - snap.bases.begin()) + 1;
        };
        PlayResult play;
        bool forced = false;
        bool dropped = false;
        bool passed = false;
        for (std::size_t i = first; i < last; ++i) {
            const GameEvent& e = events[i];
            const int at = static_cast<int>(i - first) * 100;
            if (e.type == EventType::Out) {
                const auto& d = std::get<OutData>(e.data);
                const int start = from(d.player);
                dropped = dropped || (start == kBatter && d.kind == OutKind::Force);
                play.moves.push_back({start, d.base, true, d.kind, false, at});
            } else if (e.type == EventType::RunnerAdvance) {
                const auto& d = std::get<RunnerAdvanceData>(e.data);
                forced = forced || d.cause == PlayKind::ForcedAdvance || d.cause == PlayKind::Balk;
                dropped = dropped || d.cause == PlayKind::DroppedThirdStrike;
                passed = passed || d.cause == PlayKind::PassedBall;
                play.moves.push_back({d.from, d.to, false, OutKind::None, d.onError, at});
            } else if (e.type == EventType::Run) {
                const auto& d = std::get<RunData>(e.data);
                passed = passed || (end == nullptr && !d.earned);
                play.moves.push_back({from(d.runner), kHomePlate, false, OutKind::None, false, at});
            } else if (e.type == EventType::FieldingCredit) {
                const auto& d = std::get<FieldingCreditData>(e.data);
                play.credits.push_back({d.position, d.kind});
            }
        }
        const std::uint32_t anchor = first > 0 ? events[first - 1].seq : 0;
        if (end == nullptr) {
            if (forced || balk || play.moves.empty()) {
                return; // 밀어내기·보크·승부치기 주자는 연출 자료가 없다
            }
            play.kind = steal      ? (steal->success ? PlayKind::StolenBase : PlayKind::CaughtStealing)
                        : pickoff  ? PlayKind::Pickoff
                        : passed   ? PlayKind::PassedBall
                                   : PlayKind::WildPitch;
            Build(snap, play, nullptr, 0, anchor);
            return;
        }
        play.battedBall = end->battedBall;
        if (call == PitchCall::InPlay) {
            play.bunt = !ball;
            if (ball) {
                play.fieldable = ball->fieldable;
                play.responsibleFielder = ball->responsibleFielder;
                play.fieldedBy = HitFielder(*ball);
            }
            if (IsHit(end->result)) {
                for (const RunnerMove& m : play.moves) {
                    play.cleanHitBases = m.from == kBatter ? m.to : play.cleanHitBases;
                }
            }
            play.batterReachedOnError = end->result == PaResult::ReachedOnError;
            const Position by = play.credits.empty() ? Position::Pitcher : play.credits.front().position;
            const int dir = !play.bunt || by == Position::Pitcher ? 0
                            : by == Position::ThirdBase          ? -1
                            : by == Position::FirstBase          ? 1
                                                                 : 0;
            Build(snap, play, ball ? &*ball : nullptr, dir, anchor);
        } else if (dropped) {
            play.kind = PlayKind::DroppedThirdStrike;
            Build(snap, play, nullptr, 0, anchor);
        }
    }

    void Build(const EventSnapshot& snap, const PlayResult& play, const BattedBallData* hit, int dir,
               std::uint32_t anchor)
    {
        GameState st;
        st.half = snap.half;
        st.inning = snap.inning;
        st.outs = snap.outs;
        for (std::size_t b = 0; b < 3; ++b) {
            if (snap.bases[b].IsValid()) {
                st.bases[b] = Runner{snap.bases[b], PlayerId{}, true};
            }
        }
        PlateContext ctx;
        ctx.state = &st;
        ctx.stadium = stadium;
        ctx.batter = snap.batter.IsValid() ? &pack.GetPlayer(snap.batter) : nullptr;
        if (ctx.batter == nullptr) {
            return;
        }
        const auto& team = defense[static_cast<std::size_t>(st.FieldingTeam())];
        for (std::size_t i = 0; i < domain::kPositionCount; ++i) {
            ctx.fielders[i] = team[i].IsValid() ? &pack.GetPlayer(team[i]) : nullptr;
        }
        out.push_back(BuildPlayScript(pack, ctx, play, hit, dir, anchor));
    }

    const data::LoadedPack& pack;
    const std::vector<GameEvent>& events;
    std::vector<PlayScript> out;
    const domain::Stadium* stadium = nullptr;
    std::array<std::array<PlayerId, domain::kPositionCount>, 2> defense{};
    std::optional<PitchCall> call; // 마지막 투구의 판정
    std::optional<BattedBallData> ball;
    std::optional<StolenBaseData> steal;
    bool balk = false;
    bool pickoff = false;
};

} // namespace

std::vector<PlayScript> RebuildPlayScripts(const data::LoadedPack& pack, const std::vector<GameEvent>& events)
{
    return Rebuilder(pack, events).Run();
}

} // namespace kbu::match