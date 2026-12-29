#pragma once

#include "island/launcher/trigger.hpp"

#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace island::launcher {

/// Low-level keyboard hook that watches for a tap of the trigger and calls on_open.
/// For the Win-alone trigger the Win key-down and the key-up of a tap are swallowed so no Start
/// menu opens and the Win modifier never stays stuck; Win+key combinations are replayed with
/// SendInput so they still reach Windows. Injected key events are ignored.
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
