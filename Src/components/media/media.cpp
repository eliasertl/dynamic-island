#include "media.hpp"

#include "island/components/render_chip.hpp"

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Control.h>

#include <algorithm>

namespace island::components {
namespace {

using winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession;
using winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionManager;
using winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackStatus;

} // namespace

struct MediaComponent::Shared {
    std::mutex mutex;
    bool has_session = false;
    bool playing = false;
    std::wstring title;
    std::wstring artist;
    std::function<void()> request_redraw;

    void publish(bool has, bool is_playing, std::wstring new_title, std::wstring new_artist) {
        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(mutex);
            changed = has_session != has || playing != is_playing || title != new_title ||
                      artist != new_artist;
            has_session = has;
            playing = is_playing;
            title = std::move(new_title);
            artist = std::move(new_artist);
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
                shared->publish(false, false, {}, {});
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
            try {
                const auto properties = session.TryGetMediaPropertiesAsync().get();
                if (properties != nullptr) {
                    title = std::wstring(properties.Title().c_str());
                    artist = std::wstring(properties.Artist().c_str());
                }
            } catch (...) {
            }
            if (title.empty()) {
                title = L"Now playing";
            }
            shared->publish(true, playing, title, artist);
        } catch (...) {
            shared->publish(false, false, {}, {});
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
    Snapshot s;
    s.symbol = L"\uE768"; // play
    bool has_session = false;
    bool playing = false;
    std::wstring title;
    std::wstring artist;
    if (shared_ != nullptr) {
        std::lock_guard<std::mutex> lock(shared_->mutex);
        has_session = shared_->has_session;
        playing = shared_->playing;
        title = shared_->title;
        artist = shared_->artist;
    }
    if (!has_session) {
        s.value = L"Media";
        s.detail = L"Nothing playing";
        s.compact = L"Media";
        return s;
    }
    s.symbol = playing ? L"\uE769" : L"\uE768"; // pause / play
    s.value = title;
    s.detail = artist.empty() ? L"Playing" : artist;
    s.compact = title.size() > 18 ? title.substr(0, 18) : title;
    return s;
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
