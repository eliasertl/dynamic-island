#include "battery.hpp"

#include "island/components/render_chip.hpp"

#include <windows.h>

#include <cmath>
#include <cstdio>

namespace island::components {

int BatteryComponent::next_tick_ms() const {
    return 30000;
}

void BatteryComponent::update() const {
    SYSTEM_POWER_STATUS status{};
    Snapshot s;
    s.symbol = L"\uE83F"; // battery
    if (!GetSystemPowerStatus(&status)) {
        s.value = L"\u2014";
        s.detail = L"Battery status unavailable";
        s.compact = s.value;
        cached_ = s;
        valid_ = true;
        return;
    }
    if (status.BatteryFlag == 128 || status.BatteryFlag == 255) {
        s.symbol = L"\uE7E8"; // plugged in / AC
        s.value = L"AC";
        s.detail = L"No battery";
        s.compact = L"AC";
        cached_ = s;
        valid_ = true;
        return;
    }
    const bool charging = (status.BatteryFlag & 8) != 0 || status.ACLineStatus == 1;
    const int percent = status.BatteryLifePercent <= 100 ? status.BatteryLifePercent : 255;
    wchar_t value[16]{};
    if (percent <= 100) {
        swprintf_s(value, L"%d%%", percent);
    } else {
        wcscpy_s(value, L"\u2014");
    }
    s.symbol = charging ? L"\uE83E" : L"\uE83F";
    if (charging) {
        s.detail = L"Charging";
    } else if (status.BatteryLifeTime != static_cast<DWORD>(-1)) {
        const DWORD minutes = status.BatteryLifeTime / 60;
        wchar_t detail[32]{};
        swprintf_s(detail, L"%uh %02um left", minutes / 60, minutes % 60);
        s.detail = detail;
    } else {
        s.detail = L"On battery";
    }
    s.value = value;
    // Battery reads as one inline line: percent and remaining time or state.
    s.compact = std::wstring(value) + L"  " + s.detail;
    cached_ = s;
    valid_ = true;
}

void BatteryComponent::tick() {
    const Snapshot before = snapshot();
    update();
    if ((before.value != cached_.value || before.detail != cached_.detail ||
         before.symbol != cached_.symbol || before.progress != cached_.progress) &&
        services_.request_redraw) {
        services_.request_redraw();
    }
}

Snapshot BatteryComponent::snapshot() const {
    if (!valid_) {
        update();
    }
    return cached_;
}

void BatteryComponent::render(ui::Renderer& renderer, const ui::RectF& rect,
                              const ViewStyle& style) {
    // Always one inline line (icon, percent, state); no progress bar below it.
    render_chip(renderer, rect, style, snapshot(), true);
}

} // namespace island::components
