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
//   Read-only. Slice C1: the local verbs work; the read verbs arrive in C2.
//
// usage:
//   CANVAS USAGE
//   CANVAS STATUS
//   CANVAS SITE <url>
//   CANVAS TOKEN SET
//   CANVAS TOKEN CLEAR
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
//   Only https sites are accepted, except plain http on a loopback host.
//   The token is sent only as an Authorization header, never in a URL.
//   Every call shows in your Canvas page views; the read verbs change nothing.
//   In this build the read verbs pass the gates and then say they are not built yet (slice C2).
//   canvas-lms is open source (AGPL-3.0); hosted Canvas is Instructure's service. x64base is not affiliated with Instructure.
//   Network verbs need DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1, and the host.shell permission.
//   AI members may run USAGE, STATUS, ENDPOINTS and OUTBOX only.
//
// risk:
//   network_access: PROBE COURSES CONTENTS ASSIGNMENTS SUBMISSION GRADES CALENDAR PULL CALL (slice C2)
//   writes_filesystem: SITE, TOKEN SET/CLEAR
//   mutates_table_data: no in slice C1 (own CNV* tables from C2)
//   mutates_remote: no
//   personal_data: yes from C2 (own grades; DATA/lms is never committed or backed up)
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

#include "cli/lms/lms_core.hpp"
#include "cli/net/http_client.hpp"
#include "xbase.hpp"

#include <algorithm>
#include <cctype>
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
        << "  - Read verbs replace their CNV* table under DATA/lms/canvas/<site>/ (slice C2; not built yet).\n"
        << "  - Network verbs need DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1.\n"
        << "  - canvas-lms is open source (AGPL-3.0); hosted Canvas is Instructure's service.\n";
}

// Canvas personal tokens look like "<digits>~<letters and digits>".
bool token_shape_ok(const std::string& t)
{
    if (t.empty() || t.size() > 256) return false;
    const auto tilde = t.find('~');
    if (tilde == std::string::npos || tilde == 0 || tilde + 1 >= t.size()) return false;
    for (std::size_t i = 0; i < t.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(t[i]);
        if (i < tilde ? !std::isdigit(c) : (i > tilde && !std::isalnum(c))) return false;
    }
    return true;
}

void do_endpoints()
{
    say("ENDPOINTS: the GET calls the read verbs make (registry: labtalk/registries/lms.yaml canvas_endpoints)");
    for (const auto& e : kEndpoints)
        std::cout << "  " << e.verb << std::string(12 - std::min<std::size_t>(11, std::string(e.verb).size()), ' ')
                  << e.path << "  -> " << e.table << "\n";
}

// Slice C1: the read verbs exist, pass every gate, check their arguments,
// and then say plainly that the network part arrives in C2.
void not_built(const std::string& verb)
{
    cli::lms::Site site;
    std::string token;
    if (!cli::lms::open_credentials(kP, verb, site, token)) return;
    std::fill(token.begin(), token.end(), '\0');
    say(verb + ": not built yet in this build (AIF-198 slice C2); nothing was sent to " + site.slug);
}

bool numeric(const std::string& s) { return cli::lms::all_digits(s); }

} // namespace

void cmd_CANVAS(DbArea&, std::istringstream& S)
{
    std::string sub;
    if (!(S >> sub)) { usage(); return; }
    sub = cli::lms::upper(sub);

    if (sub == "USAGE" || sub == "HELP" || sub == "?") { usage(); return; }
    if (sub == "STATUS")    { cli::lms::do_status(kP, kTables); return; }
    if (sub == "OUTBOX")    { cli::lms::do_outbox(kP); return; }
    if (sub == "ENDPOINTS") { do_endpoints(); return; }
    if (sub == "SITE")      { cli::lms::do_site(kP, S); return; }
    if (sub == "TOKEN")     { cli::lms::do_token(kP, S, token_shape_ok, "digits, a tilde, then letters and digits"); return; }

    if (sub == "PROBE" || sub == "WHOAMI" || sub == "COURSES" || sub == "PULL") { not_built(sub == "WHOAMI" ? "PROBE" : sub); return; }
    if (sub == "CONTENTS") {
        std::string id;
        if (!(S >> id) || !numeric(id)) { say("CONTENTS: expected a numeric <courseid>"); return; }
        not_built(sub);
        return;
    }
    if (sub == "SUBMISSION") {
        std::string cid, aid;
        if (!(S >> cid >> aid) || !numeric(cid) || !numeric(aid)) {
            say("SUBMISSION: expected a numeric <courseid> and <assignid> (Canvas nests assignments under courses)");
            return;
        }
        not_built(sub);
        return;
    }
    if (sub == "ASSIGNMENTS" || sub == "GRADES") {
        std::string id;
        S >> id;
        if (!id.empty() && !numeric(id)) { say(sub + ": expected a numeric <courseid>"); return; }
        not_built(sub);
        return;
    }
    if (sub == "CALENDAR") {
        if (cli::lms::parse_days(S) < 0) { say("CALENDAR: expected CALENDAR [DAYS <1-366>]"); return; }
        not_built(sub);
        return;
    }
    if (sub == "CALL") {
        std::string path;
        if (!(S >> path)) { say("CALL: expected a <path> under /api/v1/"); return; }
        if (path.rfind("/api/v1/", 0) != 0 || path.find("..") != std::string::npos ||
            path.find("://") != std::string::npos || path.find('?') != std::string::npos) {
            say("CALL: refused '" + path + "' -- only GET paths under /api/v1/ (no query; pass <name>=<value> instead)");
            return;
        }
        not_built(sub);
        return;
    }

    usage();
}
