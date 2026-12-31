#include "launcher.hpp"

#include "island/components/render_chip.hpp"

namespace island::components {

void LauncherComponent::start(ComponentServices services) {
    Component::start(std::move(services));
}

void LauncherComponent::stop() {}

Snapshot LauncherComponent::snapshot() const {
    Snapshot s;
    s.symbol = L"\uE721"; // search
    s.state = L"default";
    const auto it = services_.options.find("showLabel");
    const bool show_label =
        it == services_.options.end() || it->second.empty() || it->second != "off";
    if (!show_label) {
        return s;
    }
    s.value = L"Launcher";
    s.detail = L"Search apps, files, settings and actions";
    s.compact = L"Apps";
    return s;
}

void LauncherComponent::render(ui::Renderer& renderer, const ui::RectF& rect,
                               const ViewStyle& style) {
    render_chip(renderer, rect, style, snapshot(), is_compact(rect));
}

} // namespace island::components
