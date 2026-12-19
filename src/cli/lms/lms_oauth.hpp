// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: cli::lms::oauth
// project: project.x64base.runtime
// lane: canvas_command
// owner: member.derald
// status: experimental
//
// AIF-198 C4: the vendor-neutral half of an OAuth 2.0 sign-in for a native
// (command-line) app, as RFC 8252 describes it: the user's own browser signs
// in, the authorization server redirects back to a one-shot listener on the
// loopback interface, and PKCE (RFC 7636, S256) ties the code to this
// process. Design: docs/maintenance/CANVAS_COMMAND_SCOPING_V1.md section 18
// (ruling CV-e).
//
// What lives here knows nothing about Canvas: random values, PKCE, the
// listener, and form/query decoding. Which URLs to call and what the token
// answer means stay with the adapter (src/cli/canvas_oauth.cpp).
//
// The listener binds 127.0.0.1 only, answers one request for the callback
// path (anything else gets 404 and the wait goes on), never runs a script
// and sends Cache-Control: no-store and Referrer-Policy: no-referrer, so the
// code in the address does not travel on.

#pragma once

#include <cstddef>
#include <map>
#include <string>

namespace cli::lms::oauth {

// base64url without padding (RFC 4648 section 5).
std::string b64url(const unsigned char* data, std::size_t n);

// `nbytes` from the system CSPRNG (libsodium), as base64url.
std::string random_b64url(std::size_t nbytes);

// PKCE: a 43-character verifier (32 random bytes) and its S256 challenge.
std::string pkce_verifier();
std::string pkce_challenge_s256(const std::string& verifier);

// Constant-time equality for state values.
bool same_secret(const std::string& a, const std::string& b);

// "a=1&b=x%20y" -> {a:1, b:"x y"}; '+' is a space. Later keys win.
std::map<std::string, std::string> parse_query(const std::string& q);
std::string percent_decode(const std::string& s);

// One-shot HTTP listener on 127.0.0.1.
class LoopbackListener {
public:
    LoopbackListener() = default;
    ~LoopbackListener();
    LoopbackListener(const LoopbackListener&) = delete;
    LoopbackListener& operator=(const LoopbackListener&) = delete;

    // port 0 = any free port. False with `err` when the port cannot be bound.
    bool open(unsigned port, std::string& err);
    unsigned port() const { return port_; }

    // Waits up to `timeout_s` seconds for GET <path>?..., then answers it with
    // `page` (HTML) and returns its query. Other requests get 404 and the wait
    // goes on. False with `err` on timeout or a socket failure.
    bool wait(const std::string& path, int timeout_s, std::map<std::string, std::string>& query,
              const std::string& page, std::string& err);

private:
    long long sock_ = -1;
    unsigned port_ = 0;
    bool net_up_ = false;
};

} // namespace cli::lms::oauth
