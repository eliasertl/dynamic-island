#pragma once

#include "island/components/component.hpp"

namespace island::components {

/// Clock and calendar date from system time. Updates once per minute.
class ClockComponent final : public Component {
public:
    std::string_view id() const override {
        return "clock";
    }
    Snapshot snapshot() const override;
    int next_tick_ms() const override;
    void tick() override;
    void render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) override;

private:
    void update() const;
    mutable std::wstring time_;
    mutable std::wstring date_;
};

} // namespace island::components
