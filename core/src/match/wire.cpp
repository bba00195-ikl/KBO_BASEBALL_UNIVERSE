#include "kbu/match/wire.hpp"

#include "kbu/detmath/detmath.hpp"
#include "kbu/match/event_io.hpp"
#include "kbu/random/rng.hpp"

#include <yyjson.h>

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <limits>
#include <memory>
#include <type_traits>

namespace kbu::match {
namespace {

namespace dm = kbu::detmath;

// ---------------------------------------------------------------- 형식 공통

// 열거형의 마지막 값 (받은 값 범위 검사)
template <typename E> constexpr int kLast = -1;
template <> constexpr int kLast<domain::Position> = static_cast<int>(domain::Position::DesignatedHitter);
template <> constexpr int kLast<Half> = static_cast<int>(Half::Bottom);
template <> constexpr int kLast<PitchCall> = static_cast<int>(PitchCall::InPlay);
template <> constexpr int kLast<OutKind> = static_cast<int>(OutKind::Appeal);
template <> constexpr int kLast<PlayKind> = static_cast<int>(PlayKind::ForcedAdvance);
template <> constexpr int kLast<BattedBallType> = static_cast<int>(BattedBallType::PopUp);
template <> constexpr int kLast<SubKind> = static_cast<int>(SubKind::PositionSwitch);
template <> constexpr int kLast<CreditKind> = static_cast<int>(CreditKind::Error);
template <> constexpr int kLast<InjuryCauseCode> = static_cast<int>(InjuryCauseCode::Running);
template <> constexpr int kLast<FielderRole> = static_cast<int>(FielderRole::Cover);
template <> constexpr int kLast<RequestKind> = static_cast<int>(RequestKind::PaStart);
template <> constexpr int kLast<PitchIntent> = static_cast<int>(PitchIntent::Chase);
template <> constexpr int kLast<SwingChoice> = static_cast<int>(SwingChoice::Bunt);
template <> constexpr int kLast<SwingType> = static_cast<int>(SwingType::Power);
template <> constexpr int kLast<SubKindPrompt> = static_cast<int>(SubKindPrompt::PinchHitter);
template <> constexpr int kLast<AdvanceKind> = static_cast<int>(AdvanceKind::TagUp);
template <> constexpr int kLast<DefenseAlignment> = static_cast<int>(DefenseAlignment::NoDoubles);
template <> constexpr int kLast<OrderKind> = static_cast<int>(OrderKind::Pickoff);

template <typename T> struct IsVector : std::false_type {};
template <typename T> struct IsVector<std::vector<T>> : std::true_type {};
template <typename T> struct IsArray : std::false_type {};
template <typename T, std::size_t N> struct IsArray<std::array<T, N>> : std::true_type {};
template <typename T> struct IsOptional : std::false_type {};
template <typename T> struct IsOptional<std::optional<T>> : std::true_type {};
template <typename T> struct IsId : std::false_type {};
template <typename Tag> struct IsId<StrongId<Tag>> : std::true_type {};

void AppendString(std::string& out, std::string_view v)
{
    out += '"';
    for (const char c : v) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (static_cast<unsigned char>(c) < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
            out += buf;
        } else {
            out += c;
        }
    }
    out += '"';
}

// 쓰기: 실수는 다시 읽으면 같은 값이 되는 가장 짧은 표기 (입력을 그대로 돌려보내도 판정이 같다)
class Writer
{
public:
    explicit Writer(std::string& out) : out(out) { out += '{'; }
    void Close() { out += '}'; }

    template <typename T> void F(const char* key, const T& v)
    {
        Key(key);
        Put(v);
    }
    void Raw(const char* key, std::string_view json)
    {
        Key(key);
        out += json;
    }

private:
    void Key(const char* key)
    {
        if (!first) {
            out += ',';
        }
        first = false;
        out += '"';
        out += key;
        out += "\":";
    }
    template <typename T> void Put(const T& v);

    std::string& out;
    bool first = true;
};

struct DocDeleter
{
    void operator()(yyjson_doc* d) const { yyjson_doc_free(d); }
};
using Doc = std::unique_ptr<yyjson_doc, DocDeleter>;

Doc Parse(std::string_view text)
{
    return Doc(yyjson_read(text.data(), text.size(), YYJSON_READ_NOFLAG));
}

// 읽기: 빠진 키·다른 자료형·범위 밖 값이 하나라도 있으면 ok = false
class Reader
{
public:
    explicit Reader(yyjson_val* obj) : obj(obj), ok(yyjson_is_obj(obj)) {}

    template <typename T> void F(const char* key, T& v)
    {
        if (ok) {
            Get(yyjson_obj_get(obj, key), v);
            if (!ok && bad.empty()) {
                bad = key;
            }
        }
    }
    void Fail(const char* key)
    {
        ok = false;
        bad = key;
    }
    bool Ok() const { return ok; }
    const std::string& Bad() const { return bad; }

private:
    template <typename T> void Get(yyjson_val* v, T& out);

    yyjson_val* obj;
    bool ok;
    std::string bad; // 처음 실패한 키
};

// ---------------------------------------------------------------- 구조체별 항목 (쓰기·읽기 공용)

template <typename Ar> void Items(Ar& ar, ScriptPoint& v)
{
    ar.F("t", v.tSec);
    ar.F("x", v.x);
    ar.F("y", v.y);
    ar.F("z", v.z);
}
template <typename Ar> void Items(Ar& ar, ScriptFielder& v)
{
    ar.F("pos", v.pos);
    ar.F("player", v.player);
    ar.F("role", v.role);
    ar.F("sx", v.startX);
    ar.F("sy", v.startY);
    ar.F("tx", v.toX);
    ar.F("ty", v.toY);
    ar.F("arrive", v.arriveSec);
    ar.F("error", v.error);
    ar.F("shifted", v.shifted);
}
template <typename Ar> void Items(Ar& ar, ScriptThrow& v)
{
    ar.F("from", v.from);
    ar.F("to", v.to);
    ar.F("base", v.base);
    ar.F("release", v.releaseSec);
    ar.F("arrive", v.arriveSec);
    ar.F("forOut", v.forOut);
}
template <typename Ar> void Items(Ar& ar, ScriptRunner& v)
{
    ar.F("player", v.player);
    ar.F("from", v.from);
    ar.F("to", v.to);
    ar.F("start", v.startSec);
    ar.F("arrive", v.arriveSec);
    ar.F("out", v.out);
    ar.F("outKind", v.outKind);
    ar.F("slide", v.slide);
}
template <typename Ar> void Items(Ar& ar, PlayScript& v)
{
    ar.F("anchorSeq", v.anchorSeq);
    ar.F("kind", v.kind);
    ar.F("bbType", v.battedBall);
    ar.F("bunt", v.bunt);
    ar.F("homeRun", v.homeRun);
    ar.F("offWall", v.offWall);
    ar.F("caught", v.caught);
    ar.F("hasFielder", v.hasFielder);
    ar.F("fieldedBy", v.fieldedBy);
    ar.F("fieldSec", v.fieldSec);
    ar.F("ball", v.ballPath);
    ar.F("fielders", v.fielders);
    ar.F("throws", v.throws);
    ar.F("runners", v.runners);
    ar.F("duration", v.durationSec);
}
template <typename Ar> void Items(Ar& ar, Runner& v)
{
    ar.F("player", v.player);
    ar.F("resp", v.responsiblePitcher);
    ar.F("earned", v.earned);
}
template <typename Ar> void Items(Ar& ar, TeamState& v)
{
    ar.F("team", v.team);
    ar.F("order", v.order);
    ar.F("pos", v.positions);
    ar.F("pitcher", v.pitcher);
    ar.F("dh", v.dhActive);
    ar.F("next", v.nextSlot);
    ar.F("removed", v.removed);
    ar.F("runs", v.runs);
    ar.F("hits", v.hits);
    ar.F("errors", v.errors);
    ar.F("line", v.lineScore);
}
template <typename Ar> void Items(Ar& ar, PitcherAppearance& v)
{
    ar.F("pitcher", v.pitcher);
    ar.F("team", v.team);
    ar.F("starter", v.starter);
    ar.F("entryLead", v.entryLead);
    ar.F("entryRunners", v.entryRunnersOn);
    ar.F("entryHalf", v.entryHalfIndex);
    ar.F("entryOuts", v.entryOuts);
    ar.F("entryEarnedOuts", v.entryEarnedOuts);
    ar.F("outs", v.outsRecorded);
    ar.F("bf", v.battersFaced);
    ar.F("pitches", v.pitches);
    ar.F("runs", v.runsAllowed);
    ar.F("er", v.earnedRuns);
    ar.F("leadLost", v.leadLostWhilePitching);
    ar.F("active", v.active);
    ar.F("visits", v.visitsThisInning);
}
template <typename Ar> void Items(Ar& ar, LeadChange& v)
{
    ar.F("team", v.team);
    ar.F("pitcher", v.pitcherOfRecord);
    ar.F("loser", v.losingPitcher);
}
template <typename Ar> void Items(Ar& ar, GameState& v)
{
    ar.F("inning", v.inning);
    ar.F("half", v.half);
    ar.F("halfIndex", v.halfIndex);
    ar.F("outs", v.outs);
    ar.F("balls", v.balls);
    ar.F("strikes", v.strikes);
    ar.F("bases", v.bases);
    ar.F("teams", v.teams);
    ar.F("started", v.started);
    ar.F("final", v.final);
    ar.F("tie", v.tie);
    ar.F("called", v.called);
    ar.F("noGame", v.noGame);
    ar.F("earnedOuts", v.earnedOuts);
    ar.F("paPitches", v.paPitches);
    ar.F("appearances", v.appearances);
    ar.F("currentAppearance", v.currentAppearance);
    ar.F("leadChanges", v.leadChanges);
}
template <typename Ar> void Items(Ar& ar, rules::AbsZone& v)
{
    ar.F("top", v.topCm);
    ar.F("bottom", v.bottomCm);
    ar.F("half", v.halfWidthCm);
}
template <typename Ar> void Items(Ar& ar, PitchDecision& v)
{
    ar.F("arsenal", v.arsenalIndex);
    ar.F("intent", v.intent);
    ar.F("x", v.targetX);
    ar.F("z", v.targetZ);
}
template <typename Ar> void Items(Ar& ar, domain::PitchSkill& v)
{
    ar.F("type", v.typeIndex);
    ar.F("prof", v.proficiency);
}
template <typename Ar> void Items(Ar& ar, PitchOutcome& v)
{
    ar.F("type", v.pitchType);
    ar.F("x", v.plateX);
    ar.F("z", v.plateZ);
    ar.F("kmh", v.speedKmh);
    ar.F("mistake", v.mistake);
    ar.F("stuff", v.stuff);
    ar.F("fastball", v.isFastball);
}
template <typename Ar> void Items(Ar& ar, PitchPrompt& v)
{
    ar.F("pitcher", v.pitcher);
    ar.F("batter", v.batter);
    ar.F("batterLeft", v.batterLeft);
    ar.F("fatigue", v.fatigue);
    ar.F("zone", v.zone);
    ar.F("ai", v.suggestion);
    ar.F("arsenal", v.arsenal);
    ar.F("fastball", v.fastballKmh);
}
template <typename Ar> void Items(Ar& ar, SwingPrompt& v)
{
    ar.F("pitcher", v.pitcher);
    ar.F("batter", v.batter);
    ar.F("batterLeft", v.batterLeft);
    ar.F("zone", v.zone);
    ar.F("pitch", v.pitch);
    ar.F("inZone", v.inZone);
    ar.F("flightMs", v.flightMs);
    ar.F("aiSwing", v.aiSwing);
    ar.F("ai", v.aiChoice);
    ar.F("buntAllowed", v.buntAllowed);
}
template <typename Ar> void Items(Ar& ar, PitchingPrompt& v)
{
    ar.F("team", v.team);
    ar.F("current", v.current);
    ar.F("pitches", v.pitches);
    ar.F("fatigue", v.fatigue);
    ar.F("runs", v.runsAllowed);
    ar.F("mustChange", v.mustChange);
    ar.F("aiChange", v.aiChange);
    ar.F("aiReliever", v.aiReliever);
    ar.F("aiVisit", v.aiMoundVisit);
    ar.F("visitAllowed", v.moundVisitAllowed);
    ar.F("options", v.options);
}
template <typename Ar> void Items(Ar& ar, SubPrompt& v)
{
    ar.F("team", v.team);
    ar.F("kind", v.kind);
    ar.F("base", v.base);
    ar.F("current", v.current);
    ar.F("ai", v.aiChoice);
    ar.F("bench", v.bench);
}
template <typename Ar> void Items(Ar& ar, AdvancePrompt& v)
{
    ar.F("runner", v.runner);
    ar.F("from", v.from);
    ar.F("target", v.target);
    ar.F("kind", v.kind);
    ar.F("safe", v.safeProb);
    ar.F("ai", v.aiAttempt);
}
template <typename Ar> void Items(Ar& ar, DecisionRequest& v)
{
    ar.F("seq", v.seq);
    ar.F("kind", v.kind);
    ar.F("team", v.team);
    ar.F("state", v.state);
    switch (v.kind) { // 해당 요청의 내용만
    case RequestKind::Pitch: ar.F("pitch", v.pitch); break;
    case RequestKind::Swing: ar.F("swing", v.swing); break;
    case RequestKind::Pitching: ar.F("pitching", v.pitching); break;
    case RequestKind::Sub: ar.F("sub", v.sub); break;
    case RequestKind::Advance: ar.F("advance", v.advance); break;
    case RequestKind::IntentionalWalk:
    case RequestKind::Bunt: ar.F("ai", v.aiFlag); break;
    case RequestKind::PaStart: break;
    }
}
// 클라이언트 입력
template <typename Ar> void Items(Ar& ar, HumanPitch& v)
{
    ar.F("d", v.decision);
    ar.F("neutral", v.input.neutral);
    ar.F("meter", v.input.meterQuality);
    ar.F("full", v.input.fullEffort);
}
template <typename Ar> void Items(Ar& ar, HumanSwing& v)
{
    ar.F("choice", v.choice);
    ar.F("neutral", v.input.neutral);
    ar.F("swingType", v.input.type);
    ar.F("timing", v.input.timingMs);
    ar.F("cursor", v.input.hasCursor);
    ar.F("cx", v.input.cursorDxCm);
    ar.F("cz", v.input.cursorDzCm);
    ar.F("buntDir", v.input.buntDir);
}
template <typename Ar> void Items(Ar& ar, PitchingOrder& v)
{
    ar.F("change", v.change);
    ar.F("reliever", v.reliever);
    ar.F("visit", v.moundVisit);
}
template <typename Ar> void Items(Ar& ar, SubOrder& v)
{
    ar.F("base", v.base);
    ar.F("player", v.player);
}
template <typename Ar> void Items(Ar& ar, TacticOrder& v)
{
    ar.F("kind", v.kind);
    ar.F("team", v.team);
    ar.F("player", v.player);
    ar.F("base", v.base);
}
template <typename Ar> void Items(Ar& ar, ControlConfig& v)
{
    ar.F("pitching", v.pitching);
    ar.F("batting", v.batting);
    ar.F("tactics", v.tactics);
    ar.F("running", v.running);
    ar.F("clutchOnly", v.clutchOnly);
    ar.F("stealAi", v.stealAi);
    ar.F("pickoffAi", v.pickoffAi);
    ar.F("alignment", v.alignment);
    ar.F("pace", v.pace);
}

// 이벤트 (읽기 전용: 쓰기는 해시 기준인 EventToJson)
void Items(Reader& ar, NoData&) { (void)ar; }
void Items(Reader& ar, GameStartData& v)
{
    ar.F("away", v.away);
    ar.F("home", v.home);
    ar.F("stadium", v.stadium);
    std::string seed;
    ar.F("seed", seed);
    const auto r = std::from_chars(seed.data(), seed.data() + seed.size(), v.seed);
    if (ar.Ok() && (r.ec != std::errc{} || r.ptr != seed.data() + seed.size())) {
        ar.Fail("seed");
    }
    ar.F("tempC", v.temperatureC);
    ar.F("windMps", v.windSpeedMps);
    ar.F("windDir", v.windDirDeg);
}
void Items(Reader& ar, LineupData& v)
{
    ar.F("team", v.team);
    ar.F("order", v.order);
    ar.F("pos", v.positions);
    ar.F("pitcher", v.pitcher);
}
void Items(Reader& ar, PitchThrownData& v)
{
    ar.F("pitcher", v.pitcher);
    ar.F("batter", v.batter);
    ar.F("pitchType", v.pitchType);
    ar.F("tx", v.targetX);
    ar.F("tz", v.targetZ);
    ar.F("x", v.plateX);
    ar.F("z", v.plateZ);
    ar.F("kmh", v.speedKmh);
    ar.F("mistake", v.mistake);
}
void Items(Reader& ar, PitchResultData& v)
{
    ar.F("call", v.call);
    ar.F("abs", v.absJudged);
    ar.F("zTop", v.zoneTopCm);
    ar.F("zBot", v.zoneBottomCm);
}
void Items(Reader& ar, BattedBallData& v)
{
    ar.F("bbType", v.type);
    ar.F("ev", v.exitVeloKmh);
    ar.F("la", v.launchAngleDeg);
    ar.F("spray", v.sprayDeg);
    ar.F("lx", v.landingX);
    ar.F("ly", v.landingY);
    ar.F("hang", v.hangTimeSec);
    ar.F("fieldable", v.fieldable);
    ar.F("fielder", v.responsibleFielder);
    ar.F("xOut", v.expectedOut);
}
void Items(Reader& ar, RunnerAdvanceData& v)
{
    ar.F("runner", v.runner);
    ar.F("from", v.from);
    ar.F("to", v.to);
    ar.F("onError", v.onError);
    ar.F("cause", v.cause);
}
void Items(Reader& ar, OutData& v)
{
    ar.F("player", v.player);
    ar.F("base", v.base);
    ar.F("kind", v.kind);
}
void Items(Reader& ar, RunData& v)
{
    ar.F("runner", v.runner);
    ar.F("respPitcher", v.responsiblePitcher);
    ar.F("batter", v.batter);
    ar.F("rbi", v.rbi);
    ar.F("earned", v.earned);
}
void Items(Reader& ar, PlateAppearanceEndData& v)
{
    ar.F("batter", v.batter);
    ar.F("pitcher", v.pitcher);
    std::string code;
    ar.F("result", code);
    bool found = false;
    for (int i = 0; i <= static_cast<int>(PaResult::CatcherInterference); ++i) {
        if (PaResultCode(static_cast<PaResult>(i)) == code) {
            v.result = static_cast<PaResult>(i);
            found = true;
        }
    }
    if (ar.Ok() && !found) {
        ar.Fail("result");
    }
    ar.F("rbi", v.rbi);
    ar.F("pitches", v.pitches);
    ar.F("bbType", v.battedBall);
    ar.F("gidp", v.groundIntoDoublePlay);
}
void Items(Reader& ar, SubstitutionData& v)
{
    ar.F("team", v.team);
    ar.F("kind", v.kind);
    ar.F("out", v.out);
    ar.F("in", v.in);
    ar.F("slot", v.battingSlot);
    ar.F("pos", v.position);
}
void Items(Reader& ar, StolenBaseData& v)
{
    ar.F("runner", v.runner);
    ar.F("toBase", v.toBase);
    ar.F("success", v.success);
}
void Items(Reader& ar, PickoffData& v)
{
    ar.F("pitcher", v.pitcher);
    ar.F("base", v.base);
    ar.F("out", v.out);
}
void Items(Reader& ar, ClockViolationData& v)
{
    ar.F("byPitcher", v.byPitcher);
    ar.F("penalty", v.penalty);
}
void Items(Reader& ar, MoundVisitData& v)
{
    ar.F("team", v.team);
    ar.F("pitcher", v.pitcher);
    ar.F("visit", v.visitNumber);
}
void Items(Reader& ar, GameEndData& v)
{
    ar.F("away", v.scoreAway);
    ar.F("home", v.scoreHome);
    ar.F("innings", v.innings);
    ar.F("tie", v.tie);
    ar.F("called", v.called);
    ar.F("win", v.decisions.win);
    ar.F("loss", v.decisions.loss);
    ar.F("save", v.decisions.save);
    ar.F("holds", v.decisions.holds);
    ar.F("blownSaves", v.decisions.blownSaves);
}
void Items(Reader& ar, FieldingCreditData& v)
{
    ar.F("team", v.team);
    ar.F("fielder", v.fielder);
    ar.F("pos", v.position);
    ar.F("kind", v.kind);
}
void Items(Reader& ar, InjuryData& v)
{
    ar.F("team", v.team);
    ar.F("player", v.player);
    ar.F("cause", v.cause);
}

// ---------------------------------------------------------------- 값 하나 쓰기·읽기

template <typename T> void Writer::Put(const T& v)
{
    if constexpr (std::is_same_v<T, bool>) {
        out += v ? "true" : "false";
    } else if constexpr (std::is_enum_v<T>) {
        static_assert(kLast<T> > 0, "kLast 에 열거형을 추가할 것");
        out += std::to_string(static_cast<int>(v));
    } else if constexpr (std::is_integral_v<T>) {
        out += std::to_string(v);
    } else if constexpr (std::is_floating_point_v<T>) {
        KBU_ASSERT(v - v == 0.0); // 무한대·NaN 은 JSON 으로 쓸 수 없다
        char buf[32];
        const auto r = std::to_chars(buf, buf + sizeof(buf), v);
        out.append(buf, r.ptr);
    } else if constexpr (std::is_convertible_v<T, std::string_view>) {
        AppendString(out, v);
    } else if constexpr (IsId<T>::value) {
        out += v.IsValid() ? std::to_string(v.value) : "null";
    } else if constexpr (IsOptional<T>::value) {
        if (v) {
            Put(*v);
        } else {
            out += "null";
        }
    } else if constexpr (IsVector<T>::value || IsArray<T>::value) {
        out += '[';
        for (std::size_t i = 0; i < v.size(); ++i) {
            if (i > 0) {
                out += ',';
            }
            Put(v[i]);
        }
        out += ']';
    } else {
        Writer inner(out);
        Items(inner, const_cast<T&>(v)); // Writer 는 값을 바꾸지 않는다
        inner.Close();
    }
}

template <typename T> void Reader::Get(yyjson_val* v, T& o)
{
    if constexpr (std::is_same_v<T, bool>) {
        ok = yyjson_is_bool(v);
        o = yyjson_get_bool(v);
    } else if constexpr (std::is_enum_v<T>) {
        static_assert(kLast<T> > 0, "kLast 에 열거형을 추가할 것");
        int i = -1;
        Get(v, i);
        ok = ok && i >= (std::is_same_v<T, domain::Position> ? 1 : 0) && i <= kLast<T>;
        if (ok) {
            o = static_cast<T>(i);
        }
    } else if constexpr (std::is_integral_v<T>) {
        static_assert(sizeof(T) <= 4);
        ok = yyjson_is_int(v);
        if (ok) {
            const bool big = yyjson_is_uint(v) && yyjson_get_uint(v) > std::numeric_limits<std::uint32_t>::max();
            const long long i = big ? std::numeric_limits<long long>::max() : yyjson_get_sint(v);
            ok = i >= static_cast<long long>(std::numeric_limits<T>::min()) &&
                 i <= static_cast<long long>(std::numeric_limits<T>::max());
            if (ok) {
                o = static_cast<T>(i);
            }
        }
    } else if constexpr (std::is_floating_point_v<T>) {
        ok = yyjson_is_num(v);
        o = yyjson_get_num(v);
    } else if constexpr (std::is_same_v<T, std::string>) {
        ok = yyjson_is_str(v);
        if (ok) {
            o.assign(yyjson_get_str(v), yyjson_get_len(v));
        }
    } else if constexpr (IsId<T>::value) {
        if (yyjson_is_null(v)) {
            o = T{};
        } else {
            Get(v, o.value);
        }
    } else if constexpr (IsOptional<T>::value) {
        if (yyjson_is_null(v)) {
            o.reset();
        } else {
            o.emplace();
            Get(v, *o);
        }
    } else if constexpr (IsVector<T>::value || IsArray<T>::value) {
        ok = yyjson_is_arr(v);
        if constexpr (IsVector<T>::value) {
            if (ok) {
                o.clear();
                o.resize(yyjson_arr_size(v));
            }
        } else {
            ok = ok && yyjson_arr_size(v) == o.size();
        }
        std::size_t i = 0;
        std::size_t n = 0;
        yyjson_val* item = nullptr;
        if (ok) {
            yyjson_arr_foreach(v, i, n, item)
            {
                Get(item, o[i]);
                if (!ok) {
                    return;
                }
            }
        }
    } else {
        Reader inner(v);
        Items(inner, o);
        ok = inner.Ok();
        if (!ok) {
            bad = inner.Bad();
        }
    }
}

template <typename T> std::string ToJson(const T& v)
{
    std::string out;
    Writer w(out);
    Items(w, const_cast<T&>(v));
    w.Close();
    return out;
}

Error BadLine(const std::string& what)
{
    return MakeError(ErrorCode::ParseError, "잘못된 줄: " + what);
}

template <typename T> Result<T> FromValue(yyjson_val* v)
{
    T out;
    Reader r(v);
    Items(r, out);
    if (!r.Ok()) {
        return BadLine(r.Bad());
    }
    return out;
}

template <typename T> bool ReadPayload(Reader& r, GameEvent& e)
{
    T d;
    r.F("data", d);
    e.data = std::move(d);
    return r.Ok();
}

Result<GameEvent> EventFromValue(yyjson_val* v)
{
    GameEvent e;
    Reader r(v);
    std::string type;
    std::string half;
    r.F("seq", e.seq);
    r.F("type", type);
    r.F("inn", e.snap.inning);
    r.F("half", half);
    r.F("outs", e.snap.outs);
    r.F("b", e.snap.balls);
    r.F("s", e.snap.strikes);
    r.F("bases", e.snap.bases);
    r.F("sa", e.snap.scoreAway);
    r.F("sh", e.snap.scoreHome);
    if (!r.Ok() || (half != "T" && half != "B")) {
        return BadLine(r.Ok() ? "half" : r.Bad());
    }
    e.snap.half = half == "T" ? Half::Top : Half::Bottom;
    int t = 0;
    while (t <= static_cast<int>(EventType::Injury) && EventTypeName(static_cast<EventType>(t)) != type) {
        ++t;
    }
    if (t > static_cast<int>(EventType::Injury)) {
        return BadLine("type " + type);
    }
    e.type = static_cast<EventType>(t);
    bool ok = false;
    switch (e.type) {
    case EventType::GameStart: ok = ReadPayload<GameStartData>(r, e); break;
    case EventType::LineupSet: ok = ReadPayload<LineupData>(r, e); break;
    case EventType::PitchThrown: ok = ReadPayload<PitchThrownData>(r, e); break;
    case EventType::PitchResult: ok = ReadPayload<PitchResultData>(r, e); break;
    case EventType::BattedBall: ok = ReadPayload<BattedBallData>(r, e); break;
    case EventType::RunnerAdvance: ok = ReadPayload<RunnerAdvanceData>(r, e); break;
    case EventType::Out: ok = ReadPayload<OutData>(r, e); break;
    case EventType::Run: ok = ReadPayload<RunData>(r, e); break;
    case EventType::PlateAppearanceEnd: ok = ReadPayload<PlateAppearanceEndData>(r, e); break;
    case EventType::Substitution: ok = ReadPayload<SubstitutionData>(r, e); break;
    case EventType::StolenBaseAttempt: ok = ReadPayload<StolenBaseData>(r, e); break;
    case EventType::PickoffAttempt: ok = ReadPayload<PickoffData>(r, e); break;
    case EventType::PitchClockViolation: ok = ReadPayload<ClockViolationData>(r, e); break;
    case EventType::MoundVisit: ok = ReadPayload<MoundVisitData>(r, e); break;
    case EventType::GameEnd: ok = ReadPayload<GameEndData>(r, e); break;
    case EventType::FieldingCredit: ok = ReadPayload<FieldingCreditData>(r, e); break;
    case EventType::Injury: ok = ReadPayload<InjuryData>(r, e); break;
    case EventType::InningStart:
    case EventType::InningEnd:
    case EventType::Balk: ok = ReadPayload<NoData>(r, e); break;
    }
    if (!ok) {
        return BadLine(type + "." + r.Bad());
    }
    return e;
}

std::string Hex(std::uint64_t v)
{
    char buf[20];
    std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(v));
    return buf;
}

// {"t":종류, 추가 항목...}
template <typename Fn> std::string Line(std::string_view type, Fn&& fill)
{
    std::string out;
    Writer w(out);
    w.F("t", type);
    fill(w);
    w.Close();
    return out;
}
std::string Line(std::string_view type)
{
    return Line(type, [](Writer&) {});
}

std::string ErrorLine(std::string_view msg)
{
    return Line("error", [&](Writer& w) { w.F("msg", msg); });
}

// 화면 쪽 버그로 엉뚱한 값이 와도 판정이 깨지지 않게 입력 범위를 제한한다
void Limit(HumanPitch& p)
{
    p.decision.targetX = dm::Clamp(p.decision.targetX, -150.0, 150.0);
    p.decision.targetZ = dm::Clamp(p.decision.targetZ, -50.0, 250.0);
    p.input.meterQuality = dm::Clamp(p.input.meterQuality, 0.0, 1.0);
}
void Limit(HumanSwing& s)
{
    s.input.timingMs = dm::Clamp(s.input.timingMs, -1000.0, 1000.0);
    s.input.cursorDxCm = dm::Clamp(s.input.cursorDxCm, -300.0, 300.0);
    s.input.cursorDzCm = dm::Clamp(s.input.cursorDzCm, -300.0, 300.0);
    s.input.buntDir = std::clamp(s.input.buntDir, -1, 1);
}

} // namespace

std::string PlayScriptToJson(const PlayScript& s)
{
    return ToJson(s);
}

std::string RequestToJson(const DecisionRequest& r)
{
    return ToJson(r);
}

Result<GameEvent> EventFromJson(std::string_view line)
{
    const Doc doc = Parse(line);
    return EventFromValue(yyjson_doc_get_root(doc.get()));
}

Result<PlayScript> PlayScriptFromJson(std::string_view line)
{
    const Doc doc = Parse(line);
    return FromValue<PlayScript>(yyjson_doc_get_root(doc.get()));
}

Result<DecisionRequest> RequestFromJson(std::string_view line)
{
    const Doc doc = Parse(line);
    return FromValue<DecisionRequest>(yyjson_doc_get_root(doc.get()));
}

std::uint64_t PackFingerprint(const data::LoadedPack& pack)
{
    std::string ids = pack.manifest.packId;
    auto add = [&ids](const std::string& s) {
        ids += '\n';
        ids += s;
    };
    for (const auto& p : pack.players) {
        add(p.sourceId);
    }
    for (const auto& t : pack.teams) {
        add(t.sourceId);
    }
    for (const auto& s : pack.stadiums) {
        add(s.nameKo);
    }
    for (const auto& d : pack.pitchTypes) {
        add(d.key);
    }
    return random::Fnv1a64(ids);
}

// ---------------------------------------------------------------- 서버

WireServer::WireServer(InteractiveGame& game, std::string gameId, std::uint64_t packFingerprint)
    : game(game), gameId(std::move(gameId)), fingerprint(packFingerprint)
{
}

void WireServer::Connected()
{
    greeted = false;
    cursor = 0;
    requestSent = 0;
}

void WireServer::Pump()
{
    if (ended) {
        return;
    }
    // 끝났는지를 먼저 본다: 끝난 뒤에는 새 이벤트가 생기지 않으므로 end 가 항상 마지막 줄이다
    const bool finished = game.Finished();
    std::vector<GameEvent> newEvents;
    std::vector<PlayScript> newScripts;
    game.TakeStream(newEvents, newScripts);
    std::size_t s = 0;
    auto addLine = [this](std::string_view type, const std::string& d) {
        lines.push_back(Line(type, [&](Writer& w) {
            w.F("n", static_cast<std::uint32_t>(lines.size()));
            w.Raw("d", d);
        }));
    };
    // 연출 자료는 기준 이벤트 다음, 그 결과 이벤트 앞 (묶음이 어디서 나뉘어도 순서가 같다)
    for (const GameEvent& e : newEvents) {
        for (; s < newScripts.size() && newScripts[s].anchorSeq < e.seq; ++s) {
            addLine("script", PlayScriptToJson(newScripts[s]));
        }
        addLine("event", EventToJson(e));
        events.push_back(e);
    }
    for (; s < newScripts.size(); ++s) {
        addLine("script", PlayScriptToJson(newScripts[s]));
    }
    if (finished) {
        const Result<GameSummary> r = game.Summary();
        lines.push_back(Line("end", [&](Writer& w) {
            w.F("n", static_cast<std::uint32_t>(lines.size()));
            w.F("ok", r.Ok());
            w.F("away", r.Ok() ? r.Value().awayRuns : 0);
            w.F("home", r.Ok() ? r.Value().homeRuns : 0);
            w.F("innings", r.Ok() ? r.Value().innings : 0);
            w.F("tie", r.Ok() && r.Value().tie);
            w.F("hash", Hex(EventHash(events)));
            w.F("msg", r.Ok() ? std::string() : r.GetError().message);
        }));
        ended = true;
    }
}

std::vector<std::string> WireServer::Poll()
{
    std::vector<std::string> out;
    // 요청을 먼저 읽는다: 엔진은 요청에서 멈춰 있으므로 그 앞의 이벤트는 이어서 모두 꺼낼 수 있다
    const std::optional<DecisionRequest> request = game.Pending();
    Pump();
    if (!greeted) {
        return out;
    }
    out.assign(lines.begin() + static_cast<std::ptrdiff_t>(cursor), lines.end());
    cursor = lines.size();
    if (request && request->seq != requestSent) {
        out.push_back(Line("request", [&](Writer& w) { w.Raw("d", RequestToJson(*request)); }));
        requestSent = request->seq;
    }
    return out;
}

std::vector<std::string> WireServer::Receive(std::string_view line)
{
    if (line.size() > kMaxClientLine) {
        return {ErrorLine("줄이 너무 김")};
    }
    const Doc doc = Parse(line);
    yyjson_val* root = yyjson_doc_get_root(doc.get());
    Reader r(root);
    std::string type;
    r.F("t", type);
    if (!r.Ok()) {
        return {ErrorLine("JSON 객체가 아니거나 t 가 없음")};
    }
    if (type == "hello") {
        int version = 0;
        std::string clientGame;
        std::uint32_t from = 0;
        r.F("v", version);
        r.F("game", clientGame);
        r.F("from", from);
        if (!r.Ok()) {
            return {ErrorLine("hello: " + r.Bad())};
        }
        if (version != kWireVersion) {
            return {ErrorLine("형식 버전이 다름: 서버 " + std::to_string(kWireVersion) + ", 클라이언트 " +
                              std::to_string(version))};
        }
        Pump();
        cursor = clientGame == gameId ? std::min<std::size_t>(from, lines.size()) : 0;
        requestSent = 0;
        greeted = true;
        return {Line("welcome", [&](Writer& w) {
            w.F("v", kWireVersion);
            w.F("game", gameId);
            w.F("pack", Hex(fingerprint));
            w.F("lines", static_cast<std::uint32_t>(lines.size()));
        })};
    }
    if (!greeted) {
        return {ErrorLine("hello 를 먼저 보내야 함")};
    }
    if (type == "beat") {
        return {};
    }
    if (type == "bye") {
        bye = true;
        return {};
    }
    if (type == "delegate") {
        game.DelegateAll();
        return {};
    }
    if (type == "order") {
        TacticOrder o;
        r.F("d", o);
        if (!r.Ok() || o.team < kAway || o.team > kHome || o.base < 0 || o.base > 3) {
            return {ErrorLine("order: " + r.Bad())};
        }
        game.QueueOrder(o);
        return {};
    }
    if (type == "control") {
        ControlConfig c;
        r.F("d", c);
        if (!r.Ok()) {
            return {ErrorLine("control: " + r.Bad())};
        }
        game.SetControl(c);
        return {};
    }

    std::uint32_t seq = 0;
    r.F("seq", seq);
    bool accepted = false;
    if (type == "pitch") {
        HumanPitch p;
        r.F("d", p);
        Limit(p);
        accepted = r.Ok() && game.SubmitPitch(seq, p);
    } else if (type == "swing") {
        HumanSwing s;
        r.F("d", s);
        Limit(s);
        accepted = r.Ok() && game.SubmitSwing(seq, s);
    } else if (type == "pitching") {
        PitchingOrder o;
        r.F("d", o);
        accepted = r.Ok() && game.SubmitPitching(seq, o);
    } else if (type == "sub") {
        SubOrder o;
        r.F("d", o);
        accepted = r.Ok() && game.SubmitSub(seq, o);
    } else if (type == "flag") {
        bool yes = false;
        r.F("d", yes);
        accepted = r.Ok() && game.SubmitFlag(seq, yes);
    } else if (type == "ai") {
        accepted = r.Ok() && game.SubmitAi(seq);
    } else {
        return {ErrorLine("알 수 없는 종류: " + type)};
    }
    if (!r.Ok()) {
        return {ErrorLine(type + ": " + r.Bad())};
    }
    if (!accepted) {
        // 이미 답했거나 종류가 다른 요청. 지금 요청을 다시 보내 화면이 맞춰 가게 한다
        requestSent = 0;
        return {ErrorLine(type + ": 대기 중인 요청이 아님 (번호 " + std::to_string(seq) + ")")};
    }
    return {};
}

// ---------------------------------------------------------------- 클라이언트

std::string WireClient::Hello() const
{
    return Line("hello", [&](Writer& w) {
        w.F("v", kWireVersion);
        w.F("game", gameId);
        w.F("from", static_cast<std::uint32_t>(next));
    });
}

Status WireClient::Receive(std::string_view line)
{
    const Doc doc = Parse(line);
    yyjson_val* root = yyjson_doc_get_root(doc.get());
    Reader r(root);
    std::string type;
    r.F("t", type);
    if (!r.Ok()) {
        return BadLine("t");
    }
    if (type == "beat") {
        return Status::Success();
    }
    if (type == "error") {
        r.F("msg", serverError);
        return Status::Success();
    }
    if (type == "welcome") {
        int version = 0;
        std::string game;
        std::string pack;
        r.F("v", version);
        r.F("game", game);
        r.F("pack", pack);
        if (!r.Ok() || version != kWireVersion) {
            return BadLine(r.Ok() ? "형식 버전이 다름" : r.Bad());
        }
        if (pack != Hex(fingerprint)) {
            return MakeError(ErrorCode::ValidationError, "서버와 데이터 팩이 다름 (선수 번호가 맞지 않음)");
        }
        gameChanged = !gameId.empty() && gameId != game;
        if (gameId != game) {
            gameId = game;
            next = 0;
            events.clear();
            scripts.clear();
            end.reset();
        }
        pending.reset(); // 아직 유효하면 서버가 다시 보낸다
        return Status::Success();
    }
    if (type == "request") {
        auto q = FromValue<DecisionRequest>(yyjson_obj_get(root, "d"));
        if (!q) {
            return q.GetError();
        }
        pending = std::move(q).Value();
        return Status::Success();
    }

    std::uint32_t n = 0;
    r.F("n", n);
    if (!r.Ok()) {
        return BadLine(type);
    }
    if (n < next) {
        return Status::Success(); // 이미 받은 줄
    }
    if (n > next) {
        return MakeError(ErrorCode::ValidationError,
                         "줄이 빠짐: " + std::to_string(next) + " 다음에 " + std::to_string(n));
    }
    if (type == "event") {
        auto e = EventFromValue(yyjson_obj_get(root, "d"));
        if (!e) {
            return e.GetError();
        }
        events.push_back(std::move(e).Value());
    } else if (type == "script") {
        auto s = FromValue<PlayScript>(yyjson_obj_get(root, "d"));
        if (!s) {
            return s.GetError();
        }
        scripts.push_back(std::move(s).Value());
    } else if (type == "end") {
        WireEnd e;
        std::string hash;
        r.F("ok", e.ok);
        r.F("away", e.awayRuns);
        r.F("home", e.homeRuns);
        r.F("innings", e.innings);
        r.F("tie", e.tie);
        r.F("hash", hash);
        r.F("msg", e.message);
        const auto c = std::from_chars(hash.data(), hash.data() + hash.size(), e.hash, 16);
        if (!r.Ok() || c.ec != std::errc{}) {
            return BadLine("end");
        }
        end = e;
    } else {
        return BadLine("알 수 없는 종류 " + type);
    }
    pending.reset(); // 요청 뒤에 경기가 진행됐으면 그 요청은 끝난 것
    ++next;
    return Status::Success();
}

std::vector<GameEvent> WireClient::TakeEvents()
{
    std::vector<GameEvent> out;
    out.swap(events);
    return out;
}

std::vector<PlayScript> WireClient::TakePlayScripts()
{
    std::vector<PlayScript> out;
    out.swap(scripts);
    return out;
}

void WireClient::Answered(std::uint32_t seq)
{
    if (pending && pending->seq == seq) {
        pending.reset();
    }
}

namespace {

template <typename T> std::string AnswerLine(const char* type, std::uint32_t seq, const T& d)
{
    return Line(type, [&](Writer& w) {
        w.F("seq", seq);
        w.F("d", d);
    });
}

} // namespace

std::string WireClient::SubmitPitch(std::uint32_t seq, const HumanPitch& p)
{
    Answered(seq);
    return AnswerLine("pitch", seq, p);
}

std::string WireClient::SubmitSwing(std::uint32_t seq, const HumanSwing& s)
{
    Answered(seq);
    return AnswerLine("swing", seq, s);
}

std::string WireClient::SubmitPitching(std::uint32_t seq, const PitchingOrder& o)
{
    Answered(seq);
    return AnswerLine("pitching", seq, o);
}

std::string WireClient::SubmitSub(std::uint32_t seq, const SubOrder& o)
{
    Answered(seq);
    return AnswerLine("sub", seq, o);
}

std::string WireClient::SubmitFlag(std::uint32_t seq, bool yes)
{
    Answered(seq);
    return AnswerLine("flag", seq, yes);
}

std::string WireClient::SubmitAi(std::uint32_t seq)
{
    Answered(seq);
    return Line("ai", [&](Writer& w) { w.F("seq", seq); });
}

std::string WireClient::DelegateAll()
{
    pending.reset();
    return Line("delegate");
}

std::string WireClient::QueueOrder(const TacticOrder& o)
{
    return Line("order", [&](Writer& w) { w.F("d", o); });
}

std::string WireClient::SetControl(const ControlConfig& c)
{
    return Line("control", [&](Writer& w) { w.F("d", c); });
}

std::string WireClient::Beat()
{
    return Line("beat");
}

std::string WireClient::Bye()
{
    return Line("bye");
}

} // namespace kbu::match
