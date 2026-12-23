// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns:
// project: project.x64base.local_ai
// lane: AIF-204
// owner: member.derald
// status: experimental

// include/cli/house_ai.hpp
//
// The one client for the house model server (AIF-204 phase A5, scoping doc
// section 4a): TALK and every LOCAL_AI agent reach it through here, never
// through BBS CHAT, so an agent never queues behind the daemon.
//
// Local only (AIF-187 ruling O-a): the endpoint is always 127.0.0.1, port
// 11434 or DOTTALK_TALK_PORT; a cloud model name is refused before any
// request. AI is optional: every caller has a plain answer for "no server".
#pragma once

#include <string>

namespace cli::house_ai {

int port();                                  // 11434, or DOTTALK_TALK_PORT
std::string endpoint();                      // "127.0.0.1:<port>"
bool is_cloud_model(const std::string& name);
std::string default_model();                 // DOTTALK_TALK_MODEL, or qwen3:8b (the GPU-resident tier)

// One HTTP/1.1 request to the loopback server. Returns the status code, or 0
// when no server answered (err says why); body is the reply, dechunked.
int http(const std::string& method, const std::string& path, const std::string& payload,
         std::string& body, std::string& err, int timeout_sec);

// The server's {"error": "..."} text, or the first 200 bytes of the body.
std::string server_error_text(const std::string& body);

// The server's version ("0.9.5"), or empty when none answers. Logged by
// LOCAL_AI agents, because two installs can share the port (section 4a).
std::string version(int timeout_sec = 5);

} // namespace cli::house_ai
