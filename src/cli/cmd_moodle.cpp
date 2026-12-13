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

#include "cli/append_fence.hpp"
#include "cli/console_secret.hpp"
#include "cli/external_process_policy.hpp"
#include "cli/moodle_site.hpp"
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
#include <cstdint>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <wincrypt.h>
#  pragma comment(lib, "crypt32.lib")
#else
#  include <sys/stat.h>
#endif

using xbase::DbArea;
using nlohmann::json;
namespace fs = std::filesystem;

namespace {

constexpr const char* kVerb = "MOODLE";
constexpr const char* kPerm = "host.shell";
constexpr const char* kDpapiMagic = "X64BASE-DPAPI-1\n";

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

std::string trim(const std::string& s)
{
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    const auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

void say(const std::string& line) { std::cout << kVerb << " " << line << "\n"; }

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
// State: one remembered site; one token file per site.

fs::path state_dir()
{
    if (const char* s = std::getenv("X64BASE_MOODLE_STATE"); s && *s) return fs::path(s);
    if (const char* l = std::getenv("LOCALAPPDATA"); l && *l) return fs::path(l) / "x64base" / "moodle";
    const char* h = std::getenv("HOME");
    return fs::path(h ? h : ".") / ".local" / "share" / "x64base" / "moodle";
}

fs::path site_file() { return state_dir() / "site.txt"; }

struct Site {
    std::string url;     // no trailing slash
    std::string slug;    // host[-port]
    bool loopback = false;
};

// http(s) only; plain http only on loopback (ruling gate 3, owner 2026-12-11).
bool make_site(const std::string& raw, Site& out, std::string& err)
{
    std::string url = trim(raw);
    while (!url.empty() && url.back() == '/') url.pop_back();
    cli::net::UrlParts u;
    if (!cli::net::parse_url(url, u, err)) return false;
    if (u.path_and_query.find('?') != std::string::npos) { err = "site URL must not carry a query"; return false; }
    out.loopback = cli::net::is_loopback_host(u.host);
    if (!u.secure && !out.loopback) {
        err = "only https sites are accepted (plain http only for localhost, 127.0.0.1 or ::1)";
        return false;
    }
    out.url = url;
    std::string slug;
    for (char c : lower(u.host)) slug.push_back(std::isalnum(static_cast<unsigned char>(c)) ? c : '-');
    const unsigned def = u.secure ? 443u : 80u;
    if (u.port != def) slug += "-" + std::to_string(u.port);
    out.slug = slug;
    return true;
}

// X64BASE_MOODLE_SITE, when set, overrides site.txt for this process only and
// writes nothing. The MOODLERO regression uses it so a test run never changes
// the site the operator chose; a script or CI job can use it the same way.
const char* site_override()
{
    const char* s = std::getenv("X64BASE_MOODLE_SITE");
    return (s && *s) ? s : nullptr;
}

bool load_site(Site& out, std::string& err)
{
    if (const char* o = site_override()) return make_site(o, out, err);
    std::ifstream in(site_file());
    std::string line;
    if (!in || !std::getline(in, line) || trim(line).empty()) {
        err = "no site set -- run MOODLE SITE <url> first";
        return false;
    }
    return make_site(line, out, err);
}

fs::path token_file(const Site& s) { return state_dir() / (s.slug + ".token"); }

std::string read_all(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// --- minimal base64 for the DPAPI blob ---
const char* kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

[[maybe_unused]] std::string b64_encode(const std::string& in)
{
    std::string out;
    int val = 0, bits = -6;
    for (unsigned char c : in) {
        val = (val << 8) + c; bits += 8;
        while (bits >= 0) { out.push_back(kB64[(val >> bits) & 0x3F]); bits -= 6; }
    }
    if (bits > -6) out.push_back(kB64[((val << 8) >> (bits + 8)) & 0x3F]);
    while (out.size() % 4) out.push_back('=');
    return out;
}

[[maybe_unused]] std::string b64_decode(const std::string& in)
{
    std::string out;
    int val = 0, bits = -8;
    for (unsigned char c : in) {
        const char* p = std::strchr(kB64, c);
        if (c == '=' || !p || !c) continue;
        val = (val << 6) + static_cast<int>(p - kB64); bits += 6;
        if (bits >= 0) { out.push_back(static_cast<char>((val >> bits) & 0xFF)); bits -= 8; }
    }
    return out;
}

enum class TokenKind { None, Protected, Plain };

// Returns the token and how it was stored. Never prints it.
TokenKind load_token(const Site& s, std::string& token, std::string& err)
{
    token.clear();
    const fs::path p = token_file(s);
    std::error_code ec;
    if (!fs::exists(p, ec)) return TokenKind::None;
    const std::string raw = read_all(p);
    if (raw.rfind(kDpapiMagic, 0) == 0) {
#ifdef _WIN32
        const std::string blob = b64_decode(raw.substr(std::strlen(kDpapiMagic)));
        DATA_BLOB in{static_cast<DWORD>(blob.size()),
                     reinterpret_cast<BYTE*>(const_cast<char*>(blob.data()))};
        DATA_BLOB plain{};
        if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, 0, &plain)) {
            err = "the token file could not be decrypted for this Windows user -- run MOODLE TOKEN SET again";
            return TokenKind::None;
        }
        token.assign(reinterpret_cast<char*>(plain.pbData), plain.cbData);
        SecureZeroMemory(plain.pbData, plain.cbData);
        LocalFree(plain.pbData);
        return TokenKind::Protected;
#else
        err = "the token file is DPAPI-encrypted (written on Windows) and cannot be read here";
        return TokenKind::None;
#endif
    }
    token = trim(raw);
    if (token.empty()) return TokenKind::None;
    return TokenKind::Plain;
}

bool save_token(const Site& s, const std::string& token, std::string& err)
{
    std::error_code ec;
    fs::create_directories(state_dir(), ec);
    const fs::path p = token_file(s);
    std::string content;
#ifdef _WIN32
    DATA_BLOB in{static_cast<DWORD>(token.size()),
                 reinterpret_cast<BYTE*>(const_cast<char*>(token.data()))};
    DATA_BLOB enc{};
    if (!CryptProtectData(&in, L"x64base moodle token", nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &enc)) {
        err = "DPAPI could not encrypt the token";
        return false;
    }
    content = std::string(kDpapiMagic) +
              b64_encode(std::string(reinterpret_cast<char*>(enc.pbData), enc.cbData)) + "\n";
    LocalFree(enc.pbData);
#else
    content = token + "\n";
#endif
    const fs::path tmp = p.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) { err = "cannot write " + tmp.string(); return false; }
#ifndef _WIN32
        ::chmod(tmp.c_str(), S_IRUSR | S_IWUSR);
#endif
        out << content;
        if (!out) { err = "cannot write " + tmp.string(); return false; }
    }
    fs::rename(tmp, p, ec);
    if (ec) { err = "cannot replace " + p.string() + ": " + ec.message(); return false; }
    return true;
}

// ---------------------------------------------------------------------------
// Gates

bool identity_ok(const std::string& what)
{
    const auto d = dottalk::identity::agent_permitted(kPerm);
    if (!d.allowed()) {
        say(what + ": refused for " + dottalk::identity::acting_member_key() + " -- " + d.reason +
            " (MOODLE USAGE, STATUS and OUTBOX need no permission)");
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
    return cli::security::authorize_external_process(("MOODLE " + what).c_str(), true);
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
std::string plain(const std::string& html, std::size_t max_len);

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
    // Never the token, never row contents (gate 5).
    dottalk::selfdoc::record_event("runtime", "moodle", dottalk::identity::acting_member_key(),
        "MOODLE " + verb,
        {"site=" + s.site.slug, "wsfunction=" + wsfunction, "http_status=" + std::to_string(status),
         "rows=" + std::to_string(rows), "result=" + result});
}

bool open_session(const std::string& what, Session& s)
{
    if (!network_ok(what)) return false;
    std::string err;
    if (!load_site(s.site, err)) { say(what + ": " + err); return false; }
    const TokenKind kind = load_token(s.site, s.token, err);
    if (kind == TokenKind::None) {
        say(what + ": " + (err.empty() ? "no token for " + s.site.slug + " -- run MOODLE TOKEN SET" : err));
        return false;
    }
#ifdef _WIN32
    if (kind == TokenKind::Plain && !s.site.loopback) {
        say(what + ": the token file for " + s.site.slug +
            " is not encrypted; plain token files are accepted only for a loopback site -- run MOODLE TOKEN SET");
        return false;
    }
#endif
    return true;
}

// ---------------------------------------------------------------------------
// Tables: shapes come from DATA/schemas/moodle/<T>.schema.json (dogfood: the
// same schema_json_v1 files DDL VALIDATE/CREATE read).

using Row = std::map<std::string, std::string>;

fs::path schema_path(const std::string& table)
{
    return dottalk::paths::get_slot(dottalk::paths::Slot::SCHEMAS) / "moodle" / (table + ".schema.json");
}

fs::path table_dir(const Session& s)
{
    return dottalk::paths::get_slot(dottalk::paths::Slot::DATA) / "lms" / "moodle" / s.site.slug;
}

std::string now_stamp()
{
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[16];
    std::strftime(buf, sizeof buf, "%Y%m%d%H%M%S", &tm);
    return buf;
}

std::string unix_to_stamp(long long secs)
{
    if (secs <= 0) return {};
    const std::time_t t = static_cast<std::time_t>(secs);
    std::tm tm{};
#ifdef _WIN32
    if (gmtime_s(&tm, &t) != 0) return {};
#else
    if (!gmtime_r(&t, &tm)) return {};
#endif
    char buf[16];
    std::strftime(buf, sizeof buf, "%Y%m%d%H%M%S", &tm);
    return buf;
}

// JSON scalar -> text. null and missing -> "" (blank -> NULL over ODBC).
std::string jtext(const json& o, const char* key)
{
    if (!o.is_object() || !o.contains(key)) return {};
    const json& v = o[key];
    if (v.is_null()) return {};
    if (v.is_string()) return v.get<std::string>();
    if (v.is_boolean()) return v.get<bool>() ? "T" : "F";
    if (v.is_number_integer()) return std::to_string(v.get<long long>());
    if (v.is_number()) { std::ostringstream ss; ss << v.get<double>(); return ss.str(); }
    return v.dump();
}

long long jint(const json& o, const char* key)
{
    if (!o.is_object() || !o.contains(key)) return 0;
    const json& v = o[key];
    if (v.is_number()) return v.get<long long>();
    if (v.is_string()) { try { return std::stoll(v.get<std::string>()); } catch (...) { return 0; } }
    if (v.is_boolean()) return v.get<bool>() ? 1 : 0;
    return 0;
}

std::string jtime(const json& o, const char* key) { return unix_to_stamp(jint(o, key)); }
std::string jbool(const json& o, const char* key)
{
    if (!o.is_object() || !o.contains(key) || o[key].is_null()) return {};
    return jint(o, key) ? "T" : "F";
}

// Strips HTML tags and collapses white space (Moodle feedback and names carry markup).
std::string plain(const std::string& html, std::size_t max_len)
{
    std::string out;
    bool in_tag = false, space = false;
    for (char c : html) {
        if (c == '<') { in_tag = true; continue; }
        if (c == '>') { in_tag = false; space = true; continue; }
        if (in_tag) continue;
        if (std::isspace(static_cast<unsigned char>(c))) { space = true; continue; }
        if (space && !out.empty()) out.push_back(' ');
        space = false;
        out.push_back(c);
    }
    static const std::pair<const char*, const char*> kEntities[] = {
        {"&nbsp;", " "}, {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&#39;", "'"}};
    for (const auto& e : kEntities) {
        for (std::size_t at = out.find(e.first); at != std::string::npos; at = out.find(e.first, at + 1))
            out.replace(at, std::strlen(e.first), e.second);
    }
    if (out.size() > max_len) out.resize(max_len);
    return out;
}

// 20261220032132 -> 2026-12-20 03:21 UTC, for the printed lists only.
std::string show_stamp(const std::string& st)
{
    if (st.size() != 14) return st.empty() ? std::string("-") : st;
    return st.substr(0, 4) + "-" + st.substr(4, 2) + "-" + st.substr(6, 2) + " " + st.substr(8, 2) + ":" +
           st.substr(10, 2) + " UTC";
}

// Replace the table whole (ruling M-f) and write the rows.
bool write_table(const Session& s, const std::string& table, const std::vector<Row>& rows,
                 const std::string& pulled_at, std::string& err)
{
    std::vector<xbase::dbf_create::FieldSpec> specs;
    try {
        std::ifstream in(schema_path(table));
        if (!in) { err = "missing schema " + schema_path(table).string(); return false; }
        const json j = json::parse(in, nullptr, true, true);
        for (const auto& f : j.at("fields")) {
            xbase::dbf_create::FieldSpec spec;
            spec.name = f.at("name").get<std::string>();
            const std::string t = f.at("type").get<std::string>();
            spec.type = t.empty() ? 'C' : t[0];
            spec.len = f.value("length", 0u);
            spec.dec = static_cast<std::uint8_t>(f.value("decimals", 0u));
            if (spec.type == 'T') spec.len = 8;
            if (spec.type == 'L') spec.len = 1;
            specs.push_back(spec);
        }
    } catch (const std::exception& e) {
        err = "bad schema " + schema_path(table).string() + ": " + e.what();
        return false;
    }

    std::error_code ec;
    const fs::path dir = table_dir(s);
    fs::create_directories(dir, ec);
    const fs::path path = dir / (table + ".dbf");
    fs::remove(path, ec);
    if (!xbase::dbf_create::create_dbf(path.string(), specs, xbase::dbf_create::Flavor::X64, err)) return false;

    DbArea a;
    try { a.open(path.string()); }
    catch (const std::exception& e) { err = std::string("cannot open ") + path.string() + ": " + e.what(); return false; }
    for (const Row& r : rows) {
        std::string aerr;
        if (cli::fence::append_fenced(a, &aerr) == 0) { err = "append failed on " + table + ": " + aerr; a.close(); return false; }
        for (const auto& spec : specs) {
            std::string v;
            if (spec.name == "SITE") v = s.site.slug;
            else if (spec.name == "PULLED_AT") v = pulled_at;
            else if (auto it = r.find(spec.name); it != r.end()) v = it->second;
            else continue;
            if (spec.type == 'C' && v.size() > spec.len) v.resize(spec.len);
            const int idx = fields::findFieldCI(a, spec.name.c_str());
            if (idx >= 0) a.set(idx + 1, v);
        }
        if (!a.writeCurrent()) { err = "write failed on " + table; a.close(); return false; }
    }
    a.close();
    return true;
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

// ---------------------------------------------------------------------------
// Local verbs (no network)

fs::path outbox_dir()
{
    if (const char* q = std::getenv("X64BASE_LMS_OUTBOX"); q && *q) return fs::path(q);
    // DATA is <repo>/dottalkpp/data; the LabTalk LMS outbox is <repo>/labtalk/lms/queue/outbox.
    return dottalk::paths::get_slot(dottalk::paths::Slot::DATA).parent_path().parent_path() /
           "labtalk" / "lms" / "queue" / "outbox";
}

void do_outbox()
{
    const fs::path q = outbox_dir();
    std::error_code ec;
    if (!fs::is_directory(q, ec)) { say("OUTBOX: no LabTalk LMS outbox at " + q.string() + " (nothing queued)"); return; }
    std::size_t n = 0;
    for (const auto& e : fs::directory_iterator(q, ec)) if (e.is_regular_file() && e.path().extension() == ".json") ++n;
    say("OUTBOX: " + std::to_string(n) + " queued message(s) in " + q.string() + " (local only; nothing is sent)");
}

void do_status()
{
    Site site; std::string err;
    const bool have_site = load_site(site, err);
    say("STATUS");
    std::cout << "  site        : " << (have_site ? site.url + "  (" + site.slug + ")" : "(none) -- MOODLE SITE <url>")
              << (site_override() ? "  [from X64BASE_MOODLE_SITE]" : "") << "\n";
    if (!have_site && site_override()) std::cout << "                " << err << "\n";
    if (have_site) {
        std::string tok, terr;
        const TokenKind k = load_token(site, tok, terr);
        std::string what = "none -- MOODLE TOKEN SET";
        if (k == TokenKind::Protected) what = "present (DPAPI, current Windows user)";
        if (k == TokenKind::Plain)
            what = site.loopback ? "present (plain file; local sandbox)"
#ifdef _WIN32
                                 : "present but NOT encrypted -- refused for this site; run MOODLE TOKEN SET";
#else
                                 : "present (plain file, mode 0600; no DPAPI on this platform)";
#endif
        if (k == TokenKind::None && !terr.empty()) what = terr;
        std::fill(tok.begin(), tok.end(), '\0');
        std::cout << "  token       : " << what << "\n";
        std::cout << "  token file  : " << token_file(site).string() << "\n";
        std::cout << "  tables      : " << table_dir({site, {}, 0}).string() << "\n";
        for (const char* t : {"MDLSITE", "MDLCOURSE", "MDLSECTION", "MDLMODULE", "MDLASSIGN", "MDLSUBMIT", "MDLGRADE", "MDLEVENT"}) {
            const fs::path p = table_dir({site, {}, 0}) / (std::string(t) + ".dbf");
            std::error_code ec;
            if (!fs::exists(p, ec)) continue;
            const auto when = fs::last_write_time(p, ec);
            (void)when;
            std::cout << "                " << t << " (" << fs::file_size(p, ec) << " bytes)\n";
        }
    }
    const bool host = cli::security::env_truthy("DOTTALK_ALLOW_HOST_COMMANDS");
    const bool net = cli::security::env_truthy("DOTTALK_ALLOW_NETWORK");
    std::cout << "  network     : " << ((host && net) ? "on" : "off (DOTTALK_ALLOW_HOST_COMMANDS and DOTTALK_ALLOW_NETWORK)") << "\n";
    const auto d = dottalk::identity::agent_permitted(kPerm);
    std::cout << "  identity    : " << dottalk::identity::acting_member_key() << " -- "
              << (d.allowed() ? "may use network verbs" : "network verbs refused (" + d.reason + ")") << "\n";
    std::cout << "  http client : " << cli::net::backend_name() << "\n";
    std::cout << "  outbox      : " << outbox_dir().string() << "\n";
}

void do_site(std::istringstream& S)
{
    std::string url;
    if (!(S >> url)) {
        Site s; std::string err;
        if (load_site(s, err)) say("SITE: " + s.url + (site_override() ? " (from X64BASE_MOODLE_SITE)" : ""));
        else say("SITE: " + err);
        return;
    }
    if (!identity_ok("SITE")) return;
    Site s; std::string err;
    if (!make_site(url, s, err)) { say("SITE: " + err); return; }
    std::error_code ec;
    fs::create_directories(state_dir(), ec);
    std::ofstream out(site_file(), std::ios::trunc);
    out << s.url << "\n";
    if (!out) { say("SITE: cannot write " + site_file().string()); return; }
    say("SITE: " + s.url + " (" + s.slug + ")");
    if (site_override()) say("SITE: note -- X64BASE_MOODLE_SITE is set and wins in this process");
    std::string tok;
    if (load_token(s, tok, err) == TokenKind::None) say("SITE: no token yet -- run MOODLE TOKEN SET");
    std::fill(tok.begin(), tok.end(), '\0');
}

void do_token(std::istringstream& S)
{
    std::string sub;
    S >> sub;
    sub = upper(sub);
    if (sub != "SET" && sub != "CLEAR") { say("TOKEN: expected TOKEN SET or TOKEN CLEAR"); return; }
    if (!identity_ok("TOKEN")) return;
    Site s; std::string err;
    if (!load_site(s, err)) { say("TOKEN: " + err); return; }
    if (sub == "CLEAR") {
        std::error_code ec;
        const bool had = fs::remove(token_file(s), ec);
        say(std::string("TOKEN CLEAR: ") + (had ? "removed the token for " : "no token stored for ") + s.slug);
        return;
    }
    std::string rest;
    std::getline(S, rest);
    if (!trim(rest).empty()) {
        say("TOKEN SET: refused -- a token typed on the command line lands in scrollback and transcripts; "
            "run MOODLE TOKEN SET and paste it at the prompt");
        return;
    }
    if (!cli::console::can_prompt_for_secret()) {
        say("TOKEN SET: needs an interactive console (no-echo prompt); not available in a script");
        return;
    }
    std::string token;
    if (!cli::console::read_secret_no_echo("Moodle token (input hidden): ", token)) {
        say("TOKEN SET: could not read the token without echo; nothing saved");
        return;
    }
    token = trim(token);
    const bool shape_ok = !token.empty() && token.size() <= 256 &&
        std::all_of(token.begin(), token.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; });
    if (!shape_ok) {
        std::fill(token.begin(), token.end(), '\0');
        say("TOKEN SET: that does not look like a Moodle token (letters and digits only); nothing saved");
        return;
    }
    const bool ok = save_token(s, token, err);
    std::fill(token.begin(), token.end(), '\0');
    if (!ok) { say("TOKEN SET: " + err); return; }
    say("TOKEN SET: stored for " + s.slug + " in " + token_file(s).string() +
#ifdef _WIN32
        " (DPAPI, current user)"
#else
        " (mode 0600)"
#endif
    );
}

int parse_days(std::istringstream& S)
{
    std::string kw;
    if (!(S >> kw)) return 30;
    if (upper(kw) != "DAYS") return -1;
    int n = 0;
    if (!(S >> n) || n < 1 || n > 366) return -1;
    return n;
}

bool all_digits(const std::string& s)
{
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; });
}

} // namespace

namespace cli::moodle {

bool table_dir_for_site(const std::string& url, std::filesystem::path& dir, std::string& err)
{
    Site site;
    if (!make_site(url, site, err)) return false;
    dir = dottalk::paths::get_slot(dottalk::paths::Slot::DATA) / "lms" / "moodle" / site.slug;
    return true;
}

} // namespace cli::moodle

void cmd_MOODLE(DbArea&, std::istringstream& S)
{
    std::string sub;
    if (!(S >> sub)) { usage(); return; }
    sub = upper(sub);

    if (sub == "USAGE" || sub == "HELP" || sub == "?") { usage(); return; }
    if (sub == "STATUS") { do_status(); return; }
    if (sub == "OUTBOX") { do_outbox(); return; }
    if (sub == "SITE")   { do_site(S); return; }
    if (sub == "TOKEN")  { do_token(S); return; }

    Session s;
    const std::string pulled_at = now_stamp();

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
        if (!(S >> id) || !all_digits(id)) {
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
        if (!id.empty() && !all_digits(id)) { say(sub + ": expected a numeric <courseid>"); return; }
        if (!open_session(sub, s)) return;
        if (sub == "ASSIGNMENTS") do_assignments(s, id, pulled_at); else do_grades(s, id, pulled_at);
        return;
    }
    if (sub == "CALENDAR") {
        const int days = parse_days(S);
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
