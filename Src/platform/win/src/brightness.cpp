#include "island/platform/brightness.hpp"

#include <highlevelmonitorconfigurationapi.h>
#include <physicalmonitorenumerationapi.h>
#include <windows.h>

#include <algorithm>

namespace island::platform {
namespace {

bool find_physical_monitor(PHYSICAL_MONITOR& monitor) {
    const HMONITOR primary = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    DWORD count = 0;
    if (!GetNumberOfPhysicalMonitorsFromHMONITOR(primary, &count) || count == 0) {
        return false;
    }
    for (DWORD i = 0; i < count; ++i) {
        PHYSICAL_MONITOR candidate{};
        DWORD one = 1;
        if (!GetPhysicalMonitorsFromHMONITOR(primary, one, &candidate)) {
            continue;
        }
        DWORD minimum = 0;
        DWORD current = 0;
        DWORD maximum = 0;
        if (GetMonitorBrightness(candidate.hPhysicalMonitor, &minimum, &current, &maximum)) {
            monitor = candidate;
            return true;
        }
        DestroyPhysicalMonitor(candidate.hPhysicalMonitor);
    }
    return false;
}

} // namespace

bool get_brightness(int& percent) {
    PHYSICAL_MONITOR monitor{};
    if (!find_physical_monitor(monitor)) {
        return false;
    }
    DWORD minimum = 0;
    DWORD current = 0;
    DWORD maximum = 0;
    const bool ok =
        GetMonitorBrightness(monitor.hPhysicalMonitor, &minimum, &current, &maximum) != FALSE;
    DestroyPhysicalMonitor(monitor.hPhysicalMonitor);
    if (!ok) {
        return false;
    }
    percent = static_cast<int>(current);
    return true;
}

bool set_brightness(int percent) {
    PHYSICAL_MONITOR monitor{};
    if (!find_physical_monitor(monitor)) {
        return false;
    }
    DWORD minimum = 0;
    DWORD current = 0;
    DWORD maximum = 0;
    bool ok = false;
    if (GetMonitorBrightness(monitor.hPhysicalMonitor, &minimum, &current, &maximum)) {
        const DWORD value = static_cast<DWORD>(
            std::clamp<long>(percent, static_cast<long>(minimum), static_cast<long>(maximum)));
        ok = SetMonitorBrightness(monitor.hPhysicalMonitor, value) != FALSE;
    }
    DestroyPhysicalMonitor(monitor.hPhysicalMonitor);
    return ok;
}

} // namespace island::platform
