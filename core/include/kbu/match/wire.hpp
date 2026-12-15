#pragma once

#include "kbu/base/result.hpp"
#include "kbu/match/interactive.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// 별도 프로세스 모드 (20 §3.2 B, 디버그용): 코어는 이 프로세스에서 경기를 돌리고, 3D 클라이언트는 다른 프로세스에서
// JSON 줄로 이벤트·연출 자료·결정 요청을 받고 사람 입력을 보낸다. 여기에는 줄 형식만 있고 통신(TCP)은 없다.
//
// 서버 → 클라이언트 (한 줄 = JSON 객체 하나)
//   welcome {v, game, pack, lines}   hello 에 대한 답
//   event   {n, d}                   d = EventToJson 과 같은 내용
//   script  {n, d}                   연출 자료. 기준 이벤트(anchorSeq) 바로 뒤에 온다
//   end     {n, ok, away, home, innings, tie, hash, msg}
//   request {d}                      사람 결정 요청. 앞의 줄을 모두 보낸 뒤에 온다
//   beat    {}                       연결 확인
//   error   {msg}                    받은 줄을 처리하지 못함 (경기는 계속된다)
// n 은 경기 처음부터의 줄 번호. 서버가 모두 보관하므로 끊기면 받은 다음 번호부터 다시 받는다.
//
// 클라이언트 → 서버
//   hello {v, game, from} / pitch / swing / pitching / sub / flag / ai {seq} / order / control / delegate / beat / bye
namespace kbu::match {

inline constexpr int kWireVersion = 1;
inline constexpr std::size_t kMaxClientLine = 64 * 1024; // 서버가 받는 한 줄의 상한

std::string PlayScriptToJson(const PlayScript& s);
std::string RequestToJson(const DecisionRequest& r);
Result<GameEvent> EventFromJson(std::string_view line); // EventToJson 의 반대
Result<PlayScript> PlayScriptFromJson(std::string_view line);
Result<DecisionRequest> RequestFromJson(std::string_view line);

// 선수·팀·구장·구종 번호가 같은 팩인지 확인하는 값 (번호로 주고받으므로 팩이 다르면 다른 선수가 된다)
std::uint64_t PackFingerprint(const data::LoadedPack& pack);

// 서버 쪽. 한 스레드에서만 부른다. game 은 EnablePlayScripts(true) 로 시작한 경기.
class WireServer
{
public:
    WireServer(InteractiveGame& game, std::string gameId, std::uint64_t packFingerprint);

    void Connected();                                    // 새 클라이언트. hello 를 받을 때까지 아무것도 보내지 않는다
    std::vector<std::string> Receive(std::string_view line); // 받은 줄 처리, 바로 보낼 답
    std::vector<std::string> Poll();                     // 새로 보낼 줄 (hello 이후)

    bool Greeted() const { return greeted; }
    bool ByeReceived() const { return bye; }
    bool Ended() const { return ended; }
    std::size_t Lines() const { return lines.size(); }

private:
    void Pump();

    InteractiveGame& game;
    std::string gameId;
    std::uint64_t fingerprint = 0;
    std::vector<std::string> lines; // 경기 처음부터의 event·script·end 줄
    std::vector<GameEvent> events;  // 해시용
    std::size_t cursor = 0;         // 다음에 보낼 줄
    std::uint32_t requestSent = 0;  // 이 연결에 보낸 마지막 요청 번호
    bool greeted = false;
    bool ended = false;
    bool bye = false;
};

struct WireEnd
{
    bool ok = false;
    int awayRuns = 0;
    int homeRuns = 0;
    int innings = 0;
    bool tie = false;
    std::uint64_t hash = 0;
    std::string message; // 실패 이유
};

// 클라이언트 쪽 (UE 가 쓴다). InteractiveGame 과 같은 이름으로 꺼내 쓰므로 재생 쪽 코드가 같다.
class WireClient
{
public:
    explicit WireClient(std::uint64_t packFingerprint) : fingerprint(packFingerprint) {}

    std::string Hello() const;                // 연결할 때마다 먼저 보낸다 (받은 다음 줄부터 이어 받기)
    Status Receive(std::string_view line);    // 실패하면 연결을 끊고 다시 연결한다

    std::vector<GameEvent> TakeEvents();
    std::vector<PlayScript> TakePlayScripts();
    const std::optional<DecisionRequest>& Pending() const { return pending; }
    const std::optional<WireEnd>& End() const { return end; }
    std::size_t NextLine() const { return next; }
    const std::string& LastServerError() const { return serverError; } // 서버가 거절한 이유
    bool GameChanged() const { return gameChanged; } // 다시 연결했더니 다른 경기였음 (화면을 처음부터)

    // 보낼 줄 만들기. 대기 중 요청에 답하면 Pending 이 비워진다.
    std::string SubmitPitch(std::uint32_t seq, const HumanPitch& p);
    std::string SubmitSwing(std::uint32_t seq, const HumanSwing& s);
    std::string SubmitPitching(std::uint32_t seq, const PitchingOrder& o);
    std::string SubmitSub(std::uint32_t seq, const SubOrder& o);
    std::string SubmitFlag(std::uint32_t seq, bool yes);
    std::string SubmitAi(std::uint32_t seq);
    std::string DelegateAll();
    static std::string QueueOrder(const TacticOrder& o);
    static std::string SetControl(const ControlConfig& c);
    static std::string Beat();
    static std::string Bye();

private:
    void Answered(std::uint32_t seq);

    std::uint64_t fingerprint = 0;
    std::string gameId;
    std::size_t next = 0;
    std::vector<GameEvent> events;
    std::vector<PlayScript> scripts;
    std::optional<DecisionRequest> pending;
    std::optional<WireEnd> end;
    std::string serverError;
    bool gameChanged = false;
};

} // namespace kbu::match
