# Widgets and Extensions

Research notes for M4. Reference mod: see AGENTS.local.md.

## What we know

- Two authoring paths: JSON manifest with optional sandboxed Lua 5.4, or a native DLL with a versioned C ABI (plain C types).
- One manifest format for components and extensions: id, name, version, apiVersion, type, entry, sizes, permissions, dataSources, actions, settings (draft fields in `Docs/Widgets-and-Extensions.md`).
- Lua 5.4 can be embedded as C source or a static lib via vcpkg. A fresh `lua_State` per extension gives isolation; a custom allocator gives the memory limit; a debug hook (`lua_sethook`) gives the instruction limit; an empty globals table plus a selected safe subset gives the sandbox.
- Lua 5.4 has no native FFI. Removing `load`, `dofile`, `loadfile`, `require`, `os`, `io`, `package`, `debug` and `coroutine` (or keeping coroutine with limits) closes the known escape routes. String patterns and `string.dump` need review (dump can create bytecode; `load` is removed, so bytecode loading is not possible).
- Native ABI: a header in `Sdk/cpp/` with a struct of function pointers or exported C functions (`island_extension_query`, `island_extension_init`, `island_extension_tick`, ...). Version number in the struct size or an explicit `abi` field.
- Data sources run off the UI thread: HTTP via WinHTTP, CLI via `CreateProcess` with no shell, file reads with size limits.

## What to verify

1. Final manifest schema and API version number (freeze in M4).
2. Lua limits: memory per extension (draft 16 MB), instruction budget per call (draft 10 M instructions or 8 ms), and what happens on limit (error state in the widget, extension disabled after repeated limits).
3. Whether coroutines are allowed. They are not needed for widgets; default: no.
4. C ABI function set and struct layout; how draw calls are encoded (retained draw list built by the plugin, consumed by the host).
5. CLI data source safety: declared program only, no shell, fixed working directory, timeout, output size cap, kill on timeout.
6. Permission prompts: at install or at first use; per-profile enable; revocation.
7. Action registry API for components and extensions.

## Constraints

- Sandboxed Lua: no direct network, file, process or registry access. All I/O through host data sources with timeouts.
- Native DLLs run in-process with user rights; the extension manager warns before enabling; safe mode never loads extensions.
- No polling when the widget is hidden or idle; event-driven updates.
- Every extension is a folder or zip with a manifest at root; installed to `%APPDATA%\dynamic-island\extensions\<id>\`.
- No extension is installed or enabled silently. Bad manifests show a clear error naming file, field and problem.
- A broken extension never crashes the host: errors stay inside the widget error state and the log.
- Source lives in `Src/widgets/`, samples in `Sdk/lua/` and `Sdk/cpp/`.

## Sources

- Lua 5.4 reference manual (manual, `lua_sethook`, `lua_State` allocator, sandboxing notes).
- Microsoft Learn: `CreateProcess` (no shell), Job Objects for child process cleanup, WinHTTP timeouts.
- nlohmann/json documentation (manifest parsing).
- Reference mod: see AGENTS.local.md.
