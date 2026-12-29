#include "island/launcher/trigger.hpp"

#include <catch2/catch_test_macros.hpp>
#include <windows.h>

using namespace island::launcher;

namespace {

constexpr std::uint32_t kLWin = 0x5B;
constexpr std::uint32_t kRWin = 0x5C;

} // namespace

TEST_CASE("trigger text parses and formats canonically", "[launcher][trigger]") {
    const auto win = parse_trigger(L"Win");
    REQUIRE(win.has_value());
    REQUIRE(win->win);
    REQUIRE(win->key == 0);
    REQUIRE(format_trigger(*win) == L"Win");

    const auto ctrl_space = parse_trigger(L"ctrl + space");
    REQUIRE(ctrl_space.has_value());
    REQUIRE(ctrl_space->ctrl);
    REQUIRE_FALSE(ctrl_space->win);
    REQUIRE(ctrl_space->key == VK_SPACE);
    REQUIRE(format_trigger(*ctrl_space) == L"Ctrl+Space");

    const auto alt_k = parse_trigger(L"Alt+Shift+k");
    REQUIRE(alt_k.has_value());
    REQUIRE(format_trigger(*alt_k) == L"Alt+Shift+K");

    REQUIRE_FALSE(parse_trigger(L"").has_value());
    REQUIRE_FALSE(parse_trigger(L"Ctrl").has_value());
    // A bare character key would fire on every typed letter; only function keys are safe.
    REQUIRE_FALSE(parse_trigger(L"A").has_value());
    REQUIRE(parse_trigger(L"F9").has_value());
    REQUIRE(format_trigger(*parse_trigger(L"F9")) == L"F9");
    REQUIRE_FALSE(parse_trigger(L"Win+NoSuchKey").has_value());
    REQUIRE_FALSE(parse_trigger(L"Space+Ctrl").has_value());
}

TEST_CASE("tap of Win opens the launcher and combinations pass through", "[launcher][trigger]") {
    // A pure tap opens on key-up and suppresses only that key-up.
    TapDetector tap;
    tap.on_key_down(kLWin, 100);
    const TapDecision opened = tap.on_key_up(kLWin, 220);
    REQUIRE(opened.open);
    REQUIRE(opened.suppress);

    // Right Win works too.
    TapDetector right;
    right.on_key_down(kRWin, 0);
    REQUIRE(right.on_key_up(kRWin, 80).open);

    // Win+E: another key while Win is down marks a combination. Nothing opens, nothing is
    // swallowed.
    TapDetector combo;
    combo.on_key_down(kLWin, 0);
    combo.on_key_down('E', 30);
    const TapDecision e_up = combo.on_key_up('E', 60);
    REQUIRE_FALSE(e_up.open);
    REQUIRE_FALSE(e_up.suppress);
    const TapDecision win_up = combo.on_key_up(kLWin, 90);
    REQUIRE_FALSE(win_up.open);
    REQUIRE_FALSE(win_up.suppress);

    // Ctrl+Win is a combination too.
    TapDetector ctrl_win;
    ctrl_win.on_key_down(VK_LCONTROL, 0);
    ctrl_win.on_key_down(kLWin, 10);
    REQUIRE_FALSE(ctrl_win.on_key_up(kLWin, 40).open);
    ctrl_win.on_key_up(VK_LCONTROL, 50);

    // Holding the key longer than the tap window does not open.
    TapDetector slow;
    slow.on_key_down(kLWin, 0);
    const TapDecision late = slow.on_key_up(kLWin, 700);
    REQUIRE_FALSE(late.open);
    REQUIRE_FALSE(late.suppress);

    // Key repeat while Win is held does not reset the tap.
    TapDetector repeat;
    repeat.on_key_down(kLWin, 0);
    repeat.on_key_down(kLWin, 100);
    REQUIRE(repeat.on_key_up(kLWin, 250).open);
}

TEST_CASE("rebound combos open only with their exact modifiers", "[launcher][trigger]") {
    const auto combo = parse_trigger(L"Ctrl+Space");
    REQUIRE(combo.has_value());
    TapDetector detector(*combo);
    detector.on_key_down(VK_LCONTROL, 0);
    detector.on_key_down(VK_SPACE, 20);
    const TapDecision opened = detector.on_key_up(VK_SPACE, 80);
    REQUIRE(opened.open);
    REQUIRE_FALSE(opened.suppress); // combinations are observed, never swallowed
    detector.on_key_up(VK_LCONTROL, 90);

    // An extra modifier blocks the combo.
    TapDetector extra(*combo);
    extra.on_key_down(VK_LCONTROL, 0);
    extra.on_key_down(VK_LSHIFT, 5);
    extra.on_key_down(VK_SPACE, 10);
    REQUIRE_FALSE(extra.on_key_up(VK_SPACE, 40).open);

    // Releasing Ctrl before Space marks the input as interrupted.
    TapDetector released(*combo);
    released.on_key_down(VK_LCONTROL, 0);
    released.on_key_down(VK_SPACE, 10);
    released.on_key_up(VK_LCONTROL, 20);
    REQUIRE_FALSE(released.on_key_up(VK_SPACE, 30).open);

    // Rebind to Alt+K: the old combo stops working, the new one opens.
    const auto alt_k = parse_trigger(L"Alt+K");
    REQUIRE(alt_k.has_value());
    detector.set_combo(*alt_k);
    detector.on_key_down(VK_LCONTROL, 0);
    detector.on_key_down(VK_SPACE, 10);
    REQUIRE_FALSE(detector.on_key_up(VK_SPACE, 30).open);
    detector.on_key_up(VK_LCONTROL, 40);
    detector.on_key_down(VK_LMENU, 100);
    detector.on_key_down('K', 110);
    const TapDecision rebound = detector.on_key_up('K', 150);
    REQUIRE(rebound.open);
    REQUIRE_FALSE(rebound.suppress);
    detector.on_key_up(VK_LMENU, 160);
}
