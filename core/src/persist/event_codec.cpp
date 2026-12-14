#include "kbu/persist/event_codec.hpp"

#include "kbu/base/assert.hpp"
#include "kbu/persist/bytes.hpp"

#include <zstd.h>

#include <cmath>
#include <type_traits>

namespace kbu::persist {

using namespace kbu::match;

namespace {

// 구조체별 필드 목록 (쓰기·읽기 공용)
template <class A> void Io(A& a, EventSnapshot& s)
{
    a(s.inning), a(s.half), a(s.outs), a(s.balls), a(s.strikes);
    for (auto& b : s.bases) {
        a(b);
    }
    a(s.scoreAway), a(s.scoreHome), a(s.batter), a(s.pitcher);
}
template <class A> void Io(A&, NoData&) {}
template <class A> void Io(A& a, GameStartData& d)
{
    a(d.away), a(d.home), a(d.stadium), a(d.seed), a(d.temperatureC), a(d.windSpeedMps), a(d.windDirDeg);
}
template <class A> void Io(A& a, LineupData& d)
{
    a(d.team);
    for (auto& p : d.order) {
        a(p);
    }
    for (auto& p : d.positions) {
        a(p);
    }
    a(d.pitcher);
}
template <class A> void Io(A& a, PitchThrownData& d)
{
    a(d.pitcher), a(d.batter), a(d.pitchType), a(d.targetX), a(d.targetZ), a(d.plateX), a(d.plateZ), a(d.speedKmh),
        a(d.mistake);
}
template <class A> void Io(A& a, PitchResultData& d) { a(d.call), a(d.absJudged), a(d.zoneTopCm), a(d.zoneBottomCm); }
template <class A> void Io(A& a, BattedBallData& d)
{
    a(d.type), a(d.exitVeloKmh), a(d.launchAngleDeg), a(d.sprayDeg), a(d.landingX), a(d.landingY), a(d.hangTimeSec);
    a(d.fieldable), a(d.responsibleFielder), a(d.expectedOut);
}
template <class A> void Io(A& a, RunnerAdvanceData& d) { a(d.runner), a(d.from), a(d.to), a(d.onError), a(d.cause); }
template <class A> void Io(A& a, OutData& d) { a(d.player), a(d.base), a(d.kind); }
template <class A> void Io(A& a, RunData& d)
{
    a(d.runner), a(d.responsiblePitcher), a(d.batter), a(d.rbi), a(d.earned);
}
template <class A> void Io(A& a, PlateAppearanceEndData& d)
{
    a(d.batter), a(d.pitcher), a(d.result), a(d.rbi), a(d.pitches), a(d.battedBall), a(d.groundIntoDoublePlay);
}
template <class A> void Io(A& a, SubstitutionData& d)
{
    a(d.team), a(d.kind), a(d.out), a(d.in), a(d.battingSlot), a(d.position);
}
template <class A> void Io(A& a, StolenBaseData& d) { a(d.runner), a(d.toBase), a(d.success); }
template <class A> void Io(A& a, PickoffData& d) { a(d.pitcher), a(d.base), a(d.out); }
template <class A> void Io(A& a, ClockViolationData& d) { a(d.byPitcher), a(d.penalty); }
template <class A> void Io(A& a, MoundVisitData& d) { a(d.team), a(d.pitcher), a(d.visitNumber); }
template <class A> void IoIds(A& a, std::vector<PlayerId>& v)
{
    std::uint32_t n = static_cast<std::uint32_t>(v.size());
    a(n);
    if (n > 64) {
        n = 0; // 손상 방지 (경기당 홀드 투수가 64명을 넘을 수 없다)
    }
    v.resize(n);
    for (auto& p : v) {
        a(p);
    }
}
template <class A> void Io(A& a, GameEndData& d)
{
    a(d.scoreAway), a(d.scoreHome), a(d.innings), a(d.tie), a(d.called);
    a(d.decisions.win), a(d.decisions.loss), a(d.decisions.save);
    IoIds(a, d.decisions.holds);
    IoIds(a, d.decisions.blownSaves);
}
template <class A> void Io(A& a, FieldingCreditData& d) { a(d.team), a(d.fielder), a(d.position), a(d.kind); }
template <class A> void Io(A& a, InjuryData& d) { a(d.team), a(d.player), a(d.cause); }

// 실수만 0.001 단위로 맞추는 '아카이브'
struct Quantizer
{
    static constexpr bool kReading = false;
    void operator()(double& v)
    {
        v = static_cast<double>(std::llround(v * 1000.0)) / 1000.0;
    }
    template <class T> void operator()(T&) {}
    std::size_t Size(std::size_t n) { return n; }
    bool Ok() const { return true; }
};

template <std::size_t I = 0> bool EmplacePayload(EventPayload& p, std::size_t index)
{
    if constexpr (I < std::variant_size_v<EventPayload>) {
        if (index == I) {
            p.emplace<I>();
            return true;
        }
        return EmplacePayload<I + 1>(p, index);
    } else {
        return false;
    }
}

} // namespace

} // namespace kbu::persist

namespace kbu::match {

void QuantizeEvent(GameEvent& e)
{
    persist::Quantizer q;
    std::visit([&](auto& d) { persist::Io(q, d); }, e.data);
}

} // namespace kbu::match

namespace kbu::persist {

std::string EncodeEvents(const std::vector<GameEvent>& events)
{
    ByteWriter w;
    w.buf.push_back(static_cast<char>(kEventCodecVersion));
    w.U(events.size());
    for (const GameEvent& src : events) {
        GameEvent e = src;
        w(e.seq);
        w(e.type);
        Io(w, e.snap);
        w.U(e.data.index());
        std::visit([&](auto& d) { Io(w, d); }, e.data);
    }
    return std::move(w.buf);
}

Result<std::vector<GameEvent>> DecodeEvents(const std::string& bytes)
{
    if (bytes.empty() || static_cast<std::uint8_t>(bytes[0]) != kEventCodecVersion) {
        return MakeError(ErrorCode::ParseError, "이벤트 코덱: 지원하지 않는 버전");
    }
    const std::string body = bytes.substr(1);
    ByteReader r(bytes, 1);
    const std::uint64_t n = r.U();
    if (!r.Ok() || n > 100000) {
        return MakeError(ErrorCode::ParseError, "이벤트 코덱: 이벤트 수 손상");
    }
    std::vector<GameEvent> out(static_cast<std::size_t>(n));
    for (GameEvent& e : out) {
        r(e.seq);
        r(e.type);
        Io(r, e.snap);
        const std::uint64_t idx = r.U();
        if (!r.Ok() || !EmplacePayload(e.data, static_cast<std::size_t>(idx))) {
            return MakeError(ErrorCode::ParseError, "이벤트 코덱: 페이로드 종류 손상");
        }
        std::visit([&](auto& d) { Io(r, d); }, e.data);
        if (!r.Ok()) {
            return MakeError(ErrorCode::ParseError, "이벤트 코덱: 데이터가 잘림");
        }
    }
    if (!r.AtEnd()) {
        return MakeError(ErrorCode::ParseError, "이벤트 코덱: 남는 바이트");
    }
    return out;
}

std::string Compress(const std::string& raw, int level)
{
    std::string out(ZSTD_compressBound(raw.size()), '\0');
    const std::size_t n = ZSTD_compress(out.data(), out.size(), raw.data(), raw.size(), level);
    KBU_ASSERT(!ZSTD_isError(n));
    out.resize(n);
    return out;
}

Result<std::string> Decompress(const std::string& compressed)
{
    const unsigned long long size = ZSTD_getFrameContentSize(compressed.data(), compressed.size());
    if (size == ZSTD_CONTENTSIZE_ERROR || size == ZSTD_CONTENTSIZE_UNKNOWN || size > (1ULL << 30)) {
        return MakeError(ErrorCode::ParseError, "zstd: 프레임 손상");
    }
    std::string out(static_cast<std::size_t>(size), '\0');
    const std::size_t n = ZSTD_decompress(out.data(), out.size(), compressed.data(), compressed.size());
    if (ZSTD_isError(n) || n != size) {
        return MakeError(ErrorCode::ParseError, "zstd: 해제 실패");
    }
    return out;
}

std::string PackEvents(const std::vector<GameEvent>& events)
{
    return Compress(EncodeEvents(events));
}

Result<std::vector<GameEvent>> UnpackEvents(const std::string& blob)
{
    auto raw = Decompress(blob);
    if (!raw) {
        return raw.GetError();
    }
    return DecodeEvents(raw.Value());
}

} // namespace kbu::persist
