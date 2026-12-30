#include "island/widgets/updates.hpp"

#include "island/core/paths.hpp"
#include "island/core/text.hpp"

#include <nlohmann/json.hpp>
#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <optional>

namespace island::widgets {
namespace {

using json = nlohmann::json;

constexpr wchar_t kReleaseUrl[] =
    L"https://api.github.com/repos/eliasertl/dynamic-island/releases/latest";
constexpr DWORD kConnectTimeoutMs = 10000;
constexpr DWORD kReceiveTimeoutMs = 20000;
constexpr long long kMinInstallerBytes = 100 * 1024;
constexpr std::size_t kMaxReleaseBody = 2 * 1024 * 1024;

/// Parse "MAJOR.MINOR.PATCH" (prerelease and build parts are ignored) into numbers.
struct SemverParts {
    long long major = 0;
    long long minor = 0;
    long long patch = 0;
};

std::optional<SemverParts> split_semver(std::string_view text) {
    if (text.rfind("v", 0) == 0 || text.rfind("V", 0) == 0) {
        text.remove_prefix(1);
    }
    const std::size_t cut = text.find_first_of("-+");
    if (cut != std::string_view::npos) {
        text = text.substr(0, cut);
    }
    SemverParts parts;
    long long* out[3] = {&parts.major, &parts.minor, &parts.patch};
    int index = 0;
    std::size_t start = 0;
    while (start <= text.size() && index < 3) {
        const std::size_t dot = text.find('.', start);
        const std::string_view part =
            dot == std::string_view::npos ? text.substr(start) : text.substr(start, dot - start);
        if (part.empty() || part.size() > 9) {
            return std::nullopt;
        }
        long long value = 0;
        for (const char ch : part) {
            if (!std::isdigit(static_cast<unsigned char>(ch))) {
                return std::nullopt;
            }
            value = value * 10 + (ch - '0');
        }
        *out[index++] = value;
        if (dot == std::string_view::npos) {
            break;
        }
        start = dot + 1;
    }
    if (index != 3) {
        return std::nullopt;
    }
    return parts;
}

struct HttpResponse {
    DWORD status = 0;
    std::string body;
};

struct WinHttpHandle {
    HINTERNET handle = nullptr;
    ~WinHttpHandle() {
        if (handle != nullptr) {
            WinHttpCloseHandle(handle);
        }
    }
};

bool http_get_github(const std::wstring& url, const wchar_t* accept, std::string& body,
                     std::string& error, std::size_t body_limit) {
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    wchar_t host[256]{};
    wchar_t path[2048]{};
    parts.lpszHostName = host;
    parts.dwHostNameLength = static_cast<DWORD>(std::size(host));
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = static_cast<DWORD>(std::size(path));
    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &parts)) {
        error = "invalid URL";
        return false;
    }
    WinHttpHandle session;
    session.handle = WinHttpOpen(L"dynamic-island/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                 WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session.handle == nullptr) {
        error = "WinHttpOpen failed";
        return false;
    }
    WinHttpSetTimeouts(session.handle, static_cast<int>(kConnectTimeoutMs),
                       static_cast<int>(kConnectTimeoutMs), static_cast<int>(kReceiveTimeoutMs),
                       static_cast<int>(kReceiveTimeoutMs));
    WinHttpHandle connect;
    connect.handle = WinHttpConnect(session.handle, host, parts.nPort, 0);
    if (connect.handle == nullptr) {
        error = "connection failed";
        return false;
    }
    const DWORD flags = parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
    WinHttpHandle request;
    request.handle = WinHttpOpenRequest(connect.handle, L"GET", path, nullptr,
                                        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (request.handle == nullptr) {
        error = "request setup failed";
        return false;
    }
    std::wstring headers = L"User-Agent: dynamic-island\r\nAccept: ";
    headers += accept;
    headers += L"\r\n";
    if (!WinHttpSendRequest(request.handle, headers.c_str(), static_cast<DWORD>(-1L),
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.handle, nullptr)) {
        error = "request failed (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    DWORD status = 0;
    DWORD status_size = sizeof(status);
    WinHttpQueryHeaders(request.handle, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size,
                        WINHTTP_NO_HEADER_INDEX);
    if (status < 200 || status >= 300) {
        error = "HTTP status " + std::to_string(status);
        return false;
    }
    for (;;) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request.handle, &available) || available == 0) {
            break;
        }
        if (body.size() + available > body_limit) {
            error = "response too large";
            return false;
        }
        std::string chunk(available, '\0');
        DWORD read = 0;
        if (!WinHttpReadData(request.handle, chunk.data(), available, &read)) {
            error = "read failed";
            return false;
        }
        chunk.resize(read);
        body += chunk;
    }
    return true;
}

std::string strip_inline_markup(std::string text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '*' && i + 1 < text.size() && text[i + 1] == '*') {
            ++i;
            continue;
        }
        if (text[i] == '`') {
            continue;
        }
        out.push_back(text[i]);
    }
    return out;
}

std::string join_trimmed(const std::string& current, const std::string& line) {
    if (current.empty()) {
        return line;
    }
    return current + " " + line;
}

std::string trim(std::string_view text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
        --end;
    }
    return std::string(text.substr(begin, end - begin));
}

} // namespace

ReleaseInfo parse_release(std::string_view text) {
    ReleaseInfo info;
    const json root = json::parse(text.begin(), text.end(), nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return info;
    }
    const auto draft_it = root.find("draft");
    if (draft_it != root.end() && draft_it->is_boolean() && draft_it->get<bool>()) {
        return info;
    }
    const auto prerelease_it = root.find("prerelease");
    if (prerelease_it != root.end() && prerelease_it->is_boolean() && prerelease_it->get<bool>()) {
        return info;
    }
    const auto tag_it = root.find("tag_name");
    if (tag_it == root.end() || !tag_it->is_string()) {
        return info;
    }
    info.tag = tag_it->get<std::string>();
    info.version = info.tag;
    if (!info.version.empty() && (info.version[0] == 'v' || info.version[0] == 'V')) {
        info.version.erase(0, 1);
    }
    if (!split_semver(info.version).has_value()) {
        return info;
    }
    const auto name_it = root.find("name");
    if (name_it != root.end() && name_it->is_string()) {
        info.name = name_it->get<std::string>();
    }
    const auto body_it = root.find("body");
    if (body_it != root.end() && body_it->is_string()) {
        info.body = body_it->get<std::string>();
    }
    const auto published_it = root.find("published_at");
    if (published_it != root.end() && published_it->is_string()) {
        info.published_at = published_it->get<std::string>();
    }
    const auto assets_it = root.find("assets");
    if (assets_it != root.end() && assets_it->is_array()) {
        for (const auto& item : *assets_it) {
            if (!item.is_object()) {
                continue;
            }
            const auto asset_name_it = item.find("name");
            const auto url_it = item.find("browser_download_url");
            if (asset_name_it == item.end() || !asset_name_it->is_string() || url_it == item.end() ||
                !url_it->is_string()) {
                continue;
            }
            ReleaseAsset asset;
            asset.name = asset_name_it->get<std::string>();
            asset.url = url_it->get<std::string>();
            const auto size_it = item.find("size");
            if (size_it != item.end() && size_it->is_number()) {
                asset.size = static_cast<long long>(size_it->get<double>());
            }
            info.assets.push_back(std::move(asset));
        }
    }
    info.installer_name = "dynamic-island-Setup-" + info.version + ".exe";
    for (const ReleaseAsset& asset : info.assets) {
        if (asset.name == info.installer_name) {
            info.installer_url = asset.url;
            break;
        }
    }
    info.valid = true;
    return info;
}

int compare_semver(std::string_view a, std::string_view b) {
    const auto left = split_semver(a);
    const auto right = split_semver(b);
    if (!left || !right) {
        const int raw = a.compare(b);
        return raw < 0 ? -1 : (raw > 0 ? 1 : 0);
    }
    if (left->major != right->major) {
        return left->major < right->major ? -1 : 1;
    }
    if (left->minor != right->minor) {
        return left->minor < right->minor ? -1 : 1;
    }
    if (left->patch != right->patch) {
        return left->patch < right->patch ? -1 : 1;
    }
    return 0;
}

bool is_newer(std::string_view release_version, std::string_view current_version) {
    return compare_semver(release_version, current_version) > 0;
}

bool fetch_latest_release(ReleaseInfo& out, std::string& error) {
    std::string body;
    if (!http_get_github(kReleaseUrl, L"application/vnd.github+json", body, error,
                         kMaxReleaseBody)) {
        return false;
    }
    ReleaseInfo parsed = parse_release(body);
    if (!parsed.valid) {
        error = "unexpected release data from GitHub";
        return false;
    }
    out = std::move(parsed);
    return true;
}

bool download_installer(const ReleaseInfo& release, const std::filesystem::path& updates_dir,
                        std::filesystem::path& out_file, std::string& error) {
    if (release.installer_url.empty() || release.installer_name.empty()) {
        error = "No installer is available for this release";
        return false;
    }
    const std::wstring url = core::utf8_to_wide(release.installer_url);
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    wchar_t host[256]{};
    wchar_t path[2048]{};
    parts.lpszHostName = host;
    parts.dwHostNameLength = static_cast<DWORD>(std::size(host));
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = static_cast<DWORD>(std::size(path));
    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &parts)) {
        error = "invalid installer URL";
        return false;
    }
    WinHttpHandle session;
    session.handle = WinHttpOpen(L"dynamic-island/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                 WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session.handle == nullptr) {
        error = "WinHttpOpen failed";
        return false;
    }
    WinHttpSetTimeouts(session.handle, static_cast<int>(kConnectTimeoutMs),
                       static_cast<int>(kConnectTimeoutMs), static_cast<int>(kReceiveTimeoutMs),
                       static_cast<int>(kReceiveTimeoutMs));
    WinHttpHandle connect;
    connect.handle = WinHttpConnect(session.handle, host, parts.nPort, 0);
    if (connect.handle == nullptr) {
        error = "connection failed";
        return false;
    }
    const DWORD flags = parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
    WinHttpHandle request;
    request.handle = WinHttpOpenRequest(connect.handle, L"GET", path, nullptr,
                                        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (request.handle == nullptr) {
        error = "request setup failed";
        return false;
    }
    const wchar_t* headers = L"User-Agent: dynamic-island\r\nAccept: application/octet-stream\r\n";
    if (!WinHttpSendRequest(request.handle, headers, static_cast<DWORD>(-1L),
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.handle, nullptr)) {
        error = "download failed (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    DWORD status = 0;
    DWORD status_size = sizeof(status);
    WinHttpQueryHeaders(request.handle, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size,
                        WINHTTP_NO_HEADER_INDEX);
    if (status < 200 || status >= 300) {
        error = "HTTP status " + std::to_string(status);
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(updates_dir, ec);
    const std::filesystem::path target = updates_dir / release.installer_name;
    std::ofstream stream(target, std::ios::binary | std::ios::trunc);
    if (!stream) {
        error = "cannot write '" + core::to_utf8(target) + "'";
        return false;
    }
    long long total = 0;
    bool ok = true;
    for (;;) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request.handle, &available)) {
            error = "download interrupted";
            ok = false;
            break;
        }
        if (available == 0) {
            break;
        }
        std::string chunk(available, '\0');
        DWORD read = 0;
        if (!WinHttpReadData(request.handle, chunk.data(), available, &read)) {
            error = "download read failed";
            ok = false;
            break;
        }
        chunk.resize(read);
        stream.write(chunk.data(), static_cast<std::streamsize>(chunk.size()));
        total += static_cast<long long>(read);
        if (!stream) {
            error = "writing the installer failed";
            ok = false;
            break;
        }
    }
    stream.close();
    if (!ok) {
        std::filesystem::remove(target, ec);
        return false;
    }
    if (total < kMinInstallerBytes) {
        std::filesystem::remove(target, ec);
        error = "downloaded installer is too small";
        return false;
    }
    out_file = target;
    return true;
}

std::filesystem::path default_updates_dir() {
    return core::Paths::resolve().cache_dir.parent_path() / "updates";
}

std::vector<MarkdownBlock> parse_markdown(std::string_view markdown) {
    std::vector<MarkdownBlock> blocks;
    std::string paragraph;
    std::string code;
    bool in_code = false;
    auto flush_paragraph = [&] {
        if (!paragraph.empty()) {
            MarkdownBlock block;
            block.kind = MarkdownBlock::Kind::Paragraph;
            block.text = core::utf8_to_wide(strip_inline_markup(paragraph));
            blocks.push_back(std::move(block));
            paragraph.clear();
        }
    };
    auto flush_code = [&] {
        if (!code.empty()) {
            MarkdownBlock block;
            block.kind = MarkdownBlock::Kind::Code;
            if (!code.empty() && code.back() == '\n') {
                code.pop_back();
            }
            block.text = core::utf8_to_wide(code);
            blocks.push_back(std::move(block));
        }
        code.clear();
    };
    std::size_t start = 0;
    while (start <= markdown.size()) {
        const std::size_t newline = markdown.find('\n', start);
        std::string line =
            newline == std::string_view::npos ? std::string(markdown.substr(start))
                                              : std::string(markdown.substr(start, newline - start));
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const std::string trimmed = trim(line);
        if (in_code) {
            if (trimmed.rfind("```", 0) == 0) {
                in_code = false;
                flush_code();
            } else {
                code += line;
                code.push_back('\n');
            }
        } else if (trimmed.rfind("```", 0) == 0) {
            flush_paragraph();
            in_code = true;
        } else if (trimmed.empty()) {
            flush_paragraph();
        } else if (trimmed[0] == '#') {
            flush_paragraph();
            std::size_t level = 0;
            while (level < trimmed.size() && trimmed[level] == '#' && level < 6) {
                ++level;
            }
            if (level < trimmed.size() && trimmed[level] == ' ') {
                MarkdownBlock block;
                block.kind = MarkdownBlock::Kind::Heading;
                block.level = static_cast<int>(level);
                block.text = core::utf8_to_wide(strip_inline_markup(trim(trimmed.substr(level + 1))));
                blocks.push_back(std::move(block));
            } else {
                paragraph = join_trimmed(paragraph, trimmed);
            }
        } else if (trimmed.size() >= 2 && (trimmed[0] == '-' || trimmed[0] == '*') &&
                   trimmed[1] == ' ') {
            flush_paragraph();
            MarkdownBlock block;
            block.kind = MarkdownBlock::Kind::Bullet;
            block.text = core::utf8_to_wide(strip_inline_markup(trim(trimmed.substr(2))));
            blocks.push_back(std::move(block));
        } else {
            paragraph = join_trimmed(paragraph, trimmed);
        }
        if (newline == std::string_view::npos) {
            break;
        }
        start = newline + 1;
    }
    if (in_code) {
        flush_code();
    }
    flush_paragraph();
    return blocks;
}

} // namespace island::widgets
