#pragma once

#include <string>

namespace island::platform {

/// Full path of the running executable.
std::wstring current_executable_path();

/// Register or remove the per-user autostart entry (HKCU Run key).
bool set_autostart(bool enabled, std::string& error);

/// True when the per-user autostart entry exists.
bool is_autostart_enabled();

} // namespace island::platform
