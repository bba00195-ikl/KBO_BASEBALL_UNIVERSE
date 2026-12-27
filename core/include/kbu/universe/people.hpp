#pragma once

#include "kbu/base/ids.hpp"
#include "kbu/calendar/date.hpp"
#include "kbu/data/pack.hpp"
#include "kbu/domain/attributes.hpp"
#include "kbu/universe/economy.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

// 선수 생애·로스터 상태 (15 §5.1, §9, §10). pack.players 와 같은 인덱스로 둔다.
// pack.players[i] 의 능력치는 "오늘 경기용 실효값" (기본값 + 컨디션 - 감각 저하)이고,
// 성장·노화는 Person 의 기본값(baseBat/basePit)에 적용한다.
namespace kbu::universe {

enum class PlayerStatus : std::uint8_t
{
    Active,    // 구단 소속 (1군·퓨처스·육성)
    Military,  // 군 복무 중 (상무 또는 일반)
    FreeAgent, // 무소속 (방출·미계약)
    Retired,
    Drafted,   // 지명·계약 후 입단 전 (다음 해 1월 1일 입단)
    Overseas,  // 해외 리그 진출 (Q16)
};
std::string_view PlayerStatusKo(PlayerStatus s);

struct Injury
{
    int def = -1;          // LoadedPack::injuries 인덱스 (-1 = 부상 없음)
    calendar::Date start;
    calendar::Date until;  // 이 날짜부터 출전 가능
    bool inGame = false;   // 경기 중 부상
    bool Active(calendar::Date d) const { return def >= 0 && d < until; }
};

// 부상자 명단 (05 §2.4)
struct IlStint
{
    bool active = false;
    calendar::Date start;
    int days = 0;               // 10 / 15 / 30
    calendar::Date earliestReturn;
    int extensions = 0;
};

// 2차 드래프트 지명 선수의 1군 등록 의무 (05 §4.2)
struct DraftDuty
{
    int requiredDays = 0;
    int deadlineYear = 0;   // 이 시즌까지
    int registeredDays = 0; // 지명 이후 1군 등록 일수
    TeamId team;
    bool settled = false;
};

// 시즌 요약 (통산 기록·영구결번·명예의 전당 판단용, player_history)
struct SeasonSummary
{
    int year = 0;
    TeamId team;
    std::uint8_t level = 0; // 0 = 1군, 1 = 퓨처스
    int g = 0;
    int pa = 0;
    int h = 0;
    int hr = 0;
    int rbi = 0;
    int sb = 0;
    int outs = 0; // 투구 아웃
    int w = 0;
    int sv = 0;
    int hld = 0;
    int er = 0;
    int so = 0;
    double war = 0.0;
};

// 시즌이 끝났을 때의 오버롤 (선수 화면의 연도별 표). 기록이 없는 해도 남긴다
struct SeasonOvr
{
    int year = 0;
    int ovr = 0;
};

struct Person
{
    PlayerStatus status = PlayerStatus::Active;
    TeamId org;                // 보유 구단 (FreeAgent·Retired 는 무효, 독립 구단 선수는 그 구단)
    bool developmental = false;
    bool registered = false;   // 1군 엔트리 등록
    calendar::Date registeredSince;
    calendar::Date lastDeregistered; // 재등록 제한 기준 (무효 날짜 = 제한 없음)
    IlStint il;
    int ilCreditThisSeason = 0;
    Injury injury;
    int injuryCount = 0;       // 통산 부상 횟수 (노화 가속)
    calendar::Date lastInjuryEnd;
    int lastInjuryDef = -1;

    data::MilitaryStatus military = data::MilitaryStatus::Pending;
    calendar::Date enlist;
    calendar::Date discharge;
    bool sangmuApplied = false;
    bool sangmuAccepted = false;

    int serviceDays = 0;       // 누적 1군 등록일수 (IL 인정분 포함)
    int serviceThisSeason = 0;
    int uniform = 0; // 0 = 미배정, 표시는 domain::UniformText

    std::array<std::uint8_t, domain::kBatAttrCount> baseBat{};
    std::array<std::uint8_t, domain::kPitAttrCount> basePit{};
    std::array<std::uint8_t, domain::kBatAttrCount> potBat{};
    std::array<std::uint8_t, domain::kPitAttrCount> potPit{};
    double baseVelo = 0.0;
    double potVelo = 0.0;

    int condition = 0;   // -10 ~ +10
    int morale = 60;     // 0 ~ 100
    int fatigue = 0;     // 투수 피로 (투구 수 환산, 매일 회복)
    calendar::Date lastPitched;  // 마지막 등판일
    int pitchDayStreak = 0;      // 연속 등판 일수
    int streakStarts = 0; // 야수 연속 선발 출전
    calendar::Date lastStart;    // 마지막 선발 출전일
    int rust = 0;        // 일반 복무 후 감각 저하 (능력치 감소량, 점차 회복)
    calendar::Date specialEntry; // 더블헤더 특별 엔트리로 등록된 날 (다음 날 제한 없이 말소)

    int draftYear = 0;
    int draftRound = 0;
    int draftPick = 0;
    TeamId draftTeam;
    int retiredYear = 0;
    bool hallOfFame = false;
    DraftDuty duty;
    int unsignedYears = 0; // 무소속 연수

    PlayerEconomy econ;    // 계약·FA·해외 진출 (5단계 M3)

    std::vector<SeasonSummary> history;
    std::vector<SeasonOvr> ovrHistory;
};

// 거래 (15 §3 S6, 07 §3.8). 모든 로스터 상태 변경은 거래로 남는다.
enum class TxnType : std::uint8_t
{
    Register,          // 1군 등록
    Deregister,        // 1군 말소
    IlPlace,           // 부상자 명단 등재
    IlActivate,        // 부상자 명단 해제 (1군 복귀)
    IlExtend,          // 연장
    DevelopmentalConvert, // 육성 → 정식
    Draft,             // 신인 지명
    SignDevelopmental, // 육성선수 계약
    Join,              // 입단 (신인·육성 계약의 소속 시작)
    Release,           // 방출 (보류선수 명단 제외)
    Sign,              // 무소속 선수 계약
    SecondDraft,       // 2차 드래프트 이적
    SangmuApply,
    SangmuAccept,
    Enlist,            // 입대
    Discharge,         // 전역
    Retire,
    RetireNumber,      // 영구결번
    HallOfFame,
    PositionChange,
    RoleChange,        // 투타 전향
    StaffHire,
    StaffFire,
    DutyUnmet,         // 2차 드래프트 등록 의무 미이행
    // ---- 5단계 M3 (경제와 거래) ----
    SalaryContract,    // 연봉 계약 (value = 연봉 만 원)
    Arbitration,       // 연봉 중재 결정 (value = 결정 연봉)
    FaFile,            // FA 신청 (team = 원소속)
    FaSign,            // FA 계약 (team = 계약 구단, team2 = 원소속, value = 총액 만 원)
    FaCompensation,    // FA 보상 선수 이적 (team = 받는 원소속 구단, team2 = 내주는 구단)
    Trade,             // 트레이드 이적 (team = 받는 구단, team2 = 내주는 구단, value = 트레이드 번호)
    ContractExtend,    // 다년 계약 (비FA 다년, value = 총액)
    Posting,           // 해외 진출 (team2 = 원소속, value = 리그 1 MLB / 2 NPB)
    OverseasReturn,    // 해외 복귀 (team = 계약 구단)
    // ---- 5단계 M4 ----
    LeagueChange,      // 리그 소속 변경 (승강제·사용자 리그, team = 구단, value = 새 리그, note = 사유)
    EditorChange,      // 에디터 변경 (note = 대상·필드·변경 전 → 후)
    UserCommand,       // 사용자 구단 명령 기록 (위임 설정·지명 목록·연봉 제시 등)
    Count,
};
std::string_view TxnTypeName(TxnType t); // 저장·표시용 키 ("REGISTER" ...)
std::string_view TxnTypeKo(TxnType t);

struct Transaction
{
    std::uint32_t id = 0;
    calendar::Date date;
    TxnType type = TxnType::Register;
    PlayerId player;
    TeamId team;
    TeamId team2;      // 이적 상대 구단 등
    int value = 0;     // 유형별 값 (IL 일수, 지명 순번, 양도금(만원) 등)
    std::string note;
};

// 스태프 (15 §10.5)
enum class StaffRole : std::uint8_t
{
    Manager,
    PitchingCoach,
    HittingCoach,
    FieldingCoach,
    BatteryCoach,
    Trainer,
    Scout,
    FuturesManager,
    FuturesCoach,
    Count,
};
std::string_view StaffRoleKo(StaffRole r);

struct Staff
{
    std::uint32_t id = 0;
    std::string name;
    int birthYear = 1970;
    StaffRole role = StaffRole::Manager;
    TeamId team;          // 무효 = 무소속 (영입 후보)
    int teaching = 50;    // 지도력 (성장 보정)
    int tactics = 50;     // 전술 (감독 성향)
    int medical = 50;     // 의무 (트레이너)
    int evaluation = 50;  // 평가 (스카우트)
    double aggression = 0.5; // 감독 성향
    double buntTendency = 0.5;
    double quickHook = 0.5;
    int contractUntil = 0; // 이 연도 시즌까지
    PlayerId formerPlayer;
    int hiredYear = 0;
    bool retired = false;
};

struct InjuryRecord
{
    PlayerId player;
    TeamId team;
    int def = -1;
    calendar::Date start;
    calendar::Date until;
    bool inGame = false;
    std::string defId; // 불러오기 직후에만 (def 로 해석)
};

} // namespace kbu::universe
