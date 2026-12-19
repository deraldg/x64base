#pragma once
// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: cli::canvas::oauth
// project: project.x64base.runtime
// lane: canvas_command
// owner: member.derald
// status: experimental

// canvas_oauth.hpp -- CANVAS's OAuth2 sign-in (AIF-198 C4, ruling CV-e).
// Design: docs/maintenance/CANVAS_COMMAND_SCOPING_V1.md section 18.
//
// Canvas's authorization-code flow (login/oauth2/auth, login/oauth2/token)
// with PKCE S256 and a loopback redirect (RFC 8252). A school's admin issues
// a developer key; CLIENT SET stores its id (and its secret, when the key is
// "confidential"); LOGIN signs in through the browser; the read verbs then
// use a short-lived access token that is refreshed on its own; LOGOUT
// revokes it at Canvas. The personal-token path (TOKEN SET) is unchanged:
// when a site has both, the OAuth2 sign-in is used.
//
// Files beside the token, per site, in the CANVAS state folder:
//   <slug>.client  plain JSON: client id, fixed port (0 = any), secret on file
//   <slug>.secret  the client secret, stored like the token (DPAPI / 0600)
//   <slug>.oauth   the sign-in (refresh + access token, expiry, user), stored
//                  like the token. Never printed.

#include "cli/lms/lms_core.hpp"

#include <sstream>
#include <string>

namespace cli::canvas::oauth {

// A sign-in is on file for this site.
bool present(const cli::lms::Provider& p, const cli::lms::Site& s);

// CANVAS CLIENT SET <client_id> [PORT <n>] | CLIENT SHOW | CLIENT CLEAR
void do_client(const cli::lms::Provider& p, std::istringstream& S);

// CANVAS LOGIN [PORT <n>] [WAIT <seconds>] [NOBROWSER] [SCOPES <scope> ...]
void do_login(const cli::lms::Provider& p, std::istringstream& S);

// CANVAS LOGOUT: revoke at Canvas (when the network is on), then forget locally.
void do_logout(const cli::lms::Provider& p);

// The STATUS lines for the client and the sign-in (no network).
void status_lines(const cli::lms::Provider& p, const cli::lms::Site& s);

// A usable access token for a read verb, refreshed first when it is within a
// minute of expiry (the network gate has already passed). Prints why on
// failure.
bool access_token(const cli::lms::Provider& p, const std::string& what, const cli::lms::Site& s,
                  std::string& token);

} // namespace cli::canvas::oauth
