#pragma once

#include <string>
#include <vector>

namespace island::platform {

/// One active playback endpoint of the default audio adapter set.
struct AudioOutput {
    std::wstring id;   // WASAPI endpoint id
    std::wstring name; // friendly name (for example "Speakers (Realtek Audio)")
    bool is_default = false;
};

/// Enumerate active playback endpoints and mark the current default (eConsole role).
/// COM must be initialized on the calling thread. Blocking; call off the UI thread.
bool list_audio_outputs(std::vector<AudioOutput>& out);

/// Set a playback endpoint as the Windows default device for every role (console, multimedia
/// and communications). Uses the undocumented IPolicyConfig COM interface; returns false and
/// fills error when Windows refuses. Blocking; call off the UI thread.
bool set_default_audio_output(const std::wstring& id, std::wstring& error);

} // namespace island::platform
