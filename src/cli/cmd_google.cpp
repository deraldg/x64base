// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: GOOGLE
// project: project.x64base.runtime
// lane: google_command
// owner: member.derald
// status: experimental

// @dottalk.usage v1
// owner: DOT|GOOGLE
// command: GOOGLE
// category: network
// status: experimental
// noargs: usage
// effect: network
// mutates: remote-google-calendar
// usage-access: GOOGLE USAGE
// summary:
//   Put an app's dates on your own Google Calendar. Optional connector: needs a
//   Google account, a client you make once at Google, and network access. Signs
//   in through your browser and writes only to a calendar it made itself.
//
// usage:
//   GOOGLE USAGE
//   GOOGLE STATUS
//   GOOGLE CLIENT SET FROM <json-file>
//   GOOGLE CLIENT CLEAR
//   GOOGLE AUTH [FOR CAL] [WAIT <seconds>] [NOBROWSER]
//   GOOGLE LOGOUT
//   GOOGLE ME
//   GOOGLE PUT CAL [CHECK] [EMPTYOK] [CALENDAR <name to end of line>]
//   GOOGLE LIST CAL [DAYS <n>] [CALENDAR <name to end of line>]
//
// examples:
//   GOOGLE CLIENT SET FROM C:\Users\me\Downloads\client_secret.json
//   GOOGLE AUTH FOR CAL
//   GOOGLE ME
//   USE EVENTS
//   GOOGLE PUT CAL CHECK
//   GOOGLE PUT CAL CALENDAR Garden club
//   GOOGLE LIST CAL DAYS 30 CALENDAR Garden club
//   GOOGLE LOGOUT
//
// notes:
//   GOOGLE with no arguments shows usage.
//   USAGE and STATUS make no network request, need no permission, and never print a token or a secret.
//   CLIENT SET FROM reads the file Google gives you when you create an OAuth client of type Desktop app. It is copied into this user's own folder (encrypted with DPAPI on Windows); the client is never part of x64base or of git.
//   AUTH opens your browser at Google and waits up to 5 minutes for the answer, which comes back to this machine only (http://127.0.0.1). It uses PKCE. AUTH alone asks who you are; AUTH FOR CAL also asks for the calendar permission.
//   The calendar permission is calendar.app.created: GOOGLE can make calendars of its own and change events on those. It cannot see or change your other calendars.
//   PUT CAL reads the table in the current work area. It needs the fields EVKEY, TITLE and STARTS, and uses ENDS, PLACE and NOTE when they are there. STARTS and ENDS are D, T or C fields; C holds YYYY-MM-DD or YYYY-MM-DD HH:MM. A date alone is an all-day event; a time is this computer's local time. Without ENDS an event lasts the day, or one hour. ENDS of an all-day event is its last day.
//   PUT CAL makes the calendar match the rows: new rows are added, changed rows are changed, and events whose row is gone are removed. It touches only events it wrote from a table of the same name, so several tables can share a calendar. Running it again with the same rows changes nothing. SET FILTER and SET DELETED decide which rows count.
//   PUT CAL with no rows would remove every event the table wrote before, so it refuses unless you add EMPTYOK.
//   PUT CAL CHECK shows what the rows say and makes no network request.
//   The calendar is named DotTalk++ unless CALENDAR names another. It is made the first time it is needed.
//   LIST CAL shows one of GOOGLE's own calendars from today on (DAYS, default 30, 1 to 366).
//   A Google app in Testing mode loses its sign-in after 7 days: run GOOGLE AUTH again.
//   An organization's account may need its administrator to approve the app first.
//   LOGOUT revokes the sign-in at Google and removes it here. The calendars stay in your Google account.
//   Network verbs need DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1, and the host.shell permission.
//   AI members may run USAGE and STATUS only.
//
// risk:
//   network_access: AUTH LOGOUT ME PUT LIST
//   launches_external_process: AUTH (your browser)
//   writes_filesystem: CLIENT AUTH LOGOUT PUT (its own folder, %LOCALAPPDATA%\x64base\google)
//   reads_local_filesystem: CLIENT SET FROM reads the file you name
//   sends_outbound_mail: no
//   mutates_table_data: no
//   mutates_remote: PUT CAL (a calendar GOOGLE made in your account); LOGOUT (revokes the sign-in)
//   personal_data: yes. PUT CAL sends the titles, places, notes and times in the table to Google. The selfdoc event log records the verb, HTTP status and counts only
//
// related:
//   M365
//   SMTP
//   CANVAS
//

// AIF-223. Design: docs/maintenance/GOOGLE_COMMAND_SCOPING_V1.md.
//
// The sign-in is the CANVAS one (src/cli/lms/lms_oauth.hpp: PKCE and state
// from libsodium, a one-shot listener on 127.0.0.1), and the files are kept by
// lms_core's save_protected. Nothing here needs Python. The refresh token is on
// disk, protected; the access token lives only in this process.

#include "cli/external_process_policy.hpp"
#include "cli/lms/lms_core.hpp"
#include "cli/lms/lms_oauth.hpp"
#include "cli/net/http_client.hpp"
#include "cli/web_launch.hpp"
#include "filters/filter_registry.hpp"
#include "xbase.hpp"
#include "xbase/fields.hpp"

#include <nlohmann/json.hpp>
#include <sodium.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using nlohmann::json;
using cli::lms::Provider;
using cli::lms::Site;
using cli::lms::TokenKind;
using cli::lms::upper;
using cli::lms::trim;
using cli::lms::jtext;
using xbase::DbArea;

namespace {

constexpr Provider kGoogle{"GOOGLE", "google", "X64BASE_GOOGLE_STATE", nullptr,
                           L"x64base google sign-in", "Google", false, "USAGE and STATUS"};
constexpr const char* kTestBaseEnv = "X64BASE_GOOGLE_TEST_BASE";   // loopback only
constexpr const char* kScopeIdentity = "openid email";
constexpr const char* kScopeCal = "https://www.googleapis.com/auth/calendar.app.created";
constexpr const char* kDefaultCalendar = "DotTalk++";
constexpr int kDefaultWait = 300;
constexpr int kRefreshMargin = 60;
constexpr int kMaxTries = 4;                // one call, when Google says "slow down"
constexpr std::size_t kMaxEvents = 2000;    // rows of one PUT
constexpr int kMaxPages = 50;

void say(const std::string& line) { cli::lms::say(kGoogle, line); }

void wipe(std::string& s) { std::fill(s.begin(), s.end(), '\0'); s.clear(); }

void usage()
{
    std::cout <<
        "GOOGLE -- put an app's dates on your own Google Calendar\n"
        "  GOOGLE USAGE | STATUS\n"
        "  GOOGLE CLIENT SET FROM <json-file>     the Desktop app client you made at Google\n"
        "  GOOGLE CLIENT CLEAR\n"
        "  GOOGLE AUTH [FOR CAL] [WAIT <seconds>] [NOBROWSER]\n"
        "  GOOGLE LOGOUT\n"
        "  GOOGLE ME\n"
        "  GOOGLE PUT CAL [CHECK] [EMPTYOK] [CALENDAR <name>]\n"
        "  GOOGLE LIST CAL [DAYS <n>] [CALENDAR <name>]\n"
        "PUT CAL reads the current table: EVKEY, TITLE, STARTS, and ENDS, PLACE, NOTE if present.\n"
        "It writes only to a calendar GOOGLE made itself; it cannot see your other calendars.\n"
        "See docs/manuals/user/google.md\n";
}

// --- where Google is ----------------------------------------------------------

struct Ends {
    std::string auth, token, revoke, userinfo, calendar;
    Site site;   // slug names the files; the test server never shares them
};

bool endpoints(Ends& e, std::string& err)
{
    const char* t = std::getenv(kTestBaseEnv);
    if (!t || !*t) {
        e.auth = "https://accounts.google.com/o/oauth2/v2/auth";
        e.token = "https://oauth2.googleapis.com/token";
        e.revoke = "https://oauth2.googleapis.com/revoke";
        e.userinfo = "https://openidconnect.googleapis.com/v1/userinfo";
        e.calendar = "https://www.googleapis.com/calendar/v3";
        e.site.url = "https://www.googleapis.com";
        e.site.slug = "google";
        return true;
    }
    if (!cli::lms::make_site(t, e.site, err) || !e.site.loopback) {
        err = std::string(kTestBaseEnv) + " accepts only a loopback address (a test server on this machine)";
        return false;
    }
    e.site.slug = "google-test";
    e.auth = e.site.url + "/o/oauth2/v2/auth";
    e.token = e.site.url + "/token";
    e.revoke = e.site.url + "/revoke";
    e.userinfo = e.site.url + "/v1/userinfo";
    e.calendar = e.site.url + "/calendar/v3";
    return true;
}

fs::path state_file(const Ends& e, const char* ext)
{
    return cli::lms::state_dir(kGoogle) / (e.site.slug + ext);
}

// Reads one of GOOGLE's small JSON files. False with an empty `err` when it is
// not there.
bool load_json(const Ends& e, const char* ext, const char* redo, json& j, std::string& err)
{
    std::string text;
    err.clear();
    const TokenKind k = cli::lms::load_protected(kGoogle, state_file(e, ext), text, err, redo);
    if (k == TokenKind::None) return false;
#ifdef _WIN32
    if (k == TokenKind::Plain && !e.site.loopback) {
        wipe(text);
        err = state_file(e, ext).filename().string() + " is not encrypted -- run " + redo + " again";
        return false;
    }
#endif
    j = json::parse(text, nullptr, false);
    wipe(text);
    if (!j.is_object()) { err = state_file(e, ext).filename().string() + " is not readable -- run " + std::string(redo) + " again"; return false; }
    return true;
}

bool save_json(const Ends& e, const char* ext, const json& j, std::string& err)
{
    std::string text = j.dump();
    const bool ok = cli::lms::save_protected(kGoogle, state_file(e, ext), text, err);
    wipe(text);
    return ok;
}

// --- the client and the sign-in -------------------------------------------------

struct Client { std::string id, secret; ~Client() { wipe(secret); } };

struct SignIn {
    std::string client_id, refresh_token, sub, email, scope, at;
    ~SignIn() { wipe(refresh_token); }
};

bool load_client(const Ends& e, Client& c, std::string& err)
{
    json j;
    if (!load_json(e, ".client", "GOOGLE CLIENT SET", j, err)) {
        if (err.empty()) err = "no client yet -- make one at Google (Desktop app), then GOOGLE CLIENT SET FROM <json-file>";
        return false;
    }
    c.id = jtext(j, "client_id");
    c.secret = jtext(j, "client_secret");
    if (c.id.empty()) { err = "the stored client has no id -- run GOOGLE CLIENT SET again"; return false; }
    return true;
}

bool load_signin(const Ends& e, SignIn& s, std::string& err)
{
    json j;
    if (!load_json(e, ".signin", "GOOGLE AUTH", j, err)) {
        if (err.empty()) err = "not signed in -- run GOOGLE AUTH";
        return false;
    }
    s.client_id = jtext(j, "client_id");
    s.refresh_token = jtext(j, "refresh_token");
    s.sub = jtext(j, "sub");
    s.email = jtext(j, "email");
    s.scope = jtext(j, "scope");
    s.at = jtext(j, "at");
    return true;
}

bool has_scope(const std::string& scopes, const std::string& want)
{
    std::istringstream in(scopes);
    std::string w;
    while (in >> w) if (w == want) return true;
    return false;
}

std::string form(const std::string& k, const std::string& v)
{
    return cli::net::form_encode(k) + "=" + cli::net::form_encode(v);
}

// Google answers errors in two shapes: {"error":"x","error_description":"y"}
// from the sign-in service, {"error":{"message":...,"errors":[{"reason":..}]}}
// from the calendar.
std::string error_words(const cli::net::HttpResponse& r, std::string* reason = nullptr)
{
    std::string out = "HTTP " + std::to_string(r.status);
    const json j = json::parse(r.body, nullptr, false);
    if (!j.is_object() || !j.contains("error")) return out;
    const json& e = j["error"];
    std::string why, msg;
    if (e.is_string()) { why = e.get<std::string>(); msg = jtext(j, "error_description"); }
    else if (e.is_object()) {
        msg = jtext(e, "message");
        if (e.contains("errors") && e["errors"].is_array() && !e["errors"].empty()) why = jtext(e["errors"][0], "reason");
        if (why.empty()) why = jtext(e, "status");
    }
    if (reason) *reason = why;
    if (!why.empty()) out += " " + why;
    if (!msg.empty()) out += " (" + msg.substr(0, 300) + ")";
    return cli::net::redact(out);
}

bool post_form(const std::string& url, const std::string& body, cli::net::HttpResponse& r, std::string& err)
{
    cli::net::HttpRequest q;
    q.method = "POST";
    q.url = url;
    q.body = body;
    q.content_type = "application/x-www-form-urlencoded";
    q.headers.push_back({"Accept", "application/json"});
    q.follow_redirects = false;
    const bool ok = cli::net::http_request(q, r, err);
    wipe(q.body);
    if (!ok) err = cli::net::redact(err);
    return ok;
}

// The access token, for this process only.
struct Access {
    std::string token, slug, signed_in_at;
    long long expires = 0;
    void clear() { wipe(token); expires = 0; }
    ~Access() { clear(); }
};
Access& access() { static Access a; return a; }

bool take_access(const Ends& e, const std::string& at, const json& j)
{
    const std::string t = jtext(j, "access_token");
    if (t.empty()) return false;
    Access& a = access();
    a.token = t;
    a.slug = e.site.slug;
    a.signed_in_at = at;
    a.expires = static_cast<long long>(std::time(nullptr)) + std::max(0LL, cli::lms::jint(j, "expires_in"));
    return true;
}

bool fresh_access(const Ends& e, const SignIn& s, const std::string& what)
{
    Access& a = access();
    if (!a.token.empty() && a.slug == e.site.slug && a.signed_in_at == s.at &&
        a.expires - kRefreshMargin > static_cast<long long>(std::time(nullptr)))
        return true;
    a.clear();
    Client c;
    std::string err;
    if (!load_client(e, c, err)) { say(what + ": " + err); return false; }
    if (c.id != s.client_id) { say(what + ": the client changed since you signed in -- run GOOGLE AUTH"); return false; }
    std::string body = form("grant_type", "refresh_token") + "&" + form("client_id", c.id) + "&" +
                       form("refresh_token", s.refresh_token);
    if (!c.secret.empty()) body += "&" + form("client_secret", c.secret);
    cli::net::HttpResponse r;
    const bool sent = post_form(e.token, body, r, err);
    wipe(body);
    cli::lms::record(kGoogle, e.site, "REFRESH", "endpoint", "/token", sent ? r.status : 0, 0, sent && r.ok() ? "ok" : "error");
    if (!sent) { say(what + ": " + err); return false; }
    std::string reason;
    if (!r.ok()) {
        const std::string why = error_words(r, &reason);
        say(what + ": Google did not renew the sign-in: " + why +
            (reason == "invalid_grant" ? " -- it was removed or has run out (an app in Testing mode lasts 7 days); run GOOGLE AUTH" : ""));
        return false;
    }
    const json j = json::parse(r.body, nullptr, false);
    wipe(r.body);
    if (!take_access(e, s.at, j)) { say(what + ": Google's answer holds no access token"); return false; }
    return true;
}

// One call to a Google API. `status` is always the last HTTP status; a 404,
// 409 or 410 is left to the caller when it says so, anything else is printed.
bool api(const Ends& e, const SignIn& s, const std::string& what, const std::string& method, const std::string& url,
         const json* body, json& out, int& status, const std::set<int>& quiet = {})
{
    status = 0;
    bool renewed = false;
    for (int attempt = 1;; ++attempt) {
        if (!fresh_access(e, s, what)) return false;
        cli::net::HttpRequest q;
        q.method = method;
        q.url = url;
        q.headers.push_back({"Authorization", "Bearer " + access().token});
        q.headers.push_back({"Accept", "application/json"});
        if (body) { q.body = body->dump(); q.content_type = "application/json; charset=utf-8"; }
        q.follow_redirects = false;
        cli::net::HttpResponse r;
        std::string err;
        const bool sent = cli::net::http_request(q, r, err);
        wipe(q.headers.front().value);
        if (!sent) { say(what + ": " + cli::net::redact(err)); return false; }
        status = r.status;
        if (r.ok()) { out = r.body.empty() ? json::object() : json::parse(r.body, nullptr, false); return true; }
        if (r.status == 401 && !renewed) { renewed = true; access().clear(); continue; }
        std::string reason;
        const std::string why = error_words(r, &reason);
        const bool busy = r.status == 429 || r.status >= 500 ||
                          (r.status == 403 && (reason == "rateLimitExceeded" || reason == "userRateLimitExceeded"));
        if (busy && attempt < kMaxTries) {
            int wait = 1 << (attempt - 1);
            const std::string ra = r.header("Retry-After");
            if (cli::lms::all_digits(ra) && !ra.empty() && ra.size() < 4) wait = std::min(30, std::max(wait, std::stoi(ra)));
            std::this_thread::sleep_for(std::chrono::seconds(wait));
            continue;
        }
        if (quiet.count(r.status)) return false;
        std::string hint;
        if (r.status == 401) hint = " -- run GOOGLE AUTH";
        else if (reason == "accessNotConfigured" || reason == "SERVICE_DISABLED")
            hint = " -- turn on the Google Calendar API for your project in the Google Cloud console";
        else if (r.status == 403 && reason == "insufficientPermissions") hint = " -- run GOOGLE AUTH FOR CAL";
        else if (busy) hint = " -- Google is busy; try again later";
        say(what + ": " + why + hint);
        return false;
    }
}

// Gate, client place and sign-in for a verb that talks to Google.
bool ready(const std::string& what, Ends& e, SignIn& s, const char* scope)
{
    if (!cli::lms::network_ok(kGoogle, what)) return false;
    std::string err;
    if (!endpoints(e, err) || !load_signin(e, s, err)) { say(what + ": " + err); return false; }
    if (scope && !has_scope(s.scope, scope)) {
        say(what + ": this sign-in has no calendar permission -- run GOOGLE AUTH FOR CAL and leave the calendar box ticked");
        return false;
    }
    return true;
}

// --- CLIENT --------------------------------------------------------------------

void do_client(std::istringstream& S)
{
    std::string sub;
    S >> sub;
    sub = upper(sub);
    Ends e;
    std::string err;
    if (sub == "CLEAR") {
        if (!cli::lms::identity_ok(kGoogle, "CLIENT")) return;
        if (!endpoints(e, err)) { say("CLIENT: " + err); return; }
        std::error_code ec;
        const bool had = fs::remove(state_file(e, ".client"), ec);
        say(std::string("CLIENT CLEAR: ") + (had ? "the client is removed from this computer" : "no client was stored"));
        return;
    }
    std::string from, path;
    S >> from;
    std::getline(S, path);
    path = trim(path);
    if (path.size() > 1 && path.front() == '"' && path.back() == '"') path = path.substr(1, path.size() - 2);
    if (sub != "SET" || upper(from) != "FROM" || path.empty()) {
        say("CLIENT: expected CLIENT SET FROM <json-file> or CLIENT CLEAR");
        return;
    }
    if (!cli::lms::identity_ok(kGoogle, "CLIENT")) return;
    if (!endpoints(e, err)) { say("CLIENT: " + err); return; }
    std::error_code ec;
    const auto size = fs::file_size(fs::path(path), ec);
    std::ifstream in(fs::path(path), std::ios::binary);
    if (ec || !in) { say("CLIENT SET: cannot read " + path); return; }
    if (size > 64 * 1024) { say("CLIENT SET: that file is too large to be a client file"); return; }
    const json j = json::parse(in, nullptr, false);
    if (j.is_object() && j.contains("web")) {
        say("CLIENT SET: that client is for a web site; create one of type Desktop app and use its file");
        return;
    }
    if (!j.is_object() || !j.contains("installed") || !j["installed"].is_object()) {
        say("CLIENT SET: that is not the file Google gives for a Desktop app client");
        return;
    }
    const json& k = j["installed"];
    const std::string id = jtext(k, "client_id");
    const std::string tail = ".apps.googleusercontent.com";
    if (id.size() <= tail.size() || id.compare(id.size() - tail.size(), tail.size(), tail) != 0 ||
        !std::all_of(id.begin(), id.end(), [](unsigned char c) { return std::isalnum(c) || c == '.' || c == '-' || c == '_'; })) {
        say("CLIENT SET: the file holds no Google client id");
        return;
    }
    // Only the id and the secret are kept. The addresses in the file are not
    // used: a changed file must not be able to send a sign-in elsewhere.
    if (!save_json(e, ".client", json{{"client_id", id}, {"client_secret", jtext(k, "client_secret")}}, err)) {
        say("CLIENT SET: " + err);
        return;
    }
    say("CLIENT SET: client stored in " + state_file(e, ".client").string());
    say("CLIENT SET: next GOOGLE AUTH FOR CAL. Keep the downloaded file out of shared folders and out of git.");
}

// --- AUTH ----------------------------------------------------------------------

std::string answer_page()
{
    return "<!doctype html><html><head><meta charset=\"utf-8\"><title>x64base GOOGLE</title></head>"
           "<body style=\"font-family:sans-serif;max-width:40em;margin:3em auto\">"
           "<h1>x64base GOOGLE</h1><p>The answer from Google reached the console. You can close this tab.</p>"
           "<p>The console says whether the sign-in worked.</p></body></html>";
}

bool who(const Ends& e, SignIn& s, const std::string& what)
{
    json j;
    int status = 0;
    if (!api(e, s, what, "GET", e.userinfo, nullptr, j, status)) return false;
    s.sub = jtext(j, "sub");
    s.email = jtext(j, "email");
    cli::lms::record(kGoogle, e.site, what, "endpoint", "/v1/userinfo", status, 1, "ok");
    if (s.sub.empty()) { say(what + ": Google did not say who signed in"); return false; }
    return true;
}

void do_auth(std::istringstream& S)
{
    bool want_cal = false, browser = true;
    int wait_s = kDefaultWait;
    std::string w;
    const std::string shape = "AUTH [FOR CAL] [WAIT <seconds>] [NOBROWSER]";
    while (S >> w) {
        const std::string u = upper(w);
        if (u == "NOBROWSER") { browser = false; continue; }
        if (u == "WAIT") {
            std::string n;
            if (!(S >> n) || !cli::lms::all_digits(n) || n.size() > 3 || std::stoi(n) < 10 || std::stoi(n) > 900) {
                say("AUTH: WAIT expects 10 to 900 seconds"); return;
            }
            wait_s = std::stoi(n);
            continue;
        }
        if (u == "FOR") {
            std::string f;
            S >> f;
            if (upper(f) != "CAL") { say("AUTH: FOR expects CAL -- " + shape); return; }
            want_cal = true;
            continue;
        }
        say("AUTH: unexpected '" + w + "' -- " + shape);
        return;
    }
    if (!cli::lms::network_ok(kGoogle, "AUTH")) return;
    Ends e;
    Client c;
    std::string err;
    if (!endpoints(e, err) || !load_client(e, c, err)) { say("AUTH: " + err); return; }
    SignIn before;
    std::string ignore;
    const bool had = load_signin(e, before, ignore);
    // Google does not add permissions to an earlier desktop sign-in, so ask
    // again for what was granted before.
    if (had && has_scope(before.scope, kScopeCal)) want_cal = true;

    cli::lms::oauth::LoopbackListener listener;
    if (!listener.open(0, err)) { say("AUTH: " + err); return; }
    const std::string redirect = "http://127.0.0.1:" + std::to_string(listener.port());
    std::string verifier = cli::lms::oauth::pkce_verifier();
    const std::string state = cli::lms::oauth::random_b64url(24);
    const std::string scope = std::string(kScopeIdentity) + (want_cal ? std::string(" ") + kScopeCal : "");
    const std::string url = e.auth + "?" + form("client_id", c.id) + "&" + form("response_type", "code") + "&" +
        form("redirect_uri", redirect) + "&" + form("scope", scope) + "&" + form("state", state) + "&" +
        form("code_challenge", cli::lms::oauth::pkce_challenge_s256(verifier)) + "&" + form("code_challenge_method", "S256");

    say("AUTH: sign in with your Google account in your browser (waiting up to " + std::to_string(wait_s) + " s):");
    std::cout << "  " << url << "\n" << std::flush;
    if (browser) {
        std::string berr;
        if (cli::web::launch_url(url, berr)) say("AUTH: opened your browser");
        else say("AUTH: could not open a browser (" + berr + "); open the address above yourself");
    }
    std::cout << std::flush;

    std::map<std::string, std::string> answer;
    if (!listener.wait("/", wait_s, answer, answer_page(), err)) {
        wipe(verifier);
        say("AUTH: " + err + "; nothing changed");
        return;
    }
    if (!cli::lms::oauth::same_secret(answer["state"], state)) {
        wipe(verifier);
        say("AUTH: refused -- the answer does not belong to this sign-in (an old tab?); nothing changed");
        return;
    }
    if (!answer["error"].empty()) {
        wipe(verifier);
        const std::string x = answer["error"];
        say("AUTH: Google said " + cli::net::redact(x.substr(0, 80)) +
            (x == "access_denied" ? " -- you chose Cancel, or this account is not on the app's list of test users" :
             x == "admin_policy_enforced" ? " -- the organization's administrator has to allow this app first" : "") +
            "; nothing changed");
        return;
    }
    std::string code = answer["code"];
    wipe(answer["code"]);
    if (code.empty()) { wipe(verifier); say("AUTH: the answer carried no code; nothing changed"); return; }
    std::string body = form("grant_type", "authorization_code") + "&" + form("client_id", c.id) + "&" +
                       form("redirect_uri", redirect) + "&" + form("code", code) + "&" + form("code_verifier", verifier);
    if (!c.secret.empty()) body += "&" + form("client_secret", c.secret);
    wipe(verifier); wipe(code);
    cli::net::HttpResponse r;
    const bool sent = post_form(e.token, body, r, err);
    wipe(body);
    cli::lms::record(kGoogle, e.site, "AUTH", "endpoint", "/token", sent ? r.status : 0, 0, sent && r.ok() ? "ok" : "error");
    if (!sent) { say("AUTH: " + err + "; nothing changed"); return; }
    if (!r.ok()) { say("AUTH: Google refused: " + error_words(r) + "; nothing changed"); wipe(r.body); return; }
    const json j = json::parse(r.body, nullptr, false);
    wipe(r.body);
    SignIn s;
    s.client_id = c.id;
    s.refresh_token = jtext(j, "refresh_token");
    s.scope = jtext(j, "scope");
    s.at = cli::lms::now_stamp() + "-" + cli::lms::oauth::random_b64url(6);
    if (s.refresh_token.empty() || !take_access(e, s.at, j)) {
        access().clear();
        say("AUTH: Google's answer is not complete; nothing changed");
        return;
    }
    if (!who(e, s, "AUTH")) { access().clear(); say("AUTH: nothing changed"); return; }
    if (!save_json(e, ".signin", json{{"client_id", s.client_id}, {"refresh_token", s.refresh_token}, {"sub", s.sub},
                                      {"email", s.email}, {"scope", s.scope}, {"at", s.at}}, err)) {
        say("AUTH: " + err);
        return;
    }
    say("AUTH: signed in as " + (s.email.empty() ? std::string("(address not given)") : s.email));
    if (had && !before.sub.empty() && before.sub != s.sub)
        say("AUTH: note -- this is another account than before; its calendars are its own");
    if (want_cal)
        say(has_scope(s.scope, kScopeCal)
                ? "AUTH: calendar permission given (only calendars GOOGLE makes itself)"
                : "AUTH: the calendar box was not ticked, so PUT CAL will not work; run GOOGLE AUTH FOR CAL again to change that");
}

void do_logout()
{
    if (!cli::lms::identity_ok(kGoogle, "LOGOUT")) return;
    Ends e;
    std::string err;
    if (!endpoints(e, err)) { say("LOGOUT: " + err); return; }
    std::error_code ec;
    if (!fs::exists(state_file(e, ".signin"), ec)) { say("LOGOUT: not signed in"); return; }
    SignIn s;
    const std::string by_hand = "remove it yourself at https://myaccount.google.com/connections";
    std::string tail = "Google was not told (network is off); " + by_hand;
    if (!load_signin(e, s, err)) {
        tail = "Google was not told (" + err + "); " + by_hand;
    } else if (cli::security::env_truthy("DOTTALK_ALLOW_HOST_COMMANDS") && cli::security::env_truthy("DOTTALK_ALLOW_NETWORK") &&
               cli::lms::network_ok(kGoogle, "LOGOUT")) {
        std::string body = form("token", s.refresh_token);
        cli::net::HttpResponse r;
        const bool sent = post_form(e.revoke, body, r, err);
        wipe(body);
        cli::lms::record(kGoogle, e.site, "LOGOUT", "endpoint", "/revoke", sent ? r.status : 0, 0, sent && r.ok() ? "ok" : "error");
        tail = sent && r.ok() ? "and revoked at Google"
                              : "but Google did not confirm (" + (sent ? error_words(r) : err) + "); " + by_hand;
    }
    access().clear();
    fs::remove(state_file(e, ".signin"), ec);
    say("LOGOUT: sign-in removed here, " + tail);
}

void do_me()
{
    Ends e;
    SignIn s;
    if (!ready("ME", e, s, nullptr) || !who(e, s, "ME")) return;
    say("ME: " + (s.email.empty() ? std::string("(address not given)") : s.email));
}

void do_status()
{
    Ends e;
    std::string err;
    if (!endpoints(e, err)) { say("STATUS: " + err); return; }
    say("STATUS");
    Client c;
    std::cout << "  client      : " << (load_client(e, c, err) ? "stored" : err) << "\n";
    SignIn s;
    if (load_signin(e, s, err)) {
        std::cout << "  sign-in     : " << (s.email.empty() ? std::string("stored") : s.email) << ", since "
                  << cli::lms::show_stamp(s.at.substr(0, 14)) << " UTC\n"
                  << "  calendar    : " << (has_scope(s.scope, kScopeCal) ? "allowed, GOOGLE's own calendars only"
                                                                          : "not asked -- GOOGLE AUTH FOR CAL") << "\n";
    } else {
        std::cout << "  sign-in     : " << err << "\n";
    }
    const bool on = cli::security::env_truthy("DOTTALK_ALLOW_HOST_COMMANDS") && cli::security::env_truthy("DOTTALK_ALLOW_NETWORK");
    std::cout << "  network     : " << (on ? "on" : "off (DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1)") << "\n"
              << "  http client : " << (cli::net::available() ? cli::net::backend_name() : "none in this build") << "\n"
              << "  files       : " << cli::lms::state_dir(kGoogle).string() << "\n";
    if (e.site.loopback) std::cout << "  server      : " << e.site.url << " (a test server, not Google)\n";
}

// --- rows to events --------------------------------------------------------------

struct When { bool has_time = false; std::tm tm{}; };

// D "YYYYMMDD", T "YYYYMMDDHHMMSS...", C "YYYY-MM-DD" or "YYYY-MM-DD HH:MM[:SS]".
bool parse_when(const std::string& raw, char type, When& w)
{
    const std::string s = trim(raw);
    std::string d;
    if (type == 'D' || type == 'T') {
        for (char c : s) { if (std::isdigit(static_cast<unsigned char>(c))) d.push_back(c); }
        if (type == 'D' ? d.size() != 8 : d.size() < 14) return false;
        d.resize(type == 'D' ? 8 : 14);
    } else {
        static const std::string pat = "dddd-dd-dd dd:dd:dd";
        if (s.size() != 10 && s.size() != 16 && s.size() != 19) return false;
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (pat[i] == 'd') { if (!std::isdigit(static_cast<unsigned char>(s[i]))) return false; d.push_back(s[i]); }
            else if (s[i] != pat[i] && !(i == 10 && s[i] == 'T')) return false;
        }
        if (d.size() == 12) d += "00";
    }
    auto n = [&](std::size_t at, std::size_t len) { return std::stoi(d.substr(at, len)); };
    if (!cli::lms::valid_date(d.substr(0, 4) + "-" + d.substr(4, 2) + "-" + d.substr(6, 2))) return false;
    w.tm = std::tm{};
    w.tm.tm_year = n(0, 4) - 1900;
    w.tm.tm_mon = n(4, 2) - 1;
    w.tm.tm_mday = n(6, 2);
    w.has_time = d.size() == 14;
    if (w.has_time) {
        w.tm.tm_hour = n(8, 2);
        w.tm.tm_min = n(10, 2);
        w.tm.tm_sec = n(12, 2);
        if (w.tm.tm_hour > 23 || w.tm.tm_min > 59 || w.tm.tm_sec > 59) return false;
    }
    return true;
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

std::string fmt(const std::tm& tm, const char* f)
{
    char buf[64];
    return std::strftime(buf, sizeof buf, f, &tm) ? std::string(buf) : std::string();
}

std::time_t local_to_time(std::tm tm) { tm.tm_isdst = -1; return std::mktime(&tm); }
std::string iso_utc(std::time_t t) { return fmt(utc_tm(t), "%Y-%m-%dT%H:%M:%SZ"); }

// The day after, whatever the clocks do: counted at noon.
std::string day_plus(std::tm tm, int days)
{
    tm.tm_hour = 12;
    tm.tm_mday += days;
    tm.tm_isdst = -1;
    const std::time_t t = std::mktime(&tm);
    return fmt(local_tm(t), "%Y-%m-%d");
}

// A table's text as UTF-8: kept when it already is, else read as Latin-1.
std::string utf8(const std::string& s)
{
    std::size_t i = 0;
    bool ok = true;
    while (i < s.size() && ok) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const std::size_t n = c < 0x80 ? 1 : (c >= 0xC2 && c < 0xE0) ? 2 : (c >> 4) == 0xE ? 3 : (c >= 0xF0 && c < 0xF5) ? 4 : 0;
        if (n == 0 || i + n > s.size()) { ok = false; break; }
        for (std::size_t k = 1; k < n; ++k) ok = ok && (static_cast<unsigned char>(s[i + k]) & 0xC0) == 0x80;
        if (n == 3) {
            const unsigned char d = static_cast<unsigned char>(s[i + 1]);
            if ((c == 0xE0 && d < 0xA0) || (c == 0xED && d > 0x9F)) ok = false;
        }
        if (n == 4) {
            const unsigned char d = static_cast<unsigned char>(s[i + 1]);
            if ((c == 0xF0 && d < 0x90) || (c == 0xF4 && d > 0x8F)) ok = false;
        }
        i += n;
    }
    if (ok) return s;
    std::string out;
    for (unsigned char c : s) {
        if (c < 0x80) out.push_back(static_cast<char>(c));
        else if (c < 0xA0) out.push_back('?');
        else { out.push_back(static_cast<char>(0xC0 | (c >> 6))); out.push_back(static_cast<char>(0x80 | (c & 0x3F))); }
    }
    return out;
}

std::string sha256_hex(const std::string& s)
{
    std::array<unsigned char, crypto_hash_sha256_BYTES> h{};
    crypto_hash_sha256(h.data(), reinterpret_cast<const unsigned char*>(s.data()), s.size());
    static const char* const hex = "0123456789abcdef";
    std::string out;
    for (unsigned char c : h) { out.push_back(hex[c >> 4]); out.push_back(hex[c & 15]); }
    return out;
}

struct Event {
    std::string id;     // from EVKEY, so the same row is always the same event
    std::string sum;    // of everything sent; a changed row has another sum
    std::string shown;  // the line CHECK prints
    json body;
};

// The table's own name marks its events, so two tables can share a calendar and
// neither removes what the other wrote.
std::string table_mark(const DbArea& a) { return upper(utf8(fs::path(a.filename()).stem().string())); }

bool read_rows(DbArea& a, std::vector<Event>& out, std::string& err)
{
    if (a.filename().empty()) { err = "no table is open here -- USE the table that holds the events"; return false; }
    auto col = [&](const char* n) { return fields::findFieldCI(a, n); };
    const int kKey = col("EVKEY"), kTitle = col("TITLE"), kStart = col("STARTS");
    const int kEnd = col("ENDS"), kPlace = col("PLACE"), kNote = col("NOTE");
    if (kKey < 0 || kTitle < 0 || kStart < 0) {
        err = "the table needs the fields EVKEY, TITLE and STARTS (and may have ENDS, PLACE and NOTE)";
        return false;
    }
    const auto& f = a.fields();
    for (int k : {kStart, kEnd})
        if (k >= 0 && f[k].type != 'D' && f[k].type != 'T' && f[k].type != 'C') {
            err = f[k].name + " must be a D, T or C field"; return false;
        }
    for (int k : {kTitle, kPlace, kNote})
        if (k >= 0 && f[k].type != 'C') { err = f[k].name + " must be a C field"; return false; }

    const std::string table = table_mark(a);
    const auto here = a.recno64();
    std::set<std::string> seen;
    bool ok = true;
    for (std::uint64_t n = 1; ok && n <= a.recCount64(); ++n) {
        if (!a.gotoRec64(n)) { err = "cannot read row " + std::to_string(n); ok = false; break; }
        if (!filter::visible(&a, nullptr)) continue;
        auto get = [&](int k) { return k < 0 ? std::string() : trim(utf8(a.get(k + 1))); };
        auto bad = [&](const std::string& why) { err = "row " + std::to_string(n) + ": " + why; ok = false; };
        const std::string key = get(kKey), title = get(kTitle);
        if (key.empty()) { bad("EVKEY is empty"); break; }
        if (key.size() > 200) { bad("EVKEY is longer than 200"); break; }
        if (!seen.insert(key).second) { bad("EVKEY " + key + " is there twice"); break; }
        if (title.empty()) { bad("TITLE is empty"); break; }
        if (out.size() >= kMaxEvents) { bad("more than " + std::to_string(kMaxEvents) + " events"); break; }
        When from, to;
        if (!parse_when(get(kStart), f[kStart].type, from)) { bad("STARTS is not a date or time"); break; }
        const std::string end_text = get(kEnd);
        const bool has_end = !end_text.empty();
        if (has_end && !parse_when(end_text, f[kEnd].type, to)) { bad("ENDS is not a date or time"); break; }
        if (has_end && to.has_time != from.has_time) { bad("STARTS and ENDS must both have a time, or both not"); break; }
        Event ev;
        ev.body = json{{"summary", title}};
        if (from.has_time) {
            const std::time_t t0 = local_to_time(from.tm), t1 = has_end ? local_to_time(to.tm) : t0 + 3600;
            if (t1 < t0) { bad("ENDS is before STARTS"); break; }
            ev.body["start"] = {{"dateTime", iso_utc(t0)}};
            ev.body["end"] = {{"dateTime", iso_utc(t1)}};
            ev.shown = fmt(local_tm(t0), "%Y-%m-%d %H:%M") + fmt(local_tm(t1), " to %Y-%m-%d %H:%M");
        } else {
            const std::string d0 = day_plus(from.tm, 0), last = has_end ? day_plus(to.tm, 0) : d0;
            if (last < d0) { bad("ENDS is before STARTS"); break; }
            ev.body["start"] = {{"date", d0}};
            ev.body["end"] = {{"date", day_plus(has_end ? to.tm : from.tm, 1)}};   // Google's end day is not included
            ev.shown = d0 + (last == d0 ? " all day" : " to " + last);
        }
        const std::string place = get(kPlace), note = get(kNote);
        if (!place.empty()) ev.body["location"] = place;
        if (!note.empty()) ev.body["description"] = note;
        ev.shown += "  " + title + (place.empty() ? "" : "  (" + place + ")");
        ev.id = "d" + sha256_hex(table + "\n" + key);
        ev.sum = sha256_hex(ev.body.dump());
        ev.body["extendedProperties"] = {{"private", {{"x64table", table}, {"x64sum", ev.sum}}}};
        out.push_back(std::move(ev));
    }
    if (here > 0) a.gotoRec64(here);
    return ok;
}

// --- the calendar -----------------------------------------------------------------

std::string calendar_id(const json& all, const SignIn& s, const std::string& name)
{
    if (!all.is_object() || !all.contains(s.sub) || !all[s.sub].is_object()) return {};
    return jtext(all[s.sub], name.c_str());
}

std::string events_url(const Ends& e, const std::string& cal) { return e.calendar + "/calendars/" + cli::net::form_encode(cal) + "/events"; }

// Every page of an events list. status 404 is the caller's.
bool list_events(const Ends& e, const SignIn& s, const std::string& what, const std::string& cal,
                 const std::string& query, std::vector<json>& out, int& status)
{
    std::string page;
    for (int n = 0; n < kMaxPages; ++n) {
        json j;
        std::string url = events_url(e, cal) + "?maxResults=250&" + query;
        if (!page.empty()) url += "&" + form("pageToken", page);
        if (!api(e, s, what, "GET", url, nullptr, j, status, {404})) return false;
        if (j.contains("items") && j["items"].is_array())
            for (const auto& i : j["items"]) out.push_back(i);
        page = jtext(j, "nextPageToken");
        if (page.empty()) return true;
    }
    say(what + ": the calendar is too long to read");
    return false;
}

// [words] [CALENDAR <name to end of line>]
bool read_name(std::istringstream& S, std::string& name, std::string& err)
{
    std::getline(S, name);
    name = trim(name);
    if (name.empty() || name.size() > 100) { err = "CALENDAR expects a name of 1 to 100 characters"; return false; }
    name = utf8(name);
    return true;
}

void do_put_cal(DbArea& a, std::istringstream& S)
{
    bool check = false, empty_ok = false;
    std::string name = kDefaultCalendar, w, err;
    while (S >> w) {
        const std::string u = upper(w);
        if (u == "CHECK") { check = true; continue; }
        if (u == "EMPTYOK") { empty_ok = true; continue; }
        if (u == "CALENDAR") { if (!read_name(S, name, err)) { say("PUT CAL: " + err); return; } break; }
        say("PUT CAL: unexpected '" + w + "' -- PUT CAL [CHECK] [EMPTYOK] [CALENDAR <name>]");
        return;
    }
    if (!cli::lms::identity_ok(kGoogle, "PUT CAL")) return;
    std::vector<Event> want;
    if (!read_rows(a, want, err)) { say("PUT CAL: " + err + "; nothing sent"); return; }
    if (check) {
        for (const auto& ev : want) std::cout << "  " << ev.shown << "\n";
        say("PUT CAL CHECK: " + std::to_string(want.size()) + " event(s) for the calendar " + name + "; nothing sent");
        return;
    }
    if (want.empty() && !empty_ok) {
        say("PUT CAL: the table has no rows to send, which would remove every event this table put in " + name +
            "; add EMPTYOK if that is what you want. Nothing sent");
        return;
    }
    Ends e;
    SignIn s;
    if (!ready("PUT CAL", e, s, kScopeCal)) return;

    json all = json::object();
    if (!load_json(e, ".calendars", "GOOGLE PUT CAL", all, err)) {
        if (!err.empty()) { say("PUT CAL: " + err + "; nothing sent"); return; }
        all = json::object();
    }
    std::string cal = calendar_id(all, s, name);
    const std::string table = table_mark(a);
    const std::string mine = form("privateExtendedProperty", "x64table=" + table);
    std::vector<json> there;
    int status = 0;
    bool made = false;
    if (!cal.empty() && !list_events(e, s, "PUT CAL", cal, mine, there, status)) {
        if (status != 404) return;
        cal.clear();   // somebody removed the calendar in Google: make it again
        there.clear();
    }
    if (cal.empty()) {
        const json body{{"summary", name}, {"description", "Made by DotTalk++ GOOGLE PUT CAL. Changes to its events come from the table."}};
        json j;
        if (!api(e, s, "PUT CAL", "POST", e.calendar + "/calendars", &body, j, status)) return;
        cal = jtext(j, "id");
        if (cal.empty()) { say("PUT CAL: Google's answer holds no calendar id"); return; }
        all[s.sub][name] = cal;
        made = true;
        if (!save_json(e, ".calendars", all, err)) {
            // Without the id the next run would make a second calendar, so stop here.
            say("PUT CAL: the calendar " + name + " was made but its id could not be kept: " + err + "; no events sent");
            return;
        }
    }

    std::map<std::string, std::string> have;   // id -> sum
    for (const auto& i : there) {
        std::string sum;
        if (i.contains("extendedProperties") && i["extendedProperties"].is_object() && i["extendedProperties"].contains("private"))
            sum = jtext(i["extendedProperties"]["private"], "x64sum");
        have[jtext(i, "id")] = sum;
    }
    int added = 0, changed = 0, same = 0, removed = 0;
    bool ok = true;
    for (const auto& ev : want) {
        const auto it = have.find(ev.id);
        if (it != have.end() && it->second == ev.sum) { ++same; have.erase(it); continue; }
        const bool is_new = it == have.end();
        if (!is_new) have.erase(it);
        json j, body = ev.body;
        bool sent = false;
        if (is_new) {
            body["id"] = ev.id;
            sent = api(e, s, "PUT CAL", "POST", events_url(e, cal), &body, j, status, {409});
            // 409: the event was removed in Google, and Google keeps its id.
            if (!sent && status != 409) { ok = false; break; }
        }
        if (!sent) {
            body["status"] = "confirmed";
            if (!api(e, s, "PUT CAL", "PUT", events_url(e, cal) + "/" + ev.id, &body, j, status)) { ok = false; break; }
        }
        ++(is_new ? added : changed);
    }
    for (auto it = have.begin(); ok && it != have.end(); ++it) {
        json j;
        if (!api(e, s, "PUT CAL", "DELETE", events_url(e, cal) + "/" + cli::net::form_encode(it->first), nullptr, j, status, {404, 410}) &&
            status != 404 && status != 410) { ok = false; break; }
        ++removed;
    }
    cli::lms::record(kGoogle, e.site, "PUT CAL", "endpoint", "/calendar/v3/events", status,
                     static_cast<std::size_t>(added + changed + removed), ok ? "ok" : "error");
    say("PUT CAL: " + name + (made ? " (new calendar)" : "") + ": " + std::to_string(added) + " added, " +
        std::to_string(changed) + " changed, " + std::to_string(removed) + " removed, " + std::to_string(same) + " already right" +
        (ok ? "" : "; stopped before the end -- run it again to finish"));
}

void do_list_cal(std::istringstream& S)
{
    int days = 30;
    std::string name = kDefaultCalendar, w, err;
    while (S >> w) {
        const std::string u = upper(w);
        if (u == "DAYS") {
            std::string n;
            if (!(S >> n) || !cli::lms::all_digits(n) || n.size() > 3 || std::stoi(n) < 1 || std::stoi(n) > 366) {
                say("LIST CAL: DAYS expects 1 to 366"); return;
            }
            days = std::stoi(n);
            continue;
        }
        if (u == "CALENDAR") { if (!read_name(S, name, err)) { say("LIST CAL: " + err); return; } break; }
        say("LIST CAL: unexpected '" + w + "' -- LIST CAL [DAYS <n>] [CALENDAR <name>]");
        return;
    }
    Ends e;
    SignIn s;
    if (!ready("LIST CAL", e, s, kScopeCal)) return;
    json all;
    if (!load_json(e, ".calendars", "GOOGLE PUT CAL", all, err) && !err.empty()) { say("LIST CAL: " + err); return; }
    const std::string cal = calendar_id(all, s, name);
    const std::string none = "LIST CAL: no calendar " + name + " made from this computer -- GOOGLE PUT CAL makes it";
    if (cal.empty()) { say(none); return; }
    std::tm today = local_tm(std::time(nullptr));
    today.tm_hour = today.tm_min = today.tm_sec = 0;
    const std::time_t t0 = local_to_time(today);
    today.tm_mday += days;
    std::vector<json> items;
    int status = 0;
    if (!list_events(e, s, "LIST CAL", cal, "singleEvents=true&orderBy=startTime&" + form("timeMin", iso_utc(t0)) + "&" +
                     form("timeMax", iso_utc(local_to_time(today))), items, status)) {
        if (status == 404) say("LIST CAL: the calendar " + name + " is gone from Google -- GOOGLE PUT CAL makes it again");
        return;
    }
    for (const auto& i : items) {
        std::string when = i.contains("start") ? jtext(i["start"], "date") : "";
        if (!when.empty()) when += " all day";
        else if (i.contains("start")) {
            // Google answers with the calendar's own offset; show local time.
            const std::string st = cli::lms::jiso(i["start"], "dateTime");
            std::tm tm{};
            if (st.size() == 14) {
                tm.tm_year = std::stoi(st.substr(0, 4)) - 1900; tm.tm_mon = std::stoi(st.substr(4, 2)) - 1;
                tm.tm_mday = std::stoi(st.substr(6, 2)); tm.tm_hour = std::stoi(st.substr(8, 2));
                tm.tm_min = std::stoi(st.substr(10, 2));
#ifdef _WIN32
                const std::time_t t = _mkgmtime(&tm);
#else
                const std::time_t t = timegm(&tm);
#endif
                when = fmt(local_tm(t), "%Y-%m-%d %H:%M  ");
            }
        }
        const std::string place = jtext(i, "location");
        std::cout << "  " << when << "  " << jtext(i, "summary") << (place.empty() ? "" : "  (" + place + ")") << "\n";
    }
    cli::lms::record(kGoogle, e.site, "LIST CAL", "endpoint", "/calendar/v3/events", status, items.size(), "ok");
    say("LIST CAL: " + std::to_string(items.size()) + " event(s) in " + name + " for " + std::to_string(days) + " day(s)");
}

} // namespace

void cmd_GOOGLE(DbArea& A, std::istringstream& S)
{
    std::string sub;
    if (!(S >> sub)) { usage(); return; }
    sub = upper(sub);
    if (sub == "USAGE" || sub == "HELP" || sub == "?") { usage(); return; }
    if (sub == "STATUS") { do_status(); return; }
    if (sub == "CLIENT") { do_client(S); return; }
    if (sub == "AUTH" || sub == "LOGIN") { do_auth(S); return; }
    if (sub == "LOGOUT") { do_logout(); return; }
    if (sub == "ME" || sub == "WHOAMI") { do_me(); return; }
    if (sub == "PUT" || sub == "LIST") {
        std::string what;
        S >> what;
        if (upper(what) != "CAL") { say(sub + ": expected " + sub + " CAL"); return; }
        if (sub == "PUT") do_put_cal(A, S); else do_list_cal(S);
        return;
    }
    say("unknown verb '" + sub + "'");
    usage();
}
