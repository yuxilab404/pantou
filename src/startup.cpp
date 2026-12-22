// Adapted from 1125wei/desktop-widget/src/AutoStart.cpp (MIT).
// Native registry calls replace QSettings, with full command verification.
#include "startup.h"
#include "resource.h"

#include <windows.h>
#include <shlobj.h>

namespace pantou {

std::filesystem::path dataDirectory()
{
    PWSTR raw = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw)))
        return {};
    std::filesystem::path path(raw);
    CoTaskMemFree(raw);
    return path / L"Pantou";
}

namespace startup {
namespace {

std::wstring command()
{
    wchar_t text[1024]{};
    DWORD size = sizeof(text);
    if (RegGetValueW(HKEY_CURRENT_USER, RUN_KEY, RUN_VALUE, RRF_RT_REG_SZ,
                     nullptr, text, &size) != ERROR_SUCCESS)
        return {};
    return text;
}

std::wstring wanted()
{
    wchar_t path[MAX_PATH]{};
    DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (n == 0 || n + 2 >= MAX_PATH)
        return {};
    return std::wstring(L"\"") + path + L"\"";
}

}  // namespace

bool enabled() { return !command().empty(); }

bool setEnabled(bool on)
{
    const auto value = on ? wanted() : std::wstring{};
    if (on && value.empty())
        return false;
    LONG result;
    if (on) {
        result = RegSetKeyValueW(HKEY_CURRENT_USER, RUN_KEY, RUN_VALUE, REG_SZ,
                                  value.c_str(), DWORD((value.size() + 1) * sizeof(wchar_t)));
    } else {
        result = RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN_KEY, RUN_VALUE);
    }
    return (result == ERROR_SUCCESS || (!on && result == ERROR_FILE_NOT_FOUND))
        && command() == value;
}

bool refresh()
{
    const auto existing = command();
    return existing.empty() || existing == wanted() || setEnabled(true);
}

}  // namespace startup
}  // namespace pantou
