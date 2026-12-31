#include "media.hpp"

#include "island/components/render_chip.hpp"

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>
#include <chrono>
#include <cstring>

namespace island::components {
namespace {

using winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession;
using winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionManager;
using winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionMediaProperties;
using winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackStatus;

} // namespace

struct MediaComponent::Shared {
    std::mutex mutex;
    bool has_session = false;
    bool playing = false;
    std::wstring title;
    std::wstring artist;
    std::shared_ptr<const std::vector<std::uint8_t>> artwork;
    double position = 0.0;
    double duration = 0.0;
    std::function<void()> request_redraw;

    static bool same_bytes(const std::shared_ptr<const std::vector<std::uint8_t>>& a,
                           const std::shared_ptr<const std::vector<std::uint8_t>>& b) {
        if (a == b) {
            return true;
        }
        if (a == nullptr || b == nullptr) {
            return false;
        }
        return a->size() == b->size() && std::memcmp(a->data(), b->data(), a->size()) == 0;
    }

    void publish(bool has, bool is_playing, std::wstring new_title, std::wstring new_artist,
                 std::shared_ptr<const std::vector<std::uint8_t>> new_artwork, double pos = 0.0,
                 double dur = 0.0) {
        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(mutex);
            // Keep the old pointer when the bytes match, so render caches stay valid.
            if (same_bytes(artwork, new_artwork)) {
                new_artwork = artwork;
            }
            changed = has_session != has || playing != is_playing || title != new_title ||
                      artist != new_artist || artwork != new_artwork;
            position = pos;
            duration = dur;
            has_session = has;
            playing = is_playing;
            title = std::move(new_title);
            artist = std::move(new_artist);
            artwork = std::move(new_artwork);
        }
        if (changed && request_redraw) {
            request_redraw();
        }
    }
};

namespace {

struct WorkerContext {
    std::shared_ptr<MediaComponent::Shared> shared;
    GlobalSystemMediaTransportControlsSessionManager manager{nullptr};
    GlobalSystemMediaTransportControlsSession session{nullptr};
    std::mutex mutex;
    bool playback_hooked = false;
    bool properties_hooked = false;
    winrt::event_token playback_token{};
    winrt::event_token properties_token{};
    std::wstring properties_key;
    std::shared_ptr<const std::vector<std::uint8_t>> artwork;

    static std::shared_ptr<const std::vector<std::uint8_t>>
    read_thumbnail(const GlobalSystemMediaTransportControlsSessionMediaProperties& properties) {
        try {
            const auto thumbnail = properties.Thumbnail();
            if (thumbnail == nullptr) {
                return {};
            }
            const auto stream = thumbnail.OpenReadAsync().get();
            if (stream == nullptr) {
                return {};
            }
            const std::uint64_t size = stream.Size();
            if (size == 0 || size > 8u * 1024u * 1024u) {
                return {};
            }
            winrt::Windows::Storage::Streams::DataReader reader(stream.GetInputStreamAt(0));
            const auto loaded = reader.LoadAsync(static_cast<std::uint32_t>(size)).get();
            if (loaded != static_cast<std::uint32_t>(size)) {
                return {};
            }
            auto bytes =
                std::make_shared<std::vector<std::uint8_t>>(static_cast<std::size_t>(size));
            reader.ReadBytes(
                winrt::array_view<std::uint8_t>(bytes->data(), bytes->data() + bytes->size()));
            return bytes;
        } catch (...) {
            return {};
        }
    }

    void refresh() {
        try {
            std::lock_guard<std::mutex> lock(mutex);
            GlobalSystemMediaTransportControlsSession current = manager.GetCurrentSession();
            if (!same_session(current, session)) {
                if (session != nullptr) {
                    if (playback_hooked) {
                        session.PlaybackInfoChanged(playback_token);
                        playback_hooked = false;
                    }
                    if (properties_hooked) {
                        session.MediaPropertiesChanged(properties_token);
                        properties_hooked = false;
                    }
                }
                session = current;
                properties_key.clear();
                artwork.reset();
                if (session != nullptr) {
                    playback_token =
                        session.PlaybackInfoChanged([this](auto&&, auto&&) { refresh(); });
                    playback_hooked = true;
                    properties_token =
                        session.MediaPropertiesChanged([this](auto&&, auto&&) { refresh(); });
                    properties_hooked = true;
                }
            }
            if (session == nullptr) {
                shared->publish(false, false, {}, {}, {});
                return;
            }
            bool playing = false;
            try {
                const auto info = session.GetPlaybackInfo();
                playing = info.PlaybackStatus() ==
                          GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;
            } catch (...) {
            }
            std::wstring title;
            std::wstring artist;
            double position = 0.0;
            double duration = 0.0;
            try {
                const auto timeline = session.GetTimelineProperties();
                position = std::chrono::duration<double>(timeline.Position() - timeline.StartTime())
                               .count();
                duration = std::chrono::duration<double>(timeline.EndTime() - timeline.StartTime())
                               .count();
            } catch (...) {
            }
            std::shared_ptr<const std::vector<std::uint8_t>> track_artwork;
            try {
                const auto properties = session.TryGetMediaPropertiesAsync().get();
                if (properties != nullptr) {
                    title = std::wstring(properties.Title().c_str());
                    artist = std::wstring(properties.Artist().c_str());
                    const std::wstring key = title + L"\x1f" + artist;
                    if (key != properties_key) {
                        properties_key = key;
                        artwork.reset();
                    }
                    // A missing or late thumbnail is retried on the next media event instead of
                    // staying empty for the whole track.
                    if (artwork == nullptr) {
                        artwork = read_thumbnail(properties);
                    }
                    track_artwork = artwork;
                }
            } catch (...) {
            }
            if (title.empty()) {
                title = L"Now playing";
            }
            shared->publish(true, playing, title, artist, track_artwork, position, duration);
        } catch (...) {
            shared->publish(false, false, {}, {}, {});
        }
    }

    static bool same_session(const GlobalSystemMediaTransportControlsSession& a,
                             const GlobalSystemMediaTransportControlsSession& b) {
        if (a == nullptr || b == nullptr) {
            return a == nullptr && b == nullptr;
        }
        return a == b;
    }

    void run_command(int command) {
        std::lock_guard<std::mutex> lock(mutex);
        if (session == nullptr) {
            return;
        }
        try {
            if (command == 0) {
                session.TryTogglePlayPauseAsync().get();
            } else if (command == 1) {
                session.TrySkipNextAsync().get();
            } else if (command == 2) {
                session.TrySkipPreviousAsync().get();
            }
        } catch (...) {
        }
    }
};

} // namespace

MediaComponent::~MediaComponent() {
    stop();
}

void MediaComponent::start(ComponentServices services) {
    Component::start(std::move(services));
    shared_ = std::make_shared<Shared>();
    shared_->request_redraw = services_.request_redraw;
    stop_requested_ = false;
    worker_ = std::thread([this] { run_worker(); });
}

void MediaComponent::stop() {
    {
        std::lock_guard<std::mutex> lock(command_mutex_);
        if (!worker_.joinable()) {
            return;
        }
        stop_requested_ = true;
    }
    command_cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
    shared_.reset();
}

void MediaComponent::run_worker() {
    auto context = std::make_shared<WorkerContext>();
    context->shared = shared_;
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
    } catch (...) {
        return;
    }
    try {
        context->manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
        if (context->manager == nullptr) {
            return;
        }
        auto token = context->manager.CurrentSessionChanged(
            [context](auto&&, auto&&) { context->refresh(); });
        context->refresh();
        for (;;) {
            int command = -1;
            {
                std::unique_lock<std::mutex> lock(command_mutex_);
                command_cv_.wait(lock, [this] { return stop_requested_ || !commands_.empty(); });
                if (stop_requested_) {
                    break;
                }
                command = static_cast<int>(commands_.front());
                commands_.erase(commands_.begin());
            }
            context->run_command(command);
        }
        try {
            context->manager.CurrentSessionChanged(token);
        } catch (...) {
        }
        context->refresh();
        {
            std::lock_guard<std::mutex> lock(context->mutex);
            if (context->session != nullptr) {
                if (context->playback_hooked) {
                    context->session.PlaybackInfoChanged(context->playback_token);
                }
                if (context->properties_hooked) {
                    context->session.MediaPropertiesChanged(context->properties_token);
                }
                context->session = nullptr;
            }
            context->manager = nullptr;
        }
    } catch (...) {
        // No media session support on this system: component shows the empty state.
    }
}

void MediaComponent::queue_command(Command command) {
    {
        std::lock_guard<std::mutex> lock(command_mutex_);
        if (!worker_.joinable() || stop_requested_) {
            return;
        }
        commands_.push_back(command);
    }
    command_cv_.notify_one();
}

Snapshot MediaComponent::snapshot() const {
    auto option_on = [&](const char* key, bool fallback) {
        const auto it = services_.options.find(key);
        if (it == services_.options.end() || it->second.empty()) {
            return fallback;
        }
        return it->second != "off";
    };
    Snapshot s;
    s.symbol = L"\uE768"; // play
    bool has_session = false;
    bool playing = false;
    std::wstring title;
    std::wstring artist;
    double position = 0.0;
    double duration = 0.0;
    if (shared_ != nullptr) {
        std::lock_guard<std::mutex> lock(shared_->mutex);
        has_session = shared_->has_session;
        playing = shared_->playing;
        title = shared_->title;
        artist = shared_->artist;
        position = shared_->position;
        duration = shared_->duration;
    }
    if (!has_session) {
        s.value = L"Media";
        s.detail = L"Nothing playing";
        s.compact = L"Media";
        s.state = L"none";
        return s;
    }
    s.symbol = playing ? L"\uE769" : L"\uE768"; // pause / play
    s.state = playing ? L"playing" : L"paused";
    s.value = title;
    const bool show_artist = option_on("showArtist", true);
    const std::wstring fallback = playing ? L"Playing" : L"Paused";
    s.detail = (show_artist && !artist.empty()) ? artist : fallback;
    s.compact = title.size() > 18 ? title.substr(0, 18) : title;
    if (option_on("progressBar", true) && duration > 0.0) {
        s.progress = std::clamp(static_cast<float>(position / duration), 0.0f, 1.0f);
    }
    return s;
}

bool MediaComponent::show_artist() const {
    const auto it = services_.options.find("showArtist");
    return it == services_.options.end() || it->second.empty() || it->second != "off";
}

bool MediaComponent::transport_controls() const {
    const auto it = services_.options.find("transport");
    return it == services_.options.end() || it->second.empty() || it->second != "off";
}

MediaComponent::MediaState MediaComponent::media_state() const {
    MediaState state;
    if (shared_ == nullptr) {
        return state;
    }
    std::lock_guard<std::mutex> lock(shared_->mutex);
    state.has_session = shared_->has_session;
    state.playing = shared_->playing;
    state.title = shared_->title;
    state.artist = shared_->artist;
    state.artwork = shared_->artwork;
    return state;
}

bool MediaComponent::live_activity() const {
    if (shared_ == nullptr) {
        return false;
    }
    std::lock_guard<std::mutex> lock(shared_->mutex);
    // A live activity only while music actually plays; a paused session stays in its slot.
    return shared_->has_session && shared_->playing;
}

bool MediaComponent::activate() {
    queue_command(Command::Toggle);
    return false;
}

bool MediaComponent::secondary() {
    queue_command(Command::Next);
    return false;
}

bool MediaComponent::handle_key(wchar_t ch) {
    if (ch == L'n' || ch == L'N') {
        queue_command(Command::Next);
        return true;
    }
    if (ch == L'b' || ch == L'B') {
        queue_command(Command::Previous);
        return true;
    }
    return false;
}

void MediaComponent::render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) {
    const Snapshot s = snapshot();
    render_chip(renderer, rect, style, s, is_compact(rect));
}

} // namespace island::components
