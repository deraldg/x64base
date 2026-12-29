// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: M365
// project: project.x64base.runtime
// lane: m365_command
// owner: member.derald
// status: experimental

// @dottalk.usage v1
// owner: DOT|M365
// command: M365
// category: network
// status: experimental
// noargs: usage
// effect: network
// mutates: x64-tables-under-DATA/m365
// usage-access: M365 USAGE
// summary:
//   Read your Microsoft 365 or personal Microsoft account through Microsoft
//   Graph. Optional connector: needs a Microsoft account and network access.
//   Signs in, shows your profile, lists your calendar, your Inbox (headers only)
//   and your OneDrive folders, and sends a plain-text mail from your own account.
//
// usage:
//   M365 USAGE
//   M365 STATUS
//   M365 AUTH [DEVICE] [FOR <CAL|MAIL|FILES|SEND> ...] [TENANT <common|organizations|consumers|tenant-id>]
//   M365 LOGOUT
//   M365 ME
//   M365 LIST CAL [DAYS <n>] [INTO [<table>]]
//   M365 LIST MAIL [TOP <n>] [INTO [<table>]]
//   M365 LIST FILES [INTO [<table>]] [PATH <folder>]
//   M365 SEND FROM <body-file> [TO <address>] SUBJECT <text to end of line>
//
// examples:
//   M365 STATUS
//   M365 AUTH
//   M365 ME
//   M365 AUTH FOR CAL
//   M365 AUTH DEVICE FOR CAL
//   M365 LIST CAL DAYS 14
//   M365 AUTH FOR MAIL FILES
//   M365 LIST MAIL TOP 20
//   M365 LIST FILES PATH Documents/School
//   M365 LIST CAL DAYS 14 INTO
//   M365 LIST MAIL TOP 50 INTO MYMAIL
//   M365 AUTH FOR SEND
//   M365 SEND FROM note.txt SUBJECT Test from DotTalk++
//   M365 LOGOUT
//
// notes:
//   M365 with no arguments shows usage.
//   USAGE and STATUS make no network request, need no permission, and never print a token.
//   AUTH opens your own browser at Microsoft's sign-in page and waits up to 5 minutes. The answer comes back to this machine only (http://localhost).
//   AUTH DEVICE is for a machine without a browser: it prints a web address and a code; open the address in any browser, enter the code and sign in. The code lasts 15 minutes. Never enter a code that somebody else sent you: it signs them in as you. Many organizations block this kind of sign-in.
//   A registration of your own needs the address http://localhost under Mobile and desktop applications for AUTH, and Allow public client flows = Yes for AUTH DEVICE.
//   ME needs the permission User.Read, which AUTH asks for.
//   LIST CAL needs Calendars.Read; grant it once with M365 AUTH FOR CAL. Each verb asks only for its own permission.
//   LIST MAIL needs Mail.Read (M365 AUTH FOR MAIL); LIST FILES needs Files.Read (M365 AUTH FOR FILES). FOR takes several words: M365 AUTH FOR CAL MAIL FILES.
//   LIST MAIL shows the newest Inbox messages (TOP, default 10, 1 to 50): received time, * for unread, sender and subject. Message bodies are never fetched.
//   INTO saves the list as an x64 table instead of printing it: M365CAL, M365MAIL or M365FILES, or the name given (letters, digits and _, starting with a letter, at most 30). Tables go to DATA/m365/ (kept out of git: the rows are your own mail, calendar and file names). The shape comes from SCHEMAS/m365/M365CAL|M365MAIL|M365FILES.schema.json. Times are stored in UTC. INTO replaces a table there only if M365 wrote it (same fields) and nothing else shares its name (an index, for example); otherwise it refuses and names ERASE. LIST FILES takes INTO before PATH, because PATH reads to end of line.
//   SEND needs Mail.Send (M365 AUTH FOR SEND), the only write permission M365 asks for. It sends a plain-text mail from the signed-in account through Graph and saves it in Sent Items. TO is one address and defaults to your own (the signed-in account). SUBJECT is last and reads to end of line. The body file is plain text, at most 128 KB. There is no fallback to SMTP: if M365 cannot send, it says so and names SMTP SEND.
//   LIST FILES lists one OneDrive folder (the top folder by default; PATH names a folder under it, with / between names). Folders first, then files by name, at most 500 items. A PATH with .. or any of \ : * ? " < > | is refused.
//   LIST CAL shows events from now through the next DAYS days (default 7, 1 to 31), in this computer's local time; all-day events show the date only. At most 200 events are listed.
//   School and work accounts: your organization may require an administrator to approve this app before you can sign in ("Need admin approval"). Ask your IT admin, or use a personal Microsoft account.
//   Sign-in is done by tools/m365/m365_token.py with Microsoft's MSAL library (pip install msal msal-extensions).
//   The sign-in is kept encrypted (DPAPI on Windows) under %LOCALAPPDATA%\x64base\m365; LOGOUT removes it.
//   The access token lives only in this process's memory.
//   The app's client ID is public, as for every public-client app; it names the app and grants nothing by itself. Set DOTTALK_M365_CLIENT_ID to use your own registration.
//   Network verbs need DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1, and the host.shell permission.
//   AI members may run USAGE and STATUS only.
//   ODBC remains the path for Excel, Access and DBeaver; M365 is for the Microsoft 365 data itself.
//
// risk:
//   network_access: AUTH ME LIST SEND
//   launches_external_process: python + tools/m365/m365_token.py (AUTH LOGOUT ME LIST SEND)
//   writes_filesystem: AUTH LOGOUT (the encrypted sign-in cache); LIST ... INTO (its tables under DATA/m365/)
//   reads_local_filesystem: SEND reads the body file
//   sends_outbound_mail: SEND
//   mutates_table_data: LIST ... INTO (its own tables under DATA/m365/ only)
//   mutates_remote: SEND (one mail, saved to Sent Items)
//   personal_data: yes (own profile, calendar, mail headers and file names). Plain LIST, ME and AUTH print and store nothing; LIST ... INTO saves the rows (event subjects and locations, mail senders' names and addresses and subjects, file names) to an x64 table under DATA/m365/, kept out of git. The rows stay on this machine; INTO sends nothing anywhere. The selfdoc event log records the verb and HTTP status only, never row contents or the token
//
// related:
//   SMTP
//   WEB
//   MOODLE
//

// AIF-199, slices S1-S5. Design and approved rulings M-a..M-l:
// docs/maintenance/X64BASE_M365_GRAPH_COMMAND_SCOPING_V1.md.
//
// SPLIT OF WORK (ruling M-c). OAuth -- sign-in, refresh, the encrypted
// cache -- is done by Microsoft's MSAL in a Python helper, the same shape as
// SMTP over smtp_probe.py. This file never sees a refresh token. It asks the
// helper for a short-lived access token over a pipe, keeps it in memory, and
// calls Graph through the shared cli::net::http_request (AIF-197 S0).
//
// The helper's stdout carries the access token, so it is read through a pipe
// and never written anywhere. Its stderr is the user's console: sign-in
// instructions and plain-words errors appear there directly.

#include "cli/bulk_rows.hpp"
#include "cli/append_fence.hpp"
#include "cli/external_process_policy.hpp"
#include "cli/lms/lms_core.hpp"
#include "cli/net/http_client.hpp"
#include "common/path_state.hpp"
#include "identity/identity_admin.hpp"
#include "selfdoc/event_record.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase/fields.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#ifndef _WIN32
#  include <sys/wait.h>
#else
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#endif

using xbase::DbArea;
using nlohmann::json;

extern "C" xbase::XBaseEngine* shell_engine();   // as cmd_use.cpp declares it
namespace fs = std::filesystem;

namespace {

constexpr const char* kVerb = "M365";
constexpr const char* kPerm = "host.shell";
constexpr const char* kGraph = "https://graph.microsoft.com/v1.0";
constexpr const char* kScopeMe = "User.Read";
constexpr const char* kScopeCal = "Calendars.Read";
constexpr const char* kScopeMail = "Mail.Read";
constexpr const char* kScopeFiles = "Files.Read";
constexpr const char* kScopeSend = "Mail.Send";
constexpr std::uintmax_t kSendMaxBody = 128 * 1024;
constexpr std::size_t kSendMaxSubject = 255;
constexpr int kMailDefaultTop = 10;
constexpr int kMailMaxTop = 50;
constexpr std::size_t kFilesMax = 500;

// The words AUTH FOR and LIST accept, and the permission each one needs.
struct Area { const char* word; const char* scope; };
constexpr Area kAreas[] = {{"CAL", kScopeCal}, {"MAIL", kScopeMail}, {"FILES", kScopeFiles}, {"SEND", kScopeSend}};
constexpr int kCalDefaultDays = 7;
constexpr int kCalMaxDays = 31;
constexpr std::size_t kCalMaxEvents = 200;

// Helper exit codes (dottalkpp/tools/m365/m365_token.py).
enum HelperExit {
    kOk = 0, kError = 1, kNoAccount = 2, kInteraction = 3, kAdminConsent = 4,
    kDeclined = 5, kNotConfigured = 6, kNoMsal = 7, kNoSecureStore = 8, kAppSetup = 9,
};

std::string upper(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string lower(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

void say(const std::string& line) { std::cout << kVerb << " " << line << "\n"; }

void usage()
{
    std::cout
        << "Usage:\n"
        << "  M365 USAGE\n"
        << "  M365 STATUS\n"
        << "  M365 AUTH [DEVICE] [FOR <CAL|MAIL|FILES|SEND> ...] [TENANT <common|organizations|consumers|tenant-id>]\n"
        << "  M365 LOGOUT\n"
        << "  M365 ME\n"
        << "  M365 LIST CAL [DAYS <n>] [INTO [<table>]]\n"
        << "  M365 LIST MAIL [TOP <n>] [INTO [<table>]]\n"
        << "  M365 LIST FILES [INTO [<table>]] [PATH <folder>]\n"
        << "  M365 SEND FROM <body-file> [TO <address>] SUBJECT <text>\n"
        << "Examples:\n"
        << "  M365 STATUS\n"
        << "  M365 AUTH\n"
        << "  M365 ME\n"
        << "  M365 AUTH FOR CAL\n"
        << "  M365 LIST CAL DAYS 14\n"
        << "  M365 AUTH FOR MAIL FILES\n"
        << "  M365 LIST MAIL TOP 20\n"
        << "  M365 LIST FILES PATH Documents/School\n"
        << "  M365 LIST MAIL TOP 50 INTO\n"
        << "  M365 AUTH FOR SEND\n"
        << "  M365 SEND FROM note.txt SUBJECT Test from DotTalk++\n"
        << "Notes:\n"
        << "  - USAGE and STATUS make no network request and never print a token.\n"
        << "  - AUTH opens your browser at Microsoft's sign-in page and waits up to 5 minutes.\n"
        << "  - AUTH DEVICE prints a web address and a code instead, for a machine without a\n"
        << "    browser. Never enter a code that somebody else sent you.\n"
        << "  - School accounts may need an administrator to approve the app first; a personal\n"
        << "    Microsoft account works too.\n"
        << "  - Network verbs need DOTTALK_ALLOW_HOST_COMMANDS=1, DOTTALK_ALLOW_NETWORK=1 and\n"
        << "    the host.shell permission.\n"
        << "  - Each LIST needs its own permission once: M365 AUTH FOR CAL, FOR MAIL or\n"
        << "    FOR FILES (or several: M365 AUTH FOR CAL MAIL FILES). Times are local.\n"
        << "  - LIST MAIL shows Inbox headers only (* = unread); bodies are never fetched.\n"
        << "  - INTO saves the list as an x64 table (M365CAL, M365MAIL, M365FILES or your\n"
        << "    name) under DATA/m365/, which git ignores; times in UTC.\n"
        << "  - SEND needs Mail.Send (M365 AUTH FOR SEND). TO defaults to your own address;\n"
        << "    SUBJECT reads to end of line. Plain text, body file at most 128 KB.\n"
        << "    No SMTP fallback: use SMTP SEND for another account.\n"
        << "  - Experimental.\n";
}

// ---------------------------------------------------------------------------
// Where things are

std::string env_or_empty(const char* name)
{
    const char* v = std::getenv(name);
    return (v && *v) ? std::string(v) : std::string();
}

// The helper ships with the product under the TOOLS slot, beside its config.
bool resolve_helper(fs::path& out, std::string& err)
{
    const std::string env = env_or_empty("DOTTALK_M365_HELPER");
    std::error_code ec;
    if (!env.empty()) {
        out = env;
        if (!fs::exists(out, ec)) { err = "DOTTALK_M365_HELPER is set but does not exist: " + env; return false; }
        return true;
    }
    try {
        out = dottalk::paths::get_slot(dottalk::paths::Slot::TOOLS) / "m365" / "m365_token.py";
    } catch (...) {
        err = "TOOLS path slot is not available; set DOTTALK_M365_HELPER to the full path of m365_token.py";
        return false;
    }
    if (!fs::exists(out, ec)) {
        err = "m365_token.py not found at " + out.string() + "; set DOTTALK_M365_HELPER to its full path";
        return false;
    }
    return true;
}

fs::path config_path(const fs::path& helper)
{
    const std::string env = env_or_empty("DOTTALK_M365_CONFIG");
    if (!env.empty()) return fs::path(env);
    return helper.parent_path() / "m365_app.json";
}

std::string python_exe()
{
    std::string p = env_or_empty("DOTTALK_M365_PYTHON");
    if (p.empty()) p = env_or_empty("DOTTALK_SMTP_PYTHON");
    if (!p.empty()) return p;
#ifdef _WIN32
    return "python";
#else
    return "python3";
#endif
}

fs::path state_dir()
{
    const std::string over = env_or_empty("X64BASE_M365_STATE");
    if (!over.empty()) return fs::path(over);
    const std::string local = env_or_empty("LOCALAPPDATA");
    if (!local.empty()) return fs::path(local) / "x64base" / "m365";
    const std::string home = env_or_empty("HOME");
    return fs::path(home.empty() ? "." : home) / ".local" / "share" / "x64base" / "m365";
}

struct AppConfig {
    std::string client_id;
    std::string tenant = "common";
    std::string source;
};

AppConfig load_config(const fs::path& helper)
{
    AppConfig c;
    const fs::path p = config_path(helper);
    std::ifstream in(p);
    if (in) {
        try {
            const json j = json::parse(in, nullptr, true, true);
            c.client_id = j.value("client_id", std::string());
            c.tenant = j.value("tenant", std::string("common"));
            c.source = p.string();
        } catch (const std::exception&) {
            c.source = p.string() + " (unreadable JSON)";
        }
    } else {
        c.source = p.string() + " (missing)";
    }
    if (const std::string e = env_or_empty("DOTTALK_M365_CLIENT_ID"); !e.empty()) {
        c.client_id = e;
        c.source = "DOTTALK_M365_CLIENT_ID";
    }
    if (const std::string t = env_or_empty("DOTTALK_M365_TENANT"); !t.empty()) c.tenant = t;
    if (c.tenant.empty()) c.tenant = "common";
    return c;
}

// common / organizations / consumers, a tenant GUID or a domain name. The
// value reaches a shell command line, so the character set is closed.
bool valid_tenant(const std::string& t)
{
    const std::string l = lower(t);
    if (l == "common" || l == "organizations" || l == "consumers") return true;
    if (t.empty() || t.size() > 100) return false;
    return std::all_of(t.begin(), t.end(), [](unsigned char ch) {
        return std::isalnum(ch) || ch == '-' || ch == '.';
    });
}

// ---------------------------------------------------------------------------
// Running the helper

// cmd.exe expands %NAME% even inside quotes, and a quote ends a quoted path.
bool shell_safe(const std::string& s)
{
    return s.find_first_of("\"%\r\n") == std::string::npos;
}

std::string quote(const std::string& s) { return "\"" + s + "\""; }

bool build_command(const std::vector<std::string>& args, std::string& cmd, std::string& err)
{
    fs::path helper;
    if (!resolve_helper(helper, err)) return false;
    const std::string py = python_exe();
    if (!shell_safe(py) || !shell_safe(helper.string())) {
        err = "the Python or helper path contains a quote or percent sign";
        return false;
    }
    cmd = quote(py) + " " + quote(helper.string());
    for (const std::string& a : args) {
        if (!shell_safe(a)) { err = "internal: unsafe helper argument"; return false; }
        cmd += " " + quote(a);
    }
#ifdef _WIN32
    // Same cmd.exe quirk SMTP measured (2026-12-09): with more than two quotes
    // on a line that starts with one, cmd strips the first and the last. One
    // extra outer pair is what it strips instead.
    cmd = "\"" + cmd + "\"";
#endif
    return true;
}

int decode_exit(int raw)
{
#ifdef _WIN32
    return raw;
#else
    if (raw == -1) return -1;
    return WIFEXITED(raw) ? WEXITSTATUS(raw) : -1;
#endif
}

// Interactive: stdout and stderr go straight to the console.
int run_helper(const std::vector<std::string>& args, std::string& err)
{
    std::string cmd;
    if (!build_command(args, cmd, err)) return -1;
    std::cout.flush();
    return decode_exit(std::system(cmd.c_str()));
}

// Captures stdout (which may hold a token); stderr still reaches the console.
int run_helper_capture(const std::vector<std::string>& args, std::string& out, std::string& err)
{
    out.clear();
    std::string cmd;
    if (!build_command(args, cmd, err)) return -1;
    std::cout.flush();
#ifdef _WIN32
    FILE* pipe = _popen(cmd.c_str(), "r");
#else
    FILE* pipe = popen(cmd.c_str(), "r");
#endif
    if (!pipe) { err = "could not start the helper"; return -1; }
    char buf[4096];
    while (std::size_t n = std::fread(buf, 1, sizeof buf, pipe)) out.append(buf, n);
#ifdef _WIN32
    const int raw = _pclose(pipe);
#else
    const int raw = pclose(pipe);
#endif
    std::fill(std::begin(buf), std::end(buf), '\0');
    return decode_exit(raw);
}

std::string explain_helper_exit(int rc)
{
    switch (rc) {
    case kNoAccount:      return "not signed in -- run M365 AUTH";
    case kInteraction:    return "sign-in needed -- run M365 AUTH";
    case kAdminConsent:   return "your organization requires an administrator to approve this app; ask your IT admin, or sign in with a personal Microsoft account";
    case kDeclined:       return "sign-in was declined, not finished in time, or the code expired -- run M365 AUTH again";
    case kNotConfigured:  return "no client ID configured -- see tools/m365/m365_app.json or set DOTTALK_M365_CLIENT_ID";
    case kNoMsal:         return "Python package msal is missing -- pip install msal msal-extensions (into the Python that M365 uses; DOTTALK_M365_PYTHON)";
    case kNoSecureStore:  return "no secure token store on this platform (see the message above); nothing was read or written";
    case kAppSetup:       return "the app registration is not finished; see the message above";
    case -1:              return "the helper could not run";
    default:              return "the helper failed (exit " + std::to_string(rc) + "); see the message above";
    }
}

// ---------------------------------------------------------------------------
// The access token: memory only, wiped when replaced or on LOGOUT.

struct TokenSlot {
    std::string token;
    long long expires_on = 0;
    void wipe() { std::fill(token.begin(), token.end(), '\0'); token.clear(); expires_on = 0; }
    bool fresh() const { return !token.empty() && expires_on - 300 > static_cast<long long>(std::time(nullptr)); }
};

// One access token per scope set: a User.Read token cannot read the calendar.
std::map<std::string, TokenSlot>& slots()
{
    static std::map<std::string, TokenSlot> s;
    return s;
}

void wipe_all_tokens()
{
    for (auto& kv : slots()) kv.second.wipe();
    slots().clear();
}

bool get_token(const std::string& scopes, bool force, std::string& why, TokenSlot*& slot_out)
{
    TokenSlot& slot = slots()[scopes];
    slot_out = &slot;
    if (!force && slot.fresh()) return true;
    slot.wipe();
    std::vector<std::string> args = {"acquire", "--scopes", scopes};
    if (force) args.push_back("--force-refresh");
    std::string out, err;
    const int rc = run_helper_capture(args, out, err);
    if (rc != kOk) {
        std::fill(out.begin(), out.end(), '\0');
        why = err.empty() ? explain_helper_exit(rc) : err;
        if (rc == kInteraction)
            for (const Area& a : kAreas)
                if (scopes.find(a.scope) != std::string::npos)
                    why = std::string("this needs the permission ") + a.scope + " -- run M365 AUTH FOR " + a.word;
        return false;
    }
    std::istringstream line(out);
    long long exp = 0;
    std::string tok;
    line >> exp >> tok;
    std::fill(out.begin(), out.end(), '\0');
    if (tok.empty() || exp <= 0) { why = "the helper returned no token"; return false; }
    slot.token = std::move(tok);
    slot.expires_on = exp;
    return true;
}

// ---------------------------------------------------------------------------
// Gates (ruling M-g: as SMTP and MOODLE)

bool identity_ok(const std::string& what)
{
    const auto d = dottalk::identity::agent_permitted(kPerm);
    if (!d.allowed()) {
        say(what + ": refused for " + dottalk::identity::acting_member_key() + " -- " + d.reason +
            " (M365 USAGE and STATUS need no permission)");
        return false;
    }
    return true;
}

bool network_ok(const std::string& what)
{
    if (!identity_ok(what)) return false;
    if (!cli::security::env_truthy("DOTTALK_ALLOW_HOST_COMMANDS") ||
        !cli::security::env_truthy("DOTTALK_ALLOW_NETWORK")) {
        say(what + ": network is off -- set DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1");
        return false;
    }
    if (!cli::net::available()) {
        say(what + ": this build has no HTTP support (" + std::string(cli::net::backend_name()) + ")");
        return false;
    }
    return cli::security::authorize_external_process(("M365 " + what).c_str(), true);
}

void record(const std::string& verb, int status, const std::string& result)
{
    // Never the token, never profile contents.
    dottalk::selfdoc::record_event("runtime", "m365", dottalk::identity::acting_member_key(),
        "M365 " + verb, {"http_status=" + std::to_string(status), "result=" + result});
}

// ---------------------------------------------------------------------------
// Graph

// The Graph base URL. DOTTALK_M365_GRAPH_BASE exists for tests and is accepted
// ONLY for a loopback host: a bearer token must never be sent anywhere but
// Microsoft Graph or this machine.
std::string graph_base()
{
    const std::string over = env_or_empty("DOTTALK_M365_GRAPH_BASE");
    if (over.empty()) return kGraph;
    cli::net::UrlParts u;
    std::string err;
    if (cli::net::parse_url(over, u, err) && cli::net::is_loopback_host(u.host)) {
        std::string b = over;
        while (!b.empty() && b.back() == '/') b.pop_back();
        return b;
    }
    say("DOTTALK_M365_GRAPH_BASE ignored: only a loopback test server is accepted");
    return kGraph;
}

// One Graph GET with one retry after a 401 (token revoked or expired early).
// `path_or_url` is a path under the Graph base, or a full @odata.nextLink,
// which must itself start with the Graph base.
bool graph_call(const std::string& method, const std::string& what, const std::string& path_or_url,
                const std::string& scopes, const std::string& body_json, json& out, int& status)
{
    status = 0;
    const std::string base = graph_base();
    std::string url;
    if (path_or_url.rfind("http", 0) == 0) {
        if (path_or_url.rfind(base + "/", 0) != 0) {
            say(what + ": refused a next-page link outside " + base);
            return false;
        }
        url = path_or_url;
    } else {
        url = base + path_or_url;
    }
    std::string why;
    for (int attempt = 0; attempt < 2; ++attempt) {
        TokenSlot* slot = nullptr;
        if (!get_token(scopes, attempt > 0, why, slot)) { say(what + ": " + why); return false; }
        cli::net::HttpRequest req;
        req.method = method;
        req.url = url;
        if (!body_json.empty()) { req.body = body_json; req.content_type = "application/json"; }
        req.headers.push_back({"Authorization", "Bearer " + slot->token});
        req.headers.push_back({"Accept", "application/json"});
        cli::net::HttpResponse resp;
        std::string terr;
        const bool sent = cli::net::http_request(req, resp, terr);
        std::fill(req.headers[0].value.begin(), req.headers[0].value.end(), '\0');
        if (!sent) { say(what + ": " + cli::net::redact(terr)); return false; }
        status = resp.status;
        // A 401 means the request was not processed, so one retry is safe for POST too.
        if (resp.status == 401 && attempt == 0) { slot->wipe(); continue; }

        json body;
        try { body = resp.body.empty() ? json() : json::parse(resp.body); } catch (const std::exception&) { body = json(); }
        if (resp.ok()) { out = std::move(body); return true; }

        std::string code, msg;
        if (body.is_object() && body.contains("error") && body["error"].is_object()) {
            code = body["error"].value("code", std::string());
            msg = body["error"].value("message", std::string());
        }
        if (msg.size() > 300) msg.resize(300);
        std::string line = "Graph " + std::to_string(resp.status);
        if (!code.empty()) line += " " + code;
        if (!msg.empty()) line += " -- " + cli::net::redact(msg);
        if (resp.status == 401) line += " (sign-in expired or revoked -- run M365 AUTH)";
        else if (resp.status == 403) line += " (no permission, no mailbox or licence, or an organization policy)";
        else if (resp.status == 429 || resp.status == 503) {
            const std::string ra = resp.header("Retry-After");
            line += " (Graph is busy" + (ra.empty() ? std::string() : "; retry after " + ra + " s") + ")";
        }
        say(what + ": " + line);
        return false;
    }
    return false;
}

bool graph_get(const std::string& what, const std::string& path_or_url, const std::string& scopes,
               json& out, int& status)
{
    return graph_call("GET", what, path_or_url, scopes, std::string(), out, status);
}

std::string jstr(const json& o, const char* key)
{
    if (!o.is_object() || !o.contains(key) || o[key].is_null()) return {};
    return o[key].is_string() ? o[key].get<std::string>() : o[key].dump();
}

// ---------------------------------------------------------------------------
// Verbs

void do_status()
{
    say("STATUS");
    fs::path helper;
    std::string herr;
    const bool have_helper = resolve_helper(helper, herr);
    std::cout << "  helper      : " << (have_helper ? helper.string() : herr) << "\n";
    std::cout << "  python      : " << python_exe() << "  (DOTTALK_M365_PYTHON)\n";
    if (have_helper) {
        const AppConfig c = load_config(helper);
        std::cout << "  client id   : " << (c.client_id.empty() ? "(not set)" : c.client_id + "  (public identifier)")
                  << "\n";
        std::cout << "  config      : " << c.source << "\n";
        std::cout << "  tenant      : " << c.tenant << (valid_tenant(c.tenant) ? "" : "  (NOT VALID)") << "\n";
    }
    std::error_code ec;
    const fs::path cache = state_dir() / "msal_cache.bin";
    std::cout << "  sign-in     : " << (fs::exists(cache, ec) ? "cache present at " : "no cache at ")
              << cache.string() << "\n";
    bool any = false;
    for (const auto& kv : slots()) {
        if (!kv.second.fresh()) continue;
        const long long mins = (kv.second.expires_on - static_cast<long long>(std::time(nullptr))) / 60;
        std::cout << "  token       : " << kv.first << " in memory, about " << mins << " min left\n";
        any = true;
    }
    if (!any) std::cout << "  token       : none in memory\n";
    if (const std::string b = env_or_empty("DOTTALK_M365_GRAPH_BASE"); !b.empty())
        std::cout << "  graph base  : " << b << "  (test override; loopback only)\n";
    const bool host = cli::security::env_truthy("DOTTALK_ALLOW_HOST_COMMANDS");
    const bool net = cli::security::env_truthy("DOTTALK_ALLOW_NETWORK");
    std::cout << "  network     : " << ((host && net) ? "on" : "off (DOTTALK_ALLOW_HOST_COMMANDS and DOTTALK_ALLOW_NETWORK)")
              << "\n";
    const auto d = dottalk::identity::agent_permitted(kPerm);
    std::cout << "  identity    : " << dottalk::identity::acting_member_key() << " -- "
              << (d.allowed() ? "may use network verbs" : "network verbs refused (" + d.reason + ")") << "\n";
    std::cout << "  http client : " << cli::net::backend_name() << "\n";
}

void do_auth(std::istringstream& S)
{
    std::string tenant, tok;
    std::string scopes = kScopeMe;
    bool device = false;
    while (S >> tok) {
        if (upper(tok) == "DEVICE") { device = true; continue; }
        if (upper(tok) == "FOR") {
            // FOR takes one or more area words; the first other word ends the list.
            int taken = 0;
            std::streampos mark = S.tellg();
            std::string what;
            while (S >> what) {
                const Area* hit = nullptr;
                for (const Area& a : kAreas) if (upper(what) == a.word) hit = &a;
                if (!hit) { S.clear(); S.seekg(mark); break; }
                if (scopes.find(hit->scope) == std::string::npos) scopes += std::string(" ") + hit->scope;
                ++taken;
                mark = S.tellg();
            }
            if (taken == 0) { say("AUTH: FOR expects CAL, MAIL, FILES or SEND"); return; }
            continue;
        }
        if (upper(tok) == "TENANT") {
            if (!(S >> tenant)) { say("AUTH: TENANT expects common, organizations, consumers or a tenant ID"); return; }
            continue;
        }
        say("AUTH: unexpected '" + tok + "'");
        usage();
        return;
    }
    if (!tenant.empty() && !valid_tenant(tenant)) {
        say("AUTH: '" + tenant + "' is not common, organizations, consumers, a tenant ID or a domain");
        return;
    }
    if (!network_ok("AUTH")) return;
    wipe_all_tokens();
    std::vector<std::string> args = {"login", "--scopes", scopes};
    if (device) args.push_back("--device-code");
    if (!tenant.empty()) { args.push_back("--tenant"); args.push_back(tenant); }
    std::string err;
    const int rc = run_helper(args, err);
    record("AUTH", 0, rc == kOk ? "signed-in" : "helper-exit-" + std::to_string(rc));
    if (rc != kOk) { say("AUTH: " + (err.empty() ? explain_helper_exit(rc) : err)); return; }
    say("AUTH: signed in. Try M365 ME.");
}

void do_logout()
{
    // Local only: removes the cached sign-in. Needs the same identity gate as
    // AUTH (it runs the helper) but no network.
    if (!identity_ok("LOGOUT")) return;
    if (!cli::security::authorize_external_process("M365 LOGOUT", false)) return;
    wipe_all_tokens();
    std::string err;
    const int rc = run_helper({"logout"}, err);
    record("LOGOUT", 0, rc == kOk ? "ok" : "helper-exit-" + std::to_string(rc));
    if (rc != kOk) { say("LOGOUT: " + (err.empty() ? explain_helper_exit(rc) : err)); return; }
    say("LOGOUT: signed out on this machine. To remove the app's access completely, visit");
    std::cout << "  https://myapps.microsoft.com (work or school) or https://account.live.com/consent/Manage (personal).\n";
}

void do_me()
{
    if (!network_ok("ME")) return;
    json me;
    int status = 0;
    const bool ok = graph_get("ME", "/me?$select=displayName,userPrincipalName,mail,jobTitle,officeLocation",
                              kScopeMe, me, status);
    record("ME", status, ok ? "ok" : "failed");
    if (!ok) return;
    say("ME");
    auto row = [&](const char* label, const char* key) {
        const std::string v = jstr(me, key);
        if (!v.empty()) std::cout << "  " << label << v << "\n";
    };
    row("name        : ", "displayName");
    row("sign-in     : ", "userPrincipalName");
    row("mail        : ", "mail");
    row("job title   : ", "jobTitle");
    row("office      : ", "officeLocation");
}

// --- LIST CAL ----------------------------------------------------------------

std::time_t utc_to_time_t(std::tm tm)
{
#ifdef _WIN32
    return _mkgmtime(&tm);
#else
    return timegm(&tm);
#endif
}

std::tm local_tm(std::time_t t)
{
    std::tm out{};
#ifdef _WIN32
    localtime_s(&out, &t);
#else
    localtime_r(&t, &out);
#endif
    return out;
}

std::tm utc_tm(std::time_t t)
{
    std::tm out{};
#ifdef _WIN32
    gmtime_s(&out, &t);
#else
    gmtime_r(&t, &out);
#endif
    return out;
}

// Graph dateTime "2026-12-13T17:00:00.0000000" (UTC when no Prefer header is sent).
bool parse_graph_time(const std::string& s, std::tm& tm_out)
{
    std::tm tm{};
    if (s.size() < 19) return false;
    std::istringstream in(s.substr(0, 19));
    in >> std::get_time(&tm, "%Y-%m-%dT%H:%M:%S");
    if (in.fail()) return false;
    tm_out = tm;
    return true;
}

std::string fmt(const std::tm& tm, const char* f)
{
    char buf[64];
    return std::strftime(buf, sizeof buf, f, &tm) ? std::string(buf) : std::string();
}

std::string iso_utc(std::time_t t) { return fmt(utc_tm(t), "%Y-%m-%dT%H:%M:%SZ"); }

std::string one_line(std::string s, std::size_t max_len)
{
    for (char& c : s) if (c == '\r' || c == '\n' || c == '\t') c = ' ';
    if (s.size() > max_len) { s.resize(max_len - 3); s += "..."; }
    return s;
}

// ---------------------------------------------------------------------------
// LIST ... INTO <table> (S5): an x64 snapshot of the list under DATA/m365/.

struct ListOpts {
    bool into = false;
    std::string table;   // upper case; empty = the area's default name
};

bool valid_table_name(const std::string& t)
{
    if (t.empty() || t.size() > 30 || !std::isalpha(static_cast<unsigned char>(t[0]))) return false;
    return std::all_of(t.begin(), t.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; });
}

// After INTO: an optional table name. A keyword that follows INTO is not a
// name, so "INTO DAYS 3" and "INTO TOP 5" keep their meaning.
bool parse_into(std::istringstream& S, ListOpts& o, std::string& err)
{
    o.into = true;
    const std::streampos mark = S.tellg();
    std::string t;
    if (!(S >> t)) { S.clear(); return true; }
    const std::string u = upper(t);
    if (u == "DAYS" || u == "TOP" || u == "PATH" || u == "INTO") { S.clear(); S.seekg(mark); return true; }
    if (!valid_table_name(t)) {
        err = "INTO expects a table name (letters, digits and _, starting with a letter, at most 30)";
        return false;
    }
    o.table = u;
    return true;
}

// The work area that has this file open, or -1.
int open_area_for(const fs::path& f)
{
    auto* eng = shell_engine();
    if (!eng) return -1;
    std::error_code ec;
    auto key = [&](const fs::path& p) {
        fs::path c = fs::weakly_canonical(p, ec);
        std::string k = (ec ? fs::absolute(p) : c).string();
#ifdef _WIN32
        k = lower(k);
#endif
        return k;
    };
    const std::string target = key(f);
    for (int i = 0; i < xbase::MAX_AREA; ++i) {
        const DbArea* a = eng->areaPtr(i);
        if (a && !a->filename().empty() && key(a->filename()) == target) return i;
    }
    return -1;
}

fs::path m365_table_dir() { return dottalk::paths::get_slot(dottalk::paths::Slot::DATA) / "m365"; }

// Write `rows` as DATA/m365/<table>.dbf with the fields of
// SCHEMAS/m365/<schema>.schema.json (schema_json_v1, the single source of the
// shape). PULLED_AT is filled in. An existing table is replaced only when its
// fields are exactly the schema's and no other file shares its name.
bool write_m365_table(const std::string& schema, const std::string& table,
                      const std::vector<cli::lms::Row>& rows, fs::path& out, std::string& err)
{
    const fs::path sp = dottalk::paths::get_slot(dottalk::paths::Slot::SCHEMAS) / "m365" / (schema + ".schema.json");
    std::vector<xbase::dbf_create::FieldSpec> specs;
    try {
        std::ifstream in(sp);
        if (!in) { err = "missing schema " + sp.string(); return false; }
        const json j = json::parse(in, nullptr, true, true);
        for (const auto& f : j.at("fields")) {
            xbase::dbf_create::FieldSpec spec;
            spec.name = f.at("name").get<std::string>();
            const std::string t = f.at("type").get<std::string>();
            spec.type = t.empty() ? 'C' : t[0];
            spec.len = f.value("length", 0u);
            spec.dec = static_cast<std::uint8_t>(f.value("decimals", 0u));
            if (spec.type == 'T' || spec.type == 'D') spec.len = 8;
            if (spec.type == 'L') spec.len = 1;
            specs.push_back(spec);
        }
    } catch (const std::exception& e) {
        err = "bad schema " + sp.string() + ": " + e.what();
        return false;
    }

    std::error_code ec;
    const fs::path dir = m365_table_dir();
    fs::create_directories(dir, ec);
    out = dir / (table + ".dbf");

    // Anything already named <table>.* in DATA/m365 (any case).
    std::vector<fs::path> same_name;
    for (const auto& de : fs::directory_iterator(dir, ec))
        if (upper(de.path().stem().string()) == table) same_name.push_back(de.path());
    for (const auto& f : same_name) {
        if (upper(f.extension().string()) != ".DBF") {
            err = table + " has another file beside it (" + f.filename().string() + "); ERASE " + table +
                  " there first or choose another name";
            return false;
        }
        bool same = false;
        try {
            DbArea old;
            old.open(f.string());
            const auto& have = old.fields();
            same = have.size() == specs.size();
            for (std::size_t i = 0; same && i < specs.size(); ++i)
                same = upper(have[i].name) == upper(specs[i].name);
            old.close();
        } catch (const std::exception&) {
            same = false;
        }
        if (!same) {
            err = f.filename().string() + " exists and was not written by M365 " + schema +
                  "; ERASE it first or choose another name";
            return false;
        }
        if (const int area = open_area_for(f); area >= 0) {
            err = table + " is open in work area " + std::to_string(area) + "; CLOSE it first";
            return false;
        }
        fs::remove(f, ec);
        if (ec) { err = "cannot replace " + f.string() + " (is another program using it?)"; return false; }
        out = f.parent_path() / (table + ".dbf");
    }

    if (!xbase::dbf_create::create_dbf(out.string(), specs, xbase::dbf_create::Flavor::X64, err)) return false;
    DbArea a;
    try { a.open(out.string()); }
    catch (const std::exception& e) { err = std::string("cannot open ") + out.string() + ": " + e.what(); return false; }
    const std::string pulled_at = cli::lms::now_stamp();
    // Bulk-write lane PR 3 (2026-12-14 PT): the rows go through the one row
    // writer (cli/bulk_rows.hpp) under ONE table fence for the batch, where
    // each row used to take append_fenced() + writeCurrent(). Same bytes.
    cli::bulk::Options sink_opts;
    sink_opts.take_fence = true;
    cli::bulk::RowSink sink(a, std::move(sink_opts));
    if (!sink.ok()) {
        err = "append failed on " + table + ": " +
              (sink.fence_error().empty() ? std::string("could not start writing") : sink.fence_error());
        a.close();
        return false;
    }
    for (const auto& r : rows) {
        if (!sink.stage()) { (void)sink.finish(); err = "append failed on " + table; a.close(); return false; }
        for (const auto& spec : specs) {
            std::string v;
            if (spec.name == "PULLED_AT") v = pulled_at;
            else if (auto it = r.find(spec.name); it != r.end()) v = it->second;
            else continue;
            if (spec.type == 'C' && v.size() > spec.len) {
                v.resize(spec.len);
                // Do not leave half a UTF-8 character at the cut.
                std::size_t k = v.size();
                while (k > 0 && (static_cast<unsigned char>(v[k - 1]) & 0xC0) == 0x80) --k;
                if (k > 0) {
                    const unsigned char lead = static_cast<unsigned char>(v[k - 1]);
                    const std::size_t need = lead < 0x80 ? 1 : (lead >> 5) == 0x6 ? 2 : (lead >> 4) == 0xE ? 3 : 4;
                    if (v.size() - (k - 1) < need) v.resize(k - 1);
                }
            }
            const int idx = fields::findFieldCI(a, spec.name.c_str());
            if (idx >= 0) sink.set(idx + 1, v);
        }
        if (!sink.commit()) { (void)sink.finish(); err = "write failed on " + table; a.close(); return false; }
    }
    if (!sink.finish()) { err = "write failed on " + table; a.close(); return false; }
    a.close();
    return true;
}

// Write and report one line, never the rows themselves.
void finish_into(const std::string& what, const std::string& schema, const ListOpts& o,
                 const std::vector<cli::lms::Row>& rows, const std::string& extra)
{
    const std::string table = o.table.empty() ? schema : o.table;
    fs::path out;
    std::string err;
    if (!write_m365_table(schema, table, rows, out, err)) { say(what + ": not saved -- " + err); return; }
    record(what + " INTO", 0, "table rows=" + std::to_string(rows.size()));
    say(what + ": " + std::to_string(rows.size()) + " row(s)" + extra + " -> " + table + " (" + out.string() + ")");
}

std::string tf(bool b) { return b ? "T" : "F"; }

int parse_days(std::istringstream& S, std::string& err, ListOpts& o)
{
    std::string tok;
    int days = kCalDefaultDays;
    while (S >> tok) {
        if (upper(tok) == "INTO" && !o.into) { if (!parse_into(S, o, err)) return -1; continue; }
        if (upper(tok) != "DAYS") { err = "unexpected '" + tok + "'"; return -1; }
        std::string n;
        if (!(S >> n) || n.empty() || n.size() > 3 ||
            !std::all_of(n.begin(), n.end(), [](unsigned char c) { return std::isdigit(c); })) {
            err = "DAYS expects a number from 1 to " + std::to_string(kCalMaxDays);
            return -1;
        }
        days = std::stoi(n);
        if (days < 1 || days > kCalMaxDays) {
            err = "DAYS expects a number from 1 to " + std::to_string(kCalMaxDays);
            return -1;
        }
    }
    return days;
}

void do_list_cal(std::istringstream& S)
{
    std::string err;
    ListOpts opts;
    const int days = parse_days(S, err, opts);
    if (days < 0) { say("LIST CAL: " + err); return; }
    if (!network_ok("LIST CAL")) return;

    const std::time_t now = std::time(nullptr);
    const std::time_t until = now + static_cast<std::time_t>(days) * 86400;
    std::string path = "/me/calendarView?startDateTime=" + iso_utc(now) +
                       "&endDateTime=" + iso_utc(until) +
                       "&$select=id,subject,start,end,location,isAllDay,showAs,isCancelled"
                       "&$orderby=start/dateTime&$top=50";

    std::vector<json> events;
    int status = 0;
    bool ok = true, truncated = false;
    while (!path.empty()) {
        json page;
        if (!graph_get("LIST CAL", path, kScopeCal, page, status)) { ok = false; break; }
        if (page.is_object() && page.contains("value") && page["value"].is_array())
            for (const auto& e : page["value"]) {
                if (events.size() >= kCalMaxEvents) { truncated = true; break; }
                events.push_back(e);
            }
        path.clear();
        if (!truncated && page.is_object() && page.contains("@odata.nextLink") && page["@odata.nextLink"].is_string())
            path = page["@odata.nextLink"].get<std::string>();
    }
    record("LIST CAL", status, ok ? "ok rows=" + std::to_string(events.size()) : "failed");
    if (!ok) return;

    if (opts.into) {
        std::vector<cli::lms::Row> rows;
        for (const auto& e : events) {
            cli::lms::Row r;
            r["EVENTID"] = jstr(e, "id");
            r["SUBJECT"] = one_line(jstr(e, "subject"), 254);
            // Graph answers in UTC (no Prefer header), so the stamp is UTC.
            if (e.contains("start") && e["start"].is_object()) r["STARTAT"] = cli::lms::iso_to_stamp(jstr(e["start"], "dateTime"));
            if (e.contains("end") && e["end"].is_object()) r["ENDAT"] = cli::lms::iso_to_stamp(jstr(e["end"], "dateTime"));
            r["ALLDAY"] = tf(e.value("isAllDay", false));
            if (e.contains("location") && e["location"].is_object()) r["LOCATION"] = one_line(jstr(e["location"], "displayName"), 254);
            r["SHOWAS"] = jstr(e, "showAs");
            r["CANCELLED"] = tf(e.value("isCancelled", false));
            rows.push_back(std::move(r));
        }
        finish_into("LIST CAL", "M365CAL", opts, rows, " for the next " + std::to_string(days) + " day(s)" +
                    (truncated ? " (first " + std::to_string(kCalMaxEvents) + " only)" : ""));
        return;
    }

    say("LIST CAL: " + std::to_string(events.size()) + " event(s) in the next " + std::to_string(days) +
        " day(s), local time" + (truncated ? " (first " + std::to_string(kCalMaxEvents) + " only)" : ""));
    for (const auto& e : events) {
        const bool all_day = e.value("isAllDay", false);
        const bool cancelled = e.value("isCancelled", false);
        std::tm st{}, en{};
        const bool has_start = e.contains("start") && e["start"].is_object() &&
                               parse_graph_time(jstr(e["start"], "dateTime"), st);
        const bool has_end = e.contains("end") && e["end"].is_object() &&
                             parse_graph_time(jstr(e["end"], "dateTime"), en);
        std::string when;
        if (!has_start) {
            when = "(no time)";
        } else if (all_day) {
            // All-day events are dates, not instants: show the date as given.
            when = fmt(st, "%a %m-%d") + "  all day    ";
        } else {
            const std::tm ls = local_tm(utc_to_time_t(st));
            when = fmt(ls, "%a %m-%d  %H:%M");
            if (has_end) {
                const std::tm le = local_tm(utc_to_time_t(en));
                when += "-" + fmt(le, "%H:%M");
                if (le.tm_yday != ls.tm_yday || le.tm_year != ls.tm_year) when += fmt(le, " (%m-%d)");
            } else {
                when += "      ";
            }
        }
        std::string line = "  " + when + "  " + one_line(jstr(e, "subject"), 60);
        std::string loc;
        if (e.contains("location") && e["location"].is_object()) loc = jstr(e["location"], "displayName");
        if (!loc.empty()) line += "  (" + one_line(loc, 40) + ")";
        const std::string show = jstr(e, "showAs");
        if (show == "free" || show == "tentative" || show == "oof") line += "  [" + show + "]";
        if (cancelled) line += "  [cancelled]";
        std::cout << line << "\n";
    }
}

// Follow @odata.nextLink pages into `items`, stopping at `max_items`.
// graph_get refuses a next link outside the Graph base.
bool get_pages(const std::string& what, std::string path, const char* scope, std::size_t max_items,
               std::vector<json>& items, bool& truncated, int& status)
{
    truncated = false;
    while (!path.empty()) {
        json page;
        if (!graph_get(what, path, scope, page, status)) return false;
        if (page.is_object() && page.contains("value") && page["value"].is_array())
            for (const auto& e : page["value"]) {
                if (items.size() >= max_items) { truncated = true; break; }
                items.push_back(e);
            }
        path.clear();
        if (!truncated && page.is_object() && page.contains("@odata.nextLink") && page["@odata.nextLink"].is_string())
            path = page["@odata.nextLink"].get<std::string>();
    }
    return true;
}

int parse_top(std::istringstream& S, std::string& err, ListOpts& o)
{
    std::string tok;
    int top = kMailDefaultTop;
    const std::string want = "TOP expects a number from 1 to " + std::to_string(kMailMaxTop);
    while (S >> tok) {
        if (upper(tok) == "INTO" && !o.into) { if (!parse_into(S, o, err)) return -1; continue; }
        if (upper(tok) != "TOP") { err = "unexpected '" + tok + "'"; return -1; }
        std::string n;
        if (!(S >> n) || n.empty() || n.size() > 3 ||
            !std::all_of(n.begin(), n.end(), [](unsigned char c) { return std::isdigit(c); })) {
            err = want;
            return -1;
        }
        top = std::stoi(n);
        if (top < 1 || top > kMailMaxTop) { err = want; return -1; }
    }
    return top;
}

void do_list_mail(std::istringstream& S)
{
    std::string err;
    ListOpts opts;
    const int top = parse_top(S, err, opts);
    if (top < 0) { say("LIST MAIL: " + err); return; }
    if (!network_ok("LIST MAIL")) return;

    // Inbox only (not /me/messages, which mixes in Sent and Archive). Headers
    // only: no body or preview is requested.
    const std::string path = "/me/mailFolders/inbox/messages?$top=" + std::to_string(top) +
                             "&$select=id,receivedDateTime,from,subject,isRead,hasAttachments"
                             "&$orderby=receivedDateTime%20desc";
    json page;
    int status = 0;
    const bool ok = graph_get("LIST MAIL", path, kScopeMail, page, status);
    std::vector<json> msgs;
    if (ok && page.is_object() && page.contains("value") && page["value"].is_array())
        for (const auto& m : page["value"]) {
            if (msgs.size() >= static_cast<std::size_t>(top)) break;
            msgs.push_back(m);
        }
    record("LIST MAIL", status, ok ? "ok rows=" + std::to_string(msgs.size()) : "failed");
    if (!ok) return;

    if (opts.into) {
        std::vector<cli::lms::Row> rows;
        for (const auto& m : msgs) {
            cli::lms::Row r;
            r["MSGID"] = jstr(m, "id");
            r["RECEIVED"] = cli::lms::iso_to_stamp(jstr(m, "receivedDateTime"));
            if (m.contains("from") && m["from"].is_object() && m["from"].contains("emailAddress") &&
                m["from"]["emailAddress"].is_object()) {
                r["FROMNAME"] = one_line(jstr(m["from"]["emailAddress"], "name"), 100);
                r["FROMADDR"] = jstr(m["from"]["emailAddress"], "address");
            }
            r["SUBJECT"] = one_line(jstr(m, "subject"), 254);
            r["ISREAD"] = tf(!(m.contains("isRead") && m["isRead"].is_boolean() && !m["isRead"].get<bool>()));
            r["HASATTACH"] = tf(m.value("hasAttachments", false));
            rows.push_back(std::move(r));
        }
        finish_into("LIST MAIL", "M365MAIL", opts, rows, " (newest Inbox headers)");
        return;
    }

    say("LIST MAIL: " + std::to_string(msgs.size()) + " newest Inbox message(s), local time (* = unread)");
    for (const auto& m : msgs) {
        std::tm rt{};
        std::string when = "(no time)      ";
        if (parse_graph_time(jstr(m, "receivedDateTime"), rt)) when = fmt(local_tm(utc_to_time_t(rt)), "%a %m-%d %H:%M");
        std::string from;
        if (m.contains("from") && m["from"].is_object() && m["from"].contains("emailAddress") &&
            m["from"]["emailAddress"].is_object()) {
            from = jstr(m["from"]["emailAddress"], "name");
            if (from.empty()) from = jstr(m["from"]["emailAddress"], "address");
        }
        if (from.empty()) from = "(unknown sender)";
        std::string subject = jstr(m, "subject");
        if (subject.empty()) subject = "(no subject)";
        const bool unread = m.contains("isRead") && m["isRead"].is_boolean() && !m["isRead"].get<bool>();
        std::ostringstream line;
        line << "  " << (unread ? '*' : ' ') << " " << when << "  " << std::left << std::setw(24)
             << one_line(from, 24) << "  " << one_line(subject, 70);
        if (m.value("hasAttachments", false)) line << "  [attachment]";
        std::cout << line.str() << "\n";
    }
}

// OneDrive folder path: names separated by /, no "..", none of the characters
// OneDrive itself forbids. Returns the canonical path without outer slashes.
bool clean_drive_path(const std::string& in, std::string& out, std::string& err)
{
    out.clear();
    std::string seg;
    std::vector<std::string> segs;
    auto flush = [&]() -> bool {
        // OneDrive trims trailing spaces and dots; refuse them rather than guess.
        if (seg.empty()) return true;
        if (seg == "." || seg == "..") { err = "'..' and '.' are not allowed in PATH"; return false; }
        if (seg.back() == ' ' || seg.back() == '.') { err = "a folder name in PATH ends with a space or a dot"; return false; }
        segs.push_back(seg);
        seg.clear();
        return true;
    };
    for (unsigned char c : in) {
        if (c < 0x20 || c == 0x7f) { err = "PATH contains a control character"; return false; }
        if (std::string("\\:*?\"<>|").find(static_cast<char>(c)) != std::string::npos) {
            err = std::string("PATH may not contain ") + static_cast<char>(c);
            return false;
        }
        if (c == '/') { if (!flush()) return false; continue; }
        seg += static_cast<char>(c);
    }
    if (!flush()) return false;
    for (std::size_t i = 0; i < segs.size(); ++i) out += (i ? "/" : "") + segs[i];
    if (out.size() > 400) { err = "PATH is too long"; return false; }
    return true;
}

std::string pct_encode_segment(const std::string& s)
{
    static const char* hex = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += static_cast<char>(c);
        else { o += '%'; o += hex[c >> 4]; o += hex[c & 15]; }
    }
    return o;
}

std::string human_size(double b)
{
    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    int u = 0;
    while (b >= 1024.0 && u < 4) { b /= 1024.0; ++u; }
    std::ostringstream o;
    if (u == 0) o << static_cast<long long>(b) << " B";
    else o << std::fixed << std::setprecision(1) << b << " " << units[u];
    return o.str();
}

void do_list_files(std::istringstream& S)
{
    std::string tok, raw, err;
    bool have_path = false;
    ListOpts opts;
    while (S >> tok) {
        if (upper(tok) == "INTO" && !opts.into) {
            if (!parse_into(S, opts, err)) { say("LIST FILES: " + err); return; }
            continue;
        }
        if (upper(tok) == "PATH" && !have_path) {
            // The rest of the line is the path, so folder names may have spaces.
            std::getline(S, raw);
            const auto b = raw.find_first_not_of(" \t");
            raw = b == std::string::npos ? std::string() : raw.substr(b);
            while (!raw.empty() && (raw.back() == ' ' || raw.back() == '\t' || raw.back() == '\r')) raw.pop_back();
            if (raw.size() >= 2 && raw.front() == '"' && raw.back() == '"') raw = raw.substr(1, raw.size() - 2);
            if (raw.empty()) { say("LIST FILES: PATH expects a folder, for example PATH Documents/School"); return; }
            have_path = true;
            continue;
        }
        say("LIST FILES: unexpected '" + tok + "'");
        return;
    }
    std::string path;
    if (have_path && !clean_drive_path(raw, path, err)) { say("LIST FILES: " + err); return; }
    if (!network_ok("LIST FILES")) return;

    std::string url = "/me/drive/root";
    if (!path.empty()) {
        std::string enc, seg;
        for (char c : path + "/") {
            if (c == '/') { enc += (enc.empty() ? "" : "/") + pct_encode_segment(seg); seg.clear(); }
            else seg += c;
        }
        url += ":/" + enc + ":";
    }
    url += "/children?$select=id,name,size,lastModifiedDateTime,folder,file&$top=200";

    std::vector<json> items;
    bool truncated = false;
    int status = 0;
    const bool ok = get_pages("LIST FILES", url, kScopeFiles, kFilesMax, items, truncated, status);
    record("LIST FILES", status, ok ? "ok rows=" + std::to_string(items.size()) : "failed");
    if (!ok) return;

    std::stable_sort(items.begin(), items.end(), [](const json& a, const json& b) {
        const bool fa = a.contains("folder"), fb = b.contains("folder");
        if (fa != fb) return fa;
        return lower(jstr(a, "name")) < lower(jstr(b, "name"));
    });
    if (opts.into) {
        std::vector<cli::lms::Row> rows;
        for (const auto& it : items) {
            cli::lms::Row r;
            r["ITEMID"] = jstr(it, "id");
            r["FOLDER"] = "/" + path;
            r["NAME"] = one_line(jstr(it, "name"), 254);
            const bool is_dir = it.contains("folder") && it["folder"].is_object();
            r["ISFOLDER"] = tf(is_dir);
            if (it.contains("size") && it["size"].is_number()) r["SIZE"] = std::to_string(it["size"].get<long long>());
            if (is_dir && it["folder"].contains("childCount") && it["folder"]["childCount"].is_number())
                r["CHILDREN"] = std::to_string(it["folder"]["childCount"].get<long long>());
            r["MODIFIED"] = cli::lms::iso_to_stamp(jstr(it, "lastModifiedDateTime"));
            rows.push_back(std::move(r));
        }
        finish_into("LIST FILES", "M365FILES", opts, rows, " from OneDrive /" + path +
                    (truncated ? " (first " + std::to_string(kFilesMax) + " only)" : ""));
        return;
    }
    say("LIST FILES: " + std::to_string(items.size()) + " item(s) in OneDrive /" + path + ", local time" +
        (truncated ? " (first " + std::to_string(kFilesMax) + " only)" : ""));
    for (const auto& it : items) {
        std::tm mt{};
        std::string when = "(no date)       ";
        if (parse_graph_time(jstr(it, "lastModifiedDateTime"), mt)) when = fmt(local_tm(utc_to_time_t(mt)), "%Y-%m-%d %H:%M");
        std::string size, count;
        if (it.contains("folder") && it["folder"].is_object()) {
            size = "<DIR>";
            if (it["folder"].contains("childCount") && it["folder"]["childCount"].is_number())
                count = "  (" + std::to_string(it["folder"]["childCount"].get<long long>()) + " items)";
        } else if (it.contains("size") && it["size"].is_number()) {
            size = human_size(it["size"].get<double>());
        }
        std::ostringstream line;
        line << "  " << when << "  " << std::right << std::setw(10) << size << "  " << one_line(jstr(it, "name"), 80)
             << count;
        std::cout << line.str() << "\n";
    }
}

// One address: local@domain, no spaces, commas or semicolons (one recipient
// only), at most 254 characters.
bool plausible_address(const std::string& a)
{
    if (a.empty() || a.size() > 254) return false;
    const auto at = a.find('@');
    if (at == std::string::npos || at == 0 || at + 1 >= a.size() || a.find('@', at + 1) != std::string::npos)
        return false;
    for (unsigned char c : a)
        if (c <= 0x20 || c == 0x7f || c == ',' || c == ';' || c == '<' || c == '>' || c == '"') return false;
    return a.find('.', at) != std::string::npos;
}

bool valid_utf8(const std::string& s)
{
    std::size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        // Continuation bytes this lead byte needs; 4 marks an invalid lead.
        const std::size_t n = c < 0x80 ? 0 : (c >> 5) == 0x6 ? 1 : (c >> 4) == 0xE ? 2 : (c >> 3) == 0x1E ? 3 : 4;
        if (n == 4 || i + n >= s.size() + (n == 0 ? 1 : 0)) return false;
        for (std::size_t k = 1; k <= n; ++k)
            if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
        i += n + 1;
    }
    return true;
}

// House rule MW1: narrow text on Windows is the Windows code page. A body file
// that is not UTF-8 is read as the ANSI code page there; elsewhere bad bytes
// are replaced (U+FFFD) when the JSON is written.
bool ansi_to_utf8(std::string& s)
{
#ifdef _WIN32
    if (s.empty()) return true;
    const int wn = MultiByteToWideChar(CP_ACP, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (wn <= 0) return false;
    std::wstring w(static_cast<std::size_t>(wn), L'\0');
    MultiByteToWideChar(CP_ACP, 0, s.data(), static_cast<int>(s.size()), &w[0], wn);
    const int un = WideCharToMultiByte(CP_UTF8, 0, w.data(), wn, nullptr, 0, nullptr, nullptr);
    if (un <= 0) return false;
    std::string u(static_cast<std::size_t>(un), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), wn, &u[0], un, nullptr, nullptr);
    s.swap(u);
    return true;
#else
    (void)s;
    return false;
#endif
}

void do_send(std::istringstream& S)
{
    std::string body_file, to, subject, tok;
    while (S >> tok) {
        const std::string key = upper(tok);
        if (key == "FROM") {
            if (!(S >> body_file)) { say("SEND: FROM expects a file path"); return; }
            continue;
        }
        if (key == "TO") {
            if (!(S >> to)) { say("SEND: TO expects one address"); return; }
            continue;
        }
        if (key == "SUBJECT") {
            std::getline(S, subject);
            const auto b = subject.find_first_not_of(" \t");
            subject = b == std::string::npos ? std::string() : subject.substr(b);
            while (!subject.empty() && (subject.back() == ' ' || subject.back() == '\r')) subject.pop_back();
            break;
        }
        say("SEND: unexpected '" + tok + "'");
        usage();
        return;
    }
    if (body_file.empty()) { say("SEND: needs FROM <body-file>"); return; }
    if (subject.empty()) { say("SEND: needs SUBJECT <text> (last, reads to end of line)"); return; }
    for (unsigned char c : subject)
        if (c < 0x20 || c == 0x7f) { say("SEND: SUBJECT contains a control character"); return; }
    if (subject.size() > kSendMaxSubject) { say("SEND: SUBJECT is longer than 255 characters"); return; }
    if (!to.empty() && !plausible_address(to)) { say("SEND: '" + to + "' is not one plausible address"); return; }

    std::error_code ec;
    const fs::path bp(body_file);
    if (!fs::is_regular_file(bp, ec)) { say("SEND: body file not found: " + body_file); return; }
    const auto bytes = fs::file_size(bp, ec);
    if (ec) { say("SEND: cannot read body file: " + body_file); return; }
    if (bytes > kSendMaxBody) { say("SEND: body file is larger than 128 KB"); return; }
    std::string body;
    {
        std::ifstream in(bp, std::ios::binary);
        if (!in) { say("SEND: cannot read body file: " + body_file); return; }
        std::ostringstream ss;
        ss << in.rdbuf();
        body = ss.str();
    }
    if (body.find('\0') != std::string::npos) { say("SEND: the body file is not plain text"); return; }
    if (body.size() >= 3 && static_cast<unsigned char>(body[0]) == 0xEF &&
        static_cast<unsigned char>(body[1]) == 0xBB && static_cast<unsigned char>(body[2]) == 0xBF)
        body.erase(0, 3);
    std::string note;
    if (!valid_utf8(body)) note = ansi_to_utf8(body) ? " (read as the Windows code page)" : " (bytes that are not UTF-8 were replaced)";
    if (!valid_utf8(subject) && !ansi_to_utf8(subject)) {
        say("SEND: SUBJECT is not valid text");
        return;
    }

    if (!network_ok("SEND")) return;

    // TO defaults to the signed-in account's own address, read from Graph so
    // that "send to myself" never needs the address typed.
    int status = 0;
    if (to.empty()) {
        json me;
        if (!graph_get("SEND", "/me?$select=mail,userPrincipalName", kScopeMe, me, status)) return;
        to = jstr(me, "mail");
        if (to.empty()) to = jstr(me, "userPrincipalName");
        if (!plausible_address(to)) { say("SEND: could not find your own address; give TO <address>"); return; }
    }

    json msg;
    msg["message"]["subject"] = subject;
    msg["message"]["body"]["contentType"] = "Text";
    msg["message"]["body"]["content"] = body;
    msg["message"]["toRecipients"] = json::array({json{{"emailAddress", json{{"address", to}}}}});
    msg["saveToSentItems"] = true;
    // Invalid UTF-8 in the file is replaced rather than refused, so a
    // Windows code-page file still sends; the replacement shows as U+FFFD.
    const std::string payload = msg.dump(-1, ' ', false, json::error_handler_t::replace);

    json reply;
    const bool ok = graph_call("POST", "SEND", "/me/sendMail", kScopeSend, payload, reply, status);
    record("SEND", status, ok ? "accepted" : "failed");
    if (!ok) {
        say("SEND: not sent. No fallback is tried; SMTP SEND can send through a configured mail server instead.");
        return;
    }
    say("SEND: accepted by Microsoft (HTTP " + std::to_string(status) + "): '" + one_line(subject, 60) + "' to " + to +
        ", " + std::to_string(body.size()) + " bytes" + note + "; a copy is in Sent Items");
}

void do_list(std::istringstream& S)
{
    std::string what;
    S >> what;
    what = upper(what);
    if (what == "CAL") { do_list_cal(S); return; }
    if (what == "MAIL") { do_list_mail(S); return; }
    if (what == "FILES") { do_list_files(S); return; }
    say("LIST: expected LIST CAL [DAYS <n>], LIST MAIL [TOP <n>] or LIST FILES [PATH <folder>], each with optional INTO [<table>]");
}

} // namespace

void cmd_M365(DbArea&, std::istringstream& S)
{
    std::string sub;
    if (!(S >> sub)) { usage(); return; }
    sub = upper(sub);

    if (sub == "USAGE" || sub == "HELP" || sub == "?") { usage(); return; }
    if (sub == "STATUS") { do_status(); return; }
    if (sub == "AUTH" || sub == "LOGIN") { do_auth(S); return; }
    if (sub == "LOGOUT") { do_logout(); return; }
    if (sub == "ME" || sub == "WHOAMI") { do_me(); return; }
    if (sub == "LIST") { do_list(S); return; }
    if (sub == "SEND") { do_send(S); return; }

    say("unknown verb '" + sub + "'");
    usage();
}
