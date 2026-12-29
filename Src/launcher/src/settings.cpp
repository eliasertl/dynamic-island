#include "island/launcher/providers.hpp"

#include <string>
#include <utility>

namespace island::launcher {
namespace {

struct SettingPage {
    const wchar_t* title;
    const wchar_t* uri;
};

constexpr SettingPage kSettingPages[] = {
    {L"Display", L"ms-settings:display"},
    {L"Sound", L"ms-settings:sound"},
    {L"Notifications", L"ms-settings:notifications"},
    {L"Focus assist", L"ms-settings:quietmomentshome"},
    {L"Bluetooth and devices", L"ms-settings:bluetooth"},
    {L"Wi-Fi", L"ms-settings:network-wifi"},
    {L"Network and internet", L"ms-settings:network"},
    {L"Apps and features", L"ms-settings:appsfeatures"},
    {L"Default apps", L"ms-settings:defaultapps"},
    {L"Startup apps", L"ms-settings:startupapps"},
    {L"Personalization", L"ms-settings:personalization"},
    {L"Colors", L"ms-settings:colors"},
    {L"Taskbar", L"ms-settings:taskbar"},
    {L"Power and battery", L"ms-settings:powersleep"},
    {L"Storage", L"ms-settings:storagesense"},
    {L"Date and time", L"ms-settings:dateandtime"},
    {L"Language and region", L"ms-settings:regionlanguage"},
    {L"Accessibility", L"ms-settings:easeofaccess"},
    {L"Privacy", L"ms-settings:privacy"},
    {L"Windows Update", L"ms-settings:windowsupdate"},
    {L"Multitasking", L"ms-settings:multitasking"},
    {L"Virus and threat protection", L"ms-settings:windowsdefender"},
    {L"Mouse", L"ms-settings:mousetouchpad"},
    {L"Typing", L"ms-settings:typing"},
    {L"About your PC", L"ms-settings:about"},
};

} // namespace

SettingsProvider::SettingsProvider() {
    for (const SettingPage& page : kSettingPages) {
        LauncherEntry entry;
        entry.id = L"setting:" + std::wstring(page.uri);
        entry.title = page.title;
        entry.subtitle = L"Settings";
        entry.symbol = result_type_symbol(ResultType::Setting);
        entry.type = ResultType::Setting;
        const std::wstring uri = page.uri;
        entry.run = [uri](std::wstring& error) {
            if (!open_shell_target(uri)) {
                error = L"Could not open Windows settings page '" + uri + L"'";
                return false;
            }
            return true;
        };
        QuickAction open;
        open.title = L"Open";
        open.subtitle = L"Windows Settings";
        open.symbol = result_type_symbol(ResultType::Setting);
        open.run = entry.run;
        entry.quick_actions.push_back(std::move(open));
        cap_entry(entry);
        entries_.push_back(std::move(entry));
    }
}

} // namespace island::launcher
