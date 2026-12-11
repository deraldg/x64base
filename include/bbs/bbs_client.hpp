// @dottalk.file v1
// subsystem: bbs
// layer: header
// owns:
// project: project.x64base.runtime
// lane: AIF-191
// owner: member.derald
// status: candidate

#pragma once
// include/bbs/bbs_client.hpp
// The client side of the dottalk_bbsd line protocol, for BBS REMOTE (AIF-191, 2026-12-11).
//
// Until this existed the only socket clients were Python tools (tools/bbs/bbs_match.py), and a
// person running dottalkpp on their own machine could post only to their OWN local store. This
// lets the CLI talk to a daemon on another host -- in practice Grimwood over Tailscale, where
// `tailscale serve` forwards the tailnet port to the loopback daemon.
//
// One connection per exchange, like BbsClient in bbs_match.py: the daemon serves one connection
// at a time and drops idle ones, so a client must never hold a socket between commands.
//
// The wire is plain text. It is meant to cross Tailscale (WireGuard-encrypted) or loopback,
// never the open internet.

#include <cstdint>
#include <string>
#include <vector>

namespace dottalk::bbs {

inline constexpr std::uint16_t kDefaultBbsPort = 8765;

// One reply from the daemon: every line up to the lone "." terminator.
struct WireReply {
    bool ok = false;                  // first line starts with "OK"
    std::vector<std::string> lines;   // all lines, the OK/ERR line first
};

// Split "host", "host:port", "[v6]" or "[v6]:port". False + err on a bad port or empty host.
bool parse_host_port(const std::string& in, std::string& host, std::uint16_t& port, std::string& err);

// Connect (name lookup included, so a MagicDNS name works), send `first` (AUTH ... or
// SETUP ...), and if its reply is OK send each of `commands` in turn, then QUIT. `replies`
// gets the first line's reply followed by one per command sent. False + err when the
// connection itself fails; a refusal from the daemon is a reply with ok == false, not an error.
bool wire_exchange(const std::string& host, std::uint16_t port, const std::string& first,
                   const std::vector<std::string>& commands, std::vector<WireReply>& replies,
                   std::string& err, int timeout_sec = 30);

// True when `s` can travel as one whitespace-delimited field of the line protocol.
bool wire_token_ok(const std::string& s);

} // namespace dottalk::bbs
