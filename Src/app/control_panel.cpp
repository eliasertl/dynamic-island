#include "control_panel.hpp"

#include "island/core/text.hpp"
#include "island/platform/brightness.hpp"
#include "island/platform/quick_settings.hpp"
#include "island/platform/volume.hpp"

#include <shellapi.h>
#include <spdlog/spdlog.h>
#include <wincodec.h>
#include <windows.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <mutex>
#include <string>

namespace island::app {
namespace {

// macOS Control Center metrics (D-045, D-047, D-048, D-049): 340 DIP panel (14 + 4 x 72 +
// 3 x 8 + 14), 13 / 11 DIP type, 40 DIP round icon chips with 28 DIP glyphs and 32 DIP glyphs
// on the 1x1 round tiles. Every tile and the solid panel fallback share the 1x1 radius: half of
// the 72 DIP module (36 DIP).
constexpr float kControlPanelPad = island::shell::kControlPanelPad;
constexpr float kTileRadius = island::shell::kControlPanelCell * 0.5f;
constexpr float kPanelRadius = kTileRadius;
constexpr float kTitleSize = 13.0f;
constexpr float kValueSize = 11.0f;
constexpr float kErrorSize = 11.0f;
constexpr float kGallerySize = 11.0f;
constexpr float kChipSize = 40.0f;
// Glyphs sit a little inside their background: 28 DIP in the 40 DIP chip, 32 DIP on the 72 DIP
// round tiles (D-049).
constexpr float kChipGlyph = 28.0f;
constexpr float kRoundGlyph = 32.0f;
constexpr int kArtworkPixels = 128;
constexpr float kFooterButtonHeight = 28.0f;
constexpr float kFooterGap = 8.0f;
constexpr float kFooterSettingsWidth = 88.0f;
constexpr float kFooterControlsWidth = 104.0f;
constexpr float kFooterResetWidth = 60.0f;
constexpr float kFooterDoneWidth = 64.0f;
constexpr float kFooterSize = 12.0f;
constexpr float kGalleryTitleHeight = 16.0f;
constexpr float kGalleryChipHeight = 26.0f;
constexpr float kGalleryGap = 4.0f;
constexpr float kGalleryTopGap = 10.0f;
constexpr float kErrorGap = 6.0f;
constexpr float kErrorHeight = 18.0f;
// Control Center background: blur-only shadow with a 12 DIP alpha fade on every edge (D-046).
constexpr float kBlurFade = 12.0f;

struct BuiltinInfo {
    const char* id;
    const wchar_t* symbol;
    const wchar_t* title;
    int w;
    int h;
};

constexpr BuiltinInfo kBuiltins[] = {
    {"wifi", L"\uE701", L"Wi-Fi", 2, 1},
    {"bluetooth", L"\uE702", L"Bluetooth", 2, 1},
    {"nearby", L"\uE72D", L"Nearby Sharing", 2, 1},
    {"media", L"\uE768", L"Media", 2, 2},
    {"apps", L"\uE71D", L"Apps", 1, 1},
    {"layout", L"\uE80A", L"Layout", 1, 1},
    {"darkmode", L"\uE793", L"Dark Mode", 2, 1},
    {"focus", L"\uE708", L"Focus", 2, 1},
    {"display", L"\uE706", L"Display", 4, 1},
    {"sound", L"\uE767", L"Sound", 4, 1},
    {"notes", L"\uE70B", L"Notes", 1, 1},
    {"timers", L"\uE916", L"Timers", 1, 1},
    {"calculator", L"\uE8EF", L"Calculator", 1, 1},
    {"worldclock", L"\uE774", L"World clock", 1, 1},
};

const BuiltinInfo* builtin_info(std::string_view id) {
    for (const BuiltinInfo& info : kBuiltins) {
        if (id == info.id) {
            return &info;
        }
    }
    return nullptr;
}

std::wstring to_wide(std::string_view text) {
    return island::core::utf8_to_wide(text);
}

bool contains(const island::ui::RectF& rect, float x, float y) {
    return x >= rect.left && x <= rect.right && y >= rect.top && y <= rect.bottom;
}

island::core::Color with_alpha(island::core::Color color, float alpha) {
    color.a = alpha;
    return color;
}

island::core::Color mix(const island::core::Color& a, const island::core::Color& b, float t) {
    return island::core::Color{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t,
                               a.a + (b.a - a.a) * t};
}

island::core::Color white(float alpha = 1.0f) {
    return island::core::Color{1.0f, 1.0f, 1.0f, alpha};
}

island::core::Color black(float alpha = 1.0f) {
    return island::core::Color{0.0f, 0.0f, 0.0f, alpha};
}

// macOS Control Center module palette: translucent neutral gray per theme, subtle edge, and
// the dark blue used for the white tile's text and glyphs.
island::core::Color neutral_module(bool dark) {
    return dark ? white(0.13f) : black(0.07f);
}
island::core::Color module_border(bool dark) {
    return dark ? white(0.06f) : black(0.05f);
}
island::core::Color active_blue(const island::core::Color& accent, bool dark) {
    return mix(accent, black(1.0f), dark ? 0.20f : 0.16f);
}

/// Shorten text with an ellipsis when it does not fit the available width.
std::wstring ellipsize(island::ui::Renderer& renderer, const std::wstring& text, float size,
                       int weight, float max_width) {
    if (max_width <= 0.0f || renderer.measure_text(text, size, weight) <= max_width) {
        return text;
    }
    std::wstring cut = text;
    while (!cut.empty() && renderer.measure_text(cut + L"\u2026", size, weight) > max_width) {
        cut.pop_back();
    }
    return cut + L"\u2026";
}

/// Draw a squircle with a subtle 1 DIP border (outer border colour, inner fill), keeping
/// concentric corner radii (inner = outer - 1).
void draw_tile_surface(island::ui::Renderer& renderer, const island::ui::RectF& rect, float radius,
                       float exponent, const island::core::Color& fill,
                       const island::core::Color& border) {
    renderer.fill_squircle(rect, radius, exponent, border);
    renderer.fill_squircle(rect.inset(1.0f), std::max(0.0f, radius - 1.0f), exponent, fill);
}

/// Corner shapes (D-046, D-047, D-048): every tile uses the 1x1 radius (half of a 72 DIP
/// module, 36 DIP), clamped to half the shorter side. A 1x1 tile (72 DIP) becomes a full
/// circle, 2x1 pills get capsule ends, and 2x2 keeps corners because 36 DIP is less than half
/// of its side.
float tile_radius(const island::ui::RectF& rect) {
    return std::min(kTileRadius, std::min(rect.width(), rect.height()) * 0.5f);
}

/// Outline-only accent frame for edit mode; tiles stay translucent so the panel glass shows.
void draw_tile_outline(island::ui::Renderer& renderer, const island::ui::RectF& rect, float radius,
                       float exponent, bool round, const island::core::Color& color) {
    const island::ui::RectF outer{rect.left - 2.0f, rect.top - 2.0f, rect.right + 2.0f,
                                  rect.bottom + 2.0f};
    const float t = 2.0f;
    const float r = radius + 2.0f;
    const float e = round ? 2.0f : exponent;
    renderer.fill_squircle(island::ui::RectF{outer.left, outer.top, outer.right, outer.top + t}, r,
                           e, color);
    renderer.fill_squircle(
        island::ui::RectF{outer.left, outer.bottom - t, outer.right, outer.bottom}, r, e, color);
    renderer.fill_squircle(island::ui::RectF{outer.left, outer.top, outer.left + t, outer.bottom},
                           r, e, color);
    renderer.fill_squircle(island::ui::RectF{outer.right - t, outer.top, outer.right, outer.bottom},
                           r, e, color);
}

bool tile_is_round(int w, int h) {
    return (w == 1 && h == 1) || (w == 2 && h == 1);
}

float tile_exponent(int w, int h, float exponent) {
    return tile_is_round(w, h) ? 2.0f : exponent;
}

/// Inactive module surface: glass in Blur and Liquid modes, flat neutral otherwise. Hover and
/// press add a light ink overlay on glass.
island::core::Color hover_overlay(bool dark, bool pressed) {
    return dark ? white(pressed ? 0.16f : 0.10f) : black(pressed ? 0.12f : 0.06f);
}
void draw_glass_tile(island::ui::Renderer& renderer, const island::ui::RectF& rect, float radius,
                     float exponent, const island::core::Theme& theme, bool dark,
                     core::GlassMode glass, bool hovered, bool pressed) {
    renderer.draw_squircle_glass(rect, radius, exponent, theme, dark, glass);
    if (hovered || pressed) {
        renderer.fill_squircle(rect, radius, exponent, hover_overlay(dark, pressed));
    }
}

std::array<island::ui::RectF, 3> media_button_rects(const island::ui::RectF& rect) {
    // Plain glyph-only transport row at the bottom of the 2x2 tile (D-047).
    const float size = 34.0f;
    const float gap = 6.0f;
    const float total = size * 3.0f + gap * 2.0f;
    const float left = rect.left + (rect.width() - total) * 0.5f;
    const float top = rect.bottom - size - 10.0f;
    return {island::ui::RectF{left, top, left + size, top + size},
            island::ui::RectF{left + size + gap, top, left + size * 2.0f + gap, top + size},
            island::ui::RectF{left + (size + gap) * 2.0f, top, left + (size + gap) * 2.0f + size,
                              top + size}};
}

island::ui::RectF sound_mute_rect(const island::ui::RectF& rect) {
    // Starts past the widest knob position (track ends at right - 88, knob radius 7).
    const float mid = rect.bottom - 24.0f;
    return island::ui::RectF{rect.right - 81.0f, mid - 15.0f, rect.right - 51.0f, mid + 15.0f};
}

island::ui::RectF sound_output_rect(const island::ui::RectF& rect) {
    const float mid = rect.bottom - 24.0f;
    return island::ui::RectF{rect.right - 46.0f, mid - 16.0f, rect.right - 14.0f, mid + 16.0f};
}

/// Decode arbitrary image bytes into a square cover-cropped BGRA image for the media tile.
bool decode_artwork_cover(const std::vector<std::uint8_t>& bytes, int target,
                          std::vector<std::uint8_t>& out) {
    using Microsoft::WRL::ComPtr;
    if (bytes.empty() || target <= 0) {
        return false;
    }
    ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory)))) {
        return false;
    }
    ComPtr<IWICStream> stream;
    if (FAILED(factory->CreateStream(&stream)) || stream == nullptr ||
        FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(bytes.data()),
                                            static_cast<DWORD>(bytes.size())))) {
        return false;
    }
    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad,
                                                &decoder)) ||
        decoder == nullptr) {
        return false;
    }
    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, &frame)) || frame == nullptr) {
        return false;
    }
    UINT source_w = 0;
    UINT source_h = 0;
    if (FAILED(frame->GetSize(&source_w, &source_h)) || source_w == 0 || source_h == 0) {
        return false;
    }
    const double scale =
        std::max(static_cast<double>(target) / source_w, static_cast<double>(target) / source_h);
    const UINT scaled_w =
        std::max<UINT>(static_cast<UINT>(target), static_cast<UINT>(std::ceil(source_w * scale)));
    const UINT scaled_h =
        std::max<UINT>(static_cast<UINT>(target), static_cast<UINT>(std::ceil(source_h * scale)));
    ComPtr<IWICBitmapScaler> scaler;
    if (FAILED(factory->CreateBitmapScaler(&scaler)) || scaler == nullptr ||
        FAILED(scaler->Initialize(frame.Get(), scaled_w, scaled_h,
                                  WICBitmapInterpolationModeHighQualityCubic))) {
        return false;
    }
    ComPtr<IWICBitmapClipper> clipper;
    if (FAILED(factory->CreateBitmapClipper(&clipper)) || clipper == nullptr) {
        return false;
    }
    const WICRect crop{static_cast<INT>((scaled_w - static_cast<UINT>(target)) / 2),
                       static_cast<INT>((scaled_h - static_cast<UINT>(target)) / 2), target,
                       target};
    if (FAILED(clipper->Initialize(scaler.Get(), &crop))) {
        return false;
    }
    ComPtr<IWICFormatConverter> converter;
    if (FAILED(factory->CreateFormatConverter(&converter)) || converter == nullptr ||
        FAILED(converter->Initialize(clipper.Get(), GUID_WICPixelFormat32bppBGRA,
                                     WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeCustom))) {
        return false;
    }
    out.resize(static_cast<std::size_t>(target) * static_cast<std::size_t>(target) * 4);
    if (FAILED(converter->CopyPixels(nullptr, static_cast<UINT>(target) * 4,
                                     static_cast<UINT>(out.size()), out.data()))) {
        return false;
    }
    for (std::size_t i = 3; i < out.size(); i += 4) {
        out[i] = 255;
    }
    return true;
}

} // namespace

struct ControlPanel::WorkerState {
    std::mutex mutex;
    bool cancelled = false;
    bool applied = false;
    bool have_radios = false;
    platform::RadioStates radios;
    std::wstring ssid;
    bool have_focus = false;
    platform::ToggleState focus;
    bool have_nearby = false;
    platform::ToggleState nearby;
    std::string failure;
};

ControlPanel::ControlPanel() = default;

ControlPanel::~ControlPanel() {
    if (worker_ != nullptr) {
        std::lock_guard<std::mutex> lock(worker_->mutex);
        worker_->cancelled = true;
    }
    if (worker_thread_.joinable()) {
        worker_thread_.join();
    }
}

void ControlPanel::init(ControlPanelHost host) {
    host_ = std::move(host);
    load_layout();
    refresh_media_and_media_volume();
}

shell::DesktopGrid ControlPanel::grid() const {
    // macOS Control Center geometry (D-045): 72 DIP modules, 8 DIP gaps, 14 DIP inset. DPI
    // scaling comes from the window renderer, so the grid stays in DIPs.
    return shell::DesktopGrid{shell::kControlPanelCell, shell::kControlPanelGap};
}

float ControlPanel::width_dip() const {
    const shell::DesktopGrid g = grid();
    return shell::control_panel_width(g.cell_size, g.gap);
}

std::vector<std::string> ControlPanel::gallery_ids() const {
    std::vector<std::string> available;
    for (const BuiltinInfo& info : kBuiltins) {
        if (shell::find_control_tile(layout_, info.id) == nullptr) {
            available.emplace_back(info.id);
        }
    }
    if (host_.extension_ids) {
        for (const std::string& id : host_.extension_ids()) {
            if (!is_builtin(id) && shell::find_control_tile(layout_, id) == nullptr) {
                available.push_back(id);
            }
        }
    }
    return available;
}

float ControlPanel::gallery_height() const {
    if (!edit_mode_) {
        return 0.0f;
    }
    const int count = static_cast<int>(gallery_ids().size());
    if (count == 0) {
        return 0.0f;
    }
    const int rows = (count + 1) / 2;
    return kGalleryTopGap + kGalleryTitleHeight + 6.0f +
           static_cast<float>(rows) * kGalleryChipHeight +
           static_cast<float>(rows - 1) * kGalleryGap;
}

float ControlPanel::height_dip() const {
    const shell::DesktopGrid g = grid();
    const float grid_height =
        shell::control_panel_height(g.cell_size, g.gap, shell::control_panel_rows(layout_));
    const float error = last_error_.empty() ? 0.0f : kErrorGap + kErrorHeight;
    return grid_height + gallery_height() + kFooterGap + kFooterButtonHeight + error +
           kControlPanelPad;
}

void ControlPanel::show_error(std::wstring error) {
    if (error == last_error_) {
        return;
    }
    const bool height_changed = error.empty() != last_error_.empty();
    last_error_ = std::move(error);
    dirty_ = true;
    if (height_changed && host_.layout_changed) {
        host_.layout_changed();
    }
}

void ControlPanel::load_layout() {
    const std::filesystem::path file = host_.layouts_dir / "controlpanel.json";
    std::error_code ec;
    std::string error;
    shell::ControlPanelLayout loaded;
    bool loaded_ok = false;
    if (std::filesystem::exists(file, ec)) {
        if (shell::load_control_panel_layout(file, loaded, error)) {
            loaded_ok = true;
        } else {
            spdlog::warn("Control Panel layout load failed: {}; using defaults", error);
        }
    }
    if (!loaded_ok) {
        loaded = shell::default_control_panel_layout();
    }
    // Extension widgets join the grid at the first free cell.
    std::vector<std::string> ids;
    if (host_.extension_ids) {
        ids = host_.extension_ids();
    }
    // Extension tiles are added to a fresh default layout only. A saved layout is used as it
    // is, so a removed extension tile stays removed.
    if (!loaded_ok) {
        shell::ensure_control_tiles(loaded, ids);
        std::string save_error;
        if (!shell::save_control_panel_layout(file, loaded, save_error)) {
            spdlog::warn("Control Panel layout seed failed: {}", save_error);
        }
        spdlog::info("Control Panel layout written with the default tiles");
    }
    layout_ = std::move(loaded);
    dirty_ = true;
}

void ControlPanel::after_layout_change(bool relayout) {
    std::string error;
    const std::filesystem::path file = host_.layouts_dir / "controlpanel.json";
    if (!shell::save_control_panel_layout(file, layout_, error)) {
        spdlog::warn("Control Panel layout save failed: {}", error);
    }
    dirty_ = true;
    if (relayout && host_.layout_changed) {
        host_.layout_changed();
    } else if (host_.wake) {
        host_.wake();
    }
}

void ControlPanel::set_edit_mode(bool edit) {
    if (edit_mode_ == edit) {
        return;
    }
    dragging_ = false;
    drag_tile_.clear();
    pressed_tile_.clear();
    edit_mode_ = edit;
    keyboard_mode_ = false;
    focus_tile_.clear();
    show_error(L"");
    after_layout_change(true);
}

void ControlPanel::reload() {
    load_layout();
    refresh_media_and_media_volume();
    refresh_states();
}

void ControlPanel::refresh_media_and_media_volume() {
    if (host_.media_state) {
        media_ = host_.media_state();
    }
    platform::VolumeState volume;
    volume_available_ = platform::get_volume(volume);
    if (volume_available_) {
        volume_ = volume.level;
        volume_muted_ = volume.muted;
    }
    brightness_available_ = platform::get_brightness(brightness_) && brightness_ >= 0;
    nearby_ = platform::get_nearby_sharing();
}

void ControlPanel::refresh_media() {
    if (host_.media_state) {
        media_ = host_.media_state();
    }
    dirty_ = true;
}

void ControlPanel::run_job(std::function<void(std::shared_ptr<WorkerState>)> job) {
    if (worker_thread_.joinable()) {
        worker_thread_.join();
    }
    auto state = std::make_shared<WorkerState>();
    worker_ = state;
    auto wake = host_.wake;
    worker_thread_ = std::thread([state, wake, job = std::move(job)] {
        job(state);
        if (wake) {
            wake();
        }
    });
}

void ControlPanel::refresh_states() {
    run_job([](std::shared_ptr<WorkerState> state) {
        const platform::RadioStates radios = platform::get_radio_states();
        const std::wstring ssid = radios.wifi.on ? platform::get_wifi_ssid() : std::wstring();
        const platform::ToggleState focus = platform::get_focus();
        const platform::ToggleState nearby = platform::get_nearby_sharing();
        std::lock_guard<std::mutex> lock(state->mutex);
        if (state->cancelled) {
            return;
        }
        state->radios = radios;
        state->ssid = ssid;
        state->have_radios = true;
        state->focus = focus;
        state->have_focus = true;
        state->nearby = nearby;
        state->have_nearby = true;
    });
}

void ControlPanel::poll() {
    if (worker_thread_.joinable()) {
        worker_thread_.join();
    }
    if (worker_ == nullptr) {
        return;
    }
    std::lock_guard<std::mutex> lock(worker_->mutex);
    if (worker_->cancelled || worker_->applied) {
        return;
    }
    worker_->applied = true;
    if (worker_->have_radios) {
        wifi_ = worker_->radios.wifi;
        bluetooth_ = worker_->radios.bluetooth;
        wifi_ssid_ = worker_->ssid;
        if (!wifi_.available) {
            wifi_.detail = L"Unavailable";
        }
    }
    if (worker_->have_focus) {
        focus_ = worker_->focus;
        if (!focus_.available) {
            focus_.detail = L"Unavailable";
        }
    }
    if (worker_->have_nearby) {
        nearby_ = worker_->nearby;
    }
    if (!worker_->failure.empty()) {
        show_error(to_wide(worker_->failure));
    }
    pending_.clear();
    dirty_ = true;
}

void ControlPanel::reset_transient() {
    edit_mode_ = false;
    dragging_ = false;
    drag_tile_.clear();
    slider_drag_.clear();
    pressed_tile_.clear();
    hover_tile_.clear();
    keyboard_mode_ = false;
    focus_tile_.clear();
    show_error(L"");
    pending_.clear();
}

bool ControlPanel::is_builtin(const std::string& id) const {
    return builtin_info(id) != nullptr;
}

bool ControlPanel::is_extension_id(const std::string& id) const {
    if (is_builtin(id)) {
        return false;
    }
    if (host_.extension_ids) {
        for (const std::string& ext : host_.extension_ids()) {
            if (ext == id) {
                return true;
            }
        }
    }
    return false;
}

void ControlPanel::toggle_radio(const std::string& id) {
    pending_ = id;
    show_error(L"");
    dirty_ = true;
    run_job([id](std::shared_ptr<WorkerState> state) {
        std::string error;
        const platform::RadioStates before = platform::get_radio_states();
        bool target_wifi = before.wifi.on;
        bool target_bt = before.bluetooth.on;
        if (id == "wifi") {
            target_wifi = !before.wifi.on;
            if (!before.wifi.available) {
                target_wifi = true;
            }
        } else if (id == "bluetooth") {
            target_bt = !before.bluetooth.on;
            if (!before.bluetooth.available) {
                target_bt = true;
            }
        }
        std::string failure;
        if (!platform::set_radio(target_wifi, target_bt, false, error)) {
            spdlog::warn("Control Panel toggle '{}' failed: {}", id, error);
            failure = "Could not change the radio state.";
        }
        const platform::RadioStates radios = platform::get_radio_states();
        const std::wstring ssid = radios.wifi.on ? platform::get_wifi_ssid() : std::wstring();
        std::lock_guard<std::mutex> lock(state->mutex);
        state->radios = radios;
        state->ssid = ssid;
        state->have_radios = true;
        state->failure = failure;
    });
}

void ControlPanel::open_snap_layouts() {
    // Windows' own snap layouts flyout (Win+Z). Release the flyout first so it does not
    // cover the zones.
    if (host_.close_flyout) {
        host_.close_flyout();
    }
    INPUT inputs[4]{};
    for (INPUT& input : inputs) {
        input.type = INPUT_KEYBOARD;
    }
    inputs[0].ki.wVk = VK_LWIN;
    inputs[1].ki.wVk = 'Z';
    inputs[2].ki.wVk = 'Z';
    inputs[2].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[3].ki.wVk = VK_LWIN;
    inputs[3].ki.dwFlags = KEYEVENTF_KEYUP;
    if (SendInput(4, inputs, sizeof(INPUT)) != 4) {
        show_error(L"Could not open the snap layouts.");
    }
}

void ControlPanel::toggle_widget(const std::string& id, const island::ui::RectF& rect) {
    (void)rect;
    show_error(L"");
    if (is_extension_id(id)) {
        // Extension tiles call click() in the app and then request a redraw.
        if (host_.extension_click) {
            host_.extension_click(id);
        }
        return;
    }
    if (id == "wifi" || id == "bluetooth") {
        toggle_radio(id);
        return;
    }
    if (id == "nearby") {
        if (!platform::open_settings_page(L"ms-settings:nearbysharing")) {
            show_error(L"Could not open Nearby Sharing settings.");
        }
        nearby_ = platform::get_nearby_sharing();
        dirty_ = true;
        return;
    }
    if (id == "darkmode") {
        const bool current = host_.app_dark ? host_.app_dark() : dark_;
        if (host_.set_app_dark) {
            host_.set_app_dark(!current);
        }
        dirty_ = true;
        return;
    }
    if (id == "focus") {
        if (!focus_.available) {
            show_error(L"Focus sessions are not available on this Windows build.");
            return;
        }
        const bool target = !focus_.on;
        pending_ = id;
        dirty_ = true;
        run_job([target](std::shared_ptr<WorkerState> state) {
            std::string failure;
            if (!platform::set_focus(target)) {
                failure = "Could not change the Focus session.";
            }
            const platform::ToggleState focus = platform::get_focus();
            std::lock_guard<std::mutex> lock(state->mutex);
            if (focus.available) {
                state->focus = focus;
                state->have_focus = true;
            }
            state->failure = failure;
        });
        return;
    }
    if (id == "media") {
        if (host_.media_command) {
            host_.media_command(0);
        }
        return;
    }
    if (id == "apps") {
        if (host_.toggle_launcher) {
            host_.toggle_launcher();
        }
    } else if (id == "layout") {
        open_snap_layouts();
    } else if (id == "notes") {
        if (host_.toggle_notes) {
            host_.toggle_notes();
        }
    } else if (id == "timers") {
        if (host_.start_timers) {
            host_.start_timers();
        }
    } else if (id == "calculator") {
        const HINSTANCE result =
            ShellExecuteW(nullptr, L"open", L"calc.exe", nullptr, nullptr, SW_SHOWNORMAL);
        if (reinterpret_cast<INT_PTR>(result) <= 32) {
            show_error(L"Could not start Calculator.");
        }
    } else if (id == "worldclock") {
        if (host_.open_world_clock) {
            host_.open_world_clock();
        }
    }
}

island::ui::RectF ControlPanel::slider_track_rect(const std::string& id,
                                                  const island::ui::RectF& rect) const {
    const float y = rect.bottom - 27.0f;
    if (id == "sound") {
        return island::ui::RectF{rect.left + 42.0f, y, rect.right - 88.0f, y + 6.0f};
    }
    return island::ui::RectF{rect.left + 42.0f, y, rect.right - 48.0f, y + 6.0f};
}

bool ControlPanel::apply_slider(const std::string& id, const island::ui::RectF& rect, float x) {
    const island::ui::RectF track = slider_track_rect(id, rect);
    const float value = std::clamp((x - track.left) / std::max(1.0f, track.width()), 0.0f, 1.0f);
    if (id == "sound") {
        if (!volume_available_) {
            return false;
        }
        if (platform::set_volume(value)) {
            if (volume_muted_) {
                platform::set_mute(false);
            }
            volume_ = value;
            volume_muted_ = false;
        } else {
            show_error(L"Could not change the volume.");
        }
    } else {
        if (!brightness_available_) {
            return false;
        }
        const int percent = static_cast<int>(std::lround(value * 100.0f));
        if (platform::set_brightness(percent)) {
            brightness_ = percent;
        } else {
            show_error(L"Could not change the brightness.");
        }
    }
    dirty_ = true;
    return true;
}

void ControlPanel::move_focus(int step) {
    if (layout_.tiles.empty()) {
        return;
    }
    int index = -1;
    for (std::size_t i = 0; i < layout_.tiles.size(); ++i) {
        if (layout_.tiles[i].id == focus_tile_) {
            index = static_cast<int>(i);
            break;
        }
    }
    if (index < 0) {
        index = step >= 0 ? 0 : static_cast<int>(layout_.tiles.size()) - 1;
    } else {
        const int count = static_cast<int>(layout_.tiles.size());
        index = ((index + step) % count + count) % count;
    }
    focus_tile_ = layout_.tiles[static_cast<std::size_t>(index)].id;
    keyboard_mode_ = true;
    dirty_ = true;
    if (host_.wake) {
        host_.wake();
    }
}

void ControlPanel::activate_focused() {
    const shell::ControlPanelTile* tile = shell::find_control_tile(layout_, focus_tile_);
    if (tile == nullptr) {
        return;
    }
    const shell::DesktopGrid g = grid();
    const island::ui::RectF rect =
        shell::control_tile_rect(*tile, kControlPanelPad, kControlPanelPad, g.cell_size, g.gap);
    if (tile->id == "media") {
        if (host_.media_command) {
            host_.media_command(0);
        }
        return;
    }
    if (tile->id == "sound") {
        if (volume_available_ && platform::set_mute(!volume_muted_)) {
            refresh_media_and_media_volume();
        } else if (volume_available_) {
            show_error(L"Could not change the mute state.");
        }
        dirty_ = true;
        return;
    }
    if (tile->id == "display") {
        return; // sliders need the pointer
    }
    toggle_widget(tile->id, rect);
    if (host_.wake) {
        host_.wake();
    }
}

void ControlPanel::on_mouse_down(float x, float y) {
    keyboard_mode_ = false;
    if (!contains(hits_.panel, x, y)) {
        return;
    }
    if (contains(hits_.settings_button, x, y)) {
        if (host_.open_settings) {
            host_.open_settings();
        }
        return;
    }
    if (contains(hits_.footer_button, x, y)) {
        set_edit_mode(!edit_mode_);
        return;
    }
    if (edit_mode_ && contains(hits_.reset_button, x, y)) {
        std::vector<std::string> ids =
            host_.extension_ids ? host_.extension_ids() : std::vector<std::string>{};
        shell::reset_control_panel_layout(layout_, ids);
        focus_tile_.clear();
        show_error(L"");
        after_layout_change(true);
        return;
    }
    if (edit_mode_) {
        for (const auto& [id, rect] : hits_.gallery) {
            if (contains(rect, x, y)) {
                const BuiltinInfo* info = builtin_info(id);
                const int w = info ? info->w : 1;
                const int h = info ? info->h : 1;
                if (shell::add_control_tile(layout_, id, w, h)) {
                    show_error(L"");
                    after_layout_change(true);
                } else {
                    show_error(L"No room. Remove a tile first.");
                    if (host_.wake) {
                        host_.wake();
                    }
                }
                return;
            }
        }
        for (const auto& [id, rect] : hits_.remove_buttons) {
            if (contains(rect, x, y)) {
                if (shell::remove_control_tile(layout_, id)) {
                    if (focus_tile_ == id) {
                        focus_tile_.clear();
                    }
                    show_error(L"");
                    after_layout_change(true);
                }
                return;
            }
        }
        for (const auto& [id, rect] : hits_.resize_buttons) {
            if (contains(rect, x, y)) {
                const shell::ControlPanelTile* tile = shell::find_control_tile(layout_, id);
                if (tile != nullptr) {
                    const int new_w = tile->w == 2 ? 4 : 2;
                    if (shell::resize_control_tile(layout_, id, new_w, 1)) {
                        show_error(L"");
                        after_layout_change(true);
                    } else {
                        show_error(L"No room for the wider tile.");
                        if (host_.wake) {
                            host_.wake();
                        }
                    }
                }
                return;
            }
        }
    }
    if (!last_error_.empty()) {
        show_error(L"");
        if (host_.wake) {
            host_.wake();
        }
    }
    for (const auto& [id, rect] : hits_.tiles) {
        if (!contains(rect, x, y)) {
            continue;
        }
        if (edit_mode_) {
            drag_tile_ = id;
            dragging_ = true;
            drag_moved_ = false;
            drag_start_ = island::ui::PointF{x, y};
            focus_tile_ = id;
            pressed_tile_ = id;
            if (host_.wake) {
                host_.wake();
            }
            return;
        }
        if (id == "display" || id == "sound") {
            if (id == "sound" && contains(hits_.mute_button, x, y)) {
                if (volume_available_ && platform::set_mute(!volume_muted_)) {
                    refresh_media_and_media_volume();
                } else if (volume_available_) {
                    show_error(L"Could not change the mute state.");
                }
                dirty_ = true;
                if (host_.wake) {
                    host_.wake();
                }
                return;
            }
            if (id == "sound" && contains(hits_.output_button, x, y)) {
                if (!platform::open_settings_page(L"ms-settings:sound")) {
                    show_error(L"Could not open the sound settings.");
                }
                if (host_.wake) {
                    host_.wake();
                }
                return;
            }
            slider_drag_ = id;
            pressed_tile_ = id;
            apply_slider(id, rect, x);
            if (host_.wake) {
                host_.wake();
            }
            return;
        }
        if (id == "media") {
            for (int i = 0; i < 3; ++i) {
                if (contains(hits_.media[static_cast<std::size_t>(i)], x, y)) {
                    if (host_.media_command) {
                        // Buttons: previous, play/pause, next -> commands 2, 0, 1.
                        const int command = i == 0 ? 2 : (i == 1 ? 0 : 1);
                        host_.media_command(command);
                    }
                    return;
                }
            }
            pressed_tile_ = id;
            if (host_.wake) {
                host_.wake();
            }
            return;
        }
        pressed_tile_ = id;
        toggle_widget(id, rect);
        if (host_.wake) {
            host_.wake();
        }
        return;
    }
}

void ControlPanel::on_mouse_move(float x, float y) {
    keyboard_mode_ = false;
    hover_x_ = x;
    hover_y_ = y;
    if (dragging_) {
        if (!drag_moved_ &&
            (std::fabs(x - drag_start_.x) > 6.0f || std::fabs(y - drag_start_.y) > 6.0f)) {
            drag_moved_ = true;
        }
        if (!drag_moved_) {
            return;
        }
        const shell::DesktopGrid g = grid();
        const shell::ControlPanelTile* tile = shell::find_control_tile(layout_, drag_tile_);
        if (tile == nullptr) {
            return;
        }
        int col = 0;
        int row = 0;
        shell::control_cell_at(x, y, kControlPanelPad, kControlPanelPad, g.cell_size, g.gap,
                               tile->w, tile->h, col, row);
        if (shell::move_control_tile(layout_, drag_tile_, col, row)) {
            dirty_ = true;
            after_layout_change(true);
        }
        return;
    }
    if (!slider_drag_.empty()) {
        const shell::DesktopGrid g = grid();
        const shell::ControlPanelTile* tile = shell::find_control_tile(layout_, slider_drag_);
        if (tile == nullptr) {
            slider_drag_.clear();
            return;
        }
        const island::ui::RectF rect =
            shell::control_tile_rect(*tile, kControlPanelPad, kControlPanelPad, g.cell_size, g.gap);
        apply_slider(slider_drag_, rect, x);
        if (host_.wake) {
            host_.wake();
        }
        return;
    }
    std::string hover;
    for (const auto& [id, rect] : hits_.tiles) {
        if (contains(rect, x, y)) {
            hover = id;
            break;
        }
    }
    if (hover != hover_tile_) {
        hover_tile_ = hover;
        dirty_ = true;
        if (host_.wake) {
            host_.wake();
        }
    }
}

void ControlPanel::on_mouse_up(float x, float y) {
    (void)x;
    (void)y;
    if (dragging_) {
        dragging_ = false;
        drag_tile_.clear();
        pressed_tile_.clear();
        if (edit_mode_) {
            after_layout_change(true);
        }
        if (host_.wake) {
            host_.wake();
        }
    }
    if (!slider_drag_.empty()) {
        slider_drag_.clear();
        pressed_tile_.clear();
        refresh_media_and_media_volume();
        if (host_.wake) {
            host_.wake();
        }
    }
    if (!pressed_tile_.empty()) {
        pressed_tile_.clear();
        dirty_ = true;
        if (host_.wake) {
            host_.wake();
        }
    }
}

bool ControlPanel::on_key(unsigned int vk) {
    if (vk == VK_ESCAPE && edit_mode_) {
        set_edit_mode(false);
        return true;
    }
    if (vk == VK_TAB || vk == VK_RIGHT || vk == VK_DOWN) {
        move_focus(1);
        return true;
    }
    if (vk == VK_LEFT || vk == VK_UP) {
        move_focus(-1);
        return true;
    }
    if (vk == VK_RETURN || vk == VK_SPACE) {
        if (!focus_tile_.empty()) {
            keyboard_mode_ = true;
            activate_focused();
            return true;
        }
        return false;
    }
    if (edit_mode_ && !focus_tile_.empty()) {
        if (vk == VK_DELETE || vk == VK_BACK) {
            if (shell::remove_control_tile(layout_, focus_tile_)) {
                focus_tile_.clear();
                show_error(L"");
                after_layout_change(true);
            }
            return true;
        }
        if (vk == 'R') {
            const shell::ControlPanelTile* tile = shell::find_control_tile(layout_, focus_tile_);
            if (tile != nullptr && shell::control_tile_can_resize(tile->id)) {
                const int new_w = tile->w == 2 ? 4 : 2;
                if (shell::resize_control_tile(layout_, tile->id, new_w, 1)) {
                    show_error(L"");
                    after_layout_change(true);
                } else {
                    show_error(L"No room for the wider tile.");
                    if (host_.wake) {
                        host_.wake();
                    }
                }
            }
            return true;
        }
    }
    return false;
}

void ControlPanel::render_toggle(island::ui::Renderer& renderer, const island::ui::RectF& rect,
                                 const core::Theme& theme, const core::ColorSet& colors,
                                 float exponent, const std::wstring& symbol,
                                 const std::wstring& title, const std::wstring& value, bool on,
                                 bool available, int tile_w, int tile_h, bool pending, bool hovered,
                                 bool pressed) {
    const bool compact_tile = tile_w == 1 && tile_h == 1;
    const float radius = tile_radius(rect);
    const float shape_exp = tile_exponent(tile_w, tile_h, exponent);
    const core::Color ink = colors.text;
    // Active tiles keep the same surface as inactive tiles (glass in Blur/Liquid, flat neutral
    // in Off) and normal text; only the glyph background turns white and the glyph blue (D-049).
    const core::Color active_ink = active_blue(colors.accent, dark_);
    const bool glass_tile = available && glass_ != core::GlassMode::Off;
    core::Color title_ink = ink;
    core::Color sub_ink = with_alpha(colors.text, 0.70f);
    core::Color badge_fill = on ? white(0.97f) : (dark_ ? white(0.16f) : black(0.08f));
    core::Color badge_glyph = on ? active_ink : ink;
    if (!available) {
        badge_fill = with_alpha(badge_fill, 0.4f);
        badge_glyph = with_alpha(badge_glyph, 0.6f);
        title_ink = with_alpha(title_ink, 0.65f);
        sub_ink = with_alpha(sub_ink, 0.6f);
        draw_tile_surface(renderer, rect, radius, shape_exp,
                          with_alpha(neutral_module(dark_), 0.45f), module_border(dark_));
    } else if (glass_tile) {
        draw_glass_tile(renderer, rect, radius, shape_exp, theme, dark_, glass_, hovered, pressed);
    } else {
        core::Color fill = neutral_module(dark_);
        const core::Color border = module_border(dark_);
        if (hovered) {
            fill = dark_ ? white(0.19f) : black(0.11f);
        }
        if (pressed) {
            fill = mix(fill, ink, 0.10f);
        }
        draw_tile_surface(renderer, rect, radius, shape_exp, fill, border);
    }

    // The glyph chip is a true circle (exponent 2) on every pill size (D-048); the glyph is
    // 28 DIP inside the 40 DIP chip (D-049).
    const float badge = kChipSize;
    const float badge_x = rect.left + (compact_tile ? (rect.width() - badge) * 0.5f : 6.0f);
    const float badge_y = rect.top + (rect.height() - badge) * 0.5f;
    const island::ui::RectF badge_rect{badge_x, badge_y, badge_x + badge, badge_y + badge};
    renderer.fill_squircle(badge_rect, badge * 0.5f, 2.0f, badge_fill);
    renderer.draw_symbol(symbol, badge_rect, kChipGlyph, badge_glyph);

    if (compact_tile) {
        return;
    }
    const float text_left = badge_rect.right + 5.0f;
    const float text_right = rect.right - (edit_mode_ ? 30.0f : 4.0f);
    const float title_width = std::max(0.0f, text_right - text_left);
    const float value_width = std::max(0.0f, text_right - text_left);
    renderer.draw_text(
        ellipsize(renderer, title, kTitleSize, theme.typography.title_weight, title_width),
        island::ui::RectF{text_left, rect.top + 14.0f, text_right, rect.top + 32.0f}, kTitleSize,
        theme.typography.title_weight, title_ink);
    renderer.draw_text(
        pending ? std::wstring(L"\u2026")
                : ellipsize(renderer, value, kValueSize, theme.typography.weight, value_width),
        island::ui::RectF{text_left, rect.top + 32.0f, text_right, rect.top + 49.0f}, kValueSize,
        theme.typography.weight, sub_ink);
    if (pending) {
        const island::ui::RectF track{text_left, rect.bottom - 11.0f, rect.right - 14.0f,
                                      rect.bottom - 8.0f};
        renderer.fill_squircle(track, 1.5f, exponent, with_alpha(ink, 0.22f));
        renderer.fill_squircle(island::ui::RectF{track.left, track.top,
                                                 track.left + track.width() * 0.4f, track.bottom},
                               1.5f, exponent, colors.accent);
    }
}

void ControlPanel::render_slider(island::ui::Renderer& renderer,
                                 const shell::ControlPanelTile& tile, const island::ui::RectF& rect,
                                 const core::Theme& theme, const core::ColorSet& colors,
                                 float exponent, bool is_sound, bool hovered) {
    const float radius = tile_radius(rect);
    const float shape_exp = tile_exponent(tile.w, tile.h, exponent);
    const core::Color ink = colors.text;
    const bool available = is_sound ? volume_available_ : brightness_available_;
    // The sliders stay glass in Blur/Liquid even when the hardware reports no value (D-047).
    if (glass_ != core::GlassMode::Off) {
        draw_glass_tile(renderer, rect, radius, shape_exp, theme, dark_, glass_, hovered, false);
    } else {
        const core::Color fill =
            hovered ? (dark_ ? white(0.18f) : black(0.10f)) : neutral_module(dark_);
        draw_tile_surface(renderer, rect, radius, shape_exp, fill, module_border(dark_));
    }
    float value = 0.0f;
    if (is_sound) {
        value = volume_muted_ ? 0.0f : volume_;
    } else if (brightness_available_) {
        value = static_cast<float>(brightness_) / 100.0f;
    }
    value = std::clamp(value, 0.0f, 1.0f);

    renderer.draw_text(tile.id == "display" ? L"Display" : L"Sound",
                       island::ui::RectF{rect.left + 16.0f, rect.top + 10.0f, rect.right - 48.0f,
                                         rect.top + 28.0f},
                       kTitleSize, theme.typography.title_weight,
                       with_alpha(ink, available ? 1.0f : 0.78f));

    const island::ui::RectF track = slider_track_rect(tile.id, rect);
    const float track_mid = track.center().y;
    renderer.fill_squircle(track, track.height() * 0.5f, exponent,
                           with_alpha(ink, available ? 0.24f : 0.12f));
    const float knob_x = track.left + track.width() * value;
    const bool filled = available && !(is_sound && volume_muted_);
    if (knob_x > track.left + 1.0f) {
        renderer.fill_squircle(island::ui::RectF{track.left, track.top, knob_x, track.bottom},
                               track.height() * 0.5f, exponent,
                               filled ? with_alpha(ink, 0.96f) : with_alpha(ink, 0.32f));
    }
    draw_tile_surface(
        renderer,
        island::ui::RectF{knob_x - 7.0f, track_mid - 7.0f, knob_x + 7.0f, track_mid + 7.0f}, 7.0f,
        exponent, available ? white(0.97f) : with_alpha(ink, 0.45f),
        with_alpha(black(1.0f), 0.14f));

    const float icon_alpha = available ? 0.92f : 0.45f;
    if (is_sound) {
        // Plain speaker at the left, speaker-with-waves as the mute toggle, and the round
        // output button at the far right (D-047, matching the reference).
        renderer.draw_symbol(L"\uE995",
                             island::ui::RectF{rect.left + 14.0f, track_mid - 11.0f,
                                               rect.left + 36.0f, track_mid + 11.0f},
                             20.0f, with_alpha(ink, icon_alpha));
        const island::ui::RectF mute = sound_mute_rect(rect);
        renderer.draw_symbol(
            volume_muted_ ? L"\uE74F" : L"\uE767", mute, 22.0f,
            with_alpha(ink, volume_muted_ ? (available ? 0.98f : 0.45f) : icon_alpha));
        const island::ui::RectF output = sound_output_rect(rect);
        draw_tile_surface(renderer, output, output.height() * 0.5f, 2.0f,
                          with_alpha(ink, hovered ? 0.18f : 0.11f), with_alpha(ink, 0.06f));
        renderer.draw_symbol(L"\uE772", output, 13.0f, with_alpha(ink, 0.85f));
    } else {
        renderer.draw_symbol(L"\uE706",
                             island::ui::RectF{rect.left + 14.0f, track_mid - 11.0f,
                                               rect.left + 36.0f, track_mid + 11.0f},
                             18.0f, with_alpha(ink, icon_alpha));
        renderer.draw_symbol(L"\uE706",
                             island::ui::RectF{rect.right - 42.0f, track_mid - 13.0f,
                                               rect.right - 14.0f, track_mid + 13.0f},
                             22.0f, with_alpha(ink, icon_alpha));
    }
}

void ControlPanel::render_media(island::ui::Renderer& renderer, const island::ui::RectF& rect,
                                const core::Theme& theme, const core::ColorSet& colors,
                                float exponent, bool hovered) {
    const float radius = tile_radius(rect);
    if (glass_ != core::GlassMode::Off) {
        draw_glass_tile(renderer, rect, radius, exponent, theme, dark_, glass_, hovered, false);
    } else {
        const core::Color fill =
            hovered ? (dark_ ? white(0.18f) : black(0.10f)) : neutral_module(dark_);
        draw_tile_surface(renderer, rect, radius, exponent, fill, module_border(dark_));
    }
    const core::Color ink = colors.text;
    const core::Color muted = with_alpha(colors.text, 0.70f);
    const float art = 48.0f;
    const float art_radius = 14.0f;
    const island::ui::RectF art_rect{rect.left + 12.0f, rect.top + 12.0f, rect.left + 12.0f + art,
                                     rect.top + 12.0f + art};

    // Decode and cache the current track artwork once per distinct thumbnail (D-047).
    const bool has_artwork =
        media_.available && media_.artwork != nullptr && !media_.artwork->empty();
    if (!has_artwork) {
        artwork_source_.reset();
        artwork_valid_ = false;
    } else if (artwork_source_ != media_.artwork) {
        artwork_source_ = media_.artwork;
        artwork_valid_ = decode_artwork_cover(*artwork_source_, kArtworkPixels, artwork_pixels_);
        if (artwork_valid_) {
            // Replace the single cached artwork bitmap instead of adding a key per track.
            renderer.evict_icon(L"cp_media_art");
        }
    }
    if (has_artwork && artwork_valid_) {
        renderer.draw_icon(L"cp_media_art", artwork_pixels_.data(), kArtworkPixels, kArtworkPixels,
                           art_rect, art_radius, exponent);
    } else {
        renderer.fill_squircle(art_rect, art_radius, exponent,
                               media_.available ? colors.accent
                                                : (dark_ ? white(0.14f) : black(0.08f)));
        renderer.draw_symbol(L"\uE768", art_rect, art * 0.46f,
                             media_.available ? colors.on_tint : with_alpha(ink, 0.55f));
    }

    const float text_left = rect.left + 12.0f;
    const float text_right = rect.right - 12.0f;
    const float text_width = std::max(0.0f, text_right - text_left);
    const float title_top = art_rect.bottom + 6.0f;
    const std::wstring title = media_.available ? media_.title : L"Not Playing";
    const std::wstring detail =
        media_.available ? (media_.detail.empty() ? L"Now playing" : media_.detail) : L"Media";
    renderer.draw_text(
        ellipsize(renderer, title, kTitleSize, theme.typography.title_weight, text_width),
        island::ui::RectF{text_left, title_top, text_right, title_top + 18.0f}, kTitleSize,
        theme.typography.title_weight, with_alpha(ink, media_.available ? 1.0f : 0.85f));
    renderer.draw_text(
        ellipsize(renderer, detail, kValueSize, theme.typography.weight, text_width),
        island::ui::RectF{text_left, title_top + 17.5f, text_right, title_top + 33.5f}, kValueSize,
        theme.typography.weight, muted);

    // Plain white glyph transport controls, no button pills (D-047 reference).
    const auto buttons = media_button_rects(rect);
    const std::array<const wchar_t*, 3> glyphs = {L"\uE892", media_.playing ? L"\uE769" : L"\uE768",
                                                  L"\uE893"};
    for (int i = 0; i < 3; ++i) {
        const island::ui::RectF& b = buttons[static_cast<std::size_t>(i)];
        const float size = i == 1 ? 23.0f : 19.0f;
        renderer.draw_symbol(glyphs[static_cast<std::size_t>(i)], b, size,
                             media_.available ? with_alpha(ink, 0.96f) : with_alpha(ink, 0.38f));
    }
}

void ControlPanel::render_round(island::ui::Renderer& renderer, const island::ui::RectF& rect,
                                const core::Theme& theme, const core::ColorSet& colors,
                                float exponent, const std::wstring& symbol, bool dim, bool error,
                                bool selected, bool hovered, bool pressed) {
    (void)exponent;
    const float radius = std::min(rect.width(), rect.height()) * 0.5f;
    const core::Color ink = colors.text;
    if (!error && !dim && glass_ != core::GlassMode::Off) {
        draw_glass_tile(renderer, rect, radius, 2.0f, theme, dark_, glass_, hovered, pressed);
    } else {
        core::Color fill = error ? with_alpha(colors.danger, 0.24f) : neutral_module(dark_);
        core::Color border = error ? with_alpha(colors.danger, 0.85f) : module_border(dark_);
        if (selected) {
            border = with_alpha(colors.accent, 0.95f);
        }
        if (hovered) {
            fill = dark_ ? white(0.19f) : black(0.11f);
        }
        if (pressed) {
            fill = mix(fill, ink, 0.10f);
        }
        if (dim) {
            fill = with_alpha(fill, 0.35f);
        }
        // Round tiles are true circles: exponent 2 with a half-side radius.
        draw_tile_surface(renderer, rect, radius, 2.0f, fill, border);
    }
    // 1x1 tiles show only the centered glyph (D-047) at 32 DIP, a little inside the 72 DIP
    // circle (D-049).
    renderer.draw_symbol(symbol, rect, kRoundGlyph,
                         dim ? with_alpha(ink, 0.52f) : with_alpha(ink, 0.95f));
}

void ControlPanel::render_tile(island::ui::Renderer& renderer, const shell::ControlPanelTile& tile,
                               const island::ui::RectF& rect, const core::Theme& theme,
                               const core::ColorSet& colors, float exponent, bool focused) {
    const bool compact_tile = tile.w == 1 && tile.h == 1;
    const bool hovered = hover_tile_ == tile.id;
    const bool pressed = pressed_tile_ == tile.id;
    const bool ring = focused && keyboard_mode_;

    if (ring) {
        const float radius = tile_radius(rect);
        renderer.fill_squircle(island::ui::RectF{rect.left - 3.0f, rect.top - 3.0f,
                                                 rect.right + 3.0f, rect.bottom + 3.0f},
                               radius + 3.0f, tile_exponent(tile.w, tile.h, exponent),
                               with_alpha(colors.accent, 0.95f));
    }
    if (tile.id == "display" || tile.id == "sound") {
        const island::ui::RectF track = slider_track_rect(tile.id, rect);
        if (tile.id == "sound") {
            hits_.mute_button = sound_mute_rect(rect);
            hits_.output_button = sound_output_rect(rect);
        }
        render_slider(renderer, tile, rect, theme, colors, exponent, tile.id == "sound", hovered);
        return;
    }
    if (tile.id == "media") {
        const auto buttons = media_button_rects(rect);
        for (int i = 0; i < 3; ++i) {
            hits_.media[static_cast<std::size_t>(i)] = buttons[static_cast<std::size_t>(i)];
        }
        render_media(renderer, rect, theme, colors, exponent, hovered);
        return;
    }
    if (is_extension_id(tile.id)) {
        ExtensionTile ext;
        if (host_.extension_tile) {
            ext = host_.extension_tile(tile.id);
        }
        const bool error = !ext.error.empty();
        const std::wstring title =
            error ? L"Error" : (ext.title.empty() ? to_wide(tile.id) : ext.title);
        if (compact_tile) {
            render_round(renderer, rect, theme, colors, exponent,
                         ext.symbol.empty() ? L"\uE90F" : ext.symbol, false, error, ring, hovered,
                         pressed);
            return;
        }
        const float radius = tile_radius(rect);
        const float shape_exp = tile_exponent(tile.w, tile.h, exponent);
        const float badge = kChipSize;
        const island::ui::RectF badge_rect{
            rect.left + 6.0f, rect.top + (rect.height() - badge) * 0.5f, rect.left + 6.0f + badge,
            rect.top + (rect.height() - badge) * 0.5f + badge};
        const core::Color active_ink = active_blue(colors.accent, dark_);
        // Active extension pills keep the glass surface and normal text; only the glyph
        // background turns white and the glyph blue (D-049).
        if (!error && glass_ != core::GlassMode::Off) {
            draw_glass_tile(renderer, rect, radius, shape_exp, theme, dark_, glass_, hovered,
                            pressed);
        } else {
            core::Color fill = error ? with_alpha(colors.danger, 0.24f) : neutral_module(dark_);
            if (hovered && !error) {
                fill = dark_ ? white(0.19f) : black(0.11f);
            }
            if (pressed && !error) {
                fill = mix(fill, colors.text, 0.10f);
            }
            const core::Color border =
                error ? with_alpha(colors.danger, 0.85f) : module_border(dark_);
            draw_tile_surface(renderer, rect, radius, shape_exp, fill, border);
        }
        renderer.fill_squircle(badge_rect, badge * 0.5f, 2.0f,
                               ext.on ? white(0.97f) : (dark_ ? white(0.16f) : black(0.08f)));
        renderer.draw_symbol(ext.symbol.empty() ? L"\uE90F" : ext.symbol, badge_rect, kChipGlyph,
                             ext.on ? active_ink : colors.text);
        const float text_left = badge_rect.right + 5.0f;
        const float title_right = rect.right - (edit_mode_ ? 30.0f : 4.0f);
        const float title_width = std::max(0.0f, title_right - text_left);
        const float text_width = std::max(0.0f, title_right - text_left);
        const core::Color text_color = colors.text;
        const std::wstring value =
            error ? ext.error
                  : (ext.value.empty() ? (ext.detail.empty() ? L"Extension" : ext.detail)
                                       : ext.value);
        renderer.draw_text(
            ellipsize(renderer, title, kTitleSize, theme.typography.title_weight, title_width),
            island::ui::RectF{text_left, rect.top + 15.0f, title_right, rect.top + 33.0f},
            kTitleSize, theme.typography.title_weight, text_color);
        renderer.draw_text(
            ellipsize(renderer, value, kValueSize, theme.typography.weight, text_width),
            island::ui::RectF{text_left, rect.top + 33.0f, title_right, rect.top + 50.0f},
            kValueSize, theme.typography.weight, with_alpha(text_color, 0.80f));
        return;
    }
    if (tile.id == "wifi" || tile.id == "bluetooth" || tile.id == "nearby" ||
        tile.id == "darkmode" || tile.id == "focus") {
        const BuiltinInfo* info = builtin_info(tile.id);
        platform::ToggleState state;
        bool on = false;
        bool available = true;
        std::wstring value;
        if (tile.id == "wifi") {
            state = wifi_;
            available = state.available;
            on = state.on;
            if (!available) {
                value = L"Unavailable";
            } else if (!on) {
                value = L"Off";
            } else {
                value = wifi_ssid_.empty() ? L"On" : wifi_ssid_;
            }
        } else if (tile.id == "bluetooth") {
            state = bluetooth_;
            available = state.available;
            on = state.on;
            value = !available ? L"Unavailable" : (on ? L"On" : L"Off");
        } else if (tile.id == "nearby") {
            available = nearby_.available;
            on = nearby_.on;
            value = !available ? L"Set up" : (on ? L"On" : L"Off");
        } else if (tile.id == "darkmode") {
            on = host_.app_dark ? host_.app_dark() : dark_;
            value = on ? L"On" : L"Off";
        } else {
            state = focus_;
            available = state.available;
            on = state.on;
            value =
                !available
                    ? L"Unavailable"
                    : (on ? (state.detail.empty() || state.detail == L"On" ? L"On" : state.detail)
                          : L"Off");
        }
        render_toggle(renderer, rect, theme, colors, exponent, info->symbol, info->title, value, on,
                      available, tile.w, tile.h, pending_ == tile.id, hovered, pressed);
        return;
    }
    const BuiltinInfo* info = builtin_info(tile.id);
    render_round(renderer, rect, theme, colors, exponent,
                 info != nullptr ? info->symbol : L"\uE90F", false, false, ring, hovered, pressed);
}

void ControlPanel::render(island::ui::Renderer& renderer, const core::Theme& theme, bool dark,
                          core::GlassMode glass, float dpi) {
    (void)dpi;
    dark_ = dark;
    glass_ = glass;
    const core::ColorSet& colors = theme.colors(dark);
    const float exponent = theme.squircle_exponent;
    const shell::DesktopGrid g = grid();
    const float width = shell::control_panel_width(g.cell_size, g.gap);
    const float grid_bottom =
        kControlPanelPad +
        shell::control_panel_height(g.cell_size, g.gap, shell::control_panel_rows(layout_)) -
        kControlPanelPad * 2.0f;
    const float gallery_h = gallery_height();
    const float footer_top = grid_bottom + gallery_h + kFooterGap;
    const float error_h = last_error_.empty() ? 0.0f : kErrorGap + kErrorHeight;
    const float height = footer_top + kFooterButtonHeight + error_h + kControlPanelPad;
    hits_ = Hits{};
    hits_.panel = island::ui::RectF{0.0f, 0.0f, width, height};
    hits_.grid = island::ui::RectF{kControlPanelPad, kControlPanelPad, width - kControlPanelPad,
                                   grid_bottom};
    const float inner_left = kControlPanelPad;
    const float inner_width = width - kControlPanelPad * 2.0f;
    if (edit_mode_) {
        hits_.reset_button =
            island::ui::RectF{inner_left, footer_top, inner_left + kFooterResetWidth,
                              footer_top + kFooterButtonHeight};
        hits_.settings_button = island::ui::RectF{(width - kFooterSettingsWidth) * 0.5f, footer_top,
                                                  (width + kFooterSettingsWidth) * 0.5f,
                                                  footer_top + kFooterButtonHeight};
        hits_.footer_button =
            island::ui::RectF{width - kControlPanelPad - kFooterDoneWidth, footer_top,
                              width - kControlPanelPad, footer_top + kFooterButtonHeight};
    } else {
        const float total = kFooterSettingsWidth + kFooterGap + kFooterControlsWidth;
        const float left = (width - total) * 0.5f;
        hits_.settings_button = island::ui::RectF{left, footer_top, left + kFooterSettingsWidth,
                                                  footer_top + kFooterButtonHeight};
        hits_.footer_button =
            island::ui::RectF{left + kFooterSettingsWidth + kFooterGap, footer_top, left + total,
                              footer_top + kFooterButtonHeight};
    }

    // Background (D-046): blur-only shadow with faded edges in Blur and Liquid; in Off it
    // falls back to today's solid theme panel.
    renderer.draw_blur_shadow(hits_.panel, kPanelRadius, exponent, kBlurFade, theme, dark, glass);

    for (const shell::ControlPanelTile& tile : layout_.tiles) {
        const island::ui::RectF rect =
            shell::control_tile_rect(tile, kControlPanelPad, kControlPanelPad, g.cell_size, g.gap);
        hits_.tiles[tile.id] = rect;
        if (edit_mode_) {
            // Edit controls keep the 24 DIP minimum hit target.
            hits_.remove_buttons[tile.id] = island::ui::RectF{rect.right - 28.0f, rect.top + 6.0f,
                                                              rect.right - 4.0f, rect.top + 30.0f};
            if (shell::control_tile_can_resize(tile.id)) {
                hits_.resize_buttons[tile.id] = island::ui::RectF{
                    rect.right - 48.0f, rect.bottom - 30.0f, rect.right - 4.0f, rect.bottom - 6.0f};
            }
            // Outline-only accent frame marks edit mode without tinting the tile.
            const bool round = tile.w == 1 && tile.h == 1;
            draw_tile_outline(renderer, rect, tile_radius(rect),
                              tile_exponent(tile.w, tile.h, exponent), round,
                              with_alpha(colors.accent, 0.90f));
        }
        render_tile(renderer, tile, rect, theme, colors, exponent, tile.id == focus_tile_);
    }

    if (edit_mode_) {
        // Per-tile controls above the tile content.
        for (const shell::ControlPanelTile& tile : layout_.tiles) {
            const auto remove_it = hits_.remove_buttons.find(tile.id);
            if (remove_it != hits_.remove_buttons.end()) {
                const island::ui::RectF button = remove_it->second;
                draw_tile_surface(renderer, button, button.height() * 0.5f, exponent,
                                  with_alpha(colors.surface, 0.92f),
                                  with_alpha(colors.accent, 0.9f));
                const float cx = button.center().x;
                const float cy = button.center().y;
                const float arm = 4.0f;
                renderer.fill_squircle(island::ui::RectF{cx - arm, cy - 1.0f, cx + arm, cy + 1.0f},
                                       1.0f, exponent, colors.text);
            }
            const auto resize_it = hits_.resize_buttons.find(tile.id);
            if (resize_it != hits_.resize_buttons.end()) {
                const island::ui::RectF button = resize_it->second;
                draw_tile_surface(renderer, button, button.height() * 0.5f, exponent,
                                  with_alpha(colors.surface, 0.90f),
                                  with_alpha(colors.accent, 0.9f));
                renderer.draw_text(tile.w == 2 ? L"2\u00D71" : L"4\u00D71", button,
                                   kGallerySize - 1.0f, theme.typography.title_weight, colors.text,
                                   island::ui::TextAlign::Center);
            }
        }
        // Gallery: tiles that are not on the grid yet.
        const std::vector<std::string> available = gallery_ids();
        if (!available.empty()) {
            float gy = grid_bottom + kGalleryTopGap;
            renderer.draw_text(
                L"Add tile",
                island::ui::RectF{inner_left, gy, inner_left + 120.0f, gy + kGalleryTitleHeight},
                kGallerySize, theme.typography.title_weight, with_alpha(colors.text, 0.75f));
            gy += kGalleryTitleHeight;
            const float chip_width = (inner_width - kGalleryGap) * 0.5f;
            for (std::size_t i = 0; i < available.size(); ++i) {
                const int col = static_cast<int>(i % 2);
                const int row = static_cast<int>(i / 2);
                const island::ui::RectF chip{
                    inner_left + static_cast<float>(col) * (chip_width + kGalleryGap),
                    gy + static_cast<float>(row) * (kGalleryChipHeight + kGalleryGap),
                    inner_left + static_cast<float>(col) * (chip_width + kGalleryGap) + chip_width,
                    gy + static_cast<float>(row) * (kGalleryChipHeight + kGalleryGap) +
                        kGalleryChipHeight};
                const bool hot = contains(chip, hover_x_, hover_y_);
                draw_tile_surface(renderer, chip, chip.height() * 0.5f, exponent,
                                  hot ? (dark_ ? white(0.22f) : black(0.12f))
                                      : (dark_ ? white(0.12f) : black(0.07f)),
                                  dark_ ? white(0.06f) : black(0.05f));
                const BuiltinInfo* info = builtin_info(available[i]);
                std::wstring label =
                    info != nullptr ? std::wstring(info->title) : to_wide(available[i]);
                if (is_extension_id(available[i]) && host_.extension_tile) {
                    const ExtensionTile ext = host_.extension_tile(available[i]);
                    if (!ext.title.empty()) {
                        label = ext.title;
                    }
                }
                renderer.draw_text(ellipsize(renderer, label, kGallerySize, theme.typography.weight,
                                             chip.width() - 12.0f),
                                   chip, kGallerySize, theme.typography.weight, colors.text,
                                   island::ui::TextAlign::Center);
                hits_.gallery.emplace_back(available[i], chip);
            }
        }
    }

    // Footer: Settings and Edit Controls (Reset, Settings and Done in edit mode).
    const float footer_radius = kFooterButtonHeight * 0.5f;
    auto footer_button = [&](const island::ui::RectF& rect, const std::wstring& label) {
        if (glass != core::GlassMode::Off) {
            draw_glass_tile(renderer, rect, footer_radius, 2.0f, theme, dark, glass, false, false);
        } else {
            draw_tile_surface(renderer, rect, footer_radius, exponent, neutral_module(dark_),
                              module_border(dark_));
        }
        renderer.draw_text(label, rect, kFooterSize, theme.typography.title_weight, colors.text,
                           island::ui::TextAlign::Center);
    };
    footer_button(hits_.settings_button, L"Settings");
    if (edit_mode_) {
        footer_button(hits_.reset_button, L"Reset");
    }
    footer_button(hits_.footer_button, edit_mode_ ? L"Done" : L"Edit Controls");
    if (!last_error_.empty()) {
        const island::ui::RectF error_rect{
            kControlPanelPad, footer_top + kFooterButtonHeight + kErrorGap,
            width - kControlPanelPad, footer_top + kFooterButtonHeight + kErrorGap + kErrorHeight};
        renderer.draw_text(ellipsize(renderer, last_error_, kErrorSize, theme.typography.weight,
                                     error_rect.width()),
                           error_rect, kErrorSize, theme.typography.weight,
                           with_alpha(colors.danger, 0.95f), island::ui::TextAlign::Center);
    }
    dirty_ = false;
}

} // namespace island::app
