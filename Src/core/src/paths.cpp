#include "island/core/paths.hpp"

#include <shlobj.h>
#include <windows.h>

#include <cstdlib>
#include <string>

namespace island::core {
namespace {

std::filesystem::path known_folder(REFKNOWNFOLDERID id) {
    PWSTR raw = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &raw);
    if (FAILED(hr) || raw == nullptr) {
        return {};
    }
    std::filesystem::path result(raw);
    CoTaskMemFree(raw);
    return result;
}

std::filesystem::path executable_dir() {
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length =
            GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) {
            return {};
        }
        if (length < buffer.size()) {
            buffer.resize(length);
            break;
        }
        buffer.resize(buffer.size() * 2);
    }
    return std::filesystem::path(buffer).parent_path();
}

std::filesystem::path env_path(const char* name) {
    char* value = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&value, &length, name) != 0 || value == nullptr) {
        return {};
    }
    std::filesystem::path result(value);
    std::free(value);
    return result;
}

} // namespace

Paths Paths::resolve() {
    Paths paths;
    const std::filesystem::path roaming = known_folder(FOLDERID_RoamingAppData);
    const std::filesystem::path local = known_folder(FOLDERID_LocalAppData);

    const std::filesystem::path data_override = env_path("ISLAND_DATA_DIR");
    const std::filesystem::path log_override = env_path("ISLAND_LOG_DIR");

    paths.data_dir = data_override.empty() ? roaming / "dynamic-island" : data_override;
    paths.log_dir = log_override.empty() ? local / "dynamic-island" / "logs" : log_override;
    paths.themes_dir = paths.data_dir / "themes";
    paths.layouts_dir = paths.data_dir / "layouts";
    paths.notes_dir = paths.data_dir / "notes";
    paths.cache_dir = log_override.empty() ? local / "dynamic-island" / "cache"
                                           : log_override.parent_path() / "cache";
    paths.settings_file = paths.data_dir / "settings.json";
    paths.assets_dir = executable_dir() / "Assets";
    return paths;
}

std::string to_utf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return std::string(reinterpret_cast<const char*>(text.data()), text.size());
}

bool ensure_directory(const std::filesystem::path& dir, std::string& error) {
    if (dir.empty()) {
        error = "empty directory path";
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) {
        error = "cannot create directory '" + to_utf8(dir) + "': " + ec.message();
        return false;
    }
    return true;
}

} // namespace island::core
