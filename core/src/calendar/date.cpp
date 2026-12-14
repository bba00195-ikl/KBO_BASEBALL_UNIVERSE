#include "kbu/calendar/date.hpp"

#include "kbu/base/assert.hpp"

#include <cstdio>

namespace kbu::calendar {

// Howard Hinnant 의 days_from_civil / civil_from_days 알고리즘 (정수 연산만 사용).
Date Date::FromYmd(int year, int month, int day)
{
    KBU_ASSERT(month >= 1 && month <= 12 && day >= 1 && day <= DaysInMonth(year, month));
    const int y = year - (month <= 2 ? 1 : 0);
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned mp = static_cast<unsigned>(month > 2 ? month - 3 : month + 9);
    const unsigned doy = (153 * mp + 2) / 5 + static_cast<unsigned>(day) - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return Date(era * 146097 + static_cast<int>(doe) - 719468);
}

Ymd Date::ToYmd() const
{
    const int z = days + 719468;
    const int era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int y = static_cast<int>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;
    const unsigned m = mp < 10 ? mp + 3 : mp - 9;
    return Ymd{y + (m <= 2 ? 1 : 0), static_cast<int>(m), static_cast<int>(d)};
}

std::optional<Date> Date::Parse(std::string_view t)
{
    if (t.size() != 10 || t[4] != '-' || t[7] != '-') {
        return std::nullopt;
    }
    auto num = [&](std::size_t from, std::size_t n, int& out) {
        out = 0;
        for (std::size_t i = from; i < from + n; ++i) {
            if (t[i] < '0' || t[i] > '9') {
                return false;
            }
            out = out * 10 + (t[i] - '0');
        }
        return true;
    };
    int y = 0;
    int m = 0;
    int d = 0;
    if (!num(0, 4, y) || !num(5, 2, m) || !num(8, 2, d) || m < 1 || m > 12 || d < 1 || d > DaysInMonth(y, m)) {
        return std::nullopt;
    }
    return FromYmd(y, m, d);
}

Date Date::FromMmdd(int year, int mmdd)
{
    return FromYmd(year, mmdd / 100, mmdd % 100);
}

Weekday Date::GetWeekday() const
{
    // 1970-01-01 = 목요일
    const int w = ((days % 7) + 7 + 3) % 7; // 0 = 월
    return static_cast<Weekday>(w);
}

std::string Date::ToString() const
{
    const Ymd ymd = ToYmd();
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", ymd.year, ymd.month, ymd.day);
    return buf;
}

bool IsLeapYear(int year)
{
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

int DaysInMonth(int year, int month)
{
    static constexpr int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return month == 2 && IsLeapYear(year) ? 29 : kDays[month - 1];
}

std::string_view WeekdayKo(Weekday w)
{
    static constexpr std::string_view kNames[7] = {"월", "화", "수", "목", "금", "토", "일"};
    return kNames[static_cast<int>(w)];
}

} // namespace kbu::calendar
