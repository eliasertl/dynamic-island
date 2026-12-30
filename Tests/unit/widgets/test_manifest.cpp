#include "island/widgets/manifest.hpp"

#include "test_util.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace island::widgets;

namespace {

std::string base_manifest(const std::string& extra = {}) {
    std::string text = R"({
        "schemaVersion": 1,
        "id": "com.example.clock",
        "name": "Clock",
        "version": "1.2.3",
        "apiVersion": 1,
        "type": "controlPanelWidget",
        "entry": {"kind": "lua", "file": "main.lua"})";
    if (!extra.empty()) {
        text += ", " + extra;
    }
    text += "}";
    return text;
}

} // namespace

TEST_CASE("valid manifest parses every field", "[widgets][manifest]") {
    const std::string json = base_manifest(R"(
        "description": "A clock",
        "author": "Tester",
        "sizes": ["small", "medium"],
        "permissions": ["network", "files.extension"],
        "dataSources": [
            {"type": "http", "name": "feed", "url": "https://example.com/feed"},
            {"type": "file", "name": "note", "path": "note.txt"},
            {"type": "cli", "name": "list", "program": "tool.exe", "args": "--list all"}
        ],
        "actions": [{"id": "reset", "title": "Reset", "subtitle": "Clock", "symbol": "clock"}],
        "settings": [{"key": "unit", "label": "Unit", "type": "choice", "default": "c",
                      "options": ["c", "f"]}]
    )");
    const ManifestResult result = parse_manifest(json);
    REQUIRE(result.ok);
    const Manifest& m = result.manifest;
    REQUIRE(m.id == "com.example.clock");
    REQUIRE(m.name == "Clock");
    REQUIRE(m.version == "1.2.3");
    REQUIRE(m.type == ExtensionType::ControlPanelWidget);
    REQUIRE(m.entry.kind == EntryKind::Lua);
    REQUIRE(m.entry.file == "main.lua");
    REQUIRE(m.sizes.size() == 2);
    REQUIRE(m.permissions.size() == 2);
    REQUIRE(m.data_sources.size() == 3);
    REQUIRE(m.data_sources[0].url == "https://example.com/feed");
    REQUIRE(m.data_sources[2].args == "--list all");
    REQUIRE(m.actions.size() == 1);
    REQUIRE(m.actions[0].id == "reset");
    REQUIRE(m.settings.size() == 1);
    REQUIRE(m.settings[0].default_value == "c");
}

TEST_CASE("bad manifests name the field and the problem", "[widgets][manifest]") {
    REQUIRE_FALSE(parse_manifest("not json").ok);
    REQUIRE(parse_manifest("[]").error.find("manifest") != std::string::npos);

    auto expect_error = [](const std::string& json, const std::string& field) {
        const ManifestResult result = parse_manifest(json);
        INFO(result.error);
        REQUIRE_FALSE(result.ok);
        REQUIRE(result.error.rfind("manifest field '" + field + "'", 0) == 0);
    };

    expect_error(R"({"id":"com.a.b","name":"X","version":"1.0.0","apiVersion":1,"type":"controlPanelWidget","entry":{"kind":"lua","file":"m.lua"}})",
                 "schemaVersion");
    expect_error(R"({"schemaVersion":2,"id":"com.a.b","name":"X","version":"1.0.0","apiVersion":1,"type":"controlPanelWidget","entry":{"kind":"lua","file":"m.lua"}})",
                 "schemaVersion");
    expect_error(R"({"schemaVersion":1,"id":"com.a.b","name":"X","version":"1.0.0","type":"controlPanelWidget","entry":{"kind":"lua","file":"m.lua"}})",
                 "apiVersion");
    expect_error(R"({"schemaVersion":1,"id":"com.a.b","name":"X","version":"1.0.0","apiVersion":2,"type":"controlPanelWidget","entry":{"kind":"lua","file":"m.lua"}})",
                 "apiVersion");
    expect_error(R"({"schemaVersion":1,"name":"X","version":"1.0.0","apiVersion":1,"type":"controlPanelWidget","entry":{"kind":"lua","file":"m.lua"}})",
                 "id");
    expect_error(R"({"schemaVersion":1,"id":"nodots","name":"X","version":"1.0.0","apiVersion":1,"type":"controlPanelWidget","entry":{"kind":"lua","file":"m.lua"}})",
                 "id");
    expect_error(R"({"schemaVersion":1,"id":"com.a..b","name":"X","version":"1.0.0","apiVersion":1,"type":"controlPanelWidget","entry":{"kind":"lua","file":"m.lua"}})",
                 "id");
    expect_error(R"({"schemaVersion":1,"id":"com.a.b","version":"1.0.0","apiVersion":1,"type":"controlPanelWidget","entry":{"kind":"lua","file":"m.lua"}})",
                 "name");
    expect_error(R"({"schemaVersion":1,"id":"com.a.b","name":"X","version":"1.0","apiVersion":1,"type":"controlPanelWidget","entry":{"kind":"lua","file":"m.lua"}})",
                 "version");
    expect_error(R"({"schemaVersion":1,"id":"com.a.b","name":"X","version":"1.0.0","apiVersion":1,"type":"gadget","entry":{"kind":"lua","file":"m.lua"}})",
                 "type");
    expect_error(R"({"schemaVersion":1,"id":"com.a.b","name":"X","version":"1.0.0","apiVersion":1,"type":"controlPanelWidget","entry":{"kind":"exe","file":"m.lua"}})",
                 "entry.kind");
    expect_error(R"({"schemaVersion":1,"id":"com.a.b","name":"X","version":"1.0.0","apiVersion":1,"type":"controlPanelWidget","entry":{"kind":"lua"}})",
                 "entry.file");
    expect_error(R"({"schemaVersion":1,"id":"com.a.b","name":"X","version":"1.0.0","apiVersion":1,"type":"controlPanelWidget","entry":{"kind":"lua","file":"../escape.lua"}})",
                 "entry.file");
    expect_error(R"({"schemaVersion":1,"id":"com.a.b","name":"X","version":"1.0.0","apiVersion":1,"type":"controlPanelWidget","entry":{"kind":"lua","file":"/abs.lua"}})",
                 "entry.file");
    expect_error(R"({"schemaVersion":1,"id":"com.a.b","name":"X","version":"1.0.0","apiVersion":1,"type":"controlPanelWidget","entry":{"kind":"native","file":"plugin.dll","abi":2}})",
                 "entry.abi");
    expect_error(base_manifest(R"("sizes":["huge"])"), "sizes");
    expect_error(base_manifest(R"("permissions":["root"])"), "permissions");
    expect_error(base_manifest(R"("dataSources":[{"type":"http","name":"feed","url":"ftp://x"}])"),
                 "dataSources.url");
    expect_error(base_manifest(R"("dataSources":[{"type":"cli","name":"x","program":"tool.exe","args":"a | b"}])"),
                 "dataSources.args");
    expect_error(base_manifest(R"("dataSources":[{"type":"file","name":"x","path":"../secret.txt"}])"),
                 "dataSources.path");
    expect_error(base_manifest(R"("dataSources":[{"type":"mail","name":"x"}])"),
                 "dataSources.type");
    expect_error(base_manifest(R"("actions":[{"id":"a","title":"A"},{"id":"a","title":"B"}])"),
                 "actions.id");
    expect_error(base_manifest(R"("settings":[{"key":"u","label":"U","type":"choice","default":"z","options":["a","b"]}])"),
                 "settings.default");
}

TEST_CASE("manifest file errors start with the file name", "[widgets][manifest]") {
    testutil::TempDir temp("manifest_file");
    const auto bad = temp.path / "manifest.json";
    testutil::write_text(bad, "{ broken");
    const ManifestResult result = load_manifest_file(bad);
    REQUIRE_FALSE(result.ok);
    REQUIRE(result.error.rfind("manifest.json: ", 0) == 0);

    const ManifestResult missing = load_manifest_file(temp.path / "nope.json");
    REQUIRE_FALSE(missing.ok);
    REQUIRE(missing.error.rfind("nope.json: ", 0) == 0);
}

TEST_CASE("shipped sample manifests are valid", "[widgets][manifest]") {
    const auto sdk = testutil::source_dir() / "Sdk";
    const ManifestResult lua = load_manifest_file(sdk / "lua" / "clock-sample" / "manifest.json");
    REQUIRE(lua.ok);
    REQUIRE(lua.manifest.entry.kind == EntryKind::Lua);
    const ManifestResult native = load_manifest_file(sdk / "cpp" / "sample-extension" / "manifest.json");
    REQUIRE(native.ok);
    REQUIRE(native.manifest.entry.kind == EntryKind::Native);
    REQUIRE(native.manifest.entry.abi == 1);
}

TEST_CASE("semver and id validation", "[widgets][manifest]") {
    REQUIRE(semver_valid("1.2.3"));
    REQUIRE(semver_valid("0.1.0-beta.1+build.5"));
    REQUIRE_FALSE(semver_valid("1.2"));
    REQUIRE_FALSE(semver_valid("v1.2.3"));
    REQUIRE_FALSE(semver_valid("01.2.3"));
    REQUIRE(valid_extension_id("com.example.clock"));
    REQUIRE_FALSE(valid_extension_id("com/example"));
    REQUIRE_FALSE(valid_extension_id("com..x"));
    REQUIRE(safe_relative_path("assets/icon.png"));
    REQUIRE_FALSE(safe_relative_path("../x"));
    REQUIRE_FALSE(safe_relative_path("C:/x"));
    REQUIRE_FALSE(safe_relative_path("a\\..\\b"));
}
