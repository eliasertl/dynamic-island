#pragma once

#include <filesystem>

namespace island::core {

/// Start the rolling file log in the given directory. Safe to call once.
void init_logging(const std::filesystem::path& log_dir);

/// Flush and stop logging.
void shutdown_logging();

} // namespace island::core
