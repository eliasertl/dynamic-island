#pragma once

#include <filesystem>
#include <functional>
#include <memory>

namespace island::platform {

/// Event-driven directory watcher (ReadDirectoryChangesW). No polling.
/// The callback runs on a watcher thread.
class DirectoryWatcher {
public:
    using Callback = std::function<void(const std::filesystem::path&)>;

    DirectoryWatcher();
    ~DirectoryWatcher();
    DirectoryWatcher(const DirectoryWatcher&) = delete;
    DirectoryWatcher& operator=(const DirectoryWatcher&) = delete;

    /// Watch a directory tree. Returns false when the directory cannot be opened.
    bool start(const std::filesystem::path& directory, Callback callback);
    void stop();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace island::platform
