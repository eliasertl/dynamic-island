#pragma once

#include "island/components/component.hpp"

namespace island::components {

/// Basic launcher: lists Start Menu apps for the launcher overlay and the action list.
/// Full search, ranking and the Windows key trigger arrive in M3.
class LauncherComponent final : public Component {
public:
    std::string_view id() const override {
        return "launcher";
    }
    void start(ComponentServices services) override;
    void stop() override;
    Snapshot snapshot() const override;
    std::vector<Action> actions() const override;
    void render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) override;

private:
    void scan();

    int app_count_ = 0;
    std::vector<Action> apps_;
};

} // namespace island::components
