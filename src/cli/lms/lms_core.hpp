// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: cli::lms
// project: project.x64base.runtime
// lane: canvas_command
// owner: member.derald
// status: experimental
//
// AIF-198 C0: the shared core of the LMS read adapters (MOODLE now, CANVAS
// next, others later). Pulled out of src/cli/cmd_moodle.cpp with no change in
// MOODLE's behaviour. Design: docs/maintenance/CANVAS_COMMAND_SCOPING_V1.md
// section 10 (ruling CV-b).
//
// What lives here is vendor-neutral: one remembered site per adapter, one
// token per site (DPAPI on Windows, mode 0600 elsewhere), the identity and
// network gates, the selfdoc record, the x64 table writer that reads its
// shape from a schema_json_v1 file, and the small JSON and time helpers.
// What each LMS speaks on the wire stays in its own command file.
//
// The network gate is enforced here (network_ok), never in cli::net.

#pragma once

#include <nlohmann/json.hpp>

#include <filesystem>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace cli::lms {

// One adapter's fixed names. Every string a user sees that names the
// command comes from `verb`, so MOODLE's messages are unchanged.
struct Provider {
    const char* verb;           // "MOODLE": command keyword, message prefix
    const char* dir;            // "moodle": state, schema and DATA/lms sub-folder
    const char* state_env;      // "X64BASE_MOODLE_STATE": override for the state folder
    const char* site_env;       // "X64BASE_MOODLE_SITE": overrides site.txt for one process, writes nothing
    const wchar_t* dpapi_desc;  // L"x64base moodle token": DPAPI description
    const char* product;        // "Moodle": the LMS name in prompts and hints
    bool asks_expiry = false;   // TOKEN SET also asks the token's expiry date (Canvas, ruling CV-d)
    const char* free_verbs = "USAGE, STATUS and OUTBOX";   // named in the identity refusal
};

// --- text -------------------------------------------------------------------
std::string upper(std::string s);
std::string lower(std::string s);
std::string trim(const std::string& s);
bool all_digits(const std::string& s);

// "<VERB> <line>" on stdout.
void say(const Provider& p, const std::string& line);

// --- site and token state -----------------------------------------------------
struct Site {
    std::string url;     // no trailing slash
    std::string slug;    // host[-port]
    bool loopback = false;
};

std::filesystem::path state_dir(const Provider& p);
std::filesystem::path site_file(const Provider& p);
std::filesystem::path token_file(const Provider& p, const Site& s);

// http(s) only; plain http only on a loopback host.
bool make_site(const std::string& raw, Site& out, std::string& err);
bool load_site(const Provider& p, Site& out, std::string& err);
// The value of Provider::site_env when set and non-empty, else nullptr.
const char* site_override(const Provider& p);

enum class TokenKind { None, Protected, Plain };

// Returns the token and how it was stored. Never prints it.
TokenKind load_token(const Provider& p, const Site& s, std::string& token, std::string& err);
bool save_token(const Provider& p, const Site& s, const std::string& token, std::string& err);

// Any small secret file, stored like the token (DPAPI on Windows, mode 0600
// elsewhere, atomic replace). The token, the OAuth2 client secret and the
// OAuth2 refresh/access tokens all go through these (AIF-198 C4).
// `redo` names the command that writes the file again, for error text.
TokenKind load_protected(const Provider& p, const std::filesystem::path& path, std::string& text,
                         std::string& err, const std::string& redo);
bool save_protected(const Provider& p, const std::filesystem::path& path, const std::string& text,
                    std::string& err);

// Token expiry (only when Provider::asks_expiry): <slug>.expires beside the
// token, one line YYYY-MM-DD as the user typed it at TOKEN SET.
std::filesystem::path expiry_file(const Provider& p, const Site& s);
std::string load_expiry(const Provider& p, const Site& s);          // "" when none
// Days from today (UTC) to the expiry date; kNoExpiry when unknown.
constexpr int kNoExpiry = -1000000;
int days_until(const std::string& yyyy_mm_dd);
bool valid_date(const std::string& yyyy_mm_dd);
// Warn this many days ahead (STATUS and every network verb).
constexpr int kExpiryWarnDays = 7;

// --- gates ----------------------------------------------------------------------
// The permission the network verbs need (owner exempt; AI members refused).
constexpr const char* kPerm = "host.shell";

bool identity_ok(const Provider& p, const std::string& what);
// Identity, then DOTTALK_ALLOW_HOST_COMMANDS + DOTTALK_ALLOW_NETWORK, then
// cli::security::authorize_external_process.
bool network_ok(const Provider& p, const std::string& what);

// Network gate + site + token (plain token files only for loopback on
// Windows) + expiry (refused after the recorded date, warned before).
// Prints the reason and returns false when any step fails.
bool open_credentials(const Provider& p, const std::string& what, Site& site, std::string& token);
// The token half of open_credentials (no gate, no site load): for an adapter
// that first checks whether another sign-in (OAuth2) applies.
bool token_credentials(const Provider& p, const std::string& what, const Site& site, std::string& token);

// --- selfdoc --------------------------------------------------------------------
// One event per network call: never the token, never row contents.
// `call_key` names the call field ("wsfunction" for Moodle, "endpoint" for REST).
void record(const Provider& p, const Site& s, const std::string& verb, const char* call_key,
            const std::string& call, int status, std::size_t rows, const std::string& result);

// --- tables -----------------------------------------------------------------------
using Row = std::map<std::string, std::string>;

std::filesystem::path schema_path(const Provider& p, const std::string& table);
std::filesystem::path table_dir(const Provider& p, const std::string& slug);

// Replace the table whole and write the rows. The shape comes from
// SCHEMAS/<dir>/<table>.schema.json; SITE and PULLED_AT are filled in.
bool write_table(const Provider& p, const Site& s, const std::string& table,
                 const std::vector<Row>& rows, const std::string& pulled_at, std::string& err);

// --- time (all stamps YYYYMMDDHHMMSS, UTC) -------------------------------------------
std::string now_stamp();
std::string unix_to_stamp(long long secs);
std::string show_stamp(const std::string& st);   // for printed lists only

// --- JSON -----------------------------------------------------------------------------
// Scalar -> text. null and missing -> "" (blank -> NULL over ODBC).
std::string jtext(const nlohmann::json& o, const char* key);
long long jint(const nlohmann::json& o, const char* key);
std::string jtime(const nlohmann::json& o, const char* key);   // Unix seconds -> stamp
std::string jbool(const nlohmann::json& o, const char* key);   // "T", "F" or ""

// Strips HTML tags, collapses white space, decodes the common entities, cuts
// to max_len.
std::string plain(const std::string& html, std::size_t max_len);

// ISO 8601 ("2026-12-20T07:59:00Z", "...+02:00", fractions ignored) -> stamp
// in UTC; "" when null, missing or unreadable.
std::string iso_to_stamp(const std::string& iso);
std::string jiso(const nlohmann::json& o, const char* key);
// A number (or numeric string) as plain text for an N field; "" when null.
std::string jnum(const nlohmann::json& o, const char* key);

// --- REST reads: Bearer token, paging, throttling (doc section 6) ----------------------
// Used by CANVAS first; vendor-neutral (Link header, Retry-After, 429).
constexpr int kMaxPages = 100;          // per verb call; the rest is reported, not read
constexpr int kPerPage = 100;
constexpr int kMaxThrottleTries = 4;    // waits before giving up on 429 / 403 throttle

struct RestStats {
    int requests = 0;       // HTTP requests sent (pages + retries)
    int pages = 0;          // 2xx pages read
    int retries = 0;        // throttle waits
    int status = 0;         // last HTTP status (0 = not sent)
    bool capped = false;    // stopped at kMaxPages with more to read
    std::string cost;       // last X-Request-Cost
    std::string remaining;  // last X-Rate-Limit-Remaining
};

// The URL a Link header gives for `rel` ("next"), or "".
std::string link_rel(const std::string& link_header, const std::string& rel);
// Scheme, host and port of `url` equal the site's. The token only ever goes
// to the configured site: a Link or redirect elsewhere is refused.
bool same_origin(const Site& s, const std::string& url, std::string& err);

// Turns an HTTP error into words: the server's errors[].message or message
// (redacted), plus `hint` when the caller has one for this status.
using RestHint = std::function<std::string(int status, const std::string& message)>;

// GET site.url + path_and_query (per_page added when absent), then every
// rel="next" page on the same origin, up to kMaxPages. JSON arrays are
// appended element by element to `items`; a JSON object is appended whole.
// Redirects are not followed (a 3xx is an error naming where it pointed).
// The token travels only in the Authorization header.
bool rest_get_all(const Site& s, const std::string& token, const std::string& path_and_query,
                  std::vector<nlohmann::json>& items, RestStats& st, std::string& err,
                  const RestHint& hint = {});

// --- shared local verbs ------------------------------------------------------------------
// The LabTalk LMS outbox (local only).
std::filesystem::path outbox_dir();
void do_outbox(const Provider& p);

// <VERB> SITE [<url>]
void do_site(const Provider& p, std::istringstream& S);

// <VERB> TOKEN SET | TOKEN CLEAR. `shape_ok` checks a pasted token;
// `shape_hint` finishes "that does not look like a <product> token (...)".
void do_token(const Provider& p, std::istringstream& S,
              const std::function<bool(const std::string&)>& shape_ok, const std::string& shape_hint);

// The STATUS lines every adapter shares; `tables` are listed when present.
// `extra`, when given, prints the adapter's own lines after the token lines.
void do_status(const Provider& p, const std::vector<const char*>& tables,
               const std::function<void(const Site&)>& extra = {});

// CALENDAR [DAYS n]: 30 when absent, -1 when malformed.
int parse_days(std::istringstream& S);

} // namespace cli::lms
