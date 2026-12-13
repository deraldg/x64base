// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: MOODLE
// project: project.x64base.runtime
// lane: moodle_command
// owner: member.derald
// status: experimental

// @dottalk.usage v1
// owner: DOT|MOODLE
// command: MOODLE
// category: network
// status: experimental
// noargs: usage
// effect: network-and-table
// mutates: x64-tables-under-DATA/lms
// usage-access: MOODLE USAGE
// summary:
//   Read your own Moodle courses, assignments, grades and calendar through
//   Moodle Web Services and land them as x64 tables. Read-only.
//
// usage:
//   MOODLE USAGE
//   MOODLE STATUS
//   MOODLE SITE <url>
//   MOODLE TOKEN SET
//   MOODLE TOKEN CLEAR
//   MOODLE PROBE
//   MOODLE COURSES
//   MOODLE CONTENTS <courseid>
//   MOODLE ASSIGNMENTS [<courseid>]
//   MOODLE SUBMISSION <assignid>
//   MOODLE GRADES [<courseid>]
//   MOODLE CALENDAR [DAYS <n>]
//   MOODLE PULL
//   MOODLE CALL <wsfunction> [<name>=<value> ...] [TO <file>]
//   MOODLE OUTBOX
//
// examples:
//   MOODLE SITE https://moodle.example.edu
//   MOODLE TOKEN SET
//   MOODLE PROBE
//   MOODLE PULL
//   MOODLE SITE http://localhost:8000
//   MOODLE CALL core_course_get_contents courseid=2 TO tmp\c2.json
//
// notes:
//   MOODLE USAGE, STATUS and OUTBOX make no network request and never print the token.
//   MOODLE SITE remembers one site; the token and tables are kept per site.
//   X64BASE_MOODLE_SITE, when set, overrides the remembered site for that process and writes nothing.
//   MOODLE TOKEN SET reads the token with a no-echo prompt; get it from Moodle under Preferences > Security keys.
//   On Windows the token is stored DPAPI-encrypted (current user) in %LOCALAPPDATA%\x64base\moodle\<site>.token.
//   Elsewhere it is a plain file with mode 0600 under ~/.local/share/x64base/moodle.
//   A plain token file (the local sandbox's ws-token) is accepted only for a loopback site.
//   Only https sites are accepted, except plain http on a loopback host (the local sandbox).
//   Each read verb replaces its MDL* table under DATA/lms/moodle/<site>/ and prints a short list.
//   PULL runs PROBE, COURSES, ASSIGNMENTS, GRADES and CALENDAR.
//   CALL accepts only function names containing _get_ or _search_, and refuses any *_view_* name.
//   If the site has web services or the mobile service turned off, PROBE says so; use the local sandbox instead.
//   Network verbs need DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1, and the host.shell permission.
//   AI members may run USAGE, STATUS and OUTBOX only.
//
// risk:
//   network_access: PROBE COURSES CONTENTS ASSIGNMENTS SUBMISSION GRADES CALENDAR PULL CALL
//   writes_filesystem: SITE, TOKEN SET/CLEAR, the read verbs (DATA/lms), CALL ... TO
//   mutates_table_data: yes (own MDL* tables only)
//   mutates_remote: no
//   personal_data: yes (own grades; DATA/lms is never committed or backed up)
//
// related:
//   WEB
//   SMTP
//

// AIF-197. Design and rulings M-a..M-l: docs/maintenance/MOODLE_COMMAND_SCOPING_V1.md.
// The engine only READS the user's own Moodle data here. Grading, launch and
// LMS identity stay above the engine (LabTalk, AIF-194).
//
// AIF-198 C0: the vendor-neutral parts (site, token store, gates, selfdoc,
// table writer, JSON/time helpers, SITE/TOKEN/STATUS/OUTBOX) live in
// src/cli/lms/lms_core; this file keeps what Moodle speaks on the wire.

#include "cli/lms/lms_core.hpp"
#include "cli/moodle_site.hpp"
#include "cli/net/http_client.hpp"
#include "xbase.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using xbase::DbArea;
using nlohmann::json;
namespace fs = std::filesystem;

namespace {

const cli::lms::Provider kP{"MOODLE", "moodle", "X64BASE_MOODLE_STATE", "X64BASE_MOODLE_SITE",
                            L"x64base moodle token", "Moodle"};

using cli::lms::Row;
using cli::lms::Site;
using cli::lms::jbool;
using cli::lms::jint;
using cli::lms::jtext;
using cli::lms::jtime;
using cli::lms::lower;
using cli::lms::plain;
using cli::lms::show_stamp;
using cli::lms::upper;

// The read functions MOODLE calls by name. labtalk/registries/lms.yaml block
// moodle_functions: lists the same names; labtalk/lms/tests/test_moodle_registry.py
// fails if the two lists differ.
struct MoodleFunction { const char* verb; const char* wsfunction; const char* table; };
constexpr MoodleFunction kFunctions[] = {
    {"PROBE",       "core_webservice_get_site_info",               "MDLSITE"},
    {"COURSES",     "core_enrol_get_users_courses",                "MDLCOURSE"},
    {"CONTENTS",    "core_course_get_contents",                    "MDLSECTION,MDLMODULE"},
    {"ASSIGNMENTS", "mod_assign_get_assignments",                  "MDLASSIGN"},
    {"SUBMISSION",  "mod_assign_get_submission_status",            "MDLSUBMIT"},
    {"GRADES",      "gradereport_user_get_grade_items",            "MDLGRADE"},
    {"CALENDAR",    "core_calendar_get_action_events_by_timesort", "MDLEVENT"},
};

void say(const std::string& line) { cli::lms::say(kP, line); }

void usage()
{
    std::cout
        << "Usage:\n"
        << "  MOODLE USAGE\n"
        << "  MOODLE STATUS\n"
        << "  MOODLE SITE <url>\n"
        << "  MOODLE TOKEN SET\n"
        << "  MOODLE TOKEN CLEAR\n"
        << "  MOODLE PROBE\n"
        << "  MOODLE COURSES\n"
        << "  MOODLE CONTENTS <courseid>\n"
        << "  MOODLE ASSIGNMENTS [<courseid>]\n"
        << "  MOODLE SUBMISSION <assignid>\n"
        << "  MOODLE GRADES [<courseid>]\n"
        << "  MOODLE CALENDAR [DAYS <n>]\n"
        << "  MOODLE PULL\n"
        << "  MOODLE CALL <wsfunction> [<name>=<value> ...] [TO <file>]\n"
        << "  MOODLE OUTBOX\n"
        << "Notes:\n"
        << "  - USAGE, STATUS and OUTBOX make no network request and never print the token.\n"
        << "  - TOKEN SET prompts without echo; get the token from Moodle > Preferences > Security keys.\n"
        << "  - Read verbs replace their MDL* table under DATA/lms/moodle/<site>/.\n"
        << "  - Network verbs need DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1.\n";
}

// ---------------------------------------------------------------------------
// Web service client

struct Session {
    Site site;
    std::string token;
    long long userid = 0;
};

std::string hint_for(const std::string& code)
{
    if (code == "invalidtoken") return "the token is not valid for this site -- run MOODLE TOKEN SET";
    if (code == "accessexception" || code == "webservice_access_exception")
        return "the token's service does not allow this function";
    if (code == "servicenotavailable" || code == "enablewsdescription" || code == "webservicesnotenabled")
        return "web services are off on this site; ask the site admin, or use the local sandbox";
    return {};
}

// POSTs one function. On success `out` holds the parsed JSON.
bool call_ws(const Session& s, const std::string& wsfunction,
             const std::vector<std::pair<std::string, std::string>>& args,
             json& out, std::string& err, int* http_status = nullptr)
{
    std::string body = "wstoken=" + cli::net::form_encode(s.token) +
                       "&wsfunction=" + cli::net::form_encode(wsfunction) +
                       "&moodlewsrestformat=json";
    for (const auto& kv : args) body += "&" + cli::net::form_encode(kv.first) + "=" + cli::net::form_encode(kv.second);

    cli::net::HttpRequest req;
    req.method = "POST";
    req.url = s.site.url + "/webservice/rest/server.php";
    req.body = body;
    req.content_type = "application/x-www-form-urlencoded";
    req.headers.push_back({"Accept", "application/json"});
    cli::net::HttpResponse resp;
    std::string terr;
    const bool sent = cli::net::http_request(req, resp, terr);
    if (http_status) *http_status = sent ? resp.status : 0;
    if (!sent) { err = cli::net::redact(terr); return false; }
    if (!resp.ok()) {
        err = "HTTP " + std::to_string(resp.status);
        if (resp.status == 404) err += " (no web service endpoint at this URL; check MOODLE SITE)";
        return false;
    }
    try {
        out = json::parse(resp.body);
    } catch (const std::exception&) {
        err = "the site did not answer with JSON (is this a Moodle site with REST enabled?)";
        return false;
    }
    if (out.is_object() && out.contains("exception")) {
        const std::string code = out.value("errorcode", std::string());
        std::string msg = plain(out.value("message", std::string()), 300);
        err = cli::net::redact(code + ": " + msg);
        if (const std::string h = hint_for(code); !h.empty()) err += " -- " + h;
        return false;
    }
    return true;
}

void record(const Session& s, const std::string& verb, const std::string& wsfunction,
            int status, std::size_t rows, const std::string& result)
{
    cli::lms::record(kP, s.site, verb, "wsfunction", wsfunction, status, rows, result);
}

bool open_session(const std::string& what, Session& s)
{
    return cli::lms::open_credentials(kP, what, s.site, s.token);
}

fs::path table_dir(const Session& s) { return cli::lms::table_dir(kP, s.site.slug); }

bool write_table(const Session& s, const std::string& table, const std::vector<Row>& rows,
                 const std::string& pulled_at, std::string& err)
{
    return cli::lms::write_table(kP, s.site, table, rows, pulled_at, err);
}

// ---------------------------------------------------------------------------
// Verbs

bool fetch_site_info(Session& s, json& info, bool print, const std::string& pulled_at)
{
    int status = 0;
    std::string err;
    if (!call_ws(s, "core_webservice_get_site_info", {}, info, err, &status)) {
        say("PROBE: " + err);
        record(s, "PROBE", "core_webservice_get_site_info", status, 0, "error");
        return false;
    }
    s.userid = jint(info, "userid");
    Row r{{"SITENAME", jtext(info, "sitename")}, {"RELEASE", jtext(info, "release")},
          {"VERSION", jtext(info, "version")}, {"USERID", std::to_string(s.userid)},
          {"USERNAME", jtext(info, "username")}, {"FULLNAME", jtext(info, "fullname")},
          {"FUNCS", std::to_string(info.contains("functions") ? info["functions"].size() : 0)},
          {"SITEURL", s.site.url}};
    if (!write_table(s, "MDLSITE", {r}, pulled_at, err)) { say("PROBE: " + err); return false; }
    record(s, "PROBE", "core_webservice_get_site_info", status, 1, "ok");
    if (print) {
        say("PROBE: " + r["SITENAME"] + " (Moodle " + r["RELEASE"] + ") as " + r["USERNAME"] +
            ", user id " + r["USERID"] + ", " + r["FUNCS"] + " function(s) allowed");
        say("PROBE: wrote MDLSITE in " + table_dir(s).string());
    }
    return true;
}

bool ensure_user(Session& s, const std::string& pulled_at)
{
    if (s.userid > 0) return true;
    json info;
    return fetch_site_info(s, info, false, pulled_at);
}

bool do_courses(Session& s, const std::string& pulled_at, std::vector<long long>* ids = nullptr)
{
    if (!ensure_user(s, pulled_at)) return false;
    json out; std::string err; int status = 0;
    if (!call_ws(s, "core_enrol_get_users_courses", {{"userid", std::to_string(s.userid)}}, out, err, &status)) {
        say("COURSES: " + err); record(s, "COURSES", "core_enrol_get_users_courses", status, 0, "error"); return false;
    }
    std::vector<Row> rows;
    for (const auto& c : out.is_array() ? out : json::array()) {
        rows.push_back({{"COURSEID", jtext(c, "id")}, {"SHORTNAME", jtext(c, "shortname")},
                        {"FULLNAME", jtext(c, "fullname")}, {"CATEGORY", jtext(c, "category")},
                        {"STARTDATE", jtime(c, "startdate")}, {"ENDDATE", jtime(c, "enddate")},
                        {"VISIBLE", jbool(c, "visible")}, {"PROGRESS", jtext(c, "progress")}});
        if (ids) ids->push_back(jint(c, "id"));
    }
    if (!write_table(s, "MDLCOURSE", rows, pulled_at, err)) { say("COURSES: " + err); return false; }
    record(s, "COURSES", "core_enrol_get_users_courses", status, rows.size(), "ok");
    say("COURSES: " + std::to_string(rows.size()) + " course(s) -> MDLCOURSE");
    for (const auto& r : rows) std::cout << "  " << r.at("COURSEID") << "  " << r.at("SHORTNAME") << "  " << r.at("FULLNAME") << "\n";
    return true;
}

bool do_contents(Session& s, const std::string& courseid, const std::string& pulled_at)
{
    json out; std::string err; int status = 0;
    if (!call_ws(s, "core_course_get_contents", {{"courseid", courseid}}, out, err, &status)) {
        say("CONTENTS: " + err); record(s, "CONTENTS", "core_course_get_contents", status, 0, "error"); return false;
    }
    std::vector<Row> secs, mods;
    for (const auto& sec : out.is_array() ? out : json::array()) {
        secs.push_back({{"COURSEID", courseid}, {"SECTIONID", jtext(sec, "id")}, {"SECTION", jtext(sec, "section")},
                        {"NAME", plain(jtext(sec, "name"), 254)}, {"VISIBLE", jbool(sec, "visible")}});
        if (!sec.contains("modules")) continue;
        for (const auto& m : sec["modules"]) {
            mods.push_back({{"COURSEID", courseid}, {"SECTIONID", jtext(sec, "id")}, {"CMID", jtext(m, "id")},
                            {"INSTANCE", jtext(m, "instance")}, {"MODNAME", jtext(m, "modname")},
                            {"NAME", plain(jtext(m, "name"), 254)}, {"VISIBLE", jbool(m, "visible")},
                            {"URL", jtext(m, "url")}});
        }
    }
    if (!write_table(s, "MDLSECTION", secs, pulled_at, err) || !write_table(s, "MDLMODULE", mods, pulled_at, err)) {
        say("CONTENTS: " + err); return false;
    }
    record(s, "CONTENTS", "core_course_get_contents", status, secs.size() + mods.size(), "ok");
    say("CONTENTS: course " + courseid + ": " + std::to_string(secs.size()) + " section(s) -> MDLSECTION, " +
        std::to_string(mods.size()) + " module(s) -> MDLMODULE");
    for (const auto& r : mods) std::cout << "  " << r.at("CMID") << "  " << r.at("MODNAME") << "  " << r.at("NAME") << "\n";
    return true;
}

bool do_assignments(Session& s, const std::string& courseid, const std::string& pulled_at)
{
    json out; std::string err; int status = 0;
    std::vector<std::pair<std::string, std::string>> args;
    if (!courseid.empty()) args.push_back({"courseids[0]", courseid});
    if (!call_ws(s, "mod_assign_get_assignments", args, out, err, &status)) {
        say("ASSIGNMENTS: " + err); record(s, "ASSIGNMENTS", "mod_assign_get_assignments", status, 0, "error"); return false;
    }
    std::vector<Row> rows;
    if (out.contains("courses")) {
        for (const auto& c : out["courses"]) {
            if (!c.contains("assignments")) continue;
            for (const auto& a : c["assignments"]) {
                rows.push_back({{"COURSEID", jtext(c, "id")}, {"ASSIGNID", jtext(a, "id")}, {"CMID", jtext(a, "cmid")},
                                {"NAME", plain(jtext(a, "name"), 254)}, {"DUEDATE", jtime(a, "duedate")},
                                {"CUTOFF", jtime(a, "cutoffdate")}, {"ALLOWFROM", jtime(a, "allowsubmissionsfromdate")},
                                {"GRADEMAX", jtext(a, "grade")}});
            }
        }
    }
    if (!write_table(s, "MDLASSIGN", rows, pulled_at, err)) { say("ASSIGNMENTS: " + err); return false; }
    record(s, "ASSIGNMENTS", "mod_assign_get_assignments", status, rows.size(), "ok");
    say("ASSIGNMENTS: " + std::to_string(rows.size()) + " assignment(s) -> MDLASSIGN");
    for (const auto& r : rows) std::cout << "  " << r.at("ASSIGNID") << "  due " << show_stamp(r.at("DUEDATE")) << "  " << r.at("NAME") << "\n";
    return true;
}

bool do_submission(Session& s, const std::string& assignid, const std::string& pulled_at)
{
    json out; std::string err; int status = 0;
    if (!call_ws(s, "mod_assign_get_submission_status", {{"assignid", assignid}}, out, err, &status)) {
        say("SUBMISSION: " + err); record(s, "SUBMISSION", "mod_assign_get_submission_status", status, 0, "error"); return false;
    }
    json sub = json::object(), last = json::object(), fb = json::object();
    if (out.contains("lastattempt")) {
        last = out["lastattempt"];
        if (last.contains("submission")) sub = last["submission"];
    }
    if (out.contains("feedback")) fb = out["feedback"];
    Row r{{"ASSIGNID", assignid}, {"STATUS", jtext(sub, "status")}, {"GRADING", jtext(last, "gradingstatus")},
          {"TIMEMOD", jtime(sub, "timemodified")}, {"GRADE", plain(jtext(fb, "gradefordisplay"), 60)}};
    if (!write_table(s, "MDLSUBMIT", {r}, pulled_at, err)) { say("SUBMISSION: " + err); return false; }
    record(s, "SUBMISSION", "mod_assign_get_submission_status", status, 1, "ok");
    say("SUBMISSION: assignment " + assignid + ": " + (r["STATUS"].empty() ? "no submission" : r["STATUS"]) +
        ", grading " + (r["GRADING"].empty() ? "-" : r["GRADING"]) + (r["GRADE"].empty() ? "" : ", grade " + r["GRADE"]) +
        " -> MDLSUBMIT");
    return true;
}

bool do_grades(Session& s, const std::string& courseid, const std::string& pulled_at)
{
    if (!ensure_user(s, pulled_at)) return false;
    std::vector<std::string> courses;
    if (!courseid.empty()) {
        courses.push_back(courseid);
    } else {
        json out; std::string err; int status = 0;
        if (!call_ws(s, "core_enrol_get_users_courses", {{"userid", std::to_string(s.userid)}}, out, err, &status)) {
            say("GRADES: " + err); return false;
        }
        for (const auto& c : out.is_array() ? out : json::array()) courses.push_back(jtext(c, "id"));
    }
    std::vector<Row> rows;
    int last_status = 0;
    for (const auto& cid : courses) {
        json out; std::string err;
        if (!call_ws(s, "gradereport_user_get_grade_items", {{"courseid", cid}, {"userid", std::to_string(s.userid)}},
                     out, err, &last_status)) {
            say("GRADES: course " + cid + ": " + err);
            record(s, "GRADES", "gradereport_user_get_grade_items", last_status, 0, "error");
            continue;
        }
        if (!out.contains("usergrades")) continue;
        for (const auto& ug : out["usergrades"]) {
            if (!ug.contains("gradeitems")) continue;
            for (const auto& g : ug["gradeitems"]) {
                rows.push_back({{"COURSEID", cid}, {"ITEMID", jtext(g, "id")}, {"ITEMNAME", plain(jtext(g, "itemname"), 254)},
                                {"ITEMTYPE", jtext(g, "itemtype")}, {"ITEMMOD", jtext(g, "itemmodule")},
                                {"INSTANCE", jtext(g, "iteminstance")}, {"GRADE", jtext(g, "graderaw")},
                                {"GRADEMAX", jtext(g, "grademax")}, {"GRADETEXT", plain(jtext(g, "gradeformatted"), 60)},
                                {"PCT", plain(jtext(g, "percentageformatted"), 30)},
                                {"FEEDBACK", plain(jtext(g, "feedback"), 254)}});
            }
        }
    }
    std::string err;
    if (!write_table(s, "MDLGRADE", rows, pulled_at, err)) { say("GRADES: " + err); return false; }
    record(s, "GRADES", "gradereport_user_get_grade_items", last_status, rows.size(), "ok");
    say("GRADES: " + std::to_string(rows.size()) + " grade item(s) from " + std::to_string(courses.size()) +
        " course(s) -> MDLGRADE");
    for (const auto& r : rows) {
        if (r.at("ITEMTYPE") == "course") continue;
        std::cout << "  " << r.at("COURSEID") << "  " << (r.at("ITEMNAME").empty() ? "(" + r.at("ITEMTYPE") + ")" : r.at("ITEMNAME"))
                  << "  " << (r.at("GRADETEXT").empty() ? "-" : r.at("GRADETEXT")) << "\n";
    }
    return true;
}

bool do_calendar(Session& s, int days, const std::string& pulled_at)
{
    const long long now = static_cast<long long>(std::time(nullptr));
    json out; std::string err; int status = 0;
    if (!call_ws(s, "core_calendar_get_action_events_by_timesort",
                 {{"timesortfrom", std::to_string(now)}, {"timesortto", std::to_string(now + 86400LL * days)}},
                 out, err, &status)) {
        say("CALENDAR: " + err);
        record(s, "CALENDAR", "core_calendar_get_action_events_by_timesort", status, 0, "error");
        return false;
    }
    std::vector<Row> rows;
    if (out.contains("events")) {
        for (const auto& e : out["events"]) {
            std::string cid = jtext(e, "courseid");
            if (cid.empty() && e.contains("course")) cid = jtext(e["course"], "id");
            rows.push_back({{"EVENTID", jtext(e, "id")}, {"NAME", plain(jtext(e, "name"), 254)}, {"COURSEID", cid},
                            {"MODNAME", jtext(e, "modulename")}, {"INSTANCE", jtext(e, "instance")},
                            {"TIMESTART", jtime(e, "timestart")}, {"TIMESORT", jtime(e, "timesort")},
                            {"EVTYPE", jtext(e, "eventtype")}, {"URL", jtext(e, "url")}});
        }
    }
    if (!write_table(s, "MDLEVENT", rows, pulled_at, err)) { say("CALENDAR: " + err); return false; }
    record(s, "CALENDAR", "core_calendar_get_action_events_by_timesort", status, rows.size(), "ok");
    say("CALENDAR: " + std::to_string(rows.size()) + " event(s) in the next " + std::to_string(days) +
        " day(s) -> MDLEVENT");
    for (const auto& r : rows) std::cout << "  " << show_stamp(r.at("TIMESORT")) << "  " << r.at("NAME") << "\n";
    return true;
}

bool read_only_name(const std::string& f)
{
    if (f.empty()) return false;
    for (char c : f) if (!(std::islower(static_cast<unsigned char>(c)) || std::isdigit(static_cast<unsigned char>(c)) || c == '_')) return false;
    if (f.find("_view_") != std::string::npos || (f.size() > 5 && f.compare(f.size() - 5, 5, "_view") == 0)) return false;
    return f.find("_get_") != std::string::npos || f.find("_search_") != std::string::npos;
}

void do_call(Session& s, std::istringstream& S)
{
    std::string fn;
    if (!(S >> fn)) { say("CALL: expected <wsfunction>"); return; }
    fn = lower(fn);
    if (!read_only_name(fn)) {
        say("CALL: refused '" + fn + "' -- only read functions (names with _get_ or _search_, not _view_) in this phase");
        return;
    }
    std::vector<std::pair<std::string, std::string>> args;
    std::string tok, to_file;
    while (S >> tok) {
        if (upper(tok) == "TO") {
            if (!(S >> to_file)) { say("CALL: expected a file after TO"); return; }
            break;
        }
        const auto eq = tok.find('=');
        if (eq == std::string::npos || eq == 0) { say("CALL: expected <name>=<value>, got '" + tok + "'"); return; }
        const std::string key = tok.substr(0, eq);
        if (lower(key) == "wstoken" || lower(key) == "wsfunction") { say("CALL: '" + key + "' is set by MOODLE"); return; }
        args.push_back({key, tok.substr(eq + 1)});
    }
    if (!open_session("CALL", s)) return;
    json out; std::string err; int status = 0;
    if (!call_ws(s, fn, args, out, err, &status)) {
        say("CALL: " + err); record(s, "CALL", fn, status, 0, "error"); return;
    }
    const std::string text = out.dump(2);
    if (to_file.empty()) {
        std::cout << text << "\n";
    } else {
        std::error_code ec;
        const fs::path p(to_file);
        if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        f << text << "\n";
        if (!f) { say("CALL: cannot write " + to_file); return; }
        say("CALL: wrote " + std::to_string(text.size() + 1) + " byte(s) to " + to_file);
    }
    record(s, "CALL", fn, status, out.is_array() ? out.size() : 1, "ok");
}

bool token_shape_ok(const std::string& token)
{
    return !token.empty() && token.size() <= 256 &&
        std::all_of(token.begin(), token.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; });
}

} // namespace

namespace cli::moodle {

bool table_dir_for_site(const std::string& url, std::filesystem::path& dir, std::string& err)
{
    cli::lms::Site site;
    if (!cli::lms::make_site(url, site, err)) return false;
    dir = cli::lms::table_dir(kP, site.slug);
    return true;
}

} // namespace cli::moodle

void cmd_MOODLE(DbArea&, std::istringstream& S)
{
    std::string sub;
    if (!(S >> sub)) { usage(); return; }
    sub = upper(sub);

    if (sub == "USAGE" || sub == "HELP" || sub == "?") { usage(); return; }
    if (sub == "STATUS") {
        cli::lms::do_status(kP, {"MDLSITE", "MDLCOURSE", "MDLSECTION", "MDLMODULE", "MDLASSIGN", "MDLSUBMIT", "MDLGRADE", "MDLEVENT"});
        return;
    }
    if (sub == "OUTBOX") { cli::lms::do_outbox(kP); return; }
    if (sub == "SITE")   { cli::lms::do_site(kP, S); return; }
    if (sub == "TOKEN")  { cli::lms::do_token(kP, S, token_shape_ok, "letters and digits only"); return; }

    Session s;
    const std::string pulled_at = cli::lms::now_stamp();

    if (sub == "CALL") { do_call(s, S); return; }

    if (sub == "PROBE" || sub == "WHOAMI") {
        if (!open_session("PROBE", s)) return;
        json info;
        fetch_site_info(s, info, true, pulled_at);
        return;
    }
    if (sub == "COURSES") {
        if (!open_session(sub, s)) return;
        do_courses(s, pulled_at);
        return;
    }
    if (sub == "CONTENTS" || sub == "SUBMISSION") {
        std::string id;
        if (!(S >> id) || !cli::lms::all_digits(id)) {
            say(sub + ": expected a numeric " + (sub == "CONTENTS" ? "<courseid>" : "<assignid>"));
            return;
        }
        if (!open_session(sub, s)) return;
        if (sub == "CONTENTS") do_contents(s, id, pulled_at); else do_submission(s, id, pulled_at);
        return;
    }
    if (sub == "ASSIGNMENTS" || sub == "GRADES") {
        std::string id;
        S >> id;
        if (!id.empty() && !cli::lms::all_digits(id)) { say(sub + ": expected a numeric <courseid>"); return; }
        if (!open_session(sub, s)) return;
        if (sub == "ASSIGNMENTS") do_assignments(s, id, pulled_at); else do_grades(s, id, pulled_at);
        return;
    }
    if (sub == "CALENDAR") {
        const int days = cli::lms::parse_days(S);
        if (days < 0) { say("CALENDAR: expected CALENDAR [DAYS <1-366>]"); return; }
        if (!open_session(sub, s)) return;
        do_calendar(s, days, pulled_at);
        return;
    }
    if (sub == "PULL") {
        if (!open_session(sub, s)) return;
        json info;
        int ok = 0, total = 5;
        if (fetch_site_info(s, info, true, pulled_at)) ++ok; else { say("PULL: stopped (PROBE failed)"); return; }
        if (do_courses(s, pulled_at)) ++ok;
        if (do_assignments(s, "", pulled_at)) ++ok;
        if (do_grades(s, "", pulled_at)) ++ok;
        if (do_calendar(s, 30, pulled_at)) ++ok;
        say("PULL: " + std::to_string(ok) + " of " + std::to_string(total) + " step(s) done; tables in " +
            table_dir(s).string());
        return;
    }

    usage();
}
