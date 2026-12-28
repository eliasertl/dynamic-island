#include "island/platform/single_instance.hpp"

#include <windows.h>

namespace island::platform {

SingleInstance::~SingleInstance() {
    if (mutex_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(mutex_));
        mutex_ = nullptr;
    }
}

bool SingleInstance::acquire(const std::wstring& mutex_name) {
    HANDLE handle = CreateMutexW(nullptr, TRUE, mutex_name.c_str());
    if (handle == nullptr) {
        return false;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(handle);
        return false;
    }
    mutex_ = handle;
    return true;
}

bool SingleInstance::focus_existing(const std::wstring& window_class, int timeout_ms) {
    const ULONGLONG deadline =
        GetTickCount64() + static_cast<ULONGLONG>(timeout_ms < 0 ? 0 : timeout_ms);
    for (;;) {
        HWND window = FindWindowW(window_class.c_str(), nullptr);
        if (window != nullptr) {
            if (IsIconic(window)) {
                ShowWindow(window, SW_RESTORE);
            } else {
                ShowWindow(window, SW_SHOW);
            }
            SetForegroundWindow(window);
            return true;
        }
        if (GetTickCount64() >= deadline) {
            return false;
        }
        Sleep(50);
    }
}

} // namespace island::platform
