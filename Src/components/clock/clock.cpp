#include "clock.hpp"

#include "island/components/render_chip.hpp"

#include <windows.h>

#include <cstdio>

namespace island::components {
namespace {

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

} // namespace

void ClockComponent::update() const {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    const bool twelve =
        services_.options.contains("format") && services_.options.at("format") == "12h";
    const bool seconds = option_on(services_.options, "showSeconds", false);
    wchar_t time[24]{};
    const unsigned hour = now.wHour % 12 == 0 ? 12 : now.wHour % 12;
    if (twelve) {
        if (seconds) {
            swprintf_s(time, L"%u:%02u:%02u %s", hour, now.wMinute, now.wSecond,
                       now.wHour < 12 ? L"AM" : L"PM");
        } else {
            swprintf_s(time, L"%u:%02u %s", hour, now.wMinute, now.wHour < 12 ? L"AM" : L"PM");
        }
    } else if (seconds) {
        swprintf_s(time, L"%02u:%02u:%02u", now.wHour, now.wMinute, now.wSecond);
    } else {
        swprintf_s(time, L"%02u:%02u", now.wHour, now.wMinute);
    }
    wchar_t date[32]{};
    swprintf_s(date, L"%s, %s %u", kDays[now.wDayOfWeek % 7],
               kMonths[(now.wMonth == 0 ? 1 : now.wMonth) - 1], now.wDay);
    time_ = time;
    date_ = date;
}

int ClockComponent::next_tick_ms() const {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    if (option_on(services_.options, "showSeconds", false)) {
        return 1000 - static_cast<int>(now.wMilliseconds) + 20;
    }
    const int remaining =
        (59 - static_cast<int>(now.wSecond)) * 1000 + (1000 - static_cast<int>(now.wMilliseconds));
    return remaining + 20;
}

void ClockComponent::tick() {
    update();
    if (services_.request_redraw) {
        services_.request_redraw();
    }
}

Snapshot ClockComponent::snapshot() const {
    if (time_.empty()) {
        update();
    }
    Snapshot s;
    s.symbol = L"\uE823"; // clock
    s.value = time_;
    if (option_on(services_.options, "showDate", true)) {
        s.detail = date_;
    }
    s.compact = time_;
    s.state = L"default";
    return s;
}

void ClockComponent::render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) {
    const Snapshot s = snapshot();
    const bool compact = is_compact(rect);
    render_chip(renderer, rect, style, s, compact);
}

} // namespace island::components
