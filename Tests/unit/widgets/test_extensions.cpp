#include "island/widgets/extension.hpp"
#include "island/widgets/extension_manager.hpp"
#include "island/widgets/manifest.hpp"

#include "test_util.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

using namespace island::widgets;

namespace {

std::filesystem::path tar_exe() {
    wchar_t system_dir[MAX_PATH]{};
    GetSystemDirectoryW(system_dir, MAX_PATH);
    return std::filesystem::path(system_dir) / "tar.exe";
}

} // namespace

TEST_CASE("extension manager installs, lists, updates and removes a Lua extension",
          "[widgets][extensions]") {
    testutil::TempDir temp("manager");
    const std::filesystem::path extensions = temp.path / "extensions";
    ExtensionManager manager(extensions);
    manager.scan();
    REQUIRE(manager.entries().empty());

    const std::filesystem::path sample = testutil::source_dir() / "Sdk" / "lua" / "clock-sample";
    std::string error;
    REQUIRE(manager.install(sample, error));
    manager.scan();
    REQUIRE(manager.entries().size() == 1);
    const ExtensionInfo& entry = manager.entries()[0];
    REQUIRE(entry.manifest.id == "com.example.lua-clock");
    REQUIRE(entry.error.empty());
    REQUIRE(std::filesystem::exists(extensions / "com.example.lua-clock" / "main.lua"));

    std::string load_error;
    auto runtime = ExtensionRuntime::create(entry.manifest, entry.dir, {}, load_error);
    REQUIRE(runtime != nullptr);
    REQUIRE(runtime->state().title == L"Lua Clock");
    runtime->click();
    REQUIRE(runtime->state().detail == L"1 clicks");
    std::wstring action_error;
    REQUIRE(runtime->run_action("reset", action_error));
    REQUIRE(runtime->state().detail == L"0 clicks");
    runtime.reset();

    // Installing over the same id replaces the folder.
    REQUIRE(manager.install(sample, error));
    manager.scan();
    REQUIRE(manager.entries().size() == 1);

    REQUIRE(manager.remove("com.example.lua-clock", error));
    manager.scan();
    REQUIRE(manager.entries().empty());
    REQUIRE_FALSE(std::filesystem::exists(extensions / "com.example.lua-clock"));
    REQUIRE_FALSE(manager.remove("com.example.lua-clock", error));
}

TEST_CASE("bad manifests are listed with a clear error and never block other extensions",
          "[widgets][extensions]") {
    testutil::TempDir temp("bad");
    const std::filesystem::path extensions = temp.path / "extensions";
    std::string error;
    ExtensionManager manager(extensions);
    REQUIRE(manager.install(testutil::source_dir() / "Sdk" / "lua" / "clock-sample", error));
    testutil::write_text(extensions / "com.test.broken" / "manifest.json",
                         R"({"schemaVersion": 1, "id": "com.test.broken"})");
    std::filesystem::create_directories(extensions / "com.test.nomanifest");
    manager.scan();
    REQUIRE(manager.entries().size() == 3);
    const ExtensionInfo* broken = manager.find("com.test.broken");
    REQUIRE(broken != nullptr);
    REQUIRE(broken->error.find("manifest field 'apiVersion'") != std::string::npos);
    const ExtensionInfo* missing = manager.find("com.test.nomanifest");
    REQUIRE(missing != nullptr);
    REQUIRE(missing->error.find("manifest.json") != std::string::npos);
    const ExtensionInfo* good = manager.find("com.example.lua-clock");
    REQUIRE(good != nullptr);
    REQUIRE(good->error.empty());
    REQUIRE(manager.set_enabled("com.example.lua-clock", true, error));
    REQUIRE(manager.find("com.example.lua-clock")->enabled);
    REQUIRE_FALSE(manager.set_enabled("com.test.absent", true, error));
    REQUIRE(manager.remove("com.test.nomanifest", error));

    // A folder whose manifest is invalid is refused at install time with the field error.
    testutil::write_text(temp.path / "bad-source" / "manifest.json",
                         R"({"schemaVersion": 1, "id": "com.test.badsource", "name": "X",
                             "version": "1.0.0", "apiVersion": 1, "type": "controlPanelWidget",
                             "entry": {"kind": "lua", "file": "../escape.lua"}})");
    REQUIRE_FALSE(manager.install(temp.path / "bad-source", error));
    REQUIRE(error.find("entry.file") != std::string::npos);
}

TEST_CASE("extension manager installs from a zip with the manifest at its root",
          "[widgets][extensions]") {
    testutil::TempDir temp("zip");
    const std::filesystem::path sample = testutil::source_dir() / "Sdk" / "lua" / "clock-sample";
    const std::filesystem::path archive = temp.path / "clock.zip";
    const std::wstring command = L"\"" + tar_exe().wstring() + L"\" -a -c -f \"" +
                                 archive.wstring() + L"\" -C \"" + sample.wstring() + L"\" .";
    REQUIRE(testutil::run_process(command) == 0);
    REQUIRE(std::filesystem::exists(archive));

    ExtensionManager manager(temp.path / "extensions");
    std::string error;
    REQUIRE(manager.install(archive, error));
    manager.scan();
    REQUIRE(manager.entries().size() == 1);
    REQUIRE(manager.entries()[0].manifest.id == "com.example.lua-clock");
    REQUIRE(manager.entries()[0].error.empty());
    REQUIRE(std::filesystem::exists(temp.path / "extensions" / "com.example.lua-clock" / "main.lua"));

    // A zip without a manifest at the root is refused.
    const std::filesystem::path nested = temp.path / "nested.zip";
    const std::wstring nested_command = L"\"" + tar_exe().wstring() + L"\" -a -c -f \"" +
                                        nested.wstring() + L"\" -C \"" +
                                        sample.parent_path().wstring() + L"\" clock-sample";
    REQUIRE(testutil::run_process(nested_command) == 0);
    REQUIRE_FALSE(manager.install(nested, error));
    REQUIRE(error.find("manifest.json") != std::string::npos);
}

TEST_CASE("native sample extension loads through the C ABI and runs actions",
          "[widgets][extensions]") {
    const std::filesystem::path dir = ISLAND_SAMPLE_EXTENSION_DIR;
    const ManifestResult manifest = load_manifest_file(dir / "manifest.json");
    REQUIRE(manifest.ok);
    std::string error;
    auto runtime = ExtensionRuntime::create(manifest.manifest, dir, {}, error);
    INFO(error);
    REQUIRE(runtime != nullptr);
    REQUIRE(runtime->state().title == L"Native Sample");
    REQUIRE(runtime->state().value == L"0");
    REQUIRE(runtime->state().symbol == L"\uE713");
    runtime->click();
    REQUIRE(runtime->state().value == L"1");
    REQUIRE(runtime->state().on);
    runtime->click();
    REQUIRE(runtime->state().value == L"2");
    REQUIRE_FALSE(runtime->state().on);
    std::wstring action_error;
    REQUIRE(runtime->run_action("reset", action_error));
    REQUIRE(runtime->state().value == L"0");
    REQUIRE_FALSE(runtime->run_action("nope", action_error));
    runtime.reset();

    // The built sample folder installs like any other extension.
    testutil::TempDir temp("native");
    ExtensionManager manager(temp.path / "extensions");
    REQUIRE(manager.install(dir, error));
    manager.scan();
    REQUIRE(manager.find("com.example.native-sample") != nullptr);
    REQUIRE(manager.find("com.example.native-sample")->error.empty());
}

TEST_CASE("native plugin with a wrong ABI version is refused", "[widgets][extensions]") {
    testutil::TempDir temp("abi");
    const std::filesystem::path dir = temp.path / "bad-abi";
    std::filesystem::create_directories(dir);
    std::filesystem::copy_file(std::filesystem::path(ISLAND_BAD_ABI_EXTENSION_DIR) / "plugin.dll",
                               dir / "plugin.dll");
    testutil::write_text(dir / "manifest.json", R"({
        "schemaVersion": 1, "id": "com.test.badabi", "name": "Bad ABI", "version": "1.0.0",
        "apiVersion": 1, "type": "controlPanelWidget",
        "entry": {"kind": "native", "file": "plugin.dll", "abi": 1}})");
    const ManifestResult manifest = load_manifest_file(dir / "manifest.json");
    REQUIRE(manifest.ok);
    std::string error;
    auto runtime = ExtensionRuntime::create(manifest.manifest, dir, {}, error);
    REQUIRE(runtime == nullptr);
    REQUIRE(error.find("ABI version 2") != std::string::npos);
}
