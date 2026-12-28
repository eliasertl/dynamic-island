#include "island/platform/perf.hpp"

#include <pdh.h>
#include <pdhmsg.h>
#include <psapi.h>
#include <windows.h>

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace island::platform {

struct ResourceSampler::Impl {
    PDH_HQUERY query = nullptr;
    PDH_HCOUNTER gpu_counter = nullptr;
    bool pdh_ok = false;
    ULONGLONG last_cpu_time = 0;
    LARGE_INTEGER last_qpc{};
    ULONG processor_count = 1;
    ULONG own_pid = 0;

    static ULONGLONG process_time_100ns() {
        FILETIME creation{}, exit_time{}, kernel{}, user{};
        if (!GetProcessTimes(GetCurrentProcess(), &creation, &exit_time, &kernel, &user)) {
            return 0;
        }
        ULARGE_INTEGER k{};
        k.LowPart = kernel.dwLowDateTime;
        k.HighPart = kernel.dwHighDateTime;
        ULARGE_INTEGER u{};
        u.LowPart = user.dwLowDateTime;
        u.HighPart = user.dwHighDateTime;
        return k.QuadPart + u.QuadPart;
    }
};

ResourceSampler::ResourceSampler() : impl_(std::make_unique<Impl>()) {}

ResourceSampler::~ResourceSampler() {
    stop();
}

bool ResourceSampler::start() {
    if (running_) {
        return true;
    }
    impl_->processor_count = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    if (impl_->processor_count == 0) {
        impl_->processor_count = 1;
    }
    impl_->own_pid = GetCurrentProcessId();
    impl_->last_cpu_time = Impl::process_time_100ns();
    QueryPerformanceCounter(&impl_->last_qpc);

    impl_->pdh_ok = false;
    if (PdhOpenQueryW(nullptr, 0, &impl_->query) == ERROR_SUCCESS) {
        if (PdhAddEnglishCounterW(impl_->query, L"\\GPU Engine(*)\\Utilization Percentage", 0,
                                  &impl_->gpu_counter) == ERROR_SUCCESS) {
            PdhCollectQueryData(impl_->query);
            impl_->pdh_ok = true;
        }
    }
    running_ = true;
    return true;
}

void ResourceSampler::stop() {
    if (!running_) {
        return;
    }
    if (impl_->query != nullptr) {
        PdhCloseQuery(impl_->query);
        impl_->query = nullptr;
        impl_->gpu_counter = nullptr;
    }
    impl_->pdh_ok = false;
    running_ = false;
}

ResourceSample ResourceSampler::sample() {
    ResourceSample sample;
    if (!running_) {
        return sample;
    }

    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    LARGE_INTEGER frequency{};
    QueryPerformanceFrequency(&frequency);
    const ULONGLONG cpu_time = Impl::process_time_100ns();
    const double wall_seconds = static_cast<double>(now.QuadPart - impl_->last_qpc.QuadPart) /
                                static_cast<double>(frequency.QuadPart);
    const double cpu_seconds = static_cast<double>(cpu_time - impl_->last_cpu_time) / 1.0e7;
    if (wall_seconds > 0.0) {
        sample.cpu_percent =
            cpu_seconds / (wall_seconds * static_cast<double>(impl_->processor_count)) * 100.0;
    }
    impl_->last_qpc = now;
    impl_->last_cpu_time = cpu_time;

    PROCESS_MEMORY_COUNTERS_EX memory{};
    if (K32GetProcessMemoryInfo(GetCurrentProcess(),
                                reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),
                                sizeof(memory))) {
        sample.ram_mb = static_cast<double>(memory.WorkingSetSize) / (1024.0 * 1024.0);
    }

    if (impl_->pdh_ok && impl_->query != nullptr) {
        if (PdhCollectQueryData(impl_->query) == ERROR_SUCCESS) {
            DWORD buffer_size = 0;
            DWORD item_count = 0;
            PDH_STATUS status = PdhGetFormattedCounterArrayW(impl_->gpu_counter, PDH_FMT_DOUBLE,
                                                             &buffer_size, &item_count, nullptr);
            if (status == PDH_MORE_DATA && buffer_size > 0) {
                std::vector<std::uint8_t> buffer(buffer_size);
                auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
                status = PdhGetFormattedCounterArrayW(impl_->gpu_counter, PDH_FMT_DOUBLE,
                                                      &buffer_size, &item_count, items);
                if (status == ERROR_SUCCESS) {
                    const std::wstring prefix = L"pid_" + std::to_wstring(impl_->own_pid) + L"_";
                    double total = 0.0;
                    for (DWORD i = 0; i < item_count; ++i) {
                        if (items[i].szName == nullptr) {
                            continue;
                        }
                        if (std::wstring(items[i].szName).rfind(prefix, 0) == 0 &&
                            items[i].FmtValue.CStatus == PDH_CSTATUS_VALID_DATA) {
                            total += items[i].FmtValue.doubleValue;
                        }
                    }
                    if (!std::isfinite(total) || total < 0.0) {
                        total = 0.0;
                    }
                    sample.gpu_percent = total > 100.0 ? 100.0 : total;
                }
            }
        }
    }
    return sample;
}

} // namespace island::platform
