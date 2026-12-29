#pragma once

#include "island/components/component.hpp"

namespace island::components {

/// Window layout helper: snaps the active window into zones of its monitor work area.
class LayoutComponent final : public Component {
public:
    ~LayoutComponent() override;
    std::string_view id() const override {
        return "layout";
    }
    void start(ComponentServices services) override;
    void stop() override;
    Snapshot snapshot() const override;
    std::vector<Action> actions() const override;
    bool activate() override;
    void render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) override;

private:
    static void snap(int column, int row, int columns, int rows);
    void* foreground_hook_ = nullptr;
};

} // namespace island::components
