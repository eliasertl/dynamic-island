#pragma once

namespace island::platform {

/// True when Windows apps use the dark theme.
bool is_dark_app_theme();

/// True when Windows "show animations" is on.
bool animations_enabled();

/// True when Windows high contrast is on.
bool high_contrast_enabled();

} // namespace island::platform
