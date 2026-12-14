#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

// 선수 세부 능력치 정의 (03 §2, 12 §4.5). 엔진은 세부 능력치만 읽는다 (03 §2.1).
// 값 범위 1~100, 50 = 1군 평균.
namespace kbu::domain {

enum class BatAttr : std::uint8_t
{
    ConL,     // 대좌투 컨택트
    ConR,     // 대우투 컨택트
    PowL,     // 대좌투 파워
    PowR,     // 대우투 파워
    Eye,      // 선구안: 볼 판별
    Dis,      // 선구 능력: 카운트 관리·커트
    Spd,      // 주력
    Brs,      // 주루 센스
    Stl,      // 도루
    FldRange, // 수비 범위
    FldHands, // 포구
    FldReact, // 반응
    ArmStr,   // 어깨 강도
    ArmAcc,   // 송구 정확도
    Bnt,      // 번트
    Lau,      // 발사각 성향 (낮음 = 땅볼형, 높음 = 뜬공형)
    Pul,      // 당겨치기 성향
    Blk,      // 포수 블로킹
    Pop,      // 포수 팝타임
    Led,      // 포수 투수 리드
    Count,
};

enum class PitAttr : std::uint8_t
{
    Ctl, // 스트라이크 제구
    Cmd, // 커맨드(정밀도)
    Stf, // 구위
    Sta, // 체력
    Rec, // 회복력
    Brk, // 변화구 위력
    Clu, // 위기관리
    Hld, // 견제·퀵모션
    Pfd, // 투수 수비
    Dec, // 디셉션
    VsL, // 대좌타 보정
    VsR, // 대우타 보정
    Count,
};

enum class HiddenAttr : std::uint8_t
{
    Pot, // 잠재력
    Dur, // 내구성
    Wrk, // 성실성
    Men, // 멘탈
    Count,
};

inline constexpr std::size_t kBatAttrCount = static_cast<std::size_t>(BatAttr::Count);
inline constexpr std::size_t kPitAttrCount = static_cast<std::size_t>(PitAttr::Count);
inline constexpr std::size_t kHiddenAttrCount = static_cast<std::size_t>(HiddenAttr::Count);

inline constexpr std::array<std::string_view, kBatAttrCount> kBatAttrKeys = {
    "CON_L", "CON_R", "POW_L", "POW_R", "EYE",     "DIS",     "SPD", "BRS", "STL", "FLD_RANGE",
    "FLD_HANDS", "FLD_REACT", "ARM_STR", "ARM_ACC", "BNT", "LAU", "PUL", "BLK", "POP", "LED",
};
inline constexpr std::array<std::string_view, kPitAttrCount> kPitAttrKeys = {
    "CTL", "CMD", "STF", "STA", "REC", "BRK", "CLU", "HLD", "PFD", "DEC", "VS_L", "VS_R",
};
inline constexpr std::array<std::string_view, kHiddenAttrCount> kHiddenAttrKeys = {"POT", "DUR", "WRK", "MEN"};

inline constexpr int kAttrMin = 1;
inline constexpr int kAttrMax = 100;
inline constexpr int kAttrAverage = 50;

// 포지션 (기록 표기 번호와 같은 순서).
enum class Position : std::uint8_t
{
    Pitcher = 1,
    Catcher,
    FirstBase,
    SecondBase,
    ThirdBase,
    Shortstop,
    LeftField,
    CenterField,
    RightField,
    DesignatedHitter,
};

inline constexpr std::size_t kPositionCount = 10;
inline constexpr std::array<std::string_view, kPositionCount> kPositionKeys = {"P",  "C",  "1B", "2B", "3B",
                                                                               "SS", "LF", "CF", "RF", "DH"};

inline constexpr std::size_t PositionIndex(Position p)
{
    return static_cast<std::size_t>(p) - 1;
}

inline constexpr bool IsInfield(Position p)
{
    return p == Position::FirstBase || p == Position::SecondBase || p == Position::ThirdBase ||
           p == Position::Shortstop || p == Position::Pitcher || p == Position::Catcher;
}

inline constexpr bool IsOutfield(Position p)
{
    return p == Position::LeftField || p == Position::CenterField || p == Position::RightField;
}

std::optional<Position> ParsePosition(std::string_view key);
std::optional<BatAttr> ParseBatAttr(std::string_view key);
std::optional<PitAttr> ParsePitAttr(std::string_view key);
std::optional<HiddenAttr> ParseHiddenAttr(std::string_view key);

} // namespace kbu::domain
