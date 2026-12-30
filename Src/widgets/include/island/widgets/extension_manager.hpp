#pragma once

#include "island/widgets/extension.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace island::widgets {

/// Installed extensions under %APPDATA%\dynamic-island\extensions\<id>\.
/// A folder or zip with a manifest at its root installs to extensions_dir/<id>/.
class ExtensionManager {
public:
    explicit ExtensionManager(std::filesystem::path extensions_dir);

    /// Re-read the extensions folder. Bad manifests are listed with their error.
    void scan();
    const std::vector<ExtensionInfo>& entries() const {
        return entries_;
    }

    /// Install from a folder or a .zip with manifest.json at the root. Validates the manifest
    /// first and never runs from the zip. Installing over the same id replaces the folder.
    bool install(const std::filesystem::path& source, std::string& error);

    /// Delete an installed extension folder.
    bool remove(const std::string& id, std::string& error);

    /// Mark an extension enabled or disabled in the scanned list.
    bool set_enabled(const std::string& id, bool enabled, std::string& error);

    const ExtensionInfo* find(const std::string& id) const;

private:
    std::filesystem::path extensions_dir_;
    std::vector<ExtensionInfo> entries_;
};

} // namespace island::widgets
