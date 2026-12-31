#pragma once

#include "island/components/component.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace island::components {

/// Media control through Windows media sessions (SMTC). Event-driven, no polling.
class MediaComponent final : public Component {
public:
    struct Shared;
    ~MediaComponent() override;
    std::string_view id() const override {
        return "media";
    }
    void start(ComponentServices services) override;
    void stop() override;
    Snapshot snapshot() const override;
    /// Coherent media state for the Control Panel media tile (title, artist, playing, artwork).
    struct MediaState {
        bool has_session = false;
        bool playing = false;
        std::wstring title;
        std::wstring artist;
        std::shared_ptr<const std::vector<std::uint8_t>> artwork;
    };
    MediaState media_state() const;
    /// Component options used by the Control Panel media tile.
    bool show_artist() const;
    bool transport_controls() const;
    bool live_activity() const override;
    bool activate() override;
    bool secondary() override;
    bool handle_key(wchar_t ch) override;
    void render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) override;

private:
    enum class Command {
        Toggle,
        Next,
        Previous,
    };
    void queue_command(Command command);
    void run_worker();

    std::shared_ptr<Shared> shared_;
    std::mutex command_mutex_;
    std::condition_variable command_cv_;
    std::vector<Command> commands_;
    bool stop_requested_ = false;
    std::thread worker_;
};

} // namespace island::components
