// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: cli::net::http_request
// project: project.x64base.runtime
// lane: moodle_command
// owner: member.derald
// status: experimental
//
// AIF-197 S0: the one HTTP client the CLI's network commands share (WEB,
// MOODLE, M365). Scoping: docs/maintenance/MOODLE_COMMAND_SCOPING_V1.md
// ("Shared helper") and the M365 lane's amended ruling M-k.
//
// Contract:
//   - http_request() returns false only for a TRANSPORT failure (bad URL,
//     DNS, TLS, timeout, no backend). Any HTTP status, 4xx/5xx included,
//     returns true with status, headers and body filled in; the caller
//     decides what the status means (HttpResponse::ok() is "any 2xx").
//   - The NETWORK GATE IS NOT HERE. Every calling command checks
//     identity + cli::security::authorize_external_process first.
//   - Error text never carries a credential: every message passes through
//     redact(), which masks Authorization values, Bearer tokens and the
//     token=, access_token=, wstoken= query/form parameters.
//   - https certificate errors are fatal; there is no "insecure" switch.
//   - Loopback hosts (localhost, 127.0.0.1, ::1) bypass any proxy.
//   - Backends: WinHTTP on Windows; libcurl elsewhere when the build found
//     it (DOTTALK_HAVE_CURL). Without a backend, http_request() fails with
//     a message that says so, and available() is false.

#pragma once

#include <string>
#include <vector>

namespace cli::net {

struct Header {
    std::string name;
    std::string value;
};

struct HttpRequest {
    std::string method = "GET";       // GET, HEAD, POST, PUT, PATCH, DELETE
    std::string url;                  // http(s)://host[:port][/path][?query]
    std::vector<Header> headers;      // sent as given (Authorization, Prefer, ...)
    std::string body;                 // sent when non-empty
    std::string content_type;         // Content-Type for body, when non-empty
    unsigned timeout_ms = 30000;      // per-request: connect, send and receive
    // false: a 3xx comes back as the response (status + Location) instead of
    // being followed. Callers that send a token set it, so a redirect can
    // never carry the token to another host (AIF-198 C2).
    bool follow_redirects = true;
};

struct HttpResponse {
    int status = 0;
    std::string content_type;
    std::vector<Header> headers;      // final response only (after redirects)
    std::string body;

    bool ok() const { return status >= 200 && status < 300; }
    // First header with this name, case-insensitive; empty when absent.
    std::string header(const std::string& name) const;
};

struct UrlParts {
    std::string scheme;               // "http" or "https", lower case
    std::string host;                 // without brackets for IPv6
    unsigned port = 0;                // explicit or scheme default
    std::string path_and_query;       // "/" at least; query kept, fragment dropped
    bool secure = false;
};

// Portable URL cracking. Refuses: schemes other than http/https, userinfo
// ("user:pass@host" -- a credential in a URL is never accepted), an empty
// host, a bad port. The query string survives untouched; the caller does
// any percent-encoding.
bool parse_url(const std::string& url, UrlParts& out, std::string& err);

// localhost, 127.0.0.0/8, ::1 (case-insensitive, brackets allowed).
bool is_loopback_host(const std::string& host);

// Mask credentials in text meant for a person or a log.
std::string redact(const std::string& text);

// Form-encode one value (application/x-www-form-urlencoded).
std::string form_encode(const std::string& value);

// True when this build has an HTTP backend; backend_name() says which.
bool available();
const char* backend_name();

bool http_request(const HttpRequest& req, HttpResponse& resp, std::string& err);

} // namespace cli::net
