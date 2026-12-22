#pragma once

#include "profile.h"
#include <windows.h>
#include <array>

namespace pantou {

struct Metric {
    std::wstring title, value;
    bool operator==(const Metric&) const = default;
};

struct Card {
    std::wstring date, status, caption, headline;
    std::array<Metric, 3> metrics;
    bool operator==(const Card&) const = default;
};

Card makeCard(const Calendar& calendar, const Profile& profile, Now now, bool moving);
void render(HDC dc, int width, int height, const Card& card);

}  // namespace pantou
