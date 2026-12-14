#pragma once

#include "kbu/base/result.hpp"
#include "kbu/data/pack.hpp"

#include <filesystem>
#include <string>
#include <vector>

// 시상·올스타·국제대회 계수 (15 §12.3, 5단계 M4). 팩의 league_params.json (모두 가정값).
namespace kbu::universe {

struct LeagueParams
{
    // 투표 시뮬레이션
    double mvpVoters = 0;         // 기자단 수
    double voteNoiseSd = 0;       // 투표자 개인 편차 (점수 표준편차)
    double mvpTitleBonus = 0;     // 개인 타이틀 1개당 점수
    double mvpTeamRankCoef = 0;   // (중위 순위 - 순위) × 계수
    double rookieMaxServiceYears = 0;  // 입단 후 연수 (이내)
    double rookieMaxPriorPa = 0;       // 이전 시즌까지 누적 타석 (이하)
    double rookieMaxPriorOuts = 0;     // 이전 시즌까지 누적 투구 아웃 (이하)
    double ggMinGamesShare = 0;        // 골든글러브 후보: 포지션 수비 경기 / 팀 경기
    double ggPitcherMinIpShare = 0;    // 투수 후보: 규정 이닝 비율
    double ggDhMinPaShare = 0;         // 지명타자 후보: 지명타자 타석 비율 (규정 타석 대비)
    double defenseVoteShare = 0;       // 수비상: 투표 몫 (나머지 = 수비 기록)
    double defenseMinInningsShare = 0; // 수비상 후보: 포지션 수비 이닝 / 팀 경기 × 9
    double awardMoraleBonus = 0;       // 수상 시 사기
    double awardPopularity = 0;        // 수상 1개당 구단 인기도
    // 올스타
    double allStarMmdd = 0;         // 올스타전 날짜 (올스타 브레이크 안)
    double allStarRosterSize = 0;   // 팀당 인원
    double allStarFanShare = 0;     // 베스트 12: 팬 투표 몫 (나머지 선수단)
    double hrDerbySwings = 0;       // 홈런 더비 아웃 수 (라운드당)
    double hrDerbyEntrants = 0;
    // 국제대회
    double intlRosterSize = 0;
    double intlTeamCap = 0;          // 구단당 최대 선발
    double intlStrengthCoef = 0;     // 전력 차이 → 경기 승률 기울기
    double intlInjuryChance = 0;     // 대회 중 부상 확률 (선수당)
    double intlServiceDaysAward = 0; // 국가대표 포상 등록일수 (메달)
};

// 국제대회 정의 (league_params.json 의 "tournaments")
struct TournamentDef
{
    std::string id;
    std::string nameKo;
    int firstYear = 0;
    int cycleYears = 4;
    int startMmdd = 0;
    int days = 10;
    int maxAge = 0;          // 0 = 제한 없음
    int overAgeSlots = 0;    // 나이 제한 초과 와일드카드
    bool leagueBreak = false;
    bool exemptionOnGold = false; // 금메달 병역 특례
    double koreaStrength = 0.0;   // 참고 (실제는 선발 선수 OVR 로 계산)
    std::vector<std::pair<std::string, double>> opponents; // 상대국, 전력(OVR 평균 환산)
};

struct LeagueParamsAll
{
    LeagueParams p;
    std::vector<TournamentDef> tournaments;
};

Result<LeagueParamsAll> LoadLeagueParams(const std::filesystem::path& packDir, const data::LoadedPack& pack);

} // namespace kbu::universe
