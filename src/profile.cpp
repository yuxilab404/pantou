#include "profile.h"

#include <cmath>
#include <fstream>
#include <json11.hpp>
#ifdef _WIN32
#include <windows.h>
#endif

namespace pantou {
namespace fs = std::filesystem;
using json11::Json;
namespace {

std::optional<int> digits(std::wstring_view text)
{
    if (text.empty() || text.size() > 3)
        return {};
    int value = 0;
    for (wchar_t c : text) {
        if (c < L'0' || c > L'9')
            return {};
        value = value * 10 + int(c - L'0');
    }
    return value;
}

bool integer(const Json& item, int min, int max)
{
    const auto n = item.number_value();
    return item.is_number() && n >= min && n <= max && n == std::floor(n);
}

std::string readFile(const fs::path& path)
{
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (ec || !size || size > CalendarLimit)
        return {};
    std::ifstream file(path, std::ios::binary);
    std::string bytes(static_cast<std::size_t>(size), '\0');
    if (!file.read(bytes.data(), static_cast<std::streamsize>(size))
        || file.peek() != std::char_traits<char>::eof())
        return {};
    return bytes;
}

bool store(const fs::path& path, const std::string& bytes)
{
    std::error_code ec;
    if (path.has_parent_path()) {
        fs::create_directories(path.parent_path(), ec);
        if (ec)
            return false;
    }
    fs::path tmp = path;
    tmp += ".tmp";
    std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
    if (!file.is_open())
        return false;
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    file.close();
    if (file) {
#ifdef _WIN32
        if (MoveFileExW(tmp.c_str(), path.c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
#else
        fs::rename(tmp, path, ec);
        if (!ec)
            return true;
#endif
    }
    fs::remove(tmp, ec);
    return false;
}

bool valid(const Profile& p)
{
    return p.endMinutes >= 0 && p.endMinutes < 24 * 60
        && p.workWeek > 0 && p.workWeek < 127
        && p.halfDays >= 0 && p.halfDays <= MaxHalfDays
        && (!p.position || (p.position->x >= -1000000 && p.position->x <= 1000000
                         && p.position->y >= -1000000 && p.position->y <= 1000000));
}

}  // namespace

std::wstring balanceText(int halfDays)
{
    return std::to_wstring(halfDays / 2) + (halfDays % 2 ? L".5" : L"");
}

std::optional<int> parseBalance(std::wstring_view text)
{
    const bool half = text.ends_with(L".5");
    if (half || text.ends_with(L".0"))
        text.remove_suffix(2);
    auto whole = digits(text);
    if (!whole || 2 * *whole + half > MaxHalfDays)
        return {};
    return 2 * *whole + half;
}

std::optional<int> parseTime(std::wstring_view text)
{
    if ((text.size() != 5 && text.size() != 4) || text[text.size() - 3] != L':')
        return {};
    auto hour = digits(text.substr(0, text.size() - 3)), minute = digits(text.substr(text.size() - 2));
    if (!hour || !minute || *hour >= 24 || *minute >= 60)
        return {};
    return *hour * 60 + *minute;
}

std::optional<Profile> loadProfile(const fs::path& path)
{
    std::string error;
    auto doc = Json::parse(readFile(path), error);
    if (!error.empty() || !integer(doc["version"], 1, 1)
        || !integer(doc["endMinutes"], 0, 1439) || !integer(doc["workWeek"], 1, 126)
        || !integer(doc["halfDays"], 0, MaxHalfDays) || !doc["visible"].is_bool())
        return {};
    Profile p;
    p.endMinutes = doc["endMinutes"].int_value();
    p.workWeek = doc["workWeek"].int_value();
    p.halfDays = doc["halfDays"].int_value();
    p.visible = doc["visible"].bool_value();
    const auto& pos = doc["position"];
    if (integer(pos["x"], -1000000, 1000000) && integer(pos["y"], -1000000, 1000000))
        p.position = Position{pos["x"].int_value(), pos["y"].int_value()};
    return p;
}

bool saveProfile(const fs::path& path, const Profile& p)
{
    if (!valid(p))
        return false;
    Json pos;
    if (p.position)
        pos = Json::object{{"x", p.position->x}, {"y", p.position->y}};
    Json body = Json::object{{"version", 1}, {"endMinutes", p.endMinutes},
                             {"workWeek", p.workWeek}, {"halfDays", p.halfDays},
                             {"visible", p.visible}, {"position", pos}};
    return store(path, body.dump() + "\n");
}

bool loadUpdates(const fs::path& directory, Calendar& calendar)
{
    while (calendar.lastYear() < 2199) {
        const auto path = directory / (std::to_string(calendar.lastYear() + 1) + ".json");
        std::error_code ec;
        if (!fs::exists(path, ec))
            return !ec;
        auto parsed = parseSchedule(readFile(path));
        if (!parsed || !calendar.extend(*parsed))
            return false;
    }
    return true;
}

ImportResult importUpdate(const fs::path& directory, const fs::path& input, Calendar& calendar)
{
    auto bytes = readFile(input);
    auto parsed = parseSchedule(bytes);
    if (!parsed)
        return ImportResult::Invalid;
    if (parsed->year != calendar.lastYear() + 1)
        return ImportResult::OutOfSequence;
    Calendar updated = calendar;
    if (!updated.extend(*parsed))
        return ImportResult::Invalid;
    if (!store(directory / (std::to_string(parsed->year) + ".json"), bytes))
        return ImportResult::WriteFailed;
    calendar = std::move(updated);
    return ImportResult::Ok;
}

}  // namespace pantou
