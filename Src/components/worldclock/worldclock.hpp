#pragma once

#include "island/components/component.hpp"

#include <vector>

namespace island::components {

/// World clock for Tokyo, London and New York using the C++20 time zone database.
class WorldClockComponent final : public Component {
public:
    std::string_view id() const override {
        return "worldclock";
    }
    void start(ComponentServices services) override;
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
    // Indices into the known zone table: Settings > Components option "cities".
    std::vector<int> zones_ = {0, 1, 2};
};

} // namespace island::components
