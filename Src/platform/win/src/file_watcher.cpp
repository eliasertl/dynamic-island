#include "island/platform/file_watcher.hpp"

#include <windows.h>

#include <atomic>
#include <string>
#include <thread>
#include <vector>

namespace island::platform {

struct DirectoryWatcher::Impl {
    HANDLE directory = INVALID_HANDLE_VALUE;
    HANDLE change_event = nullptr;
    HANDLE stop_event = nullptr;
    std::thread thread;
    std::atomic<bool> stop_requested{false};
    Callback callback;
};

DirectoryWatcher::DirectoryWatcher() : impl_(std::make_unique<Impl>()) {}

DirectoryWatcher::~DirectoryWatcher() {
    stop();
}

bool DirectoryWatcher::start(const std::filesystem::path& directory, Callback callback) {
    stop();
    if (directory.empty()) {
        return false;
    }
    HANDLE handle =
        CreateFileW(directory.c_str(), FILE_LIST_DIRECTORY,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                    FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return false;
    }
    HANDLE change = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE stop_signal = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (change == nullptr || stop_signal == nullptr) {
        if (change != nullptr) {
            CloseHandle(change);
        }
        if (stop_signal != nullptr) {
            CloseHandle(stop_signal);
        }
        CloseHandle(handle);
        return false;
    }

    impl_->directory = handle;
    impl_->change_event = change;
    impl_->stop_event = stop_signal;
    impl_->stop_requested = false;
    impl_->callback = std::move(callback);

    impl_->thread = std::thread([impl = impl_.get()] {
        std::vector<BYTE> buffer(16 * 1024);
        while (!impl->stop_requested) {
            OVERLAPPED overlapped{};
            overlapped.hEvent = impl->change_event;
            ResetEvent(impl->change_event);
            DWORD bytes = 0;
            if (!ReadDirectoryChangesW(
                    impl->directory, buffer.data(), static_cast<DWORD>(buffer.size()), TRUE,
                    FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE |
                        FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_CREATION,
                    &bytes, &overlapped, nullptr)) {
                break;
            }
            HANDLE waits[2] = {impl->change_event, impl->stop_event};
            const DWORD wait = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
            if (wait != WAIT_OBJECT_0) {
                CancelIoEx(impl->directory, &overlapped);
                DWORD ignored = 0;
                GetOverlappedResult(impl->directory, &overlapped, &ignored, TRUE);
                break;
            }
            DWORD transferred = 0;
            if (!GetOverlappedResult(impl->directory, &overlapped, &transferred, FALSE)) {
                if (impl->stop_requested) {
                    break;
                }
                continue;
            }
            if (transferred == 0 || impl->stop_requested) {
                continue;
            }
            std::filesystem::path reported;
            const BYTE* pointer = buffer.data();
            for (;;) {
                const auto* info = reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(pointer);
                reported = std::wstring(info->FileName, info->FileNameLength / sizeof(wchar_t));
                if (info->NextEntryOffset == 0) {
                    break;
                }
                pointer += info->NextEntryOffset;
            }
            if (impl->callback && !impl->stop_requested) {
                impl->callback(reported);
            }
        }
    });
    return true;
}

void DirectoryWatcher::stop() {
    if (!impl_) {
        return;
    }
    impl_->stop_requested = true;
    if (impl_->stop_event != nullptr) {
        SetEvent(impl_->stop_event);
    }
    if (impl_->thread.joinable()) {
        impl_->thread.join();
    }
    if (impl_->directory != INVALID_HANDLE_VALUE) {
        CloseHandle(impl_->directory);
        impl_->directory = INVALID_HANDLE_VALUE;
    }
    if (impl_->change_event != nullptr) {
        CloseHandle(impl_->change_event);
        impl_->change_event = nullptr;
    }
    if (impl_->stop_event != nullptr) {
        CloseHandle(impl_->stop_event);
        impl_->stop_event = nullptr;
    }
    impl_->callback = nullptr;
}

} // namespace island::platform
