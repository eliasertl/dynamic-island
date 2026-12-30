#pragma once

#include "island/widgets/manifest.hpp"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace island::widgets {

/// Information shown in the extension manager. `error` is empty for a valid manifest.
struct ExtensionInfo {
    Manifest manifest;
    std::filesystem::path dir;
    bool enabled = false;
    std::string error;
};

/// What an extension widget shows in its Control Panel tile.
struct WidgetState {
    std::wstring title;
    std::wstring value;
    std::wstring detail;
    std::wstring symbol;
    bool on = false;
    double slider = 0.0;
    bool has_slider = false;
    std::wstring error; // non-empty -> widget error state
    std::vector<std::pair<std::wstring, std::wstring>> actions; // id, title
};

/// Sandbox limits for one extension.
inline constexpr std::size_t kLuaMemoryLimitBytes = 16u * 1024u * 1024u;
inline constexpr std::size_t kLuaInstructionLimit = 10u * 1000u * 1000u;
inline constexpr int kLuaLimitDisableAfter = 3;
inline constexpr std::size_t kDataSourceOutputLimit = 64u * 1024u;

/// One loaded extension (sandboxed Lua script or native C ABI plugin).
class ExtensionRuntime {
public:
    /// Called from the extension worker thread when data source results are ready.
    /// The receiver must hop to its own thread (the runtime is polled there).
    using Notify = std::function<void()>;

    static std::unique_ptr<ExtensionRuntime> create(const Manifest& manifest,
                                                    const std::filesystem::path& dir,
                                                    Notify notify, std::string& error);
    ~ExtensionRuntime();
    ExtensionRuntime(const ExtensionRuntime&) = delete;
    ExtensionRuntime& operator=(const ExtensionRuntime&) = delete;

    const Manifest& manifest() const;
    WidgetState state() const;
    /// Start a data source refresh; results arrive through notify() and are applied by poll().
    void refresh();
    /// Apply finished data source results on the calling (UI) thread. Safe to call anytime.
    void poll();
    void click();
    void set_slider(double value);
    bool run_action(const std::string& id, std::wstring& error);
    void set_permission(const std::string& name, bool granted);
    bool has_permission(const std::string& name) const;
    void set_setting(const std::string& key, const std::string& value);
    std::string setting(const std::string& key) const;

    struct Impl;

private:
    explicit ExtensionRuntime(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace island::widgets
