// Run only on a disposable Windows runner/user. This exercises the real executable,
// dialog controls, HKCU Run entry and per-user profile. Never use a live profile.
#include "resource.h"
#include <windows.h>
#include <psapi.h>
#include <shlobj.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace {

#define REQUIRE(condition) do { if (!(condition)) throw std::runtime_error( \
    std::string("line ") + std::to_string(__LINE__) + ": " #condition); } while (false)

template<class Predicate>
void waitFor(const char* what, Predicate predicate)
{
    auto deadline = GetTickCount64() + 12000;
    do {
        if (predicate())
            return;
        Sleep(50);
    } while (GetTickCount64() < deadline);
    throw std::runtime_error(std::string("Timed out: ") + what);
}

struct Process {
    PROCESS_INFORMATION pi{};

    void start(const fs::path& exe, const std::wstring& args = L"")
    {
        STARTUPINFOW startInfo{};
        startInfo.cb = sizeof(startInfo);
        std::wstring command = L"\"" + exe.wstring() + L"\" " + args;
        REQUIRE(CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr,
                               FALSE, 0, nullptr, nullptr, &startInfo, &pi));
        CloseHandle(pi.hThread);
    }

    void finish()
    {
        REQUIRE(WaitForSingleObject(pi.hProcess, 15000) == WAIT_OBJECT_0);
        DWORD code = 0;
        REQUIRE(GetExitCodeProcess(pi.hProcess, &code));
        REQUIRE(code == 0);
        CloseHandle(pi.hProcess);
        pi = {};
    }

    ~Process()
    {
        if (pi.hProcess) {
            if (WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT)
                TerminateProcess(pi.hProcess, 1);
            CloseHandle(pi.hProcess);
        }
    }
};

bool owned(HWND hwnd, DWORD pid)
{
    DWORD actual = 0;
    GetWindowThreadProcessId(hwnd, &actual);
    return hwnd && actual == pid;
}

HWND findWidget(DWORD pid)
{
    struct Match { DWORD pid; HWND hwnd; } match{pid, nullptr};
    EnumWindows([](HWND top, LPARAM param) -> BOOL {
        auto& m = *reinterpret_cast<Match*>(param);
        wchar_t name[128]{};
        GetClassNameW(top, name, 128);
        if (!wcscmp(name, CARD_CLASS) && owned(top, m.pid))
            m.hwnd = top;
        else if (!wcscmp(name, L"Progman") || !wcscmp(name, L"WorkerW")) {
            HWND candidate = FindWindowExW(top, nullptr, CARD_CLASS, nullptr);
            if (owned(candidate, m.pid))
                m.hwnd = candidate;
        }
        return !m.hwnd;
    }, reinterpret_cast<LPARAM>(&match));
    return match.hwnd;
}

HWND controller(const Process& app)
{
    HWND hwnd = nullptr;
    waitFor("hidden controller", [&] {
        hwnd = FindWindowW(HOST_CLASS, nullptr);
        return owned(hwnd, app.pi.dwProcessId);
    });
    return hwnd;
}

HWND dialog(const Process& app, const wchar_t* title)
{
    HWND hwnd = nullptr;
    waitFor("Chinese dialog", [&] {
        hwnd = FindWindowW(L"#32770", title);
        return owned(hwnd, app.pi.dwProcessId) && IsWindowVisible(hwnd);
    });
    return hwnd;
}

void post(HWND hwnd, int id)
{
    REQUIRE(PostMessageW(hwnd, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), 0));
}

LRESULT send(HWND hwnd, UINT msg, WPARAM wp = 0, LPARAM lp = 0)
{
    DWORD_PTR value{};
    REQUIRE(hwnd && SendMessageTimeoutW(hwnd, msg, wp, lp, SMTO_ABORTIFHUNG | SMTO_BLOCK,
                                       5000, &value));
    return LRESULT(value);
}

std::wstring text(HWND parent, int id)
{
    wchar_t value[2048]{};
    send(GetDlgItem(parent, id), WM_GETTEXT, 2048, reinterpret_cast<LPARAM>(value));
    return value;
}

std::wstring startupCommand()
{
    wchar_t cmd[1024]{};
    DWORD size = sizeof(cmd);
    LONG result = RegGetValueW(HKEY_CURRENT_USER, RUN_KEY, RUN_VALUE, RRF_RT_REG_SZ,
                               nullptr, cmd, &size);
    if (result == ERROR_FILE_NOT_FOUND || result == ERROR_PATH_NOT_FOUND)
        return {};
    REQUIRE(result == ERROR_SUCCESS && cmd[0]);
    return cmd;
}

std::string content(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

bool normal(HWND widget)
{
    RECT rc{};
    return widget && IsWindowVisible(widget)
        && !(GetWindowLongPtrW(widget, GWL_EXSTYLE) & WS_EX_TOPMOST)
        && GetWindowRect(widget, &rc) && rc.right > rc.left && rc.bottom > rc.top
        && MonitorFromRect(&rc, MONITOR_DEFAULTTONULL);
}

void sampleResources(HANDLE process)
{
    auto cpu = [&] {
        FILETIME created{}, exited{}, kernel{}, user{};
        REQUIRE(GetProcessTimes(process, &created, &exited, &kernel, &user));
        auto units = [](FILETIME t) { return (ULONGLONG(t.dwHighDateTime) << 32) + t.dwLowDateTime; };
        return units(kernel) + units(user);
    };
    auto start = GetTickCount64(), before = cpu();
    DWORD objects = GetGuiResources(process, GR_GDIOBJECTS);
    Sleep(5500);
    auto after = cpu(), elapsed = GetTickCount64() - start;
    PROCESS_MEMORY_COUNTERS_EX memory{};
    REQUIRE(GetProcessMemoryInfo(process, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),
                                 sizeof(memory)));
    std::cout << "Idle sample: wall=" << elapsed << " ms, process CPU="
              << (after-before)/10000.0 << " ms, working set=" << memory.WorkingSetSize / 1024
              << " KiB, private=" << memory.PrivateUsage / 1024 << " KiB, GDI="
              << objects << " -> " << GetGuiResources(process, GR_GDIOBJECTS) << std::endl;
}

void exercise(const fs::path& exe, const fs::path& settings)
{
    Process app;
    app.start(exe);
    HWND host = controller(app);
    HWND widget = nullptr;
    waitFor("visible non-topmost widget", [&] {
        widget = findWidget(app.pi.dwProcessId);
        return normal(widget);
    });
    auto wanted = L"\"" + exe.wstring() + L"\"";
    REQUIRE(startupCommand() == wanted);
    REQUIRE(content(settings).find("\"halfDays\": 10") != std::string::npos);
    wchar_t parent[128]{};
    if (GetParent(widget))
        GetClassNameW(GetParent(widget), parent, 128);
    std::cout << "First launch, default profile and quoted autostart passed. Layer: "
              << (!wcscmp(parent, L"WorkerW") ? "WorkerW" :
                  !wcscmp(parent, L"Progman") ? "Progman" : "non-topmost fallback") << std::endl;
    post(host, CMD_HIDE);
    waitFor("hide", [&] { return !IsWindowVisible(widget); });
    Process second;
    second.start(exe);
    second.finish();
    waitFor("single instance re-show", [&] { return normal(widget); });
    REQUIRE(controller(app) == host);
    std::cout << "Single instance and hide/show passed" << std::endl;

    post(host, CMD_MOVE);
    waitFor("move mode", [&] { return !GetParent(widget)
        && (GetWindowLongPtrW(widget, GWL_EXSTYLE) & WS_EX_TOPMOST); });
    RECT old{};
    REQUIRE(GetWindowRect(widget, &old));
    LONG left = old.left > 100 ? old.left - 70 : old.left;
    REQUIRE(SetWindowPos(widget, nullptr, left, old.top + 5, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE));
    post(host, CMD_MOVE);
    waitFor("remount", [&] { return normal(widget)
        && content(settings).find("\"x\":") != std::string::npos; });
    const auto taskbar = RegisterWindowMessageW(L"TaskbarCreated");
    REQUIRE(taskbar);
    send(host, taskbar);
    send(host, WM_NULL);
    REQUIRE(normal(findWidget(app.pi.dwProcessId)));
    REQUIRE(PostMessageW(widget, WM_CLOSE, 0, 0));
    waitFor("child window removed", [&] { return !IsWindow(widget); });
    waitFor("recreation by independent controller", [&] {
        widget = findWidget(app.pi.dwProcessId);
        return normal(widget);
    });
    std::cout << "Move, save, simulated TaskbarCreated and lost-window recovery passed" << std::endl;

    second.start(exe, L"--settings");
    second.finish();
    auto panel = dialog(app, L"盼头设置");
    REQUIRE(text(panel, IDC_END) == L"17:30" && text(panel, IDC_LEAVE) == L"5");
    REQUIRE(send(GetDlgItem(panel, IDC_STARTUP), BM_GETCHECK) == BST_CHECKED);
    send(GetDlgItem(panel, IDC_HALF), BM_CLICK);
    REQUIRE(text(panel, IDC_LEAVE) == L"4.5");
    send(GetDlgItem(panel, IDC_WHOLE), BM_CLICK);
    REQUIRE(text(panel, IDC_LEAVE) == L"3.5");
    send(GetDlgItem(panel, IDC_UNDO), BM_CLICK);
    REQUIRE(text(panel, IDC_LEAVE) == L"4.5");
    send(GetDlgItem(panel, IDC_STARTUP), BM_CLICK);
    send(GetDlgItem(panel, IDC_END), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L"18:45"));
    post(panel, IDC_CALENDAR);
    auto dates = dialog(app, L"盼头 · 放假安排");
    auto list = text(dates, IDC_DATES);
    REQUIRE(list.find(L"春节") != std::wstring::npos);
    REQUIRE(list.find(L"补班") != std::wstring::npos);
    post(dates, IDOK);
    waitFor("holiday list closed", [&] { return !IsWindow(dates); });
    post(panel, IDOK);
    waitFor("settings saved", [&] { return !IsWindow(panel); });
    REQUIRE(startupCommand().empty());
    REQUIRE(content(settings).find("\"halfDays\": 9") != std::string::npos);
    std::cout << "Calendar UI, half-day, whole-day, undo, time and disabling autostart passed" << std::endl;
    post(host, CMD_QUIT);
    app.finish();

    app.start(exe);
    host = controller(app);
    waitFor("restored position", [&] {
        widget = findWidget(app.pi.dwProcessId);
        RECT now{};
        return normal(widget) && GetWindowRect(widget, &now) && now.left == left;
    });
    post(host, CMD_SETTINGS);
    panel = dialog(app, L"盼头设置");
    REQUIRE(text(panel, IDC_LEAVE) == L"4.5" && text(panel, IDC_END) == L"18:45");
    REQUIRE(send(GetDlgItem(panel, IDC_STARTUP), BM_GETCHECK) == BST_UNCHECKED);
    post(panel, IDCANCEL);
    waitFor("settings closed", [&] { return !IsWindow(panel); });
    post(host, CMD_RESET);
    waitFor("reset position", [&] {
        return content(settings).find("\"position\": null") != std::string::npos;
    });
    REQUIRE(normal(widget));
    sampleResources(app.pi.hProcess);
    second.start(exe, L"--quit");
    second.finish();
    app.finish();
    REQUIRE(startupCommand().empty());
    auto damaged = content(settings);
    auto pos = damaged.find("\"position\": null");
    REQUIRE(pos != std::string::npos);
    damaged.replace(pos, 16, R"("position": {"x": 999999, "y": -999999})");
    std::ofstream(settings, std::ios::binary) << damaged;
    app.start(exe);
    host = controller(app);
    waitFor("offscreen recovery", [&] { return normal(findWidget(app.pi.dwProcessId)); });
    REQUIRE(startupCommand().empty());
    post(host, CMD_QUIT);
    app.finish();
    std::cout << "Restart, persistence, offscreen recovery, reset and clean exit passed" << std::endl;
}

}  // namespace

int wmain(int argc, wchar_t** argv)
{
    try {
        wchar_t flag[8]{};
        REQUIRE(argc == 2 && GetEnvironmentVariableW(L"PANTOU_DISPOSABLE_PROFILE", flag, 8) == 1);
        REQUIRE(flag[0] == L'1');
        const auto exe = fs::absolute(argv[1]).lexically_normal();
        REQUIRE(fs::is_regular_file(exe));
        wchar_t local[MAX_PATH]{};
        REQUIRE(SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, local)));
        auto folder = fs::path(local) / L"Pantou";
        REQUIRE(!fs::exists(folder) && startupCommand().empty() && !FindWindowW(HOST_CLASS, nullptr));
        exercise(exe, folder / "settings.json");
        fs::remove(folder / "settings.json");
        fs::remove(folder);
        std::cout << "Portable ZIP smoke passed" << std::endl;
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << std::endl;
        return 1;
    }
}
