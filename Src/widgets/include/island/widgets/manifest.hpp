#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace island::widgets {

/// Extension type from the manifest.
enum class ExtensionType {
    Component,
    ControlPanelWidget,
    DesktopWidget,
    NotificationAdapter,
    LauncherActions,
    AppSupport,
};

std::string_view to_string(ExtensionType type);

/// Entry point kind and file.
enum class EntryKind {
    Lua,
    Native,
};

struct Entry {
    EntryKind kind = EntryKind::Lua;
    std::string file;
    int abi = 1;
};

struct DataSourceDecl {
    std::string type; // http, cli, file, api
    std::string name;
    std::string url;     // http
    std::string program; // cli
    std::string args;    // cli
    std::string path;    // file
};

struct ActionDecl {
    std::string id;
    std::string title;
    std::string subtitle;
    std::string symbol;
};

struct SettingDecl {
    std::string key;
    std::string label;
    std::string type; // string, bool, choice
    std::string default_value;
    std::vector<std::string> options;
};

inline constexpr int kManifestSchemaVersion = 1;
inline constexpr int kHostApiVersion = 1;
inline constexpr int kNativeAbiVersion = 1;

/// One manifest format shared by every extension and widget.
struct Manifest {
    int schema_version = kManifestSchemaVersion;
    std::string id;
    std::string name;
    std::string description;
    std::string author;
    std::string version;
    int api_version = kHostApiVersion;
    ExtensionType type = ExtensionType::ControlPanelWidget;
    Entry entry;
    std::vector<std::string> sizes;
    std::vector<std::string> permissions;
    std::vector<DataSourceDecl> data_sources;
    std::vector<ActionDecl> actions;
    std::vector<SettingDecl> settings;
};

struct ManifestResult {
    bool ok = false;
    Manifest manifest;
    std::string error;
};

/// Parse and validate a manifest. The error names the field and the problem.
ManifestResult parse_manifest(std::string_view json);

/// Load and validate a manifest file. The error starts with the file name.
ManifestResult load_manifest_file(const std::filesystem::path& file);

/// True for MAJOR.MINOR.PATCH with optional -prerelease and +build parts.
bool semver_valid(std::string_view version);

/// True for a reverse-DNS id such as "com.example.clock" that is safe as a folder name.
bool valid_extension_id(std::string_view id);

/// Known permission group name.
bool known_permission(std::string_view permission);

/// Normalized relative path check: no absolute path, no drive, no ".." component.
bool safe_relative_path(std::string_view path);

} // namespace island::widgets
