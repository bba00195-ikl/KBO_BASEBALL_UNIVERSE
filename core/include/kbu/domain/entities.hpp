#pragma once

#include "kbu/base/ids.hpp"
#include "kbu/domain/attributes.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

// 4단계 도메인 모델 (07 §3 의 부분집합, 12 §4.5).
namespace kbu::domain {

enum class Hand : std::uint8_t
{
    Right,
    Left,
};

enum class BatSide : std::uint8_t
{
    Right,
    Left,
    Switch,
};

enum class RegisteredRole : std::uint8_t
{
    Pitcher,
    Fielder,
    TwoWay,
};

// 구종 정의 (02 §2.3). 무브먼트는 우투수 기준, 포수 시점 +x = 1루 방향 (cm).
struct PitchTypeDef
{
    std::string key; // "FF", "SL" ...
    std::string nameKo;
    double veloRatio = 1.0;  // 직구 대비 구속 비율
    double breakXCm = 0.0;   // 수평 무브먼트
    double breakZCm = 0.0;   // 수직 무브먼트 (중력만 받은 궤적 대비)
    double staminaCost = 1.0; // 체력 소모 계수
    bool isFastball = false;
};

struct PitchSkill
{
    std::uint16_t typeIndex = 0; // LoadedPack::pitchTypes 인덱스
    int proficiency = kAttrAverage;
};

// 국내/외국인 구분 (07 §3.1 domestic_status, 05 §2.5)
enum class Origin : std::uint8_t
{
    Domestic,
    Foreign,    // 일반 외국인
    AsiaQuota,  // 아시아쿼터
};

// 입단 경로 (07 §3.1 entry_path) — FA 연수(고졸 8 / 대졸 7)와 신인상 자격 계산에 쓴다
enum class EntryPath : std::uint8_t
{
    HighSchool,
    College,
    Overseas,    // 해외 프로·학교 출신
    Independent, // 독립리그·트라이아웃
    Foreign,     // 외국인 계약
};

struct Tendencies
{
    double tempo = 0.5; // 투구 템포 (0 빠름 ~ 1 느림), 피치클락 시간 생성용
};

// 외국인 시장 후보의 직전 소속과 기록 요약 (docs/30). 화면에 보여 주는 용도로만 쓴다.
struct MarketInfo
{
    std::string league;  // "트리플A", "NPB 1군", "NPB 2군", "호주리그"
    std::string team;    // 2026 소속 팀
    std::string country; // 국적 (한글)
    std::string line;    // 2026 기록 요약
    bool Empty() const { return league.empty(); }
};

struct Player
{
    PlayerId id;
    std::string sourceId;
    std::string nameKo;
    int birthYear = 2000;
    int birthMonth = 1;
    int birthDay = 1;
    Hand throws = Hand::Right;
    BatSide bats = BatSide::Right;
    int heightCm = 180;
    int weightKg = 80;
    RegisteredRole role = RegisteredRole::Fielder;
    Position primaryPosition = Position::DesignatedHitter;
    std::array<std::uint8_t, kPositionCount> positionSkill{}; // 0 = 소화 불가
    std::array<std::uint8_t, kBatAttrCount> bat{};
    std::array<std::uint8_t, kPitAttrCount> pit{};
    std::array<std::uint8_t, kHiddenAttrCount> hidden{};
    double fastballKmh = 0.0; // 평균 직구 구속. 투수가 아니면 0
    Origin origin = Origin::Domestic;
    EntryPath entryPath = EntryPath::HighSchool;
    int entryYear = 0; // 프로 입단 연도 (0 = 미상)
    std::vector<PitchSkill> arsenal;
    Tendencies tendencies;
    MarketInfo market; // 외국인 시장 후보만 채운다

    int Bat(BatAttr a) const { return bat[static_cast<std::size_t>(a)]; }
    int Pit(PitAttr a) const { return pit[static_cast<std::size_t>(a)]; }
    int Hidden(HiddenAttr a) const { return hidden[static_cast<std::size_t>(a)]; }
    int PositionSkill(Position p) const { return positionSkill[PositionIndex(p)]; }
    bool CanPitch() const { return role != RegisteredRole::Fielder && !arsenal.empty(); }
};

struct ManagerProfile
{
    double aggression = 0.5;     // 작전(도루·히트앤드런) 성향
    double buntTendency = 0.5;   // 번트 선호
    double quickHook = 0.5;      // 선발 조기 교체 성향
    int starterPitchLimit = 100; // 선발 기본 투구 수 한도
};

// 팀 종류 (04 §2, 05 §7). 퓨처스 팀은 모구단(parent)의 선수가 뛰는 별도 팀이다.
enum class TeamLevel : std::uint8_t
{
    First,       // 1군 구단 (선수 보유 주체)
    Futures,     // 퓨처스 팀 (parent = 모구단)
    Military,    // 군 팀 (상무 역할, 선수 보유는 원소속 구단)
    Independent, // 독립 구단 (자체 선수, 퓨처스리그만)
};

struct Team
{
    TeamId id;
    std::string sourceId;
    std::string nameKo;
    std::string shortName;
    StadiumId homeStadium;
    std::vector<PlayerId> roster; // 오늘 경기에 나설 수 있는 등록 선수 (유니버스가 매일 갱신)
    ManagerProfile manager;
    TeamLevel level = TeamLevel::First;
    TeamId parent; // 퓨처스 팀의 모구단
};

enum class Surface : std::uint8_t
{
    Grass,
    Turf,
};

enum class Roof : std::uint8_t
{
    Open,
    Dome,
};

// 펜스 한 점. 각도는 홈→중견수 방향 0도, +는 우익수 쪽(1루 방향), 범위 -45~+45 (04 §5).
struct FencePoint
{
    double angleDeg = 0.0;
    double distanceCm = 0.0;
    double heightCm = 0.0;
};

struct Stadium
{
    StadiumId id;
    std::string sourceId;
    std::string nameKo;
    std::vector<FencePoint> fence; // 각도 오름차순
    double foulTerritory = 1.0;    // 1.0 = 평균
    Surface surface = Surface::Grass;
    Roof roof = Roof::Open;
    int capacity = 20000;
    std::array<double, 12> monthlyTempC{};    // 월별 평균 기온
    std::array<double, 12> monthlyRainProb{}; // 월별 경기일 강수 확률
};

} // namespace kbu::domain
