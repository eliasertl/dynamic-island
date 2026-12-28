#include "island/core/log.hpp"

#include "island/core/paths.hpp"

#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/spdlog.h>

#include <memory>

namespace island::core {

void init_logging(const std::filesystem::path& log_dir) {
    std::string error;
    ensure_directory(log_dir, error);
    const std::filesystem::path file = log_dir / "dynamic-island.log";
    try {
        auto sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(to_utf8(file),
                                                                           5 * 1024 * 1024, 3);
        auto logger = std::make_shared<spdlog::logger>("island", std::move(sink));
        logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
#ifdef _DEBUG
        logger->set_level(spdlog::level::debug);
#else
        logger->set_level(spdlog::level::info);
#endif
        logger->flush_on(spdlog::level::warn);
        spdlog::set_default_logger(std::move(logger));
    } catch (const std::exception&) {
        // Logging is best effort. The app still runs without a log file.
    }
}

void shutdown_logging() {
    if (auto logger = spdlog::default_logger()) {
        logger->flush();
    }
    spdlog::shutdown();
}

} // namespace island::core
