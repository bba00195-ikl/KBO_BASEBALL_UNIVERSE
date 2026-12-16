#include "kbu/match/event_io.hpp"

#include "kbu/random/rng.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <type_traits>

namespace kbu::match {
namespace {

// ---------- JSON ----------
class Json
{
public:
    explicit Json(std::string& out) : out(out) {}
    void Key(const char* k)
    {
        Sep();
        out += '"';
        out += k;
        out += "\":";
    }
    void Int(const char* k, long long v)
    {
        Key(k);
        out += std::to_string(v);
    }
    void Num(const char* k, double v)
    {
        Key(k);
        char buf[48];
        std::snprintf(buf, sizeof(buf), "%.3f", v);
        out += buf;
    }
    void Bool(const char* k, bool v)
    {
        Key(k);
        out += v ? "true" : "false";
    }
    void Str(const char* k, std::string_view v)
    {
        Key(k);
        out += '"';
        out += v;
        out += '"';
    }
    void Id(const char* k, PlayerId id)
    {
        Key(k);
        out += id.IsValid() ? std::to_string(id.value) : "null";
    }
    void Begin(const char* k)
    {
        if (k != nullptr) {
            Key(k);
        } else {
            Sep();
        }
        out += '{';
        first = true;
    }
    void End()
    {
        out += '}';
        first = false;
    }
    void BeginArr(const char* k)
    {
        Key(k);
        out += '[';
        first = true;
    }
    void EndArr()
    {
        out += ']';
        first = false;
    }
    void ArrId(PlayerId id)
    {
        Sep();
        out += id.IsValid() ? std::to_string(id.value) : "null";
    }
    void ArrInt(long long v)
    {
        Sep();
        out += std::to_string(v);
    }

private:
    void Sep()
    {
        if (!first) {
            out += ',';
        }
        first = false;
    }
    std::string& out;
    bool first = true;
};

template <typename E>
long long E2I(E e)
{
    return static_cast<long long>(static_cast<std::underlying_type_t<E>>(e));
}

void WritePayload(Json& j, const EventPayload& data)
{
    std::visit(
        [&](const auto& d) {
            using T = std::decay_t<decltype(d)>;
            if constexpr (std::is_same_v<T, NoData>) {
                // 없음
            } else if constexpr (std::is_same_v<T, GameStartData>) {
                j.Int("away", d.away.value);
                j.Int("home", d.home.value);
                j.Int("stadium", d.stadium.value);
                j.Str("seed", std::to_string(d.seed));
                j.Num("tempC", d.temperatureC);
                j.Num("windMps", d.windSpeedMps);
                j.Num("windDir", d.windDirDeg);
            } else if constexpr (std::is_same_v<T, LineupData>) {
                j.Int("team", d.team);
                j.BeginArr("order");
                for (PlayerId id : d.order) {
                    j.ArrId(id);
                }
                j.EndArr();
                j.BeginArr("pos");
                for (auto p : d.positions) {
                    j.ArrInt(E2I(p));
                }
                j.EndArr();
                j.Id("pitcher", d.pitcher);
            } else if constexpr (std::is_same_v<T, PitchThrownData>) {
                j.Id("pitcher", d.pitcher);
                j.Id("batter", d.batter);
                j.Int("pitchType", d.pitchType);
                j.Num("tx", d.targetX);
                j.Num("tz", d.targetZ);
                j.Num("x", d.plateX);
                j.Num("z", d.plateZ);
                j.Num("kmh", d.speedKmh);
                j.Bool("mistake", d.mistake);
            } else if constexpr (std::is_same_v<T, PitchResultData>) {
                j.Int("call", E2I(d.call));
                j.Bool("abs", d.absJudged);
                j.Num("zTop", d.zoneTopCm);
                j.Num("zBot", d.zoneBottomCm);
            } else if constexpr (std::is_same_v<T, BattedBallData>) {
                j.Int("bbType", E2I(d.type));
                j.Num("ev", d.exitVeloKmh);
                j.Num("la", d.launchAngleDeg);
                j.Num("spray", d.sprayDeg);
                j.Num("lx", d.landingX);
                j.Num("ly", d.landingY);
                j.Num("hang", d.hangTimeSec);
                j.Bool("fieldable", d.fieldable);
                j.Int("fielder", E2I(d.responsibleFielder));
                j.Num("xOut", d.expectedOut);
            } else if constexpr (std::is_same_v<T, RunnerAdvanceData>) {
                j.Id("runner", d.runner);
                j.Int("from", d.from);
                j.Int("to", d.to);
                j.Bool("onError", d.onError);
                j.Int("cause", E2I(d.cause));
            } else if constexpr (std::is_same_v<T, OutData>) {
                j.Id("player", d.player);
                j.Int("base", d.base);
                j.Int("kind", E2I(d.kind));
            } else if constexpr (std::is_same_v<T, RunData>) {
                j.Id("runner", d.runner);
                j.Id("respPitcher", d.responsiblePitcher);
                j.Id("batter", d.batter);
                j.Bool("rbi", d.rbi);
                j.Bool("earned", d.earned);
            } else if constexpr (std::is_same_v<T, PlateAppearanceEndData>) {
                j.Id("batter", d.batter);
                j.Id("pitcher", d.pitcher);
                j.Str("result", PaResultCode(d.result));
                j.Int("rbi", d.rbi);
                j.Int("pitches", d.pitches);
                j.Int("bbType", E2I(d.battedBall));
                j.Bool("gidp", d.groundIntoDoublePlay);
            } else if constexpr (std::is_same_v<T, SubstitutionData>) {
                j.Int("team", d.team);
                j.Int("kind", E2I(d.kind));
                j.Id("out", d.out);
                j.Id("in", d.in);
                j.Int("slot", d.battingSlot);
                j.Int("pos", E2I(d.position));
            } else if constexpr (std::is_same_v<T, StolenBaseData>) {
                j.Id("runner", d.runner);
                j.Int("toBase", d.toBase);
                j.Bool("success", d.success);
            } else if constexpr (std::is_same_v<T, PickoffData>) {
                j.Id("pitcher", d.pitcher);
                j.Int("base", d.base);
                j.Bool("out", d.out);
            } else if constexpr (std::is_same_v<T, ClockViolationData>) {
                j.Bool("byPitcher", d.byPitcher);
                j.Int("penalty", E2I(d.penalty));
            } else if constexpr (std::is_same_v<T, MoundVisitData>) {
                j.Int("team", d.team);
                j.Id("pitcher", d.pitcher);
                j.Int("visit", d.visitNumber);
            } else if constexpr (std::is_same_v<T, GameEndData>) {
                j.Int("away", d.scoreAway);
                j.Int("home", d.scoreHome);
                j.Int("innings", d.innings);
                j.Bool("tie", d.tie);
                j.Bool("called", d.called);
                j.Id("win", d.decisions.win);
                j.Id("loss", d.decisions.loss);
                j.Id("save", d.decisions.save);
                j.BeginArr("holds");
                for (PlayerId id : d.decisions.holds) {
                    j.ArrId(id);
                }
                j.EndArr();
                j.BeginArr("blownSaves");
                for (PlayerId id : d.decisions.blownSaves) {
                    j.ArrId(id);
                }
                j.EndArr();
            } else if constexpr (std::is_same_v<T, FieldingCreditData>) {
                j.Int("team", d.team);
                j.Id("fielder", d.fielder);
                j.Int("pos", E2I(d.position));
                j.Int("kind", E2I(d.kind));
            } else if constexpr (std::is_same_v<T, InjuryData>) {
                j.Int("team", d.team);
                j.Id("player", d.player);
                j.Int("cause", E2I(d.cause));
            }
        },
        data);
}

// ---------- 텍스트 ----------
std::string Printf(const char* fmt, ...)
{
    char buf[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    return buf;
}

const char* PosKo(domain::Position p)
{
    switch (p) {
    case domain::Position::Pitcher: return "투";
    case domain::Position::Catcher: return "포";
    case domain::Position::FirstBase: return "1";
    case domain::Position::SecondBase: return "2";
    case domain::Position::ThirdBase: return "3";
    case domain::Position::Shortstop: return "유";
    case domain::Position::LeftField: return "좌";
    case domain::Position::CenterField: return "중";
    case domain::Position::RightField: return "우";
    case domain::Position::DesignatedHitter: return "지";
    }
    return "?";
}

std::string Direction(const BattedBallData& b)
{
    const double s = b.sprayDeg;
    if (b.type == BattedBallType::GroundBall) {
        return s < -22 ? "3루수 방면" : s < 0 ? "유격수 방면" : s < 22 ? "2루수 방면" : "1루수 방면";
    }
    return s < -27 ? "좌익수" : s < -9 ? "좌중간" : s < 9 ? "중견수" : s < 27 ? "우중간" : "우익수";
}

std::string PaText(const PlateAppearanceEndData& d, const BattedBallData* b)
{
    const std::string dir = b != nullptr ? Direction(*b) + " " : "";
    const char* kind = "아웃";
    if (b != nullptr) {
        kind = b->type == BattedBallType::GroundBall  ? "땅볼"
               : b->type == BattedBallType::LineDrive ? "직선타"
               : b->type == BattedBallType::PopUp     ? "팝플라이"
                                                      : "뜬공";
    }
    switch (d.result) {
    case PaResult::Single: return dir + "안타";
    case PaResult::Double: return dir + "2루타";
    case PaResult::Triple: return dir + "3루타";
    case PaResult::HomeRun: return dir + "홈런";
    case PaResult::Walk: return "볼넷";
    case PaResult::IntentionalWalk: return "고의4구";
    case PaResult::HitByPitch: return "몸에 맞는 공";
    case PaResult::Strikeout: return "삼진";
    case PaResult::Out: return dir + kind + " 아웃";
    case PaResult::DoublePlay: return dir + "병살타";
    case PaResult::SacrificeFly: return dir + "희생플라이";
    case PaResult::SacrificeBunt: return "희생번트";
    case PaResult::FieldersChoice: return dir + "야수선택";
    case PaResult::ReachedOnError: return dir + "실책 출루";
    case PaResult::CatcherInterference: return "타격방해 출루";
    }
    return "?";
}

std::string Name(const data::LoadedPack& pack, PlayerId id)
{
    return id.IsValid() ? pack.GetPlayer(id).nameKo : std::string("-");
}

std::string InningsText(int outs)
{
    return outs % 3 == 0 ? std::to_string(outs / 3) : Printf("%d %d/3", outs / 3, outs % 3);
}

} // namespace

std::string EventToJson(const GameEvent& e)
{
    std::string out;
    out.reserve(256);
    Json j(out);
    j.Begin(nullptr);
    j.Int("seq", e.seq);
    j.Str("type", EventTypeName(e.type));
    j.Int("inn", e.snap.inning);
    j.Str("half", e.snap.half == Half::Top ? "T" : "B");
    j.Int("outs", e.snap.outs);
    j.Int("b", e.snap.balls);
    j.Int("s", e.snap.strikes);
    j.BeginArr("bases");
    for (PlayerId id : e.snap.bases) {
        j.ArrId(id);
    }
    j.EndArr();
    j.Int("sa", e.snap.scoreAway);
    j.Int("sh", e.snap.scoreHome);
    j.Begin("data");
    WritePayload(j, e.data);
    j.End();
    j.End();
    return out;
}

std::string EventsToJsonl(const std::vector<GameEvent>& events)
{
    std::string out;
    out.reserve(events.size() * 200);
    for (const auto& e : events) {
        out += EventToJson(e);
        out += '\n';
    }
    return out;
}

std::uint64_t EventHash(const std::vector<GameEvent>& events)
{
    return random::Fnv1a64(EventsToJsonl(events));
}

std::string RenderTextLog(const data::LoadedPack& pack, const std::vector<GameEvent>& events)
{
    std::string out;
    TeamId teams[2];
    const BattedBallData* lastBall = nullptr;
    int score[2] = {0, 0};
    std::string pendingRuns; // 타석 중 득점은 타석 결과 줄 다음에 출력
    for (const auto& e : events) {
        if (!pendingRuns.empty() && e.type != EventType::Run && e.type != EventType::PlateAppearanceEnd &&
            e.type != EventType::Out && e.type != EventType::RunnerAdvance && e.type != EventType::FieldingCredit) {
            out += pendingRuns;
            pendingRuns.clear();
        }
        const auto& s = e.snap;
        const int bat = s.half == Half::Top ? kAway : kHome;
        switch (e.type) {
        case EventType::GameStart: {
            const auto& d = std::get<GameStartData>(e.data);
            teams[kAway] = d.away;
            teams[kHome] = d.home;
            out += Printf("=== %s vs %s (%s) ===\n", pack.GetTeam(d.away).nameKo.c_str(),
                          pack.GetTeam(d.home).nameKo.c_str(), pack.GetStadium(d.stadium).nameKo.c_str());
            out += Printf("기온 %.1f°C, 바람 %.1fm/s, 시드 %llu\n", d.temperatureC, d.windSpeedMps,
                          static_cast<unsigned long long>(d.seed));
            break;
        }
        case EventType::LineupSet: {
            const auto& d = std::get<LineupData>(e.data);
            out += Printf("[%s 선발] ", pack.GetTeam(teams[d.team]).shortName.c_str());
            for (std::size_t i = 0; i < d.order.size(); ++i) {
                out += Printf("%zu.%s(%s) ", i + 1, Name(pack, d.order[i]).c_str(), PosKo(d.positions[i]));
            }
            out += Printf("/ 선발투수 %s\n", Name(pack, d.pitcher).c_str());
            break;
        }
        case EventType::InningStart:
            out += Printf("\n--- %d회%s (%s 공격) ---\n", s.inning, s.half == Half::Top ? "초" : "말",
                          pack.GetTeam(teams[bat]).shortName.c_str());
            break;
        case EventType::BattedBall: lastBall = &std::get<BattedBallData>(e.data); break;
        case EventType::PlateAppearanceEnd: {
            const auto& d = std::get<PlateAppearanceEndData>(e.data);
            out += Printf("  %s (vs %s, %d구): %s", Name(pack, d.batter).c_str(), Name(pack, d.pitcher).c_str(),
                          d.pitches, PaText(d, lastBall).c_str());
            if (d.rbi > 0) {
                out += Printf(" — %d타점", d.rbi);
            }
            out += Printf("  [%d아웃]\n", std::min(3, s.outs));
            out += pendingRuns;
            pendingRuns.clear();
            lastBall = nullptr;
            break;
        }
        case EventType::Run: {
            const auto& d = std::get<RunData>(e.data);
            score[kAway] = s.scoreAway; // 득점이 반영된 값 (일부 이벤트만 넣어도 점수가 맞는다)
            score[kHome] = s.scoreHome;
            pendingRuns += Printf("    ▶ %s 홈인 (%d:%d)\n", Name(pack, d.runner).c_str(), score[kAway], score[kHome]);
            break;
        }
        case EventType::StolenBaseAttempt: {
            const auto& d = std::get<StolenBaseData>(e.data);
            out += Printf("  · %s %d루 도루 %s\n", Name(pack, d.runner).c_str(), d.toBase, d.success ? "성공" : "실패");
            break;
        }
        case EventType::RunnerAdvance: {
            const auto& d = std::get<RunnerAdvanceData>(e.data);
            if (d.cause == PlayKind::WildPitch || d.cause == PlayKind::PassedBall) {
                out += Printf("  · %s로 %s %s\n", d.cause == PlayKind::WildPitch ? "폭투" : "포일",
                              Name(pack, d.runner).c_str(), d.to == 4 ? "홈인" : Printf("%d루 진루", d.to).c_str());
            }
            break;
        }
        case EventType::Balk: out += "  · 보크\n"; break;
        case EventType::PickoffAttempt:
            if (std::get<PickoffData>(e.data).out) {
                out += Printf("  · 견제사 (1루 주자 %s)\n", Name(pack, s.bases[0]).c_str());
            }
            break;
        case EventType::MoundVisit:
            out += Printf("  · 마운드 방문 (%s)\n", Name(pack, std::get<MoundVisitData>(e.data).pitcher).c_str());
            break;
        case EventType::PitchClockViolation: out += "  · 피치클락 위반\n"; break;
        case EventType::Injury: {
            const auto& d = std::get<InjuryData>(e.data);
            const char* cause = d.cause == InjuryCauseCode::Pitching     ? "투구 중"
                                : d.cause == InjuryCauseCode::HitByPitch ? "사구"
                                : d.cause == InjuryCauseCode::Fielding   ? "수비 중"
                                                                         : "주루 중";
            out += Printf("  ! 부상: %s (%s)\n", Name(pack, d.player).c_str(), cause);
            break;
        }
        case EventType::Substitution: {
            const auto& d = std::get<SubstitutionData>(e.data);
            const char* kind = d.kind == SubKind::Pitcher       ? "투수 교체"
                               : d.kind == SubKind::PinchHitter ? "대타"
                               : d.kind == SubKind::PinchRunner ? "대주자"
                                                                : "수비 교체";
            out += Printf("  [%s] %s: %s → %s\n", pack.GetTeam(teams[d.team]).shortName.c_str(), kind,
                          Name(pack, d.out).c_str(), Name(pack, d.in).c_str());
            break;
        }
        case EventType::InningEnd:
            score[kAway] = s.scoreAway;
            score[kHome] = s.scoreHome;
            out += Printf("  (%d회%s 종료  %d:%d)\n", s.inning, s.half == Half::Top ? "초" : "말", score[kAway],
                          score[kHome]);
            break;
        case EventType::GameEnd: {
            const auto& d = std::get<GameEndData>(e.data);
            out += Printf("\n=== 경기 종료: %s %d : %d %s (%d회)%s ===\n", pack.GetTeam(teams[kAway]).shortName.c_str(),
                          d.scoreAway, d.scoreHome, pack.GetTeam(teams[kHome]).shortName.c_str(), d.innings,
                          d.tie ? " 무승부" : (d.called ? " 콜드" : ""));
            if (d.decisions.win.IsValid()) {
                out += Printf("승: %s  패: %s", Name(pack, d.decisions.win).c_str(),
                              Name(pack, d.decisions.loss).c_str());
                if (d.decisions.save.IsValid()) {
                    out += Printf("  세: %s", Name(pack, d.decisions.save).c_str());
                }
                for (PlayerId h : d.decisions.holds) {
                    out += Printf("  홀: %s", Name(pack, h).c_str());
                }
                out += '\n';
            }
            break;
        }
        default: break;
        }
    }
    return out;
}

std::string RenderBoxScore(const data::LoadedPack& pack, const BoxScore& box)
{
    std::string out;
    // 라인스코어
    out += "팀      ";
    for (int i = 1; i <= box.innings; ++i) {
        out += Printf("%3d", i);
    }
    out += "    R   H   E\n";
    for (std::size_t t = 0; t < 2; ++t) {
        const TeamBox& tb = box.teams[t];
        out += Printf("%-6s  ", pack.GetTeam(tb.team).shortName.c_str());
        for (int i = 0; i < box.innings; ++i) {
            const bool played = static_cast<std::size_t>(i) < tb.lineScore.size();
            out += played ? Printf("%3d", tb.lineScore[static_cast<std::size_t>(i)]) : "  X";
        }
        out += Printf("  %3d %3d %3d\n", tb.runs, tb.hits, tb.errors);
    }
    for (int t = 0; t < 2; ++t) {
        out += Printf("\n[%s 타격]\n  타수 득점 안타 타점 볼넷 삼진 홈런  선수\n", pack.GetTeam(box.teams[static_cast<std::size_t>(t)].team).nameKo.c_str());
        for (int slot = 0; slot < 9; ++slot) {
            for (const auto& b : box.batters) {
                if (b.team == t && b.slot == slot && b.pa + b.r > 0) {
                    out += Printf("  %4d %4d %4d %4d %4d %4d %4d  %d.%s(%s)\n", b.ab, b.r, b.h, b.rbi, b.bb + b.ibb,
                                  b.so, b.hr, slot + 1, Name(pack, b.player).c_str(), PosKo(b.position));
                }
            }
        }
        out += Printf("[%s 투구]\n  이닝    투구 피안타 실점 자책 볼넷 삼진 피홈런  선수\n", pack.GetTeam(box.teams[static_cast<std::size_t>(t)].team).nameKo.c_str());
        for (const auto& p : box.pitchers) {
            if (p.team != t) {
                continue;
            }
            std::string dec = p.win ? " 승" : p.loss ? " 패" : p.save ? " 세" : p.hold ? " 홀" : "";
            if (p.blownSave) {
                dec += " 블론";
            }
            out += Printf("  %-6s %4d %5d %4d %4d %4d %4d %5d  %s%s\n", InningsText(p.outs).c_str(), p.pitches, p.h,
                          p.r, p.er, p.bb + p.ibb, p.so, p.hr, Name(pack, p.player).c_str(), dec.c_str());
        }
    }
    return out;
}

} // namespace kbu::match
