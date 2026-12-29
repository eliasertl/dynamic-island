#pragma once

#include <filesystem>

namespace island::core {

/// Well-known paths used by the app.
struct Paths {
    std::filesystem::path data_dir; // %APPDATA%\dynamic-island
    std::filesystem::path log_dir;  // %LOCALAPPDATA%\dynamic-island\logs
    std::filesystem::path themes_dir;
    std::filesystem::path layouts_dir; // data_dir\layouts
    std::filesystem::path notes_dir;   // data_dir\notes
    std::filesystem::path cache_dir;   // %LOCALAPPDATA%\dynamic-island\cache
    std::filesystem::path settings_file;
    std::filesystem::path assets_dir; // <exe dir>\Assets

    /// Resolve the default paths for the current user and executable.
    /// ISLAND_DATA_DIR and ISLAND_LOG_DIR override the base folders (used for local runs and
    /// tests).
    static Paths resolve();
};

/// Convert a path to UTF-8 text for logs and JSON.
std::string to_utf8(const std::filesystem::path& path);

/// Ensure a directory exists. Returns false and fills error on failure.
bool ensure_directory(const std::filesystem::path& dir, std::string& error);

} // namespace island::core
