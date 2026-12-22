// Countdown and day classification adapted from 1125wei/desktop-widget
// (CardBackend.cpp, Festivals.cpp). See licenses/desktop-widget-MIT.txt.
#include "calendar.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <set>
#include <stdexcept>
#include <string_view>

#include <json11.hpp>

namespace pantou {
using namespace std::chrono;
namespace {

std::optional<Day> parseDate(std::string_view text)
{
    if (text.size() != 10 || text[4] != '-' || text[7] != '-')
        return {};
    auto number = [&](int start, int length) {
        const auto* end = text.data() + start + length;
        int value = 0;
        auto result = std::from_chars(text.data() + start, end, value);
        return result.ec == std::errc{} && result.ptr == end ? value : 0;
    };
    const auto date = year{number(0, 4)} / number(5, 2) / number(8, 2);
    if (!date.ok())
        return {};
    return Day{date};
}

struct Name {
    const char* utf8;
    const wchar_t* label;
    int mask;
};

constexpr Name LegalNames[] = {
    {"元旦", L"元旦", 1}, {"春节", L"春节", 2}, {"清明节", L"清明节", 4},
    {"劳动节", L"劳动节", 8}, {"端午节", L"端午节", 16},
    {"中秋节", L"中秋节", 32}, {"国庆节", L"国庆节", 64},
    {"国庆节、中秋节", L"国庆节、中秋节", 96},
    {"中秋节、国庆节", L"中秋节、国庆节", 96},
};

bool overlaps(const Schedule& a, const Schedule& b)
{
    auto touches = [](const Holiday& holiday, Day date) {
        return (date >= holiday.start && date <= holiday.end)
            || std::find(holiday.makeup.begin(), holiday.makeup.end(), date) != holiday.makeup.end();
    };
    for (const auto& h : a.holidays) {
        for (const auto& k : b.holidays) {
            if ((h.start <= k.end && k.start <= h.end)
                || std::any_of(h.makeup.begin(), h.makeup.end(), [&](Day d) { return touches(k, d); })
                || std::any_of(k.makeup.begin(), k.makeup.end(), [&](Day d) { return touches(h, d); }))
                return true;
        }
    }
    return false;
}

}  // namespace

int yearOf(Day day) { return int(year_month_day{day}.year()); }

std::wstring twoDigits(int value)
{
    return (value < 10 ? L"0" : L"") + std::to_wstring(value);
}

std::wstring shortDate(Day date)
{
    const auto d = year_month_day{date};
    return twoDigits(unsigned(d.month())) + L"/" + twoDigits(unsigned(d.day()));
}

std::wstring timeText(int seconds)
{
    return twoDigits(seconds / 3600) + L":" + twoDigits(seconds / 60 % 60)
         + L":" + twoDigits(seconds % 60);
}

std::optional<Schedule> parseSchedule(const std::string& data)
{
    if (data.empty() || data.size() > CalendarLimit)
        return {};
    std::string error;
    const auto doc = json11::Json::parse(data, error);
    const double rawYear = doc["year"].number_value();
    if (!error.empty() || !(rawYear >= 2000 && rawYear <= 2199)
        || rawYear != int(rawYear) || doc["days"].array_items().size() > 100)
        return {};
    Schedule schedule{int(rawYear), {}};
    std::set<Day> seen;
    struct Group { std::vector<Day> off, work; };
    std::map<std::string, Group> groups;
    for (const auto& item : doc["days"].array_items()) {
        auto date = parseDate(item["date"].string_value());
        const auto& off = item["isOffDay"];
        // New Year's Day can include December of the previous civil year.
        if (!date || !off.is_bool() || !seen.insert(*date).second
            || *date < Day{year{schedule.year - 1}/December/1}
            || *date > Day{year{schedule.year}/December/31})
            return {};
        auto& group = groups[item["name"].string_value()];
        (off.bool_value() ? group.off : group.work).push_back(*date);
    }
    int mask = 0;
    for (auto& [key, group] : groups) {
        auto name = std::find_if(std::begin(LegalNames), std::end(LegalNames),
                                 [&](auto& n) { return n.utf8 == key; });
        if (name == std::end(LegalNames) || mask & name->mask || group.off.empty())
            return {};
        mask |= name->mask;
        std::sort(group.off.begin(), group.off.end());
        std::sort(group.work.begin(), group.work.end());
        const Day first = group.off.front(), lastDay = group.off.back();
        if (lastDay - first + days{1} != days{group.off.size()} || yearOf(lastDay) != schedule.year)
            return {};
        schedule.holidays.push_back({name->label, first, lastDay, group.work});
    }
    if (mask != 127)
        return {};
    std::sort(schedule.holidays.begin(), schedule.holidays.end(),
              [](auto& a, auto& b) { return a.start < b.start; });
    return schedule;
}

Calendar Calendar::builtin()
{
    static constexpr const char* files[] = {
#include "calendars.inc"
    };
    Calendar calendar;
    for (const auto* json : files) {
        auto schedule = parseSchedule(json);
        if (!schedule || !calendar.extend(*schedule))
            throw std::logic_error("Invalid bundled calendar");
    }
    return calendar;
}

bool Calendar::extend(const Schedule& schedule)
{
    if (!years_.empty() && (schedule.year != lastYear() + 1
                            || overlaps(years_.rbegin()->second, schedule)))
        return false;
    years_.emplace(schedule.year, schedule);
    return true;
}

const Schedule* Calendar::schedule(int year) const
{
    auto it = years_.find(year);
    return it == years_.end() ? nullptr : &it->second;
}

Status Calendar::status(Day day, int workWeek) const
{
    const int y = yearOf(day);
    Status result;
    result.covered = covers(y);
    for (int yr : {y, y + 1}) {
        if (const auto* yearPlan = schedule(yr)) {
            for (const auto& holiday : yearPlan->holidays) {
                if (day >= holiday.start && day <= holiday.end)
                    result.holiday = &holiday;
                if (std::binary_search(holiday.makeup.begin(), holiday.makeup.end(), day))
                    result.makeup = true;
            }
        }
    }
    const int workBit = 1 << (weekday{day}.iso_encoding() - 1);
    result.weeklyRest = !(workWeek & workBit) && !result.makeup;
    result.working = result.makeup || (!result.holiday && !result.weeklyRest);
    return result;
}

Countdown Calendar::at(Now now, int endMinutes, int workWeek) const
{
    Countdown result;
    result.today = status(now.day, workWeek);
    if (result.today.working)
        result.secondsLeft = std::max(0, 60 * endMinutes - now.seconds);

    // A holiday on a weekday is time off, but it does not change the user's
    // weekly break. A rescheduled working Saturday does move the next break.
    for (int n = 0; n <= 366; ++n) {
        auto day = status(now.day + days{n}, workWeek);
        result.restEstimated |= !day.covered;
        if (day.weeklyRest) {
            result.daysToRest = n;
            break;
        }
    }

    for (int yr : {yearOf(now.day), yearOf(now.day) + 1}) {
        if (const auto* plan = schedule(yr)) {
            for (const auto& h : plan->holidays) {
                if (now.day > h.end)
                    continue;
                // If today's year is unknown, do not jump over unrecorded
                // holidays to display a countdown for a later year.
                if (!result.today.covered && now.day < h.start)
                    return result;
                result.next = &h;
                if (now.day < h.start)
                    result.daysToHoliday = int((h.start - now.day).count());
                else
                    result.holidayDaysLeft = int((h.end - now.day).count()) + 1;
                return result;
            }
        }
    }
    return result;
}

}  // namespace pantou
