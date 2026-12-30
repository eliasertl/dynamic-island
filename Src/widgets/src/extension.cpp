#include "island/widgets/extension.hpp"

#include "island/core/paths.hpp"
#include "island/core/text.hpp"
#include "island/platform/brightness.hpp"
#include "island/platform/http.hpp"
#include "island/platform/volume.hpp"

#include <island_extension.h>

#include <lua.hpp>
#include <spdlog/spdlog.h>
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>

namespace island::widgets {
namespace {

using Notify = ExtensionRuntime::Notify;

constexpr int kLuaHookCount = 1000;
constexpr DWORD kCliTimeoutMs = 10000;

std::wstring widen(const std::string& text) {
    return core::utf8_to_wide(text);
}

std::string narrow(std::wstring_view text) {
    return core::wide_to_utf8(text);
}

/// Map a symbol name or a UTF-8 glyph to a Segoe Fluent Icons glyph.
std::wstring map_symbol(const std::string& symbol) {
    if (symbol.empty()) {
        return L"\uE74C";
    }
    const std::wstring wide = widen(symbol);
    if (wide.size() == 1 && wide[0] >= 0xE000) {
        return wide;
    }
    if (wide.size() == 2 && wide[0] >= 0xD800 && wide[0] <= 0xDBFF) {
        return wide;
    }
    std::string key = symbol;
    std::transform(key.begin(), key.end(), key.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    static const std::map<std::string, std::wstring> kNames = {
        {"wifi", L"\uE701"},      {"bluetooth", L"\uE702"}, {"airplane", L"\uE709"},
        {"dark", L"\uE708"},      {"focus", L"\uE708"},     {"nightlight", L"\uE706"},
        {"media", L"\uE768"},     {"clock", L"\uE823"},     {"notes", L"\uE70B"},
        {"timers", L"\uE916"},    {"launcher", L"\uE721"},  {"settings", L"\uE713"},
        {"calculator", L"\uE8EF"}, {"camera", L"\uE722"},   {"snip", L"\uE8C6"},
        {"volume", L"\uE767"},    {"brightness", L"\uE706"}, {"extension", L"\uE74C"},
    };
    const auto it = kNames.find(key);
    return it == kNames.end() ? L"\uE74C" : it->second;
}

std::filesystem::path resolve_program(const std::filesystem::path& dir, const std::string& program) {
    const std::filesystem::path resolved = widen(program);
    if (resolved.is_absolute()) {
        return resolved;
    }
    return dir / resolved;
}

bool path_within(const std::filesystem::path& dir, const std::filesystem::path& target) {
    std::error_code ec;
    const std::filesystem::path base = std::filesystem::weakly_canonical(dir, ec);
    if (ec) {
        return false;
    }
    const std::filesystem::path full = std::filesystem::weakly_canonical(target, ec);
    if (ec) {
        return false;
    }
    const std::filesystem::path relative = full.lexically_relative(base);
    if (relative.empty()) {
        return false;
    }
    const auto first = relative.begin();
    if (first == relative.end() || *first == "..") {
        return false;
    }
    return true;
}

bool run_cli(const std::filesystem::path& dir, const std::filesystem::path& exe,
             const std::string& args, std::string& out, std::string& error) {
    out.clear();
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE read_pipe = nullptr;
    HANDLE write_pipe = nullptr;
    if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) {
        error = "CreatePipe failed";
        return false;
    }
    SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul_in = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    HANDLE nul_err = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                 OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul_in != INVALID_HANDLE_VALUE ? nul_in : nullptr;
    si.hStdOutput = write_pipe;
    si.hStdError = nul_err != INVALID_HANDLE_VALUE ? nul_err : write_pipe;

    std::wstring command_line = L"\"" + exe.wstring() + L"\"";
    if (!args.empty()) {
        command_line += L" ";
        command_line += widen(args);
    }
    std::vector<wchar_t> mutable_command(command_line.begin(), command_line.end());
    mutable_command.push_back(L'\0');
    PROCESS_INFORMATION pi{};
    const BOOL created =
        CreateProcessW(exe.c_str(), mutable_command.data(), nullptr, nullptr, TRUE,
                       CREATE_NO_WINDOW, nullptr, dir.c_str(), &si, &pi);
    CloseHandle(write_pipe);
    if (nul_in != INVALID_HANDLE_VALUE) {
        CloseHandle(nul_in);
    }
    if (nul_err != INVALID_HANDLE_VALUE) {
        CloseHandle(nul_err);
    }
    if (!created) {
        CloseHandle(read_pipe);
        error = "cannot start program (error " + std::to_string(GetLastError()) + ")";
        return false;
    }

    const ULONGLONG deadline = GetTickCount64() + kCliTimeoutMs;
    bool timed_out = false;
    bool too_much = false;
    bool exited = false;
    for (;;) {
        DWORD available = 0;
        if (PeekNamedPipe(read_pipe, nullptr, 0, nullptr, &available, nullptr) && available > 0) {
            char buffer[4096];
            DWORD got = 0;
            const DWORD want = std::min<DWORD>(static_cast<DWORD>(sizeof(buffer)), available);
            if (!ReadFile(read_pipe, buffer, want, &got, nullptr) || got == 0) {
                break;
            }
            out.append(buffer, got);
            if (out.size() > kDataSourceOutputLimit) {
                out.resize(kDataSourceOutputLimit);
                too_much = true;
                break;
            }
            continue;
        }
        if (!exited && WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0) {
            exited = true;
            // Drain output that arrived before exit.
            if (PeekNamedPipe(read_pipe, nullptr, 0, nullptr, &available, nullptr) &&
                available == 0) {
                break;
            }
            continue;
        }
        if (GetTickCount64() >= deadline) {
            timed_out = true;
            break;
        }
        if (exited) {
            break;
        }
        Sleep(10);
    }
    if (timed_out || too_much) {
        TerminateProcess(pi.hProcess, 1);
        error = too_much ? "program output exceeded the size limit"
                         : "program timed out after 10 seconds";
    }
    WaitForSingleObject(pi.hProcess, 1000);
    DWORD exit_code = 0;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(read_pipe);
    if (!error.empty()) {
        return false;
    }
    if (exit_code != 0 && out.empty()) {
        error = "program exited with code " + std::to_string(exit_code);
        return false;
    }
    return true;
}

struct FetchOutput {
    std::map<std::string, std::string> data;
    std::map<std::string, std::string> errors;
};

FetchOutput fetch_data_sources(const Manifest& manifest, const std::filesystem::path& dir,
                               const std::set<std::string>& granted) {
    FetchOutput output;
    auto permitted = [&](const char* permission) { return granted.count(permission) != 0; };
    for (const DataSourceDecl& source : manifest.data_sources) {
        std::string value;
        std::string error;
        if (source.type == "http") {
            if (!permitted("network")) {
                error = "permission 'network' is not granted";
            } else if (platform::http_get(widen(source.url), value, error)) {
                if (value.size() > kDataSourceOutputLimit) {
                    value.resize(kDataSourceOutputLimit);
                }
            }
        } else if (source.type == "file") {
            if (!permitted("files.extension")) {
                error = "permission 'files.extension' is not granted";
            } else {
                const std::filesystem::path target = dir / widen(source.path);
                if (!path_within(dir, target)) {
                    error = "file is outside the extension folder";
                } else {
                    std::ifstream stream(target, std::ios::binary);
                    if (!stream) {
                        error = "cannot read '" + source.path + "'";
                    } else {
                        std::string content(kDataSourceOutputLimit + 1, '\0');
                        stream.read(content.data(), static_cast<std::streamsize>(content.size()));
                        const std::streamsize got = stream.gcount();
                        content.resize(got > 0 ? static_cast<std::size_t>(got) : 0);
                        if (content.size() > kDataSourceOutputLimit) {
                            content.resize(kDataSourceOutputLimit);
                        }
                        value = std::move(content);
                    }
                }
            }
        } else if (source.type == "cli") {
            const std::filesystem::path exe = resolve_program(dir, source.program);
            if (!run_cli(dir, exe, source.args, value, error)) {
                value.clear();
            }
        } else if (source.type == "api") {
            if (source.name == "volume") {
                platform::VolumeState state;
                if (platform::get_volume(state)) {
                    if (state.muted) {
                        value = "muted";
                    } else {
                        value = std::to_string(
                            static_cast<int>(std::clamp(state.level, 0.0f, 1.0f) * 100.0f + 0.5f));
                    }
                } else {
                    error = "volume is unavailable";
                }
            } else if (source.name == "brightness") {
                int percent = 0;
                if (platform::get_brightness(percent)) {
                    value = std::to_string(percent);
                } else {
                    error = "brightness is unavailable";
                }
            } else {
                error = "unknown api source '" + source.name + "'";
            }
        } else {
            error = "unknown data source type '" + source.type + "'";
        }
        if (error.empty()) {
            output.data[source.name] = std::move(value);
        } else {
            output.errors[source.name] = std::move(error);
        }
    }
    return output;
}

} // namespace

/// Shared implementation of one extension runtime.
struct ExtensionRuntime::Impl {
    Manifest manifest;
    std::filesystem::path dir;
    Notify notify;
    std::set<std::string> declared_permissions;
    std::set<std::string> revoked_permissions;
    std::map<std::string, std::string> settings;
    WidgetState state;

    explicit Impl(const Manifest& manifest_in, std::filesystem::path dir_in, Notify notify_in)
        : manifest(manifest_in), dir(std::move(dir_in)), notify(std::move(notify_in)) {
        declared_permissions.insert(manifest.permissions.begin(), manifest.permissions.end());
        state.title = widen(manifest.name);
        state.symbol = L"\uE74C";
        for (const SettingDecl& decl : manifest.settings) {
            settings[decl.key] = decl.default_value;
        }
        for (const ActionDecl& action : manifest.actions) {
            state.actions.emplace_back(widen(action.id), widen(action.title));
        }
    }
    virtual ~Impl() = default;

    bool permitted(const std::string& name) const {
        return declared_permissions.count(name) != 0 && revoked_permissions.count(name) == 0;
    }

    virtual void poll() {}
    virtual void refresh() = 0;
    virtual void click() = 0;
    virtual void set_slider(double value) = 0;
    virtual bool run_action(const std::string& id, std::wstring& error) = 0;
};

namespace {

// ---------------------------------------------------------------------------------------------
// Sandboxed Lua runtime
// ---------------------------------------------------------------------------------------------

struct LuaAlloc {
    std::size_t used = 0;
    std::size_t limit = kLuaMemoryLimitBytes;
    bool limit_hit = false;
};

class LuaRuntime final : public ExtensionRuntime::Impl {
public:
    LuaRuntime(const Manifest& manifest_in, std::filesystem::path dir_in, Notify notify_in)
        : Impl(manifest_in, std::move(dir_in), std::move(notify_in)) {}

    ~LuaRuntime() override {
        {
            std::lock_guard<std::mutex> lock(data_mutex_);
            stop_ = true;
            job_pending_ = true;
        }
        data_cv_.notify_all();
        if (worker_.joinable()) {
            worker_.join();
        }
        if (L_ != nullptr) {
            lua_close(L_);
            L_ = nullptr;
        }
    }

    bool init(std::string& error) {
        const std::filesystem::path entry = dir / widen(manifest.entry.file);
        std::ifstream stream(entry, std::ios::binary);
        if (!stream) {
            error = "entry file '" + manifest.entry.file + "' not found";
            return false;
        }
        std::ostringstream buffer;
        buffer << stream.rdbuf();
        const std::string source = buffer.str();

#if LUA_VERSION_NUM >= 505
        L_ = lua_newstate(&LuaRuntime::alloc_fn, &alloc_, 0u);
#else
        L_ = lua_newstate(&LuaRuntime::alloc_fn, &alloc_);
#endif
        if (L_ == nullptr) {
            error = "cannot create Lua state";
            return false;
        }
        *static_cast<LuaRuntime**>(lua_getextraspace(L_)) = this;
        lua_sethook(L_, &LuaRuntime::hook_fn, LUA_MASKCOUNT, kLuaHookCount);

        // Open only the safe libraries: base, table, string, math, utf8.
        luaL_requiref(L_, "_G", luaopen_base, 1);
        lua_pop(L_, 1);
        luaL_requiref(L_, LUA_TABLIBNAME, luaopen_table, 1);
        lua_pop(L_, 1);
        luaL_requiref(L_, LUA_STRLIBNAME, luaopen_string, 1);
        lua_pop(L_, 1);
        luaL_requiref(L_, LUA_MATHLIBNAME, luaopen_math, 1);
        lua_pop(L_, 1);
        luaL_requiref(L_, LUA_UTF8LIBNAME, luaopen_utf8, 1);
        lua_pop(L_, 1);

        // Close the known escape routes: no file, process, module, debug or bytecode loading.
        static const char* const kRemovedGlobals[] = {
            "dofile", "loadfile",   "load",  "require", "os",       "io",        "package",
            "debug",  "coroutine",  "print", "warn",    "module",   "newproxy",  "gopher",
        };
        for (const char* name : kRemovedGlobals) {
            lua_pushnil(L_);
            lua_setglobal(L_, name);
        }
        lua_getglobal(L_, LUA_STRLIBNAME);
        if (lua_istable(L_, -1)) {
            lua_pushnil(L_);
            lua_setfield(L_, -2, "dump");
        }
        lua_pop(L_, 1);
        lua_pushnil(L_);
        lua_setglobal(L_, "loadstring");

        // Host API table `island`.
        lua_newtable(L_);
        set_function("set", &LuaRuntime::l_set);
        set_function("log", &LuaRuntime::l_log);
        set_function("data", &LuaRuntime::l_data);
        set_function("error", &LuaRuntime::l_error);
        set_function("clock", &LuaRuntime::l_clock);
        set_function("setting", &LuaRuntime::l_setting);
        lua_setglobal(L_, "island");

        if (luaL_loadbufferx(L_, source.c_str(), source.size(), manifest.entry.file.c_str(), "t") !=
            LUA_OK) {
            std::string message = "unknown error";
            if (const char* text = lua_tostring(L_, -1)) {
                message = text;
            }
            lua_pop(L_, 1);
            error = "script error: " + message;
            state.error = widen(error);
            spdlog::warn("extension {}: {}", manifest.id, error);
            return true; // the extension is loaded but shows its error state
        }
        if (!protected_call(0, 0)) {
            error.clear(); // error state already recorded
            return true;
        }
        read_globals();
        call_if_present("refresh");
        read_globals();
        return true;
    }

    WidgetState state_copy() const {
        return state;
    }

    void poll() override {
        FetchOutput incoming;
        bool has = false;
        {
            std::lock_guard<std::mutex> lock(data_mutex_);
            if (has_pending_) {
                incoming = std::move(pending_);
                has_pending_ = false;
                has = true;
            }
        }
        if (!has) {
            return;
        }
        for (auto& [name, value] : incoming.data) {
            data_[name] = std::move(value);
        }
        for (auto& [name, error] : incoming.errors) {
            errors_[name] = std::move(error);
            spdlog::warn("extension {}: data source '{}': {}", manifest.id, name, errors_[name]);
        }
        if (disabled_) {
            return;
        }
        call_if_present("refresh");
        read_globals();
    }

    void refresh() override {
        poll();
        if (disabled_ || manifest.data_sources.empty()) {
            return;
        }
        {
            std::lock_guard<std::mutex> lock(data_mutex_);
            if (stop_ || fetch_in_flight_) {
                return;
            }
            fetch_in_flight_ = true;
            job_pending_ = true;
            if (!worker_.joinable()) {
                worker_ = std::thread([this] { worker_loop(); });
            }
        }
        data_cv_.notify_one();
    }

    void click() override {
        if (disabled_) {
            return;
        }
        call_if_present("click");
        read_globals();
    }

    void set_slider(double value) override {
        if (disabled_) {
            return;
        }
        lua_getglobal(L_, "slider");
        if (!lua_isfunction(L_, -1)) {
            lua_pop(L_, 1);
            return;
        }
        lua_pushnumber(L_, std::clamp(value, 0.0, 1.0));
        protected_call(1, 0);
        read_globals();
    }

    bool run_action(const std::string& id, std::wstring& error) override {
        bool declared = false;
        for (const ActionDecl& action : manifest.actions) {
            if (action.id == id) {
                declared = true;
                break;
            }
        }
        if (!declared) {
            error = L"Unknown extension action";
            return false;
        }
        if (disabled_) {
            error = widen(state.error.empty() ? std::string("Script is disabled") : narrow(state.error));
            return false;
        }
        lua_getglobal(L_, "action");
        if (!lua_isfunction(L_, -1)) {
            lua_pop(L_, 1);
            error = L"This action is not available";
            return false;
        }
        lua_pushstring(L_, id.c_str());
        if (!protected_call(1, 0)) {
            error = widen(state.error.empty() ? std::string("Action failed") : narrow(state.error));
            return false;
        }
        read_globals();
        error.clear();
        return true;
    }

private:
    static void* alloc_fn(void* ud, void* ptr, std::size_t osize, std::size_t nsize) {
        auto* alloc = static_cast<LuaAlloc*>(ud);
        if (nsize == 0) {
            if (ptr != nullptr) {
                alloc->used -= ptr != nullptr ? osize : 0;
                std::free(ptr);
            }
            return nullptr;
        }
        const std::size_t old = ptr != nullptr ? osize : 0;
        const std::size_t next = alloc->used - old + nsize;
        if (next > alloc->limit) {
            alloc->limit_hit = true;
            return nullptr;
        }
        void* result = std::realloc(ptr, nsize);
        if (result == nullptr) {
            return nullptr;
        }
        alloc->used = next;
        return result;
    }

    static LuaRuntime* self_of(lua_State* state) {
        return *static_cast<LuaRuntime**>(lua_getextraspace(state));
    }

    static void hook_fn(lua_State* state, lua_Debug*) {
        LuaRuntime* self = self_of(state);
        if (self == nullptr) {
            return;
        }
        self->instructions_ += kLuaHookCount;
        if (self->instructions_ > kLuaInstructionLimit) {
            self->limit_hit_ = true;
            luaL_error(state, "instruction limit exceeded");
        }
    }

    void set_function(const char* name, lua_CFunction fn) {
        lua_pushcclosure(L_, fn, 0);
        lua_setfield(L_, -2, name);
    }

    bool protected_call(int nargs, int nresults) {
        if (disabled_) {
            return false;
        }
        instructions_ = 0;
        limit_hit_ = false;
        alloc_.limit_hit = false;
        const int status = lua_pcall(L_, nargs, nresults, 0);
        if (status == LUA_OK) {
            consecutive_limits_ = 0;
            state.error.clear();
            return true;
        }
        std::string message = "unknown error";
        if (const char* text = lua_tostring(L_, -1)) {
            message = text;
        }
        lua_pop(L_, 1);
        std::string full;
        if (limit_hit_) {
            ++consecutive_limits_;
            full = "instruction limit exceeded";
            if (consecutive_limits_ >= kLuaLimitDisableAfter) {
                disabled_ = true;
                full += "; script disabled after repeated limits";
            }
        } else if (alloc_.limit_hit) {
            full = "memory limit exceeded";
        } else {
            full = "script error: " + message;
        }
        state.error = widen(full);
        spdlog::warn("extension {}: {}", manifest.id, full);
        return false;
    }

    void call_if_present(const char* name) {
        if (disabled_ || L_ == nullptr) {
            return;
        }
        lua_getglobal(L_, name);
        if (!lua_isfunction(L_, -1)) {
            lua_pop(L_, 1);
            return;
        }
        protected_call(0, 0);
    }

    void read_globals() {
        if (L_ == nullptr || disabled_) {
            return;
        }
        auto read_string = [&](const char* key, std::wstring& target, bool symbol) {
            lua_getglobal(L_, key);
            if (lua_isstring(L_, -1)) {
                std::size_t length = 0;
                const char* text = lua_tolstring(L_, -1, &length);
                if (text != nullptr && length > 0) {
                    const std::string value(text, length);
                    target = symbol ? map_symbol(value) : widen(value);
                }
            }
            lua_pop(L_, 1);
        };
        read_string("title", state.title, false);
        read_string("value", state.value, false);
        read_string("detail", state.detail, false);
        if (state.symbol.empty()) {
            read_string("symbol", state.symbol, true);
        } else {
            // island.set won the symbol; an explicit global symbol still applies if the
            // script set one.
            std::wstring candidate;
            read_string("symbol", candidate, true);
            if (!candidate.empty() && candidate != L"\uE74C") {
                state.symbol = candidate;
            }
        }
        lua_getglobal(L_, "on");
        if (lua_isboolean(L_, -1)) {
            state.on = lua_toboolean(L_, -1) != 0;
        }
        lua_pop(L_, 1);
        lua_getglobal(L_, "slider");
        if (lua_isnumber(L_, -1)) {
            state.slider = std::clamp(static_cast<double>(lua_tonumber(L_, -1)), 0.0, 1.0);
            state.has_slider = true;
        }
        lua_pop(L_, 1);
    }

    void worker_loop() {
        for (;;) {
            std::set<std::string> granted;
            {
                std::unique_lock<std::mutex> lock(data_mutex_);
                data_cv_.wait(lock, [this] { return stop_ || job_pending_; });
                if (stop_) {
                    return;
                }
                job_pending_ = false;
                for (const std::string& permission : manifest.permissions) {
                    if (!revoked_permissions.count(permission)) {
                        granted.insert(permission);
                    }
                }
            }
            FetchOutput results = fetch_data_sources(manifest, dir, granted);
            {
                std::lock_guard<std::mutex> lock(data_mutex_);
                pending_ = std::move(results);
                has_pending_ = true;
                fetch_in_flight_ = false;
            }
            if (notify) {
                notify();
            }
        }
    }

    static int l_set(lua_State* state) {
        LuaRuntime* self = self_of(state);
        if (self == nullptr || !lua_istable(state, 1)) {
            return 0;
        }
        lua_State* L = state;
        auto read_field = [&](const char* key, std::wstring& target, bool symbol) {
            lua_getfield(L, 1, key);
            if (lua_isstring(L, -1)) {
                std::size_t length = 0;
                const char* text = lua_tolstring(L, -1, &length);
                if (text != nullptr) {
                    const std::string value(text, length);
                    target = symbol ? map_symbol(value) : widen(value);
                }
            }
            lua_pop(L, 1);
        };
        read_field("title", self->state.title, false);
        read_field("value", self->state.value, false);
        read_field("detail", self->state.detail, false);
        read_field("symbol", self->state.symbol, true);
        lua_getfield(L, 1, "on");
        if (!lua_isnil(L, -1)) {
            self->state.on = lua_toboolean(L, -1) != 0;
        }
        lua_pop(L, 1);
        lua_getfield(L, 1, "slider");
        if (lua_isnumber(L, -1)) {
            self->state.slider = std::clamp(static_cast<double>(lua_tonumber(L, -1)), 0.0, 1.0);
            self->state.has_slider = true;
        }
        lua_pop(L, 1);
        return 0;
    }

    static int l_log(lua_State* state) {
        LuaRuntime* self = self_of(state);
        const char* text = luaL_tolstring(state, 1, nullptr);
        if (self != nullptr && text != nullptr) {
            spdlog::info("extension {}: {}", self->manifest.id, text);
        }
        lua_pop(state, 1);
        return 0;
    }

    static int l_data(lua_State* state) {
        LuaRuntime* self = self_of(state);
        const char* name = luaL_checkstring(state, 1);
        if (self == nullptr || name == nullptr) {
            lua_pushliteral(state, "");
            return 1;
        }
        const auto it = self->data_.find(name);
        if (it == self->data_.end()) {
            lua_pushliteral(state, "");
        } else {
            lua_pushlstring(state, it->second.data(), it->second.size());
        }
        return 1;
    }

    static int l_error(lua_State* state) {
        LuaRuntime* self = self_of(state);
        const char* name = luaL_checkstring(state, 1);
        if (self == nullptr || name == nullptr) {
            lua_pushliteral(state, "");
            return 1;
        }
        const auto it = self->errors_.find(name);
        if (it == self->errors_.end()) {
            lua_pushliteral(state, "");
        } else {
            lua_pushlstring(state, it->second.data(), it->second.size());
        }
        return 1;
    }

    static int l_clock(lua_State* state) {
        SYSTEMTIME now{};
        GetLocalTime(&now);
        char text[8]{};
        snprintf(text, sizeof(text), "%02u:%02u", static_cast<unsigned>(now.wHour),
                 static_cast<unsigned>(now.wMinute));
        lua_pushstring(state, text);
        return 1;
    }

    static int l_setting(lua_State* state) {
        LuaRuntime* self = self_of(state);
        const char* key = luaL_checkstring(state, 1);
        if (self == nullptr || key == nullptr) {
            lua_pushliteral(state, "");
            return 1;
        }
        const auto it = self->settings.find(key);
        if (it == self->settings.end()) {
            lua_pushliteral(state, "");
        } else {
            lua_pushlstring(state, it->second.data(), it->second.size());
        }
        return 1;
    }

    lua_State* L_ = nullptr;
    LuaAlloc alloc_;
    std::size_t instructions_ = 0;
    bool limit_hit_ = false;
    int consecutive_limits_ = 0;
    bool disabled_ = false;

    std::map<std::string, std::string> data_;
    std::map<std::string, std::string> errors_;
    std::mutex data_mutex_;
    std::condition_variable data_cv_;
    FetchOutput pending_;
    bool has_pending_ = false;
    bool fetch_in_flight_ = false;
    bool job_pending_ = false;
    bool stop_ = false;
    std::thread worker_;
};

// ---------------------------------------------------------------------------------------------
// Native C ABI runtime
// ---------------------------------------------------------------------------------------------

class NativeRuntime final : public ExtensionRuntime::Impl {
public:
    NativeRuntime(const Manifest& manifest_in, std::filesystem::path dir_in, Notify notify_in)
        : Impl(manifest_in, std::move(dir_in), std::move(notify_in)) {}

    ~NativeRuntime() override {
        if (ext_ != nullptr && ext_->shutdown != nullptr) {
            ext_->shutdown();
        }
        if (module_ != nullptr) {
            FreeLibrary(module_);
        }
    }

    bool init(std::string& error) {
        const std::filesystem::path entry = dir / widen(manifest.entry.file);
        if (!std::filesystem::exists(entry)) {
            error = "entry file '" + manifest.entry.file + "' not found";
            return false;
        }
        module_ = LoadLibraryW(entry.c_str());
        if (module_ == nullptr) {
            error = "cannot load plugin (error " + std::to_string(GetLastError()) + ")";
            return false;
        }
        using QueryFn = const island_extension_v1* (*)();
        const auto query = reinterpret_cast<QueryFn>(GetProcAddress(module_, "island_extension_query"));
        if (query == nullptr) {
            FreeLibrary(module_);
            module_ = nullptr;
            error = "plugin does not export island_extension_query";
            return false;
        }
        ext_ = query();
        if (ext_ == nullptr) {
            FreeLibrary(module_);
            module_ = nullptr;
            error = "plugin query returned no extension table";
            return false;
        }
        if (ext_->abi != ISLAND_EXTENSION_ABI) {
            const unsigned int got = ext_->abi;
            FreeLibrary(module_);
            module_ = nullptr;
            ext_ = nullptr;
            error = "plugin ABI version " + std::to_string(got) + " is not supported (expected " +
                    std::to_string(ISLAND_EXTENSION_ABI) + ")";
            return false;
        }
        if (ext_->struct_size < sizeof(island_extension_v1)) {
            FreeLibrary(module_);
            module_ = nullptr;
            ext_ = nullptr;
            error = "plugin ABI struct is too small";
            return false;
        }
        api_.struct_size = sizeof(api_);
        api_.host = this;
        api_.get_setting = &NativeRuntime::host_get_setting;
        api_.get_data = &NativeRuntime::host_get_data;
        api_.log = &NativeRuntime::host_log;
        if (ext_->init != nullptr) {
            ext_->init(&api_);
        }
        refresh_view();
        return true;
    }

    void refresh() override {
        if (ext_ != nullptr && ext_->refresh != nullptr) {
            ext_->refresh();
        }
        refresh_view();
    }
    void click() override {
        if (ext_ != nullptr && ext_->click != nullptr) {
            ext_->click();
        }
        refresh_view();
    }
    void set_slider(double value) override {
        if (ext_ != nullptr && ext_->slider != nullptr) {
            ext_->slider(std::clamp(value, 0.0, 1.0));
        }
        refresh_view();
    }
    bool run_action(const std::string& id, std::wstring& error) override {
        bool declared = false;
        for (const ActionDecl& action : manifest.actions) {
            if (action.id == id) {
                declared = true;
                break;
            }
        }
        if (!declared) {
            error = L"Unknown extension action";
            return false;
        }
        if (ext_ == nullptr || ext_->action == nullptr) {
            error = L"This action is not available";
            return false;
        }
        if (ext_->action(id.c_str()) != 0) {
            error = L"Action failed";
            return false;
        }
        refresh_view();
        error.clear();
        return true;
    }

    WidgetState state_copy() const {
        return state;
    }

private:
    static const char* host_get_setting(void* host, const char* key) {
        auto* self = static_cast<NativeRuntime*>(host);
        if (self == nullptr || key == nullptr) {
            return "";
        }
        const auto it = self->settings.find(key);
        self->scratch_ = it == self->settings.end() ? std::string() : it->second;
        return self->scratch_.c_str();
    }
    static const char* host_get_data(void* host, const char* name) {
        (void)host;
        (void)name;
        return "";
    }
    static void host_log(void* host, const char* message) {
        auto* self = static_cast<NativeRuntime*>(host);
        if (self != nullptr && message != nullptr) {
            spdlog::info("extension {}: {}", self->manifest.id, message);
        }
    }

    void refresh_view() {
        if (ext_ == nullptr || ext_->view == nullptr) {
            return;
        }
        island_widget_view view{};
        view.struct_size = sizeof(view);
        ext_->view(&view);
        view.title[sizeof(view.title) - 1] = '\0';
        view.value[sizeof(view.value) - 1] = '\0';
        view.detail[sizeof(view.detail) - 1] = '\0';
        view.symbol[sizeof(view.symbol) - 1] = '\0';
        view.error[sizeof(view.error) - 1] = '\0';
        if (view.title[0] != '\0') {
            state.title = widen(view.title);
        } else {
            state.title = widen(manifest.name);
        }
        state.value = widen(view.value);
        state.detail = widen(view.detail);
        state.symbol = view.symbol[0] != '\0' ? map_symbol(view.symbol) : L"\uE74C";
        state.on = view.on != 0;
        state.slider = std::clamp(view.slider, 0.0, 1.0);
        state.has_slider = view.has_slider != 0;
        state.error = widen(view.error);
        if (!state.error.empty()) {
            spdlog::warn("extension {}: {}", manifest.id, narrow(state.error));
        }
    }

    HMODULE module_ = nullptr;
    const island_extension_v1* ext_ = nullptr;
    island_host_api api_{};
    mutable std::string scratch_;
};

} // namespace

ExtensionRuntime::ExtensionRuntime(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
ExtensionRuntime::~ExtensionRuntime() = default;

std::unique_ptr<ExtensionRuntime> ExtensionRuntime::create(const Manifest& manifest,
                                                           const std::filesystem::path& dir,
                                                           Notify notify, std::string& error) {
    error.clear();
    std::unique_ptr<Impl> impl;
    if (manifest.entry.kind == EntryKind::Lua) {
        auto runtime = std::make_unique<LuaRuntime>(manifest, dir, std::move(notify));
        std::string init_error;
        if (!runtime->init(init_error)) {
            error = init_error;
            return nullptr;
        }
        impl = std::move(runtime);
    } else {
        auto runtime = std::make_unique<NativeRuntime>(manifest, dir, std::move(notify));
        std::string init_error;
        if (!runtime->init(init_error)) {
            error = init_error;
            return nullptr;
        }
        impl = std::move(runtime);
    }
    return std::unique_ptr<ExtensionRuntime>(new ExtensionRuntime(std::move(impl)));
}

const Manifest& ExtensionRuntime::manifest() const {
    return impl_->manifest;
}

WidgetState ExtensionRuntime::state() const {
    return impl_->state;
}

void ExtensionRuntime::refresh() {
    impl_->refresh();
}

void ExtensionRuntime::poll() {
    impl_->poll();
}

void ExtensionRuntime::click() {
    impl_->click();
}

void ExtensionRuntime::set_slider(double value) {
    impl_->set_slider(value);
}

bool ExtensionRuntime::run_action(const std::string& id, std::wstring& error) {
    return impl_->run_action(id, error);
}

void ExtensionRuntime::set_permission(const std::string& name, bool granted) {
    if (granted) {
        impl_->revoked_permissions.erase(name);
    } else {
        impl_->revoked_permissions.insert(name);
    }
}

bool ExtensionRuntime::has_permission(const std::string& name) const {
    return impl_->permitted(name);
}

void ExtensionRuntime::set_setting(const std::string& key, const std::string& value) {
    impl_->settings[key] = value;
}

std::string ExtensionRuntime::setting(const std::string& key) const {
    const auto it = impl_->settings.find(key);
    return it == impl_->settings.end() ? std::string() : it->second;
}

} // namespace island::widgets
