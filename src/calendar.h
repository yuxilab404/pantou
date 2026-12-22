#pragma once

#include <chrono>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace pantou {

using Day = std::chrono::sys_days;  // A local civil date, without a time zone.
struct Now {
    Day day;
    int seconds;  // Wall time since local midnight.
};
struct Holiday {
    std::wstring name;
    Day start;
    Day end;  // Inclusive.
    std::vector<Day> makeup;
};
struct Schedule {
    int year;
    std::vector<Holiday> holidays;
};
struct Status {
    bool covered = false;
    bool makeup = false;
    bool weeklyRest = false;
    bool working = false;
    const Holiday* holiday = nullptr;
};
struct Countdown {
    Status today;
    int secondsLeft = 0;
    int daysToRest = -1;
    bool restEstimated = false;
    const Holiday* next = nullptr;  // Includes a holiday in progress.
    int daysToHoliday = 0;
    int holidayDaysLeft = 0;       // Includes today.
};

constexpr int DefaultWeek = 0x1f;   // Bit 0 is Monday.
constexpr int DefaultEnd = 17 * 60 + 30;
constexpr std::size_t CalendarLimit = 64 * 1024;

int yearOf(Day day);
std::optional<Schedule> parseSchedule(const std::string& data);
std::wstring shortDate(Day date);
std::wstring twoDigits(int value);
std::wstring timeText(int seconds);

class Calendar {
public:
    static Calendar builtin();
    // An update is transactional. Reject overlapping records and gaps.
    bool extend(const Schedule& schedule);
    bool covers(int year) const { return years_.contains(year); }
    int firstYear() const { return years_.begin()->first; }
    int lastYear() const { return years_.rbegin()->first; }
    const Schedule* schedule(int year) const;
    Status status(Day day, int workWeek = DefaultWeek) const;
    Countdown at(Now now, int endMinutes = DefaultEnd, int workWeek = DefaultWeek) const;

private:
    std::map<int, Schedule> years_;
};

}  // namespace pantou
