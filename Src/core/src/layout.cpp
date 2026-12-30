#include "island/core/layout.hpp"

#include "island/core/paths.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace island::core {
namespace {

constexpr int kLayoutVersion = 3;
using json = nlohmann::json;

LayoutSlot slot(std::string id, float x, float y, float width, float height, bool right = false) {
    return LayoutSlot{std::move(id), x, y, width, height, right};
}

} // namespace

Layout default_layout(AppMode mode) {
    Layout layout;
    layout.version = kLayoutVersion;
    layout.mode = mode;
    if (mode != AppMode::Bar) {
        // Island and pill: one line of content-fitted slots with 4 DIP gaps. The pill is
        // sized to the row (last slot right edge + 8 DIP).
        layout.slots = {
            slot("clock", 8.0f, 4.0f, 60.0f, 22.0f),
            slot("weather", 72.0f, 4.0f, 46.0f, 22.0f),
            slot("media", 122.0f, 4.0f, 160.0f, 22.0f),
            slot("notes", 286.0f, 4.0f, 58.0f, 22.0f),
            slot("launcher", 348.0f, 4.0f, 58.0f, 22.0f),
            slot("controlpanel", 410.0f, 4.0f, 112.0f, 22.0f),
            slot("timers", 526.0f, 4.0f, 60.0f, 22.0f),
            slot("layout", 474.0f, 4.0f, 64.0f, 22.0f),
            slot("volume", 542.0f, 4.0f, 64.0f, 22.0f),
            slot("battery", 610.0f, 4.0f, 128.0f, 22.0f),
            slot("sysmon", 742.0f, 4.0f, 132.0f, 22.0f),
            slot("worldclock", 878.0f, 4.0f, 84.0f, 22.0f),
        };
    } else {
        // Top bar (28 DIP): the same one line with 4 DIP gaps. The left group starts at the
        // left edge and the status group (timers, layout, volume, battery, sysmon,
        // worldclock) is anchored to the right edge.
        layout.slots = {
            slot("clock", 8.0f, 3.0f, 60.0f, 22.0f),
            slot("weather", 72.0f, 3.0f, 46.0f, 22.0f),
            slot("media", 122.0f, 3.0f, 160.0f, 22.0f),
            slot("notes", 286.0f, 3.0f, 58.0f, 22.0f),
            slot("launcher", 348.0f, 3.0f, 58.0f, 22.0f),
            slot("controlpanel", 410.0f, 3.0f, 112.0f, 22.0f),
            slot("worldclock", 8.0f, 3.0f, 84.0f, 22.0f, true),
            slot("sysmon", 96.0f, 3.0f, 132.0f, 22.0f, true),
            slot("battery", 232.0f, 3.0f, 128.0f, 22.0f, true),
            slot("volume", 364.0f, 3.0f, 64.0f, 22.0f, true),
            slot("layout", 432.0f, 3.0f, 64.0f, 22.0f, true),
            slot("timers", 500.0f, 3.0f, 60.0f, 22.0f, true),
        };
    }
    return layout;
}

float snap_surface_coordinate(float value, float origin) {
    const float pitch = kSurfaceCellSize + kSurfaceCellGap;
    const float snapped = origin + std::round((value - origin) / pitch) * pitch;
    return std::max(origin, snapped);
}

void move_slot(LayoutSlot& slot_value, float delta_x, float delta_y, float max_width) {
    const float pitch = kSurfaceCellSize + kSurfaceCellGap;
    const float raw_x = slot_value.x + delta_x;
    const float raw_y = slot_value.y + delta_y;
    if (!slot_value.anchor_right) {
        const float max_x = std::max(0.0f, max_width - slot_value.width);
        slot_value.x = std::clamp(snap_surface_coordinate(raw_x, 0.0f), 0.0f,
                                  std::floor(max_x / pitch) * pitch);
    } else {
        slot_value.x = snap_surface_coordinate(raw_x, 0.0f);
    }
    slot_value.y = snap_surface_coordinate(raw_y, 0.0f);
}

void resize_slot(LayoutSlot& slot_value, float new_width, float new_height) {
    const float pitch = kSurfaceCellSize + kSurfaceCellGap;
    const float width =
        std::max(1.0f, std::round((new_width + kSurfaceCellGap) / pitch)) * pitch - kSurfaceCellGap;
    const float height =
        std::max(1.0f, std::round((new_height + kSurfaceCellGap) / pitch)) * pitch -
        kSurfaceCellGap;
    slot_value.width = std::max(kSurfaceCellSize, width);
    slot_value.height = std::max(kSurfaceCellSize, height);
}

LayoutResult parse_layout(std::string_view text, AppMode mode) {
    LayoutResult result;
    const json root = json::parse(text.begin(), text.end(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        result.error = "layout is not valid JSON";
        return result;
    }

    Layout layout;
    layout.mode = mode;
    const auto version_it = root.find("version");
    if (version_it != root.end()) {
        if (!version_it->is_number_integer() || version_it->get<int>() != kLayoutVersion) {
            result.error = "unsupported layout version";
            return result;
        }
        layout.version = kLayoutVersion;
    }
    const auto mode_it = root.find("mode");
    if (mode_it != root.end()) {
        if (!mode_it->is_string()) {
            result.error = "'mode' must be a string";
            return result;
        }
        const auto parsed = app_mode_from_string(mode_it->get<std::string>());
        if (!parsed || *parsed != mode) {
            result.error = "layout mode does not match the surface";
            return result;
        }
    }

    const auto components_it = root.find("components");
    if (components_it == root.end() || !components_it->is_array()) {
        result.error = "layout needs a 'components' array";
        return result;
    }
    for (const auto& item : *components_it) {
        if (!item.is_object()) {
            result.error = "layout component must be an object";
            return result;
        }
        LayoutSlot placement;
        const auto id_it = item.find("id");
        if (id_it == item.end() || !id_it->is_string() || id_it->get<std::string>().empty()) {
            result.error = "layout component needs an 'id'";
            return result;
        }
        placement.id = id_it->get<std::string>();
        auto read_float = [&](const char* key, float& out) {
            const auto it = item.find(key);
            if (it == item.end()) {
                return true;
            }
            if (!it->is_number() || !std::isfinite(it->get<float>())) {
                result.error = std::string("'") + key + "' must be a number";
                return false;
            }
            out = it->get<float>();
            return true;
        };
        if (!read_float("x", placement.x) || !read_float("y", placement.y) ||
            !read_float("width", placement.width) || !read_float("height", placement.height) ||
            !read_float("minWidth", placement.min_width)) {
            return result;
        }
        if (placement.x < 0.0f || placement.y < 0.0f || placement.width <= 0.0f ||
            placement.height <= 0.0f || placement.min_width < 0.0f) {
            result.error = "layout slot position and size are out of range";
            return result;
        }
        const auto anchor_it = item.find("anchor");
        if (anchor_it != item.end()) {
            if (!anchor_it->is_string()) {
                result.error = "'anchor' must be a string";
                return result;
            }
            const std::string anchor = anchor_it->get<std::string>();
            if (anchor == "right") {
                placement.anchor_right = true;
            } else if (anchor != "left") {
                result.error = "unknown anchor '" + anchor + "'";
                return result;
            }
        }
        if (find_slot(layout, placement.id) != nullptr) {
            result.error = "duplicate component '" + placement.id + "' in layout";
            return result;
        }
        layout.slots.push_back(std::move(placement));
    }

    // Add components that are missing from an older or partial file at their default slot.
    const Layout defaults = default_layout(mode);
    for (const LayoutSlot& fallback : defaults.slots) {
        if (find_slot(layout, fallback.id) == nullptr) {
            layout.slots.push_back(fallback);
        }
    }

    result.layout = std::move(layout);
    result.ok = true;
    return result;
}

bool load_layout_file(const std::filesystem::path& file, AppMode mode, Layout& out,
                      std::string& error) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        error = "cannot open '" + to_utf8(file) + "'";
        return false;
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    LayoutResult result = parse_layout(buffer.str(), mode);
    if (!result.ok) {
        error = result.error;
        return false;
    }
    out = std::move(result.layout);
    return true;
}

bool save_layout_file(const std::filesystem::path& file, const Layout& layout, std::string& error) {
    if (!ensure_directory(file.parent_path(), error)) {
        return false;
    }
    json components = json::array();
    for (const LayoutSlot& placement : layout.slots) {
        json item = {
            {"id", placement.id},       {"x", placement.x},           {"y", placement.y},
            {"width", placement.width}, {"height", placement.height},
        };
        if (placement.anchor_right) {
            item["anchor"] = "right";
        }
        if (placement.min_width > 0.0f) {
            item["minWidth"] = placement.min_width;
        }
        components.push_back(std::move(item));
    }
    const json root = {
        {"version", kLayoutVersion},
        {"mode", std::string(to_string(layout.mode))},
        {"components", std::move(components)},
    };
    std::ofstream stream(file, std::ios::binary | std::ios::trunc);
    if (!stream) {
        error = "cannot write '" + to_utf8(file) + "'";
        return false;
    }
    stream << root.dump(2) << '\n';
    if (!stream) {
        error = "failed to write '" + to_utf8(file) + "'";
        return false;
    }
    return true;
}

LayoutSlot* find_slot(Layout& layout, std::string_view id) {
    for (LayoutSlot& placement : layout.slots) {
        if (placement.id == id) {
            return &placement;
        }
    }
    return nullptr;
}

const LayoutSlot* find_slot(const Layout& layout, std::string_view id) {
    for (const LayoutSlot& placement : layout.slots) {
        if (placement.id == id) {
            return &placement;
        }
    }
    return nullptr;
}

void arrange_layout_row(Layout& layout) {
    constexpr float kGap = kSurfaceCellGap;
    constexpr float kSide = kSurfaceCellGap * 2.0f;
    auto arrange = [&](bool anchor_right) {
        std::vector<LayoutSlot> ordered;
        for (const LayoutSlot& placement : layout.slots) {
            if (placement.anchor_right == anchor_right) {
                ordered.push_back(placement);
            }
        }
        std::stable_sort(ordered.begin(), ordered.end(),
                         [](const LayoutSlot& a, const LayoutSlot& b) { return a.x < b.x; });
        float x = kSide;
        for (LayoutSlot& placement : ordered) {
            placement.x = x;
            x += placement.width + kGap;
        }
        std::size_t index = 0;
        for (LayoutSlot& placement : layout.slots) {
            if (placement.anchor_right == anchor_right) {
                placement = ordered[index++];
            }
        }
    };
    arrange(false);
    if (layout.mode == AppMode::Bar) {
        arrange(true);
    }
}

bool layouts_equal(const Layout& a, const Layout& b) {
    if (a.mode != b.mode || a.slots.size() != b.slots.size()) {
        return false;
    }
    for (const LayoutSlot& slot_a : a.slots) {
        const LayoutSlot* slot_b = find_slot(b, slot_a.id);
        if (slot_b == nullptr || slot_a.anchor_right != slot_b->anchor_right ||
            std::fabs(slot_a.x - slot_b->x) > 1e-3f || std::fabs(slot_a.y - slot_b->y) > 1e-3f ||
            std::fabs(slot_a.width - slot_b->width) > 1e-3f ||
            std::fabs(slot_a.height - slot_b->height) > 1e-3f) {
            return false;
        }
    }
    return true;
}

} // namespace island::core
