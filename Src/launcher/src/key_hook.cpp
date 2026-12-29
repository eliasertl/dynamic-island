#include "island/launcher/key_hook.hpp"

#include <windows.h>

namespace island::launcher {
namespace {

thread_local KeyTriggerHook* t_hook = nullptr;

} // namespace

KeyTriggerHook::~KeyTriggerHook() {
    stop();
}

bool KeyTriggerHook::start(const TriggerCombo& combo, OpenCallback on_open, std::string& error) {
    if (thread_.joinable()) {
        stop();
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        detector_.set_combo(combo);
        on_open_ = std::move(on_open);
        hook_ok_ = false;
        error_.clear();
    }
    ready_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (ready_event_ == nullptr) {
        error = "could not create the launcher hook event";
        return false;
    }
    thread_ = std::thread(&KeyTriggerHook::run, this);
    const DWORD wait = WaitForSingleObject(static_cast<HANDLE>(ready_event_), 5000);
    bool ok = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ok = wait == WAIT_OBJECT_0 && hook_ok_;
        error = error_;
    }
    if (!ok) {
        stop();
        if (error.empty()) {
            error = "launcher key hook did not start";
        }
        return false;
    }
    return true;
}

void KeyTriggerHook::stop() {
    if (thread_.joinable()) {
        if (thread_id_ != nullptr) {
            PostThreadMessageW(static_cast<DWORD>(reinterpret_cast<UINT_PTR>(thread_id_)), WM_QUIT,
                               0, 0);
        }
        thread_.join();
    }
    if (ready_event_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(ready_event_));
        ready_event_ = nullptr;
    }
    hook_ = nullptr;
    thread_id_ = nullptr;
    hook_ok_ = false;
}

void KeyTriggerHook::set_combo(const TriggerCombo& combo) {
    std::lock_guard<std::mutex> lock(mutex_);
    detector_.set_combo(combo);
}

void KeyTriggerHook::run(KeyTriggerHook* self) {
    t_hook = self;
    self->thread_id_ = reinterpret_cast<void*>(static_cast<UINT_PTR>(GetCurrentThreadId()));
    MSG msg{};
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
    const HHOOK hook =
        SetWindowsHookExW(WH_KEYBOARD_LL, reinterpret_cast<HOOKPROC>(&KeyTriggerHook::hook_proc),
                          GetModuleHandleW(nullptr), 0);
    {
        std::lock_guard<std::mutex> lock(self->mutex_);
        self->hook_ = hook;
        self->hook_ok_ = hook != nullptr;
        if (hook == nullptr) {
            self->error_ = "SetWindowsHookExW(WH_KEYBOARD_LL) failed";
        }
    }
    if (self->ready_event_ != nullptr) {
        SetEvent(static_cast<HANDLE>(self->ready_event_));
    }
    if (hook == nullptr) {
        t_hook = nullptr;
        return;
    }
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    UnhookWindowsHookEx(hook);
    t_hook = nullptr;
}

TapDecision KeyTriggerHook::handle_key(unsigned int message, unsigned int vk,
                                       unsigned long long time_ms) {
    TapDecision decision;
    OpenCallback callback;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (message == WM_KEYDOWN || message == WM_SYSKEYDOWN) {
            detector_.on_key_down(vk, time_ms);
        } else if (message == WM_KEYUP || message == WM_SYSKEYUP) {
            decision = detector_.on_key_up(vk, time_ms);
            if (decision.open) {
                callback = on_open_;
            }
        }
    }
    if (callback) {
        callback();
    }
    return decision;
}

void* KeyTriggerHook::hook_proc(int code, unsigned long long wparam, long long lparam) {
    bool suppress = false;
    if (code == HC_ACTION && t_hook != nullptr && lparam != 0) {
        const auto* key = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lparam);
        if ((key->flags & LLKHF_INJECTED) == 0) {
            const TapDecision decision = t_hook->handle_key(static_cast<unsigned int>(wparam),
                                                            key->vkCode, GetTickCount64());
            suppress = decision.suppress;
        }
    }
    if (suppress) {
        return reinterpret_cast<void*>(static_cast<INT_PTR>(1));
    }
    return reinterpret_cast<void*>(
        CallNextHookEx(nullptr, code, static_cast<WPARAM>(wparam), static_cast<LPARAM>(lparam)));
}

} // namespace island::launcher
