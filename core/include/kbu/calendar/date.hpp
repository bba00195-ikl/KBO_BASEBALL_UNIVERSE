#pragma once

#include <compare>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// 날짜 (15 §4 calendar). 1970-01-01 기준 일 수 (그레고리력). 시간대·시각 없음.
namespace kbu::calendar {

enum class Weekday : std::uint8_t
{
    Mon,
    Tue,
    Wed,
    Thu,
    Fri,
    Sat,
    Sun,
};

struct Ymd
{
    int year = 1970;
    int month = 1;
    int day = 1;
};

class Date
{
public:
    constexpr Date() = default;
    constexpr explicit Date(std::int32_t daysSinceEpoch) : days(daysSinceEpoch) {}

    static Date FromYmd(int year, int month, int day);
    // "YYYY-MM-DD"
    static std::optional<Date> Parse(std::string_view text);
    // MMDD 정수 (RuleSet 날짜 표기, 예: 328 = 3월 28일)
    static Date FromMmdd(int year, int mmdd);

    Ymd ToYmd() const;
    int Year() const { return ToYmd().year; }
    int Month() const { return ToYmd().month; }
    Weekday GetWeekday() const;
    std::string ToString() const;

    constexpr std::int32_t Days() const { return days; }
    constexpr Date AddDays(int n) const { return Date(days + n); }
    constexpr int operator-(const Date& o) const { return days - o.days; }
    constexpr auto operator<=>(const Date&) const = default;

private:
    std::int32_t days = 0;
};

bool IsLeapYear(int year);
int DaysInMonth(int year, int month);
std::string_view WeekdayKo(Weekday w);

} // namespace kbu::calendar
