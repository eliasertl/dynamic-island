#include "notes.hpp"

#include "island/components/render_chip.hpp"
#include "island/core/text.hpp"

#include <nlohmann/json.hpp>

#include <fstream>
#include <sstream>

namespace island::components {
namespace {

std::wstring utf8_to_wide(const std::string& text) {
    return island::core::utf8_to_wide(text);
}

std::string wide_to_utf8(const std::wstring& text) {
    return island::core::wide_to_utf8(text);
}

} // namespace

void NotesComponent::start(ComponentServices services) {
    Component::start(std::move(services));
    load();
}

void NotesComponent::load() {
    text_.clear();
    dirty_ = false;
    const std::filesystem::path file = services_.data_dir / "notes" / "notes.json";
    std::ifstream stream(file, std::ios::binary);
    if (stream) {
        std::ostringstream buffer;
        buffer << stream.rdbuf();
        const nlohmann::json root = nlohmann::json::parse(buffer.str(), nullptr, false);
        if (!root.is_discarded() && root.is_object()) {
            const auto it = root.find("text");
            if (it != root.end() && it->is_string()) {
                text_ = utf8_to_wide(it->get<std::string>());
            }
        }
    }
    loaded_ = true;
}

void NotesComponent::save() const {
    std::error_code ec;
    const std::filesystem::path dir = services_.data_dir / "notes";
    std::filesystem::create_directories(dir, ec);
    const std::filesystem::path file = dir / "notes.json";
    const nlohmann::json root = {{"text", wide_to_utf8(text_)}};
    std::ofstream stream(file, std::ios::binary | std::ios::trunc);
    if (stream) {
        stream << root.dump(2) << '\n';
    }
}

Snapshot NotesComponent::snapshot() const {
    const auto label_it = services_.options.find("showLabel");
    const bool show_label = label_it == services_.options.end() || label_it->second.empty() ||
                            label_it->second != "off";
    if (!loaded_) {
        Snapshot fallback{L"\uE70B", L"Notes", L"", L"", -1.0f};
        fallback.state = L"default";
        if (!show_label) {
            fallback.value.clear();
            fallback.compact.clear();
        }
        return fallback;
    }
    Snapshot s;
    s.symbol = L"\uE70B"; // edit
    s.state = L"default";
    if (!show_label) {
        return s;
    }
    // The one-line label stays "Notes"; the note text lives in the flyout only.
    s.compact = L"Notes";
    if (text_.empty()) {
        s.value = L"Notes";
        s.detail = L"Click to type";
        return s;
    }
    const std::size_t newline = text_.find(L'\n');
    if (newline == std::wstring::npos) {
        s.value = text_;
        s.detail = L"Notes";
    } else {
        s.value = text_.substr(0, newline);
        std::wstring rest = text_.substr(newline + 1);
        const std::size_t second = rest.find(L'\n');
        if (second != std::wstring::npos) {
            rest = rest.substr(0, second) + L" \u2026";
        }
        s.detail = rest.empty() ? L"Notes" : rest;
    }
    return s;
}

bool NotesComponent::handle_key(wchar_t ch) {
    if (!loaded_) {
        load();
    }
    if (ch == L'\b') {
        if (!text_.empty()) {
            text_.pop_back();
            if (!text_.empty() && text_.back() >= 0xD800 && text_.back() <= 0xDBFF) {
                text_.pop_back();
            }
        }
    } else if (ch == L'\r') {
        text_.push_back(L'\n');
    } else if (ch >= 32) {
        text_.push_back(ch);
    } else {
        return false;
    }
    save();
    if (services_.request_redraw) {
        services_.request_redraw();
    }
    return true;
}

void NotesComponent::render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) {
    const Snapshot s = snapshot();
    render_chip(renderer, rect, style, s, is_compact(rect));
}

} // namespace island::components
