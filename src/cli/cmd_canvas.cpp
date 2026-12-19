// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: CANVAS
// project: project.x64base.runtime
// lane: canvas_command
// owner: member.derald
// status: experimental

// @dottalk.usage v1
// owner: DOT|CANVAS
// command: CANVAS
// category: network
// status: experimental
// noargs: usage
// effect: network-and-table
// mutates: x64-tables-under-DATA/lms
// usage-access: CANVAS USAGE
// summary:
//   Read your own Canvas LMS courses, modules, assignments, grades and
//   calendar through the Canvas REST API and land them as x64 tables.
//   Read-only: every call is a GET.
//
// usage:
//   CANVAS USAGE
//   CANVAS STATUS
//   CANVAS SITE <url>
//   CANVAS TOKEN SET
//   CANVAS TOKEN CLEAR
//   CANVAS CLIENT SET <client_id> [PORT <n>]
//   CANVAS CLIENT SHOW
//   CANVAS CLIENT CLEAR
//   CANVAS LOGIN [PORT <n>] [WAIT <seconds>] [NOBROWSER] [SCOPES <scope> ...]
//   CANVAS LOGOUT
//   CANVAS ENDPOINTS
//   CANVAS OUTBOX
//   CANVAS PROBE
//   CANVAS COURSES
//   CANVAS CONTENTS <courseid>
//   CANVAS ASSIGNMENTS [<courseid>]
//   CANVAS SUBMISSION <courseid> <assignid>
//   CANVAS GRADES [<courseid>]
//   CANVAS CALENDAR [DAYS <n>]
//   CANVAS PULL
//   CANVAS CALL <path> [<name>=<value> ...] [TO <file>]
//
// examples:
//   CANVAS SITE https://canvas.example.edu
//   CANVAS TOKEN SET
//   CANVAS STATUS
//   CANVAS ENDPOINTS
//   CANVAS SITE http://localhost:8790
//   CANVAS CLIENT SET 10000000000001
//   CANVAS LOGIN
//
// notes:
//   CANVAS USAGE, STATUS, ENDPOINTS and OUTBOX make no network request and never print the token.
//   CANVAS SITE remembers one site; the token and tables are kept per site.
//   X64BASE_CANVAS_SITE, when set, overrides the remembered site for that process and writes nothing.
//   CANVAS TOKEN SET reads the token with a no-echo prompt, then asks for its expiry date (Enter skips).
//   Make the token in Canvas: Account > Settings > New access token (a purpose and an expiry are required).
//   Many schools limit or block personal tokens, and Canvas tokens now expire (90 days at most).
//   STATUS warns 7 days before the recorded expiry; after it, the read verbs refuse until TOKEN SET runs again.
//   On Windows the token is stored DPAPI-encrypted (current user) in %LOCALAPPDATA%\x64base\canvas\<site>.token.
//   Elsewhere it is a plain file with mode 0600 under ~/.local/share/x64base/canvas.
//   A plain token file is accepted only for a loopback site (the local sandbox or fixture server).
//   OAuth2 sign-in (the gold path for anyone but yourself): a school admin issues a developer key;
//   CANVAS CLIENT SET <client_id> stores its id and asks for its secret at a hidden prompt (Enter = public key, none).
//   The key's redirect URI must be http://127.0.0.1 (any port) or http://127.0.0.1:<port>/callback with CLIENT SET ... PORT <port>.
//   CANVAS LOGIN prints the sign-in address, opens your browser (NOBROWSER skips that), and waits on 127.0.0.1 (WAIT, default 300 s).
//   LOGIN uses PKCE (S256) and checks the state value; the code is swapped for tokens at login/oauth2/token.
//   The refresh and access tokens are stored like the personal token in <site>.oauth; the client secret in <site>.secret.
//   When a site has a sign-in, the read verbs use it and refresh the access token (1 hour) themselves.
//   A key with no secret (Canvas "public") ends the sign-in after about 2 hours without use; LOGIN again.
//   CANVAS LOGOUT revokes the token at Canvas (when the network is on) and removes the sign-in here.
//   Only https sites are accepted, except plain http on a loopback host.
//   The token is sent only as an Authorization header, never in a URL.
//   Every call shows in your Canvas page views; the read verbs change nothing.
//   Lists follow the Link header page by page (100 rows a page, 100 pages at most per call).
//   A next-page link or a redirect to any other host is refused, so the token only reaches the SITE.
//   When Canvas throttles (429, or 403 "Rate Limit Exceeded") CANVAS waits and retries up to 4 times.
//   Each read verb replaces its CNV* table whole (a snapshot); PULL refreshes all of them.
//   canvas-lms is open source (AGPL-3.0); hosted Canvas is Instructure's service. x64base is not affiliated with Instructure.
//   Network verbs need DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1, and the host.shell permission.
//   AI members may run USAGE, STATUS, ENDPOINTS, OUTBOX and CLIENT SHOW only.
//
// risk:
//   network_access: PROBE COURSES CONTENTS ASSIGNMENTS SUBMISSION GRADES CALENDAR PULL CALL LOGIN LOGOUT
//   listens: LOGIN only, on 127.0.0.1, until the browser answers or WAIT passes
//   launches_browser: LOGIN (not with NOBROWSER)
//   writes_filesystem: SITE, TOKEN SET/CLEAR, CLIENT SET/CLEAR, LOGIN, LOGOUT
//   mutates_table_data: own CNV* tables under DATA/lms/canvas/<site>/ only
//   mutates_remote: no
//   personal_data: yes (own grades; DATA/lms is never committed or backed up)
//
// related:
//   MOODLE
//   WEB
//   M365
//

// AIF-198. Design and rulings CV-a..CV-o: docs/maintenance/CANVAS_COMMAND_SCOPING_V1.md.
// The engine only READS the user's own Canvas data here. Grading, launch and
// LMS identity stay above the engine (LabTalk, AIF-194). The vendor-neutral
// parts live in src/cli/lms/lms_core; this file keeps what Canvas speaks.

#include "cli/canvas_oauth.hpp"
#include "cli/canvas_site.hpp"
#include "cli/lms/lms_core.hpp"
#include "cli/net/http_client.hpp"
#include "xbase.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

using xbase::DbArea;

namespace {

cli::lms::Provider make_provider()
{
    cli::lms::Provider p{"CANVAS", "canvas", "X64BASE_CANVAS_STATE", "X64BASE_CANVAS_SITE",
                         L"x64base canvas token", "Canvas"};
    p.asks_expiry = true;
    p.free_verbs = "USAGE, STATUS, ENDPOINTS and OUTBOX";
    return p;
}

const cli::lms::Provider kP = make_provider();

// The REST endpoints CANVAS calls (all GET). labtalk/registries/lms.yaml block
// canvas_endpoints: lists the same rows; labtalk/lms/tests/test_canvas_registry.py
// fails if the two lists differ. ":id" marks a path id.
struct CanvasEndpoint { const char* verb; const char* path; const char* table; };
constexpr CanvasEndpoint kEndpoints[] = {
    {"PROBE",       "/api/v1/users/self",                                  "CNVSITE"},
    {"PROBE",       "/api/v1/users/self/profile",                          "CNVSITE"},
    {"COURSES",     "/api/v1/courses",                                     "CNVCOURSE"},
    {"CONTENTS",    "/api/v1/courses/:id/modules",                         "CNVMODULE,CNVITEM"},
    {"CONTENTS",    "/api/v1/courses/:id/modules/:id/items",               "CNVITEM"},
    {"ASSIGNMENTS", "/api/v1/courses/:id/assignments",                     "CNVASSIGN"},
    {"SUBMISSION",  "/api/v1/courses/:id/assignments/:id/submissions/self", "CNVSUBMIT"},
    {"GRADES",      "/api/v1/users/self/enrollments",                      "CNVGRADE"},
    {"GRADES",      "/api/v1/courses/:id/students/submissions",            "CNVGRADE"},
    {"CALENDAR",    "/api/v1/calendar_events",                             "CNVEVENT"},
};

const std::vector<const char*> kTables = {"CNVSITE", "CNVCOURSE", "CNVMODULE", "CNVITEM",
                                          "CNVASSIGN", "CNVSUBMIT", "CNVGRADE", "CNVEVENT"};

void say(const std::string& line) { cli::lms::say(kP, line); }

void usage()
{
    std::cout
        << "Usage:\n"
        << "  CANVAS USAGE\n"
        << "  CANVAS STATUS\n"
        << "  CANVAS SITE <url>\n"
        << "  CANVAS TOKEN SET\n"
        << "  CANVAS TOKEN CLEAR\n"
        << "  CANVAS CLIENT SET <client_id> [PORT <n>]\n"
        << "  CANVAS CLIENT SHOW\n"
        << "  CANVAS CLIENT CLEAR\n"
        << "  CANVAS LOGIN [PORT <n>] [WAIT <seconds>] [NOBROWSER] [SCOPES <scope> ...]\n"
        << "  CANVAS LOGOUT\n"
        << "  CANVAS ENDPOINTS\n"
        << "  CANVAS OUTBOX\n"
        << "  CANVAS PROBE\n"
        << "  CANVAS COURSES\n"
        << "  CANVAS CONTENTS <courseid>\n"
        << "  CANVAS ASSIGNMENTS [<courseid>]\n"
        << "  CANVAS SUBMISSION <courseid> <assignid>\n"
        << "  CANVAS GRADES [<courseid>]\n"
        << "  CANVAS CALENDAR [DAYS <n>]\n"
        << "  CANVAS PULL\n"
        << "  CANVAS CALL <path> [<name>=<value> ...] [TO <file>]\n"
        << "Notes:\n"
        << "  - USAGE, STATUS, ENDPOINTS and OUTBOX make no network request and never print the token.\n"
        << "  - TOKEN SET prompts without echo, then asks for the expiry date; make the token in\n"
        << "    Canvas under Account > Settings > New access token.\n"
        << "  - OAuth2 (a developer key from the school): CLIENT SET, then LOGIN signs in through\n"
        << "    your browser; the read verbs refresh the access token themselves; LOGOUT revokes it.\n"
        << "  - Read verbs replace their CNV* table under DATA/lms/canvas/<site>/ (a snapshot).\n"
        << "  - Network verbs need DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1.\n"
        << "  - canvas-lms is open source (AGPL-3.0); hosted Canvas is Instructure's service.\n";
}

// Canvas tokens are letters and digits, usually with a "<digits>~" prefix
// (the issuing shard). Older sites, and the 2019 sandbox image, issue them
// without the prefix (found by AIF-198 C2b), so the prefix is optional.
bool token_shape_ok(const std::string& t)
{
    if (t.size() < 20 || t.size() > 256) return false;
    const auto tilde = t.find('~');
    std::size_t start = 0;
    if (tilde != std::string::npos) {
        if (tilde == 0 || t.find('~', tilde + 1) != std::string::npos) return false;
        for (std::size_t i = 0; i < tilde; ++i)
            if (!std::isdigit(static_cast<unsigned char>(t[i]))) return false;
        start = tilde + 1;
    }
    if (t.size() - start < 16) return false;
    for (std::size_t i = start; i < t.size(); ++i)
        if (!std::isalnum(static_cast<unsigned char>(t[i]))) return false;
    return true;
}

void do_endpoints()
{
    say("ENDPOINTS: the GET calls the read verbs make (registry: labtalk/registries/lms.yaml canvas_endpoints)");
    for (const auto& e : kEndpoints)
        std::cout << "  " << e.verb << std::string(12 - std::min<std::size_t>(11, std::string(e.verb).size()), ' ')
                  << e.path << "  -> " << e.table << "\n";
}

// ---------------------------------------------------------------------------
// Session and REST calls

using nlohmann::json;
using cli::lms::Row;
using cli::lms::jbool;
using cli::lms::jiso;
using cli::lms::jnum;
using cli::lms::jtext;

// Set by open_session for the 401 hint (one session per command).
bool g_oauth = false;

struct Session {
    cli::lms::Site site;
    std::string token;
    std::string userid;   // from users/self, once read
    bool oauth = false;   // signed in with CANVAS LOGIN (C4), not a personal token
    ~Session() { std::fill(token.begin(), token.end(), '\0'); }
};

std::string hint_for(int status, const std::string& message)
{
    if (status == 401 && g_oauth)
        return "the sign-in is no longer valid for this site (revoked, or the key was turned off): run CANVAS LOGIN";
    if (status == 401)
        return "the token is not valid for this site (expired, revoked or mistyped): make a new token in Canvas "
               "and run CANVAS TOKEN SET";
    if (status == 403)
        return message.find("unauthorized") != std::string::npos || message.empty()
                   ? "this token may not read that (your role, or the school limits personal tokens)"
                   : "Canvas refused it for this token";
    if (status == 404) return "not found: check the id (CANVAS COURSES lists your course ids)";
    return {};
}

std::string q(const std::string& key, const std::string& value)
{
    return cli::net::form_encode(key) + "=" + cli::net::form_encode(value);
}

// GET every page of one endpoint. `templ` is the kEndpoints path recorded in
// the selfdoc event (ids are never recorded).
bool get_all(Session& s, const std::string& verb, const std::string& templ, const std::string& path_and_query,
             std::vector<json>& items, std::string& err, int* status = nullptr)
{
    cli::lms::RestStats st;
    const bool ok = cli::lms::rest_get_all(s.site, s.token, path_and_query, items, st, err, hint_for);
    std::string result = ok ? (st.capped ? "capped" : "ok") : "error";
    if (!st.cost.empty()) result += " cost=" + st.cost;
    if (!st.remaining.empty()) result += " remaining=" + st.remaining;
    if (st.retries) result += " throttle_waits=" + std::to_string(st.retries);
    cli::lms::record(kP, s.site, verb, "endpoint", templ, st.status, items.size(), result);
    if (status) *status = st.status;
    if (ok && st.capped)
        say(verb + ": stopped after " + std::to_string(cli::lms::kMaxPages) + " pages (" +
            std::to_string(items.size()) + " rows kept); name one course to read the rest");
    return ok;
}

// Over several courses, a course that refuses or hides one part (401, 403
// or 404: a disabled Modules tab, a concluded course) is skipped with a note
// instead of stopping the whole verb. For one named course it is an error.
bool skip_course(const std::string& verb, const std::string& cid, int status, const std::string& err, bool many)
{
    if (!many || (status != 401 && status != 403 && status != 404)) return false;
    say(verb + ": course " + cid + " skipped (" + err + ")");
    return true;
}

// The OAuth2 sign-in (CANVAS LOGIN, C4) when the site has one; else the
// personal token (TOKEN SET).
bool open_session(const std::string& what, Session& s)
{
    if (!cli::lms::network_ok(kP, what)) return false;
    std::string err;
    if (!cli::lms::load_site(kP, s.site, err)) { say(what + ": " + err); return false; }
    s.oauth = g_oauth = cli::canvas::oauth::present(kP, s.site);
    if (s.oauth) return cli::canvas::oauth::access_token(kP, what, s.site, s.token);
    return cli::lms::token_credentials(kP, what, s.site, s.token);
}

bool write(Session& s, const std::string& verb, const std::string& table, const std::vector<Row>& rows,
           const std::string& pulled_at)
{
    std::string err;
    if (!cli::lms::write_table(kP, s.site, table, rows, pulled_at, err)) {
        say(verb + ": " + err);
        return false;
    }
    return true;
}

std::string dir_text(const Session& s) { return cli::lms::table_dir(kP, s.site.slug).string(); }

// ---------------------------------------------------------------------------
// Verbs

bool do_probe(Session& s, const std::string& pulled_at, bool print)
{
    std::vector<json> me, prof;
    std::string err;
    if (!get_all(s, "PROBE", "/api/v1/users/self", "/api/v1/users/self", me, err) || me.empty()) {
        say("PROBE: " + (err.empty() ? std::string("no answer") : err));
        return false;
    }
    const json& u = me.front();
    s.userid = jtext(u, "id");
    // The profile adds login id, locale and time zone; some schools hide it.
    std::string perr;
    const bool have_prof = get_all(s, "PROBE", "/api/v1/users/self/profile", "/api/v1/users/self/profile", prof, perr) &&
                           !prof.empty();
    const json& p = have_prof ? prof.front() : u;
    std::string exp = cli::lms::load_expiry(kP, s.site);
    exp.erase(std::remove(exp.begin(), exp.end(), '-'), exp.end());
    Row r{{"SITEURL", s.site.url},
          {"USERID", s.userid},
          {"NAME", jtext(u, "name")},
          {"SORTNAME", jtext(u, "sortable_name")},
          {"SHORTNAME", jtext(u, "short_name")},
          {"LOGINID", jtext(p, "login_id")},
          {"LOCALE", jtext(p, "locale").empty() ? jtext(u, "locale") : jtext(p, "locale")},
          {"TIMEZONE", jtext(p, "time_zone")},
          {"TOKEN_EXP", exp}};
    if (!write(s, "PROBE", "CNVSITE", {r}, pulled_at)) return false;
    if (print) {
        say("PROBE: signed in as " + r["NAME"] + " (user id " + r["USERID"] + ") on " + s.site.url);
        if (!have_prof) say("PROBE: note -- the profile was not readable (" + perr + "); login id left blank");
        say("PROBE: wrote CNVSITE in " + dir_text(s));
    }
    return true;
}

bool ensure_user(Session& s, const std::string& pulled_at)
{
    return !s.userid.empty() || do_probe(s, pulled_at, false);
}

bool read_courses(Session& s, const std::string& verb, std::vector<json>& out)
{
    std::string err;
    const std::string path = "/api/v1/courses?" + q("include[]", "term") + "&" + q("include[]", "total_scores");
    if (!get_all(s, verb, "/api/v1/courses", path, out, err)) {
        say(verb + ": " + err);
        return false;
    }
    return true;
}

std::vector<std::string> course_ids(const std::vector<json>& courses)
{
    std::vector<std::string> ids;
    for (const auto& c : courses)
        if (const std::string id = jtext(c, "id"); !id.empty()) ids.push_back(id);
    return ids;
}

bool do_courses(Session& s, const std::string& pulled_at, std::vector<std::string>* ids_out)
{
    std::vector<json> courses;
    if (!read_courses(s, "COURSES", courses)) return false;
    std::vector<Row> rows;
    for (const auto& c : courses) {
        const json e = c.contains("enrollments") && c["enrollments"].is_array() && !c["enrollments"].empty()
                           ? c["enrollments"][0]
                           : json::object();
        const json t = c.contains("term") && c["term"].is_object() ? c["term"] : json::object();
        rows.push_back({{"COURSEID", jtext(c, "id")},
                        {"CODE", jtext(c, "course_code")},
                        {"NAME", cli::lms::plain(jtext(c, "name"), 254)},
                        {"STATE", jtext(c, "workflow_state")},
                        {"STARTAT", jiso(c, "start_at")},
                        {"ENDAT", jiso(c, "end_at")},
                        {"TERMID", jtext(c, "enrollment_term_id")},
                        {"TERMNAME", jtext(t, "name")},
                        {"ROLE", jtext(e, "type")},
                        {"CURSCORE", jnum(e, "computed_current_score")},
                        {"CURGRADE", jtext(e, "computed_current_grade")}});
    }
    if (!write(s, "COURSES", "CNVCOURSE", rows, pulled_at)) return false;
    say("COURSES: " + std::to_string(rows.size()) + " course(s) -> CNVCOURSE");
    for (const auto& r : rows) std::cout << "  " << r.at("COURSEID") << "  " << r.at("CODE") << "  " << r.at("NAME") << "\n";
    if (ids_out) *ids_out = course_ids(courses);
    return true;
}

// The course ids a verb works over: the one given, or all of the user's.
bool courses_for(Session& s, const std::string& verb, const std::string& one, std::vector<std::string>& ids)
{
    if (!one.empty()) {
        ids = {one};
        return true;
    }
    std::vector<json> courses;
    if (!read_courses(s, verb, courses)) return false;
    ids = course_ids(courses);
    return true;
}

bool do_contents(Session& s, const std::vector<std::string>& ids, const std::string& pulled_at, const std::string& verb)
{
    std::vector<Row> mods, items;
    for (const auto& cid : ids) {
        std::vector<json> ms;
        std::string err;
        int status = 0;
        if (!get_all(s, verb, "/api/v1/courses/:id/modules",
                     "/api/v1/courses/" + cid + "/modules?" + q("include[]", "items"), ms, err, &status)) {
            if (skip_course(verb, cid, status, err, ids.size() > 1)) continue;
            say(verb + ": course " + cid + ": " + err);
            return false;
        }
        for (const auto& m : ms) {
            const std::string mid = jtext(m, "id");
            mods.push_back({{"COURSEID", cid},
                            {"MODULEID", mid},
                            {"POSITION", jtext(m, "position")},
                            {"NAME", cli::lms::plain(jtext(m, "name"), 254)},
                            {"STATE", jtext(m, "state")},
                            {"UNLOCKAT", jiso(m, "unlock_at")},
                            {"ITEMCOUNT", jtext(m, "items_count")},
                            {"PUBLISHED", jbool(m, "published")}});
            std::vector<json> its;
            if (m.contains("items") && m["items"].is_array()) {
                for (const auto& it : m["items"]) its.push_back(it);
            } else if (cli::lms::jint(m, "items_count") > 0) {
                // Canvas leaves items out when a module has many; read them separately.
                if (!get_all(s, verb, "/api/v1/courses/:id/modules/:id/items",
                             "/api/v1/courses/" + cid + "/modules/" + mid + "/items", its, err)) {
                    say(verb + ": module " + mid + ": " + err);
                    return false;
                }
            }
            for (const auto& it : its)
                items.push_back({{"COURSEID", cid},
                                 {"MODULEID", mid},
                                 {"ITEMID", jtext(it, "id")},
                                 {"POSITION", jtext(it, "position")},
                                 {"TITLE", cli::lms::plain(jtext(it, "title"), 254)},
                                 {"TYPE", jtext(it, "type")},
                                 {"CONTENTID", jnum(it, "content_id")},
                                 {"INDENT", jtext(it, "indent")},
                                 {"URL", jtext(it, "html_url")}});
        }
    }
    if (!write(s, verb, "CNVMODULE", mods, pulled_at) || !write(s, verb, "CNVITEM", items, pulled_at)) return false;
    say(verb + ": " + std::to_string(mods.size()) + " module(s) -> CNVMODULE, " + std::to_string(items.size()) +
        " item(s) -> CNVITEM");
    return true;
}

bool do_assignments(Session& s, const std::vector<std::string>& ids, const std::string& pulled_at, const std::string& verb)
{
    std::vector<Row> rows;
    for (const auto& cid : ids) {
        std::vector<json> as;
        std::string err;
        int status = 0;
        if (!get_all(s, verb, "/api/v1/courses/:id/assignments", "/api/v1/courses/" + cid + "/assignments", as, err,
                     &status)) {
            if (skip_course(verb, cid, status, err, ids.size() > 1)) continue;
            say(verb + ": course " + cid + ": " + err + " (CNVASSIGN keeps its last pull)");
            return false;
        }
        for (const auto& a : as) {
            std::string types;
            if (a.contains("submission_types") && a["submission_types"].is_array())
                for (const auto& t : a["submission_types"])
                    if (t.is_string()) types += (types.empty() ? "" : ",") + t.get<std::string>();
            rows.push_back({{"COURSEID", cid},
                            {"ASSIGNID", jtext(a, "id")},
                            {"NAME", cli::lms::plain(jtext(a, "name"), 254)},
                            {"DUEAT", jiso(a, "due_at")},
                            {"LOCKAT", jiso(a, "lock_at")},
                            {"UNLOCKAT", jiso(a, "unlock_at")},
                            {"POINTS", jnum(a, "points_possible")},
                            {"SUBTYPES", types},
                            {"GRADETYPE", jtext(a, "grading_type")},
                            {"PUBLISHED", jbool(a, "published")},
                            {"URL", jtext(a, "html_url")}});
        }
    }
    if (!write(s, verb, "CNVASSIGN", rows, pulled_at)) return false;
    say(verb + ": " + std::to_string(rows.size()) + " assignment(s) in " + std::to_string(ids.size()) +
        " course(s) -> CNVASSIGN");
    return true;
}

bool do_submission(Session& s, const std::string& cid, const std::string& aid, const std::string& pulled_at)
{
    std::vector<json> out;
    std::string err;
    if (!get_all(s, "SUBMISSION", "/api/v1/courses/:id/assignments/:id/submissions/self",
                 "/api/v1/courses/" + cid + "/assignments/" + aid + "/submissions/self", out, err) ||
        out.empty()) {
        say("SUBMISSION: " + (err.empty() ? std::string("no answer") : err));
        return false;
    }
    const json& x = out.front();
    Row r{{"COURSEID", cid},
          {"ASSIGNID", aid},
          {"STATE", jtext(x, "workflow_state")},
          {"SUBMITAT", jiso(x, "submitted_at")},
          {"ATTEMPT", jtext(x, "attempt")},
          {"SCORE", jnum(x, "score")},
          {"GRADE", jtext(x, "grade")},
          {"LATE", jbool(x, "late")},
          {"MISSING", jbool(x, "missing")},
          {"EXCUSED", jbool(x, "excused")},
          {"GRADEDAT", jiso(x, "graded_at")}};
    if (!write(s, "SUBMISSION", "CNVSUBMIT", {r}, pulled_at)) return false;
    say("SUBMISSION: " + r["STATE"] + (r["SCORE"].empty() ? "" : ", score " + r["SCORE"]) + " -> CNVSUBMIT");
    return true;
}

bool do_grades(Session& s, const std::string& one, const std::string& pulled_at, const std::string& verb)
{
    std::vector<json> ens;
    std::string err;
    const std::string epath = "/api/v1/users/self/enrollments?" + q("type[]", "StudentEnrollment");
    if (!get_all(s, verb, "/api/v1/users/self/enrollments", epath, ens, err)) {
        say(verb + ": " + err);
        return false;
    }
    std::vector<Row> rows;
    std::vector<std::string> ids;
    for (const auto& e : ens) {
        const std::string cid = jtext(e, "course_id");
        if (cid.empty() || (!one.empty() && cid != one)) continue;
        if (std::find(ids.begin(), ids.end(), cid) == ids.end()) ids.push_back(cid);
        const json g = e.contains("grades") && e["grades"].is_object() ? e["grades"] : json::object();
        rows.push_back({{"COURSEID", cid},
                        {"KIND", "COURSE"},
                        {"CURSCORE", jnum(g, "current_score")},
                        {"FINALSCORE", jnum(g, "final_score")},
                        {"CURGRADE", jtext(g, "current_grade")},
                        {"FINALGRADE", jtext(g, "final_grade")}});
    }
    if (!one.empty() && ids.empty()) ids.push_back(one);
    std::size_t per_assign = 0;
    for (const auto& cid : ids) {
        std::vector<json> subs;
        const std::string path = "/api/v1/courses/" + cid + "/students/submissions?" + q("student_ids[]", "self") +
                                 "&" + q("include[]", "assignment");
        int status = 0;
        if (!get_all(s, verb, "/api/v1/courses/:id/students/submissions", path, subs, err, &status)) {
            if (skip_course(verb, cid, status, err, ids.size() > 1)) continue;
            say(verb + ": course " + cid + ": " + err);
            return false;
        }
        for (const auto& x : subs) {
            const json a = x.contains("assignment") && x["assignment"].is_object() ? x["assignment"] : json::object();
            rows.push_back({{"COURSEID", cid},
                            {"KIND", "ASSIGN"},
                            {"ASSIGNID", jtext(x, "assignment_id")},
                            {"NAME", cli::lms::plain(jtext(a, "name"), 254)},
                            {"SCORE", jnum(x, "score")},
                            {"POINTS", jnum(a, "points_possible")},
                            {"GRADE", jtext(x, "grade")}});
            ++per_assign;
        }
    }
    if (!write(s, verb, "CNVGRADE", rows, pulled_at)) return false;
    say(verb + ": " + std::to_string(rows.size() - per_assign) + " course total(s) and " + std::to_string(per_assign) +
        " assignment score(s) -> CNVGRADE");
    return true;
}

std::string iso_day(long long offset_days)
{
    const std::time_t t = std::time(nullptr) + static_cast<std::time_t>(offset_days * 86400LL);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[16];
    std::strftime(buf, sizeof buf, "%Y-%m-%d", &tm);
    return buf;
}

bool do_calendar(Session& s, int days, const std::string& pulled_at, const std::string& verb)
{
    if (!ensure_user(s, pulled_at)) return false;
    std::vector<std::string> ids;
    if (!courses_for(s, verb, "", ids)) return false;
    std::vector<std::string> codes{"user_" + s.userid};
    for (const auto& id : ids) codes.push_back("course_" + id);

    const std::string range = q("start_date", iso_day(0)) + "&" + q("end_date", iso_day(days));
    std::vector<Row> rows;
    // Canvas takes at most 10 context codes per request.
    for (std::size_t at = 0; at < codes.size(); at += 10) {
        std::string ctx;
        for (std::size_t i = at; i < std::min(codes.size(), at + 10); ++i) ctx += "&" + q("context_codes[]", codes[i]);
        for (const char* kind : {"event", "assignment"}) {
            std::vector<json> evs;
            std::string err;
            const std::string path = "/api/v1/calendar_events?" + q("type", kind) + "&" + range + ctx;
            if (!get_all(s, verb, "/api/v1/calendar_events", path, evs, err)) {
                say(verb + ": " + err);
                return false;
            }
            for (const auto& e : evs) {
                const std::string context = jtext(e, "context_code");
                rows.push_back({{"EVENTID", jtext(e, "id")},
                                {"TITLE", cli::lms::plain(jtext(e, "title"), 254)},
                                {"CONTEXT", context},
                                {"COURSEID", context.rfind("course_", 0) == 0 ? context.substr(7) : std::string()},
                                {"TYPE", jtext(e, "type")},
                                {"STARTAT", jiso(e, "start_at")},
                                {"ENDAT", jiso(e, "end_at")},
                                {"ALLDAY", jbool(e, "all_day")},
                                {"URL", jtext(e, "html_url")}});
            }
        }
    }
    if (!write(s, verb, "CNVEVENT", rows, pulled_at)) return false;
    say(verb + ": " + std::to_string(rows.size()) + " event(s) in the next " + std::to_string(days) +
        " day(s) -> CNVEVENT");
    return true;
}

void do_call(Session& s, const std::string& path, std::istringstream& S)
{
    std::string query, tok, to_file;
    while (S >> tok) {
        if (cli::lms::upper(tok) == "TO") {
            if (!(S >> to_file)) {
                say("CALL: expected a file after TO");
                return;
            }
            break;
        }
        const auto eq = tok.find('=');
        if (eq == std::string::npos || eq == 0) {
            say("CALL: expected <name>=<value>, got '" + tok + "'");
            return;
        }
        const std::string key = tok.substr(0, eq);
        if (cli::lms::lower(key) == "access_token") {
            say("CALL: refused 'access_token' -- the token is sent only as an Authorization header");
            return;
        }
        query += (query.empty() ? "?" : "&") + q(key, tok.substr(eq + 1));
    }
    if (!open_session("CALL", s)) return;
    std::vector<json> items;
    std::string err;
    if (!get_all(s, "CALL", path, path + query, items, err)) {
        say("CALL: " + err);
        return;
    }
    const json out = items.size() == 1 && items.front().is_object() ? items.front() : json(items);
    const std::string text = out.dump(2);
    if (to_file.empty()) {
        std::cout << text << "\n";
        return;
    }
    std::error_code ec;
    const std::filesystem::path p(to_file);
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << text << "\n";
    if (!f) {
        say("CALL: cannot write " + to_file);
        return;
    }
    say("CALL: wrote " + std::to_string(text.size() + 1) + " byte(s) to " + to_file);
}

bool numeric(const std::string& s) { return cli::lms::all_digits(s) && s.size() <= 20; }

} // namespace

namespace cli::canvas {

bool table_dir_for_site(const std::string& url, std::filesystem::path& dir, std::string& err)
{
    cli::lms::Site site;
    if (!cli::lms::make_site(url, site, err)) return false;
    dir = cli::lms::table_dir(kP, site.slug);
    return true;
}

} // namespace cli::canvas

void cmd_CANVAS(DbArea&, std::istringstream& S)
{
    std::string sub;
    if (!(S >> sub)) { usage(); return; }
    sub = cli::lms::upper(sub);

    if (sub == "USAGE" || sub == "HELP" || sub == "?") { usage(); return; }
    if (sub == "STATUS") {
        cli::lms::do_status(kP, kTables, [](const cli::lms::Site& site) { cli::canvas::oauth::status_lines(kP, site); });
        return;
    }
    if (sub == "CLIENT")    { cli::canvas::oauth::do_client(kP, S); return; }
    if (sub == "LOGIN")     { cli::canvas::oauth::do_login(kP, S); return; }
    if (sub == "LOGOUT")    { cli::canvas::oauth::do_logout(kP); return; }
    if (sub == "OUTBOX")    { cli::lms::do_outbox(kP); return; }
    if (sub == "ENDPOINTS") { do_endpoints(); return; }
    if (sub == "SITE")      { cli::lms::do_site(kP, S); return; }
    if (sub == "TOKEN")     { cli::lms::do_token(kP, S, token_shape_ok, "letters and digits, often after a <digits>~ prefix"); return; }

    Session s;
    const std::string pulled_at = cli::lms::now_stamp();

    if (sub == "PROBE" || sub == "WHOAMI") {
        if (!open_session("PROBE", s)) return;
        do_probe(s, pulled_at, true);
        return;
    }
    if (sub == "COURSES") {
        if (!open_session(sub, s)) return;
        do_courses(s, pulled_at, nullptr);
        return;
    }
    if (sub == "CONTENTS") {
        std::string id;
        if (!(S >> id) || !numeric(id)) { say("CONTENTS: expected a numeric <courseid>"); return; }
        if (!open_session(sub, s)) return;
        do_contents(s, {id}, pulled_at, sub);
        return;
    }
    if (sub == "SUBMISSION") {
        std::string cid, aid;
        if (!(S >> cid >> aid) || !numeric(cid) || !numeric(aid)) {
            say("SUBMISSION: expected a numeric <courseid> and <assignid> (Canvas nests assignments under courses)");
            return;
        }
        if (!open_session(sub, s)) return;
        do_submission(s, cid, aid, pulled_at);
        return;
    }
    if (sub == "ASSIGNMENTS" || sub == "GRADES") {
        std::string id;
        S >> id;
        if (!id.empty() && !numeric(id)) { say(sub + ": expected a numeric <courseid>"); return; }
        if (!open_session(sub, s)) return;
        if (sub == "GRADES") { do_grades(s, id, pulled_at, sub); return; }
        std::vector<std::string> ids;
        if (courses_for(s, sub, id, ids)) do_assignments(s, ids, pulled_at, sub);
        return;
    }
    if (sub == "CALENDAR") {
        const int days = cli::lms::parse_days(S);
        if (days < 0) { say("CALENDAR: expected CALENDAR [DAYS <1-366>]"); return; }
        if (!open_session(sub, s)) return;
        do_calendar(s, days, pulled_at, sub);
        return;
    }
    if (sub == "PULL") {
        if (!open_session(sub, s)) return;
        if (!do_probe(s, pulled_at, true)) { say("PULL: stopped (PROBE failed)"); return; }
        int ok = 1;
        const int total = 6;
        std::vector<std::string> ids;
        if (do_courses(s, pulled_at, &ids)) {
            ++ok;
            if (do_contents(s, ids, pulled_at, "PULL")) ++ok;
            if (do_assignments(s, ids, pulled_at, "PULL")) ++ok;
        }
        if (do_grades(s, "", pulled_at, "PULL")) ++ok;
        if (do_calendar(s, 30, pulled_at, "PULL")) ++ok;
        say("PULL: " + std::to_string(ok) + " of " + std::to_string(total) + " step(s) done; tables in " + dir_text(s));
        return;
    }
    if (sub == "CALL") {
        std::string path;
        if (!(S >> path)) { say("CALL: expected a <path> under /api/v1/"); return; }
        if (path.rfind("/api/v1/", 0) != 0 || path.find("..") != std::string::npos ||
            path.find("://") != std::string::npos || path.find('?') != std::string::npos ||
            path.find('#') != std::string::npos) {
            say("CALL: refused '" + path + "' -- only GET paths under /api/v1/ (no query; pass <name>=<value> instead)");
            return;
        }
        do_call(s, path, S);
        return;
    }

    usage();
}
