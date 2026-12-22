#include "profile.h"

#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace std::chrono;
using namespace pantou;
namespace fs = std::filesystem;

namespace {
int checks;
#define CHECK(condition) do { ++checks; if (!(condition)) \
    throw std::runtime_error(std::string(__FILE__) + ":" + std::to_string(__LINE__) + " " #condition); } while(false)

// Independent fixtures transcribed from the three State Council notices in
// THIRD_PARTY.md. Catch a missing day even when the upstream JSON is valid.
void noticeTests()
{
    Calendar calendar = Calendar::builtin();
    struct Period { Day start, end; const wchar_t* name; std::vector<Day> makeup; };
    const Period expected[] = {
        {2025y/1/1, 2025y/1/1, L"元旦", {}},
        {2025y/1/28, 2025y/2/4, L"春节", {2025y/1/26, 2025y/2/8}},
        {2025y/4/4, 2025y/4/6, L"清明节", {}},
        {2025y/5/1, 2025y/5/5, L"劳动节", {2025y/4/27}},
        {2025y/5/31, 2025y/6/2, L"端午节", {}},
        {2025y/10/1, 2025y/10/8, L"国庆节、中秋节", {2025y/9/28, 2025y/10/11}},
        {2026y/1/1, 2026y/1/3, L"元旦", {2026y/1/4}},
        {2026y/2/15, 2026y/2/23, L"春节", {2026y/2/14, 2026y/2/28}},
        {2026y/4/4, 2026y/4/6, L"清明节", {}},
        {2026y/5/1, 2026y/5/5, L"劳动节", {2026y/5/9}},
        {2026y/6/19, 2026y/6/21, L"端午节", {}},
        {2026y/9/25, 2026y/9/27, L"中秋节", {}},
        {2026y/10/1, 2026y/10/7, L"国庆节", {2026y/9/20, 2026y/10/10}},
        {2027y/1/1, 2027y/1/3, L"元旦", {}},
        {2027y/2/5, 2027y/2/13, L"春节", {2027y/1/31, 2027y/2/14}},
        {2027y/4/3, 2027y/4/5, L"清明节", {}},
        {2027y/5/1, 2027y/5/5, L"劳动节", {2027y/5/8}},
        {2027y/6/9, 2027y/6/9, L"端午节", {}},
        {2027y/9/15, 2027y/9/15, L"中秋节", {}},
        {2027y/10/1, 2027y/10/7, L"国庆节", {2027y/9/26, 2027y/10/9}},
    };
    std::size_t i = 0;
    for (int y : {2025, 2026, 2027}) {
        for (const auto& entry : calendar.schedule(y)->holidays) {
            CHECK(i < std::size(expected));
            const auto& period = expected[i++];
            CHECK(entry.start == period.start && entry.end == period.end);
            CHECK(entry.name == period.name && entry.makeup == period.makeup);
        }
    }
    CHECK(i == std::size(expected));
}

void countdownTests()
{
    Calendar c = Calendar::builtin();
    CHECK(c.firstYear() == 2025 && c.covers(2026) && c.covers(2027));
    const Day tue = 2026y/December/22;
    auto t = c.at({tue, 17*3600 + 29*60 + 59});
    CHECK(t.today.working && t.secondsLeft == 1);
    CHECK(t.daysToRest == 4 && !t.restEstimated);
    CHECK(t.next && t.next->name == L"元旦" && t.daysToHoliday == 10);
    CHECK(c.at({tue, 17*3600 + 30*60}).secondsLeft == 0);
    CHECK(c.at({tue, 23*3600}).secondsLeft == 0);
    CHECK(c.at({tue, 0}).secondsLeft == 63000);
    CHECK(c.at({tue, 17*3600 + 30*60}, 18*60).secondsLeft == 1800);
    CHECK(c.at({tue, 0}, 0).secondsLeft == 0);
    CHECK(timeText(1) == L"00:00:01" && timeText(86399) == L"23:59:59");
    CHECK(shortDate(2026y/January/4) == L"01/04");
    CHECK(c.at({2026y/December/31, 86399}).daysToHoliday == 1);
    auto newYear = c.at({2027y/January/1, 0});
    CHECK(!newYear.today.working && newYear.today.holiday == newYear.next);
    CHECK(newYear.daysToRest == 1 && newYear.holidayDaysLeft == 3);
    auto sat = c.at({2027y/January/2, 43200});
    CHECK(sat.today.weeklyRest && sat.daysToRest == 0 && sat.holidayDaysLeft == 2);
    CHECK(sat.today.holiday && sat.secondsLeft == 0);
    CHECK(c.at({2027y/January/3, 86399}).holidayDaysLeft == 1);
    CHECK(c.at({2027y/January/4, 0}).daysToHoliday == 32);
    auto combined = c.at({2025y/October/6, 1234});
    CHECK(combined.next && combined.next->name == L"国庆节、中秋节");
    CHECK(combined.holidayDaysLeft == 3 && !combined.today.working);
    CHECK(c.at({2027y/June/9, 0}).holidayDaysLeft == 1);
    auto unknown = c.at({2024y/December/30, 0});
    CHECK(!unknown.next && !unknown.today.covered && unknown.restEstimated);
    auto nextYear = c.at({Day{year{c.lastYear()}/December/31} + days{1}, 0});
    CHECK(!nextYear.next && !nextYear.today.covered && nextYear.restEstimated);
    CHECK(!c.at({Day{year{c.lastYear()}/December/31}, 0}).next);
}

void workTests()
{
    Calendar c = Calendar::builtin();
    const Day fri = 2026y/February/13;
    CHECK(c.at({fri, 72000}).daysToRest == 2);
    const auto makeup = c.at({fri + days{1}, 43200});
    CHECK(makeup.today.working && makeup.today.makeup && makeup.daysToRest == 1);
    CHECK(makeup.secondsLeft == 19800 && makeup.daysToHoliday == 1);
    CHECK(c.at({fri + days{2}, 43200}).holidayDaysLeft == 9);
    CHECK(c.at({2026y/January/4, 0}).today.working);
    CHECK(c.at({2026y/January/4, 0}).daysToRest == 6);
    CHECK(c.at({2026y/February/27, 0}).daysToRest == 2);
    CHECK(c.at({2026y/September/20, 0}).today.makeup);
    CHECK(c.at({2026y/October/10, 0}).today.makeup);
    CHECK(c.at({2027y/February/14, 0}).today.makeup);
    auto single = c.at({2026y/May/8, 0}, DefaultEnd, 0x3f);
    CHECK(single.daysToRest == 2);
    CHECK(c.at({2026y/May/1, 0}, DefaultEnd, 0x3f).daysToRest == 2);
    CHECK(c.at({2026y/May/9, 0}, DefaultEnd, 0x01).today.working);
    CHECK(c.at({2026y/May/1, 0}, DefaultEnd, 0x3f).secondsLeft == 0);
    CHECK(c.at({2026y/May/9, 0}, DefaultEnd, 0x5f).daysToRest == 7);
    CHECK(c.at({2026y/March/8, 0}).next->name == L"清明节"); // No commemorative holidays.
    for (Day d = 2025y/January/1; d <= Day{2027y/December/31}; d += days{1}) {
        auto n = c.at({d, 12*3600});
        CHECK(n.today.covered && (n.today.working == (n.secondsLeft > 0)));
        CHECK(n.daysToRest >= 0 && n.daysToRest <= 14);
        CHECK(c.status(d + days{n.daysToRest}).weeklyRest);
        if (n.today.holiday)
            CHECK(n.today.holiday == n.next && n.holidayDaysLeft >= 1);
        if (n.today.makeup)
            CHECK(n.today.working && n.daysToRest > 0);
    }
}

void profileTests(const fs::path& root)
{
    const auto file = root / "config.json";
    Profile p;
    CHECK(p.endMinutes == 1050 && p.halfDays == 10 && p.workWeek == 31);
    CHECK(!loadProfile(file));
    CHECK(parseBalance(L"4.5") == 9 && balanceText(9) == L"4.5");
    CHECK(parseBalance(L"0.5") == 1 && parseBalance(L"0") == 0);
    CHECK(parseBalance(L"3.0") == 6 && parseBalance(L"365") == MaxHalfDays);
    for (auto value : {L"", L".5", L"1.25", L"1.2", L"-1", L"365.5", L"1e2", L"5."})
        CHECK(!parseBalance(value));
    CHECK(parseTime(L"17:30") == DefaultEnd && parseTime(L"8:02") == 482);
    CHECK(parseTime(L"00:00") == 0 && parseTime(L"23:59") == 1439);
    for (auto value : {L"24:00", L"18:60", L"8", L"7:1", L"xx:00", L"17:2a"})
        CHECK(!parseTime(value));
    CHECK(saveProfile(file, p));
    CHECK(loadProfile(file) == p);
    p.halfDays = 9;
    p.position = Position{-1280, 65};
    p.endMinutes = 1080;
    p.workWeek = 63;
    p.visible = false;
    CHECK(saveProfile(file, p));
    CHECK(loadProfile(file) == p);
    p.halfDays = -1;
    CHECK(!saveProfile(file, p) && loadProfile(file)->halfDays == 9);
    p.halfDays = 10;
    p.workWeek = 127;
    CHECK(!saveProfile(file, p));
    std::ofstream(file) << R"({"version":1,"endMinutes":4000})";
    CHECK(!loadProfile(file));
    std::ofstream(file) << std::string(CalendarLimit + 1, 'x');
    CHECK(!loadProfile(file));
}

void importTests(const fs::path& root)
{
    std::ifstream file(fs::path(PANTOU_DATA_DIR) / "2027.json", std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    auto data = text.str();
    CHECK(parseSchedule(data)->holidays.size() == 7);
    auto replace = [&](const std::string& a, const std::string& b) {
        auto edited = data;
        edited.replace(edited.find(a), a.size(), b);
        return edited;
    };
    CHECK(!parseSchedule(replace("元旦", "平安夜")));
    CHECK(!parseSchedule(replace("2027-01-01", "2027-02-30")));
    CHECK(!parseSchedule(replace("2027-01-03", "2027-01-02")));
    CHECK(!parseSchedule(replace("2027-01-02", "2027-01-04")));
    CHECK(!parseSchedule(replace("true", "1")));
    CHECK(!parseSchedule(R"({"year":2028,"days":[]})"));
    CHECK(!parseSchedule("malformed"));
    CHECK(!parseSchedule(std::string(CalendarLimit + 1, ' ')));
    Calendar partial;
    auto builtin = Calendar::builtin();
    CHECK(partial.extend(*builtin.schedule(2026)));
    auto input = root / "input.json", dir = root / "calendars";
    std::ofstream(input) << "{}";
    CHECK(importUpdate(dir, input, partial) == ImportResult::Invalid);
    CHECK(partial.lastYear() == 2026);
    std::ofstream(input, std::ios::binary) << data;
    CHECK(importUpdate(root / "config.json", input, partial) == ImportResult::WriteFailed);
    CHECK(partial.lastYear() == 2026);
    CHECK(importUpdate(dir, input, partial) == ImportResult::Ok);
    CHECK(partial.lastYear() == 2027);
    CHECK(importUpdate(dir, input, partial) == ImportResult::OutOfSequence);
    Calendar reopened;
    CHECK(reopened.extend(*builtin.schedule(2026)));
    CHECK(loadUpdates(dir, reopened));
    CHECK(reopened.at({2026y/December/31, 0}).daysToHoliday == 1);
    std::ofstream(dir / "2028.json") << "broken";
    CHECK(!loadUpdates(dir, reopened) && reopened.lastYear() == 2027);

    // Synthetic December overlap exercises notice year vs civil year.
    auto crossYear = parseSchedule(replace("2027-01-03", "2026-12-31"));
    Calendar merged;
    CHECK(crossYear && merged.extend(*builtin.schedule(2026)) && merged.extend(*crossYear));
    CHECK(merged.at({2026y/December/30, 0}).daysToHoliday == 1);
    CHECK(merged.at({2026y/December/31, 0}).holidayDaysLeft == 3);
    CHECK(merged.at({2027y/January/1, 0}).holidayDaysLeft == 2);
}

}  // namespace

#ifdef _WIN32
int wmain()
#else
int main()
#endif
{
    try {
        const auto root = fs::temp_directory_path() /
            ("pantou-test-" + std::to_string(steady_clock::now().time_since_epoch().count()));
        CHECK(fs::create_directory(root));
        noticeTests();
        countdownTests();
        workTests();
        profileTests(root);
        importTests(root);
        fs::remove_all(root);
        std::cout << checks << " checks passed\n";
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << '\n';
        return 1;
    }
}
