#include "card.h"
#include "desktop.h"
#include "resource.h"
#include "settings.h"
#include "startup.h"

#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>
#include <shellapi.h>

namespace pantou {
namespace {
constexpr UINT TrayEvent = WM_APP + 1;
constexpr UINT Remount = WM_APP + 2;
constexpr UINT Tick = 1;
constexpr UINT Recovery = 2;
constexpr UINT EditTimeout = 3;

Now localNow()
{
    using namespace std::chrono;
    SYSTEMTIME t{};
    GetLocalTime(&t);
    return {year{t.wYear}/t.wMonth/t.wDay, t.wHour * 3600 + t.wMinute * 60 + t.wSecond};
}

class App {
public:
    int run(int initialCommand);

private:
    HINSTANCE instance = GetModuleHandleW(nullptr);
    HWND host = nullptr, widget = nullptr;
    UINT taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    NOTIFYICONDATAW icon{};
    bool hasIcon = false, moving = false, dragging = false, quitting = false;
    POINT dragOffset{};
    const std::filesystem::path directory = dataDirectory();
    const std::filesystem::path settings = directory / L"settings.json";
    Profile profile;
    Calendar calendar = Calendar::builtin();
    Dialogs dialogs{profile, calendar, directory};
    Card card;

    void load();
    void persist();
    bool makeWidget();
    void updateCard();
    void mount();
    void stopMoving(bool save);
    void command(int id);
    void trayMenu();
    void addIcon();
    void notify(const wchar_t* message);
    LRESULT handleHost(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT handleWidget(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK hostProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK widgetProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
};

void App::notify(const wchar_t* message)
{
    auto balloon = icon;
    balloon.uFlags = NIF_INFO;
    balloon.dwInfoFlags = NIIF_INFO;
    lstrcpynW(balloon.szInfoTitle, L"盼头", ARRAYSIZE(balloon.szInfoTitle));
    lstrcpynW(balloon.szInfo, message, ARRAYSIZE(balloon.szInfo));
    if (!hasIcon || !Shell_NotifyIconW(NIM_MODIFY, &balloon))
        MessageBoxW(host, message, L"盼头", MB_OK | MB_ICONINFORMATION);
}

void App::load()
{
    std::error_code ec;
    bool existing = std::filesystem::exists(settings, ec);
    if (auto stored = loadProfile(settings)) {
        profile = *stored;
        if (!startup::refresh())
            notify(L"自启动路径更新失败，请在设置中检查。");
    } else if (existing || ec) {
        if (existing) {
            auto backup = directory / L"settings.invalid.json";
            std::filesystem::copy_file(settings, backup,
                                       std::filesystem::copy_options::skip_existing, ec);
        }
        notify(L"无法读取设置，暂用默认值。请检查本地配置和年假余额。");
    } else if (!saveProfile(settings, profile)) {
        notify(L"无法保存首次设置。请检查本地目录权限。");
    } else if (!startup::setEnabled(true)) {
        notify(L"自动启动未开启。请检查系统策略或将程序移至更短的路径。");
    } else if (hasIcon) {
        notify(L"已开启登录自启。右击托盘的太阳图标可以移动挂件、调整设置或退出。");
    }
    if (!loadUpdates(directory / "calendars", calendar))
        notify(L"部分导入日历不可用，继续使用已验证的本地数据。");
}

void App::persist()
{
    if (!saveProfile(settings, profile))
        notify(L"无法保存挂件位置或显示状态。请检查本地目录权限。");
}

bool App::makeWidget()
{
    if (widget && IsWindow(widget))
        return true;
    RECT r = desktop::bounds(profile.position);
    return CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, CARD_CLASS, L"盼头",
                            WS_POPUP, r.left, r.top, r.right - r.left, r.bottom - r.top,
                            nullptr, nullptr, instance, this) != nullptr;
}

void App::updateCard()
{
    if (!widget || !profile.visible)
        return;
    Card next = makeCard(calendar, profile, localNow(), moving);
    if (next == card)
        return;
    card = std::move(next);
    InvalidateRect(widget, nullptr, FALSE);
}

void App::mount()
{
    if (quitting || moving || !profile.visible || !makeWidget())
        return;
    updateCard();
    desktop::attach(widget, desktop::bounds(profile.position));
}

void App::stopMoving(bool save)
{
    if (!moving)
        return;
    KillTimer(host, EditTimeout);
    moving = dragging = false;
    if (GetCapture() == widget)
        ReleaseCapture();
    RECT r{};
    if (save && widget && GetWindowRect(widget, &r)) {
        profile.position = Position{r.left, r.top};
        persist();
    }
    mount();
}

void App::command(int id)
{
    if (dialogs.active && IsWindow(dialogs.active)) {
        if (id == CMD_QUIT) {
            PostMessageW(dialogs.active, WM_COMMAND, IDCANCEL, 0);
            PostMessageW(host, WM_COMMAND, CMD_QUIT, 0);
        } else {
            SetForegroundWindow(dialogs.active);
        }
        return;
    }
    switch (id) {
    case CMD_HIDE:
        stopMoving(false);
        profile.visible = false;
        if (widget)
            ShowWindow(widget, SW_HIDE);
        persist();
        break;
    case CMD_RESET:
    case CMD_SHOW:
        stopMoving(false);
        if (id == CMD_RESET)
            profile.position.reset();
        profile.visible = true;
        mount();
        persist();
        break;
    case CMD_MOVE:
        if (moving) {
            stopMoving(true);
            break;
        }
        if (!profile.visible) {
            profile.visible = true;
            persist();
        }
        if (!makeWidget())
            break;
        moving = true;
        desktop::detachForEditing(widget, desktop::bounds(profile.position));
        SetTimer(host, EditTimeout, 60000, nullptr);
        updateCard();
        break;
    case CMD_SETTINGS:
    case CMD_HOLIDAYS:
        stopMoving(false);
        if (id == CMD_SETTINGS)
            dialogs.settings(host);
        else
            dialogs.holidays(host);
        updateCard();
        break;
    case CMD_QUIT:
        quitting = true;
        Shell_NotifyIconW(NIM_DELETE, &icon);
        if (widget)
            DestroyWindow(widget);
        DestroyWindow(host);
        break;
    }
}

void App::addIcon()
{
    icon.cbSize = sizeof(icon);
    icon.hWnd = host;
    icon.uID = 1;
    icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    icon.uCallbackMessage = TrayEvent;
    icon.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_PANTOU));
    lstrcpynW(icon.szTip, L"盼头 · 单击显示或隐藏，右击打开菜单", ARRAYSIZE(icon.szTip));
    hasIcon = Shell_NotifyIconW(NIM_ADD, &icon) || Shell_NotifyIconW(NIM_MODIFY, &icon);
}

void App::trayMenu()
{
    if (dialogs.active) {
        SetForegroundWindow(dialogs.active);
        return;
    }
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, profile.visible ? CMD_HIDE : CMD_SHOW,
                profile.visible ? L"隐藏挂件" : L"显示挂件");
    AppendMenuW(menu, MF_STRING, CMD_MOVE, moving ? L"完成移动" : L"移动位置…");
    AppendMenuW(menu, MF_STRING, CMD_RESET, L"重置位置到右上角");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, CMD_HOLIDAYS, L"放假安排…");
    AppendMenuW(menu, MF_STRING, CMD_SETTINGS, L"设置…");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, CMD_QUIT, L"退出盼头");
    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(host);
    int id = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
                            pt.x, pt.y, 0, host, nullptr);
    DestroyMenu(menu);
    PostMessageW(host, WM_NULL, 0, 0);
    if (id)
        PostMessageW(host, WM_COMMAND, id, 0);
}

LRESULT App::handleHost(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (taskbarCreated && msg == taskbarCreated) {
        addIcon();
        PostMessageW(hwnd, Remount, 0, 0);
        return 0;
    }
    switch (msg) {
    case WM_TIMER:
        if (wp == Tick && profile.visible && !dragging)
            updateCard();
        if (wp == Recovery) {
            if (!hasIcon)
                addIcon();
            if (profile.visible && !moving && !desktop::healthy(widget))
                mount();
        }
        if (wp == EditTimeout)
            stopMoving(false);
        return 0;
    case WM_COMMAND:
        command(LOWORD(wp));
        return 0;
    case TrayEvent:
        if (lp == WM_RBUTTONUP || lp == WM_CONTEXTMENU)
            trayMenu();
        else if (lp == WM_LBUTTONUP || lp == NIN_SELECT || lp == NIN_KEYSELECT)
            command(profile.visible ? CMD_HIDE : CMD_SHOW);
        return 0;
    case WM_SETTINGCHANGE:
        if (wp != SPI_SETWORKAREA)
            break;
        [[fallthrough]];
    case WM_DISPLAYCHANGE:
        PostMessageW(hwnd, Remount, 0, 0);
        return 0;
    case Remount:
        if (moving)
            stopMoving(false);
        else
            mount();
        return 0;
    case WM_TIMECHANGE:
    case WM_POWERBROADCAST:
        updateCard();
        return TRUE;
    case WM_CLOSE:
        command(CMD_QUIT);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT App::handleWidget(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_LBUTTONDOWN:
        if (moving) {
            RECT r{};
            GetWindowRect(hwnd, &r);
            GetCursorPos(&dragOffset);
            dragOffset.x -= r.left;
            dragOffset.y -= r.top;
            dragging = true;
            SetCapture(hwnd);
        }
        return 0;
    case WM_MOUSEMOVE:
        if (dragging) {
            POINT p{};
            GetCursorPos(&p);
            desktop::move(hwnd, desktop::bounds(Position{p.x - dragOffset.x, p.y - dragOffset.y}));
        }
        return 0;
    case WM_LBUTTONUP:
        if (dragging)
            stopMoving(true);
        return 0;
    case WM_CAPTURECHANGED:
        if (dragging)
            stopMoving(false);
        return 0;
    case WM_RBUTTONUP:
        if (moving)
            stopMoving(false);
        else
            PostMessageW(host, TrayEvent, 0, WM_RBUTTONUP);
        return 0;
    case WM_DPICHANGED:
        if (!moving)
            PostMessageW(host, Remount, 0, 0);
        return 0;
    case WM_SIZE: {
        const int w = LOWORD(lp), h = HIWORD(lp), arc = MulDiv(40, w, desktop::Width);
        auto region = CreateRoundRectRgn(0, 0, w+1, h+1, arc, arc);
        if (region && !SetWindowRgn(hwnd, region, TRUE))
            DeleteObject(region);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PRINTCLIENT: {
        RECT r{};
        GetClientRect(hwnd, &r);
        render(reinterpret_cast<HDC>(wp), r.right, r.bottom, card);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);
        RECT r{};
        GetClientRect(hwnd, &r);
        render(dc, r.right, r.bottom, card);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_CLOSE:
        // A shell-initiated close must not persist a user's choice to hide.
        // The controller recreates a missing visible card on the next check.
        DestroyWindow(hwnd);
        return 0;
    case WM_NCDESTROY:
        // Explorer can destroy the child during a shell restart. The separate
        // hidden controller owns the timers, tray registration and app lifetime.
        if (widget == hwnd) {
            widget = nullptr;
            dragging = moving = false;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK App::hostProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_NCCREATE) {
        auto* app = static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        app->host = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    return app ? app->handleHost(hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK App::widgetProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_NCCREATE) {
        auto* app = static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        app->widget = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    return app ? app->handleWidget(hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

int App::run(int initialCommand)
{
    if (directory.empty())
        return 2;
    WNDCLASSW cls{};
    cls.hInstance = instance;
    cls.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_PANTOU));
    cls.lpszClassName = HOST_CLASS;
    cls.lpfnWndProc = hostProc;
    if (!RegisterClassW(&cls))
        return 3;
    cls.lpszClassName = CARD_CLASS;
    cls.lpfnWndProc = widgetProc;
    cls.hCursor = LoadCursorW(nullptr, IDC_SIZEALL);
    if (!RegisterClassW(&cls))
        return 4;
    // A hidden top-level window receives TaskbarCreated, unlike HWND_MESSAGE.
    if (!CreateWindowExW(WS_EX_TOOLWINDOW, HOST_CLASS, L"盼头", WS_POPUP,
                         0, 0, 0, 0, nullptr, nullptr, instance, this))
        return 5;
    addIcon();
    load();
    mount();
    SetTimer(host, Tick, 1000, nullptr);
    SetTimer(host, Recovery, 5000, nullptr);
    if (initialCommand)
        PostMessageW(host, WM_COMMAND, initialCommand, 0);

    MSG msg{};
    BOOL received;
    while ((received = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return received < 0 ? 6 : 0;
}

int launch(const wchar_t* args)
{
    const int cmd = !wcscmp(args, L"--settings") ? CMD_SETTINGS
                  : !wcscmp(args, L"--reset") ? CMD_RESET
                  : !wcscmp(args, L"--quit") ? CMD_QUIT : 0;
    HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\Pantou.Desktop.1");
    if (!mutex)
        return 1;
    const bool another = GetLastError() == ERROR_ALREADY_EXISTS;
    if (another || cmd == CMD_QUIT) {
        if (another) {
            for (int i = 0; i < 40; ++i) {
                if (HWND owner = FindWindowW(HOST_CLASS, nullptr)) {
                    PostMessageW(owner, WM_COMMAND, cmd ? cmd : CMD_SHOW, 0);
                    break;
                }
                Sleep(50);
            }
        }
        CloseHandle(mutex);
        return 0;
    }
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token{};
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
        CloseHandle(mutex);
        return 7;
    }
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int result = App{}.run(cmd);
    if (SUCCEEDED(com))
        CoUninitialize();
    Gdiplus::GdiplusShutdown(token);
    CloseHandle(mutex);
    return result;
}

}  // namespace
}  // namespace pantou

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR args, int)
{
    int status = pantou::launch(args);
    if (status != 0)
        MessageBoxW(nullptr, L"启动失败。请检查当前用户的本地目录权限和系统组件。",
                    L"盼头", MB_OK | MB_ICONERROR);
    return status;
}
