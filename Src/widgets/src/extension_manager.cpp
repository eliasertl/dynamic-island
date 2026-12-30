#include "island/widgets/extension_manager.hpp"

#include "island/core/paths.hpp"
#include "island/core/text.hpp"

#include <windows.h>

#include <algorithm>
#include <fstream>
#include <system_error>
#include <vector>

namespace island::widgets {
namespace {

/// Extract a zip into dest with the Windows bsdtar (no shell, no elevation).
bool extract_zip(const std::filesystem::path& zip, const std::filesystem::path& dest,
                 std::string& error) {
    wchar_t system_dir[MAX_PATH]{};
    const UINT length = GetSystemDirectoryW(system_dir, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        error = "cannot locate the Windows directory";
        return false;
    }
    const std::filesystem::path tar = std::filesystem::path(system_dir) / "tar.exe";
    std::error_code ec;
    if (!std::filesystem::exists(tar, ec)) {
        error = "cannot unpack zip: tar.exe not found";
        return false;
    }
    std::wstring command_line = L"\"" + tar.wstring() + L"\" -xf \"" + zip.wstring() + L"\" -C \"" +
                                dest.wstring() + L"\"";
    std::vector<wchar_t> mutable_command(command_line.begin(), command_line.end());
    mutable_command.push_back(L'\0');
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(tar.c_str(), mutable_command.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        error = "cannot start tar.exe (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    const DWORD waited = WaitForSingleObject(pi.hProcess, 30000);
    DWORD exit_code = 1;
    if (waited == WAIT_OBJECT_0) {
        GetExitCodeProcess(pi.hProcess, &exit_code);
    } else {
        TerminateProcess(pi.hProcess, 1);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (waited != WAIT_OBJECT_0) {
        error = "unpacking the zip timed out";
        return false;
    }
    if (exit_code != 0) {
        error = "unpacking the zip failed (tar exit code " + std::to_string(exit_code) + ")";
        return false;
    }
    return true;
}

struct TempGuard {
    std::filesystem::path path;
    bool active = false;
    ~TempGuard() {
        if (active) {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    }
};

bool copy_tree(const std::filesystem::path& source, const std::filesystem::path& target,
               std::string& error) {
    std::error_code ec;
    std::filesystem::remove_all(target, ec);
    ec.clear();
    std::filesystem::create_directories(target, ec);
    if (ec) {
        error = "cannot create '" + core::to_utf8(target) + "': " + ec.message();
        return false;
    }
    std::filesystem::copy(source, target, std::filesystem::copy_options::recursive |
                                              std::filesystem::copy_options::overwrite_existing,
                          ec);
    if (ec) {
        error = "cannot copy extension files: " + ec.message();
        std::filesystem::remove_all(target, ec);
        return false;
    }
    return true;
}

} // namespace

ExtensionManager::ExtensionManager(std::filesystem::path extensions_dir)
    : extensions_dir_(std::move(extensions_dir)) {}

void ExtensionManager::scan() {
    entries_.clear();
    std::error_code ec;
    if (!std::filesystem::is_directory(extensions_dir_, ec)) {
        return;
    }
    std::filesystem::directory_iterator it(extensions_dir_, ec);
    if (ec) {
        return;
    }
    for (const std::filesystem::directory_entry& item : it) {
        if (!item.is_directory(ec)) {
            continue;
        }
        const std::string folder = core::to_utf8(item.path().filename());
        if (folder.empty() || folder.back() == '.') {
            continue; // skip hidden or staging folders such as <id>.installing
        }
        ExtensionInfo info;
        info.dir = item.path();
        info.enabled = false;
        const std::filesystem::path manifest_file = item.path() / "manifest.json";
        if (!std::filesystem::exists(manifest_file, ec)) {
            info.manifest.id = folder;
            info.error = "manifest.json: file not found";
            entries_.push_back(std::move(info));
            continue;
        }
        ManifestResult result = load_manifest_file(manifest_file);
        if (!result.ok) {
            info.manifest.id = folder;
            info.error = result.error;
            entries_.push_back(std::move(info));
            continue;
        }
        info.manifest = std::move(result.manifest);
        if (!std::filesystem::exists(info.dir / core::utf8_to_wide(info.manifest.entry.file), ec)) {
            info.error = "manifest field 'entry.file': '" + info.manifest.entry.file +
                         "' not found in the extension folder";
        }
        entries_.push_back(std::move(info));
    }
    std::sort(entries_.begin(), entries_.end(), [](const ExtensionInfo& a, const ExtensionInfo& b) {
        return a.manifest.id < b.manifest.id;
    });
}

const ExtensionInfo* ExtensionManager::find(const std::string& id) const {
    for (const ExtensionInfo& info : entries_) {
        if (info.manifest.id == id) {
            return &info;
        }
    }
    return nullptr;
}

bool ExtensionManager::install(const std::filesystem::path& source, std::string& error) {
    error.clear();
    std::error_code ec;
    if (!std::filesystem::exists(source, ec)) {
        error = "extension source '" + core::to_utf8(source) + "' not found";
        return false;
    }
    TempGuard temp;
    std::filesystem::path source_dir = source;
    if (std::filesystem::is_directory(source, ec)) {
        // install from a folder
    } else {
        std::string lower = core::to_utf8(source.filename());
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        if (lower.size() < 4 || lower.compare(lower.size() - 4, 4, ".zip") != 0) {
            error = "extension must be a folder or a .zip file";
            return false;
        }
        std::filesystem::create_directories(extensions_dir_, ec);
        if (ec) {
            error = "cannot create the extensions folder: " + ec.message();
            return false;
        }
        temp.path = extensions_dir_ / (".install-" + std::to_string(GetCurrentProcessId()));
        temp.active = true;
        std::filesystem::remove_all(temp.path, ec);
        ec.clear();
        std::filesystem::create_directories(temp.path, ec);
        if (ec) {
            error = "cannot create a temporary folder: " + ec.message();
            return false;
        }
        if (!extract_zip(source, temp.path, error)) {
            return false;
        }
        source_dir = temp.path;
    }

    const std::filesystem::path manifest_file = source_dir / "manifest.json";
    if (!std::filesystem::exists(manifest_file, ec)) {
        error = "manifest.json: file not found at the root of the extension";
        return false;
    }
    ManifestResult result = load_manifest_file(manifest_file);
    if (!result.ok) {
        error = result.error;
        return false;
    }
    const Manifest& manifest = result.manifest;
    if (!std::filesystem::exists(source_dir / core::utf8_to_wide(manifest.entry.file), ec)) {
        error = "manifest field 'entry.file': '" + manifest.entry.file +
                "' not found in the extension";
        return false;
    }

    std::filesystem::create_directories(extensions_dir_, ec);
    if (ec) {
        error = "cannot create the extensions folder: " + ec.message();
        return false;
    }
    const std::filesystem::path target = extensions_dir_ / manifest.id;
    const std::filesystem::path staging = extensions_dir_ / (manifest.id + ".installing");
    if (!copy_tree(source_dir, staging, error)) {
        return false;
    }
    std::filesystem::remove_all(target, ec);
    ec.clear();
    std::filesystem::rename(staging, target, ec);
    if (ec) {
        error = "cannot move the extension into place: " + ec.message();
        std::filesystem::remove_all(staging, ec);
        return false;
    }
    return true;
}

bool ExtensionManager::remove(const std::string& id, std::string& error) {
    error.clear();
    if (id.empty() || id == "." || id == ".." ||
        id.find_first_of("/\\:") != std::string::npos) {
        error = "invalid extension id";
        return false;
    }
    const std::filesystem::path target = extensions_dir_ / core::utf8_to_wide(id);
    std::error_code ec;
    if (!std::filesystem::exists(target, ec)) {
        error = "extension '" + id + "' is not installed";
        return false;
    }
    std::filesystem::remove_all(target, ec);
    if (ec) {
        error = "cannot remove the extension: " + ec.message();
        return false;
    }
    return true;
}

bool ExtensionManager::set_enabled(const std::string& id, bool enabled, std::string& error) {
    error.clear();
    for (ExtensionInfo& info : entries_) {
        if (info.manifest.id == id) {
            info.enabled = enabled;
            return true;
        }
    }
    error = "extension '" + id + "' is not installed";
    return false;
}

} // namespace island::widgets
