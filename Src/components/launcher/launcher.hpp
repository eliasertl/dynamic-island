#pragma once

#include "island/components/component.hpp"

namespace island::components {

/// Launcher component: the Apps entry in the one-line row. Clicking it toggles the launcher
/// card; the full search, ranking and action registry live in `island_launcher` (M3).
class LauncherComponent final : public Component {
public:
    std::string_view id() const override {
        return "launcher";
    }
    void start(ComponentServices services) override;
    void stop() override;
    Snapshot snapshot() const override;
    void render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) override;
};

} // namespace island::components
