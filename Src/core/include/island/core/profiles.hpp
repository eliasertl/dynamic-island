#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace island::core {

/// Result of a profile operation. ok == false fills error.
struct ProfileResult {
    bool ok = false;
    std::string error;
};

/// A profile name is 1 to 40 characters: letters, digits, space, '-' and '_'.
bool valid_profile_name(std::string_view name);

/// Saved profiles under data_dir\profiles plus "default" first. The default profile keeps no
/// snapshot until the first switch away from it.
std::vector<std::string> list_profiles(const std::filesystem::path& data_dir);

/// Switch the active profile: snapshot the current live files into profiles\<current>\ and
/// restore profiles\<target>\ into the data root. Updates activeProfile in settings.json.
ProfileResult switch_profile(const std::filesystem::path& data_dir, const std::string& target);

/// Snapshot the current live settings, layouts and themes into profiles\<name>\.
ProfileResult create_profile(const std::filesystem::path& data_dir, const std::string& name);

/// Rename a saved profile. "default" cannot be renamed.
ProfileResult rename_profile(const std::filesystem::path& data_dir, const std::string& from,
                             const std::string& to);

/// Copy a saved profile to a new name.
ProfileResult duplicate_profile(const std::filesystem::path& data_dir, const std::string& from,
                                const std::string& to);

/// Delete a saved profile. "default" and the active profile cannot be deleted.
ProfileResult delete_profile(const std::filesystem::path& data_dir, const std::string& name);

/// Write a stored (uncompressed) zip with settings, layouts, themes and the active profile's
/// snapshot. Secrets and accounts are never included.
ProfileResult export_profile(const std::filesystem::path& data_dir,
                             const std::filesystem::path& zip_path);

/// What an import zip contains after validation.
struct ImportCheck {
    bool ok = false;
    std::string error;
    std::string profile;            // profile name recorded in the zip
    std::vector<std::string> files; // entry names, sorted
};

/// Validate an import zip without writing anything: settings version, layout versions and
/// theme files. Bad or unknown versions return a clear error.
ImportCheck inspect_profile_zip(const std::filesystem::path& zip_path);

/// Validate and apply an import zip to the data root (settings, layouts, themes and the saved
/// profile snapshot). The active profile name of the current settings is kept. Check
/// inspect_profile_zip and ask the user before calling this.
ProfileResult import_profile(const std::filesystem::path& zip_path,
                             const std::filesystem::path& data_dir);

} // namespace island::core
