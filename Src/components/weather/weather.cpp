#include "weather.hpp"

#include "island/components/render_chip.hpp"
#include "island/core/text.hpp"
#include "island/platform/http.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>

namespace island::components {
namespace {

std::wstring utf8_to_wide(const std::string& text) {
    return island::core::utf8_to_wide(text);
}

std::string wide_to_utf8(const std::wstring& text) {
    return island::core::wide_to_utf8(text);
}

std::wstring weather_text(int code) {
    if (code == 0) {
        return L"Clear sky";
    }
    if (code <= 2) {
        return code == 1 ? L"Mainly clear" : L"Partly cloudy";
    }
    if (code == 3) {
        return L"Overcast";
    }
    if (code == 45 || code == 48) {
        return L"Fog";
    }
    if (code >= 51 && code <= 57) {
        return L"Drizzle";
    }
    if (code >= 61 && code <= 67) {
        return L"Rain";
    }
    if (code >= 71 && code <= 77) {
        return L"Snow";
    }
    if (code >= 80 && code <= 82) {
        return L"Rain showers";
    }
    if (code == 85 || code == 86) {
        return L"Snow showers";
    }
    if (code >= 95) {
        return L"Thunderstorm";
    }
    return L"Unknown";
}

std::wstring weather_symbol(int code, bool is_day, std::wstring& state) {
    if (code == 0 || code == 1) {
        if (!is_day) {
            state = L"night";
            return L"\uE708"; // moon
        }
        state = L"clear";
        return L"\uE706"; // sun
    }
    if (code == 2) {
        state = L"partly";
        return L"\uE753"; // cloud
    }
    if (code >= 71 && code <= 77) {
        state = L"snow";
        return L"\uE9C5"; // snow
    }
    if (code >= 95) {
        state = L"storm";
        return L"\uE9C4"; // rain
    }
    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) {
        state = L"rain";
        return L"\uE9C4"; // rain
    }
    state = (code == 45 || code == 48) ? L"fog" : L"cloudy";
    return L"\uE753"; // cloud
}

} // namespace

struct WeatherComponent::Shared {
    mutable std::mutex mutex;
    bool has_data = false;
    std::wstring city;
    std::wstring error;
    double temperature_c = 0.0;
    double apparent_c = 0.0;
    bool has_apparent = false;
    bool is_day = true;
    int code = -1;
    bool refreshing = false;
    std::time_t next_fetch = 0;
    int failures = 0;
    std::function<void()> request_redraw;
    std::filesystem::path cache_file;
};

WeatherComponent::~WeatherComponent() {
    stop();
}

void WeatherComponent::stop() {
    // Detached fetch threads hold their own shared state and stop on their own.
    shared_.reset();
}

void WeatherComponent::load_cache() {
    if (shared_ == nullptr) {
        return;
    }
    std::ifstream stream(shared_->cache_file, std::ios::binary);
    if (!stream) {
        return;
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    const nlohmann::json root = nlohmann::json::parse(buffer.str(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return;
    }
    const auto city = root.find("city");
    const auto temp = root.find("temperature");
    const auto code = root.find("code");
    const auto fetched = root.find("fetched");
    const auto apparent_it = root.find("apparent");
    const auto is_day_it = root.find("isDay");
    if (city == root.end() || !city->is_string() || temp == root.end() || !temp->is_number() ||
        code == root.end() || !code->is_number_integer() || fetched == root.end() ||
        !fetched->is_number_integer()) {
        return;
    }
    std::lock_guard<std::mutex> lock(shared_->mutex);
    shared_->city = utf8_to_wide(city->get<std::string>());
    shared_->temperature_c = temp->get<double>();
    shared_->code = code->get<int>();
    if (apparent_it != root.end() && apparent_it->is_number()) {
        shared_->apparent_c = apparent_it->get<double>();
        shared_->has_apparent = true;
    }
    if (is_day_it != root.end() && is_day_it->is_boolean()) {
        shared_->is_day = is_day_it->get<bool>();
    }
    shared_->has_data = true;
    const std::time_t fetched_time = static_cast<std::time_t>(fetched->get<long long>());
    const std::time_t now = std::time(nullptr);
    shared_->next_fetch = now;
    if (now - fetched_time < 30 * 60) {
        shared_->next_fetch = fetched_time + 30 * 60;
    }
}

void WeatherComponent::start_fetch() {
    std::shared_ptr<Shared> shared = shared_;
    if (shared == nullptr) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(shared->mutex);
        if (shared->refreshing) {
            return;
        }
        shared->refreshing = true;
    }
    std::thread([shared] {
        auto finish_failure = [&](const std::string& reason) {
            std::lock_guard<std::mutex> lock(shared->mutex);
            shared->refreshing = false;
            shared->error = utf8_to_wide(reason);
            shared->failures = std::min(shared->failures + 1, 5);
            const int delay = std::min(300, 30 * (1 << shared->failures));
            shared->next_fetch = std::time(nullptr) + delay;
            if (shared->request_redraw) {
                shared->request_redraw();
            }
        };

        std::string location;
        std::string error;
        if (!platform::http_get(L"http://ip-api.com/json/?fields=status,city,lat,lon", location,
                                error)) {
            finish_failure("Location unavailable (" + error + ")");
            return;
        }
        const nlohmann::json location_json = nlohmann::json::parse(location, nullptr, false);
        if (location_json.is_discarded() || !location_json.is_object() ||
            !location_json.contains("lat") || !location_json.contains("lon")) {
            finish_failure("Location unavailable");
            return;
        }
        const double latitude = location_json["lat"].get<double>();
        const double longitude = location_json["lon"].get<double>();
        std::wstring city;
        if (location_json.contains("city") && location_json["city"].is_string()) {
            city = utf8_to_wide(location_json["city"].get<std::string>());
        }
        wchar_t url[512]{};
        swprintf_s(
            url,
            L"https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
            L"&current=temperature_2m,apparent_temperature,is_day,weather_code&timezone=auto",
            latitude, longitude);
        std::string forecast;
        if (!platform::http_get(url, forecast, error)) {
            finish_failure("Weather service unavailable (" + error + ")");
            return;
        }
        const nlohmann::json root = nlohmann::json::parse(forecast, nullptr, false);
        if (root.is_discarded() || !root.is_object() || !root.contains("current") ||
            !root["current"].is_object() || !root["current"].contains("temperature_2m") ||
            !root["current"].contains("weather_code")) {
            finish_failure("Bad weather data");
            return;
        }
        {
            std::lock_guard<std::mutex> lock(shared->mutex);
            shared->refreshing = false;
            shared->has_data = true;
            shared->city = city;
            shared->temperature_c = root["current"]["temperature_2m"].get<double>();
            shared->code = root["current"]["weather_code"].get<int>();
            shared->has_apparent = root["current"].contains("apparent_temperature") &&
                                   root["current"]["apparent_temperature"].is_number();
            if (shared->has_apparent) {
                shared->apparent_c = root["current"]["apparent_temperature"].get<double>();
            }
            shared->is_day =
                !(root["current"].contains("is_day") && root["current"]["is_day"].is_number() &&
                  root["current"]["is_day"].get<int>() == 0);
            shared->error.clear();
            shared->failures = 0;
            shared->next_fetch = std::time(nullptr) + 30 * 60;
        }
        // Persist the cache outside the lock.
        std::error_code ec;
        std::filesystem::create_directories(shared->cache_file.parent_path(), ec);
        std::ofstream stream(shared->cache_file, std::ios::binary | std::ios::trunc);
        if (stream) {
            const nlohmann::json cache = {
                {"city", wide_to_utf8(city)},
                {"temperature", root["current"]["temperature_2m"].get<double>()},
                {"code", root["current"]["weather_code"].get<int>()},
                {"apparent", shared->has_apparent ? shared->apparent_c : 0.0},
                {"isDay", shared->is_day},
                {"fetched", static_cast<long long>(std::time(nullptr))},
            };
            stream << cache.dump(2) << '\n';
        }
        if (shared->request_redraw) {
            shared->request_redraw();
        }
    }).detach();
}

void WeatherComponent::start(ComponentServices services) {
    Component::start(std::move(services));
    shared_ = std::make_shared<Shared>();
    shared_->request_redraw = services_.request_redraw;
    shared_->cache_file = services_.cache_dir / "weather.json";
    load_cache();
    bool due = true;
    {
        std::lock_guard<std::mutex> lock(shared_->mutex);
        due = shared_->next_fetch <= std::time(nullptr);
    }
    if (due) {
        start_fetch();
    }
}

int WeatherComponent::next_tick_ms() const {
    if (shared_ == nullptr) {
        return 0;
    }
    std::lock_guard<std::mutex> lock(shared_->mutex);
    if (shared_->refreshing) {
        return 1000;
    }
    const std::time_t now = std::time(nullptr);
    const std::time_t due = shared_->next_fetch == 0 ? now : shared_->next_fetch;
    return static_cast<int>(std::max<std::time_t>(1, due - now) * 1000);
}

void WeatherComponent::tick() {
    if (shared_ == nullptr) {
        return;
    }
    bool due = false;
    {
        std::lock_guard<std::mutex> lock(shared_->mutex);
        due = !shared_->refreshing && shared_->next_fetch <= std::time(nullptr);
    }
    if (due) {
        start_fetch();
    }
}

Snapshot WeatherComponent::snapshot() const {
    auto option_on = [&](const char* key, bool fallback) {
        const auto it = services_.options.find(key);
        if (it == services_.options.end() || it->second.empty()) {
            return fallback;
        }
        return it->second != "off";
    };
    Snapshot s;
    if (shared_ == nullptr) {
        s.symbol = L"\uE753";
        s.value = L"Weather";
        s.detail = L"Not started";
        s.compact = L"Weather";
        s.state = L"cloudy";
        return s;
    }
    std::lock_guard<std::mutex> lock(shared_->mutex);
    const bool fahrenheit =
        services_.options.contains("units") && services_.options.at("units") == "f";
    auto temp_text = [&](double celsius) {
        wchar_t value[32]{};
        if (fahrenheit) {
            swprintf_s(value, L"%.0f\u00B0F", celsius * 9.0 / 5.0 + 32.0);
        } else {
            swprintf_s(value, L"%.0f\u00B0C", celsius);
        }
        return std::wstring(value);
    };
    if (shared_->has_data) {
        std::wstring state;
        s.symbol = weather_symbol(shared_->code, shared_->is_day, state);
        s.state = state;
        s.value = temp_text(shared_->temperature_c);
        s.compact = s.value;
        std::wstring detail;
        auto append = [&](const std::wstring& part) {
            if (part.empty()) {
                return;
            }
            if (!detail.empty()) {
                detail += L" \u00B7 ";
            }
            detail += part;
        };
        if (option_on("showLocation", true)) {
            append(shared_->city);
        }
        if (option_on("showCondition", true)) {
            append(weather_text(shared_->code));
        }
        if (option_on("showFeelsLike", true) && shared_->has_apparent) {
            append(L"Feels " + temp_text(shared_->apparent_c));
        }
        if (!shared_->error.empty()) {
            detail += L" (stale)";
        }
        s.detail = detail;
    } else {
        s.value = L"Weather";
        s.compact = L"Weather";
        s.detail = shared_->error.empty() ? L"Loading\u2026" : shared_->error;
        s.state = L"cloudy";
    }
    return s;
}

void WeatherComponent::render(ui::Renderer& renderer, const ui::RectF& rect,
                              const ViewStyle& style) {
    const Snapshot s = snapshot();
    render_chip(renderer, rect, style, s, is_compact(rect));
}

} // namespace island::components
