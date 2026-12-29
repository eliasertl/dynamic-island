#pragma once

#include "island/components/component.hpp"

#include <ctime>
#include <memory>
#include <string>

namespace island::components {

/// Current weather via Open-Meteo (no API key), located through the user's public IP.
/// Cached in %LOCALAPPDATA%\dynamic-island\cache\weather.json and refreshed every 30 minutes.
class WeatherComponent final : public Component {
public:
    ~WeatherComponent() override;
    std::string_view id() const override {
        return "weather";
    }
    void start(ComponentServices services) override;
    void stop() override;
    Snapshot snapshot() const override;
    int next_tick_ms() const override;
    void tick() override;
    void render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) override;

private:
    struct Shared;
    void load_cache();
    void start_fetch();
    std::shared_ptr<Shared> shared_;
};

} // namespace island::components
