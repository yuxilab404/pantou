#pragma once

#include "profile.h"
#include <windows.h>

namespace pantou::desktop {

constexpr int Width = 356;
constexpr int Height = 212;
RECT bounds(std::optional<Position> position);
void move(HWND hwnd, const RECT& rect);
bool attach(HWND hwnd, const RECT& rect);
bool healthy(HWND hwnd);
void detachForEditing(HWND hwnd, const RECT& rect);

}  // namespace pantou::desktop
