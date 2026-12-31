#include "layout.hpp"

#include "island/components/render_chip.hpp"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <string>

namespace island::components {
namespace {

// Last foreground window that is not our own surface or the shell. The layout actions run
// while our surface window is foreground, so the current foreground window cannot be the target.
std::atomic<HWND> g_last_target{nullptr};

bool is_own_surface(HWND hwnd) {
    wchar_t class_name[64]{};
    GetClassNameW(hwnd, class_name, 64);
    const std::wstring name(class_name);
    return name.find(L"DynamicIsland") != std::wstring::npos;
}

bool is_shell_window(HWND hwnd) {
    wchar_t class_name[64]{};
    GetClassNameW(hwnd, class_name, 64);
    const std::wstring name(class_name);
    return name == L"Progman" || name == L"WorkerW" || name == L"Shell_TrayWnd" ||
           name == L"Shell_SecondaryTrayWnd";
}

void CALLBACK on_foreground_event(HWINEVENTHOOK, DWORD, HWND hwnd, LONG, LONG, DWORD, DWORD) {
    if (hwnd == nullptr || !IsWindowVisible(hwnd) || is_own_surface(hwnd) ||
        is_shell_window(hwnd)) {
        return;
    }
    g_last_target.store(hwnd);
}

HWND resolve_target() {
    HWND foreground = GetForegroundWindow();
    if (foreground != nullptr && !is_own_surface(foreground) && !is_shell_window(foreground)) {
        return foreground;
    }
    HWND remembered = g_last_target.load();
    if (remembered != nullptr && IsWindow(remembered) && IsWindowVisible(remembered)) {
        return remembered;
    }
    return foreground != nullptr && !is_own_surface(foreground) ? foreground : nullptr;
}

} // namespace

LayoutComponent::~LayoutComponent() {
    stop();
}

void LayoutComponent::start(ComponentServices services) {
    Component::start(std::move(services));
    if (foreground_hook_ == nullptr) {
        g_last_target.store(nullptr);
        foreground_hook_ =
            SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                            &on_foreground_event, 0, 0, WINEVENT_OUTOFCONTEXT);
    }
}

void LayoutComponent::stop() {
    if (foreground_hook_ != nullptr) {
        UnhookWinEvent(static_cast<HWINEVENTHOOK>(foreground_hook_));
        foreground_hook_ = nullptr;
    }
}

void LayoutComponent::snap(int column, int row, int columns, int rows) {
    HWND target = resolve_target();
    if (target == nullptr || target == GetShellWindow() || is_own_surface(target)) {
        return;
    }
    const HMONITOR monitor = MonitorFromWindow(target, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info)) {
        return;
    }
    const RECT& work = info.rcWork;
    const int width = work.right - work.left;
    const int height = work.bottom - work.top;
    const int cell_width = width / columns;
    const int cell_height = height / rows;
    const int x = work.left + column * cell_width;
    const int y = work.top + row * cell_height;
    const int w = column == columns - 1 ? work.right - x : cell_width;
    const int h = row == rows - 1 ? work.bottom - y : cell_height;
    if (IsZoomed(target) || IsIconic(target)) {
        ShowWindow(target, SW_RESTORE);
    }
    SetWindowPos(target, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

bool LayoutComponent::activate() {
    snap(1, 0, 2, 1); // snap right
    return false;
}

std::vector<Action> LayoutComponent::actions() const {
    std::vector<Action> list;
    auto add = [&](const wchar_t* title, const wchar_t* subtitle, int column, int row, int columns,
                   int rows) {
        Action action;
        action.title = title;
        action.subtitle = subtitle;
        action.run = [column, row, columns, rows] { snap(column, row, columns, rows); };
        action.symbol = L"\uE80A";
        list.push_back(std::move(action));
    };
    add(L"Snap left", L"Layout", 0, 0, 2, 1);
    add(L"Snap right", L"Layout", 1, 0, 2, 1);
    add(L"Snap top left", L"Layout", 0, 0, 2, 2);
    add(L"Snap top right", L"Layout", 1, 0, 2, 2);
    add(L"Snap bottom left", L"Layout", 0, 1, 2, 2);
    add(L"Snap bottom right", L"Layout", 1, 1, 2, 2);
    add(L"Maximize", L"Layout", 0, 0, 1, 1);
    return list;
}

Snapshot LayoutComponent::snapshot() const {
    Snapshot s;
    s.symbol = L"\uE80A"; // grid view
    s.value = L"Layout";
    s.detail = L"Snap active window";
    s.compact = L"Layout";
    s.state = L"default";
    if (const auto it = services_.options.find("glyph");
        it != services_.options.end() && it->second.size() == 4) {
        unsigned int code = 0;
        bool valid = true;
        for (const char ch : it->second) {
            code <<= 4;
            if (ch >= '0' && ch <= '9') {
                code |= static_cast<unsigned int>(ch - '0');
            } else if (ch >= 'a' && ch <= 'f') {
                code |= static_cast<unsigned int>(ch - 'a' + 10);
            } else if (ch >= 'A' && ch <= 'F') {
                code |= static_cast<unsigned int>(ch - 'A' + 10);
            } else {
                valid = false;
                break;
            }
        }
        if (valid && code >= 0xE000 && code <= 0xF8FF) {
            s.symbol = std::wstring(1, static_cast<wchar_t>(code));
        }
    }
    return s;
}

void LayoutComponent::render(ui::Renderer& renderer, const ui::RectF& rect,
                             const ViewStyle& style) {
    render_chip(renderer, rect, style, snapshot(), is_compact(rect));
}

} // namespace island::components
