// 별도 프로세스 모드의 TCP 통신 (20 §3.2 B, 디버그용). 줄 형식은 kbu/match/wire.hpp.
//   kbu serve   [--port 7310] [--away 팀] [--home 팀] [--seed N] [--pitch/--bat/--tactics/--running away|home|both|none]
//               [--pace] [--clutch]
//   kbu connect [--port 7310] [--drop N(N줄마다 일부러 끊고 다시 연결)] [--quiet]   시험용 클라이언트 (AI 추천대로 응답)
// 127.0.0.1 에서만 받는다 (인증이 없으므로 외부에 열지 않는다). 다른 컴퓨터에서 볼 때는 SSH 터널을 쓴다:
//   ssh -L 7310:127.0.0.1:7310 사용자@코어서버
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>

#include "kbu/data/pack.hpp"
#include "kbu/match/event_io.hpp"
#include "kbu/match/wire.hpp"
#include "kbu/rules/ruleset.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace kbu::cli {

TeamId FindTeamId(const data::LoadedPack& pack, const std::string& key, std::size_t fallback); // play_cmd.cpp

namespace {

using namespace kbu::match;
using Clock = std::chrono::steady_clock;

constexpr int kDefaultPort = 7310;
constexpr auto kBeatEvery = std::chrono::seconds(2);
constexpr auto kSilenceLimit = std::chrono::seconds(30); // 이만큼 아무것도 못 받으면 끊긴 것으로 본다

std::string Opt(const std::map<std::string, std::string>& o, const char* k, const char* def)
{
    const auto it = o.find(k);
    return it == o.end() ? def : it->second;
}

// 줄 단위 소켓
class Connection
{
public:
    Connection() = default;
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;
    ~Connection() { Close(); }

    void Attach(SOCKET s)
    {
        Close();
        sock = s;
        in.clear();
        lastHeard = lastSent = Clock::now();
        const BOOL on = TRUE;
        (void)setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&on), sizeof(on));
        const DWORD ms = 5000; // 받지 않는 상대에게 쓰다가 멈추지 않게
        (void)setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
    }
    bool Open() const { return sock != INVALID_SOCKET; }
    SOCKET Handle() const { return sock; }
    void Close()
    {
        if (sock != INVALID_SOCKET) {
            closesocket(sock);
            sock = INVALID_SOCKET;
        }
    }
    void Send(const std::vector<std::string>& lines)
    {
        std::string out;
        for (const auto& l : lines) {
            out += l;
            out += '\n';
        }
        std::size_t done = 0;
        while (Open() && done < out.size()) {
            const int n = send(sock, out.data() + done, static_cast<int>(std::min<std::size_t>(out.size() - done, 1 << 20)), 0);
            if (n <= 0) {
                Close();
                return;
            }
            done += static_cast<std::size_t>(n);
        }
        if (!out.empty()) {
            lastSent = Clock::now();
        }
    }
    void Send(const std::string& line) { Send(std::vector<std::string>{line}); }

    // 최대 waitMs 기다려 온 줄을 모두 돌려준다. maxLine 을 넘는 줄이 오면 끊는다
    std::vector<std::string> Read(int waitMs, std::size_t maxLine)
    {
        std::vector<std::string> lines;
        while (Open()) {
            fd_set set;
            FD_ZERO(&set);
            FD_SET(sock, &set);
            timeval tv{0, waitMs * 1000};
            if (select(0, &set, nullptr, nullptr, &tv) <= 0) {
                break;
            }
            char buf[16384];
            const int n = recv(sock, buf, sizeof(buf), 0);
            if (n <= 0) {
                Close();
                break;
            }
            lastHeard = Clock::now();
            in.append(buf, static_cast<std::size_t>(n));
            std::size_t start = 0;
            for (std::size_t p = in.find('\n'); p != std::string::npos; p = in.find('\n', start)) {
                std::string l = in.substr(start, p - start);
                if (!l.empty() && l.back() == '\r') {
                    l.pop_back();
                }
                lines.push_back(std::move(l));
                start = p + 1;
            }
            in.erase(0, start);
            if (in.size() > maxLine) {
                Close();
                break;
            }
            if (lines.size() >= 256) { // 보내는 쪽이 쉬지 않아도 처리할 차례를 준다
                break;
            }
            waitMs = 0;
        }
        return lines;
    }
    bool NeedsBeat() const { return Clock::now() - lastSent > kBeatEvery; }
    bool Silent() const { return Clock::now() - lastHeard > kSilenceLimit; }

private:
    SOCKET sock = INVALID_SOCKET;
    std::string in;
    Clock::time_point lastHeard{};
    Clock::time_point lastSent{};
};

struct Winsock
{
    bool ok = false;
    Winsock()
    {
        WSADATA d;
        ok = WSAStartup(MAKEWORD(2, 2), &d) == 0;
    }
    ~Winsock()
    {
        if (ok) {
            WSACleanup();
        }
    }
};

bool ParsePort(const std::map<std::string, std::string>& opts, sockaddr_in& addr)
{
    const int port = opts.count("port") != 0 ? std::atoi(Opt(opts, "port", "").c_str()) : kDefaultPort;
    if (port < 1 || port > 65535) {
        std::fprintf(stderr, "포트는 1~65535\n");
        return false;
    }
    addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<u_short>(port));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return true;
}

bool LoadPackFor(const std::map<std::string, std::string>& opts, data::LoadedPack& pack)
{
    auto r = data::LoadPack(Opt(opts, "pack", "data/packs/kbo_2026"));
    if (!r) {
        std::fprintf(stderr, "데이터 팩 오류: %s\n", r.GetError().message.c_str());
        return false;
    }
    pack = std::move(r).Value();
    return true;
}

bool ParseSides(const std::map<std::string, std::string>& opts, const char* key, std::array<bool, 2>& out)
{
    const std::string v = Opt(opts, key, "none");
    if (v != "away" && v != "home" && v != "both" && v != "none") {
        std::fprintf(stderr, "--%s 는 away|home|both|none\n", key);
        return false;
    }
    out[kAway] = v == "away" || v == "both";
    out[kHome] = v == "home" || v == "both";
    return true;
}

} // namespace

int CmdServe(const std::map<std::string, std::string>& opts)
{
    const Winsock winsock;
    sockaddr_in addr;
    ControlConfig ctl;
    if (!winsock.ok || !ParsePort(opts, addr) || !ParseSides(opts, "pitch", ctl.pitching) ||
        !ParseSides(opts, "bat", ctl.batting) || !ParseSides(opts, "tactics", ctl.tactics) ||
        !ParseSides(opts, "running", ctl.running)) {
        return 1;
    }
    ctl.pace = opts.count("pace") != 0;
    ctl.clutchOnly = opts.count("clutch") != 0;

    static data::LoadedPack pack;
    if (!LoadPackFor(opts, pack)) {
        return 2;
    }
    auto rs = rules::ResolveRuleSet(pack, Opt(opts, "ruleset", "KBO_2026"));
    auto mp = LoadModelParams(pack);
    if (!rs || !mp) {
        std::fprintf(stderr, "규정·보정 데이터 오류\n");
        return 2;
    }
    const ModelParams params = mp.Value();
    const StatisticalModel model(pack, params);
    GameSetup setup;
    setup.seed = std::strtoull(Opt(opts, "seed", "1").c_str(), nullptr, 10);
    setup.away.team = FindTeamId(pack, Opt(opts, "away", ""), 0);
    setup.home.team = FindTeamId(pack, Opt(opts, "home", ""), 1);
    if (setup.away.team == setup.home.team) {
        std::fprintf(stderr, "원정·홈 팀이 같습니다\n");
        return 1;
    }

    const SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    const BOOL exclusive = TRUE; // 다른 프로그램이 같은 포트를 가로채지 못하게
    (void)setsockopt(listener, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive),
                     sizeof(exclusive));
    if (listener == INVALID_SOCKET || bind(listener, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0 ||
        listen(listener, 2) != 0) {
        std::fprintf(stderr, "포트 %d 를 열 수 없습니다 (오류 %d)\n", ntohs(addr.sin_port), WSAGetLastError());
        closesocket(listener);
        return 1;
    }

    InteractiveGame game(pack, rs.Value(), model, params);
    game.EnablePlayScripts(true);
    if (auto st = game.Start(setup, ctl); !st) {
        std::fprintf(stderr, "%s\n", st.GetError().message.c_str());
        closesocket(listener);
        return 3;
    }
    // 서버를 다시 켜면 다른 경기로 본다 (같은 시드라도 사람 입력이 다르면 다른 경기)
    const auto started = std::chrono::system_clock::now().time_since_epoch().count();
    WireServer server(game, std::to_string(setup.seed) + "-" + std::to_string(started), PackFingerprint(pack));
    std::printf("%s(원정) vs %s(홈), 시드 %llu\n127.0.0.1:%d 에서 기다리는 중 (Ctrl+C 로 종료)\n",
                pack.GetTeam(setup.away.team).nameKo.c_str(), pack.GetTeam(setup.home.team).nameKo.c_str(),
                static_cast<unsigned long long>(setup.seed), ntohs(addr.sin_port));
    std::fflush(stdout);

    Connection conn;
    bool wasOpen = false;
    while (!server.ByeReceived()) {
        // 새 연결이 오면 이전 연결을 대신한다 (끊긴 줄 모르고 남은 연결 때문에 막히지 않게)
        fd_set set;
        FD_ZERO(&set);
        FD_SET(listener, &set);
        timeval tv{0, conn.Open() ? 0 : 100000};
        if (select(0, &set, nullptr, nullptr, &tv) > 0) {
            const SOCKET s = accept(listener, nullptr, nullptr);
            if (s != INVALID_SOCKET) {
                conn.Attach(s);
                server.Connected();
                wasOpen = true;
                std::printf("연결됨\n");
                std::fflush(stdout);
            }
        }
        if (conn.Open()) {
            for (const auto& line : conn.Read(5, kMaxClientLine)) {
                conn.Send(server.Receive(line));
                if (!server.Greeted()) { // 우리 클라이언트가 아님 (브라우저 등)
                    conn.Close();
                    break;
                }
            }
        }
        const auto lines = server.Poll();
        if (conn.Open()) {
            conn.Send(lines);
            if (conn.NeedsBeat()) {
                conn.Send(WireClient::Beat());
            }
            if (conn.Silent()) {
                conn.Close();
            }
        }
        if (wasOpen && !conn.Open()) {
            wasOpen = false;
            std::printf("연결 끊김 (%zu줄까지 보관, 다시 연결하면 이어짐)\n", server.Lines());
            std::fflush(stdout);
        }
    }
    closesocket(listener);
    std::printf("클라이언트가 끝냄\n");
    return 0;
}

int CmdConnect(const std::map<std::string, std::string>& opts)
{
    const Winsock winsock;
    sockaddr_in addr;
    if (!winsock.ok || !ParsePort(opts, addr)) {
        return 1;
    }
    static data::LoadedPack pack;
    if (!LoadPackFor(opts, pack)) {
        return 2;
    }
    const long long dropEvery = std::atoll(Opt(opts, "drop", "0").c_str());
    WireClient client(PackFingerprint(pack));
    Connection conn;
    std::vector<GameEvent> events;
    std::size_t scripts = 0;
    long long received = 0;
    int connects = 0;
    int answers = 0;
    int failures = 0;
    while (!client.End()) {
        if (!conn.Open()) {
            const SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            if (s == INVALID_SOCKET || connect(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
                closesocket(s);
                if (++failures >= 10) {
                    std::fprintf(stderr, "127.0.0.1:%d 에 연결할 수 없습니다\n", ntohs(addr.sin_port));
                    return 3;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(300));
                continue;
            }
            conn.Attach(s);
            ++connects;
            conn.Send(client.Hello());
        }
        for (const auto& line : conn.Read(50, 16 * 1024 * 1024)) {
            if (const auto st = client.Receive(line); !st) {
                std::fprintf(stderr, "%s\n", st.GetError().message.c_str());
                return 3;
            }
            failures = 0;
            if (client.GameChanged()) {
                std::fprintf(stderr, "서버가 다른 경기로 바뀌었습니다\n");
                return 3;
            }
            if (dropEvery > 0 && ++received % dropEvery == 0) {
                conn.Close();
                break;
            }
        }
        auto newEvents = client.TakeEvents();
        events.insert(events.end(), newEvents.begin(), newEvents.end());
        scripts += client.TakePlayScripts().size();
        if (conn.Open() && client.Pending()) {
            conn.Send(client.SubmitAi(client.Pending()->seq));
            ++answers;
        }
        if (conn.Open() && conn.NeedsBeat()) {
            conn.Send(WireClient::Beat());
        }
        if (conn.Open() && conn.Silent()) {
            conn.Close();
        }
    }
    if (conn.Open()) {
        conn.Send(WireClient::Bye());
    }
    if (opts.count("quiet") == 0) {
        const std::string text = RenderTextLog(pack, events);
        std::fwrite(text.data(), 1, text.size(), stdout);
    }
    const WireEnd& end = *client.End();
    const std::uint64_t hash = EventHash(events);
    std::printf("\n원정 %d : %d 홈 (%d회), 이벤트 %zu개, 연출 자료 %zu개, 응답 %d회, 연결 %d번\n해시 %016llx (서버와 %s)\n",
                end.awayRuns, end.homeRuns, end.innings, events.size(), scripts, answers, connects,
                static_cast<unsigned long long>(hash), hash == end.hash ? "같음" : "다름");
    if (!end.ok) {
        std::fprintf(stderr, "경기 오류: %s\n", end.message.c_str());
    }
    return end.ok && hash == end.hash ? 0 : 3;
}

} // namespace kbu::cli
