#include "worldclock.hpp"

#include "island/components/render_chip.hpp"
#include "island/core/text.hpp"

#include <windows.h>

#include <chrono>
#include <cstdio>
#include <ctime>
#include <iterator>
#include <string>
#include <vector>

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
    {L"Berlin", "Europe/Berlin", L"BER"},
    {L"Paris", "Europe/Paris", L"PAR"},
    {L"Sydney", "Australia/Sydney", L"SYD"},
    {L"Los Angeles", "America/Los_Angeles", L"LAX"},
    {L"UTC", "UTC", L"UTC"},
};

// Option slugs for the same zones (Settings > Components "cities", e.g. "new-york").
const wchar_t* kZoneSlugs[] = {L"tokyo", L"london", L"new-york",    L"berlin",
                               L"paris", L"sydney", L"los-angeles", L"utc"};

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

void WorldClockComponent::start(ComponentServices services) {
    Component::start(std::move(services));
    if (const auto it = services_.options.find("cities");
        it != services_.options.end() && !it->second.empty()) {
        std::vector<int> parsed;
        std::size_t pos = 0;
        while (pos <= it->second.size() && parsed.size() < 3) {
            const std::size_t comma = it->second.find(',', pos);
            std::string token = it->second.substr(
                pos, comma == std::string::npos ? std::string::npos : comma - pos);
            while (!token.empty() && token.front() == ' ') {
                token.erase(token.begin());
            }
            while (!token.empty() && token.back() == ' ') {
                token.pop_back();
            }
            const std::wstring wide = core::utf8_to_wide(token);
            for (int i = 0; i < static_cast<int>(std::size(kZones)); ++i) {
                if (!wide.empty() && (_wcsicmp(wide.c_str(), kZones[i].label) == 0 ||
                                      _wcsicmp(wide.c_str(), kZoneSlugs[i]) == 0)) {
                    parsed.push_back(i);
                    break;
                }
            }
            if (comma == std::string::npos) {
                break;
            }
            pos = comma + 1;
        }
        if (!parsed.empty()) {
            zones_ = std::move(parsed);
        }
    }
}

void WorldClockComponent::update() const {
    const auto now = std::chrono::system_clock::now();
    std::vector<std::wstring> parts;
    bool ok = true;
    for (const int index : zones_) {
        bool zone_ok = true;
        parts.push_back(zone_time(now, kZones[index].zone, zone_ok));
        ok = ok && zone_ok;
    }
    failed_ = !ok || parts.empty();
    if (failed_) {
        value_.clear();
        detail_.clear();
    } else {
        value_ = std::wstring(kZones[zones_[0]].label) + L" " + parts[0];
        detail_.clear();
        for (std::size_t i = 1; i < parts.size(); ++i) {
            if (i > 1) {
                detail_ += L"  \u00B7  ";
            }
            detail_ += std::wstring(kZones[zones_[i]].label) + L" " + parts[i];
        }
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
    s.compact = std::wstring(kZones[zones_[0]].code) + L" " + value_.substr(value_.size() - 5);
    return s;
}

void WorldClockComponent::render(ui::Renderer& renderer, const ui::RectF& rect,
                                 const ViewStyle& style) {
    const Snapshot s = snapshot();
    render_chip(renderer, rect, style, s, is_compact(rect));
}

} // namespace island::components
