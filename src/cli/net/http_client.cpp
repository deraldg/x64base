// @dottalk.file v1
// subsystem: cli
// layer: support
// owns: cli::net::http_request
// project: project.x64base.runtime
// lane: moodle_command
// owner: member.derald
// status: experimental
//
// AIF-197 S0. Contract and redaction rules: http_client.hpp.

#include "cli/net/http_client.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <string>
#include <vector>

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <winhttp.h>
#  pragma comment(lib, "winhttp.lib")
#elif defined(DOTTALK_HAVE_CURL)
#  include <curl/curl.h>
#  include <mutex>
#endif

namespace cli::net {

namespace {

std::string lower(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s)
{
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    const auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

bool istarts_with(const std::string& s, std::size_t at, const std::string& word)
{
    if (at + word.size() > s.size()) return false;
    for (std::size_t i = 0; i < word.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(s[at + i])) !=
            std::tolower(static_cast<unsigned char>(word[i]))) return false;
    }
    return true;
}

// Mask from `from` up to the first character in `stops` (or end of text).
std::size_t mask_run(std::string& s, std::size_t from, const char* stops)
{
    std::size_t end = s.find_first_of(stops, from);
    if (end == std::string::npos) end = s.size();
    if (end > from) s.replace(from, end - from, "***");
    return from + 3;
}

[[maybe_unused]] void parse_header_block(const std::string& raw, std::vector<Header>& out)
{
    // Keep only the LAST response's headers (redirects send several blocks).
    std::size_t pos = 0;
    while (pos < raw.size()) {
        std::size_t eol = raw.find('\n', pos);
        if (eol == std::string::npos) eol = raw.size();
        std::string line = raw.substr(pos, eol - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        pos = eol + 1;
        if (line.rfind("HTTP/", 0) == 0) { out.clear(); continue; }
        const auto colon = line.find(':');
        if (colon == std::string::npos || colon == 0) continue;
        out.push_back(Header{trim(line.substr(0, colon)), trim(line.substr(colon + 1))});
    }
}

[[maybe_unused]] std::string upper(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

[[maybe_unused]] bool method_ok(const std::string& m)
{
    static const char* const kMethods[] = {"GET", "HEAD", "POST", "PUT", "PATCH", "DELETE"};
    for (const char* k : kMethods) if (m == k) return true;
    return false;
}

} // namespace

std::string HttpResponse::header(const std::string& name) const
{
    const std::string want = lower(name);
    for (const auto& h : headers) if (lower(h.name) == want) return h.value;
    return {};
}

bool parse_url(const std::string& url, UrlParts& out, std::string& err)
{
    out = UrlParts{};
    const auto sep = url.find("://");
    if (sep == std::string::npos) { err = "invalid URL (expected http:// or https://)"; return false; }
    out.scheme = lower(url.substr(0, sep));
    if (out.scheme == "https") { out.secure = true; out.port = 443; }
    else if (out.scheme == "http") { out.port = 80; }
    else { err = "invalid URL scheme '" + out.scheme + "' (only http and https)"; return false; }

    std::string rest = url.substr(sep + 3);
    if (const auto hash = rest.find('#'); hash != std::string::npos) rest.erase(hash);

    const auto auth_end = rest.find_first_of("/?");
    std::string authority = rest.substr(0, auth_end);
    out.path_and_query = (auth_end == std::string::npos) ? "/" : rest.substr(auth_end);
    if (out.path_and_query[0] == '?') out.path_and_query.insert(0, "/");

    if (authority.find('@') != std::string::npos) {
        err = "invalid URL (a user name or password in the URL is not accepted)";
        return false;
    }

    std::string port_text;
    if (!authority.empty() && authority[0] == '[') {
        const auto close = authority.find(']');
        if (close == std::string::npos) { err = "invalid URL (unclosed IPv6 bracket)"; return false; }
        out.host = authority.substr(1, close - 1);
        const std::string tail = authority.substr(close + 1);
        if (!tail.empty()) {
            if (tail[0] != ':') { err = "invalid URL (text after IPv6 host)"; return false; }
            port_text = tail.substr(1);
        }
    } else {
        const auto colon = authority.rfind(':');
        if (colon != std::string::npos) {
            out.host = authority.substr(0, colon);
            port_text = authority.substr(colon + 1);
        } else {
            out.host = authority;
        }
    }
    if (out.host.empty()) { err = "invalid URL (empty host)"; return false; }
    for (char c : out.host) {
        if (std::isspace(static_cast<unsigned char>(c))) { err = "invalid URL (space in host)"; return false; }
    }
    if (!port_text.empty()) {
        if (port_text.size() > 5 ||
            !std::all_of(port_text.begin(), port_text.end(),
                         [](char c) { return std::isdigit(static_cast<unsigned char>(c)); })) {
            err = "invalid URL (bad port)"; return false;
        }
        const unsigned long p = std::strtoul(port_text.c_str(), nullptr, 10);
        if (p == 0 || p > 65535) { err = "invalid URL (bad port)"; return false; }
        out.port = static_cast<unsigned>(p);
    }
    for (char c : out.path_and_query) {
        if (c == ' ' || c == '\r' || c == '\n') {
            err = "invalid URL (unencoded space or line break in path or query)";
            return false;
        }
    }
    return true;
}

bool is_loopback_host(const std::string& host_in)
{
    std::string h = lower(host_in);
    if (!h.empty() && h.front() == '[' && h.back() == ']') h = h.substr(1, h.size() - 2);
    if (h == "localhost" || h == "::1" || h == "0:0:0:0:0:0:0:1") return true;
    if (h.rfind("127.", 0) == 0) {
        int dots = 0;
        for (char c : h) {
            if (c == '.') ++dots;
            else if (!std::isdigit(static_cast<unsigned char>(c))) return false;
        }
        return dots == 3;
    }
    return false;
}

std::string redact(const std::string& text)
{
    std::string s = text;
    static const char* const kParams[] = {"wstoken=", "access_token=", "refresh_token=",
                                          "token=", "password=", "client_secret="};
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (istarts_with(s, i, "authorization:")) {
            std::size_t v = i + 14;
            while (v < s.size() && s[v] == ' ') ++v;
            mask_run(s, v, "\r\n");
            continue;
        }
        if (istarts_with(s, i, "bearer ")) {
            mask_run(s, i + 7, " \t\r\n\"',;&");
            continue;
        }
        const bool boundary = (i == 0) ||
            !(std::isalnum(static_cast<unsigned char>(s[i - 1])) || s[i - 1] == '_');
        if (!boundary) continue;
        for (const char* p : kParams) {
            const std::string key(p);
            if (istarts_with(s, i, key)) {
                i = mask_run(s, i + key.size(), "& \t\r\n\"',;") - 1;
                break;
            }
        }
    }
    return s;
}

std::string form_encode(const std::string& value)
{
    static const char* const kHex = "0123456789ABCDEF";
    std::string out;
    out.reserve(value.size() * 3);
    for (unsigned char c : value) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out.push_back(static_cast<char>(c));
        else if (c == ' ') out.push_back('+');
        else { out.push_back('%'); out.push_back(kHex[c >> 4]); out.push_back(kHex[c & 15]); }
    }
    return out;
}

// ---------------------------------------------------------------------------
#ifdef _WIN32

namespace {

std::wstring widen(const std::string& s)
{
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.c_str(), -1, nullptr, 0);
    UINT cp = CP_UTF8;
    DWORD flags = MB_ERR_INVALID_CHARS;
    if (n <= 0) { cp = CP_ACP; flags = 0; n = MultiByteToWideChar(cp, flags, s.c_str(), -1, nullptr, 0); }
    if (n <= 0) return {};
    std::wstring w(static_cast<std::size_t>(n - 1), L'\0');
    MultiByteToWideChar(cp, flags, s.c_str(), -1, w.data(), n);
    return w;
}

std::string narrow(const std::wstring& w)
{
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s(static_cast<std::size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, s.data(), n, nullptr, nullptr);
    return s;
}

std::string winhttp_error(const char* step)
{
    const DWORD e = GetLastError();
    std::string why;
    switch (e) {
        case ERROR_WINHTTP_TIMEOUT:              why = "timed out"; break;
        case ERROR_WINHTTP_NAME_NOT_RESOLVED:    why = "host name not resolved"; break;
        case ERROR_WINHTTP_CANNOT_CONNECT:       why = "cannot connect"; break;
        case ERROR_WINHTTP_SECURE_FAILURE:       why = "TLS certificate check failed"; break;
        case ERROR_WINHTTP_CONNECTION_ERROR:     why = "connection reset"; break;
        default:                                 why = "error " + std::to_string(e); break;
    }
    return std::string(step) + " failed: " + why;
}

struct Handle {
    HINTERNET h = nullptr;
    ~Handle() { if (h) WinHttpCloseHandle(h); }
};

} // namespace

bool available() { return true; }
const char* backend_name() { return "winhttp"; }

bool http_request(const HttpRequest& req, HttpResponse& resp, std::string& err)
{
    resp = HttpResponse{};
    const std::string method = upper(req.method);
    if (!method_ok(method)) { err = "unsupported HTTP method '" + method + "'"; return false; }
    UrlParts u;
    if (!parse_url(req.url, u, err)) { err = redact(err); return false; }

    const bool loop = is_loopback_host(u.host);
    Handle session;
    session.h = WinHttpOpen(L"DotTalk++",
                            loop ? WINHTTP_ACCESS_TYPE_NO_PROXY : WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session.h) { err = winhttp_error("WinHttpOpen"); return false; }
    const int t = static_cast<int>(req.timeout_ms ? req.timeout_ms : 30000);
    WinHttpSetTimeouts(session.h, t, t, t, t);

    Handle connect;
    connect.h = WinHttpConnect(session.h, widen(u.host).c_str(),
                               static_cast<INTERNET_PORT>(u.port), 0);
    if (!connect.h) { err = winhttp_error("WinHttpConnect"); return false; }

    Handle request;
    request.h = WinHttpOpenRequest(connect.h, widen(method).c_str(),
                                   widen(u.path_and_query).c_str(), nullptr,
                                   WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                   u.secure ? WINHTTP_FLAG_SECURE : 0);
    if (!request.h) { err = winhttp_error("WinHttpOpenRequest"); return false; }
    if (!req.follow_redirects) {
        DWORD feature = WINHTTP_DISABLE_REDIRECTS;
        if (!WinHttpSetOption(request.h, WINHTTP_OPTION_DISABLE_FEATURE, &feature, sizeof(feature))) {
            err = winhttp_error("WinHttpSetOption(DISABLE_REDIRECTS)");
            return false;
        }
    }

    std::string hdrs;
    for (const auto& h : req.headers) hdrs += h.name + ": " + h.value + "\r\n";
    if (!req.body.empty() && !req.content_type.empty()) hdrs += "Content-Type: " + req.content_type + "\r\n";
    const std::wstring whdrs = widen(hdrs);

    BOOL ok = WinHttpSendRequest(
        request.h,
        whdrs.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : whdrs.c_str(),
        whdrs.empty() ? 0 : static_cast<DWORD>(-1L),
        req.body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(req.body.data()),
        static_cast<DWORD>(req.body.size()), static_cast<DWORD>(req.body.size()), 0);
    if (!ok) { err = winhttp_error("send"); return false; }
    if (!WinHttpReceiveResponse(request.h, nullptr)) { err = winhttp_error("receive"); return false; }

    DWORD status = 0, sz = sizeof(status);
    WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
    resp.status = static_cast<int>(status);

    DWORD raw_sz = 0;
    WinHttpQueryHeaders(request.h, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX,
                        WINHTTP_NO_OUTPUT_BUFFER, &raw_sz, WINHTTP_NO_HEADER_INDEX);
    if (raw_sz > 0) {
        std::wstring raw(raw_sz / sizeof(wchar_t), L'\0');
        if (WinHttpQueryHeaders(request.h, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX,
                                raw.data(), &raw_sz, WINHTTP_NO_HEADER_INDEX)) {
            raw.resize(raw_sz / sizeof(wchar_t));
            parse_header_block(narrow(raw), resp.headers);
        }
    }
    resp.content_type = resp.header("Content-Type");

    if (method != "HEAD") {
        for (;;) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(request.h, &avail)) { err = winhttp_error("read"); return false; }
            if (avail == 0) break;
            std::string buf(avail, '\0');
            DWORD got = 0;
            if (!WinHttpReadData(request.h, buf.data(), avail, &got)) { err = winhttp_error("read"); return false; }
            resp.body.append(buf.data(), got);
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
#elif defined(DOTTALK_HAVE_CURL)

namespace {

std::size_t on_body(char* p, std::size_t sz, std::size_t n, void* ud)
{
    static_cast<std::string*>(ud)->append(p, sz * n);
    return sz * n;
}

std::size_t on_header(char* p, std::size_t sz, std::size_t n, void* ud)
{
    static_cast<std::string*>(ud)->append(p, sz * n);
    return sz * n;
}

} // namespace

bool available() { return true; }
const char* backend_name() { return "libcurl"; }

bool http_request(const HttpRequest& req, HttpResponse& resp, std::string& err)
{
    resp = HttpResponse{};
    const std::string method = upper(req.method);
    if (!method_ok(method)) { err = "unsupported HTTP method '" + method + "'"; return false; }
    UrlParts u;
    if (!parse_url(req.url, u, err)) { err = redact(err); return false; }

    static std::once_flag once;
    std::call_once(once, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });

    CURL* c = curl_easy_init();
    if (!c) { err = "libcurl init failed"; return false; }

    std::string raw_headers;
    curl_slist* hl = nullptr;
    for (const auto& h : req.headers) hl = curl_slist_append(hl, (h.name + ": " + h.value).c_str());
    if (!req.body.empty() && !req.content_type.empty())
        hl = curl_slist_append(hl, ("Content-Type: " + req.content_type).c_str());

    curl_easy_setopt(c, CURLOPT_URL, req.url.substr(0, req.url.find('#')).c_str());
    curl_easy_setopt(c, CURLOPT_USERAGENT, "DotTalk++");
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, static_cast<long>(req.timeout_ms ? req.timeout_ms : 30000));
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, req.follow_redirects ? 1L : 0L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
#endif
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
    if (is_loopback_host(u.host)) curl_easy_setopt(c, CURLOPT_NOPROXY, "*");
    if (hl) curl_easy_setopt(c, CURLOPT_HTTPHEADER, hl);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_body);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &resp.body);
    curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, on_header);
    curl_easy_setopt(c, CURLOPT_HEADERDATA, &raw_headers);

    if (method == "HEAD") {
        curl_easy_setopt(c, CURLOPT_NOBODY, 1L);
    } else if (method != "GET") {
        curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, method.c_str());
    }
    if (!req.body.empty()) {
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, req.body.data());
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(req.body.size()));
        if (method != "POST") curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, method.c_str());
    }

    const CURLcode rc = curl_easy_perform(c);
    bool result = true;
    if (rc != CURLE_OK) {
        err = redact(std::string("request failed: ") + curl_easy_strerror(rc));
        result = false;
    } else {
        long code = 0;
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
        resp.status = static_cast<int>(code);
        parse_header_block(raw_headers, resp.headers);
        resp.content_type = resp.header("Content-Type");
    }
    curl_slist_free_all(hl);
    curl_easy_cleanup(c);
    return result;
}

// ---------------------------------------------------------------------------
#else

bool available() { return false; }
const char* backend_name() { return "none"; }

bool http_request(const HttpRequest&, HttpResponse& resp, std::string& err)
{
    resp = HttpResponse{};
    err = "this build has no HTTP support (Windows uses WinHTTP; other platforms need libcurl at build time)";
    return false;
}

#endif

} // namespace cli::net
