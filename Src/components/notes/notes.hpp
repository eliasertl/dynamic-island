#pragma once

#include "island/components/component.hpp"

namespace island::components {

/// Quick notes stored in %APPDATA%\dynamic-island\notes\notes.json.
class NotesComponent final : public Component {
public:
    std::string_view id() const override {
        return "notes";
    }
    void start(ComponentServices services) override;
    Snapshot snapshot() const override;
    bool handle_key(wchar_t ch) override;
    const std::wstring& text() const {
        return text_;
    }
    void render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) override;

private:
    void load();
    void save() const;
    std::wstring text_;
    bool loaded_ = false;
    bool dirty_ = false;
};

} // namespace island::components
