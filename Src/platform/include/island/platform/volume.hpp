#pragma once

namespace island::platform {

struct VolumeState {
    float level = 0.0f; // 0..1
    bool muted = false;
};

/// Default playback endpoint volume and mute. COM must be initialized on the calling thread.
bool get_volume(VolumeState& state);
bool set_volume(float level); // 0..1
bool toggle_mute();
bool set_mute(bool muted);

} // namespace island::platform
