#include "controlpanel.hpp"

#include "island/components/render_chip.hpp"

namespace island::components {

void ControlPanelComponent::start(ComponentServices services) {
    Component::start(std::move(services));
}

void ControlPanelComponent::stop() {}

Snapshot ControlPanelComponent::snapshot() const {
    Snapshot s;
    s.symbol = L"\uE8A9"; // View All glyph (Control Panel flyout)
    s.value = L"Control Panel";
    s.compact = L"Control Panel";
    s.state = L"default";
    return s;
}

void ControlPanelComponent::render(ui::Renderer& renderer, const ui::RectF& rect,
                                   const ViewStyle& style) {
    render_chip(renderer, rect, style, snapshot(), is_compact(rect));
}

} // namespace island::components
