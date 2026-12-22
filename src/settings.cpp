#include "settings.h"
#include "resource.h"
#include "startup.h"

#include <algorithm>
#include <commdlg.h>

namespace pantou {
namespace {

using std::to_wstring;

void warn(HWND window, const wchar_t* text)
{
    MessageBoxW(window, text, L"盼头", MB_OK | MB_ICONWARNING);
}

std::wstring getText(HWND window, int id)
{
    wchar_t buf[64]{};
    GetDlgItemTextW(window, id, buf, 64);
    return buf;
}

void coverage(HWND window, const Calendar& calendar)
{
    auto text = L"离线日历  " + to_wstring(calendar.firstYear()) + L" – "
              + to_wstring(calendar.lastYear()) + L" 年";
    SetDlgItemTextW(window, IDC_COVERAGE, text.c_str());
}

std::wstring dates(const Schedule& schedule)
{
    std::wstring lines;
    for (const auto& h : schedule.holidays) {
        if (!lines.empty())
            lines += L"\r\n";
        lines += h.name + L"    ";
        if (yearOf(h.start) < schedule.year)
            lines += L"上年 ";
        lines += shortDate(h.start);
        if (h.start != h.end)
            lines += L" – " + shortDate(h.end);
        lines += L"    共 " + to_wstring((h.end - h.start).count() + 1) + L" 天";
        if (!h.makeup.empty()) {
            lines += L"\r\n    补班";
            for (auto d : h.makeup)
                lines += (yearOf(d) < schedule.year ? L"  上年 " : L"  ") + shortDate(d);
        }
    }
    return lines;
}

void showYear(HWND window, const Calendar& calendar, int year)
{
    const Schedule* s = calendar.schedule(year);
    auto text = s ? dates(*s) : L"尚未收录本年度放假安排。";
    SetDlgItemTextW(window, IDC_DATES, text.c_str());
}

void fillYears(HWND window, const Calendar& calendar, int selected)
{
    auto combo = GetDlgItem(window, IDC_YEAR);
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    for (int y = calendar.firstYear(); y <= calendar.lastYear(); ++y) {
        const auto label = to_wstring(y) + L" 年";
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
    }
    selected = std::clamp(selected, calendar.firstYear(), calendar.lastYear());
    SendMessageW(combo, CB_SETCURSEL, selected - calendar.firstYear(), 0);
    showYear(window, calendar, selected);
    auto hint = L"可导入 " + to_wstring(calendar.lastYear() + 1)
              + L" 年 holiday-cn JSON。请先核对国务院通知，文件仅做格式检查。";
    SetDlgItemTextW(window, IDC_HINT, hint.c_str());
}

void importFile(HWND window, Dialogs& data)
{
    wchar_t path[4096]{};
    OPENFILENAMEW file{};
    file.lStructSize = sizeof(file);
    file.hwndOwner = window;
    file.lpstrFilter = L"年度日历 (*.json)\0*.json\0";
    file.lpstrTitle = L"选择已核对的 holiday-cn 年度文件";
    file.lpstrFile = path;
    file.nMaxFile = 4096;
    file.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_DONTADDTORECENT;
    if (!GetOpenFileNameW(&file))
        return;
    switch (importUpdate(data.directory / "calendars", path, data.calendar)) {
    case ImportResult::Ok:
        fillYears(window, data.calendar, data.calendar.lastYear());
        SetDlgItemTextW(window, IDC_HINT, L"导入成功，已保存在本机并立即生效。");
        break;
    case ImportResult::OutOfSequence:
        warn(window, L"请按顺序导入下一年度。已收录的年份不会被覆盖。");
        break;
    case ImportResult::Invalid:
        warn(window, L"文件无法读取、格式不正确或与已有数据冲突。保留原日历。");
        break;
    case ImportResult::WriteFailed:
        warn(window, L"未能保存到本地，保留原日历。请检查磁盘空间和目录权限。");
        break;
    }
}

INT_PTR CALLBACK holidayProc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    auto* data = reinterpret_cast<Dialogs*>(GetWindowLongPtrW(hwnd, DWLP_USER));
    if (message == WM_INITDIALOG) {
        data = reinterpret_cast<Dialogs*>(lp);
        SetWindowLongPtrW(hwnd, DWLP_USER, lp);
        data->active = hwnd;
        SYSTEMTIME now{};
        GetLocalTime(&now);
        fillYears(hwnd, data->calendar, now.wYear);
        return TRUE;
    }
    if (message != WM_COMMAND || !data)
        return FALSE;
    switch (LOWORD(wp)) {
    case IDC_YEAR:
        if (HIWORD(wp) == CBN_SELCHANGE) {
            int idx = int(SendDlgItemMessageW(hwnd, IDC_YEAR, CB_GETCURSEL, 0, 0));
            showYear(hwnd, data->calendar, data->calendar.firstYear() + idx);
        }
        return TRUE;
    case IDC_IMPORT:
        importFile(hwnd, *data);
        return TRUE;
    case IDOK:
    case IDCANCEL:
        EndDialog(hwnd, LOWORD(wp));
        return TRUE;
    }
    return FALSE;
}

struct Edit {
    Dialogs& dialogs;
    std::vector<int> undo;
    bool changing = false;

    void putBalance(HWND hwnd, int n)
    {
        changing = true;
        SetDlgItemTextW(hwnd, IDC_LEAVE, balanceText(n).c_str());
        changing = false;
        EnableWindow(GetDlgItem(hwnd, IDC_UNDO), !undo.empty());
    }

    void deduct(HWND hwnd, int count)
    {
        auto current = parseBalance(getText(hwnd, IDC_LEAVE));
        if (!current || *current < count) {
            warn(hwnd, L"请检查年假余额，扣除后不能小于 0 天。");
            return;
        }
        undo.push_back(*current);
        putBalance(hwnd, *current - count);
    }

    void apply(HWND hwnd)
    {
        auto end = parseTime(getText(hwnd, IDC_END));
        if (!end) {
            warn(hwnd, L"请输入有效的下班时间，例如 17:30。");
            SetFocus(GetDlgItem(hwnd, IDC_END));
            return;
        }
        auto balance = parseBalance(getText(hwnd, IDC_LEAVE));
        if (!balance) {
            warn(hwnd, L"年假余额应为 0 到 365 天的整数或半天，例如 4.5。");
            SetFocus(GetDlgItem(hwnd, IDC_LEAVE));
            return;
        }
        Profile next = dialogs.profile;
        next.endMinutes = *end;
        next.halfDays = *balance;
        next.workWeek = 0;
        for (int i = 0; i < 7; ++i)
            if (IsDlgButtonChecked(hwnd, IDC_MONDAY + i) == BST_CHECKED)
                next.workWeek |= 1 << i;
        if (next.workWeek == 0 || next.workWeek == 127) {
            warn(hwnd, L"请保留至少一个工作日和一个周休日。");
            return;
        }
        const bool enable = IsDlgButtonChecked(hwnd, IDC_STARTUP) == BST_CHECKED;
        const bool before = startup::enabled();
        if (before != enable && !startup::setEnabled(enable)) {
            warn(hwnd, L"无法更改自启动。请检查目录长度或系统策略，其他设置尚未保存。");
            return;
        }
        if (!saveProfile(dialogs.directory / L"settings.json", next)) {
            if (before != enable && !startup::setEnabled(before))
                warn(hwnd, L"设置未保存，且无法还原自启动选项。请重新检查。");
            else
                warn(hwnd, L"设置未保存。请检查磁盘空间和目录权限。");
            return;
        }
        dialogs.profile = next;
        EndDialog(hwnd, IDOK);
    }
};

INT_PTR CALLBACK settingsProc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    auto* state = reinterpret_cast<Edit*>(GetWindowLongPtrW(hwnd, DWLP_USER));
    if (message == WM_INITDIALOG) {
        state = reinterpret_cast<Edit*>(lp);
        SetWindowLongPtrW(hwnd, DWLP_USER, lp);
        state->dialogs.active = hwnd;
        const auto& p = state->dialogs.profile;
        auto end = timeText(60 * p.endMinutes).substr(0, 5);
        SetDlgItemTextW(hwnd, IDC_END, end.c_str());
        for (int i = 0; i < 7; ++i)
            CheckDlgButton(hwnd, IDC_MONDAY + i, p.workWeek & (1 << i) ? BST_CHECKED : BST_UNCHECKED);
        state->putBalance(hwnd, p.halfDays);
        CheckDlgButton(hwnd, IDC_STARTUP, startup::enabled() ? BST_CHECKED : BST_UNCHECKED);
        coverage(hwnd, state->dialogs.calendar);
        return TRUE;
    }
    if (!state || message != WM_COMMAND)
        return FALSE;
    switch (LOWORD(wp)) {
    case IDC_LEAVE:
        if (HIWORD(wp) == EN_CHANGE && !state->changing) {
            state->undo.clear();
            EnableWindow(GetDlgItem(hwnd, IDC_UNDO), FALSE);
        }
        return TRUE;
    case IDC_HALF:
    case IDC_WHOLE:
        state->deduct(hwnd, LOWORD(wp) == IDC_HALF ? 1 : 2);
        return TRUE;
    case IDC_UNDO:
        if (!state->undo.empty()) {
            int previous = state->undo.back();
            state->undo.pop_back();
            state->putBalance(hwnd, previous);
        }
        return TRUE;
    case IDC_CALENDAR:
        state->dialogs.holidays(hwnd);
        coverage(hwnd, state->dialogs.calendar);
        return TRUE;
    case IDOK:
        state->apply(hwnd);
        return TRUE;
    case IDCANCEL:
        EndDialog(hwnd, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

}  // namespace

void Dialogs::settings(HWND owner)
{
    Edit edit{*this, {}};
    if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_SETTINGS), owner,
                        settingsProc, reinterpret_cast<LPARAM>(&edit)) == -1)
        warn(owner, L"无法打开设置窗口。");
    active = nullptr;
}

void Dialogs::holidays(HWND owner)
{
    HWND previous = active;
    if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_HOLIDAYS), owner,
                        holidayProc, reinterpret_cast<LPARAM>(this)) == -1)
        warn(owner, L"无法打开放假安排。");
    active = previous;
}

}  // namespace pantou
