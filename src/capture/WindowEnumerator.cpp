#include "WindowEnumerator.h"

#include <Windows.h>
#include <dwmapi.h>

#include <algorithm>
#include <array>

namespace uvr::capture {
namespace {

bool isCapturableWindow(HWND hwnd) {
    if (!IsWindowVisible(hwnd)) {
        return false;
    }
    if (GetAncestor(hwnd, GA_ROOT) != hwnd) {
        return false;
    }

    const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if ((exStyle & WS_EX_TOOLWINDOW) != 0) {
        return false;
    }

    // Filter out DWM-cloaked UWP / background virtual-desktop windows.
    BOOL cloaked = FALSE;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked) {
        return false;
    }

    // Filter out tiny non-interactive helper windows (e.g., 14x14 monitor/tray stubs).
    RECT rc{};
    if (!GetWindowRect(hwnd, &rc) || (rc.right - rc.left) < 32 || (rc.bottom - rc.top) < 32) {
        return false;
    }

    return GetWindowTextLengthW(hwnd) > 0;
}

std::wstring queryExecutableName(HWND hwnd) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0) {
        return {};
    }

    // PROCESS_QUERY_LIMITED_INFORMATION works on elevated/packaged apps where PROCESS_VM_READ fails.
    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!proc) {
        return {};
    }

    std::array<wchar_t, 1024> buf{};
    DWORD len = static_cast<DWORD>(buf.size());
    std::wstring result;
    if (QueryFullProcessImageNameW(proc, 0, buf.data(), &len) && len > 0) {
        std::wstring fullPath(buf.data(), len);
        const size_t slash = fullPath.find_last_of(L"\\/");
        result = (slash != std::wstring::npos) ? fullPath.substr(slash + 1) : fullPath;
    }
    CloseHandle(proc);
    return result;
}

BOOL CALLBACK enumWindowsProc(HWND hwnd, LPARAM lParam) {
    auto* list = reinterpret_cast<std::vector<WindowInfo>*>(lParam);
    if (!list || !isCapturableWindow(hwnd)) {
        return TRUE;
    }

    const int titleLen = GetWindowTextLengthW(hwnd);
    if (titleLen <= 0) {
        return TRUE;
    }

    std::wstring title(static_cast<size_t>(titleLen) + 1, L'\0');
    const int copied = GetWindowTextW(hwnd, title.data(), titleLen + 1);
    if (copied <= 0) {
        return TRUE;
    }
    title.resize(static_cast<size_t>(copied));

    WindowInfo info;
    info.handle = reinterpret_cast<WindowHandle>(hwnd);
    info.title = std::move(title);
    info.executableName = queryExecutableName(hwnd);
    list->push_back(std::move(info));
    return TRUE;
}

} // namespace

std::vector<WindowInfo> WindowEnumerator::enumerateWindows() const {
    std::vector<WindowInfo> windows;
    EnumWindows(enumWindowsProc, reinterpret_cast<LPARAM>(&windows));
    std::sort(windows.begin(), windows.end(),
              [](const WindowInfo& a, const WindowInfo& b) { return a.title < b.title; });
    return windows;
}

} // namespace uvr::capture
