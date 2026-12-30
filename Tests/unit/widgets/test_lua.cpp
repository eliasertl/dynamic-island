#include "island/widgets/extension.hpp"
#include "island/widgets/manifest.hpp"

#include "test_util.hpp"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <filesystem>
#include <memory>
#include <string>

using namespace island::widgets;

namespace {

std::unique_ptr<ExtensionRuntime> make_lua(const std::filesystem::path& dir,
                                           const std::string& manifest_extra,
                                           const std::string& script,
                                           ExtensionRuntime::Notify notify = {},
                                           std::string* error_out = nullptr) {
    std::filesystem::create_directories(dir);
    std::string json = R"({
        "schemaVersion": 1,
        "id": "com.test.lua",
        "name": "Test Widget",
        "version": "1.0.0",
        "apiVersion": 1,
        "type": "controlPanelWidget",
        "entry": {"kind": "lua", "file": "main.lua"})";
    if (!manifest_extra.empty()) {
        json += ", " + manifest_extra;
    }
    json += "}";
    testutil::write_text(dir / "manifest.json", json);
    testutil::write_text(dir / "main.lua", script);
    const ManifestResult manifest = load_manifest_file(dir / "manifest.json");
    REQUIRE(manifest.ok);
    std::string error;
    std::unique_ptr<ExtensionRuntime> runtime =
        ExtensionRuntime::create(manifest.manifest, dir, std::move(notify), error);
    if (error_out != nullptr) {
        *error_out = error;
    }
    return runtime;
}

bool contains(const std::wstring& text, const std::wstring& needle) {
    return text.find(needle) != std::wstring::npos;
}

} // namespace

TEST_CASE("Lua sandbox hides escape routes and exposes only the host table", "[widgets][lua]") {
    testutil::TempDir temp("sandbox");
    const std::string script = R"(
        local hidden = (os == nil) and (io == nil) and (package == nil) and (debug == nil)
            and (coroutine == nil) and (load == nil) and (dofile == nil) and (loadfile == nil)
            and (require == nil) and (string.dump == nil)
        local api = (type(island) == "table") and (type(island.set) == "function")
            and (type(island.log) == "function") and (type(island.data) == "function")
            and (type(island.clock) == "function") and (island.clock():match('^%d%d:%d%d$') ~= nil)
        island.set({ title = "Sandbox", value = tostring(hidden) .. ":" .. tostring(api), symbol = "clock" })
    )";
    auto runtime = make_lua(temp.path / "ext", "", script);
    REQUIRE(runtime != nullptr);
    const WidgetState state = runtime->state();
    REQUIRE(state.title == L"Sandbox");
    REQUIRE(state.value == L"true:true");
    REQUIRE(state.symbol == L"\uE823");
    REQUIRE(state.error.empty());
}

TEST_CASE("Lua instruction limit stops loops and disables the script after repeats", "[widgets][lua]") {
    testutil::TempDir temp("limits");
    auto runtime = make_lua(temp.path / "ext", "",
                            "function click()\n  while true do end\nend\n");
    REQUIRE(runtime != nullptr);
    runtime->click();
    REQUIRE(contains(runtime->state().error, L"instruction limit exceeded"));
    REQUIRE_FALSE(contains(runtime->state().error, L"disabled"));
    runtime->click();
    runtime->click();
    REQUIRE(contains(runtime->state().error, L"disabled"));
}

TEST_CASE("Lua memory limit and script errors become the widget error state", "[widgets][lua]") {
    testutil::TempDir temp("memory");
    auto memory = make_lua(temp.path / "mem", "",
                           "island.set({ value = string.rep('x', 20 * 1024 * 1024) })\n");
    REQUIRE(memory != nullptr);
    REQUIRE(contains(memory->state().error, L"memory limit exceeded"));

    auto broken = make_lua(temp.path / "err", "", "error('boom')\n");
    REQUIRE(broken != nullptr);
    REQUIRE(contains(broken->state().error, L"script error"));
    REQUIRE(contains(broken->state().error, L"boom"));
}

TEST_CASE("Lua click, slider and global state update the widget", "[widgets][lua]") {
    testutil::TempDir temp("events");
    const std::string script = R"(
        local n = 0
        function click()
            n = n + 1
            value = "clicked " .. n
        end
        function slider(v)
            slider = v
        end
    )";
    auto runtime = make_lua(temp.path / "ext", "", script);
    REQUIRE(runtime != nullptr);
    REQUIRE(runtime->state().value.empty());
    runtime->click();
    REQUIRE(runtime->state().value == L"clicked 1");
    runtime->click();
    REQUIRE(runtime->state().value == L"clicked 2");
    runtime->set_slider(0.25);
    REQUIRE(runtime->state().has_slider);
    REQUIRE(runtime->state().slider == 0.25);
}

TEST_CASE("Lua data sources need permissions and deliver results through poll", "[widgets][lua]") {
    testutil::TempDir temp("data");
    const std::string script = R"(
        function refresh()
            island.set({ value = island.data("note"), detail = island.error("note") })
        end
    )";
    const std::string source = R"("permissions": ["files.extension"],
        "dataSources": [{"type": "file", "name": "note", "path": "note.txt"}])";
    testutil::write_text(temp.path / "allowed" / "note.txt", "hello source");
    std::atomic<bool> notified{false};
    auto allowed = make_lua(temp.path / "allowed", source, script,
                            [&notified] { notified.store(true); });
    REQUIRE(allowed != nullptr);
    allowed->refresh();
    REQUIRE(testutil::wait_flag(notified));
    allowed->poll();
    REQUIRE(allowed->state().value == L"hello source");
    REQUIRE(allowed->state().detail.empty());

    testutil::write_text(temp.path / "denied" / "note.txt", "hello source");
    std::atomic<bool> notified_denied{false};
    auto denied = make_lua(temp.path / "denied",
                           R"("dataSources": [{"type": "file", "name": "note", "path": "note.txt"}])",
                           script, [&notified_denied] { notified_denied.store(true); });
    REQUIRE(denied != nullptr);
    denied->refresh();
    REQUIRE(testutil::wait_flag(notified_denied));
    denied->poll();
    REQUIRE(denied->state().value.empty());
    REQUIRE(contains(denied->state().detail, L"files.extension"));
    REQUIRE(contains(denied->state().detail, L"not granted"));

    // Revoking a declared permission makes the next fetch fail the same way.
    allowed->set_permission("files.extension", false);
    REQUIRE_FALSE(allowed->has_permission("files.extension"));
    notified.store(false);
    allowed->refresh();
    REQUIRE(testutil::wait_flag(notified));
    allowed->poll();
    REQUIRE(contains(allowed->state().detail, L"not granted"));
}

TEST_CASE("Lua actions run declared ids only", "[widgets][lua]") {
    testutil::TempDir temp("actions");
    auto runtime = make_lua(
        temp.path / "ext",
        R"("actions": [{"id": "reset", "title": "Reset"}])",
        "function action(id)\n  if id == 'reset' then island.set({ value = 'reset done' }) end\nend\n");
    REQUIRE(runtime != nullptr);
    std::wstring error;
    REQUIRE(runtime->run_action("reset", error));
    REQUIRE(runtime->state().value == L"reset done");
    REQUIRE_FALSE(runtime->run_action("missing", error));
    REQUIRE_FALSE(error.empty());
    REQUIRE(runtime->state().actions.size() == 1);
}

TEST_CASE("missing Lua entry file is refused", "[widgets][lua]") {
    testutil::TempDir temp("missing");
    const std::filesystem::path dir = temp.path / "ext";
    std::filesystem::create_directories(dir);
    testutil::write_text(dir / "manifest.json", R"({
        "schemaVersion": 1, "id": "com.test.lua", "name": "Test", "version": "1.0.0",
        "apiVersion": 1, "type": "controlPanelWidget",
        "entry": {"kind": "lua", "file": "main.lua"}})");
    const ManifestResult manifest = load_manifest_file(dir / "manifest.json");
    REQUIRE(manifest.ok);
    std::string error;
    auto runtime = ExtensionRuntime::create(manifest.manifest, dir, {}, error);
    REQUIRE(runtime == nullptr);
    REQUIRE(error.find("main.lua") != std::string::npos);
}
