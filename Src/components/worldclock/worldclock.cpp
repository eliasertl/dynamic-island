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
const wchar_t* const kDays[] = {L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat"};
const wchar_t* const kMonths[] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
                                  L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};

bool option_on(const std::map<std::string, std::string>& options, const char* key, bool fallback) {
    const auto it = options.find(key);
    if (it == options.end() || it->second.empty()) {
        return fallback;
    }
    return it->second != "off";
}

std::wstring zone_time(const std::chrono::system_clock::time_point now, const char* zone_name,
                       bool twelve_hour, bool with_date, bool& ok) {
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
        wchar_t buffer[48]{};
        if (twelve_hour) {
            const int hour = utc.tm_hour % 12 == 0 ? 12 : utc.tm_hour % 12;
            swprintf_s(buffer, L"%d:%02d %s", hour, utc.tm_min, utc.tm_hour < 12 ? L"AM" : L"PM");
        } else {
            swprintf_s(buffer, L"%02d:%02d", utc.tm_hour, utc.tm_min);
        }
        std::wstring text = buffer;
        if (with_date) {
            wchar_t date[32]{};
            swprintf_s(date, L"%s %s %d", kDays[utc.tm_wday % 7],
                       kMonths[(utc.tm_mon < 0 ? 0 : utc.tm_mon) % 12], utc.tm_mday);
            text += L" ";
            text += date;
        }
        ok = true;
        return text;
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
    const bool twelve =
        services_.options.contains("format") && services_.options.at("format") == "12h";
    const bool with_date = option_on(services_.options, "showDate", false);
    std::vector<std::wstring> parts;
    bool ok = true;
    for (const int index : zones_) {
        bool zone_ok = true;
        parts.push_back(zone_time(now, kZones[index].zone, twelve, with_date, zone_ok));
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
    s.state = L"default";
    if (failed_) {
        s.value = L"World clock";
        s.detail = L"Time zone data unavailable";
        s.compact = L"World clock";
        return s;
    }
    s.value = value_;
    s.detail = detail_;
    const std::wstring& first_time = value_.substr(value_.size() >= 5 ? value_.size() - 5 : 0);
    s.compact = std::wstring(kZones[zones_[0]].code) + L" " + first_time;
    return s;
}

void WorldClockComponent::render(ui::Renderer& renderer, const ui::RectF& rect,
                                 const ViewStyle& style) {
    const Snapshot s = snapshot();
    render_chip(renderer, rect, style, s, is_compact(rect));
}

} // namespace island::components
