#include "battery.hpp"

#include "island/components/render_chip.hpp"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cwchar>

namespace island::components {
namespace {

// Power setting GUIDs (guidance from the Windows power management headers; declared here so
// the component does not depend on extra SDK headers).
constexpr GUID kGuidAcDcPowerSource = {
    0x5D3E9A59, 0xE9D5, 0x4B00, {0xA6, 0xBD, 0xFF, 0x34, 0xFF, 0x51, 0x65, 0x48}};
constexpr GUID kGuidBatteryPercentageRemaining = {
    0xA7AD8041, 0xB45A, 0x4CAE, {0x87, 0xA3, 0xEE, 0xCB, 0xB4, 0x68, 0xA9, 0xE1}};
constexpr GUID kGuidPowerSavingStatus = {
    0xE00958C0, 0xC213, 0x4ACE, {0xAC, 0x77, 0xFE, 0xCC, 0xED, 0x2E, 0xEE, 0xA5}};

constexpr wchar_t kPowerWindowClass[] = L"DynamicIslandBatteryPowerNotify";

BatteryComponent* g_battery_listener = nullptr;

LRESULT CALLBACK power_wnd_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_POWERBROADCAST && g_battery_listener != nullptr) {
        g_battery_listener->tick();
        return TRUE;
    }
    if (message == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    (void)wparam;
    (void)lparam;
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

// Battery level 1..9 from the percent value: 0..10 -> 1, 91..100 -> 9.
int battery_level(int percent) {
    return std::clamp((percent + 9) / 10, 1, 9);
}

std::wstring glyph_for(int level, wchar_t first) {
    return std::wstring(1, static_cast<wchar_t>(first + (level - 1)));
}

} // namespace

BatteryComponent::~BatteryComponent() {
    stop();
}

bool BatteryComponent::option_on(const char* key, bool fallback) const {
    const auto it = services_.options.find(key);
    if (it == services_.options.end() || it->second.empty()) {
        return fallback;
    }
    return it->second != "off";
}

void BatteryComponent::start(ComponentServices services) {
    Component::start(std::move(services));
    stopping_.store(false);
    update();
    g_battery_listener = this;
    worker_ = std::thread([this] { run_power_listener(); });
}

void BatteryComponent::stop() {
    stopping_.store(true);
    if (worker_.joinable()) {
        if (HWND hwnd = static_cast<HWND>(notify_hwnd_.load()); hwnd != nullptr) {
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
        }
        worker_.join();
    }
    if (g_battery_listener == this) {
        g_battery_listener = nullptr;
    }
}

void BatteryComponent::run_power_listener() {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &power_wnd_proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kPowerWindowClass;
    RegisterClassExW(&wc);
    HWND hwnd = CreateWindowExW(0, kPowerWindowClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                wc.hInstance, nullptr);
    if (hwnd == nullptr) {
        return;
    }
    notify_hwnd_.store(hwnd);
    HPOWERNOTIFY ac =
        RegisterPowerSettingNotification(hwnd, &kGuidAcDcPowerSource, DEVICE_NOTIFY_WINDOW_HANDLE);
    HPOWERNOTIFY pct = RegisterPowerSettingNotification(hwnd, &kGuidBatteryPercentageRemaining,
                                                        DEVICE_NOTIFY_WINDOW_HANDLE);
    HPOWERNOTIFY saver = RegisterPowerSettingNotification(hwnd, &kGuidPowerSavingStatus,
                                                          DEVICE_NOTIFY_WINDOW_HANDLE);
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (ac != nullptr) {
        UnregisterPowerSettingNotification(ac);
    }
    if (pct != nullptr) {
        UnregisterPowerSettingNotification(pct);
    }
    if (saver != nullptr) {
        UnregisterPowerSettingNotification(saver);
    }
    notify_hwnd_.store(nullptr);
}

void BatteryComponent::update() {
    SYSTEM_POWER_STATUS status{};
    Snapshot s;
    s.symbol = L"\uE83F";
    if (!GetSystemPowerStatus(&status)) {
        s.value = L"\u2014";
        s.detail = L"Battery status unavailable";
        s.compact = s.value;
        s.state = L"default";
        std::lock_guard<std::mutex> lock(mutex_);
        cached_ = s;
        valid_ = true;
        return;
    }
    if (status.BatteryFlag == 128 || status.BatteryFlag == 255) {
        s.symbol = L"\uE7E8"; // plugged in / AC
        s.value = L"AC";
        s.detail = L"No battery";
        s.compact = L"AC";
        s.state = L"ac";
        std::lock_guard<std::mutex> lock(mutex_);
        cached_ = s;
        valid_ = true;
        return;
    }
    const bool percent_valid = status.BatteryLifePercent <= 100;
    const int percent = percent_valid ? static_cast<int>(status.BatteryLifePercent) : 0;
    const bool on_ac = status.ACLineStatus == 1;
    const bool charging = (status.BatteryFlag & 8) != 0 && (!percent_valid || percent < 100);
    const bool saver = status.SystemStatusFlag == 1 && !charging;
    const int threshold = std::clamp(atoi(services_.options.contains("lowThreshold")
                                              ? services_.options.at("lowThreshold").c_str()
                                              : "20"),
                                     5, 100);

    std::wstring state_text;
    if (charging) {
        s.state = L"charging";
        state_text = L"Charging";
    } else if (percent_valid && percent >= 100 && on_ac) {
        s.state = L"full";
        state_text = L"Full";
    } else if (percent_valid && percent <= threshold) {
        s.state = L"low";
        state_text = L"Low";
    } else if (percent <= 10) {
        s.state = L"empty";
        state_text = L"On battery";
    } else if (percent <= 30) {
        s.state = L"low";
        state_text = L"On battery";
    } else if (percent <= 60) {
        s.state = L"half";
        state_text = L"On battery";
    } else if (percent <= 90) {
        s.state = L"high";
        state_text = L"On battery";
    } else {
        s.state = L"full";
        state_text = L"On battery";
    }

    if (percent_valid) {
        const int level = battery_level(percent);
        if (charging) {
            // BatteryCharging1..9 = E85B..E863.
            s.symbol = glyph_for(level, 0xE85B);
        } else if (saver) {
            // BatterySaver1..9 = E864..E86C.
            s.symbol = glyph_for(level, 0xE864);
        } else {
            // Battery1..9 = E851..E859 (Battery0 = E850 is empty and not used).
            s.symbol = glyph_for(level, 0xE851);
        }
    } else {
        s.symbol = charging ? L"\uE83E" : L"\uE83F";
    }

    const bool show_percent = option_on("percent", true);
    const bool show_detail = option_on("detail", true);
    std::wstring detail = state_text;
    if (charging) {
        detail = L"Charging";
    } else if (percent_valid && percent >= 100 && on_ac) {
        detail = L"Full";
    } else if (percent_valid && percent <= threshold) {
        detail = L"Low";
    } else if (!charging && status.BatteryLifeTime != static_cast<DWORD>(-1)) {
        const DWORD minutes = status.BatteryLifeTime / 60;
        wchar_t time_left[32]{};
        swprintf_s(time_left, L"%uh %02um left", minutes / 60, minutes % 60);
        detail = time_left;
    } else if (!charging) {
        detail = L"On battery";
    }

    wchar_t value[16]{};
    if (percent_valid) {
        swprintf_s(value, L"%d%%", percent);
    } else {
        wcscpy_s(value, L"\u2014");
    }
    s.value = show_percent ? std::wstring(value) : state_text;
    s.detail = show_detail ? detail : std::wstring();
    s.compact = show_percent ? std::wstring(value) : state_text;
    std::lock_guard<std::mutex> lock(mutex_);
    cached_ = s;
    valid_ = true;
}

int BatteryComponent::next_tick_ms() const {
    return 30000;
}

void BatteryComponent::tick() {
    Snapshot before;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        before = cached_;
    }
    update();
    Snapshot after;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        after = cached_;
    }
    if ((before.value != after.value || before.detail != after.detail ||
         before.symbol != after.symbol || before.progress != after.progress) &&
        services_.request_redraw) {
        services_.request_redraw();
    }
}

Snapshot BatteryComponent::snapshot() const {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (valid_) {
            return cached_;
        }
    }
    return Snapshot{L"\uE83F", L"Battery", L"", L"Battery", -1.0f, L"default", false};
}

void BatteryComponent::render(ui::Renderer& renderer, const ui::RectF& rect,
                              const ViewStyle& style) {
    // Always one inline line (icon, percent, state); no progress bar below it.
    render_chip(renderer, rect, style, snapshot(), true);
}

} // namespace island::components
