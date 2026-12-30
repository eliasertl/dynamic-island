#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace island::widgets {

struct ReleaseAsset {
    std::string name;
    std::string url;
    long long size = 0;
};

/// Latest GitHub release of the app repository.
struct ReleaseInfo {
    bool valid = false;
    std::string tag;
    std::string version; // tag without the leading 'v'
    std::string name;
    std::string body;
    std::string published_at;
    std::vector<ReleaseAsset> assets;
    std::string installer_name; // dynamic-island-Setup-<version>.exe
    std::string installer_url;  // empty when the release has no installer asset
};

/// Parse the GitHub releases/latest JSON. Drafts and prereleases are not valid.
ReleaseInfo parse_release(std::string_view json);

/// Compare two SemVer strings. Returns -1, 0 or 1.
int compare_semver(std::string_view a, std::string_view b);

/// True when the release version is newer than the current version.
bool is_newer(std::string_view release_version, std::string_view current_version);

/// Fetch the latest release over WinHTTP (blocking, worker thread only).
bool fetch_latest_release(ReleaseInfo& out, std::string& error);

/// Stream the installer asset into updates_dir/installer_name. Fails when the release has no
/// installer asset or the file is missing or too small.
bool download_installer(const ReleaseInfo& release, const std::filesystem::path& updates_dir,
                        std::filesystem::path& out_file, std::string& error);

/// %LOCALAPPDATA%\dynamic-island\updates: where downloaded installers are stored.
std::filesystem::path default_updates_dir();

/// Minimal Markdown block for the release notes.
struct MarkdownBlock {
    enum class Kind {
        Heading,
        Bullet,
        Paragraph,
        Code,
    };
    Kind kind = Kind::Paragraph;
    std::wstring text;
    int level = 0;
};

/// Parse minimal Markdown: # headings, - or * bullets, ``` code fences, blank-line paragraphs.
/// Inline ** and ` markers are stripped.
std::vector<MarkdownBlock> parse_markdown(std::string_view markdown);

} // namespace island::widgets
