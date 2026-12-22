// Adapted from 1125wei/desktop-widget/src/DesktopLayer.cpp, MIT.
// Copyright (c) 2026 周钰林 (1125wei). See licenses/desktop-widget-MIT.txt.
#include "desktop.h"
#include <algorithm>
#include <shellscalingapi.h>

namespace pantou::desktop {
namespace {

struct FindCtx {
    HWND defView = nullptr;        // Host of the desktop icons.
    HWND defViewChild = nullptr;   // Z-order anchor on recent Win11.
    HWND wallpaperWorker = nullptr;
};

BOOL CALLBACK enumProc(HWND top, LPARAM lp)
{
    auto* ctx = reinterpret_cast<FindCtx*>(lp);
    wchar_t cls[128]{};
    GetClassNameW(top, cls, 127);
    if (wcscmp(cls, L"WorkerW") == 0) {
        HWND def = FindWindowExW(top, nullptr, L"SHELLDLL_DefView", nullptr);
        if (def) {
            ctx->defView = top;
            ctx->defViewChild = def;
            ctx->wallpaperWorker = FindWindowExW(nullptr, top, L"WorkerW", nullptr);
        }
    } else if (wcscmp(cls, L"Progman") == 0 && !ctx->defView) {
        HWND def = FindWindowExW(top, nullptr, L"SHELLDLL_DefView", nullptr);
        if (def) {
            ctx->defView = top;
            ctx->defViewChild = def;
        }
    }
    return TRUE;
}

bool suitable(HWND parent, const RECT& rect)
{
    RECT r{};
    if (!parent || !IsWindowVisible(parent) || !GetWindowRect(parent, &r))
        return false;
    wchar_t cls[128]{};
    GetClassNameW(parent, cls, 127);
    return (wcscmp(cls, L"WorkerW") == 0 || wcscmp(cls, L"Progman") == 0)
        && r.left <= rect.left && r.top <= rect.top
        && r.right >= rect.right && r.bottom >= rect.bottom;
}

bool place(HWND hwnd, HWND after, const RECT& rect, UINT flags)
{
    POINT pt{rect.left, rect.top};
    if (HWND parent = GetParent(hwnd))
        MapWindowPoints(nullptr, parent, &pt, 1);
    return SetWindowPos(hwnd, after, pt.x, pt.y, rect.right - rect.left,
                        rect.bottom - rect.top, flags | SWP_NOACTIVATE) != FALSE;
}

void restorePopup(HWND hwnd)
{
    if (GetParent(hwnd))
        SetParent(hwnd, nullptr);
    auto style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    SetWindowLongPtrW(hwnd, GWL_STYLE, (style & ~LONG_PTR(WS_CHILD)) | WS_POPUP);
}

}  // namespace

RECT bounds(std::optional<Position> position)
{
    // Use signed, physical coordinates, including monitors left of the primary.
    POINT point = position ? POINT{position->x, position->y} : POINT{};
    auto mon = MonitorFromPoint(point, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!mon || !GetMonitorInfoW(mon, &info))
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &info.rcWork, 0);
    auto area = info.rcWork;
    if (area.right <= area.left || area.bottom <= area.top)
        area = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    UINT xDpi = 96, yDpi = 96;
    if (!mon || FAILED(GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &xDpi, &yDpi)))
        xDpi = 96;
    // Keep the card reachable even in a small remote-desktop work area.
    const double scale = std::min({xDpi / 96.0, (area.right - area.left) / double(Width),
                                   (area.bottom - area.top) / double(Height)});
    const LONG w = std::max(1L, LONG(Width * scale + 0.5));
    const LONG h = std::max(1L, LONG(Height * scale + 0.5));
    const LONG margin = LONG(32 * scale);
    RECT candidate{point.x, point.y, point.x + w, point.y + h}, intersection{};
    if (!position || !IntersectRect(&intersection, &area, &candidate)) {
        point.x = area.right - w - margin;
        point.y = area.top + margin;
    }
    LONG x = std::clamp(point.x, area.left, std::max(area.left, area.right - w));
    LONG y = std::clamp(point.y, area.top, std::max(area.top, area.bottom - h));
    return {x, y, x + w, y + h};
}

void move(HWND hwnd, const RECT& rect)
{
    place(hwnd, nullptr, rect, SWP_NOZORDER);
}

void detachForEditing(HWND hwnd, const RECT& rect)
{
    restorePopup(hwnd);
    place(hwnd, HWND_TOPMOST, rect, SWP_SHOWWINDOW | SWP_FRAMECHANGED);
}

bool attach(HWND hwnd, const RECT& rect)
{
    if (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST)
        SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    auto progman = FindWindowW(L"Progman", nullptr);
    if (progman) {
        // Undocumented Explorer request used by DesktopWidget. Never wait
        // indefinitely when Explorer is still starting or has stopped responding.
        DWORD_PTR result = 0;
        SendMessageTimeoutW(progman, 0x052C, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 500, &result);
    }
    FindCtx ctx;
    EnumWindows(enumProc, reinterpret_cast<LPARAM>(&ctx));
    // Win10 often exposes a sibling WorkerW. Win11 can place both wallpaper
    // and icons under Progman. Never insert after a child of a different parent.
    HWND target = suitable(ctx.wallpaperWorker, rect) ? ctx.wallpaperWorker : ctx.defView;
    if (!suitable(target, rect))
        target = progman;
    if (suitable(target, rect)) {
        auto style = GetWindowLongPtrW(hwnd, GWL_STYLE);
        SetWindowLongPtrW(hwnd, GWL_STYLE, (style & ~LONG_PTR(WS_POPUP)) | WS_CHILD);
        if (GetParent(hwnd) != target)
            SetParent(hwnd, target);
        HWND anchor = target == ctx.defView ? ctx.defViewChild : HWND_TOP;
        if (GetParent(hwnd) == target
            && place(hwnd, anchor, rect, SWP_SHOWWINDOW | SWP_FRAMECHANGED)) {
            RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
            return true;
        }
    }
    // A usable, non-activating fallback until the desktop exists again.
    restorePopup(hwnd);
    place(hwnd, HWND_BOTTOM, rect, SWP_SHOWWINDOW | SWP_FRAMECHANGED);
    return false;
}

bool healthy(HWND hwnd)
{
    RECT rect{};
    return hwnd && IsWindowVisible(hwnd) && GetWindowRect(hwnd, &rect)
        && suitable(GetParent(hwnd), rect) && MonitorFromRect(&rect, MONITOR_DEFAULTTONULL)
        && !(GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST);
}

}  // namespace pantou::desktop
