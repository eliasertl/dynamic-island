#include "island/core/layout.hpp"

#include "island/core/paths.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace island::core {
namespace {

using json = nlohmann::json;

LayoutSlot slot(std::string id, float x, float y, float width, float height, bool right = false,
                bool icon_only = false) {
    LayoutSlot result{std::move(id), x, y, width, height, right};
    result.icon_only = icon_only;
    return result;
}

bool read_float(const json& item, const char* key, float& out, std::string& error,
                const std::string& context) {
    const auto it = item.find(key);
    if (it == item.end()) {
        return true;
    }
    if (!it->is_number() || !std::isfinite(it->get<float>())) {
        error = context + " '" + key + "' must be a number";
        return false;
    }
    out = it->get<float>();
    return true;
}

bool read_bool(const json& item, const char* key, bool& out, std::string& error,
               const std::string& context) {
    const auto it = item.find(key);
    if (it == item.end()) {
        return true;
    }
    if (!it->is_boolean()) {
        error = context + " '" + key + "' must be a boolean";
        return false;
    }
    out = it->get<bool>();
    return true;
}

} // namespace

bool row_align_valid(std::string_view text) {
    return text == "left" || text == "center" || text == "right";
}

Layout default_layout(AppMode mode) {
    Layout layout;
    layout.version = kLayoutFileVersion;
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
            slot("wifi", 410.0f, 4.0f, 120.0f, 22.0f),
            slot("bluetooth", 534.0f, 4.0f, 44.0f, 22.0f, false, true),
            slot("controlpanel", 582.0f, 4.0f, 112.0f, 22.0f),
            slot("layout", 698.0f, 4.0f, 64.0f, 22.0f),
            slot("timers", 766.0f, 4.0f, 60.0f, 22.0f),
            slot("volume", 830.0f, 4.0f, 64.0f, 22.0f),
            slot("battery", 898.0f, 4.0f, 128.0f, 22.0f),
            slot("sysmon", 1030.0f, 4.0f, 132.0f, 22.0f),
            slot("worldclock", 1166.0f, 4.0f, 84.0f, 22.0f),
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
            slot("wifi", 410.0f, 3.0f, 120.0f, 22.0f),
            slot("bluetooth", 534.0f, 3.0f, 44.0f, 22.0f, false, true),
            slot("controlpanel", 582.0f, 3.0f, 112.0f, 22.0f),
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
        if (!version_it->is_number_integer()) {
            result.error = "layout version must be an integer";
            return result;
        }
        const int version = version_it->get<int>();
        if (version < 1 || version > kLayoutFileVersion) {
            result.error = "unsupported layout version";
            return result;
        }
    }
    layout.version = kLayoutFileVersion;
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

    // Row options (version 4). Missing fields keep today's look.
    const auto align_it = root.find("rowAlign");
    if (align_it != root.end()) {
        if (!align_it->is_string() || !row_align_valid(align_it->get<std::string>())) {
            result.error = "'rowAlign' must be left, center or right";
            return result;
        }
        layout.row_align = align_it->get<std::string>();
    }
    if (!read_float(root, "barHeight", layout.bar_height, result.error, "layout") ||
        !read_float(root, "barPadding", layout.bar_padding, result.error, "layout") ||
        !read_float(root, "rowGap", layout.row_gap, result.error, "layout") ||
        !read_float(root, "iconSize", layout.icon_size, result.error, "layout") ||
        !read_float(root, "textSize", layout.text_size, result.error, "layout")) {
        return result;
    }
    if (layout.bar_height < kMinBarHeight || layout.bar_height > kMaxBarHeight ||
        layout.bar_padding < 0.0f || layout.bar_padding > kMaxBarPadding ||
        layout.row_gap < kMinRowGap || layout.row_gap > kMaxRowGap ||
        layout.icon_size < kMinIconSize || layout.icon_size > kMaxIconSize ||
        layout.text_size < 0.0f || layout.text_size > kMaxTextSize) {
        result.error = "layout row options are out of range";
        return result;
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
        if (!read_float(item, "x", placement.x, result.error, "layout component") ||
            !read_float(item, "y", placement.y, result.error, "layout component") ||
            !read_float(item, "width", placement.width, result.error, "layout component") ||
            !read_float(item, "height", placement.height, result.error, "layout component") ||
            !read_float(item, "minWidth", placement.min_width, result.error, "layout component") ||
            !read_bool(item, "hidden", placement.hidden, result.error, "layout component") ||
            !read_bool(item, "iconOnly", placement.icon_only, result.error, "layout component") ||
            !read_bool(item, "textOnly", placement.text_only, result.error, "layout component") ||
            !read_bool(item, "separator", placement.separator, result.error, "layout component")) {
            return result;
        }
        if (placement.x < 0.0f || placement.y < 0.0f || placement.width <= 0.0f ||
            placement.height <= 0.0f || placement.min_width < 0.0f) {
            result.error = "layout slot position and size are out of range";
            return result;
        }
        if (placement.separator &&
            (placement.hidden || placement.icon_only || placement.text_only)) {
            result.error =
                "separator '" + placement.id + "' cannot be hidden, icon-only or text-only";
            return result;
        }
        if (placement.icon_only && placement.text_only) {
            result.error = "slot '" + placement.id + "' cannot be icon-only and text-only";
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
    // The Wi-Fi and Bluetooth elements join before the Control Panel slot (layout v5).
    const int source_version = version_it != root.end() ? version_it->get<int>() : 1;
    const Layout defaults = default_layout(mode);
    for (const LayoutSlot& fallback : defaults.slots) {
        if (find_slot(layout, fallback.id) != nullptr) {
            continue;
        }
        const bool new_element = fallback.id == "wifi" || fallback.id == "bluetooth";
        LayoutSlot* control_panel = find_slot(layout, "controlpanel");
        if (source_version < 5 && new_element && control_panel != nullptr) {
            std::size_t index = static_cast<std::size_t>(control_panel - layout.slots.data());
            if (fallback.id == "bluetooth") {
                const LayoutSlot* wifi = find_slot(layout, "wifi");
                if (wifi != nullptr && wifi > layout.slots.data() && wifi < control_panel) {
                    index = static_cast<std::size_t>(wifi - layout.slots.data()) + 1;
                }
            }
            layout.slots.insert(layout.slots.begin() + static_cast<std::ptrdiff_t>(index),
                                fallback);
        } else {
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
        if (placement.hidden) {
            item["hidden"] = true;
        }
        if (placement.icon_only) {
            item["iconOnly"] = true;
        }
        if (placement.text_only) {
            item["textOnly"] = true;
        }
        if (placement.separator) {
            item["separator"] = true;
        }
        components.push_back(std::move(item));
    }
    const json root = {
        {"version", kLayoutFileVersion},       {"mode", std::string(to_string(layout.mode))},
        {"rowAlign", layout.row_align},        {"barHeight", layout.bar_height},
        {"barPadding", layout.bar_padding},    {"rowGap", layout.row_gap},
        {"iconSize", layout.icon_size},        {"textSize", layout.text_size},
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
    const bool split = layout.mode == AppMode::Bar && layout.row_align == "left";
    auto arrange = [&](bool anchor_right) {
        std::vector<LayoutSlot> ordered;
        for (const LayoutSlot& placement : layout.slots) {
            if (!split || placement.anchor_right == anchor_right) {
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
            if (!split || placement.anchor_right == anchor_right) {
                placement = ordered[index++];
            }
        }
    };
    if (split) {
        arrange(false);
        arrange(true);
    } else {
        arrange(false);
    }
}

std::string insert_separator(Layout& layout, std::size_t before_index, float x) {
    if (before_index > layout.slots.size()) {
        return {};
    }
    int counter = 1;
    auto make_id = [&] {
        std::string id;
        do {
            id = "separator-" + std::to_string(counter++);
        } while (find_slot(layout, id) != nullptr);
        return id;
    };
    LayoutSlot separator;
    separator.id = make_id();
    separator.separator = true;
    separator.x = std::max(0.0f, x);
    separator.y = layout.mode == AppMode::Bar ? 3.0f : 4.0f;
    separator.width = 16.0f;
    separator.height = 22.0f;
    const std::string id = separator.id;
    layout.slots.insert(layout.slots.begin() + static_cast<std::ptrdiff_t>(before_index),
                        std::move(separator));
    return id;
}

bool remove_separator(Layout& layout, std::string_view id) {
    for (auto it = layout.slots.begin(); it != layout.slots.end(); ++it) {
        if (it->id == id && it->separator) {
            layout.slots.erase(it);
            return true;
        }
    }
    return false;
}

bool move_slot_order(Layout& layout, std::string_view id, int new_index) {
    const auto it = std::find_if(layout.slots.begin(), layout.slots.end(),
                                 [&](const LayoutSlot& placement) { return placement.id == id; });
    if (it == layout.slots.end()) {
        return false;
    }
    const int old_index = static_cast<int>(it - layout.slots.begin());
    const int target = std::clamp(new_index, 0, static_cast<int>(layout.slots.size()) - 1);
    if (target == old_index) {
        return false;
    }
    LayoutSlot moved = *it;
    layout.slots.erase(it);
    layout.slots.insert(layout.slots.begin() + target, std::move(moved));
    return true;
}

bool layouts_equal(const Layout& a, const Layout& b) {
    if (a.mode != b.mode || a.slots.size() != b.slots.size() || a.row_align != b.row_align ||
        std::fabs(a.bar_height - b.bar_height) > 1e-3f ||
        std::fabs(a.bar_padding - b.bar_padding) > 1e-3f ||
        std::fabs(a.row_gap - b.row_gap) > 1e-3f || std::fabs(a.icon_size - b.icon_size) > 1e-3f ||
        std::fabs(a.text_size - b.text_size) > 1e-3f) {
        return false;
    }
    for (const LayoutSlot& slot_a : a.slots) {
        const LayoutSlot* slot_b = find_slot(b, slot_a.id);
        if (slot_b == nullptr || slot_a.anchor_right != slot_b->anchor_right ||
            slot_a.hidden != slot_b->hidden || slot_a.icon_only != slot_b->icon_only ||
            slot_a.text_only != slot_b->text_only || slot_a.separator != slot_b->separator ||
            std::fabs(slot_a.x - slot_b->x) > 1e-3f || std::fabs(slot_a.y - slot_b->y) > 1e-3f ||
            std::fabs(slot_a.width - slot_b->width) > 1e-3f ||
            std::fabs(slot_a.height - slot_b->height) > 1e-3f ||
            std::fabs(slot_a.min_width - slot_b->min_width) > 1e-3f) {
            return false;
        }
    }
    return true;
}

} // namespace island::core
