#include "worldclock.hpp"

#include "island/components/render_chip.hpp"

#include <windows.h>

#include <chrono>
#include <cstdio>
#include <ctime>
#include <string>

namespace island::components {
namespace {

struct ZoneEntry {
    const wchar_t* label;
    const char* zone;
    const wchar_t* code;
};

const ZoneEntry kZones[] = {
    {L"Tokyo", "Asia/Tokyo", L"TYO"},
    {L"London", "Europe/London", L"LON"},
    {L"New York", "America/New_York", L"NYC"},
};

std::wstring zone_time(const std::chrono::system_clock::time_point now, const char* zone_name,
                       bool& ok) {
    try {
        const std::chrono::time_zone* zone = std::chrono::locate_zone(zone_name);
        const std::chrono::zoned_time zoned{zone, now};
        const auto local =
            std::chrono::time_point_cast<std::chrono::seconds>(now) + zoned.get_info().offset;
        const std::time_t time = std::chrono::system_clock::to_time_t(
            std::chrono::time_point_cast<std::chrono::system_clock::duration>(local));
        std::tm utc{};
        if (gmtime_s(&utc, &time) != 0) {
            ok = false;
            return {};
        }
        wchar_t buffer[16]{};
        swprintf_s(buffer, L"%02d:%02d", utc.tm_hour, utc.tm_min);
        ok = true;
        return buffer;
    } catch (...) {
        ok = false;
        return {};
    }
}

} // namespace

void WorldClockComponent::update() const {
    const auto now = std::chrono::system_clock::now();
    std::wstring parts[3];
    bool ok = true;
    for (int i = 0; i < 3; ++i) {
        bool zone_ok = true;
        parts[i] = zone_time(now, kZones[i].zone, zone_ok);
        ok = ok && zone_ok;
    }
    failed_ = !ok;
    if (!ok) {
        value_.clear();
        detail_.clear();
    } else {
        value_ = std::wstring(kZones[0].label) + L" " + parts[0];
        detail_ = std::wstring(kZones[1].label) + L" " + parts[1] + L"  \u00B7  " +
                  std::wstring(kZones[2].label) + L" " + parts[2];
    }
    valid_ = true;
}

int WorldClockComponent::next_tick_ms() const {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    return (59 - static_cast<int>(now.wSecond)) * 1000 +
           (1000 - static_cast<int>(now.wMilliseconds)) + 50;
}

void WorldClockComponent::tick() {
    update();
    if (services_.request_redraw) {
        services_.request_redraw();
    }
}

Snapshot WorldClockComponent::snapshot() const {
    if (!valid_) {
        update();
    }
    Snapshot s;
    s.symbol = L"\uE774"; // globe
    if (failed_) {
        s.value = L"World clock";
        s.detail = L"Time zone data unavailable";
        s.compact = L"World clock";
        return s;
    }
    s.value = value_;
    s.detail = detail_;
    s.compact = std::wstring(kZones[0].code) + L" " + value_.substr(value_.size() - 5);
    return s;
}

void WorldClockComponent::render(ui::Renderer& renderer, const ui::RectF& rect,
                                 const ViewStyle& style) {
    const Snapshot s = snapshot();
    render_chip(renderer, rect, style, s, is_compact(rect));
}

} // namespace island::components
