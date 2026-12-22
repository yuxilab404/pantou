#pragma once

#include "calendar.h"
#include <filesystem>

namespace pantou {

struct Position {
    int x, y;
    bool operator==(const Position&) const = default;
};

struct Profile {
    int endMinutes = DefaultEnd;
    int workWeek = DefaultWeek;
    int halfDays = 10;             // 5 days. Exact even for half-day adjustments.
    std::optional<Position> position;
    bool visible = true;
    bool operator==(const Profile&) const = default;
};

constexpr int MaxHalfDays = 730;
std::wstring balanceText(int halfDays);
std::optional<int> parseBalance(std::wstring_view text);
std::optional<int> parseTime(std::wstring_view text);
std::optional<Profile> loadProfile(const std::filesystem::path& path);
bool saveProfile(const std::filesystem::path& path, const Profile& profile);
bool loadUpdates(const std::filesystem::path& directory, Calendar& calendar);
enum class ImportResult { Ok, Invalid, OutOfSequence, WriteFailed };
ImportResult importUpdate(const std::filesystem::path& directory,
                          const std::filesystem::path& input, Calendar& calendar);

}  // namespace pantou
