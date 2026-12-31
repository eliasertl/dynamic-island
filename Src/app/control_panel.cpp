#include "control_panel.hpp"

#include "island/core/text.hpp"
#include "island/platform/audio_outputs.hpp"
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
#include <cstdlib>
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
// Wi-Fi turned on shows `On` until the network name arrives; after a toggle the SSID is re-read
// a few times while Windows connects (D-051).
constexpr int kSsidRetryMax = 6;
constexpr int kSsidRetryStepMs = 400;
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
    return rect.width() > 0.0f && rect.height() > 0.0f && x >= rect.left && x <= rect.right &&
           y >= rect.top && y <= rect.bottom;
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

/// COM scope for the Control Panel worker thread.
struct ComInit {
    HRESULT hr;
    ComInit() : hr(CoInitializeEx(nullptr, COINIT_MULTITHREADED)) {}
    ~ComInit() {
        if (SUCCEEDED(hr)) {
            CoUninitialize();
        }
    }
    ComInit(const ComInit&) = delete;
    ComInit& operator=(const ComInit&) = delete;
};

bool tile_is_round(int w, int h) {
    return (w == 1 && h == 1) || (w == 2 && h == 1);
}

float tile_exponent(int w, int h, float exponent) {
    return tile_is_round(w, h) ? 2.0f : exponent;
}

// Copy of a layout with the Sound tile expanded in place to 4x4; tiles below move down.
shell::ControlPanelLayout expanded_layout_copy(const shell::ControlPanelLayout& base) {
    shell::ControlPanelLayout shown = base;
    shell::ControlPanelTile* sound = shell::find_control_tile(shown, "sound");
    if (sound == nullptr || sound->h >= 4) {
        return shown;
    }
    const int old_bottom = sound->row + sound->h;
    const int extra_rows = 4 - sound->h;
    sound->w = 4;
    sound->h = 4;
    for (shell::ControlPanelTile& tile : shown.tiles) {
        if (tile.id == "sound") {
            continue;
        }
        if (tile.row >= old_bottom) {
            tile.row += extra_rows;
        }
    }
    return shown;
}

float lerp_f(float a, float b, float t) {
    return a + (b - a) * t;
}

island::ui::RectF lerp_rect(const island::ui::RectF& a, const island::ui::RectF& b, float t) {
    return island::ui::RectF{lerp_f(a.left, b.left, t), lerp_f(a.top, b.top, t),
                             lerp_f(a.right, b.right, t), lerp_f(a.bottom, b.bottom, t)};
}

/// Light ink overlay on glass and flat surfaces: white in the dark theme, black in the light
/// theme. Hover fades in a soft shade (0.10 / 0.06), press adds a little more (D-051).
island::core::Color overlay_ink(bool dark, float alpha) {
    return dark ? white(alpha) : black(alpha);
}
float hover_base_alpha(bool dark) {
    return dark ? 0.10f : 0.06f;
}
/// Hover and press shade of an inactive glass tile as one alpha value (0 when neither runs).
float glass_feedback_alpha(bool dark, float hover, float press) {
    return std::clamp(hover_base_alpha(dark) * hover + 0.06f * press, 0.0f, 1.0f);
}
void draw_glass_tile(island::ui::Renderer& renderer, const island::ui::RectF& rect, float radius,
                     float exponent, const island::core::Theme& theme, bool dark,
                     core::GlassMode glass, float hover, float press) {
    renderer.draw_squircle_glass(rect, radius, exponent, theme, dark, glass);
    const float alpha = glass_feedback_alpha(dark, hover, press);
    if (alpha > 0.002f) {
        renderer.fill_squircle(rect, radius, exponent, overlay_ink(dark, alpha));
    }
}

/// Press feedback scales an element down to about 0.96 around its center (D-051).
float pressed_scale(float press) {
    return 1.0f - 0.04f * std::clamp(press, 0.0f, 1.0f);
}
/// Applies the press scale for one scope and restores the previous transform on destruction.
struct PressScale {
    PressScale(island::ui::Renderer& renderer, float press, float center_x, float center_y)
        : renderer_(&renderer), active_(press > 0.001f) {
        if (active_) {
            renderer_->push_scale(pressed_scale(press), center_x, center_y);
        }
    }
    ~PressScale() {
        if (active_) {
            renderer_->pop_transform();
        }
    }
    PressScale(const PressScale&) = delete;
    PressScale& operator=(const PressScale&) = delete;

private:
    island::ui::Renderer* renderer_;
    bool active_;
};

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

// Left mute button on the Sound slider tile: 30 DIP target around the speaker glyph left of
// the slider track (the track starts at left + 42).
island::ui::RectF sound_icon_rect(const island::ui::RectF& rect) {
    const float mid = rect.bottom - 24.0f;
    return island::ui::RectF{rect.left + 8.0f, mid - 15.0f, rect.left + 38.0f, mid + 15.0f};
}

constexpr float kOutputRowHeight = 34.0f;
constexpr float kOutputRowGap = 2.0f;
constexpr float kOutputRowPitch = kOutputRowHeight + kOutputRowGap;

// Sound state key and default glyph for the volume value: mute, low, medium or high.
const char* sound_state_key(bool muted, float level) {
    if (muted) {
        return "mute";
    }
    if (level < 0.34f) {
        return "low";
    }
    if (level < 0.67f) {
        return "medium";
    }
    return "high";
}

const wchar_t* sound_state_glyph(bool muted, float level) {
    if (muted) {
        return L"\uE74F";
    }
    if (level < 0.34f) {
        return L"\uE993";
    }
    if (level < 0.67f) {
        return L"\uE994";
    }
    return L"\uE767";
}

// Display state key and alpha for the brightness level.
const char* display_state_key(int brightness) {
    if (brightness < 34) {
        return "display_low";
    }
    if (brightness < 67) {
        return "display_medium";
    }
    return "display_high";
}

float display_state_alpha(int brightness) {
    if (brightness < 34) {
        return 0.55f;
    }
    if (brightness < 67) {
        return 0.78f;
    }
    return 0.92f;
}

island::ui::RectF sound_output_rect(const island::ui::RectF& rect) {
    const float mid = rect.bottom - 24.0f;
    return island::ui::RectF{rect.right - 46.0f, mid - 16.0f, rect.right - 14.0f, mid + 16.0f};
}

// Output button in the header of the expanded 4x4 Sound tile.
island::ui::RectF sound_header_output_rect(const island::ui::RectF& rect) {
    return island::ui::RectF{rect.right - 46.0f, rect.top + 6.0f, rect.right - 14.0f,
                             rect.top + 38.0f};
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

ControlPanel::ControlPanel() = default;

ControlPanel::~ControlPanel() {
    {
        std::lock_guard<std::mutex> lock(worker_mutex_);
        worker_stop_ = true;
    }
    worker_cv_.notify_all();
    if (worker_thread_.joinable()) {
        worker_thread_.join();
    }
}

void ControlPanel::init(ControlPanelHost host) {
    host_ = std::move(host);
    load_layout();
    refresh_media_and_media_volume();
    last_motion_step_ = std::chrono::steady_clock::now();
}

void ControlPanel::start_worker() {
    if (worker_started_) {
        return;
    }
    worker_started_ = true;
    worker_thread_ = std::thread([this] {
        // Core Audio and the WLAN API need COM on the worker thread (output menu jobs).
        ComInit com;
        (void)com;
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> lock(worker_mutex_);
                for (;;) {
                    if (worker_stop_) {
                        return;
                    }
                    // Delayed jobs (SSID retries) join the normal queue when they are due.
                    const auto now = std::chrono::steady_clock::now();
                    while (!worker_delayed_.empty() && worker_delayed_.front().due <= now) {
                        worker_jobs_.push_back(std::move(worker_delayed_.front().job));
                        worker_delayed_.pop_front();
                    }
                    if (!worker_urgent_.empty() || !worker_jobs_.empty()) {
                        break;
                    }
                    if (worker_delayed_.empty()) {
                        worker_cv_.wait(lock);
                    } else {
                        worker_cv_.wait_until(lock, worker_delayed_.front().due);
                    }
                }
                // Toggle jobs jump ahead of state refreshes, so a click reaches Windows at once
                // even while a slow refresh is still in flight.
                std::deque<std::function<void()>>& queue =
                    !worker_urgent_.empty() ? worker_urgent_ : worker_jobs_;
                job = std::move(queue.front());
                queue.pop_front();
            }
            if (job) {
                job();
            }
        }
    });
}

void ControlPanel::enqueue_job(std::function<void()> job, bool urgent) {
    start_worker();
    {
        std::lock_guard<std::mutex> lock(worker_mutex_);
        if (worker_stop_) {
            return;
        }
        (urgent ? worker_urgent_ : worker_jobs_).push_back(std::move(job));
    }
    worker_cv_.notify_one();
}

void ControlPanel::enqueue_job_delayed(std::function<void()> job, std::chrono::milliseconds delay) {
    start_worker();
    {
        std::lock_guard<std::mutex> lock(worker_mutex_);
        if (worker_stop_) {
            return;
        }
        const DelayedJob delayed{std::chrono::steady_clock::now() + delay, std::move(job)};
        auto it = worker_delayed_.begin();
        while (it != worker_delayed_.end() && it->due <= delayed.due) {
            ++it;
        }
        worker_delayed_.insert(it, delayed);
    }
    worker_cv_.notify_one();
}

void ControlPanel::push_result(WorkerResult result) {
    std::lock_guard<std::mutex> lock(results_mutex_);
    results_.push_back(std::move(result));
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

shell::ControlPanelLayout ControlPanel::effective_layout() const {
    return sound_expanded_ ? expanded_layout_copy(layout_) : layout_;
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
    // While the Sound tile morphs back to 4x1 the window keeps its tall size (the space below
    // the shrinking panel is transparent), so the panel is never clipped during the animation.
    const shell::ControlPanelLayout layout =
        (sound_expanded_ || expand_motion_ > 0.0f) ? expanded_layout_copy(layout_) : layout_;
    const float grid_height =
        shell::control_panel_height(g.cell_size, g.gap, shell::control_panel_rows(layout));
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
    if (edit) {
        collapse_sound();
    }
    dragging_ = false;
    drag_tile_.clear();
    press_target_.clear();
    clear_motions();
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

std::wstring ControlPanel::state_icon(const std::string& component, const std::string& state,
                                      const std::wstring& fallback) const {
    if (host_.icon_override) {
        const std::wstring custom = host_.icon_override(component, state);
        if (!custom.empty()) {
            return custom;
        }
    }
    return fallback;
}

void ControlPanel::expand_sound() {
    if (sound_expanded_) {
        return;
    }
    show_error(L"");
    sound_expanded_ = true;
    expand_target_ = 1.0f;
    if (!animations_enabled_) {
        expand_motion_ = 1.0f;
    }
    outputs_scroll_ = 0;
    outputs_error_.clear();
    outputs_.clear();
    outputs_loading_ = true;
    request_outputs();
    update_animating();
    dirty_ = true;
    if (host_.layout_changed) {
        host_.layout_changed();
    }
    if (host_.wake) {
        host_.wake();
    }
}

void ControlPanel::collapse_sound() {
    if (!sound_expanded_ && expand_target_ == 0.0f) {
        return;
    }
    sound_expanded_ = false;
    expand_target_ = 0.0f;
    if (!animations_enabled_) {
        expand_motion_ = 0.0f;
    }
    outputs_loading_ = false;
    outputs_error_.clear();
    outputs_scroll_ = 0;
    outputs_.clear();
    ++outputs_seq_; // drop in-flight output list results
    update_animating();
    dirty_ = true;
    if (host_.layout_changed) {
        host_.layout_changed();
    }
    if (host_.wake) {
        host_.wake();
    }
}

void ControlPanel::request_outputs() {
    ++outputs_seq_;
    const std::uint64_t seq = outputs_seq_;
    enqueue_job(
        [this, seq] {
            WorkerResult result;
            result.kind = WorkerResult::Kind::Outputs;
            result.outputs_seq = seq;
            std::vector<platform::AudioOutput> list;
            if (platform::list_audio_outputs(list)) {
                result.outputs = std::move(list);
            } else {
                result.error = "Could not list audio outputs.";
            }
            push_result(std::move(result));
            if (host_.wake) {
                host_.wake();
            }
        },
        false);
}

void ControlPanel::set_default_output(std::size_t index) {
    if (index >= outputs_.size()) {
        return;
    }
    const std::wstring id = outputs_[index].id;
    // Mark the clicked output at once; the worker result confirms the real default.
    for (std::size_t i = 0; i < outputs_.size(); ++i) {
        outputs_[i].is_default = i == index;
    }
    outputs_error_.clear();
    dirty_ = true;
    ++outputs_seq_;
    const std::uint64_t seq = outputs_seq_;
    enqueue_job(
        [this, seq, id] {
            WorkerResult result;
            result.kind = WorkerResult::Kind::Outputs;
            result.outputs_seq = seq;
            std::wstring error;
            if (!platform::set_default_audio_output(id, error)) {
                result.error = error.empty() ? "Could not change the output device."
                                             : island::core::wide_to_utf8(error);
            }
            std::vector<platform::AudioOutput> list;
            if (platform::list_audio_outputs(list)) {
                result.outputs = std::move(list);
            }
            push_result(std::move(result));
            if (host_.wake) {
                host_.wake();
            }
        },
        true);
    if (host_.wake) {
        host_.wake();
    }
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
}

void ControlPanel::refresh_media() {
    if (host_.media_state) {
        media_ = host_.media_state();
    }
    dirty_ = true;
}

void ControlPanel::refresh_states() {
    const std::uint64_t rseq = radio_seq_.load();
    const std::uint64_t fseq = focus_seq_.load();
    enqueue_job(
        [this, rseq, fseq] {
            // Stop early when a toggle started meanwhile, so that toggle job runs next instead
            // of waiting for the remaining slow reads.
            const auto stale = [this, rseq, fseq] {
                return radio_seq_.load() != rseq || focus_seq_.load() != fseq;
            };
            WorkerResult result;
            result.kind = WorkerResult::Kind::Refresh;
            result.seq = rseq;
            result.focus_seq = fseq;
            result.radios = platform::get_radio_states();
            if (stale()) {
                return;
            }
            result.ssid = result.radios.wifi.on ? platform::get_wifi_ssid() : std::wstring();
            if (stale()) {
                return;
            }
            result.have_radios = true;
            result.focus = platform::get_focus();
            if (stale()) {
                return;
            }
            result.have_focus = true;
            result.nearby = platform::get_nearby_sharing();
            result.have_nearby = true;
            push_result(std::move(result));
            if (host_.wake) {
                host_.wake();
            }
        },
        false);
}

void ControlPanel::refresh_nearby() {
    enqueue_job(
        [this] {
            WorkerResult result;
            result.kind = WorkerResult::Kind::Nearby;
            result.nearby = platform::get_nearby_sharing();
            result.have_nearby = true;
            push_result(std::move(result));
            if (host_.wake) {
                host_.wake();
            }
        },
        false);
}

void ControlPanel::maybe_schedule_ssid_retry() {
    if (wifi_.on && wifi_ssid_.empty() && !ssid_retry_active_) {
        schedule_ssid_retry(1);
    }
}

void ControlPanel::schedule_ssid_retry(int attempt) {
    ssid_retry_active_ = true;
    const std::uint64_t seq = radio_seq_.load();
    enqueue_job_delayed(
        [this, attempt, seq] {
            WorkerResult result;
            result.kind = WorkerResult::Kind::Ssid;
            result.seq = seq;
            result.attempt = attempt;
            result.ssid = platform::get_wifi_ssid();
            push_result(std::move(result));
            if (host_.wake) {
                host_.wake();
            }
        },
        std::chrono::milliseconds(kSsidRetryStepMs * attempt));
}

void ControlPanel::poll() {
    std::vector<WorkerResult> results;
    {
        std::lock_guard<std::mutex> lock(results_mutex_);
        results.swap(results_);
    }
    if (results.empty()) {
        return;
    }
    for (WorkerResult& result : results) {
        switch (result.kind) {
        case WorkerResult::Kind::Refresh:
            if (result.have_radios && result.seq == radio_seq_.load()) {
                wifi_ = result.radios.wifi;
                bluetooth_ = result.radios.bluetooth;
                wifi_ssid_ = result.ssid;
                if (!wifi_.available) {
                    wifi_.detail = L"Unavailable";
                }
                maybe_schedule_ssid_retry();
            }
            if (result.have_focus && result.focus_seq == focus_seq_.load()) {
                focus_ = result.focus;
                if (!focus_.available) {
                    focus_.detail = L"Unavailable";
                }
            }
            if (result.have_nearby) {
                nearby_ = result.nearby;
            }
            break;
        case WorkerResult::Kind::Radio:
            // A newer radio toggle owns the tiles now; only its result is applied.
            if (result.seq == radio_seq_.load() && result.have_radios) {
                wifi_ = result.radios.wifi;
                bluetooth_ = result.radios.bluetooth;
                wifi_ssid_ = result.ssid;
                if (!wifi_.available) {
                    wifi_.detail = L"Unavailable";
                }
                pending_.erase("wifi");
                pending_.erase("bluetooth");
                if (!result.error.empty()) {
                    show_error(to_wide(result.error));
                }
                maybe_schedule_ssid_retry();
            }
            break;
        case WorkerResult::Kind::Ssid:
            // A newer radio toggle owns the tiles and starts its own retry chain.
            if (result.seq != radio_seq_.load()) {
                break;
            }
            ssid_retry_active_ = false;
            if (!result.ssid.empty()) {
                if (wifi_.on) {
                    wifi_ssid_ = result.ssid;
                    dirty_ = true;
                }
            } else if (wifi_.on && result.attempt < kSsidRetryMax) {
                schedule_ssid_retry(result.attempt + 1);
            }
            break;
        case WorkerResult::Kind::Focus:
            if (result.seq == focus_seq_.load()) {
                if (result.have_focus) {
                    focus_ = result.focus;
                    if (!focus_.available) {
                        focus_.detail = L"Unavailable";
                    }
                }
                pending_.erase("focus");
                if (!result.error.empty()) {
                    show_error(to_wide(result.error));
                }
            }
            break;
        case WorkerResult::Kind::Nearby:
            if (result.have_nearby) {
                nearby_ = result.nearby;
            }
            break;
        case WorkerResult::Kind::Action:
            if (!result.error.empty()) {
                show_error(to_wide(result.error));
            }
            break;
        case WorkerResult::Kind::Outputs:
            if (result.outputs_seq == outputs_seq_) {
                if (!result.outputs.empty()) {
                    outputs_ = std::move(result.outputs);
                }
                outputs_loading_ = false;
                outputs_error_ = to_wide(result.error);
                const int count = static_cast<int>(outputs_.size());
                const int max_scroll = std::max(0, count - 1);
                outputs_scroll_ = std::clamp(outputs_scroll_, 0, max_scroll);
            }
            break;
        }
    }
    dirty_ = true;
}

void ControlPanel::reset_transient() {
    edit_mode_ = false;
    dragging_ = false;
    drag_tile_.clear();
    slider_drag_.clear();
    press_target_.clear();
    clear_motions();
    keyboard_mode_ = false;
    focus_tile_.clear();
    show_error(L"");
    pending_.clear();
    // The Sound tile always closes its 4x4 output menu when the flyout hides; the window is
    // already hidden here, so no relayout is requested.
    sound_expanded_ = false;
    expand_motion_ = 0.0f;
    expand_target_ = 0.0f;
    outputs_.clear();
    outputs_loading_ = false;
    outputs_error_.clear();
    outputs_scroll_ = 0;
    ++outputs_seq_;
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

std::string ControlPanel::tile_key(const std::string& id) {
    return "tile:" + id;
}

std::string ControlPanel::ctl_key(const std::string& name) {
    return "ctl:" + name;
}

bool ControlPanel::set_target(std::map<std::string, Motion>& motions, const std::string& key,
                              float target) {
    Motion& motion = motions[key];
    if (motion.target == target) {
        return false;
    }
    motion.target = target;
    if (!animations_enabled_) {
        motion.value = target;
    }
    dirty_ = true;
    return true;
}

bool ControlPanel::update_hover_targets(const std::string& tile, const std::string& control) {
    bool changed = false;
    if (hover_tile_ != tile) {
        if (!hover_tile_.empty()) {
            changed |= set_target(hover_motions_, tile_key(hover_tile_), 0.0f);
        }
        hover_tile_ = tile;
        if (!hover_tile_.empty()) {
            changed |= set_target(hover_motions_, tile_key(hover_tile_), 1.0f);
        }
    }
    if (hover_control_ != control) {
        if (!hover_control_.empty()) {
            changed |= set_target(hover_motions_, hover_control_, 0.0f);
        }
        hover_control_ = control;
        if (!hover_control_.empty()) {
            changed |= set_target(hover_motions_, hover_control_, 1.0f);
        }
    }
    // Slider knobs grow while the pointer is on the slider tile or drags its track.
    changed |= set_target(hover_motions_, "knob:display",
                          (hover_tile_ == "display" || slider_drag_ == "display") ? 1.0f : 0.0f);
    changed |= set_target(hover_motions_, "knob:sound",
                          (hover_tile_ == "sound" || slider_drag_ == "sound") ? 1.0f : 0.0f);
    return changed;
}

void ControlPanel::advance_motions() {
    const auto now = std::chrono::steady_clock::now();
    double dt = std::chrono::duration<double>(now - last_motion_step_).count();
    last_motion_step_ = now;
    if (dt < 0.0 || dt > 0.1) {
        dt = 0.016; // first step or after a pause: one nominal frame
    }
    // Sound 4x4 morph: about 200 ms to settle.
    const float expand_before = expand_motion_;
    if (expand_motion_ != expand_target_) {
        if (!animations_enabled_) {
            expand_motion_ = expand_target_;
        } else {
            const float alpha = static_cast<float>(1.0 - std::exp(-dt / 0.055));
            expand_motion_ += (expand_target_ - expand_motion_) * alpha;
            if (std::fabs(expand_target_ - expand_motion_) < 0.004f) {
                expand_motion_ = expand_target_;
            }
        }
    }
    if (expand_before != 0.0f && expand_motion_ == 0.0f && !sound_expanded_ &&
        host_.layout_changed) {
        // Collapse settled: the window can shrink back to the 4x1 height.
        host_.layout_changed();
    }
    // Smooth exponential fades: about 150 ms to settle hover, about 100 ms to press down and
    // about 180 ms to spring back (D-051).
    const auto fade = [this, dt](Motion& motion, double tau) {
        if (motion.value == motion.target) {
            return;
        }
        if (!animations_enabled_) {
            motion.value = motion.target;
            return;
        }
        const float alpha = static_cast<float>(1.0 - std::exp(-dt / tau));
        motion.value += (motion.target - motion.value) * alpha;
        if (std::fabs(motion.target - motion.value) < 0.004f) {
            motion.value = motion.target;
        }
    };
    const double hover_tau = 0.15 / 4.0;
    for (auto& entry : hover_motions_) {
        fade(entry.second, hover_tau);
    }
    for (auto& entry : press_motions_) {
        fade(entry.second, entry.second.target > entry.second.value ? 0.10 / 4.0 : 0.18 / 4.0);
    }
}

void ControlPanel::update_animating() {
    animating_ = false;
    for (const auto& entry : hover_motions_) {
        if (entry.second.value != entry.second.target) {
            animating_ = true;
            break;
        }
    }
    if (!animating_) {
        for (const auto& entry : press_motions_) {
            if (entry.second.value != entry.second.target) {
                animating_ = true;
                break;
            }
        }
    }
    if (expand_motion_ != expand_target_) {
        animating_ = true;
    }
}

float ControlPanel::hover_value(const std::string& key) const {
    const auto it = hover_motions_.find(key);
    return it != hover_motions_.end() ? it->second.value : 0.0f;
}

float ControlPanel::press_value(const std::string& key) const {
    const auto it = press_motions_.find(key);
    return it != press_motions_.end() ? it->second.value : 0.0f;
}

void ControlPanel::clear_motions() {
    hover_motions_.clear();
    press_motions_.clear();
    hover_tile_.clear();
    hover_control_.clear();
    if (expand_motion_ != expand_target_) {
        expand_motion_ = expand_target_;
    }
    animating_ = false;
    last_motion_step_ = std::chrono::steady_clock::now();
    dirty_ = true;
}

bool ControlPanel::tick() {
    if (!animating_) {
        return false;
    }
    advance_motions();
    update_animating();
    dirty_ = true;
    return animating_;
}

void ControlPanel::set_animations_enabled(bool enabled) {
    if (animations_enabled_ == enabled) {
        return;
    }
    animations_enabled_ = enabled;
    if (!enabled) {
        for (auto& entry : hover_motions_) {
            entry.second.value = entry.second.target;
        }
        for (auto& entry : press_motions_) {
            entry.second.value = entry.second.target;
        }
        expand_motion_ = expand_target_;
        update_animating();
        dirty_ = true;
    }
}

std::string ControlPanel::tile_at(float x, float y) const {
    for (const auto& [id, rect] : hits_.tiles) {
        if (contains(rect, x, y)) {
            return id;
        }
    }
    return {};
}

std::string ControlPanel::control_at(float x, float y) const {
    if (edit_mode_) {
        for (const auto& [id, rect] : hits_.gallery) {
            if (contains(rect, x, y)) {
                return ctl_key("gallery:" + id);
            }
        }
        for (const auto& [id, rect] : hits_.remove_buttons) {
            if (contains(rect, x, y)) {
                return ctl_key("remove:" + id);
            }
        }
        for (const auto& [id, rect] : hits_.resize_buttons) {
            if (contains(rect, x, y)) {
                return ctl_key("resize:" + id);
            }
        }
        if (contains(hits_.reset_button, x, y)) {
            return ctl_key("reset");
        }
    }
    if (contains(hits_.settings_button, x, y)) {
        return ctl_key("settings");
    }
    if (contains(hits_.footer_button, x, y)) {
        return ctl_key("edit");
    }
    if (contains(hits_.mute_button, x, y)) {
        return ctl_key("mute");
    }
    if (contains(hits_.output_button, x, y)) {
        return ctl_key("output");
    }
    if (sound_expanded_) {
        for (const auto& [index, rect] : hits_.output_rows) {
            if (contains(rect, x, y)) {
                return ctl_key("outputrow:" + std::to_string(index));
            }
        }
    }
    for (int i = 0; i < 3; ++i) {
        if (contains(hits_.media[static_cast<std::size_t>(i)], x, y)) {
            return ctl_key("media:" + std::to_string(i));
        }
    }
    return {};
}

std::string ControlPanel::element_at(float x, float y) const {
    const std::string control = control_at(x, y);
    if (!control.empty()) {
        return control;
    }
    if (edit_mode_) {
        return {}; // tiles drag in edit mode instead of pressing
    }
    const std::string id = tile_at(x, y);
    if (id.empty() || id == "display" || id == "sound" || id == "media") {
        return {}; // sliders drag their track; the media tile has its own buttons
    }
    return tile_key(id);
}

void ControlPanel::toggle_radio(const std::string& id) {
    show_error(L"");
    // Flip the tile at once (D-051). The worker talks to Windows; its result applies the real
    // state (a rollback on failure). An unavailable radio keeps its look and only shows the
    // slim progress bar.
    bool target_wifi = wifi_.on;
    bool target_bt = bluetooth_.on;
    bool optimistic = false;
    if (id == "wifi") {
        if (wifi_.available) {
            target_wifi = !wifi_.on;
            optimistic = true;
        } else {
            target_wifi = true;
        }
    } else {
        if (bluetooth_.available) {
            target_bt = !bluetooth_.on;
            optimistic = true;
        } else {
            target_bt = true;
        }
    }
    if (optimistic) {
        if (id == "wifi") {
            wifi_.on = target_wifi;
            if (!target_wifi) {
                wifi_ssid_.clear();
            }
        } else {
            bluetooth_.on = target_bt;
        }
    }
    pending_.insert(id);
    ssid_retry_active_ = false;
    const std::uint64_t seq = ++radio_seq_;
    dirty_ = true;
    enqueue_job(
        [this, id, seq, target_wifi, target_bt] {
            std::string error;
            const platform::RadioStates before = platform::get_radio_states();
            const bool wifi_target = id == "wifi" ? target_wifi : before.wifi.on;
            const bool bt_target = id == "bluetooth" ? target_bt : before.bluetooth.on;
            WorkerResult result;
            result.kind = WorkerResult::Kind::Radio;
            result.seq = seq;
            if (!platform::set_radio(wifi_target, bt_target, false, error)) {
                spdlog::warn("Control Panel toggle '{}' failed: {}", id, error);
                result.error = "Could not change the radio state.";
            }
            result.radios = platform::get_radio_states();
            result.ssid = result.radios.wifi.on ? platform::get_wifi_ssid() : std::wstring();
            result.have_radios = true;
            push_result(std::move(result));
            if (host_.wake) {
                host_.wake();
            }
        },
        true);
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
        // Opening the Windows settings page can stall in the shell; keep it off the UI thread.
        enqueue_job(
            [this] {
                WorkerResult result;
                result.kind = WorkerResult::Kind::Action;
                if (!platform::open_settings_page(L"ms-settings:nearbysharing")) {
                    result.error = "Could not open Nearby Sharing settings.";
                }
                push_result(std::move(result));
                if (host_.wake) {
                    host_.wake();
                }
            },
            true);
        refresh_nearby();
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
        focus_.on = target; // flip at once; the worker result confirms or rolls back (D-051)
        pending_.insert(id);
        const std::uint64_t seq = ++focus_seq_;
        dirty_ = true;
        enqueue_job(
            [this, seq, target] {
                WorkerResult result;
                result.kind = WorkerResult::Kind::Focus;
                result.seq = seq;
                if (!platform::set_focus(target)) {
                    result.error = "Could not change the Focus session.";
                }
                result.focus = platform::get_focus();
                result.have_focus = true;
                push_result(std::move(result));
                if (host_.wake) {
                    host_.wake();
                }
            },
            true);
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
        // Shell launch off the UI thread; an error comes back through poll().
        enqueue_job(
            [this] {
                const HINSTANCE result =
                    ShellExecuteW(nullptr, L"open", L"calc.exe", nullptr, nullptr, SW_SHOWNORMAL);
                if (reinterpret_cast<INT_PTR>(result) <= 32) {
                    WorkerResult failed;
                    failed.kind = WorkerResult::Kind::Action;
                    failed.error = "Could not start Calculator.";
                    push_result(std::move(failed));
                    if (host_.wake) {
                        host_.wake();
                    }
                }
            },
            true);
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
        return island::ui::RectF{rect.left + 42.0f, y, rect.right - 60.0f, y + 6.0f};
    }
    return island::ui::RectF{rect.left + 42.0f, y, rect.right - 24.0f, y + 6.0f};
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

void ControlPanel::perform_element(const std::string& key) {
    if (key.rfind("tile:", 0) == 0) {
        const std::string id = key.substr(5);
        const auto it = hits_.tiles.find(id);
        const island::ui::RectF rect = it != hits_.tiles.end() ? it->second : island::ui::RectF{};
        toggle_widget(id, rect);
        return;
    }
    if (key.rfind("ctl:", 0) != 0) {
        return;
    }
    const std::string name = key.substr(4);
    if (name == "settings") {
        if (host_.open_settings) {
            host_.open_settings();
        }
        return;
    }
    if (name == "edit") {
        set_edit_mode(!edit_mode_);
        return;
    }
    if (name == "reset") {
        std::vector<std::string> ids =
            host_.extension_ids ? host_.extension_ids() : std::vector<std::string>{};
        shell::reset_control_panel_layout(layout_, ids);
        focus_tile_.clear();
        show_error(L"");
        after_layout_change(true);
        return;
    }
    if (name == "mute") {
        if (volume_available_ && platform::set_mute(!volume_muted_)) {
            refresh_media_and_media_volume();
        } else if (volume_available_) {
            show_error(L"Could not change the mute state.");
        }
        dirty_ = true;
        return;
    }
    if (name == "output") {
        if (sound_expanded_) {
            collapse_sound();
        } else {
            expand_sound();
        }
        return;
    }
    if (name.rfind("outputrow:", 0) == 0) {
        const std::size_t index = static_cast<std::size_t>(std::atoi(name.c_str() + 10));
        set_default_output(index);
        return;
    }
    if (name.rfind("media:", 0) == 0) {
        if (host_.media_command) {
            // Buttons: previous, play/pause, next -> commands 2, 0, 1.
            const int index = name.size() > 6 ? name[6] - '0' : 0;
            const int command = index == 0 ? 2 : (index == 1 ? 0 : 1);
            host_.media_command(command);
        }
        return;
    }
    if (name.rfind("gallery:", 0) == 0) {
        const std::string id = name.substr(8);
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
    if (name.rfind("remove:", 0) == 0) {
        const std::string id = name.substr(7);
        if (shell::remove_control_tile(layout_, id)) {
            if (focus_tile_ == id) {
                focus_tile_.clear();
            }
            show_error(L"");
            after_layout_change(true);
        }
        return;
    }
    if (name.rfind("resize:", 0) == 0) {
        const std::string id = name.substr(7);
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

void ControlPanel::on_mouse_down(float x, float y) {
    keyboard_mode_ = false;
    if (!contains(hits_.panel, x, y)) {
        return;
    }
    advance_motions();
    if (!last_error_.empty()) {
        show_error(L"");
    }
    const std::string tile_id = tile_at(x, y);
    const std::string control = control_at(x, y);
    // Edit mode drags whole tiles; the buttons on the tiles and in the footer still press.
    if (edit_mode_ && control.empty() && !tile_id.empty()) {
        drag_tile_ = tile_id;
        dragging_ = true;
        drag_moved_ = false;
        drag_start_ = island::ui::PointF{x, y};
        focus_tile_ = tile_id;
        dirty_ = true;
        if (host_.wake) {
            host_.wake();
        }
        return;
    }
    // Slider tiles grab their track at once; the knob grows while hovered or dragged (D-051).
    // The expanded Sound output menu has no slider, so its body does not drag.
    const bool sound_menu = tile_id == "sound" && sound_expanded_;
    if (!edit_mode_ && control.empty() && !sound_menu &&
        (tile_id == "display" || tile_id == "sound")) {
        const auto it = hits_.tiles.find(tile_id);
        if (it != hits_.tiles.end()) {
            slider_drag_ = tile_id;
            update_hover_targets(hover_tile_, hover_control_);
            update_animating();
            apply_slider(tile_id, it->second, x);
            if (host_.wake) {
                host_.wake();
            }
        }
        return;
    }
    const std::string element = element_at(x, y);
    if (!element.empty()) {
        press_target_ = element;
        set_target(press_motions_, element, 1.0f);
        update_animating();
        if (host_.wake) {
            host_.wake();
        }
    }
}

bool ControlPanel::on_mouse_move(float x, float y) {
    keyboard_mode_ = false;
    if (dragging_) {
        if (!drag_moved_ &&
            (std::fabs(x - drag_start_.x) > 6.0f || std::fabs(y - drag_start_.y) > 6.0f)) {
            drag_moved_ = true;
        }
        if (!drag_moved_) {
            return false;
        }
        const shell::DesktopGrid g = grid();
        const shell::ControlPanelTile* tile = shell::find_control_tile(layout_, drag_tile_);
        if (tile == nullptr) {
            return false;
        }
        int col = 0;
        int row = 0;
        shell::control_cell_at(x, y, kControlPanelPad, kControlPanelPad, g.cell_size, g.gap,
                               tile->w, tile->h, col, row);
        if (shell::move_control_tile(layout_, drag_tile_, col, row)) {
            dirty_ = true;
            after_layout_change(true);
            return true;
        }
        return false;
    }
    if (!slider_drag_.empty()) {
        const shell::DesktopGrid g = grid();
        const shell::ControlPanelTile* tile = shell::find_control_tile(layout_, slider_drag_);
        if (tile == nullptr) {
            slider_drag_.clear();
            return true;
        }
        const island::ui::RectF rect =
            shell::control_tile_rect(*tile, kControlPanelPad, kControlPanelPad, g.cell_size, g.gap);
        apply_slider(slider_drag_, rect, x);
        if (host_.wake) {
            host_.wake();
        }
        return true;
    }
    advance_motions();
    bool changed = false;
    // Press-and-drag-off cancels the press and the action on release (D-051).
    if (!press_target_.empty() && element_at(x, y) != press_target_) {
        changed |= set_target(press_motions_, press_target_, 0.0f);
        press_target_.clear();
    }
    changed |= update_hover_targets(tile_at(x, y), control_at(x, y));
    update_animating();
    if (changed && host_.wake) {
        host_.wake();
    }
    return changed;
}

bool ControlPanel::on_mouse_leave() {
    advance_motions();
    bool changed = update_hover_targets({}, {});
    if (!press_target_.empty()) {
        changed |= set_target(press_motions_, press_target_, 0.0f);
        press_target_.clear();
    }
    update_animating();
    if (changed && host_.wake) {
        host_.wake();
    }
    return changed;
}

void ControlPanel::on_mouse_up(float x, float y) {
    if (dragging_) {
        dragging_ = false;
        drag_tile_.clear();
        if (edit_mode_) {
            after_layout_change(true);
        } else if (host_.wake) {
            host_.wake();
        }
        return;
    }
    if (!slider_drag_.empty()) {
        slider_drag_.clear();
        advance_motions();
        // Refresh hover from the release point: dragging off the tile clears its highlight and
        // lets the knob shrink again.
        update_hover_targets(tile_at(x, y), control_at(x, y));
        update_animating();
        refresh_media_and_media_volume();
        if (host_.wake) {
            host_.wake();
        }
        return;
    }
    advance_motions();
    bool activate = false;
    std::string key;
    if (!press_target_.empty()) {
        key = press_target_;
        press_target_.clear();
        set_target(press_motions_, key, 0.0f);
        activate = element_at(x, y) == key;
    }
    update_animating();
    dirty_ = true;
    if (activate) {
        perform_element(key);
    }
    if (host_.wake) {
        host_.wake();
    }
}

bool ControlPanel::on_wheel(float delta, float x, float y) {
    if (!sound_expanded_ || !contains(hits_.outputs_area, x, y)) {
        return false;
    }
    const int count = static_cast<int>(outputs_.size());
    const int visible =
        std::max(1, static_cast<int>(hits_.outputs_area.height() / kOutputRowPitch));
    const int max_scroll = std::max(0, count - visible);
    const int step = static_cast<int>(std::lround(delta));
    const int next = std::clamp(outputs_scroll_ - step, 0, max_scroll);
    if (next == outputs_scroll_) {
        return false;
    }
    outputs_scroll_ = next;
    dirty_ = true;
    if (host_.wake) {
        host_.wake();
    }
    return true;
}

bool ControlPanel::on_key(unsigned int vk) {
    if (vk == VK_ESCAPE && edit_mode_) {
        set_edit_mode(false);
        return true;
    }
    if (vk == VK_ESCAPE && sound_expanded_) {
        collapse_sound();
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
                                 bool available, int tile_w, int tile_h, bool pending, float hover,
                                 float press) {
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
        draw_glass_tile(renderer, rect, radius, shape_exp, theme, dark_, glass_, hover, press);
    } else {
        core::Color fill = mix(neutral_module(dark_), dark_ ? white(0.19f) : black(0.11f), hover);
        fill = mix(fill, ink, 0.10f * press);
        draw_tile_surface(renderer, rect, radius, shape_exp, fill, module_border(dark_));
    }

    // The glyph chip is a true circle (exponent 2) on every pill size (D-048); the glyph is
    // 28 DIP inside the 40 DIP chip (D-049).
    const float badge = kChipSize;
    const float badge_x = rect.left + (compact_tile ? (rect.width() - badge) * 0.5f : 6.0f);
    const float badge_y = rect.top + (rect.height() - badge) * 0.5f;
    const island::ui::RectF badge_rect{badge_x, badge_y, badge_x + badge, badge_y + badge};
    renderer.fill_squircle(badge_rect, badge * 0.5f, 2.0f, badge_fill);

    if (compact_tile) {
        renderer.draw_symbol(symbol, badge_rect, kChipGlyph, badge_glyph);
        return;
    }
    // Pills center the glyph by its visible shape inside the 40 DIP chip, so the padding looks
    // the same on the left, right, top and bottom (D-051).
    renderer.draw_symbol_centered(symbol, badge_rect, kChipGlyph, badge_glyph);
    const float text_left = badge_rect.right + 5.0f;
    const float text_right = rect.right - (edit_mode_ ? 30.0f : 4.0f);
    const float title_width = std::max(0.0f, text_right - text_left);
    const float value_width = std::max(0.0f, text_right - text_left);
    renderer.draw_text(
        ellipsize(renderer, title, kTitleSize, theme.typography.title_weight, title_width),
        island::ui::RectF{text_left, rect.top + 14.0f, text_right, rect.top + 32.0f}, kTitleSize,
        theme.typography.title_weight, title_ink);
    // The value shows the flipped state at once while the progress bar runs (D-051).
    renderer.draw_text(ellipsize(renderer, value, kValueSize, theme.typography.weight, value_width),
                       island::ui::RectF{text_left, rect.top + 32.0f, text_right, rect.top + 49.0f},
                       kValueSize, theme.typography.weight, sub_ink);
    if (pending) {
        const island::ui::RectF track{text_left, rect.bottom - 11.0f, rect.right - 14.0f,
                                      rect.bottom - 8.0f};
        renderer.fill_squircle(track, 1.5f, exponent, with_alpha(ink, 0.22f));
        renderer.fill_squircle(island::ui::RectF{track.left, track.top,
                                                 track.left + track.width() * 0.4f, track.bottom},
                               1.5f, exponent, colors.accent);
    }
}

void ControlPanel::render_slider_bg(island::ui::Renderer& renderer,
                                    const shell::ControlPanelTile& tile,
                                    const island::ui::RectF& rect, const core::Theme& theme,
                                    float exponent, float hover) {
    const float radius = tile_radius(rect);
    const float shape_exp =
        tile.id == "sound" ? sound_shape_exp_ : tile_exponent(tile.w, tile.h, exponent);
    // The sliders stay glass in Blur/Liquid even when the hardware reports no value (D-047).
    if (glass_ != core::GlassMode::Off) {
        draw_glass_tile(renderer, rect, radius, shape_exp, theme, dark_, glass_, hover, 0.0f);
    } else {
        const core::Color fill =
            mix(neutral_module(dark_), dark_ ? white(0.18f) : black(0.10f), hover);
        draw_tile_surface(renderer, rect, radius, shape_exp, fill, module_border(dark_));
    }
}

void ControlPanel::render_slider(island::ui::Renderer& renderer,
                                 const shell::ControlPanelTile& tile, const island::ui::RectF& rect,
                                 const core::Theme& theme, const core::ColorSet& colors,
                                 float exponent, bool is_sound, float hover, bool draw_bg,
                                 float layer_alpha, bool draw_output) {
    if (draw_bg) {
        render_slider_bg(renderer, tile, rect, theme, exponent, hover);
    }
    const float la = std::clamp(layer_alpha, 0.0f, 1.0f);
    auto A = [la](float value) { return value * la; };
    const core::Color ink = colors.text;
    const bool available = is_sound ? volume_available_ : brightness_available_;
    float value = 0.0f;
    if (is_sound) {
        value = volume_muted_ ? 0.0f : volume_;
    } else if (brightness_available_) {
        value = static_cast<float>(brightness_) / 100.0f;
    }
    value = std::clamp(value, 0.0f, 1.0f);

    renderer.draw_text(tile.id == "display" ? L"Display" : L"Sound",
                       island::ui::RectF{rect.left + 48.0f, rect.top + 10.0f, rect.right - 48.0f,
                                         rect.top + 28.0f},
                       kTitleSize, theme.typography.title_weight,
                       with_alpha(ink, A(available ? 1.0f : 0.78f)));

    const island::ui::RectF track = slider_track_rect(tile.id, rect);
    const float track_mid = track.center().y;
    renderer.fill_squircle(track, track.height() * 0.5f, exponent,
                           with_alpha(ink, A(available ? 0.24f : 0.12f)));
    const float knob_x = track.left + track.width() * value;
    const bool filled = available && !(is_sound && volume_muted_);
    if (knob_x > track.left + 1.0f) {
        renderer.fill_squircle(island::ui::RectF{track.left, track.top, knob_x, track.bottom},
                               track.height() * 0.5f, exponent,
                               filled ? with_alpha(ink, A(0.96f)) : with_alpha(ink, A(0.32f)));
    }
    // The knob grows a little while the slider tile is hovered or dragged (D-051); the tile
    // itself stays still so the track does not move under the pointer.
    const float knob_radius = 7.0f * (1.0f + 0.10f * hover_value("knob:" + tile.id));
    draw_tile_surface(renderer,
                      island::ui::RectF{knob_x - knob_radius, track_mid - knob_radius,
                                        knob_x + knob_radius, track_mid + knob_radius},
                      knob_radius, exponent,
                      available ? white(A(0.97f)) : with_alpha(ink, A(0.45f)),
                      with_alpha(black(1.0f), A(0.14f)));

    const float icon_alpha = available ? 0.92f : 0.45f;
    // The left icon is the only icon on the left side; it shows the value state. For Sound it
    // is the mute button.
    const island::ui::RectF icon_rect =
        is_sound ? sound_icon_rect(rect)
                 : island::ui::RectF{rect.left + 8.0f, track_mid - 15.0f, rect.left + 38.0f,
                                     track_mid + 15.0f};
    if (is_sound) {
        const std::string state_key =
            sound_state_key(volume_muted_, volume_muted_ ? 0.0f : volume_);
        const std::wstring glyph =
            state_icon("volume", state_key, sound_state_glyph(volume_muted_, volume_));
        const float mute_hover = hover_value(ctl_key("mute"));
        const float mute_press = press_value(ctl_key("mute"));
        const float hl = glass_feedback_alpha(dark_, mute_hover, mute_press);
        if (hl > 0.002f) {
            renderer.fill_squircle(icon_rect, icon_rect.height() * 0.5f, 2.0f,
                                   overlay_ink(dark_, A(hl)));
        }
        PressScale scale(renderer, mute_press, icon_rect.center().x, icon_rect.center().y);
        renderer.draw_symbol(
            glyph, icon_rect, 22.0f,
            with_alpha(ink, A(volume_muted_ ? (available ? 0.98f : 0.45f) : icon_alpha)));
        if (draw_output) {
            const island::ui::RectF output = sound_output_rect(rect);
            const float output_hover = hover_value(ctl_key("output"));
            const float output_press = press_value(ctl_key("output"));
            PressScale output_scale(renderer, output_press, output.center().x, output.center().y);
            const float extra = 0.06f * sound_morph_t_;
            draw_tile_surface(
                renderer, output, output.height() * 0.5f, 2.0f,
                with_alpha(ink, A(0.11f + extra + 0.07f * output_hover + 0.06f * output_press)),
                with_alpha(ink, A(0.06f)));
            renderer.draw_symbol(L"\uE772", output, 13.0f, with_alpha(ink, A(0.85f)));
        }
    } else {
        // Display: one monitor icon on the left whose state follows the brightness level
        // (dimmed for low, brighter for medium and high). Settings can override the glyph
        // per state (display_low / display_medium / display_high).
        const int level = brightness_available_ ? brightness_ : 0;
        const std::string state_key = display_state_key(level);
        const std::wstring fallback = L"\uE706";
        const std::wstring glyph = state_icon("volume", state_key, fallback);
        const bool custom = glyph != fallback;
        const float alpha =
            custom ? (available ? 0.95f : 0.45f) : (available ? display_state_alpha(level) : 0.45f);
        renderer.draw_symbol(glyph, icon_rect, 18.0f, with_alpha(ink, A(alpha)));
    }
}

void ControlPanel::render_sound_outputs(island::ui::Renderer& renderer,
                                        const shell::ControlPanelTile& tile,
                                        const island::ui::RectF& rect, const core::Theme& theme,
                                        const core::ColorSet& colors, float exponent, float hover,
                                        bool draw_bg, float layer_alpha, bool draw_output) {
    if (draw_bg) {
        render_slider_bg(renderer, tile, rect, theme, exponent, hover);
    }
    const float la = std::clamp(layer_alpha, 0.0f, 1.0f);
    auto A = [la](float value) { return value * la; };
    const core::Color ink = colors.text;

    // Header: title on the left (no left glyph in the output list), output button on the right.
    renderer.draw_text(L"Sound",
                       island::ui::RectF{rect.left + 16.0f, rect.top + 10.0f, rect.right - 56.0f,
                                         rect.top + 28.0f},
                       kTitleSize, theme.typography.title_weight, with_alpha(ink, A(0.98f)));
    if (draw_output) {
        const island::ui::RectF output = sound_header_output_rect(rect);
        const float output_hover = hover_value(ctl_key("output"));
        const float output_press = press_value(ctl_key("output"));
        PressScale scale(renderer, output_press, output.center().x, output.center().y);
        draw_tile_surface(renderer, output, output.height() * 0.5f, 2.0f,
                          with_alpha(ink, A(0.17f + 0.07f * output_hover + 0.06f * output_press)),
                          with_alpha(ink, A(0.06f)));
        renderer.draw_symbol(L"\uE772", output, 13.0f, with_alpha(ink, A(0.85f)));
    }

    const island::ui::RectF area{rect.left + 10.0f, rect.top + 42.0f, rect.right - 10.0f,
                                 rect.bottom - 12.0f};
    hits_.outputs_area = area;
    hits_.output_rows.clear();
    renderer.push_clip(area);
    if (outputs_.empty()) {
        std::wstring message;
        core::Color color = with_alpha(ink, A(0.65f));
        if (!outputs_error_.empty()) {
            message = outputs_error_;
            color = with_alpha(colors.danger, A(0.95f));
        } else if (outputs_loading_) {
            message = L"Loading\u2026";
        } else {
            message = L"No output devices";
        }
        renderer.draw_text(
            ellipsize(renderer, message, kValueSize, theme.typography.weight, area.width()), area,
            kValueSize, theme.typography.weight, color, island::ui::TextAlign::Center);
    } else {
        const int count = static_cast<int>(outputs_.size());
        const int visible = std::max(1, static_cast<int>(area.height() / kOutputRowPitch));
        const int max_scroll = std::max(0, count - visible);
        outputs_scroll_ = std::clamp(outputs_scroll_, 0, max_scroll);
        for (int row = 0; row < visible; ++row) {
            const int index = outputs_scroll_ + row;
            if (index >= count) {
                break;
            }
            const float top = area.top + static_cast<float>(row) * kOutputRowPitch;
            if (top + 12.0f > area.bottom) {
                break;
            }
            const island::ui::RectF row_rect{area.left, top, area.right, top + kOutputRowHeight};
            const platform::AudioOutput& device = outputs_[static_cast<std::size_t>(index)];
            const std::string key = ctl_key("outputrow:" + std::to_string(index));
            const float row_hover = hover_value(key);
            const float row_press = press_value(key);
            const float hl = glass_feedback_alpha(dark_, row_hover, row_press);
            if (hl > 0.002f || device.is_default) {
                const float base = device.is_default ? (dark_ ? 0.10f : 0.06f) : 0.0f;
                renderer.fill_squircle(row_rect, 10.0f, exponent,
                                       overlay_ink(dark_, A(std::max(base, hl))));
            }
            renderer.draw_symbol(L"\uE767",
                                 island::ui::RectF{row_rect.left + 8.0f, row_rect.top,
                                                   row_rect.left + 30.0f, row_rect.bottom},
                                 15.0f, with_alpha(ink, A(device.is_default ? 0.95f : 0.70f)));
            const float text_left = row_rect.left + 34.0f;
            const float text_right = row_rect.right - (device.is_default ? 30.0f : 8.0f);
            renderer.draw_text(
                ellipsize(renderer, device.name, kValueSize + 1.0f, theme.typography.weight,
                          std::max(0.0f, text_right - text_left)),
                island::ui::RectF{text_left, row_rect.top, text_right, row_rect.bottom},
                kValueSize + 1.0f, theme.typography.weight, with_alpha(ink, A(0.96f)));
            if (device.is_default) {
                renderer.draw_symbol(L"\uE73E",
                                     island::ui::RectF{row_rect.right - 28.0f, row_rect.top,
                                                       row_rect.right - 6.0f, row_rect.bottom},
                                     13.0f, with_alpha(ink, A(0.85f)));
            }
            hits_.output_rows.emplace_back(static_cast<std::size_t>(index), row_rect);
        }
        if (max_scroll > 0) {
            const float track_h = area.height();
            const float thumb_h =
                std::max(20.0f, track_h * static_cast<float>(visible) / static_cast<float>(count));
            const float thumb_y =
                area.top + (track_h - thumb_h) * (static_cast<float>(outputs_scroll_) /
                                                  static_cast<float>(max_scroll));
            renderer.fill_squircle(
                island::ui::RectF{area.right - 3.0f, thumb_y, area.right, thumb_y + thumb_h}, 1.5f,
                exponent, with_alpha(ink, A(0.30f)));
        }
        if (!outputs_error_.empty()) {
            renderer.draw_text(
                ellipsize(renderer, outputs_error_, kValueSize - 1.0f, theme.typography.weight,
                          area.width()),
                island::ui::RectF{area.left, area.bottom - 16.0f, area.right, area.bottom},
                kValueSize - 1.0f, theme.typography.weight, with_alpha(colors.danger, A(0.95f)),
                island::ui::TextAlign::Center);
        }
    }
    renderer.pop_clip();
}

void ControlPanel::render_media(island::ui::Renderer& renderer, const island::ui::RectF& rect,
                                const core::Theme& theme, const core::ColorSet& colors,
                                float exponent, float hover) {
    const float radius = tile_radius(rect);
    if (glass_ != core::GlassMode::Off) {
        draw_glass_tile(renderer, rect, radius, exponent, theme, dark_, glass_, hover, 0.0f);
    } else {
        const core::Color fill =
            mix(neutral_module(dark_), dark_ ? white(0.18f) : black(0.10f), hover);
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

    // Plain glyph transport controls (D-047 reference): each button fades in a soft round
    // highlight on hover and scales down a little when pressed (D-051).
    const auto buttons = media_button_rects(rect);
    const std::array<const wchar_t*, 3> glyphs = {L"\uE892", media_.playing ? L"\uE769" : L"\uE768",
                                                  L"\uE893"};
    for (int i = 0; i < 3; ++i) {
        const island::ui::RectF& b = buttons[static_cast<std::size_t>(i)];
        const std::string key = ctl_key("media:" + std::to_string(i));
        const float button_hover = hover_value(key);
        const float button_press = press_value(key);
        const float alpha = glass_feedback_alpha(dark_, button_hover, button_press);
        if (alpha > 0.002f) {
            renderer.fill_squircle(b, b.height() * 0.5f, 2.0f, overlay_ink(dark_, alpha));
        }
        PressScale scale(renderer, button_press, b.center().x, b.center().y);
        const float size = i == 1 ? 23.0f : 19.0f;
        renderer.draw_symbol(glyphs[static_cast<std::size_t>(i)], b, size,
                             media_.available ? with_alpha(ink, 0.96f) : with_alpha(ink, 0.38f));
    }
}

void ControlPanel::render_round(island::ui::Renderer& renderer, const island::ui::RectF& rect,
                                const core::Theme& theme, const core::ColorSet& colors,
                                float exponent, const std::wstring& symbol, bool dim, bool error,
                                bool selected, float hover, float press) {
    (void)exponent;
    const float radius = std::min(rect.width(), rect.height()) * 0.5f;
    const core::Color ink = colors.text;
    if (!error && !dim && glass_ != core::GlassMode::Off) {
        draw_glass_tile(renderer, rect, radius, 2.0f, theme, dark_, glass_, hover, press);
    } else {
        core::Color fill = error ? with_alpha(colors.danger, 0.24f) : neutral_module(dark_);
        core::Color border = error ? with_alpha(colors.danger, 0.85f) : module_border(dark_);
        if (selected) {
            border = with_alpha(colors.accent, 0.95f);
        }
        if (!error) {
            fill = mix(fill, dark_ ? white(0.19f) : black(0.11f), hover);
            fill = mix(fill, ink, 0.10f * press);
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
    const std::string key = tile_key(tile.id);
    const float hover = hover_value(key);
    const float press = press_value(key);
    const bool ring = focused && keyboard_mode_;

    if (ring) {
        const float radius = tile_radius(rect);
        renderer.fill_squircle(island::ui::RectF{rect.left - 3.0f, rect.top - 3.0f,
                                                 rect.right + 3.0f, rect.bottom + 3.0f},
                               radius + 3.0f, tile_exponent(tile.w, tile.h, exponent),
                               with_alpha(colors.accent, 0.95f));
    }
    // Press feedback scales the whole tile (background, content and glyph) around its center.
    PressScale scale(renderer, press, rect.center().x, rect.center().y);
    if (tile.id == "display") {
        render_slider(renderer, tile, rect, theme, colors, exponent, false, hover);
        return;
    }
    if (tile.id == "sound") {
        const float t = std::clamp(sound_morph_t_, 0.0f, 1.0f);
        if (t <= 0.001f && !sound_expanded_) {
            hits_.output_button = sound_output_rect(rect);
            hits_.mute_button = sound_icon_rect(rect);
            render_slider(renderer, tile, rect, theme, colors, exponent, true, hover);
            return;
        }
        if (t >= 0.999f && sound_expanded_) {
            hits_.output_button = sound_header_output_rect(rect);
            render_sound_outputs(renderer, tile, rect, theme, colors, exponent, hover, true, 1.0f);
            return;
        }
        // In-place morph 4x1 <-> 4x4: the tile grows and its neighbours slide; the slider
        // content (with its left glyph) fades out in the top 4x1 area while the output list
        // fades in. No scaling and no dark veil.
        const shell::DesktopGrid g = grid();
        const island::ui::RectF slider_rect{rect.left, rect.top, rect.right,
                                            rect.top + g.cell_size};
        const float out_a = std::clamp(1.0f - t * 1.6f, 0.0f, 1.0f);
        const float in_a = std::clamp((t - 0.25f) / 0.75f, 0.0f, 1.0f);
        render_slider_bg(renderer, tile, rect, theme, exponent, hover);
        if (out_a > 0.002f) {
            render_slider(renderer, tile, slider_rect, theme, colors, exponent, true, hover, false,
                          out_a, false);
        }
        if (in_a > 0.002f) {
            render_sound_outputs(renderer, tile, rect, theme, colors, exponent, hover, false, in_a,
                                 false);
        }
        if (t < 0.5f) {
            hits_.mute_button = sound_icon_rect(slider_rect);
        }
        // One output button slides from the slider row to the card header.
        const island::ui::RectF output =
            lerp_rect(sound_output_rect(slider_rect), sound_header_output_rect(rect), t);
        hits_.output_button = output;
        const float output_hover = hover_value(ctl_key("output"));
        const float output_press = press_value(ctl_key("output"));
        PressScale output_scale(renderer, output_press, output.center().x, output.center().y);
        draw_tile_surface(renderer, output, output.height() * 0.5f, 2.0f,
                          with_alpha(colors.text, 0.11f + 0.06f * t + 0.07f * output_hover +
                                                      0.06f * output_press),
                          with_alpha(colors.text, 0.06f));
        renderer.draw_symbol(L"\uE772", output, 13.0f, with_alpha(colors.text, 0.85f));
        return;
    }
    if (tile.id == "media") {
        const auto buttons = media_button_rects(rect);
        for (int i = 0; i < 3; ++i) {
            hits_.media[static_cast<std::size_t>(i)] = buttons[static_cast<std::size_t>(i)];
        }
        render_media(renderer, rect, theme, colors, exponent, hover);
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
                         ext.symbol.empty() ? L"\uE90F" : ext.symbol, false, error, ring, hover,
                         press);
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
            draw_glass_tile(renderer, rect, radius, shape_exp, theme, dark_, glass_, hover, press);
        } else {
            core::Color fill = error ? with_alpha(colors.danger, 0.24f) : neutral_module(dark_);
            if (!error) {
                fill = mix(fill, dark_ ? white(0.19f) : black(0.11f), hover);
                fill = mix(fill, colors.text, 0.10f * press);
            }
            const core::Color border =
                error ? with_alpha(colors.danger, 0.85f) : module_border(dark_);
            draw_tile_surface(renderer, rect, radius, shape_exp, fill, border);
        }
        renderer.fill_squircle(badge_rect, badge * 0.5f, 2.0f,
                               ext.on ? white(0.97f) : (dark_ ? white(0.16f) : black(0.08f)));
        renderer.draw_symbol_centered(ext.symbol.empty() ? L"\uE90F" : ext.symbol, badge_rect,
                                      kChipGlyph, ext.on ? active_ink : colors.text);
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
                      available, tile.w, tile.h, pending_.count(tile.id) > 0, hover, press);
        return;
    }
    const BuiltinInfo* info = builtin_info(tile.id);
    render_round(renderer, rect, theme, colors, exponent,
                 info != nullptr ? info->symbol : L"\uE90F", false, false, ring, hover, press);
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
    const shell::ControlPanelLayout collapsed = layout_;
    const shell::ControlPanelLayout expanded = expanded_layout_copy(layout_);
    const float m = std::clamp(expand_motion_, 0.0f, 1.0f);
    const auto ease_out = [](float v) {
        v = std::clamp(v, 0.0f, 1.0f);
        const float inv = 1.0f - v;
        return 1.0f - inv * inv * inv;
    };
    const float morph = sound_expanded_ ? ease_out(m) : (1.0f - ease_out(1.0f - m));
    sound_morph_t_ = morph;
    sound_shape_exp_ = 2.0f + (exponent - 2.0f) * morph;
    const shell::ControlPanelLayout& shown = expanded;
    const float grid_h0 =
        shell::control_panel_height(g.cell_size, g.gap, shell::control_panel_rows(collapsed));
    const float grid_h1 =
        shell::control_panel_height(g.cell_size, g.gap, shell::control_panel_rows(expanded));
    const float grid_bottom =
        kControlPanelPad + lerp_f(grid_h0, grid_h1, morph) - kControlPanelPad * 2.0f;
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

    for (const shell::ControlPanelTile& tile : shown.tiles) {
        island::ui::RectF rect =
            shell::control_tile_rect(tile, kControlPanelPad, kControlPanelPad, g.cell_size, g.gap);
        const shell::ControlPanelTile* base_tile = shell::find_control_tile(collapsed, tile.id);
        if (base_tile != nullptr && morph < 0.999f && base_tile != &tile) {
            const island::ui::RectF from_rect = shell::control_tile_rect(
                *base_tile, kControlPanelPad, kControlPanelPad, g.cell_size, g.gap);
            rect = lerp_rect(from_rect, rect, morph);
        }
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
        for (const shell::ControlPanelTile& tile : shown.tiles) {
            const auto remove_it = hits_.remove_buttons.find(tile.id);
            if (remove_it != hits_.remove_buttons.end()) {
                const island::ui::RectF button = remove_it->second;
                const std::string key = ctl_key("remove:" + tile.id);
                const float hover = hover_value(key);
                const float press = press_value(key);
                PressScale scale(renderer, press, button.center().x, button.center().y);
                draw_tile_surface(
                    renderer, button, button.height() * 0.5f, exponent,
                    mix(with_alpha(colors.surface, 0.92f), colors.accent, 0.14f * hover),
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
                const std::string key = ctl_key("resize:" + tile.id);
                const float hover = hover_value(key);
                const float press = press_value(key);
                PressScale scale(renderer, press, button.center().x, button.center().y);
                draw_tile_surface(
                    renderer, button, button.height() * 0.5f, exponent,
                    mix(with_alpha(colors.surface, 0.90f), colors.accent, 0.14f * hover),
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
                const std::string key = ctl_key("gallery:" + available[i]);
                const float hover = hover_value(key);
                const float press = press_value(key);
                PressScale scale(renderer, press, chip.center().x, chip.center().y);
                const core::Color base = dark_ ? white(0.12f) : black(0.07f);
                const core::Color hot = dark_ ? white(0.22f) : black(0.12f);
                core::Color fill = mix(base, hot, hover);
                fill = mix(fill, colors.text, 0.10f * press);
                draw_tile_surface(renderer, chip, chip.height() * 0.5f, exponent, fill,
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
    auto footer_button = [&](const island::ui::RectF& rect, const std::wstring& label,
                             const std::string& key) {
        const float hover = hover_value(key);
        const float press = press_value(key);
        PressScale scale(renderer, press, rect.center().x, rect.center().y);
        if (glass != core::GlassMode::Off) {
            draw_glass_tile(renderer, rect, footer_radius, 2.0f, theme, dark, glass, hover, press);
        } else {
            core::Color fill =
                mix(neutral_module(dark_), dark_ ? white(0.19f) : black(0.11f), hover);
            fill = mix(fill, colors.text, 0.10f * press);
            draw_tile_surface(renderer, rect, footer_radius, exponent, fill, module_border(dark_));
        }
        renderer.draw_text(label, rect, kFooterSize, theme.typography.title_weight, colors.text,
                           island::ui::TextAlign::Center);
    };
    footer_button(hits_.settings_button, L"Settings", ctl_key("settings"));
    if (edit_mode_) {
        footer_button(hits_.reset_button, L"Reset", ctl_key("reset"));
    }
    footer_button(hits_.footer_button, edit_mode_ ? L"Done" : L"Edit Controls", ctl_key("edit"));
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
