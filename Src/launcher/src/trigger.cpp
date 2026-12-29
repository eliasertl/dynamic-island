#include "island/launcher/trigger.hpp"

#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <vector>

namespace island::launcher {
namespace {

constexpr std::uint32_t kVkLWin = 0x5B;
constexpr std::uint32_t kVkRWin = 0x5C;

std::wstring lower(std::wstring_view text) {
    std::wstring out(text);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
    return out;
}

bool is_win_vk(std::uint32_t vk) {
    return vk == kVkLWin || vk == kVkRWin;
}

bool is_modifier_vk(std::uint32_t vk) {
    switch (vk) {
    case VK_LCONTROL:
    case VK_RCONTROL:
    case VK_CONTROL:
    case VK_LMENU:
    case VK_RMENU:
    case VK_MENU:
    case VK_LSHIFT:
    case VK_RSHIFT:
    case VK_SHIFT:
    case kVkLWin:
    case kVkRWin:
        return true;
    default:
        return false;
    }
}

std::optional<std::uint32_t> key_from_name(const std::wstring& name) {
    static const struct {
        const wchar_t* name;
        std::uint32_t vk;
    } kNames[] = {
        {L"space", VK_SPACE},       {L"enter", VK_RETURN},  {L"return", VK_RETURN},
        {L"tab", VK_TAB},           {L"escape", VK_ESCAPE}, {L"esc", VK_ESCAPE},
        {L"backspace", VK_BACK},    {L"delete", VK_DELETE}, {L"del", VK_DELETE},
        {L"insert", VK_INSERT},     {L"home", VK_HOME},     {L"end", VK_END},
        {L"pageup", VK_PRIOR},      {L"pagedown", VK_NEXT}, {L"up", VK_UP},
        {L"down", VK_DOWN},         {L"left", VK_LEFT},     {L"right", VK_RIGHT},
        {L"capslock", VK_CAPITAL},  {L"pause", VK_PAUSE},   {L"printscreen", VK_SNAPSHOT},
        {L"scrolllock", VK_SCROLL}, {L"`", VK_OEM_3},       {L"backtick", VK_OEM_3},
    };
    for (const auto& entry : kNames) {
        if (name == entry.name) {
            return entry.vk;
        }
    }
    if (name.size() == 1) {
        const wchar_t c = name[0];
        if (c >= L'a' && c <= L'z') {
            return static_cast<std::uint32_t>(L'A' + (c - L'a'));
        }
        if (c >= L'0' && c <= L'9') {
            return static_cast<std::uint32_t>(c);
        }
    }
    if (name.size() >= 2 && name.size() <= 3 && name[0] == L'f' && iswdigit(name[1])) {
        int number = 0;
        for (std::size_t i = 1; i < name.size(); ++i) {
            if (!iswdigit(name[i])) {
                return std::nullopt;
            }
            number = number * 10 + (name[i] - L'0');
        }
        if (number >= 1 && number <= 24) {
            return static_cast<std::uint32_t>(VK_F1 + number - 1);
        }
    }
    return std::nullopt;
}

std::optional<std::wstring> name_from_key(std::uint32_t vk) {
    switch (vk) {
    case VK_SPACE:
        return L"Space";
    case VK_RETURN:
        return L"Enter";
    case VK_TAB:
        return L"Tab";
    case VK_ESCAPE:
        return L"Escape";
    case VK_BACK:
        return L"Backspace";
    case VK_DELETE:
        return L"Delete";
    case VK_INSERT:
        return L"Insert";
    case VK_HOME:
        return L"Home";
    case VK_END:
        return L"End";
    case VK_PRIOR:
        return L"PageUp";
    case VK_NEXT:
        return L"PageDown";
    case VK_UP:
        return L"Up";
    case VK_DOWN:
        return L"Down";
    case VK_LEFT:
        return L"Left";
    case VK_RIGHT:
        return L"Right";
    case VK_CAPITAL:
        return L"CapsLock";
    case VK_OEM_3:
        return L"`";
    default:
        break;
    }
    if (vk >= 'A' && vk <= 'Z') {
        return std::wstring(1, static_cast<wchar_t>(vk));
    }
    if (vk >= '0' && vk <= '9') {
        return std::wstring(1, static_cast<wchar_t>(vk));
    }
    if (vk >= VK_F1 && vk <= VK_F24) {
        return L"F" + std::to_wstring(vk - VK_F1 + 1);
    }
    return std::nullopt;
}

} // namespace

std::optional<TriggerCombo> parse_trigger(std::wstring_view text) {
    TriggerCombo combo;
    combo.win = false;
    bool saw_modifier = false;
    bool saw_key = false;

    std::size_t start = 0;
    auto next_token = [&]() -> std::optional<std::wstring> {
        while (start < text.size() && iswspace(text[start])) {
            ++start;
        }
        if (start >= text.size()) {
            return std::nullopt;
        }
        const std::size_t plus = text.find(L'+', start);
        const std::size_t end = plus == std::wstring_view::npos ? text.size() : plus;
        std::wstring token(text.substr(start, end - start));
        while (!token.empty() && iswspace(token.back())) {
            token.pop_back();
        }
        start = plus == std::wstring_view::npos ? text.size() : plus + 1;
        return lower(token);
    };

    while (const auto token = next_token()) {
        if (token->empty()) {
            return std::nullopt;
        }
        if (saw_key) {
            return std::nullopt; // garbage after the key
        }
        bool modifier = true;
        if (*token == L"ctrl" || *token == L"control") {
            combo.ctrl = true;
        } else if (*token == L"alt") {
            combo.alt = true;
        } else if (*token == L"shift") {
            combo.shift = true;
        } else if (*token == L"win" || *token == L"windows") {
            combo.win = true;
        } else {
            modifier = false;
        }
        if (modifier) {
            saw_modifier = true;
            continue;
        }
        const auto vk = key_from_name(*token);
        if (!vk) {
            return std::nullopt;
        }
        combo.key = *vk;
        saw_key = true;
    }

    if (!saw_modifier && !saw_key) {
        return std::nullopt;
    }
    if (!saw_key) {
        // A pure modifier trigger is only supported for the Windows key alone.
        if (combo.ctrl || combo.alt || combo.shift || !combo.win) {
            return std::nullopt;
        }
    } else if (!saw_modifier) {
        // A bare character key would fire on every typed letter; allow only function keys.
        if (combo.key < VK_F1 || combo.key > VK_F24) {
            return std::nullopt;
        }
    }
    return combo;
}

std::wstring format_trigger(const TriggerCombo& combo) {
    std::vector<std::wstring> parts;
    if (combo.ctrl) {
        parts.push_back(L"Ctrl");
    }
    if (combo.alt) {
        parts.push_back(L"Alt");
    }
    if (combo.shift) {
        parts.push_back(L"Shift");
    }
    if (combo.win) {
        parts.push_back(L"Win");
    }
    if (combo.key != 0) {
        const auto name = name_from_key(combo.key);
        parts.push_back(name ? *name : L"Key" + std::to_wstring(combo.key));
    }
    if (parts.empty()) {
        return L"Win";
    }
    std::wstring out;
    for (const std::wstring& part : parts) {
        if (!out.empty()) {
            out.push_back(L'+');
        }
        out += part;
    }
    return out;
}

TapDetector::TapDetector(TriggerCombo combo) : combo_(std::move(combo)) {}

void TapDetector::set_combo(const TriggerCombo& combo) {
    combo_ = combo;
    candidate_ = false;
    interrupted_ = false;
    trigger_down_ = false;
    trigger_vk_ = 0;
    swallowed_win_down_ = false;
    win_replayed_ = false;
}

bool TapDetector::modifiers_match() const {
    return ctrl_held_ == combo_.ctrl && alt_held_ == combo_.alt && shift_held_ == combo_.shift &&
           win_held_ == combo_.win;
}

void TapDetector::update_modifier(std::uint32_t vk, bool down) {
    switch (vk) {
    case VK_LCONTROL:
    case VK_RCONTROL:
    case VK_CONTROL:
        ctrl_held_ = down;
        break;
    case VK_LMENU:
    case VK_RMENU:
    case VK_MENU:
        alt_held_ = down;
        break;
    case VK_LSHIFT:
    case VK_RSHIFT:
    case VK_SHIFT:
        shift_held_ = down;
        break;
    case kVkLWin:
    case kVkRWin:
        win_held_ = down;
        break;
    default:
        break;
    }
}

TapDecision TapDetector::on_key_down(std::uint32_t vk, std::uint64_t time_ms) {
    TapDecision decision;
    if (combo_.key != 0) {
        update_modifier(vk, true);
        if (candidate_) {
            if (vk == trigger_vk_) {
                return decision; // key repeat
            }
            // Any other key or modifier while the trigger is down is a combination.
            interrupted_ = true;
            return decision;
        }
        if (vk == combo_.key && !trigger_down_ && modifiers_match()) {
            candidate_ = true;
            interrupted_ = false;
            start_ms_ = time_ms;
            trigger_vk_ = vk;
            trigger_down_ = true;
        }
        return decision;
    }

    // Win alone: LWin/RWin is both the modifier and the trigger key.
    update_modifier(vk, true);
    if (!is_win_vk(vk)) {
        if (candidate_ && !interrupted_) {
            // Another key while Win is held: replay the swallowed Win key-down together with
            // this key so Windows sees the combination.
            interrupted_ = true;
            if (swallowed_win_down_) {
                decision.swallow = true;
                decision.inject_combo = true;
                decision.win_vk = trigger_vk_;
                swallowed_win_down_ = false;
                win_replayed_ = true;
            }
        }
        return decision;
    }
    if (trigger_down_) {
        // Key repeat of the swallowed Win key-down.
        if (swallowed_win_down_ && candidate_ && !interrupted_) {
            decision.swallow = true;
        }
        return decision;
    }
    if (!ctrl_held_ && !alt_held_ && !shift_held_) {
        candidate_ = true;
        interrupted_ = false;
        start_ms_ = time_ms;
        trigger_vk_ = vk;
        trigger_down_ = true;
        swallowed_win_down_ = true;
        win_replayed_ = false;
        decision.swallow = true;
    }
    // Win with another modifier held is a normal Windows combination: pass it through.
    return decision;
}

TapDecision TapDetector::on_key_up(std::uint32_t vk, std::uint64_t time_ms) {
    TapDecision decision;
    if (combo_.key != 0) {
        if (!trigger_down_ || vk != trigger_vk_) {
            if (candidate_ && is_modifier_vk(vk)) {
                interrupted_ = true;
            }
            update_modifier(vk, false);
            return decision;
        }
        const bool was_candidate = candidate_;
        const bool was_interrupted = interrupted_;
        const bool within = time_ms >= start_ms_ && (time_ms - start_ms_) <= tap_window_ms;
        update_modifier(vk, false);
        candidate_ = false;
        interrupted_ = false;
        trigger_down_ = false;
        trigger_vk_ = 0;
        if (was_candidate && !was_interrupted && within) {
            decision.open = true;
        }
        return decision;
    }

    if (is_win_vk(vk) && trigger_down_ && vk != trigger_vk_ && candidate_ && !interrupted_) {
        // The other Win key is released while the trigger Win key is still held.
        update_modifier(vk, false);
        decision.swallow = swallowed_win_down_;
        return decision;
    }
    if (!trigger_down_ || vk != trigger_vk_) {
        update_modifier(vk, false);
        return decision;
    }

    const bool was_candidate = candidate_;
    const bool was_interrupted = interrupted_;
    const bool within = time_ms >= start_ms_ && (time_ms - start_ms_) <= tap_window_ms;
    const bool replayed = win_replayed_;
    update_modifier(vk, false);
    candidate_ = false;
    interrupted_ = false;
    trigger_down_ = false;
    trigger_vk_ = 0;
    swallowed_win_down_ = false;
    win_replayed_ = false;
    if (was_candidate && !was_interrupted) {
        // Pure tap: Windows never saw the Win key-down, so swallow the key-up too.
        decision.open = within;
        decision.swallow = true;
    } else if (!replayed) {
        decision.swallow = true;
    }
    return decision;
}

} // namespace island::launcher
