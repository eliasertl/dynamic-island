#pragma once

namespace island::platform {

/// Built-in display brightness in percent (0..100) via the monitor configuration API.
/// Returns false when the monitor does not support brightness control.
bool get_brightness(int& percent);
bool set_brightness(int percent);

} // namespace island::platform
