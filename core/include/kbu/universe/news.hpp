#pragma once

#include "kbu/universe/universe.hpp"

#include <array>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

// 통산 기록 순위와 구단 새 소식 (docs/20 7-9). 유니버스 상태를 읽어 글로 옮길 뿐, 경기 결과와 저장에는 영향이 없다.
namespace kbu::universe {

struct CareerLine
{
    stats::BattingStats bat;
    stats::PitchingStats pit;
};

// 구단 운영을 시작하기 전의 실제 기록 (data/records/kbo_history.json). 데이터 팩 밖에 있다.
struct RealHistory
{
    struct Other // 팩에 없는 선수 (은퇴 등)
    {
        std::string name;
        std::string team;
        CareerLine line;
    };
    struct Mark // 한 시즌 최고 기록
    {
        std::string name;
        std::string team;
        int value = 0;
        int year = 0;
    };
    std::map<std::uint32_t, CareerLine> players; // PlayerId
    std::vector<Other> others;
    std::map<std::string, std::vector<Mark>> season; // 부문 키 → 많은 순
};
Result<RealHistory> LoadRealHistory(const std::filesystem::path& file, const data::LoadedPack& pack);

// 1982년부터 구단 운영 전까지 해마다의 1군 전체 기록 (data/records/kbo_years.json)
struct RealSeasons
{
    struct Person
    {
        std::string name;
        PlayerId player; // 팩에 없으면 무효
    };
    struct Line
    {
        int year = 0;
        std::uint32_t person = 0;
        std::uint32_t team = 0;
        CareerLine line;
        bool runs = false; // 득점·희생플라이가 있는 해 (2002년부터)
    };
    std::vector<std::string> teams; // 그때 이름
    std::vector<Person> people;
    std::map<int, std::vector<Line>> batters;  // 연도 → 타석 많은 순
    std::map<int, std::vector<Line>> pitchers; // 연도 → 상대한 타자 많은 순

    std::vector<Line> Of(std::uint32_t person, bool pitching) const; // 연도 순
    std::vector<Line> Of(PlayerId player, bool pitching) const;
};
Result<RealSeasons> LoadRealSeasons(const std::filesystem::path& file, const data::LoadedPack& pack);

// 순위를 매기는 부문
enum class RecordStat : std::uint8_t
{
    Hits,
    HomeRuns,
    Rbi,
    Runs,
    Steals,
    BatterGames,
    Wins,
    Saves,
    Holds,
    Strikeouts,
    Outs, // 이닝 (아웃 수)
    PitcherGames,
    Count,
};
constexpr std::size_t kRecordStats = static_cast<std::size_t>(RecordStat::Count);
std::string_view RecordStatKo(RecordStat s);
int RecordValue(const CareerLine& line, RecordStat s);
std::string RecordText(RecordStat s, int value); // "2500안타", "1000이닝"

enum class NewsKind : std::uint8_t
{
    Record, // 경기와 기록
    Team,   // 순위, 연승·연패, 포스트시즌
    Deal,   // 트레이드, 계약, 드래프트, 은퇴
    Health, // 부상, 군 복무
    Award,  // 시상, 올스타전, 국제대회
};

struct NewsItem
{
    calendar::Date date;
    NewsKind kind = NewsKind::Record;
    int weight = 1; // 1 = 그 구단 소식, 2 = 리그 전체에 알릴 소식, 3 = 큰 소식
    std::vector<TeamId> teams;
    PlayerId player;
    GameId game;
    std::string title;
    std::string body;
    bool achievement = false; // 기록 달성 (알림)
};

struct RecordRank
{
    int rank = 0; // 공동 순위
    PlayerId player; // 팩에 없는 선수는 무효
    std::string name;
    std::string team; // 팩에 없는 선수의 주요 소속
    int value = 0;
    int year = 0; // 한 시즌 기록일 때
};

struct RecordChase
{
    PlayerId player;
    RecordStat stat = RecordStat::Hits;
    int value = 0;
    int goal = 0;
    std::string note; // 순위를 넘는 경우 "통산 3위 이대호"
};

struct Achievement
{
    int year = 0;
    calendar::Date date; // 올해 달성이면 그날
    PlayerId player;
    TeamId team;
    RecordStat stat = RecordStat::Hits;
    int value = 0;
};

class NewsDesk
{
public:
    explicit NewsDesk(std::shared_ptr<const RealHistory> real);

    // 지난번 뒤로 새로 생긴 경기·거래·부상·시상을 반영한다. 하루씩 불러도, 시즌을 한꺼번에 불러도 결과가 같다.
    void Update(const Universe& u);
    // 지난해 거래 (저장소에만 있다): 시즌 준비 기간에 지난겨울 소식을 보여 줄 때
    void AddPastDeals(const Universe& u, const std::vector<Transaction>& txns);
    // 아직 유니버스에 들어가지 않은 경기(방금 화면에서 끝난 경기)의 소식만 미리 만든다
    std::vector<NewsItem> Preview(const Universe& u, const GameRecord& g, const std::vector<match::GameEvent>& events) const;

    const std::vector<NewsItem>& Items() const { return items; } // 날짜 순
    const std::vector<NewsItem>& Fresh() const { return fresh; } // 마지막 Update 에서 새로 생긴 것
    CareerLine Career(PlayerId id) const;                         // 실제 기록 + 게임 안 1군 정규시즌
    std::vector<RecordRank> CareerTop(const Universe& u, RecordStat s, std::size_t n) const;
    std::vector<RecordRank> SeasonTop(const Universe& u, RecordStat s, std::size_t n) const;
    std::vector<RecordChase> Chases(const Universe& u, TeamId team) const;
    const std::vector<Achievement>& Achievements() const { return achieved; } // 오래된 순

private:
    struct Form // 선수의 올해
    {
        CareerLine season;
        int hitStreak = 0;
    };
    struct TeamForm
    {
        int streak = 0; // + 연승, - 연패
    };

    void StartYear(const Universe& u);
    void AddGame(const Universe& u, const GameRecord& g, const std::vector<match::GameEvent>& events);
    void AddDeals(const Universe& u, const std::vector<Transaction>& txns, std::size_t from);
    void AddInjuries(const Universe& u);
    void AddAwards(const Universe& u);
    void AddSeason(const Universe& u);
    void CheckCareer(const Universe& u, const GameRecord& g, PlayerId id, TeamId team, const CareerLine& before, const CareerLine& after);
    void CheckSeason(const Universe& u, const GameRecord& g, PlayerId id, TeamId team, const CareerLine& before, const CareerLine& after);
    NewsItem& Post(calendar::Date date, NewsKind kind, int weight, std::vector<TeamId> teams, std::string title);
    bool Known(PlayerId id) const; // 시즌 전까지 1군에서 꽤 뛴 선수
    void Sort();

    std::shared_ptr<const RealHistory> real;
    int year = 0;
    std::size_t games = 0;
    std::uint32_t nextTxn = 0;
    std::size_t injuries = 0;
    std::size_t awards = 0;
    std::size_t cups = 0;
    std::set<std::string> told; // 한 번만 알리는 일
    std::map<std::uint32_t, CareerLine> base; // 올해 전까지 (실제 + 보관 시즌)
    std::map<std::uint32_t, Form> forms;
    std::map<std::uint32_t, TeamForm> teams;
    std::array<int, kRecordStats> tenth{};   // 올해 시작 때 통산 10위 값
    std::array<int, kRecordStats> best{};    // 올해 전까지 한 시즌 최고 값
    calendar::Date lastRegular;
    calendar::Date lastGame;
    std::map<std::string, std::pair<calendar::Date, GameId>> lastOfRound;
    std::vector<NewsItem> items;
    std::vector<NewsItem> fresh;
    std::vector<Achievement> achieved;
};

} // namespace kbu::universe
