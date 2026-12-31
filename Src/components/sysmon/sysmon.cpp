#include <winsock2.h>
#include <ws2ipdef.h>

#include "sysmon.hpp"

#include "island/components/render_chip.hpp"

#include <iphlpapi.h>
#include <netioapi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace island::components {
namespace {

uint64_t filetime_to_u64(const FILETIME& time) {
    ULARGE_INTEGER value{};
    value.LowPart = time.dwLowDateTime;
    value.HighPart = time.dwHighDateTime;
    return value.QuadPart;
}

double read_pdh_total(void* counter, bool max_value) {
    if (counter == nullptr) {
        return 0.0;
    }
    DWORD buffer_size = 0;
    DWORD item_count = 0;
    PDH_STATUS status = PdhGetFormattedCounterArrayW(
        static_cast<PDH_HCOUNTER>(counter), PDH_FMT_DOUBLE, &buffer_size, &item_count, nullptr);
    if (status != PDH_MORE_DATA || buffer_size == 0) {
        return 0.0;
    }
    std::vector<std::uint8_t> buffer(buffer_size);
    auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
    status = PdhGetFormattedCounterArrayW(static_cast<PDH_HCOUNTER>(counter), PDH_FMT_DOUBLE,
                                          &buffer_size, &item_count, items);
    if (status != ERROR_SUCCESS) {
        return 0.0;
    }
    double total = 0.0;
    double maximum = 0.0;
    for (DWORD i = 0; i < item_count; ++i) {
        if (items[i].FmtValue.CStatus != PDH_CSTATUS_VALID_DATA) {
            continue;
        }
        const double value = items[i].FmtValue.doubleValue;
        if (!std::isfinite(value)) {
            continue;
        }
        total += value;
        maximum = std::max(maximum, value);
    }
    const double result = max_value ? maximum : total;
    return std::clamp(result, 0.0, 100.0);
}

double read_pdh_single(void* counter) {
    if (counter == nullptr) {
        return 0.0;
    }
    PDH_FMT_COUNTERVALUE value{};
    if (PdhGetFormattedCounterValue(static_cast<PDH_HCOUNTER>(counter), PDH_FMT_DOUBLE, nullptr,
                                    &value) != ERROR_SUCCESS ||
        value.CStatus != PDH_CSTATUS_VALID_DATA) {
        return 0.0;
    }
    return std::isfinite(value.doubleValue) ? std::clamp(value.doubleValue, 0.0, 100.0) : 0.0;
}

void read_network(uint64_t& in_bytes, uint64_t& out_bytes) {
    in_bytes = 0;
    out_bytes = 0;
    PMIB_IF_TABLE2 table = nullptr;
    if (GetIfTable2(&table) != NO_ERROR || table == nullptr) {
        return;
    }
    for (ULONG i = 0; i < table->NumEntries; ++i) {
        const MIB_IF_ROW2& row = table->Table[i];
        if (row.Type == IF_TYPE_SOFTWARE_LOOPBACK || row.OperStatus != IfOperStatusUp) {
            continue;
        }
        in_bytes += row.InOctets;
        out_bytes += row.OutOctets;
    }
    FreeMibTable(table);
}

} // namespace

SysmonComponent::~SysmonComponent() {
    stop();
}

void SysmonComponent::start(ComponentServices services) {
    Component::start(std::move(services));
    PDH_HQUERY query = nullptr;
    if (PdhOpenQueryW(nullptr, 0, &query) == ERROR_SUCCESS) {
        PDH_HCOUNTER gpu = nullptr;
        PDH_HCOUNTER disk = nullptr;
        const bool gpu_ok = PdhAddEnglishCounterW(query, L"\\GPU Engine(*)\\Utilization Percentage",
                                                  0, &gpu) == ERROR_SUCCESS;
        const bool disk_ok = PdhAddEnglishCounterW(query, L"\\PhysicalDisk(_Total)\\% Disk Time", 0,
                                                   &disk) == ERROR_SUCCESS;
        PdhCollectQueryData(query);
        query_ = query;
        gpu_counter_ = gpu_ok ? gpu : nullptr;
        disk_counter_ = disk_ok ? disk : nullptr;
        gpu_ok_ = gpu_ok;
        disk_ok_ = disk_ok;
    }
    FILETIME idle{}, kernel{}, user{};
    GetSystemTimes(&idle, &kernel, &user);
    last_idle_ = filetime_to_u64(idle);
    last_kernel_ = filetime_to_u64(kernel);
    last_user_ = filetime_to_u64(user);
    read_network(last_in_, last_out_);
    last_tick_ = GetTickCount64();
    initialized_ = true;
}

void SysmonComponent::stop() {
    if (query_ != nullptr) {
        PdhCloseQuery(static_cast<PDH_HQUERY>(query_));
        query_ = nullptr;
        gpu_counter_ = nullptr;
        disk_counter_ = nullptr;
    }
    gpu_ok_ = false;
    disk_ok_ = false;
}

int SysmonComponent::next_tick_ms() const {
    return 1000;
}

void SysmonComponent::tick() {
    const Snapshot before = snapshot();
    sample();
    const Snapshot after = snapshot();
    if ((before.value != after.value || before.detail != after.detail ||
         before.compact != after.compact) &&
        services_.request_redraw) {
        services_.request_redraw();
    }
}

void SysmonComponent::sample() {
    if (!initialized_) {
        return;
    }
    FILETIME idle{}, kernel{}, user{};
    GetSystemTimes(&idle, &kernel, &user);
    const uint64_t idle_now = filetime_to_u64(idle);
    const uint64_t kernel_now = filetime_to_u64(kernel);
    const uint64_t user_now = filetime_to_u64(user);
    const uint64_t kernel_delta = kernel_now - last_kernel_;
    const uint64_t user_delta = user_now - last_user_;
    const uint64_t idle_delta = idle_now - last_idle_;
    const uint64_t total = kernel_delta + user_delta;
    if (total > 0) {
        const uint64_t busy = total > idle_delta ? total - idle_delta : 0;
        cpu_percent_ = static_cast<double>(busy) * 100.0 / static_cast<double>(total);
    }
    last_idle_ = idle_now;
    last_kernel_ = kernel_now;
    last_user_ = user_now;

    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory)) {
        ram_percent_ = static_cast<double>(memory.dwMemoryLoad);
    }

    const uint64_t now_tick = GetTickCount64();
    const double seconds = static_cast<double>(now_tick - last_tick_) / 1000.0;
    uint64_t in_bytes = 0;
    uint64_t out_bytes = 0;
    read_network(in_bytes, out_bytes);
    if (seconds > 0.0) {
        if (in_bytes >= last_in_) {
            net_down_kbps_ = static_cast<double>(in_bytes - last_in_) / seconds / 1024.0;
        }
        if (out_bytes >= last_out_) {
            net_up_kbps_ = static_cast<double>(out_bytes - last_out_) / seconds / 1024.0;
        }
    }
    last_in_ = in_bytes;
    last_out_ = out_bytes;
    last_tick_ = now_tick;

    if ((gpu_ok_ || disk_ok_) && query_ != nullptr) {
        if (PdhCollectQueryData(static_cast<PDH_HQUERY>(query_)) == ERROR_SUCCESS) {
            if (gpu_ok_) {
                gpu_percent_ = read_pdh_total(gpu_counter_, true);
            }
            if (disk_ok_) {
                disk_percent_ = read_pdh_single(disk_counter_);
            }
        }
    }
}

Snapshot SysmonComponent::snapshot() const {
    wchar_t value[128]{};
    wchar_t compact[64]{};
    wchar_t detail[160]{};
    wchar_t gpu_text[16]{};
    wchar_t gpu_short[16]{};
    wchar_t disk_text[24]{};
    if (gpu_ok_) {
        swprintf_s(gpu_text, L"GPU %.0f%%", gpu_percent_);
        swprintf_s(gpu_short, L"G %.0f%%", gpu_percent_);
    } else {
        wcscpy_s(gpu_text, L"GPU n/a");
        wcscpy_s(gpu_short, L"G n/a");
    }
    if (disk_ok_) {
        swprintf_s(disk_text, L"Disk %.0f%%", disk_percent_);
    } else {
        wcscpy_s(disk_text, L"Disk n/a");
    }
    // Settings > Components option "metrics": comma list of cpu, ram, gpu, disk, net.
    std::string metrics = "cpu,ram,gpu";
    if (const auto it = services_.options.find("metrics");
        it != services_.options.end() && !it->second.empty()) {
        metrics = it->second;
    }
    auto enabled = [&](const char* name) { return metrics.find(name) != std::string::npos; };
    const auto labels_it = services_.options.find("labels");
    const bool labels = labels_it == services_.options.end() || labels_it->second.empty() ||
                        labels_it->second != "off";
    std::wstring value_text;
    std::wstring compact_text;
    auto append = [&](const wchar_t* full, const std::wstring& short_text) {
        if (!value_text.empty()) {
            value_text += L"  ";
            compact_text += L"  ";
        }
        value_text += full;
        compact_text += short_text;
    };
    auto short_metric = [&](const wchar_t* label, const wchar_t* bare) {
        return labels ? std::wstring(label) : std::wstring(bare);
    };
    wchar_t part[32]{};
    if (enabled("cpu")) {
        swprintf_s(part, L"CPU %.0f%%", cpu_percent_);
        wchar_t label[32]{};
        wchar_t bare[32]{};
        swprintf_s(label, L"C %.0f%%", cpu_percent_);
        swprintf_s(bare, L"%.0f%%", cpu_percent_);
        append(part, short_metric(label, bare));
    }
    if (enabled("ram")) {
        swprintf_s(part, L"RAM %.0f%%", ram_percent_);
        wchar_t label[32]{};
        wchar_t bare[32]{};
        swprintf_s(label, L"R %.0f%%", ram_percent_);
        swprintf_s(bare, L"%.0f%%", ram_percent_);
        append(part, short_metric(label, bare));
    }
    if (enabled("gpu")) {
        if (gpu_ok_) {
            wchar_t label[32]{};
            wchar_t bare[32]{};
            swprintf_s(label, L"G %.0f%%", gpu_percent_);
            swprintf_s(bare, L"%.0f%%", gpu_percent_);
            append(gpu_text, short_metric(label, bare));
        } else {
            append(gpu_text, short_metric(L"G n/a", L"n/a"));
        }
    }
    if (enabled("disk")) {
        if (disk_ok_) {
            wchar_t label[32]{};
            wchar_t bare[32]{};
            swprintf_s(label, L"Disk %.0f%%", disk_percent_);
            swprintf_s(bare, L"%.0f%%", disk_percent_);
            append(disk_text, short_metric(label, bare));
        } else {
            append(disk_text, short_metric(L"Disk n/a", L"n/a"));
        }
    }
    if (enabled("net")) {
        wchar_t net_text[64]{};
        wchar_t net_label[64]{};
        wchar_t net_bare[64]{};
        swprintf_s(net_text, L"Net \u2193%.0f \u2191%.0f KB/s", net_down_kbps_, net_up_kbps_);
        swprintf_s(net_label, L"Net \u2193%.0f \u2191%.0f", net_down_kbps_, net_up_kbps_);
        swprintf_s(net_bare, L"\u2193%.0f \u2191%.0f", net_down_kbps_, net_up_kbps_);
        append(net_text, short_metric(net_label, net_bare));
    }
    if (value_text.empty()) {
        value_text = L"System monitor";
        compact_text = L"Sysmon";
    }
    swprintf_s(value, L"%s", value_text.c_str());
    swprintf_s(compact, L"%s", compact_text.c_str());
    if (net_down_kbps_ >= 1024.0 || net_up_kbps_ >= 1024.0) {
        swprintf_s(detail, L"Net \u2193 %.1f MB/s \u2191 %.1f MB/s  %s", net_down_kbps_ / 1024.0,
                   net_up_kbps_ / 1024.0, disk_text);
    } else {
        swprintf_s(detail, L"Net \u2193 %.0f KB/s \u2191 %.0f KB/s  %s", net_down_kbps_,
                   net_up_kbps_, disk_text);
    }
    Snapshot s;
    s.symbol = L"\uE7F8"; // speed high
    s.value = value;
    s.detail = detail;
    s.compact = compact;
    s.state = L"default";
    return s;
}

void SysmonComponent::render(ui::Renderer& renderer, const ui::RectF& rect,
                             const ViewStyle& style) {
    const Snapshot s = snapshot();
    render_chip(renderer, rect, style, s, is_compact(rect));
}

} // namespace island::components
