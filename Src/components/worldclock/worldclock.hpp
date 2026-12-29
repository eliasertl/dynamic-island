#pragma once

#include "island/components/component.hpp"

namespace island::components {

/// World clock for Tokyo, London and New York using the C++20 time zone database.
class WorldClockComponent final : public Component {
public:
    std::string_view id() const override {
        return "worldclock";
    }
    Snapshot snapshot() const override;
    int next_tick_ms() const override;
    void tick() override;
    void render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) override;

private:
    void update() const;
    mutable std::wstring value_;
    mutable std::wstring detail_;
    mutable bool failed_ = false;
    mutable bool valid_ = false;
};

} // namespace island::components
