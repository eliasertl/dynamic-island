#include "island/core/profiles.hpp"

#include "island/core/config.hpp"
#include "island/core/layout.hpp"
#include "island/core/paths.hpp"
#include "island/core/text.hpp"
#include "island/core/theme.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>

namespace island::core {
namespace {

using json = nlohmann::json;

std::string read_file(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        return {};
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    return buffer.str();
}

bool write_file(const std::filesystem::path& file, std::string_view data, std::string& error) {
    if (!ensure_directory(file.parent_path(), error)) {
        return false;
    }
    std::ofstream stream(file, std::ios::binary | std::ios::trunc);
    if (!stream) {
        error = "cannot write '" + to_utf8(file) + "'";
        return false;
    }
    stream.write(data.data(), static_cast<std::streamsize>(data.size()));
    if (!stream) {
        error = "failed to write '" + to_utf8(file) + "'";
        return false;
    }
    return true;
}

std::string read_active_profile(const std::filesystem::path& data_dir) {
    Settings settings;
    std::string error;
    if (load_settings(data_dir / "settings.json", settings, error)) {
        return settings.active_profile;
    }
    return "default";
}

bool write_active_profile(const std::filesystem::path& data_dir, const std::string& name,
                          std::string& error) {
    Settings settings;
    if (!load_settings(data_dir / "settings.json", settings, error)) {
        settings = Settings{};
    }
    settings.active_profile = name;
    return save_settings(data_dir / "settings.json", settings, error);
}

/// Copy settings.json, layouts\*.json and themes\*.json of the data root into target_dir.
bool snapshot_live(const std::filesystem::path& data_dir, const std::filesystem::path& target_dir,
                   std::string& error) {
    std::error_code ec;
    std::filesystem::remove_all(target_dir, ec);
    if (!ensure_directory(target_dir / "layouts", error) ||
        !ensure_directory(target_dir / "themes", error)) {
        return false;
    }
    const std::filesystem::path settings = data_dir / "settings.json";
    if (std::filesystem::exists(settings, ec)) {
        std::filesystem::copy_file(settings, target_dir / "settings.json",
                                   std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            error = "cannot copy settings: " + ec.message();
            return false;
        }
    }
    for (const char* sub : {"layouts", "themes"}) {
        const std::filesystem::path source = data_dir / sub;
        if (!std::filesystem::exists(source, ec)) {
            continue;
        }
        for (const auto& item : std::filesystem::directory_iterator(source, ec)) {
            if (item.is_regular_file() && item.path().extension() == ".json") {
                std::filesystem::copy_file(item.path(), target_dir / sub / item.path().filename(),
                                           std::filesystem::copy_options::overwrite_existing, ec);
            }
        }
    }
    return true;
}

/// Replace the live settings, layouts and themes with the snapshot in source_dir.
bool restore_snapshot(const std::filesystem::path& source_dir,
                      const std::filesystem::path& data_dir, std::string& error) {
    std::error_code ec;
    const std::filesystem::path source_settings = source_dir / "settings.json";
    if (!std::filesystem::exists(source_settings, ec)) {
        return true; // nothing saved yet: the live files stay
    }
    for (const char* sub : {"layouts", "themes"}) {
        const std::filesystem::path source = source_dir / sub;
        const std::filesystem::path target = data_dir / sub;
        if (!ensure_directory(target, error)) {
            return false;
        }
        if (!std::filesystem::exists(source, ec)) {
            continue;
        }
        for (const auto& item : std::filesystem::directory_iterator(target, ec)) {
            if (item.is_regular_file() && item.path().extension() == ".json") {
                std::filesystem::remove(item.path(), ec);
            }
        }
        for (const auto& item : std::filesystem::directory_iterator(source, ec)) {
            if (item.is_regular_file()) {
                std::filesystem::copy_file(item.path(), target / item.path().filename(),
                                           std::filesystem::copy_options::overwrite_existing, ec);
                if (ec) {
                    error =
                        "cannot restore '" + to_utf8(item.path().filename()) + "': " + ec.message();
                    return false;
                }
            }
        }
    }
    std::filesystem::copy_file(source_settings, data_dir / "settings.json",
                               std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) {
        error = "cannot restore settings: " + ec.message();
        return false;
    }
    return true;
}

std::filesystem::path profile_dir(const std::filesystem::path& data_dir, const std::string& name) {
    return data_dir / "profiles" / name;
}

bool is_reserved_name(std::string_view name) {
    return name.empty() || name == "." || name == "..";
}

// ---- Stored (uncompressed) zip helpers ---------------------------------------------------

std::uint32_t crc32(std::string_view data) {
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            }
            t[i] = c;
        }
        return t;
    }();
    std::uint32_t crc = 0xFFFFFFFFu;
    for (const unsigned char ch : data) {
        crc = table[(crc ^ ch) & 0xFFu] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

void put_u16(std::string& out, std::uint16_t value) {
    out.push_back(static_cast<char>(value & 0xFF));
    out.push_back(static_cast<char>((value >> 8) & 0xFF));
}

void put_u32(std::string& out, std::uint32_t value) {
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<char>((value >> (8 * i)) & 0xFF));
    }
}

std::uint16_t get_u16(const std::string& data, std::size_t offset) {
    if (offset + 2 > data.size()) {
        return 0;
    }
    return static_cast<std::uint16_t>(static_cast<unsigned char>(data[offset]) |
                                      (static_cast<unsigned char>(data[offset + 1]) << 8));
}

std::uint32_t get_u32(const std::string& data, std::size_t offset) {
    if (offset + 4 > data.size()) {
        return 0;
    }
    std::uint32_t value = 0;
    for (int i = 0; i < 4; ++i) {
        value |= static_cast<std::uint32_t>(static_cast<unsigned char>(data[offset + i]))
                 << (8 * i);
    }
    return value;
}

struct ZipWriter {
    std::string out;
    struct Entry {
        std::string name;
        std::uint32_t crc = 0;
        std::uint32_t size = 0;
        std::uint32_t offset = 0;
    };
    std::vector<Entry> entries;

    void add(const std::string& name, std::string_view data) {
        Entry entry;
        entry.name = name;
        entry.crc = crc32(data);
        entry.size = static_cast<std::uint32_t>(data.size());
        entry.offset = static_cast<std::uint32_t>(out.size());
        put_u32(out, 0x04034b50u);
        put_u16(out, 20);     // version needed
        put_u16(out, 0x0800); // UTF-8 names
        put_u16(out, 0);      // stored
        put_u16(out, 0);      // time
        put_u16(out, 0);      // date
        put_u32(out, entry.crc);
        put_u32(out, entry.size);
        put_u32(out, entry.size);
        put_u16(out, static_cast<std::uint16_t>(name.size()));
        put_u16(out, 0);
        out += name;
        out += data;
        entries.push_back(std::move(entry));
    }

    std::string finish() {
        const std::uint32_t central_offset = static_cast<std::uint32_t>(out.size());
        for (const Entry& entry : entries) {
            put_u32(out, 0x02014b50u);
            put_u16(out, 20);     // version made by
            put_u16(out, 20);     // version needed
            put_u16(out, 0x0800); // UTF-8 names
            put_u16(out, 0);      // stored
            put_u16(out, 0);
            put_u16(out, 0);
            put_u32(out, entry.crc);
            put_u32(out, entry.size);
            put_u32(out, entry.size);
            put_u16(out, static_cast<std::uint16_t>(entry.name.size()));
            put_u16(out, 0);
            put_u16(out, 0);
            put_u16(out, 0);
            put_u16(out, 0);
            put_u32(out, 0);
            put_u32(out, entry.offset);
            out += entry.name;
        }
        const std::uint32_t central_size = static_cast<std::uint32_t>(out.size()) - central_offset;
        put_u32(out, 0x06054b50u);
        put_u16(out, 0);
        put_u16(out, 0);
        put_u16(out, static_cast<std::uint16_t>(entries.size()));
        put_u16(out, static_cast<std::uint16_t>(entries.size()));
        put_u32(out, central_size);
        put_u32(out, central_offset);
        put_u16(out, 0);
        return std::move(out);
    }
};

struct ZipReader {
    std::map<std::string, std::string> files;
    bool ok = false;
    std::string error;

    explicit ZipReader(const std::string& data) {
        // Locate the end-of-central-directory record (comment up to 64 KB).
        if (data.size() < 22) {
            error = "file is not a zip archive";
            return;
        }
        std::size_t eocd = std::string::npos;
        const std::size_t lowest = data.size() > 65557 ? data.size() - 65557 : 0;
        for (std::size_t i = data.size() - 22;; --i) {
            if (get_u32(data, i) == 0x06054b50u) {
                eocd = i;
                break;
            }
            if (i == lowest) {
                break;
            }
        }
        if (eocd == std::string::npos) {
            error = "file is not a zip archive";
            return;
        }
        const std::uint16_t count = get_u16(data, eocd + 10);
        const std::uint32_t central_offset = get_u32(data, eocd + 16);
        const std::size_t central_size = get_u32(data, eocd + 12);
        if (static_cast<std::size_t>(central_offset) + central_size > data.size()) {
            error = "zip archive is damaged";
            return;
        }
        std::size_t pos = central_offset;
        for (std::uint16_t i = 0; i < count; ++i) {
            if (get_u32(data, pos) != 0x02014b50u) {
                error = "zip archive is damaged";
                return;
            }
            const std::uint16_t method = get_u16(data, pos + 10);
            const std::uint32_t size = get_u32(data, pos + 24);
            const std::uint16_t name_len = get_u16(data, pos + 28);
            const std::uint16_t extra_len = get_u16(data, pos + 30);
            const std::uint16_t comment_len = get_u16(data, pos + 32);
            const std::uint32_t local_offset = get_u32(data, pos + 42);
            if (pos + 46 + name_len > data.size()) {
                error = "zip archive is damaged";
                return;
            }
            const std::string name = data.substr(pos + 46, name_len);
            pos += 46 + name_len + extra_len + comment_len;
            if (name.empty() || name.back() == '/') {
                continue; // directory entry
            }
            if (method != 0) {
                error = "zip entry '" + name +
                        "' is compressed; only stored (uncompressed) zips can be imported";
                return;
            }
            if (get_u32(data, local_offset) != 0x04034b50u) {
                error = "zip archive is damaged";
                return;
            }
            const std::uint16_t local_name_len = get_u16(data, local_offset + 26);
            const std::uint16_t local_extra_len = get_u16(data, local_offset + 28);
            const std::size_t data_offset =
                static_cast<std::size_t>(local_offset) + 30 + local_name_len + local_extra_len;
            if (data_offset + size > data.size()) {
                error = "zip archive is damaged";
                return;
            }
            files[name] = data.substr(data_offset, size);
        }
        ok = true;
    }
};

bool safe_entry_name(const std::string& name) {
    if (name.empty() || name.find('\\') != std::string::npos || name[0] == '/') {
        return false;
    }
    if (name.size() > 1 && name[1] == ':') {
        return false;
    }
    std::size_t start = 0;
    while (start <= name.size()) {
        const std::size_t slash = name.find('/', start);
        const std::string part =
            name.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
        if (part == ".." || part == ".") {
            return false;
        }
        if (slash == std::string::npos) {
            break;
        }
        start = slash + 1;
    }
    return true;
}

std::optional<AppMode> mode_from_layout_name(const std::string& name) {
    if (name == "island.json") {
        return AppMode::Island;
    }
    if (name == "pill.json") {
        return AppMode::Pill;
    }
    if (name == "bar.json") {
        return AppMode::Bar;
    }
    return std::nullopt;
}

} // namespace

bool valid_profile_name(std::string_view name) {
    if (name.empty() || name.size() > 40 || is_reserved_name(name)) {
        return false;
    }
    if (name.front() == ' ' || name.back() == ' ') {
        return false;
    }
    for (const char ch : name) {
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                        (ch >= '0' && ch <= '9') || ch == ' ' || ch == '-' || ch == '_';
        if (!ok) {
            return false;
        }
    }
    return true;
}

std::vector<std::string> list_profiles(const std::filesystem::path& data_dir) {
    std::vector<std::string> names;
    names.push_back("default");
    std::error_code ec;
    const std::filesystem::path dir = data_dir / "profiles";
    if (std::filesystem::exists(dir, ec)) {
        for (const auto& item : std::filesystem::directory_iterator(dir, ec)) {
            if (!item.is_directory()) {
                continue;
            }
            const std::string name = to_utf8(item.path().filename());
            if (name != "default" && valid_profile_name(name)) {
                names.push_back(name);
            }
        }
    }
    std::sort(names.begin() + 1, names.end());
    return names;
}

ProfileResult switch_profile(const std::filesystem::path& data_dir, const std::string& target) {
    ProfileResult result;
    if (!valid_profile_name(target)) {
        result.error = "invalid profile name";
        return result;
    }
    const std::string current = read_active_profile(data_dir);
    if (target != current) {
        if (!snapshot_live(data_dir, profile_dir(data_dir, current), result.error)) {
            return result;
        }
        if (!restore_snapshot(profile_dir(data_dir, target), data_dir, result.error)) {
            return result;
        }
    }
    if (!write_active_profile(data_dir, target, result.error)) {
        return result;
    }
    result.ok = true;
    return result;
}

ProfileResult create_profile(const std::filesystem::path& data_dir, const std::string& name) {
    ProfileResult result;
    if (!valid_profile_name(name)) {
        result.error = "invalid profile name";
        return result;
    }
    std::error_code ec;
    if (std::filesystem::exists(profile_dir(data_dir, name), ec)) {
        result.error = "profile '" + name + "' already exists";
        return result;
    }
    if (!snapshot_live(data_dir, profile_dir(data_dir, name), result.error)) {
        return result;
    }
    result.ok = true;
    return result;
}

ProfileResult rename_profile(const std::filesystem::path& data_dir, const std::string& from,
                             const std::string& to) {
    ProfileResult result;
    if (from == "default" || !valid_profile_name(from) || !valid_profile_name(to)) {
        result.error = "invalid profile name";
        return result;
    }
    std::error_code ec;
    if (!std::filesystem::exists(profile_dir(data_dir, from), ec)) {
        result.error = "profile '" + from + "' does not exist";
        return result;
    }
    if (std::filesystem::exists(profile_dir(data_dir, to), ec)) {
        result.error = "profile '" + to + "' already exists";
        return result;
    }
    std::filesystem::rename(profile_dir(data_dir, from), profile_dir(data_dir, to), ec);
    if (ec) {
        result.error = "cannot rename profile: " + ec.message();
        return result;
    }
    const std::string current = read_active_profile(data_dir);
    if (current == from && !write_active_profile(data_dir, to, result.error)) {
        return result;
    }
    result.ok = true;
    return result;
}

ProfileResult duplicate_profile(const std::filesystem::path& data_dir, const std::string& from,
                                const std::string& to) {
    ProfileResult result;
    if (!valid_profile_name(from) || !valid_profile_name(to)) {
        result.error = "invalid profile name";
        return result;
    }
    std::error_code ec;
    if (!std::filesystem::exists(profile_dir(data_dir, from), ec)) {
        result.error = "profile '" + from + "' does not exist";
        return result;
    }
    if (std::filesystem::exists(profile_dir(data_dir, to), ec)) {
        result.error = "profile '" + to + "' already exists";
        return result;
    }
    std::filesystem::copy(profile_dir(data_dir, from), profile_dir(data_dir, to),
                          std::filesystem::copy_options::recursive, ec);
    if (ec) {
        result.error = "cannot duplicate profile: " + ec.message();
        return result;
    }
    result.ok = true;
    return result;
}

ProfileResult delete_profile(const std::filesystem::path& data_dir, const std::string& name) {
    ProfileResult result;
    if (name == "default" || !valid_profile_name(name)) {
        result.error = "the default profile cannot be deleted";
        return result;
    }
    if (name == read_active_profile(data_dir)) {
        result.error = "the active profile cannot be deleted";
        return result;
    }
    std::error_code ec;
    if (!std::filesystem::exists(profile_dir(data_dir, name), ec)) {
        result.error = "profile '" + name + "' does not exist";
        return result;
    }
    std::filesystem::remove_all(profile_dir(data_dir, name), ec);
    if (ec) {
        result.error = "cannot delete profile: " + ec.message();
        return result;
    }
    result.ok = true;
    return result;
}

ProfileResult export_profile(const std::filesystem::path& data_dir,
                             const std::filesystem::path& zip_path) {
    ProfileResult result;
    std::error_code ec;
    ZipWriter writer;
    auto add_file = [&](const std::string& entry_name, const std::filesystem::path& file) {
        if (std::filesystem::exists(file, ec)) {
            writer.add(entry_name, read_file(file));
        }
    };
    add_file("settings.json", data_dir / "settings.json");
    for (const char* layout : {"island.json", "pill.json", "bar.json", "controlpanel.json"}) {
        add_file(std::string("layouts/") + layout, data_dir / "layouts" / layout);
    }
    if (std::filesystem::exists(data_dir / "themes", ec)) {
        for (const auto& item : std::filesystem::directory_iterator(data_dir / "themes", ec)) {
            if (item.is_regular_file() && item.path().extension() == ".json") {
                add_file("themes/" + to_utf8(item.path().filename()), item.path());
            }
        }
    }
    const std::string active = read_active_profile(data_dir);
    if (active != "default") {
        const std::filesystem::path snapshot = profile_dir(data_dir, active);
        if (std::filesystem::exists(snapshot, ec)) {
            for (const auto& item : std::filesystem::recursive_directory_iterator(snapshot, ec)) {
                if (!item.is_regular_file()) {
                    continue;
                }
                const std::string relative =
                    to_utf8(std::filesystem::relative(item.path(), snapshot, ec));
                writer.add("profiles/" + active + "/" + relative, read_file(item.path()));
            }
        }
    }
    if (!write_file(zip_path, writer.finish(), result.error)) {
        return result;
    }
    result.ok = true;
    return result;
}

ImportCheck inspect_profile_zip(const std::filesystem::path& zip_path) {
    ImportCheck check;
    const std::string data = read_file(zip_path);
    if (data.empty()) {
        check.error = "cannot read '" + to_utf8(zip_path) + "'";
        return check;
    }
    ZipReader reader(data);
    if (!reader.ok) {
        check.error = reader.error;
        return check;
    }
    for (const auto& [name, unused] : reader.files) {
        (void)unused;
        if (!safe_entry_name(name)) {
            check.error = "zip entry '" + name + "' has an unsafe path";
            return check;
        }
        check.files.push_back(name);
    }
    std::sort(check.files.begin(), check.files.end());
    const auto settings_it = reader.files.find("settings.json");
    if (settings_it == reader.files.end()) {
        check.error = "the zip has no settings.json";
        return check;
    }
    Settings settings;
    const SettingsResult parsed = parse_settings(settings_it->second);
    if (!parsed.ok) {
        check.error = "settings.json: " + parsed.error;
        return check;
    }
    check.profile = parsed.settings.active_profile;
    for (const auto& [name, content] : reader.files) {
        if (name.rfind("layouts/", 0) == 0) {
            const std::string file = name.substr(8);
            if (const auto mode = mode_from_layout_name(file)) {
                const LayoutResult layout = parse_layout(content, *mode);
                if (!layout.ok) {
                    check.error = name + ": " + layout.error;
                    return check;
                }
            } else if (file == "controlpanel.json") {
                const json root = json::parse(content, nullptr, false);
                if (root.is_discarded() || !root.is_object() || !root.contains("tiles") ||
                    !root["tiles"].is_array()) {
                    check.error = name + ": control panel layout needs a 'tiles' array";
                    return check;
                }
                const auto version = root.find("version");
                if (version != root.end() &&
                    (!version->is_number_integer() || version->get<int>() != 1)) {
                    check.error = name + ": unsupported control panel layout version";
                    return check;
                }
            } else {
                check.error = name + ": unknown layout file";
                return check;
            }
        } else if (name.rfind("themes/", 0) == 0 && name.size() > 7 &&
                   name.compare(name.size() - 5, 5, ".json") == 0) {
            const ThemeResult theme = parse_theme(content);
            if (!theme.ok) {
                check.error = name + ": " + theme.error;
                return check;
            }
        } else if (name.rfind("profiles/", 0) == 0) {
            const std::string rest = name.substr(9);
            const std::size_t slash = rest.find('/');
            if (slash == std::string::npos || !valid_profile_name(rest.substr(0, slash))) {
                check.error = name + ": bad profile entry";
                return check;
            }
        } else if (name != "settings.json") {
            check.error = name + ": unknown file in import zip";
            return check;
        }
    }
    check.ok = true;
    return check;
}

ProfileResult import_profile(const std::filesystem::path& zip_path,
                             const std::filesystem::path& data_dir) {
    ProfileResult result;
    const ImportCheck check = inspect_profile_zip(zip_path);
    if (!check.ok) {
        result.error = check.error;
        return result;
    }
    const std::string current_active = read_active_profile(data_dir);
    ZipReader reader(read_file(zip_path));
    if (!reader.ok) {
        result.error = reader.error;
        return result;
    }
    for (const auto& [name, content] : reader.files) {
        std::filesystem::path target;
        if (name == "settings.json") {
            target = data_dir / "settings.json";
        } else if (name.rfind("layouts/", 0) == 0 || name.rfind("themes/", 0) == 0) {
            target = data_dir / name;
        } else if (name.rfind("profiles/", 0) == 0) {
            target = data_dir / name;
        }
        if (target.empty()) {
            continue;
        }
        if (!write_file(target, content, result.error)) {
            return result;
        }
        if (name == "settings.json") {
            // Keep pointing at the profile the user is in.
            if (!write_active_profile(data_dir, current_active, result.error)) {
                return result;
            }
        }
    }
    result.ok = true;
    return result;
}

} // namespace island::core
