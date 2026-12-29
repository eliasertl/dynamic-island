#include "launcher.hpp"

#include "island/components/render_chip.hpp"

#include <shellapi.h>
#include <shlobj.h>
#include <windows.h>

#include <algorithm>
#include <string>

namespace island::components {
namespace {

void collect_shortcuts(const std::filesystem::path& dir, int depth, std::vector<Action>& out) {
    if (depth > 3 || out.size() >= 200) {
        return;
    }
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (out.size() >= 200) {
            return;
        }
        const std::filesystem::path& path = entry.path();
        if (entry.is_directory(ec)) {
            collect_shortcuts(path, depth + 1, out);
        } else if (entry.is_regular_file(ec)) {
            std::wstring extension = path.extension().wstring();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                           [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
            if (extension != L".lnk") {
                continue;
            }
            Action action;
            action.title = path.stem().wstring();
            action.subtitle = L"App";
            const std::wstring target = path.wstring();
            action.run = [target] {
                ShellExecuteW(nullptr, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            };
            out.push_back(std::move(action));
        }
    }
}

std::filesystem::path known_programs(REFKNOWNFOLDERID id) {
    PWSTR raw = nullptr;
    if (FAILED(SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &raw)) || raw == nullptr) {
        return {};
    }
    std::filesystem::path result(raw);
    CoTaskMemFree(raw);
    return result;
}

} // namespace

void LauncherComponent::start(ComponentServices services) {
    Component::start(std::move(services));
    scan();
}

void LauncherComponent::stop() {
    apps_.clear();
    app_count_ = 0;
}

void LauncherComponent::scan() {
    apps_.clear();
    const std::filesystem::path user = known_programs(FOLDERID_Programs);
    const std::filesystem::path common = known_programs(FOLDERID_CommonPrograms);
    if (!user.empty()) {
        collect_shortcuts(user, 0, apps_);
    }
    if (!common.empty()) {
        collect_shortcuts(common, 0, apps_);
    }
    std::sort(apps_.begin(), apps_.end(),
              [](const Action& a, const Action& b) { return a.title < b.title; });
    // Remove duplicate names from the user and common Start Menu.
    apps_.erase(std::unique(apps_.begin(), apps_.end(),
                            [](const Action& a, const Action& b) { return a.title == b.title; }),
                apps_.end());
    app_count_ = static_cast<int>(apps_.size());
}

Snapshot LauncherComponent::snapshot() const {
    Snapshot s;
    s.symbol = L"\uE721"; // search
    s.value = L"Launcher";
    s.detail = std::to_wstring(app_count_) + L" apps";
    s.compact = L"Apps";
    return s;
}

std::vector<Action> LauncherComponent::actions() const {
    return apps_;
}

void LauncherComponent::render(ui::Renderer& renderer, const ui::RectF& rect,
                               const ViewStyle& style) {
    render_chip(renderer, rect, style, snapshot(), is_compact(rect));
}

} // namespace island::components
