#include <island/core/config.hpp>
#include <island/core/layout.hpp>
#include <island/core/profiles.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

using namespace island::core;

namespace {

std::filesystem::path fresh_dir(const std::string& name) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / name;
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    return dir;
}

void seed_data(const std::filesystem::path& dir, const std::string& theme) {
    Settings settings;
    settings.theme = theme;
    std::string error;
    REQUIRE(save_settings(dir / "settings.json", settings, error));
    REQUIRE(
        save_layout_file(dir / "layouts" / "island.json", default_layout(AppMode::Island), error));
}

std::string live_theme(const std::filesystem::path& dir) {
    Settings settings;
    std::string error;
    REQUIRE(load_settings(dir / "settings.json", settings, error));
    return settings.theme;
}

} // namespace

TEST_CASE("profile names accept plain names and reject paths", "[core][profiles]") {
    REQUIRE(valid_profile_name("Work"));
    REQUIRE(valid_profile_name("my-profile_1"));
    REQUIRE(valid_profile_name("Gaming PC"));
    REQUIRE_FALSE(valid_profile_name(""));
    REQUIRE_FALSE(valid_profile_name("a/b"));
    REQUIRE_FALSE(valid_profile_name("a\\b"));
    REQUIRE_FALSE(valid_profile_name(".."));
    REQUIRE_FALSE(valid_profile_name("."));
    REQUIRE_FALSE(valid_profile_name(std::string(41, 'x')));
}

TEST_CASE("profiles snapshot, switch, rename, duplicate and delete", "[core][profiles]") {
    const std::filesystem::path dir = fresh_dir("island_test_profiles_lifecycle");
    seed_data(dir, "one");
    REQUIRE(list_profiles(dir) == std::vector<std::string>{"default"});

    REQUIRE(create_profile(dir, "Work").ok);
    REQUIRE(create_profile(dir, "Work").ok == false); // already exists
    REQUIRE(create_profile(dir, "bad/name").ok == false);
    REQUIRE(list_profiles(dir) == std::vector<std::string>{"default", "Work"});

    // Live changes after the snapshot stay with the default profile.
    seed_data(dir, "two");
    REQUIRE(live_theme(dir) == "two");

    REQUIRE(switch_profile(dir, "Work").ok);
    REQUIRE(live_theme(dir) == "one");
    {
        Settings settings;
        std::string error;
        REQUIRE(load_settings(dir / "settings.json", settings, error));
        REQUIRE(settings.active_profile == "Work");
    }
    REQUIRE(switch_profile(dir, "default").ok);
    REQUIRE(live_theme(dir) == "two");

    REQUIRE(rename_profile(dir, "default", "Other").ok == false);
    REQUIRE(rename_profile(dir, "Work", "Office").ok);
    REQUIRE(list_profiles(dir) == std::vector<std::string>{"default", "Office"});

    REQUIRE(duplicate_profile(dir, "Office", "Office Copy").ok);
    REQUIRE(duplicate_profile(dir, "Office", "Office Copy").ok == false);
    REQUIRE(list_profiles(dir) == std::vector<std::string>{"default", "Office", "Office Copy"});

    REQUIRE(delete_profile(dir, "default").ok == false);
    REQUIRE(delete_profile(dir, "Office Copy").ok);
    REQUIRE(list_profiles(dir) == std::vector<std::string>{"default", "Office"});

    // The active profile cannot be deleted.
    REQUIRE(switch_profile(dir, "Office").ok);
    REQUIRE(delete_profile(dir, "Office").ok == false);
}

TEST_CASE("profile export and import write and restore a zip without secrets", "[core][profiles]") {
    const std::filesystem::path source = fresh_dir("island_test_profiles_export");
    seed_data(source, "exported");
    const std::filesystem::path zip = source.parent_path() / "island_test_profile.zip";
    std::error_code ec;
    std::filesystem::remove(zip, ec);

    REQUIRE(export_profile(source, zip).ok);
    REQUIRE(std::filesystem::exists(zip));

    const ImportCheck check = inspect_profile_zip(zip);
    REQUIRE(check.ok);
    REQUIRE(check.profile == "default");
    REQUIRE(check.files.size() >= 2);
    for (const std::string& name : check.files) {
        INFO("zip entry: " << name);
        REQUIRE(name.find("secret") == std::string::npos);
        REQUIRE(name.find("account") == std::string::npos);
        REQUIRE(name.find("token") == std::string::npos);
    }

    const std::filesystem::path target = fresh_dir("island_test_profiles_import");
    Settings mine;
    mine.active_profile = "Mine";
    std::string error;
    REQUIRE(save_settings(target / "settings.json", mine, error));

    REQUIRE(import_profile(zip, target).ok);
    REQUIRE(live_theme(target) == "exported");
    REQUIRE(std::filesystem::exists(target / "layouts" / "island.json"));
    {
        Settings settings;
        REQUIRE(load_settings(target / "settings.json", settings, error));
        REQUIRE(settings.active_profile == "Mine"); // the local active profile is kept
    }

    // A file that is not a zip is rejected with an error.
    const std::filesystem::path broken = source.parent_path() / "island_test_profile_broken.zip";
    {
        std::FILE* file = nullptr;
        REQUIRE(_wfopen_s(&file, broken.c_str(), L"wb") == 0);
        REQUIRE(file != nullptr);
        std::fputs("not a zip", file);
        std::fclose(file);
    }
    REQUIRE(inspect_profile_zip(broken).ok == false);
    REQUIRE(import_profile(broken, target).ok == false);

    std::filesystem::remove_all(source, ec);
    std::filesystem::remove_all(target, ec);
    std::filesystem::remove(zip, ec);
    std::filesystem::remove(broken, ec);
}
