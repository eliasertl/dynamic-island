#include "island/widgets/updates.hpp"

#include "test_util.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace island::widgets;

namespace {

const char* kReleaseJson = R"({
  "tag_name": "v0.5.0",
  "name": "dynamic-island 0.5.0",
  "body": "# What is new\n- Installer\n- **Desktop** widgets\n\nSee `Docs/Releases.md`.",
  "published_at": "2026-12-30T10:00:00Z",
  "draft": false,
  "prerelease": false,
  "assets": [
    {"name": "dynamic-island-0.5.0-win-x64.zip", "browser_download_url": "https://example.com/portable.zip", "size": 1234},
    {"name": "dynamic-island-Setup-0.5.0.exe", "browser_download_url": "https://example.com/setup.exe", "size": 5678}
  ]
})";

} // namespace

TEST_CASE("release parsing selects the exact installer asset", "[widgets][updates]") {
    const ReleaseInfo release = parse_release(kReleaseJson);
    REQUIRE(release.valid);
    REQUIRE(release.tag == "v0.5.0");
    REQUIRE(release.version == "0.5.0");
    REQUIRE(release.installer_name == "dynamic-island-Setup-0.5.0.exe");
    REQUIRE(release.installer_url == "https://example.com/setup.exe");
    REQUIRE(release.assets.size() == 2);
    REQUIRE(release.published_at == "2026-12-30T10:00:00Z");

    const ReleaseInfo portable_only = parse_release(R"({
        "tag_name": "v0.1.4",
        "assets": [{"name": "dynamic-island-0.1.4-win-x64.zip", "browser_download_url": "https://example.com/p.zip"}]
    })");
    REQUIRE(portable_only.valid);
    REQUIRE(portable_only.installer_name == "dynamic-island-Setup-0.1.4.exe");
    REQUIRE(portable_only.installer_url.empty());

    // A folder-style asset named like the installer but pointing elsewhere is still the exact name.
    const ReleaseInfo wrong_version = parse_release(R"({
        "tag_name": "v0.5.0",
        "assets": [{"name": "dynamic-island-Setup-0.4.0.exe", "browser_download_url": "https://example.com/old.exe"}]
    })");
    REQUIRE(wrong_version.valid);
    REQUIRE(wrong_version.installer_url.empty());

    REQUIRE_FALSE(parse_release("not json").valid);
    REQUIRE_FALSE(parse_release(R"({"tag_name": "v0.5.0", "draft": true})").valid);
    REQUIRE_FALSE(parse_release(R"({"tag_name": "v0.5.0", "prerelease": true})").valid);
    REQUIRE_FALSE(parse_release(R"({"tag_name": "nightly"})").valid);
}

TEST_CASE("semver comparison decides whether an update is newer", "[widgets][updates]") {
    REQUIRE(compare_semver("0.1.4", "0.1.3") == 1);
    REQUIRE(compare_semver("0.1.3", "0.1.4") == -1);
    REQUIRE(compare_semver("v0.2.0", "0.2.0") == 0);
    REQUIRE(compare_semver("1.0.0", "0.9.9") == 1);
    REQUIRE(is_newer("0.2.0", "0.1.4"));
    REQUIRE_FALSE(is_newer("0.1.4", "0.1.4"));
    REQUIRE_FALSE(is_newer("0.1.3", "0.1.4"));
}

TEST_CASE("downloading without an installer asset fails clearly", "[widgets][updates]") {
    ReleaseInfo release = parse_release(R"({"tag_name": "v0.1.4", "assets": []})");
    testutil::TempDir temp("updates");
    std::filesystem::path file;
    std::string error;
    REQUIRE_FALSE(download_installer(release, temp.path, file, error));
    REQUIRE(error.find("No installer is available") != std::string::npos);
}

TEST_CASE("markdown notes parse into heading, bullet, paragraph and code blocks",
          "[widgets][updates]") {
    const std::vector<MarkdownBlock> blocks =
        parse_markdown("# Title\r\n\r\n- first **bold** item\r\n* second `code` item\r\n"
                       "plain line one\nplain line two\n\n```\ncode line\n```\n");
    REQUIRE(blocks.size() == 5);
    REQUIRE(blocks[0].kind == MarkdownBlock::Kind::Heading);
    REQUIRE(blocks[0].level == 1);
    REQUIRE(blocks[0].text == L"Title");
    REQUIRE(blocks[1].kind == MarkdownBlock::Kind::Bullet);
    REQUIRE(blocks[1].text == L"first bold item");
    REQUIRE(blocks[2].kind == MarkdownBlock::Kind::Bullet);
    REQUIRE(blocks[2].text == L"second code item");
    REQUIRE(blocks[3].kind == MarkdownBlock::Kind::Paragraph);
    REQUIRE(blocks[3].text == L"plain line one plain line two");
    REQUIRE(blocks[4].kind == MarkdownBlock::Kind::Code);
    REQUIRE(blocks[4].text == L"code line");
    REQUIRE(parse_markdown("").empty());
}
