#pragma once

#include "island/components/component.hpp"

namespace island::components {

/// Battery level, charging state and time left from GetSystemPowerStatus.
class BatteryComponent final : public Component {
public:
    std::string_view id() const override {
        return "battery";
    }
    Snapshot snapshot() const override;
    int next_tick_ms() const override;
    void tick() override;
    void render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) override;

private:
    void update() const;
    mutable Snapshot cached_;
    mutable bool valid_ = false;
};

} // namespace island::components
