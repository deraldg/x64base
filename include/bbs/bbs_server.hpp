// @dottalk.file v1
// subsystem: bbs
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: AIF-052
// owner: member.derald
// status: supported

// bbs_server.hpp -- localhost, token-authenticated BBS/agent server (M4). Public API.
//
// SECURITY (load-bearing):
//   - binds 127.0.0.1 ONLY (never 0.0.0.0). In mirrored-mode WSL the loopback is shared with
//     Windows, so the *token* (M3 Argon2id) is the trust boundary, not the bind address.
//   - token auth is a hard gate before any capability; capabilities are RBAC-checked per request.
//   - the identity session is process-global and unlocked, so the accept loop is SERIALIZED
//     (one connection at a time). Requires M3 (real token crypto). Depends on M1 (board store).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dottalk::bbs {

// True when the three BBS tables and the member list are on disk and the list loads. Else false,
// and why names what is missing. serve() refuses to start without it.
bool store_ready(std::string& why);

// The explicit creation of a new store: BBS INIT and dottalk_bbsd --init-store. Creates the BBS
// tables and the starter member list, each only where none of its files exist; made says what.
// Refuses, and changes nothing, when either is there in part.
bool init_store(std::vector<std::string>& made, std::string& err);

// Blocking, single-threaded server. Binds 127.0.0.1:<port>, serves authenticated connections,
// bridges CHAT to the local Ollama at 127.0.0.1:11434 using <model>. Returns when a shutdown is
// requested by an owner connection (or on fatal socket error); `err` set on failure.
// The caller's identity session is saved on entry and restored on return.
bool serve(std::uint16_t port, const std::string& model, std::string& err);

} // namespace dottalk::bbs
