#pragma once

#include "profile.h"
#include <windows.h>

namespace pantou {

struct Dialogs {
    Profile& profile;
    Calendar& calendar;
    const std::filesystem::path& directory;
    HWND active = nullptr;

    void settings(HWND owner);
    void holidays(HWND owner);
};

}  // namespace pantou
