// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: ODBC
// project: project.x64base.runtime
// lane: odbc_client
// owner: member.derald
// status: experimental

// @dottalk.usage v1
// owner: DOT|ODBC
// command: ODBC
// category: sql
// status: experimental
// noargs: usage
// effect: external-read
// mutates: nothing-local
// usage-access: ODBC USAGE
// summary:
//   Read other databases through ODBC: SQL Server, Access, Excel, SQLite, any
//   DSN, or the x64base ODBC driver itself. The reverse of the x64base ODBC
//   driver. Read-only. Step C0: list drivers and DSNs, connect, look at
//   tables and columns, and run a SELECT. Landing rows as x64 tables
//   (ODBC SCHEMA / ODBC IMPORT) is step C1 and not in this build.
//
// usage:
//   ODBC USAGE
//   ODBC STATUS
//   ODBC DRIVERS
//   ODBC DSNS
//   ODBC CONNECT <alias> DSN <dsn> [<KEY>=<value> ...] [CRED <target>] [AUTH ENTRA]
//   ODBC CONNECT <alias> DRIVER <driver> [<KEY>=<value> ...] [CRED <target>] [AUTH ENTRA]
//   ODBC DISCONNECT <alias>
//   ODBC DISCONNECT ALL
//   ODBC TABLES <alias> [[<schema>.]<pattern>]
//   ODBC COLUMNS <alias> [<schema>.]<table>
//   ODBC QUERY <alias> [LIMIT <n>] <select statement>
//   ODBC CRED SET <target> USER <user name>
//   ODBC CRED CLEAR <target>
//   ODBC CRED LIST
//
// examples:
//   ODBC DRIVERS
//   ODBC CONNECT chin DRIVER SQLite3 DATABASE=data/chinook.sqlite
//   ODBC TABLES chin
//   ODBC COLUMNS chin Invoice
//   ODBC QUERY chin LIMIT 5 SELECT InvoiceId, Total FROM Invoice ORDER BY Total DESC
//   ODBC CONNECT cas DRIVER "x64base ODBC (experimental)" DATABASE=C:\ProgramData\x64base\odbc\sample
//   ODBC CONNECT acc DRIVER "Microsoft Access Driver (*.mdb, *.accdb)" DBQ=C:\data\tpch.accdb
//   ODBC CONNECT sql DRIVER "ODBC Driver 18 for SQL Server" SERVER=localhost DATABASE=master Trusted_Connection=Yes Encrypt=Optional
//   ODBC CRED SET pgdemo USER reporter
//   ODBC CONNECT pg DSN PostgresDemo CRED pgdemo
//   ODBC DISCONNECT ALL
//
// notes:
//   ODBC with no arguments shows usage.
//   READ-ONLY, TWICE (owner ruling OC-c): CONNECT asks the driver for a read-only connection, and QUERY sends only one SELECT, WITH ... SELECT or VALUES statement. It refuses a second statement and any of INSERT UPDATE DELETE MERGE INTO CREATE ALTER DROP TRUNCATE EXEC CALL SET (and the rest listed in odbc_client.hpp) as a word outside quotes, so SELECT ... INTO and FOR UPDATE are refused too. Writing to another database is not part of this command.
//   PASSWORDS (ruling OC-e): never typed on the command line. A KEY=value whose key is PWD, or contains PASSWORD, SECRET or TOKEN, is refused, and so is SAVEFILE or FILEDSN. Store the password once with ODBC CRED SET <target> USER <name> (it prompts without echo) and name it with CRED <target> on CONNECT. On Windows it is kept in the Windows Credential Manager as "x64base odbc <target>" (Control Panel > Credential Manager, or cmdkey /list); elsewhere in a mode-0600 file under ~/.local/share/x64base/odbc/creds. Connection strings are shown with every secret as ***.
//   Prefer no password at all: Trusted_Connection=Yes for SQL Server on Windows, nothing for Access, Excel and SQLite files.
//   AUTH ENTRA adds Authentication=ActiveDirectoryInteractive, for Azure SQL through Microsoft's SQL Server ODBC driver, which does the Entra sign-in itself (ruling OC-h). Leave out CRED with AUTH ENTRA.
//   GATES: every verb except USAGE, STATUS and CRED LIST needs the host.shell permission (owner exempt, AI members refused unless granted) and DOTTALK_ALLOW_HOST_COMMANDS=1, because a driver is foreign code loaded into this process. CONNECT also needs DOTTALK_ALLOW_NETWORK=1 unless the driver is one known to read local files (SQLite, Microsoft Access/Excel/Text/dBASE/Visual FoxPro/Paradox, x64base); every other driver counts as network.
//   dottalkpp is 64-bit, so it sees only 64-bit drivers. Access and Excel need the 64-bit Microsoft Access Database Engine.
//   QUERY prints at most LIMIT rows (default 20, at most 1000) and says when more were waiting. NULL prints as .NULL.; binary columns print as 0x hex. LIMIT comes BEFORE the statement, because LIMIT at the end belongs to the SQL of SQLite, MySQL and PostgreSQL.
//   COLUMNS shows the x64 field each column would land as (owner ruling OC-d: the x64base driver's type map run backwards); "refused" names a type with no x64 field, which a QUERY can CAST.
//   Aliases: a letter, then letters, digits or _, at most 30. Connections close on DISCONNECT and when dottalkpp exits.
//
// risk:
//   loads_external_code: CONNECT (the ODBC driver named by DRIVER or the DSN)
//   network_access: CONNECT and later verbs, for server drivers
//   reads_remote_data: TABLES COLUMNS QUERY
//   writes_os_credential_store: CRED SET CRED CLEAR
//   mutates_table_data: none (step C0)
//   personal_data: whatever the queried database holds; printed, never stored
//
// related:
//   SQLITE
//   IMPORTSQL
//   SQLSEL
//   M365
//

// AIF-205 (ODBC client lane), step C0. Design and the owner's rulings OC-a..OC-l (all
// approved 2026-12-15): docs/maintenance/X64BASE_ODBC_CLIENT_SCOPING_V1.md.
// The adapter (src/odbc_client, include/odbc_client) is the only code that
// sees the ODBC headers; this file is the command surface and the gates.

#include "cli/console_secret.hpp"
#include "cli/external_process_policy.hpp"
#include "identity/identity_admin.hpp"
#include "odbc_client/odbc_client.hpp"
#include "xbase.hpp"

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using xbase::DbArea;

namespace {

constexpr const char* kPerm = "host.shell";
constexpr std::size_t kDefaultRows = 20;
constexpr std::size_t kMaxRows = 1000;
constexpr std::size_t kMaxCellWidth = 40;

std::string upper(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s)
{
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

void say(const std::string& line) { std::cout << "ODBC " << line << "\n"; }

// Whitespace tokens; "double quotes" group words and are removed.
std::vector<std::string> tokens(const std::string& text)
{
    std::vector<std::string> out;
    std::string cur;
    bool in_q = false, have = false;
    for (char c : text) {
        if (c == '"') { in_q = !in_q; have = true; continue; }
        if (!in_q && std::isspace(static_cast<unsigned char>(c))) {
            if (have) { out.push_back(cur); cur.clear(); have = false; }
            continue;
        }
        cur.push_back(c);
        have = true;
    }
    if (have) out.push_back(cur);
    return out;
}

// Splits off the first word of `text`, returning it; `rest` gets the remainder
// with its original spacing and quotes (for SQL text).
std::string first_word(const std::string& text, std::string& rest)
{
    std::size_t i = 0;
    while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
    std::size_t j = i;
    while (j < text.size() && !std::isspace(static_cast<unsigned char>(text[j]))) ++j;
    rest = text.substr(j);
    return text.substr(i, j - i);
}

bool valid_alias(const std::string& a)
{
    if (a.empty() || a.size() > 30 || !std::isalpha(static_cast<unsigned char>(a[0]))) return false;
    for (char c : a)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_')) return false;
    return true;
}

struct Entry {
    std::string alias;
    std::string shown_conn;     // masked
    std::string driver_label;   // DRIVER name, or "DSN <name> (<driver>)"
    bool network{false};
    std::unique_ptr<odbc_client::Connection> conn;
};

std::map<std::string, Entry>& connections()
{
    static std::map<std::string, Entry> g;
    return g;
}

Entry* find_conn(const std::string& alias, const std::string& verb)
{
    auto& m = connections();
    auto it = m.find(upper(alias));
    if (it == m.end()) {
        say(verb + ": no connection named " + alias + " -- see ODBC STATUS, or ODBC CONNECT " + alias + " ...");
        return nullptr;
    }
    return &it->second;
}

// --- gates (ruling OC-e) -------------------------------------------------------------

bool identity_ok(const std::string& verb)
{
    const auto d = dottalk::identity::agent_permitted(kPerm);
    if (!d.allowed()) {
        say(verb + ": refused for " + dottalk::identity::acting_member_key() + " -- " + d.reason +
            " (ODBC USAGE, STATUS and CRED LIST need no permission)");
        return false;
    }
    return true;
}

bool gates_ok(const std::string& verb, bool needs_network)
{
    if (!identity_ok(verb)) return false;
    if (!cli::security::env_truthy("DOTTALK_ALLOW_HOST_COMMANDS")) {
        say(verb + ": host commands are off -- an ODBC driver is foreign code loaded into dottalkpp; "
                   "set DOTTALK_ALLOW_HOST_COMMANDS=1");
        return false;
    }
    if (needs_network && !cli::security::env_truthy("DOTTALK_ALLOW_NETWORK")) {
        say(verb + ": network is off -- this driver is not one known to read only local files; "
                   "set DOTTALK_ALLOW_NETWORK=1");
        return false;
    }
    return cli::security::authorize_external_process(("ODBC " + verb).c_str(), needs_network);
}

bool have_dm(const std::string& verb)
{
    if (odbc_client::available()) return true;
    say(verb + ": " + odbc_client::driver_manager_name());
    return false;
}

// --- printing --------------------------------------------------------------------------

std::string clip(const std::string& s, std::size_t w)
{
    // Count UTF-8 code points, cut on a boundary.
    std::size_t cps = 0, i = 0;
    while (i < s.size()) {
        if (cps == w) return s.substr(0, i);
        const unsigned char c = static_cast<unsigned char>(s[i]);
        i += c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : 4;
        ++cps;
    }
    return s;
}

std::size_t display_width(const std::string& s)
{
    std::size_t n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++n;
    return n;
}

void print_grid(const std::vector<std::string>& head, const std::vector<std::vector<std::string>>& rows)
{
    std::vector<std::size_t> w(head.size(), 0);
    for (std::size_t c = 0; c < head.size(); ++c) w[c] = std::min(kMaxCellWidth, display_width(head[c]));
    for (const auto& r : rows)
        for (std::size_t c = 0; c < r.size() && c < w.size(); ++c)
            w[c] = std::max(w[c], std::min(kMaxCellWidth, display_width(r[c])));
    auto line = [&](const std::vector<std::string>& cells) {
        std::string out = " ";
        for (std::size_t c = 0; c < w.size(); ++c) {
            const std::string v = clip(c < cells.size() ? cells[c] : std::string(), w[c]);
            out += v;
            if (c + 1 < w.size()) out += std::string(w[c] - display_width(v) + 2, ' ');
        }
        while (!out.empty() && out.back() == ' ') out.pop_back();
        std::cout << out << "\n";
    };
    line(head);
    std::vector<std::string> rule;
    for (std::size_t c = 0; c < w.size(); ++c) rule.push_back(std::string(w[c], '-'));
    line(rule);
    for (const auto& r : rows) line(r);
}

// --- verbs -------------------------------------------------------------------------------

void print_usage()
{
    std::cout
        << "ODBC -- read other databases through ODBC (read-only; step C0)\n"
        << "  ODBC USAGE\n"
        << "  ODBC STATUS\n"
        << "  ODBC DRIVERS\n"
        << "  ODBC DSNS\n"
        << "  ODBC CONNECT <alias> DSN <dsn> [<KEY>=<value> ...] [CRED <target>] [AUTH ENTRA]\n"
        << "  ODBC CONNECT <alias> DRIVER <driver> [<KEY>=<value> ...] [CRED <target>] [AUTH ENTRA]\n"
        << "  ODBC DISCONNECT <alias>|ALL\n"
        << "  ODBC TABLES <alias> [[<schema>.]<pattern>]\n"
        << "  ODBC COLUMNS <alias> [<schema>.]<table>\n"
        << "  ODBC QUERY <alias> [LIMIT <n>] <select statement>\n"
        << "  ODBC CRED SET <target> USER <user name>\n"
        << "  ODBC CRED CLEAR <target>\n"
        << "  ODBC CRED LIST\n"
        << "Notes:\n"
        << "  - Read-only: one SELECT / WITH ... SELECT / VALUES per QUERY; INTO, UPDATE, EXEC and the like are refused.\n"
        << "  - Passwords are never typed on a command line: store one with ODBC CRED SET, use it with CRED <target>.\n"
        << "  - Needs the host.shell permission and DOTTALK_ALLOW_HOST_COMMANDS=1; server drivers also\n"
        << "    need DOTTALK_ALLOW_NETWORK=1. USAGE, STATUS and CRED LIST need nothing.\n"
        << "  - Use double quotes around a driver or DSN name with spaces.\n";
}

void do_status()
{
    say("STATUS");
    std::cout << "  driver manager : " << odbc_client::driver_manager_name() << "\n";
    const bool host = cli::security::env_truthy("DOTTALK_ALLOW_HOST_COMMANDS");
    const bool net = cli::security::env_truthy("DOTTALK_ALLOW_NETWORK");
    std::cout << "  host commands  : " << (host ? "on" : "off (DOTTALK_ALLOW_HOST_COMMANDS)") << "\n";
    std::cout << "  network        : " << (net ? "on" : "off (DOTTALK_ALLOW_NETWORK; needed for server drivers)") << "\n";
    const auto d = dottalk::identity::agent_permitted(kPerm);
    std::cout << "  permission     : " << kPerm << " " << (d.allowed() ? "granted" : "not granted") << " for "
              << dottalk::identity::acting_member_key() << "\n";
    std::cout << "  credentials    : " << odbc_client::cred_store_name() << "\n";
    std::cout << "  read-only      : always (C0 has no write verbs)\n";
    auto& m = connections();
    if (m.empty()) {
        std::cout << "  connections    : none\n";
        return;
    }
    std::cout << "  connections    : " << m.size() << "\n";
    for (const auto& kv : m) {
        const Entry& e = kv.second;
        std::cout << "    " << e.alias << "  " << e.conn->dbms_name() << " " << e.conn->dbms_version()
                  << "  via " << e.driver_label << (e.network ? "  [network]" : "  [local files]") << "\n"
                  << "      " << e.shown_conn << "\n";
    }
}

void do_drivers()
{
    if (!gates_ok("DRIVERS", false) || !have_dm("DRIVERS")) return;
    std::vector<odbc_client::DriverEntry> v;
    std::string err;
    if (!odbc_client::list_drivers(v, err)) { say("DRIVERS: " + err); return; }
    say("DRIVERS: " + std::to_string(v.size()) + " installed (" + odbc_client::driver_manager_name() + ")");
    for (const auto& d : v)
        std::cout << "  " << d.name << (odbc_client::driver_reads_local_files(d.name) ? "  [local files]" : "") << "\n";
}

void do_dsns()
{
    if (!gates_ok("DSNS", false) || !have_dm("DSNS")) return;
    std::vector<odbc_client::DsnEntry> v;
    std::string err;
    if (!odbc_client::list_dsns(v, err)) { say("DSNS: " + err); return; }
    say("DSNS: " + std::to_string(v.size()));
    std::vector<std::vector<std::string>> rows;
    for (const auto& d : v) rows.push_back({d.name, d.system ? "system" : "user", d.driver});
    if (!rows.empty()) print_grid({"DSN", "SCOPE", "DRIVER"}, rows);
}

void do_connect(const std::vector<std::string>& t)
{
    // t[0]=CONNECT t[1]=alias t[2]=DSN|DRIVER t[3]=name ...
    if (t.size() < 4) {
        say("CONNECT: usage ODBC CONNECT <alias> DSN <dsn> ... | ODBC CONNECT <alias> DRIVER <driver> ...");
        return;
    }
    const std::string alias = t[1];
    if (!valid_alias(alias)) { say("CONNECT: bad alias " + alias + " (a letter, then letters, digits or _, at most 30)"); return; }
    const std::string form = upper(t[2]);
    if (form != "DSN" && form != "DRIVER") { say("CONNECT: expected DSN or DRIVER after the alias, got " + t[2]); return; }
    const std::string name = t[3];

    std::vector<odbc_client::ConnPair> pairs;
    std::string cred_target;
    bool entra = false;
    for (std::size_t i = 4; i < t.size(); ++i) {
        const std::string u = upper(t[i]);
        if (u == "CRED") {
            if (i + 1 >= t.size()) { say("CONNECT: CRED needs a target name"); return; }
            cred_target = t[++i];
            continue;
        }
        if (u == "AUTH") {
            if (i + 1 >= t.size() || upper(t[i + 1]) != "ENTRA") { say("CONNECT: AUTH takes ENTRA"); return; }
            entra = true;
            ++i;
            continue;
        }
        std::vector<odbc_client::ConnPair> one;
        std::string err;
        if (t[i].find('=') == std::string::npos || !odbc_client::parse_conn_string(t[i], one, err) || one.size() != 1) {
            say("CONNECT: expected KEY=value, CRED <target> or AUTH ENTRA, got " + odbc_client::mask_conn_string(t[i]));
            return;
        }
        const std::string k = upper(one[0].key);
        if (odbc_client::is_secret_key(one[0].key)) {
            say("CONNECT: refused -- " + one[0].key + "= carries a secret; store it with ODBC CRED SET <target> USER <name> "
                "and use CRED <target> (passwords are never typed on a command line)");
            return;
        }
        if (odbc_client::is_persisting_key(one[0].key) || k == "FILEDSN") {
            say("CONNECT: refused -- " + one[0].key + "= makes the driver read or write a connection file that can hold a password");
            return;
        }
        if (k == "DSN" || k == "DRIVER") {
            say("CONNECT: give " + k + " as ODBC CONNECT <alias> " + k + " <name>, not as a KEY=value");
            return;
        }
        pairs.push_back(one[0]);
    }
    if (entra && !cred_target.empty()) { say("CONNECT: AUTH ENTRA signs in through Microsoft's own window; leave out CRED"); return; }
    if (connections().count(upper(alias))) { say("CONNECT: " + alias + " is already connected -- ODBC DISCONNECT " + alias + " first"); return; }

    // Work out which driver this is, for the network gate (fail-safe: unknown = network).
    std::string driver_name = name;
    std::string label = name;
    if (form == "DSN") {
        driver_name.clear();
        if (odbc_client::available()) {
            std::vector<odbc_client::DsnEntry> dsns;
            std::string err;
            if (odbc_client::list_dsns(dsns, err)) {
                for (const auto& d : dsns)
                    if (upper(d.name) == upper(name)) { driver_name = d.driver; break; }
            }
        }
        label = "DSN " + name + (driver_name.empty() ? std::string(" (driver unknown)") : " (" + driver_name + ")");
    }
    const bool network = !odbc_client::driver_reads_local_files(driver_name);
    if (!gates_ok("CONNECT", network) || !have_dm("CONNECT")) return;

    std::vector<odbc_client::ConnPair> full;
    full.push_back({form == "DSN" ? "DSN" : "DRIVER", name});
    for (const auto& p : pairs) full.push_back(p);
    if (entra) full.push_back({"Authentication", "ActiveDirectoryInteractive"});

    std::string user, secret, err;
    if (!cred_target.empty()) {
        if (!odbc_client::valid_cred_target(cred_target)) { say("CONNECT: bad CRED target " + cred_target); return; }
        if (!odbc_client::cred_load(cred_target, user, secret, err)) { say("CONNECT: " + err); return; }
        if (odbc_client::conn_value(full, "UID").empty() && !user.empty()) full.push_back({"UID", user});
        full.push_back({"PWD", secret});
    }
    std::string conn = odbc_client::join_conn_string(full);
    odbc_client::wipe(secret);

    Entry e;
    e.alias = alias;
    e.shown_conn = odbc_client::mask_conn_string(conn);
    e.driver_label = label;
    e.network = network;
    e.conn = std::make_unique<odbc_client::Connection>();
    const bool opened = e.conn->open(conn, err);
    odbc_client::wipe(conn);
    if (!opened) {
        say("CONNECT: " + alias + " failed -- " + err);
        std::cout << "  " << e.shown_conn << "\n";
        return;
    }
    std::ostringstream msg;
    msg << "CONNECT: " << alias << " connected -- " << e.conn->dbms_name() << " " << e.conn->dbms_version()
        << " via " << e.conn->driver_name() << " " << e.conn->driver_version();
    say(msg.str());
    std::cout << "  read-only: requested; the driver "
              << (e.conn->driver_reports_read_only() ? "reports read-only" : "does not report read-only")
              << " -- ODBC QUERY sends only SELECT statements either way\n";
    std::cout << "  " << e.shown_conn << "\n";
    connections().emplace(upper(alias), std::move(e));
}

void do_disconnect(const std::vector<std::string>& t)
{
    if (t.size() < 2) { say("DISCONNECT: usage ODBC DISCONNECT <alias>|ALL"); return; }
    auto& m = connections();
    if (upper(t[1]) == "ALL") {
        const std::size_t n = m.size();
        m.clear();
        say("DISCONNECT: closed " + std::to_string(n) + " connection(s)");
        return;
    }
    auto it = m.find(upper(t[1]));
    if (it == m.end()) { say("DISCONNECT: no connection named " + t[1]); return; }
    m.erase(it);
    say("DISCONNECT: " + t[1] + " closed");
}

void split_schema(const std::string& in, std::string& schema, std::string& name)
{
    const std::size_t dot = in.rfind('.');
    if (dot == std::string::npos) { schema.clear(); name = in; return; }
    schema = in.substr(0, dot);
    name = in.substr(dot + 1);
}

void do_tables(const std::vector<std::string>& t)
{
    if (t.size() < 2) { say("TABLES: usage ODBC TABLES <alias> [[<schema>.]<pattern>]"); return; }
    if (!gates_ok("TABLES", false)) return;
    Entry* e = find_conn(t[1], "TABLES");
    if (!e) return;
    if (e->network && !gates_ok("TABLES", true)) return;
    std::string schema, pattern;
    split_schema(t.size() > 2 ? t[2] : std::string("%"), schema, pattern);
    std::vector<odbc_client::TableEntry> v;
    std::string err;
    if (!e->conn->tables(schema, pattern, v, err)) { say("TABLES: " + err); return; }
    say("TABLES: " + std::to_string(v.size()) + " in " + e->alias);
    std::vector<std::vector<std::string>> rows;
    for (const auto& x : v) rows.push_back({x.schema, x.name, x.type});
    if (!rows.empty()) print_grid({"SCHEMA", "NAME", "TYPE"}, rows);
}

void do_columns(const std::vector<std::string>& t)
{
    if (t.size() < 3) { say("COLUMNS: usage ODBC COLUMNS <alias> [<schema>.]<table>"); return; }
    if (!gates_ok("COLUMNS", false)) return;
    Entry* e = find_conn(t[1], "COLUMNS");
    if (!e) return;
    if (e->network && !gates_ok("COLUMNS", true)) return;
    std::string schema, table;
    split_schema(t[2], schema, table);
    std::vector<odbc_client::ColumnEntry> v;
    std::string err;
    if (!e->conn->columns(schema, table, v, err)) { say("COLUMNS: " + err); return; }
    if (v.empty()) { say("COLUMNS: no columns found for " + t[2] + " in " + e->alias + " (check the name with ODBC TABLES)"); return; }
    say("COLUMNS: " + std::to_string(v.size()) + " in " + t[2]);
    std::vector<std::vector<std::string>> rows;
    for (const auto& c : v) {
        const auto lt = odbc_client::land_type(c.sql_type, c.size, c.digits, c.type_name);
        rows.push_back({c.name, c.type_name, std::to_string(c.size), std::to_string(c.digits),
                        c.nullable == 1 ? "yes" : c.nullable == 0 ? "no" : "?", lt.text(), lt.note});
    }
    print_grid({"COLUMN", "SOURCE TYPE", "SIZE", "DEC", "NULL", "LANDS AS", "NOTE"}, rows);
}

void do_query(const std::string& after_verb)
{
    std::string rest;
    const std::string alias = first_word(after_verb, rest);
    if (alias.empty() || trim(rest).empty()) { say("QUERY: usage ODBC QUERY <alias> [LIMIT <n>] <select statement>"); return; }
    std::size_t max_rows = kDefaultRows;
    {
        std::string after;
        const std::string w = first_word(rest, after);
        if (upper(w) == "LIMIT") {
            std::string after2;
            const std::string n = first_word(after, after2);
            if (n.empty() || !std::all_of(n.begin(), n.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); })) {
                say("QUERY: LIMIT needs a number");
                return;
            }
            max_rows = static_cast<std::size_t>(std::stoul(n.size() > 6 ? std::string("999999") : n));
            if (max_rows < 1 || max_rows > kMaxRows) { say("QUERY: LIMIT is 1 to " + std::to_string(kMaxRows)); return; }
            rest = after2;
        }
    }
    std::string sql = trim(rest);
    while (!sql.empty() && sql.back() == ';') sql = trim(sql.substr(0, sql.size() - 1));
    if (!gates_ok("QUERY", false)) return;
    Entry* e = find_conn(alias, "QUERY");
    if (!e) return;
    if (e->network && !gates_ok("QUERY", true)) return;

    std::vector<std::string> head;
    std::vector<std::vector<std::string>> rows;
    bool truncated = false;
    std::string err;
    const bool ok = e->conn->query(
        sql, max_rows,
        [&](const std::vector<odbc_client::Column>& cols) { for (const auto& c : cols) head.push_back(c.name); },
        [&](const odbc_client::Row& r) {
            std::vector<std::string> cells;
            for (const auto& c : r) cells.push_back(c.null ? ".NULL." : c.text);
            rows.push_back(std::move(cells));
        },
        truncated, err);
    if (!ok) { say("QUERY: " + err); return; }
    if (rows.empty()) { say("QUERY: no rows"); return; }
    say("QUERY: " + std::to_string(rows.size()) + " row(s)" +
        (truncated ? " shown; more were waiting (LIMIT " + std::to_string(max_rows) + ")" : std::string()));
    print_grid(head, rows);
}

void do_cred(const std::vector<std::string>& t)
{
    if (t.size() < 2) { say("CRED: usage ODBC CRED SET <target> USER <name> | CRED CLEAR <target> | CRED LIST"); return; }
    const std::string sub = upper(t[1]);
    std::string err;
    if (sub == "LIST") {
        std::vector<std::string> v;
        if (!odbc_client::cred_list(v, err)) { say("CRED LIST: " + err); return; }
        say("CRED LIST: " + std::to_string(v.size()) + " stored in " + odbc_client::cred_store_name());
        for (const auto& s : v) std::cout << "  " << s << "\n";
        return;
    }
    if (sub == "CLEAR") {
        if (t.size() < 3) { say("CRED CLEAR: usage ODBC CRED CLEAR <target>"); return; }
        if (!gates_ok("CRED CLEAR", false)) return;
        if (!odbc_client::cred_delete(t[2], err)) { say("CRED CLEAR: " + err); return; }
        say("CRED CLEAR: " + t[2] + " removed");
        return;
    }
    if (sub == "SET") {
        if (t.size() < 5 || upper(t[3]) != "USER") { say("CRED SET: usage ODBC CRED SET <target> USER <user name>"); return; }
        const std::string target = t[2];
        if (!odbc_client::valid_cred_target(target)) { say("CRED SET: bad target " + target + " (1 to 64 of letters, digits, . _ -)"); return; }
        if (!gates_ok("CRED SET", false)) return;
        if (!cli::console::can_prompt_for_secret()) {
            say("CRED SET: needs an interactive console to read the password without echo (not available in a script)");
            return;
        }
        std::string secret;
        if (!cli::console::read_secret_no_echo(("Password for " + t[4] + " (" + target + "): ").c_str(), secret) || secret.empty()) {
            odbc_client::wipe(secret);
            say("CRED SET: no password entered; nothing stored");
            return;
        }
        const bool saved = odbc_client::cred_save(target, t[4], secret, err);
        odbc_client::wipe(secret);
        if (!saved) { say("CRED SET: " + err); return; }
        say("CRED SET: " + target + " stored for user " + t[4] + " in " + odbc_client::cred_store_name());
        return;
    }
    say("CRED: unknown subcommand " + t[1] + " (SET, CLEAR, LIST)");
}

} // namespace

void cmd_ODBC(DbArea&, std::istringstream& S)
{
    std::string line;
    std::getline(S, line, '\0');
    std::string after_verb;
    const std::string verb = upper(first_word(line, after_verb));
    const std::vector<std::string> t = tokens(line);

    if (verb.empty() || verb == "USAGE" || verb == "HELP" || verb == "?") { print_usage(); return; }
    if (verb == "STATUS") { do_status(); return; }
    if (verb == "DRIVERS") { do_drivers(); return; }
    if (verb == "DSNS") { do_dsns(); return; }
    if (verb == "CONNECT") { do_connect(t); return; }
    if (verb == "DISCONNECT") { do_disconnect(t); return; }
    if (verb == "TABLES") { do_tables(t); return; }
    if (verb == "COLUMNS") { do_columns(t); return; }
    if (verb == "QUERY") { do_query(after_verb); return; }
    if (verb == "CRED") { do_cred(t); return; }
    if (verb == "SCHEMA" || verb == "IMPORT") {
        say(verb + ": not in this build -- landing rows as x64 tables is step C1 (ODBC SCHEMA / ODBC IMPORT)");
        return;
    }
    say("unknown subcommand " + verb + " -- see ODBC USAGE");
}
