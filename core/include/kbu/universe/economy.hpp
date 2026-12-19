#pragma once

#include "kbu/base/ids.hpp"
#include "kbu/base/result.hpp"
#include "kbu/calendar/date.hpp"
#include "kbu/data/pack.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

// 경제와 거래 (15 §11, 5단계 M3): 계약·연봉·중재, FA·보상, 샐러리캡, 트레이드·지명권, 스카우팅,
// 외국인 시장, 해외 진출, 재정. 금액 단위는 모두 만 원 (int64), 외국인 상한은 만 달러.
namespace kbu::universe {

using Money = std::int64_t; // 만 원

// ---- 계약 (03 §7.1) ----
enum class ContractType : std::uint8_t
{
    None,          // 계약 없음 (무소속·은퇴)
    Rookie,        // 신인 (입단 첫 해)
    Reserve,       // 단년 연봉 (보류권)
    MultiYear,     // 비FA 다년 (FA 행사 불가)
    FreeAgent,     // FA 계약
    Foreign,       // 외국인
    Developmental, // 육성
};
std::string_view ContractTypeKo(ContractType t);

struct Contract
{
    ContractType type = ContractType::None;
    int startYear = 0;
    int endYear = 0;               // 이 연도 시즌까지
    std::vector<Money> salary;     // 연도별 연봉 (startYear 부터)
    Money bonusTotal = 0;          // 계약금 (서명 시 지급, 샐러리캡은 연평균)
    Money optionMax = 0;           // 연간 옵션 최대 (조건 충족 시 지급)
    double optionWar = 0.0;        // 옵션 조건: 그 시즌 WAR 이상
    int signedYear = 0;            // 계약 연도 (FA 연봉 기준)
    TeamId team;                   // 계약 구단
    int usdSalary = 0;             // 외국인: 연봉 (만 달러, 계약금·옵션 포함 총액)

    bool Active(int year) const { return type != ContractType::None && year >= startYear && year <= endYear; }
    Money SalaryFor(int year) const
    {
        if (!Active(year) || salary.empty()) {
            return 0;
        }
        const auto i = static_cast<std::size_t>(year - startYear);
        return i < salary.size() ? salary[i] : salary.back();
    }
    int Years() const { return endYear - startYear + 1; }
    Money Total() const
    {
        Money t = bonusTotal;
        for (Money s : salary) {
            t += s;
        }
        return t;
    }
};

// FA 등급 (05 §3)
enum class FaGrade : std::uint8_t
{
    None,
    A,
    B,
    C,
};
std::string_view FaGradeKo(FaGrade g);

// 선수 경제 상태 (Person 에 붙는다)
struct PlayerEconomy
{
    Contract contract;
    std::array<Money, 3> salaryHistory{}; // 최근 3시즌 연봉 (0 = 가장 최근)
    int faCount = 0;            // FA 권리 행사 횟수
    int serviceAtLastFa = 0;    // 마지막 FA 당시 등록일수
    bool faFiled = false;       // 이번 겨울 FA 신청 (시장에 나옴)
    TeamId faFrom;              // FA 원소속 구단
    FaGrade faGrade = FaGrade::None;
    int faDays = 0;             // 시장에 나온 뒤 지난 날
    int holdoutDays = 0;        // 연봉 협상 미타결 일수
    Money demand = 0;           // 연봉 협상: 선수 요구액
    Money offer = 0;            // 구단 제시액
    bool arbitration = false;   // 연봉 중재 신청
    int overseasYear = 0;       // 해외 진출 연도 (0 = 없음)
    int overseasReturn = 0;     // 복귀 예정 연도
    std::uint8_t overseasLeague = 0; // 0 = 없음, 1 = MLB, 2 = NPB
    TeamId overseasRights;      // 복귀 시 보류권 구단 (포스팅)
    int foreignYears = 0;       // 외국인: 이 리그 연차 (재계약 상한 가산)
};

// 단장 성향 (04 §4)
enum class GmStyle : std::uint8_t
{
    Balanced,
    WinNow,
    Rebuild,
};
std::string_view GmStyleKo(GmStyle s);

// 재정 항목 (04 §3)
enum class LedgerCat : std::uint8_t
{
    ParentSupport,
    Tickets,
    Broadcast,
    Sponsor,
    Merchandise,
    Postseason,
    PostingIn,     // 포스팅 이적료 수입
    CompensationIn, // FA 보상금 수입
    TradeCashIn,
    Payroll,       // 연봉 (지출은 음수)
    SigningBonus,
    Options,
    Staff,
    Stadium,
    Facility,
    Scouting,
    ForeignFees,
    BalanceTax,    // 샐러리캡 초과 제재금·하한 미달 납부
    CompensationOut,
    TradeCashOut,
    Count,
};
std::string_view LedgerCatKo(LedgerCat c);
std::string MoneyKo(Money m); // "12억 3,400만" 형식
constexpr std::size_t kLedgerCatCount = static_cast<std::size_t>(LedgerCat::Count);

struct SeasonLedger
{
    int year = 0;
    Money opening = 0;                       // 시즌(1/1) 시작 잔액
    std::array<Money, kLedgerCatCount> sum{}; // 항목별 합계 (수입 +, 지출 -)
    std::int64_t attendance = 0;             // 홈 관중 합계
    int homeGames = 0;
    Money capPayroll = 0;                    // 샐러리캡 산정액 (시즌 종료 시)
    Money capUpper = 0;
    Money capLower = 0;
    Money Net() const
    {
        Money n = 0;
        for (Money v : sum) {
            n += v;
        }
        return n;
    }
};

struct TeamFinance
{
    Money balance = 0;
    Money budget = 0;          // 이번 시즌 연봉 예산 (AI 가 지키는 한도)
    double popularity = 50.0;  // 인기도 0~100
    Money parentSupport = 0;   // 모기업 연간 지원금
    GmStyle style = GmStyle::Balanced;
    int capOverStreak = 0;     // 샐러리캡 연속 초과 횟수
    int draftPenalty = 0;      // 다음 드래프트 1라운드 순번 하락
    int faSignedThisWinter = 0; // 이번 겨울 타 구단 FA 영입 수
    int foreignChanges = 0;    // 이번 시즌 외국인 교체 횟수
    int asiaChanges = 0;       // 이번 시즌 아시아쿼터 교체 횟수 (연 1회, 10 §아시아쿼터·docs/30 §7.1)
    SeasonLedger current;
    std::vector<SeasonLedger> history; // 지난 시즌
};

// 지명권 양도 (05 §4, 트레이드)
struct PickTrade
{
    int year = 0;
    int round = 0;
    TeamId original; // 원래 지명권 구단
    TeamId owner;    // 현재 보유 구단
};

// ---- 계수 (economy_params.json, 모두 필수. "team.<sourceId>.<key>" 형식 구단별 값은 선택) ----
struct EconomyParams
{
    // 연봉 모델
    double salaryWarValue = 0;      // WAR 1 의 시장 가치 (만 원)
    double salaryBaseRaise = 0;     // 고과 없는 기본 인상률
    double salaryRaiseCap = 0;      // 한 해 인상률 상한 (배)
    double salaryCutCap = 0;        // 한 해 삭감률 상한
    double salaryServiceCoef = 0;   // 연차 가산 (시즌당 비율)
    double salaryDemandSpread = 0;  // 선수 요구액 = 공정가 × (1 + spread·사기 보정)
    double salaryOfferSpread = 0;   // 구단 제시액 = 공정가 × (1 - spread)
    double salaryHoldoutDays = 0;   // 미타결 시 하루 수렴 비율 기준 일수
    double arbitrationChance = 0;   // 자격 선수 중 미타결이면 중재 신청 확률
    double initialValueCoef = 0;    // 초기 연봉: 가치 기반 계수
    double initialValueMid = 0;     // 초기 연봉: 가치 기준점
    double initialValueExp = 0;     // 초기 연봉: 지수
    double rookieBonusRound1 = 0;   // 1라운드 계약금 (만 원)
    double rookieBonusDecay = 0;    // 라운드당 계약금 감소율
    double multiYearChance = 0;     // 초기 베테랑 다년 계약 비율
    // FA
    double faDeclareMargin = 0;     // 시장 가치 / 잔류 연봉 이 비율 이상이면 신청
    double faMarketWarValue = 0;    // FA 시장 WAR 1 가치 (연간, 만 원)
    double faAgeDecline = 0;        // 나이 30 이후 연당 가치 하락
    double faBonusShare = 0;        // 총액 중 계약금 비율
    double faMaxYears = 0;
    double faOfferChance = 0;       // 하루 구단별 제안 확률
    double faAcceptDays = 0;        // 평균 결정 일수
    double faHomeDiscount = 0;      // 원소속 구단 선호 (가치 보정)
    double faCompPlayerOvr = 0;     // AI 원소속 구단은 보호 외 최고 선수 OVR 이 이 값 이상이면 보상 선수를 택한다
    double faMarketEndMmdd = 0;     // 시장 종료 (다음 해, 이후 미계약은 무소속)
    // 트레이드
    double tradeDailyChance = 0;    // 하루 리그 전체 트레이드 시도 확률
    double tradeOffseasonChance = 0;
    double tradeMargin = 0;         // 상대 구단 수락 가치 여유
    double tradeMaxPlayers = 0;     // 한쪽 최대 선수 수
    double tradeManyDiscount = 0;   // 다수 대 1 가치 체감
    double tradeCashMax = 0;        // 현금 트레이드 상한 (만 원)
    double tradePickValue1 = 0;     // 1라운드 지명권 가치 (선수 가치 단위)
    double tradePickDecay = 0;
    // 스카우팅 (Q13)
    double scoutBaseSd = 0;         // 추정 오차 표준편차 (가치 단위)
    double scoutEvalCoef = 0;       // 스카우트 평가 능력 보정
    double scoutObservePa = 0;      // 관찰량 환산 (타석)
    double scoutInvestCoef = 0;     // 스카우팅 투자 보정
    // 외국인
    double foreignPoolSize = 0;
    double foreignQualityMean = 0;  // 1군 평균(50) 대비
    double foreignQualitySd = 0;
    double foreignResignValue = 0;  // 이 가치 이상이면 재계약
    double foreignUsdPerValue = 0;  // 가치 1 당 연봉 (만 달러)
    double foreignReplaceMmdd = 0;  // 시즌 중 부진 교체 판단일
    double foreignReplaceGap = 0;   // 부진 판단: 후보 대비 가치 차이
    double usdKrw = 0;              // 환율 (원/달러)
    // 해외 진출 (Q16)
    double overseasMinValue = 0;    // 해외 구단 관심 가치 하한
    double overseasChance = 0;      // 자격자 연간 진출 확률
    double overseasYearsMin = 0, overseasYearsMax = 0;
    double postingFeeCoef = 0;      // 포스팅 이적료 (가치 기반, 만 원)
    // 재정
    double ticketPrice = 0;         // 평균 객단가 (만 원)
    double attendanceBase = 0;      // 기본 점유율
    double attendanceWinCoef = 0;
    double attendancePopCoef = 0;
    double attendanceWeekendBonus = 0;
    double attendanceStarCoef = 0;
    double attendanceRainPenalty = 0;
    double broadcastTotal = 0;      // 리그 중계권 총액 (연)
    double broadcastPerfShare = 0;  // 성적 배분 비율
    double sponsorBase = 0, sponsorPopCoef = 0;
    double merchPerFan = 0;         // 관중 1명당 상품 수입 (만 원)
    double postseasonGateShare = 0; // 포스트시즌 입장 수입 중 구단 몫
    double stadiumPerGame = 0;      // 홈 경기당 운영비
    double staffCostPerYear = 0;
    double facilityPerYear = 0;
    double scoutingPerYear = 0;
    double parentSupportDefault = 0;
    double popularityDefault = 0;
    double popularityWinCoef = 0;   // 시즌 승률로 인기도 변화
    double popularityRevert = 0;
    double budgetRevenueShare = 0;  // 예상 수입 대비 연봉 예산 비율
    double budgetMin = 0;           // 연봉 예산 하한 (샐러리캡 하한 대비 배수)
    double deficitSupportCoef = 0;  // 적자 누적 시 모기업 지원 조정
    double inflationPct = 0;        // 규정 기준 연도 이후 금액 물가 조정 (05 §1.5)

    std::map<std::string, double> teamValues; // "team.<sourceId>.<key>"
    double TeamValue(const std::string& sourceId, std::string_view key, double fallback) const;
};

std::vector<std::string_view> EconomyParamKeys();
Result<EconomyParams> LoadEconomyParams(const data::LoadedPack& pack);

} // namespace kbu::universe
