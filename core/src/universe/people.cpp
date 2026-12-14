#include "kbu/universe/people.hpp"

namespace kbu::universe {

std::string_view PlayerStatusKo(PlayerStatus s)
{
    switch (s) {
    case PlayerStatus::Active: return "현역";
    case PlayerStatus::Military: return "군 복무";
    case PlayerStatus::FreeAgent: return "무소속";
    case PlayerStatus::Retired: return "은퇴";
    case PlayerStatus::Drafted: return "입단 대기";
    case PlayerStatus::Overseas: return "해외 진출";
    }
    return "?";
}

std::string_view TxnTypeName(TxnType t)
{
    switch (t) {
    case TxnType::Register: return "REGISTER";
    case TxnType::Deregister: return "DEREGISTER";
    case TxnType::IlPlace: return "IL_PLACE";
    case TxnType::IlActivate: return "IL_ACTIVATE";
    case TxnType::IlExtend: return "IL_EXTEND";
    case TxnType::DevelopmentalConvert: return "DEVELOPMENTAL_CONVERT";
    case TxnType::Draft: return "DRAFT";
    case TxnType::SignDevelopmental: return "SIGN_DEVELOPMENTAL";
    case TxnType::Join: return "JOIN";
    case TxnType::Release: return "RELEASE";
    case TxnType::Sign: return "SIGN";
    case TxnType::SecondDraft: return "SECOND_DRAFT";
    case TxnType::SangmuApply: return "SANGMU_APPLY";
    case TxnType::SangmuAccept: return "SANGMU_ACCEPT";
    case TxnType::Enlist: return "ENLIST";
    case TxnType::Discharge: return "DISCHARGE";
    case TxnType::Retire: return "RETIRE";
    case TxnType::RetireNumber: return "RETIRE_NUMBER";
    case TxnType::HallOfFame: return "HALL_OF_FAME";
    case TxnType::PositionChange: return "POSITION_CHANGE";
    case TxnType::RoleChange: return "ROLE_CHANGE";
    case TxnType::StaffHire: return "STAFF_HIRE";
    case TxnType::StaffFire: return "STAFF_FIRE";
    case TxnType::DutyUnmet: return "DUTY_UNMET";
    case TxnType::SalaryContract: return "SALARY_CONTRACT";
    case TxnType::Arbitration: return "ARBITRATION";
    case TxnType::FaFile: return "FA_FILE";
    case TxnType::FaSign: return "FA_SIGN";
    case TxnType::FaCompensation: return "FA_COMPENSATION";
    case TxnType::Trade: return "TRADE";
    case TxnType::ContractExtend: return "CONTRACT_EXTEND";
    case TxnType::Posting: return "POSTING";
    case TxnType::OverseasReturn: return "OVERSEAS_RETURN";
    case TxnType::LeagueChange: return "LEAGUE_CHANGE";
    case TxnType::EditorChange: return "EDITOR_CHANGE";
    case TxnType::UserCommand: return "USER_COMMAND";
    case TxnType::Count: break;
    }
    return "?";
}

std::string_view TxnTypeKo(TxnType t)
{
    switch (t) {
    case TxnType::Register: return "1군 등록";
    case TxnType::Deregister: return "1군 말소";
    case TxnType::IlPlace: return "부상자 명단";
    case TxnType::IlActivate: return "부상자 명단 해제";
    case TxnType::IlExtend: return "부상자 명단 연장";
    case TxnType::DevelopmentalConvert: return "정식 선수 전환";
    case TxnType::Draft: return "신인 지명";
    case TxnType::SignDevelopmental: return "육성선수 계약";
    case TxnType::Join: return "입단";
    case TxnType::Release: return "방출";
    case TxnType::Sign: return "계약";
    case TxnType::SecondDraft: return "2차 드래프트";
    case TxnType::SangmuApply: return "상무 지원";
    case TxnType::SangmuAccept: return "상무 합격";
    case TxnType::Enlist: return "입대";
    case TxnType::Discharge: return "전역";
    case TxnType::Retire: return "은퇴";
    case TxnType::RetireNumber: return "영구결번";
    case TxnType::HallOfFame: return "명예의 전당";
    case TxnType::PositionChange: return "포지션 전향";
    case TxnType::RoleChange: return "투타 전향";
    case TxnType::StaffHire: return "스태프 선임";
    case TxnType::StaffFire: return "스태프 해임";
    case TxnType::DutyUnmet: return "등록 의무 미이행";
    case TxnType::SalaryContract: return "연봉 계약";
    case TxnType::Arbitration: return "연봉 중재";
    case TxnType::FaFile: return "FA 신청";
    case TxnType::FaSign: return "FA 계약";
    case TxnType::FaCompensation: return "FA 보상 선수";
    case TxnType::Trade: return "트레이드";
    case TxnType::ContractExtend: return "다년 계약";
    case TxnType::Posting: return "해외 진출";
    case TxnType::OverseasReturn: return "해외 복귀";
    case TxnType::LeagueChange: return "리그 이동";
    case TxnType::EditorChange: return "에디터 변경";
    case TxnType::UserCommand: return "사용자 명령";
    case TxnType::Count: break;
    }
    return "?";
}

std::string_view StaffRoleKo(StaffRole r)
{
    switch (r) {
    case StaffRole::Manager: return "감독";
    case StaffRole::PitchingCoach: return "투수코치";
    case StaffRole::HittingCoach: return "타격코치";
    case StaffRole::FieldingCoach: return "수비코치";
    case StaffRole::BatteryCoach: return "배터리코치";
    case StaffRole::Trainer: return "트레이너";
    case StaffRole::Scout: return "스카우트";
    case StaffRole::FuturesManager: return "퓨처스 감독";
    case StaffRole::FuturesCoach: return "퓨처스 코치";
    case StaffRole::Count: break;
    }
    return "?";
}

} // namespace kbu::universe
