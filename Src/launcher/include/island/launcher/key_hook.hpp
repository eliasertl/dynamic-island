#pragma once

#include "island/launcher/trigger.hpp"

#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace island::launcher {

/// Low-level keyboard hook that watches for a tap of the trigger and calls on_open.
/// It never swallows Win+key combinations. Only the key-up of a pure Win tap is suppressed
/// so the Start menu does not open on top of the launcher.
class KeyTriggerHook {
public:
    using OpenCallback = std::function<void()>;

    KeyTriggerHook() = default;
    ~KeyTriggerHook();
    KeyTriggerHook(const KeyTriggerHook&) = delete;
    KeyTriggerHook& operator=(const KeyTriggerHook&) = delete;

    bool start(const TriggerCombo& combo, OpenCallback on_open, std::string& error);
    void stop();
    void set_combo(const TriggerCombo& combo);
    bool running() const {
        return thread_id_ != nullptr;
    }

private:
    static void run(KeyTriggerHook* self);
    static void* hook_proc(int code, unsigned long long wparam, long long lparam);
    TapDecision handle_key(unsigned int message, unsigned int vk, unsigned long long time_ms);

    std::thread thread_;
    std::mutex mutex_;
    TapDetector detector_;
    OpenCallback on_open_;
    void* ready_event_ = nullptr;
    void* thread_id_ = nullptr;
    void* hook_ = nullptr;
    bool hook_ok_ = false;
    std::string error_;
};

} // namespace island::launcher
