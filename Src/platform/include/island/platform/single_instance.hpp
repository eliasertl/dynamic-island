#pragma once

#include <string>

namespace island::platform {

/// Per-user-session single instance guard (named mutex).
class SingleInstance {
public:
    SingleInstance() = default;
    ~SingleInstance();
    SingleInstance(const SingleInstance&) = delete;
    SingleInstance& operator=(const SingleInstance&) = delete;

    /// Returns true when this process is the first instance. False if another instance owns the
    /// mutex.
    bool acquire(const std::wstring& mutex_name);

    /// Bring an existing window of the given class to the front. Waits up to timeout_ms for it.
    static bool focus_existing(const std::wstring& window_class, int timeout_ms);

private:
    void* mutex_ = nullptr;
};

} // namespace island::platform
