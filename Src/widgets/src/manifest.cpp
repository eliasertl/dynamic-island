#include "island/widgets/manifest.hpp"

#include "island/core/paths.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <optional>
#include <sstream>

namespace island::widgets {
namespace {

using json = nlohmann::json;

ManifestResult fail(const std::string& field, const std::string& problem) {
    ManifestResult result;
    result.error = "manifest field '" + field + "': " + problem;
    return result;
}

bool is_string(const json& value) {
    return value.is_string();
}

bool read_optional_string(const json& object, const char* key, std::string& out,
                          ManifestResult& error, bool& failed) {
    const auto it = object.find(key);
    if (it == object.end()) {
        return true;
    }
    if (!is_string(*it)) {
        error = fail(key, "must be a string");
        failed = true;
        return false;
    }
    out = it->get<std::string>();
    return true;
}

std::optional<ExtensionType> parse_type(std::string_view text) {
    if (text == "component") {
        return ExtensionType::Component;
    }
    if (text == "controlPanelWidget") {
        return ExtensionType::ControlPanelWidget;
    }
    if (text == "desktopWidget") {
        return ExtensionType::DesktopWidget;
    }
    if (text == "notificationAdapter") {
        return ExtensionType::NotificationAdapter;
    }
    if (text == "launcherActions") {
        return ExtensionType::LauncherActions;
    }
    if (text == "appSupport") {
        return ExtensionType::AppSupport;
    }
    return std::nullopt;
}

bool valid_size(std::string_view size) {
    return size == "small" || size == "medium" || size == "large";
}

bool has_shell_metachar(std::string_view text) {
    for (const char ch : text) {
        switch (ch) {
        case '&':
        case '|':
        case '<':
        case '>':
        case '^':
        case '%':
        case '!':
        case '`':
        case '\n':
        case '\r':
        case '\0':
            return true;
        default:
            break;
        }
    }
    return false;
}

} // namespace

std::string_view to_string(ExtensionType type) {
    switch (type) {
    case ExtensionType::Component:
        return "component";
    case ExtensionType::ControlPanelWidget:
        return "controlPanelWidget";
    case ExtensionType::DesktopWidget:
        return "desktopWidget";
    case ExtensionType::NotificationAdapter:
        return "notificationAdapter";
    case ExtensionType::LauncherActions:
        return "launcherActions";
    case ExtensionType::AppSupport:
        return "appSupport";
    }
    return "controlPanelWidget";
}

bool semver_valid(std::string_view version) {
    if (version.empty() || version.size() > 64) {
        return false;
    }
    const std::size_t build = version.find('+');
    std::string_view core = version;
    if (build != std::string_view::npos) {
        const std::string_view meta = version.substr(build + 1);
        if (meta.empty()) {
            return false;
        }
        for (const char ch : meta) {
            if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '-' && ch != '.') {
                return false;
            }
        }
        core = version.substr(0, build);
    }
    const std::size_t dash = core.find('-');
    std::string_view numbers = core;
    if (dash != std::string_view::npos) {
        const std::string_view pre = core.substr(dash + 1);
        if (pre.empty()) {
            return false;
        }
        for (const char ch : pre) {
            if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '-' && ch != '.') {
                return false;
            }
        }
        numbers = core.substr(0, dash);
    }
    int part_count = 0;
    std::size_t start = 0;
    while (start <= numbers.size()) {
        const std::size_t dot = numbers.find('.', start);
        const std::string_view part =
            dot == std::string_view::npos ? numbers.substr(start) : numbers.substr(start, dot - start);
        if (part.empty() || part.size() > 9) {
            return false;
        }
        for (const char ch : part) {
            if (!std::isdigit(static_cast<unsigned char>(ch))) {
                return false;
            }
        }
        if (part.size() > 1 && part[0] == '0') {
            return false;
        }
        ++part_count;
        if (dot == std::string_view::npos) {
            break;
        }
        start = dot + 1;
    }
    return part_count == 3;
}

bool valid_extension_id(std::string_view id) {
    if (id.empty() || id.size() > 128) {
        return false;
    }
    int segments = 0;
    std::size_t start = 0;
    while (start <= id.size()) {
        const std::size_t dot = id.find('.', start);
        const std::string_view part =
            dot == std::string_view::npos ? id.substr(start) : id.substr(start, dot - start);
        if (part.empty()) {
            return false;
        }
        for (const char ch : part) {
            const bool ok = std::isalnum(static_cast<unsigned char>(ch)) != 0 || ch == '-';
            if (!ok) {
                return false;
            }
        }
        ++segments;
        if (dot == std::string_view::npos) {
            break;
        }
        start = dot + 1;
    }
    return segments >= 2;
}

bool known_permission(std::string_view permission) {
    static constexpr std::array<std::string_view, 8> kPermissions = {
        "network",      "files.extension", "files.user",        "clipboard.read",
        "notifications.send", "calendar",   "media",             "settings.read",
    };
    return std::find(kPermissions.begin(), kPermissions.end(), permission) != kPermissions.end();
}

bool safe_relative_path(std::string_view path) {
    if (path.empty() || path.size() > 260) {
        return false;
    }
    if (path[0] == '/' || path[0] == '\\') {
        return false;
    }
    if (path.find(':') != std::string_view::npos) {
        return false;
    }
    std::size_t start = 0;
    while (start <= path.size()) {
        const std::size_t slash = path.find_first_of("/\\", start);
        const std::string_view part =
            slash == std::string_view::npos ? path.substr(start) : path.substr(start, slash - start);
        if (part.empty() || part == "." || part == "..") {
            return false;
        }
        if (slash == std::string_view::npos) {
            break;
        }
        start = slash + 1;
    }
    return true;
}

ManifestResult parse_manifest(std::string_view text) {
    const json root = json::parse(text.begin(), text.end(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return fail("manifest", "not valid JSON object");
    }
    ManifestResult result;
    Manifest manifest;

    const auto version_it = root.find("schemaVersion");
    if (version_it != root.end()) {
        if (!version_it->is_number_integer() || version_it->get<int>() != kManifestSchemaVersion) {
            return fail("schemaVersion", "unsupported schema version (expected 1)");
        }
        manifest.schema_version = kManifestSchemaVersion;
    }

    const auto schema_it = root.find("schemaVersion");
    if (schema_it == root.end()) {
        return fail("schemaVersion", "missing");
    }

    const auto api_it = root.find("apiVersion");
    if (api_it == root.end()) {
        return fail("apiVersion", "missing");
    }
    if (!api_it->is_number_integer() || api_it->get<int>() != kHostApiVersion) {
        return fail("apiVersion", "host API version mismatch (host supports 1)");
    }
    manifest.api_version = kHostApiVersion;

    const auto id_it = root.find("id");
    if (id_it == root.end()) {
        return fail("id", "missing");
    }
    if (!id_it->is_string()) {
        return fail("id", "must be a string");
    }
    manifest.id = id_it->get<std::string>();
    if (!valid_extension_id(manifest.id)) {
        return fail("id", "'" + manifest.id + "' must be a reverse-DNS id like com.example.clock");
    }

    const auto name_it = root.find("name");
    if (name_it == root.end()) {
        return fail("name", "missing");
    }
    if (!name_it->is_string() || name_it->get<std::string>().empty()) {
        return fail("name", "must be a non-empty string");
    }
    manifest.name = name_it->get<std::string>();

    bool failed = false;
    read_optional_string(root, "description", manifest.description, result, failed);
    if (failed) {
        return result;
    }
    read_optional_string(root, "author", manifest.author, result, failed);
    if (failed) {
        return result;
    }

    const auto ext_version_it = root.find("version");
    if (ext_version_it == root.end()) {
        return fail("version", "missing");
    }
    if (!ext_version_it->is_string() || !semver_valid(ext_version_it->get<std::string>())) {
        return fail("version", "must be a SemVer string such as 1.0.0");
    }
    manifest.version = ext_version_it->get<std::string>();

    const auto type_it = root.find("type");
    if (type_it == root.end()) {
        return fail("type", "missing");
    }
    if (!type_it->is_string()) {
        return fail("type", "must be a string");
    }
    const auto parsed_type = parse_type(type_it->get<std::string>());
    if (!parsed_type) {
        return fail("type", "unknown type '" + type_it->get<std::string>() + "'");
    }
    manifest.type = *parsed_type;

    const auto entry_it = root.find("entry");
    if (entry_it == root.end() || !entry_it->is_object()) {
        return fail("entry", "missing entry object");
    }
    const auto kind_it = entry_it->find("kind");
    if (kind_it == entry_it->end() || !kind_it->is_string()) {
        return fail("entry.kind", "missing (expected 'lua' or 'native')");
    }
    const std::string kind = kind_it->get<std::string>();
    if (kind == "lua") {
        manifest.entry.kind = EntryKind::Lua;
    } else if (kind == "native") {
        manifest.entry.kind = EntryKind::Native;
    } else {
        return fail("entry.kind", "unknown kind '" + kind + "' (expected 'lua' or 'native')");
    }
    const auto file_it = entry_it->find("file");
    if (file_it == entry_it->end() || !file_it->is_string() ||
        file_it->get<std::string>().empty()) {
        return fail("entry.file", "missing");
    }
    manifest.entry.file = file_it->get<std::string>();
    if (!safe_relative_path(manifest.entry.file)) {
        return fail("entry.file", "must be a relative path inside the extension folder");
    }
    if (manifest.entry.kind == EntryKind::Native) {
        const auto abi_it = entry_it->find("abi");
        if (abi_it != entry_it->end()) {
            if (!abi_it->is_number_integer() || abi_it->get<int>() != kNativeAbiVersion) {
                return fail("entry.abi", "unsupported native ABI version (expected 1)");
            }
            manifest.entry.abi = kNativeAbiVersion;
        } else {
            manifest.entry.abi = kNativeAbiVersion;
        }
    }

    const auto sizes_it = root.find("sizes");
    if (sizes_it != root.end()) {
        if (!sizes_it->is_array()) {
            return fail("sizes", "must be an array");
        }
        for (const auto& item : *sizes_it) {
            if (!item.is_string() || !valid_size(item.get<std::string>())) {
                return fail("sizes", "entries must be small, medium or large");
            }
            manifest.sizes.push_back(item.get<std::string>());
        }
    }

    const auto permissions_it = root.find("permissions");
    if (permissions_it != root.end()) {
        if (!permissions_it->is_array()) {
            return fail("permissions", "must be an array");
        }
        for (const auto& item : *permissions_it) {
            if (!item.is_string()) {
                return fail("permissions", "entries must be permission strings");
            }
            const std::string permission = item.get<std::string>();
            if (!known_permission(permission)) {
                return fail("permissions", "unknown permission '" + permission + "'");
            }
            manifest.permissions.push_back(permission);
        }
    }

    const auto sources_it = root.find("dataSources");
    if (sources_it != root.end()) {
        if (!sources_it->is_array()) {
            return fail("dataSources", "must be an array");
        }
        std::vector<std::string> names;
        for (const auto& item : *sources_it) {
            if (!item.is_object()) {
                return fail("dataSources", "entries must be objects");
            }
            DataSourceDecl source;
            const auto source_type_it = item.find("type");
            if (source_type_it == item.end() || !source_type_it->is_string()) {
                return fail("dataSources.type", "missing (expected http, cli, file or api)");
            }
            source.type = source_type_it->get<std::string>();
            if (source.type != "http" && source.type != "cli" && source.type != "file" &&
                source.type != "api") {
                return fail("dataSources.type", "unknown data source type '" + source.type + "'");
            }
            const auto source_name_it = item.find("name");
            if (source_name_it == item.end() || !source_name_it->is_string() ||
                source_name_it->get<std::string>().empty()) {
                return fail("dataSources.name", "missing");
            }
            source.name = source_name_it->get<std::string>();
            if (std::find(names.begin(), names.end(), source.name) != names.end()) {
                return fail("dataSources.name", "duplicate data source name '" + source.name + "'");
            }
            names.push_back(source.name);
            if (source.type == "http") {
                const auto url_it = item.find("url");
                if (url_it == item.end() || !url_it->is_string() ||
                    url_it->get<std::string>().empty()) {
                    return fail("dataSources.url", "http data source needs a url");
                }
                source.url = url_it->get<std::string>();
                if (source.url.rfind("http://", 0) != 0 && source.url.rfind("https://", 0) != 0) {
                    return fail("dataSources.url", "url must start with http:// or https://");
                }
            } else if (source.type == "cli") {
                const auto program_it = item.find("program");
                if (program_it == item.end() || !program_it->is_string() ||
                    program_it->get<std::string>().empty()) {
                    return fail("dataSources.program", "cli data source needs a program");
                }
                source.program = program_it->get<std::string>();
                if (!safe_relative_path(source.program) && source.program.find(':') == std::string::npos) {
                    return fail("dataSources.program", "program must be a relative or absolute path");
                }
                const auto args_it = item.find("args");
                if (args_it != item.end()) {
                    if (!args_it->is_string()) {
                        return fail("dataSources.args", "must be a string");
                    }
                    source.args = args_it->get<std::string>();
                    if (has_shell_metachar(source.args)) {
                        return fail("dataSources.args",
                                    "may not contain shell metacharacters");
                    }
                }
            } else if (source.type == "file") {
                const auto path_it = item.find("path");
                if (path_it == item.end() || !path_it->is_string() ||
                    path_it->get<std::string>().empty()) {
                    return fail("dataSources.path", "file data source needs a path");
                }
                source.path = path_it->get<std::string>();
                if (!safe_relative_path(source.path)) {
                    return fail("dataSources.path", "must be a relative path inside the extension folder");
                }
            }
            manifest.data_sources.push_back(std::move(source));
        }
    }

    const auto actions_it = root.find("actions");
    if (actions_it != root.end()) {
        if (!actions_it->is_array()) {
            return fail("actions", "must be an array");
        }
        std::vector<std::string> ids;
        for (const auto& item : *actions_it) {
            if (!item.is_object()) {
                return fail("actions", "entries must be objects");
            }
            ActionDecl action;
            const auto action_id_it = item.find("id");
            if (action_id_it == item.end() || !action_id_it->is_string() ||
                action_id_it->get<std::string>().empty()) {
                return fail("actions.id", "missing");
            }
            action.id = action_id_it->get<std::string>();
            if (std::find(ids.begin(), ids.end(), action.id) != ids.end()) {
                return fail("actions.id", "duplicate action id '" + action.id + "'");
            }
            ids.push_back(action.id);
            const auto title_it = item.find("title");
            if (title_it == item.end() || !title_it->is_string() ||
                title_it->get<std::string>().empty()) {
                return fail("actions.title", "missing");
            }
            action.title = title_it->get<std::string>();
            const auto subtitle_it = item.find("subtitle");
            if (subtitle_it != item.end()) {
                if (!subtitle_it->is_string()) {
                    return fail("actions.subtitle", "must be a string");
                }
                action.subtitle = subtitle_it->get<std::string>();
            }
            const auto symbol_it = item.find("symbol");
            if (symbol_it != item.end()) {
                if (!symbol_it->is_string()) {
                    return fail("actions.symbol", "must be a string");
                }
                action.symbol = symbol_it->get<std::string>();
            }
            manifest.actions.push_back(std::move(action));
        }
    }

    const auto settings_it = root.find("settings");
    if (settings_it != root.end()) {
        if (!settings_it->is_array()) {
            return fail("settings", "must be an array");
        }
        std::vector<std::string> keys;
        for (const auto& item : *settings_it) {
            if (!item.is_object()) {
                return fail("settings", "entries must be objects");
            }
            SettingDecl setting;
            const auto key_it = item.find("key");
            if (key_it == item.end() || !key_it->is_string() || key_it->get<std::string>().empty()) {
                return fail("settings.key", "missing");
            }
            setting.key = key_it->get<std::string>();
            if (std::find(keys.begin(), keys.end(), setting.key) != keys.end()) {
                return fail("settings.key", "duplicate setting key '" + setting.key + "'");
            }
            keys.push_back(setting.key);
            const auto label_it = item.find("label");
            if (label_it == item.end() || !label_it->is_string()) {
                return fail("settings.label", "missing");
            }
            setting.label = label_it->get<std::string>();
            const auto setting_type_it = item.find("type");
            if (setting_type_it == item.end() || !setting_type_it->is_string()) {
                return fail("settings.type", "missing (expected string, bool or choice)");
            }
            setting.type = setting_type_it->get<std::string>();
            if (setting.type != "string" && setting.type != "bool" && setting.type != "choice") {
                return fail("settings.type", "unknown setting type '" + setting.type + "'");
            }
            const auto options_it = item.find("options");
            if (options_it != item.end()) {
                if (!options_it->is_array()) {
                    return fail("settings.options", "must be an array");
                }
                for (const auto& option : *options_it) {
                    if (!option.is_string()) {
                        return fail("settings.options", "entries must be strings");
                    }
                    setting.options.push_back(option.get<std::string>());
                }
            }
            if (setting.type == "choice" && setting.options.empty()) {
                return fail("settings.options", "choice setting needs options");
            }
            const auto default_it = item.find("default");
            if (default_it != item.end()) {
                if (!default_it->is_string()) {
                    return fail("settings.default", "must be a string");
                }
                setting.default_value = default_it->get<std::string>();
                if (setting.type == "choice" &&
                    std::find(setting.options.begin(), setting.options.end(),
                              setting.default_value) == setting.options.end()) {
                    return fail("settings.default", "default is not one of the options");
                }
            }
            manifest.settings.push_back(std::move(setting));
        }
    }

    result.ok = true;
    result.manifest = std::move(manifest);
    return result;
}

ManifestResult load_manifest_file(const std::filesystem::path& file) {
    const std::string label = core::to_utf8(file.filename());
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        ManifestResult result;
        result.error = label + ": cannot open manifest";
        return result;
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    ManifestResult result = parse_manifest(buffer.str());
    if (!result.ok) {
        result.error = label + ": " + result.error;
    }
    return result;
}

} // namespace island::widgets
