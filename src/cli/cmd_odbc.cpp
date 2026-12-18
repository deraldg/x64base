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
// effect: external-read-import
// mutates: SCHEMA writes a schema file; IMPORT creates or appends an x64 table and appends SYSODBCIMP; CONNECT ... SAVE and FORGET write SYSODBCSRC; CRED SET and CLEAR write the OS credential store
// usage-access: ODBC USAGE
// summary:
//   Read other databases through ODBC: SQL Server, Access, Excel, SQLite, any
//   DSN, or the x64base ODBC driver itself. The reverse of the x64base ODBC
//   driver. The source is only ever read. Step C0: list drivers and DSNs,
//   connect, look at tables and columns, and run a SELECT. Step C1: write a
//   source table's shape as a schema_json_v1 file (ODBC SCHEMA) and land its
//   rows as an x64 table (ODBC IMPORT) through DDL CREATE ... SEED ODBC and
//   IMPORTSQL FILE ... FORMAT ODBC.
//
// usage:
//   ODBC USAGE
//   ODBC STATUS
//   ODBC DRIVERS
//   ODBC DSNS
//   ODBC CONNECT <alias> DSN <dsn> [<KEY>=<value> ...] [CRED <target>] [AUTH ENTRA] [SAVE]
//   ODBC CONNECT <alias> DRIVER <driver> [<KEY>=<value> ...] [CRED <target>] [AUTH ENTRA] [SAVE]
//   ODBC CONNECT <alias>
//   ODBC FORGET <alias>
//   ODBC DISCONNECT <alias>
//   ODBC DISCONNECT ALL
//   ODBC TABLES <alias> [[<schema>.]<pattern>]
//   ODBC COLUMNS <alias> [<schema>.]<table>
//   ODBC QUERY <alias> [LIMIT <n>] <select statement>
//   ODBC SCHEMA <alias> <table> TO <schema.json> [OVERWRITE]
//   ODBC SCHEMA <alias> TO <schema.json> [OVERWRITE] QUERY <select statement>
//   ODBC IMPORT <alias> <table> TO <x64 table> [SCHEMA <schema.json>] [OVERWRITE] [LIMIT <n>]
//   ODBC IMPORT <alias> TO <x64 table> [SCHEMA <schema.json>] [OVERWRITE] [LIMIT <n>] QUERY <select statement>
//   ODBC IMPORT <alias> <table> TO <open table> APPEND [LIMIT <n>]
//   ODBC IMPORT <alias> TO <open table> APPEND [LIMIT <n>] QUERY <select statement>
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
//   ODBC SCHEMA chin Invoice TO chinook/invoice.schema.json
//   ODBC IMPORT chin Invoice TO INVOICE
//   ODBC IMPORT chin TO BIGINV QUERY SELECT InvoiceId, Total FROM Invoice WHERE Total > 15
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
//   SCHEMA (step C1) writes schema_json_v1: each column's x64 field from the type map (COLUMNS shows it), "source_name" = the column name, NOT NULL or a primary-key column required and every other field nullable, and an "x-odbc" block with the alias, DBMS, driver, the MASKED connection string, the source key and the source indexes as SUGGESTIONS (none is built; index the landed table yourself). A source key is an ordinary data field. A column with no x64 field refuses the whole schema; leave it out with QUERY. A binary column (BINARY, VARBINARY, LONGVARBINARY) lands as a BLOB field W (DQ-0084 B3b): IMPORT reads its bytes and stores them unchanged, prints the BLOB check line (values, bytes, NULLs, SHA-256), and refuses a binary column into a non-BLOB field or a text column into a BLOB field. A relative schema path goes under SCHEMAS. QUERY comes last: everything after the word QUERY is the statement, so SQL quotes and "identifiers" need no escaping.
//   IMPORT (step C1) never writes a second way: without APPEND it writes <table>.schema.json beside the table (or uses SCHEMA <file>), then runs DDL CREATE DBF X64 <table> FROM it [OVERWRITE] EMIT SIDECARS SEED ODBC <alias> ..., so the rows go through IMPORTSQL FILE ... FORMAT ODBC: every value typed for its field, all-or-nothing, the primary-key policy, memo store. A bare table name lands in DBF. <table>.load.json records the source (ODBC, alias, table or query, DBMS, driver, masked connection string, rows). With APPEND the target is the table open in the current area (USE it first, so its indexes stay current). NULL into a field not declared NULL is stored blank and counted (ruling S-c). A timestamp with a fraction of a second is refused (the house T rule: whole seconds, UTC); CAST it in a QUERY. An empty source table lands as an empty table.
//   CATALOG (scoping doc section 8): saved connections and the import history are x64 tables in the current database's SCHEMAS folder (like SYSRULE), made on first use by DDL CREATE from a schema_json_v1 file written beside them. SYSODBCSRC: CONNECT ... SAVE stores the alias, DSN or DRIVER and its name, the non-secret KEY=value keywords (memo), the CRED target NAME and AUTH ENTRA, only after the connection opened; a change is a supersede chain (old row ACTIVE F, new row ACTIVE T; an identical save writes nothing); ODBC CONNECT <alias> alone reconnects from the live row, through the same gates, and re-checks its keywords as typed ones; FORGET retires it. No password is ever stored. SYSODBCIMP: one appended row per ODBC IMPORT that reached a live connection, OK or REFUSED: when, member, alias, source table or query (memo), target, CREATE or APPEND, rows, columns, the refusal line, the load.json path. Read both with USE, LIST and SQLSEL.
//   Aliases: a letter, then letters, digits or _, at most 30. Connections close on DISCONNECT and when dottalkpp exits.
//
// risk:
//   loads_external_code: CONNECT (the ODBC driver named by DRIVER or the DSN)
//   network_access: CONNECT and later verbs, for server drivers
//   reads_remote_data: TABLES COLUMNS QUERY
//   writes_os_credential_store: CRED SET CRED CLEAR
//   writes_catalog: CONNECT ... SAVE and FORGET write SYSODBCSRC; every IMPORT that reached a connection appends SYSODBCIMP (both in SCHEMAS)
//   mutates_table_data: IMPORT creates (or with APPEND grows) an x64 table; the ODBC source is never written
//   writes_filesystem: SCHEMA (its schema_json_v1 file); IMPORT (the x64 table and its sidecars, <table>.schema.json and <table>.load.json); CONNECT ... SAVE, FORGET and IMPORT (SYSODBCSRC, SYSODBCIMP and their schema files under SCHEMAS, made on first use)
//   personal_data: whatever the source database holds. TABLES, COLUMNS and QUERY print and store nothing. IMPORT saves the rows it reads into the local x64 table named after TO (memo text in its sidecar); they stay on this machine and nothing is written back to the source. SYSODBCIMP keeps the source table or query text and row counts, not the rows; <table>.load.json and the schema file keep the masked connection string; SYSODBCSRC keeps the alias, driver or DSN, the non-secret keywords and the CRED target name, never a password. A password given with CRED SET is kept only in the OS credential store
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

#include "cli/cmd_setpath.hpp"
#include "cli/console_secret.hpp"
#include "cli/external_process_policy.hpp"
#include "cli/odbc_catalog.hpp"
#include "cmd_ddl.hpp"
#include "cmd_importsql.hpp"
#include "import/import_normalize.hpp"
#include "identity/identity_admin.hpp"
#include "odbc_client/odbc_client.hpp"
#include "xbase.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#include <optional>
#include <nlohmann/json.hpp>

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

namespace fs = std::filesystem;
std::string s8(const fs::path& p);
// SYSODBCSRC / SYSODBCIMP live in the current database's SCHEMAS folder, like SYSRULE.
std::string catalog_dir();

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
        << "ODBC -- read other databases through ODBC; land tables as x64 tables (steps C0, C1)\n"
        << "  ODBC USAGE\n"
        << "  ODBC STATUS\n"
        << "  ODBC DRIVERS\n"
        << "  ODBC DSNS\n"
        << "  ODBC CONNECT <alias> DSN <dsn> [<KEY>=<value> ...] [CRED <target>] [AUTH ENTRA] [SAVE]\n"
        << "  ODBC CONNECT <alias> DRIVER <driver> [<KEY>=<value> ...] [CRED <target>] [AUTH ENTRA] [SAVE]\n"
        << "  ODBC CONNECT <alias>            (reconnect from the saved row in SYSODBCSRC)\n"
        << "  ODBC FORGET <alias>             (retire the saved row)\n"
        << "  ODBC DISCONNECT <alias>|ALL\n"
        << "  ODBC TABLES <alias> [[<schema>.]<pattern>]\n"
        << "  ODBC COLUMNS <alias> [<schema>.]<table>\n"
        << "  ODBC QUERY <alias> [LIMIT <n>] <select statement>\n"
        << "  ODBC SCHEMA <alias> <table> TO <schema.json> [OVERWRITE]\n"
        << "  ODBC SCHEMA <alias> TO <schema.json> [OVERWRITE] QUERY <select statement>\n"
        << "  ODBC IMPORT <alias> <table> TO <x64 table> [SCHEMA <file>] [OVERWRITE] [LIMIT <n>]\n"
        << "  ODBC IMPORT <alias> TO <x64 table> [SCHEMA <file>] [OVERWRITE] [LIMIT <n>] QUERY <select statement>\n"
        << "  ODBC IMPORT <alias> <table>|TO ... <open table> APPEND [LIMIT <n>] [QUERY <select>]\n"
        << "  ODBC CRED SET <target> USER <user name>\n"
        << "  ODBC CRED CLEAR <target>\n"
        << "  ODBC CRED LIST\n"
        << "Notes:\n"
        << "  - Read-only: one SELECT / WITH ... SELECT / VALUES per QUERY; INTO, UPDATE, EXEC and the like are refused.\n"
        << "  - Passwords are never typed on a command line: store one with ODBC CRED SET, use it with CRED <target>.\n"
        << "  - Needs the host.shell permission and DOTTALK_ALLOW_HOST_COMMANDS=1; server drivers also\n"
        << "    need DOTTALK_ALLOW_NETWORK=1. USAGE, STATUS and CRED LIST need nothing.\n"
        << "  - Use double quotes around a driver or DSN name with spaces.\n"
        << "  - QUERY comes last on SCHEMA and IMPORT: the rest of the line is the statement.\n"
        << "  - IMPORT goes through DDL CREATE ... SEED ODBC and IMPORTSQL FILE ... FORMAT ODBC;\n"
        << "    the source is never written. Source indexes are suggestions in the schema file.\n";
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
    std::cout << "  read-only      : the source always; IMPORT writes only x64 tables here\n";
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

void connect_parsed(const std::string& alias, const std::string& form, const std::string& name,
                    const std::vector<odbc_client::ConnPair>& pairs, const std::string& cred_target,
                    bool entra, bool save, bool from_saved);

void do_connect(const std::vector<std::string>& t)
{
    // t[0]=CONNECT t[1]=alias t[2]=DSN|DRIVER t[3]=name ...   or   CONNECT <alias> [SAVE] (saved row)
    if (t.size() >= 2 && (t.size() == 2 || (t.size() == 3 && upper(t[2]) == "SAVE"))) {
        const std::string alias = t[1];
        if (!valid_alias(alias)) { say("CONNECT: bad alias " + alias + " (a letter, then letters, digits or _, at most 30)"); return; }
        if (!gates_ok("CONNECT", false)) return;
        dottalk::odbc_catalog::SavedSource s;
        bool found = false;
        std::string err;
        if (!dottalk::odbc_catalog::load_source(catalog_dir(), alias, s, found, err)) { say("CONNECT: " + err); return; }
        if (!found) {
            say("CONNECT: no saved connection named " + alias + " in " + s8(fs::path(catalog_dir()) / "SYSODBCSRC.dbf") +
                " -- ODBC CONNECT " + alias + " DSN <dsn> ... SAVE saves one");
            return;
        }
        std::vector<odbc_client::ConnPair> pairs;
        for (const auto& [k, v] : s.keywords) {
            // A saved row is data: re-check it as CONNECT checks a typed keyword.
            if (odbc_client::is_secret_key(k) || odbc_client::is_persisting_key(k) || upper(k) == "FILEDSN" ||
                upper(k) == "DSN" || upper(k) == "DRIVER") {
                say("CONNECT: refused -- the saved row for " + alias + " carries " + k + "=, which CONNECT never accepts; ODBC FORGET " + alias);
                return;
            }
            pairs.push_back({k, v});
        }
        connect_parsed(alias, s.form, s.name, pairs, s.cred_target, s.entra, false, true);
        return;
    }
    if (t.size() < 4) {
        say("CONNECT: usage ODBC CONNECT <alias> DSN <dsn> ... [SAVE] | ODBC CONNECT <alias> DRIVER <driver> ... [SAVE] | ODBC CONNECT <alias> (saved)");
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
    bool save = false;
    for (std::size_t i = 4; i < t.size(); ++i) {
        const std::string u = upper(t[i]);
        if (u == "SAVE") { save = true; continue; }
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
    connect_parsed(alias, form, name, pairs, cred_target, entra, save, false);
}

void connect_parsed(const std::string& alias, const std::string& form, const std::string& name,
                    const std::vector<odbc_client::ConnPair>& pairs, const std::string& cred_target,
                    bool entra, bool save, bool from_saved)
{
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
    if (from_saved) std::cout << "  from the saved row in " << s8(fs::path(catalog_dir()) / "SYSODBCSRC.dbf") << "\n";
    if (save) {
        dottalk::odbc_catalog::SavedSource s;
        s.alias = alias;
        s.form = form;
        s.name = name;
        for (const auto& p : pairs) s.keywords.emplace_back(p.key, p.value);
        s.cred_target = cred_target;
        s.entra = entra;
        bool changed = false;
        std::string serr;
        DbArea scratch;
        if (!dottalk::odbc_catalog::save_source(scratch, catalog_dir(), s, changed, serr))
            say("CONNECT: connected, but not saved -- " + serr);
        else
            say("CONNECT: " + alias + (changed ? " saved in " : " already saved, unchanged, in ") +
                s8(fs::path(catalog_dir()) / "SYSODBCSRC.dbf") + " (no password is stored; ODBC CONNECT " + alias + " reconnects)");
    }
}

void do_forget(const std::vector<std::string>& t)
{
    if (t.size() != 2) { say("FORGET: usage ODBC FORGET <alias>"); return; }
    if (!valid_alias(t[1])) { say("FORGET: bad alias " + t[1]); return; }
    if (!gates_ok("FORGET", false)) return;
    bool found = false;
    std::string err;
    if (!dottalk::odbc_catalog::forget_source(catalog_dir(), t[1], found, err)) { say("FORGET: " + err); return; }
    say(found ? "FORGET: " + t[1] + " retired in " + s8(fs::path(catalog_dir()) / "SYSODBCSRC.dbf") +
                    " (the row is kept with ACTIVE F; an open connection stays open)"
              : "FORGET: no saved connection named " + t[1]);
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

// --- C1: landing rows as x64 tables (ruling OC-b/OC-g) ------------------------------------
//
// ODBC SCHEMA writes a schema_json_v1 file; ODBC IMPORT is DDL CREATE DBF X64
// ... FROM that file EMIT SIDECARS SEED ODBC, and the rows go through IMPORTSQL
// FILE ... FORMAT ODBC, the one writer (pass one, per-value typing, the
// primary-key policy, all-or-nothing, memo and index upkeep). This file only
// reads; the reader below is what IMPORTSQL calls for FORMAT ODBC.

namespace fs = std::filesystem;
using ojson = nlohmann::ordered_json;

// What to read: a table, or one read-only query; LIMIT n caps the rows.
struct Source {
    bool is_query{false};
    std::string table;   // as written, may be schema.table
    std::string sql;
    std::size_t limit{0};
};

// One token: a "double quoted" run (quotes removed) or a bare word. `rest`
// keeps the original text after it.
std::string next_token(const std::string& text_in, std::string& rest)
{
    const std::string text = text_in;   // `rest` may be the same string as `text_in`
    std::size_t i = 0;
    while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
    if (i < text.size() && text[i] == '"') {
        const std::size_t j = text.find('"', i + 1);
        if (j == std::string::npos) { rest.clear(); return text.substr(i + 1); }
        rest = text.substr(j + 1);
        return text.substr(i + 1, j - i - 1);
    }
    std::size_t j = i;
    while (j < text.size() && !std::isspace(static_cast<unsigned char>(text[j]))) ++j;
    rest = text.substr(j);
    return text.substr(i, j - i);
}

bool all_digits(const std::string& n)
{
    return !n.empty() && n.size() <= 9 &&
           std::all_of(n.begin(), n.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); });
}

// The reader's spec, as IMPORTSQL passes it: [LIMIT <n>] TABLE <t> | [LIMIT <n>] QUERY <select>.
bool parse_spec(const std::string& spec, Source& src, std::string& err)
{
    std::string rest;
    std::string w = upper(next_token(spec, rest));
    if (w == "LIMIT") {
        std::string after;
        const std::string n = next_token(rest, after);
        if (!all_digits(n) || std::stoul(n) == 0) { err = "LIMIT needs a positive number"; return false; }
        src.limit = std::stoul(n);
        rest = after;
        w = upper(next_token(rest, rest));
    }
    if (w == "TABLE") {
        src.table = trim(rest);
        if (src.table.size() >= 2 && src.table.front() == '"' && src.table.back() == '"')
            src.table = src.table.substr(1, src.table.size() - 2);
        if (src.table.empty()) { err = "TABLE needs a name"; return false; }
        return true;
    }
    if (w == "QUERY") {
        src.is_query = true;
        src.sql = trim(rest);
        while (!src.sql.empty() && src.sql.back() == ';') src.sql = trim(src.sql.substr(0, src.sql.size() - 1));
        if (src.sql.empty()) { err = "QUERY needs a select statement"; return false; }
        return true;
    }
    err = "expected TABLE <name> or QUERY <select ...>";
    return false;
}

bool source_sql(Entry& e, const Source& src, std::string& sql, std::string& err)
{
    if (src.is_query) { sql = src.sql; return true; }
    const std::string q = e.conn->quote_identifier(src.table, err);
    if (q.empty()) return false;
    sql = "SELECT * FROM " + q;
    return true;
}

bool plain_identifier(const std::string& s)
{
    if (s.empty() || !(std::isalpha(static_cast<unsigned char>(s[0])) || s[0] == '_')) return false;
    for (char c : s)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_')) return false;
    return true;
}

// The x64 field name for a source column: kept as written when it is a plain
// identifier, else normalized as a CSV header ("Order Date" -> ORDER_DATE),
// the rule DDL SCHEMA FROM SQLITE uses, so IMPORTSQL maps it back by name.
std::string x64_name(const std::string& source)
{
    return plain_identifier(source) ? source : dottalkpp::import::normalize_field_name(source);
}

std::string s8(const fs::path& p)
{
#if defined(_WIN32)
    const auto u = p.u8string();
    return std::string(u.begin(), u.end());
#else
    return p.string();
#endif
}

struct SchemaCol {
    std::string source;
    std::string name;
    std::string type_name;
    int sql_type{0};
    long long size{0};
    int digits{0};
    int nullable{2};
    odbc_client::LandType lt;
};

// Writes the schema file. Prints DDL-style lines; returns false (nothing
// written) on any refusal, naming every problem.
bool write_schema(Entry& e, const Source& src, const fs::path& out, bool overwrite, const std::string& name)
{
    auto refuse = [&](const std::vector<std::string>& problems) {
        say("SCHEMA: REFUSED");
        for (const auto& p : problems) std::cout << "  " << p << "\n";
        std::cout << "  Nothing was written.\n";
        return false;
    };
    std::error_code ec;
    if (fs::exists(out, ec) && !overwrite) return refuse({"output exists (add OVERWRITE): " + s8(out)});

    std::vector<SchemaCol> cols;
    std::vector<std::string> pk;
    std::vector<odbc_client::IndexEntry> idx;
    std::string pk_note, idx_note;
    std::string err;
    if (!src.is_query) {
        std::string schema, table;
        split_schema(src.table, schema, table);
        std::vector<odbc_client::ColumnEntry> v;
        if (!e.conn->columns(schema, table, v, err)) return refuse({err});
        if (v.empty()) return refuse({"no columns found for " + src.table + " in " + e.alias + " (check the name with ODBC TABLES)"});
        for (const auto& c : v)
            cols.push_back({c.name, {}, c.type_name, c.sql_type, c.size, c.digits, c.nullable, {}});
        if (!e.conn->primary_keys(schema, table, pk, err)) { pk.clear(); pk_note = "not reported by the driver"; }
        if (!e.conn->indexes(schema, table, idx, err)) { idx.clear(); idx_note = "not reported by the driver"; }
    } else {
        bool truncated = false;
        const bool ok = e.conn->query(src.sql, 1,
            [&](const std::vector<odbc_client::Column>& cs) {
                for (const auto& c : cs)
                    cols.push_back({c.name, {}, c.type_name, c.sql_type, c.size, c.digits, c.nullable, {}});
            },
            nullptr, truncated, err);
        if (!ok) return refuse({err});
        pk_note = "a query has no key";
        idx_note = "a query has no indexes";
    }

    std::vector<std::string> problems;
    std::map<std::string, std::string> taken;
    for (auto& c : cols) {
        c.name = x64_name(c.source);
        c.lt = odbc_client::land_type(c.sql_type, c.size, c.digits, c.type_name);
        if (!c.lt.ok)
            problems.push_back("column " + c.source + " (" + c.type_name + "): " + c.lt.note +
                               " -- leave it out or CAST it in ODBC IMPORT ... QUERY");
        if (c.name.empty()) problems.push_back("column '" + c.source + "' has no usable field name");
        auto [it, fresh] = taken.emplace(upper(dottalkpp::import::normalize_field_name(c.name)), c.source);
        if (!fresh) problems.push_back("columns '" + it->second + "' and '" + c.source + "' both become field " + c.name);
    }
    if (cols.empty()) problems.push_back("the source has no columns");
    if (!problems.empty()) return refuse(problems);

    ojson doc;
    doc["version"] = "1.0";
    doc["name"] = name;
    doc["encoding"] = "UTF-8";
    doc["date_policy"] = "ISO";
    doc["null_policy"] = "EMPTY_AS_NULL";
    doc["logical_policy"] = "TF";
    ojson fields = ojson::array();
    ojson xcols = ojson::array();
    for (const auto& c : cols) {
        const bool is_pk = std::find(pk.begin(), pk.end(), c.source) != pk.end();
        ojson f;
        f["name"] = c.name;
        f["type"] = std::string(1, c.lt.type);
        if (c.lt.type == 'C' || c.lt.type == 'N') f["length"] = c.lt.len;
        if (c.lt.type == 'N') f["decimals"] = c.lt.dec;
        const bool required = c.nullable == 0 || is_pk;
        f["required"] = required;
        if (!required) f["nullable"] = true;
        f["source_name"] = c.source;
        fields.push_back(std::move(f));
        ojson xc;
        xc["name"] = c.source;
        xc["type_name"] = c.type_name;
        xc["sql_type"] = c.sql_type;
        xc["size"] = c.size;
        xc["digits"] = c.digits;
        xc["nullable"] = c.nullable == 1 ? "yes" : c.nullable == 0 ? "no" : "unknown";
        if (!c.lt.note.empty()) xc["note"] = c.lt.note;
        xcols.push_back(std::move(xc));
    }
    doc["fields"] = fields;
    ojson xo;
    xo["alias"] = e.alias;
    xo["dbms"] = trim(e.conn->dbms_name() + " " + e.conn->dbms_version());
    xo["driver"] = e.driver_label;
    xo["driver_file"] = trim(e.conn->driver_name() + " " + e.conn->driver_version());
    xo["connection"] = e.shown_conn;   // masked (ruling OC-e)
    if (src.is_query) xo["query"] = src.sql; else xo["table"] = src.table;
    if (pk_note.empty()) xo["primary_key"] = pk; else xo["primary_key_note"] = pk_note;
    // Source indexes are suggestions, never built (scoping doc section 4):
    // run INDEX/CDX on the landed table if they are wanted.
    if (idx_note.empty()) {
        ojson ix = ojson::array();
        for (const auto& i : idx) {
            ojson cn = ojson::array();
            for (const auto& c : i.columns) cn.push_back(x64_name(c));
            ix.push_back({{"name", i.name}, {"unique", i.unique}, {"columns", cn}});
        }
        xo["indexes_suggested"] = ix;
    } else {
        xo["indexes_note"] = idx_note;
    }
    xo["columns"] = xcols;
    doc["x-odbc"] = xo;

    if (!out.parent_path().empty()) fs::create_directories(out.parent_path(), ec);
    fs::path side = out;
    side += ".partial";
    {
        std::ofstream f(side, std::ios::binary | std::ios::trunc);
        if (!f) return refuse({"cannot write " + s8(side)});
        f << doc.dump(2) << "\n";
        if (!f.good()) return refuse({"write failed: " + s8(side)});
    }
    fs::rename(side, out, ec);
    if (ec) {
        fs::remove(out, ec);
        fs::rename(side, out, ec);
        if (ec) return refuse({"cannot rename into place: " + s8(out) + " (" + ec.message() + ")"});
    }

    say("SCHEMA: OK");
    std::cout << "  source  = " << (src.is_query ? "query" : "table " + src.table) << " in " << e.alias << "\n";
    std::cout << "  fields  = " << fields.size() << "\n";
    for (const auto& c : cols) {
        std::cout << "    " << c.name << " " << c.lt.text() << "  <- " << c.source << " " << c.type_name;
        if (!c.lt.note.empty()) std::cout << "  (" << c.lt.note << ")";
        std::cout << "\n";
    }
    std::cout << "  key     = " << (pk_note.empty() ? (pk.empty() ? std::string("none") : [&] {
                                       std::string k; for (const auto& x : pk) k += (k.empty() ? "" : ", ") + x; return k; }())
                                                    : pk_note)
              << (pk.empty() ? "" : "  (kept as ordinary data fields)") << "\n";
    std::cout << "  indexes = " << (idx_note.empty() ? std::to_string(idx.size()) + " suggested, none built" : idx_note) << "\n";
    std::cout << "  written = " << s8(out) << "\n";
    return true;
}

// Relative schema paths go under SCHEMAS (the DDL rule); a bare table under DBF.
fs::path schemas_dir() { return dottalk::paths::get_slot(dottalk::paths::Slot::SCHEMAS); }
std::string catalog_dir() { return schemas_dir().string(); }
fs::path dbf_dir() { return dottalk::paths::get_slot(dottalk::paths::Slot::DBF); }

std::string quoted_path(const fs::path& p)
{
    const std::string t = s8(p);
    return t.find(' ') == std::string::npos ? t : "\"" + t + "\"";
}

// Splits "... QUERY <select>" off the end: the select is everything after the
// first QUERY word outside double quotes.
bool split_query_tail(const std::string& text, std::string& head, std::string& sql)
{
    bool in_q = false;
    for (std::size_t i = 0; i + 5 <= text.size(); ++i) {
        if (text[i] == '"') { in_q = !in_q; continue; }
        if (in_q) continue;
        if ((i == 0 || std::isspace(static_cast<unsigned char>(text[i - 1]))) && upper(text.substr(i, 5)) == "QUERY" &&
            (i + 5 == text.size() || std::isspace(static_cast<unsigned char>(text[i + 5])))) {
            head = text.substr(0, i);
            sql = trim(text.substr(i + 5));
            return true;
        }
    }
    head = text;
    sql.clear();
    return false;
}

void do_schema(const std::string& after_verb)
{
    const char* usage = "SCHEMA: usage ODBC SCHEMA <alias> <table> TO <schema.json> [OVERWRITE]\n"
                        "                 ODBC SCHEMA <alias> TO <schema.json> [OVERWRITE] QUERY <select ...>";
    std::string head, sql;
    const bool has_query = split_query_tail(after_verb, head, sql);
    std::string rest;
    const std::string alias = next_token(head, rest);
    if (alias.empty()) { say(usage); return; }
    Source src;
    std::string w = next_token(rest, rest);
    if (upper(w) != "TO") {
        if (has_query) { say(usage); return; }
        src.table = w;
        w = next_token(rest, rest);
    } else if (!has_query) { say(usage); return; }
    if (has_query) { src.is_query = true; src.sql = sql; if (sql.empty()) { say(usage); return; } }
    if (upper(w) != "TO" || (src.table.empty() && !src.is_query)) { say(usage); return; }
    const std::string out_raw = next_token(rest, rest);
    if (out_raw.empty()) { say(usage); return; }
    bool overwrite = false;
    for (std::string t = next_token(rest, rest); !t.empty(); t = next_token(rest, rest)) {
        if (upper(t) == "OVERWRITE") { overwrite = true; continue; }
        say("SCHEMA: unexpected '" + t + "'");
        say(usage);
        return;
    }
    while (!src.sql.empty() && src.sql.back() == ';') src.sql = trim(src.sql.substr(0, src.sql.size() - 1));
    if (!gates_ok("SCHEMA", false)) return;
    Entry* e = find_conn(alias, "SCHEMA");
    if (!e) return;
    if (e->network && !gates_ok("SCHEMA", true)) return;
    fs::path out(out_raw);
    if (out.is_relative()) out = schemas_dir() / out;
    const std::string name = src.is_query ? x64_name(fs::path(out_raw).stem().stem().string())
                                          : x64_name(src.table.substr(src.table.rfind('.') == std::string::npos ? 0 : src.table.rfind('.') + 1));
    (void)write_schema(*e, src, out, overwrite, name);
}

// Copies what std::cout prints during one import, so the history row can keep
// the line that explains a refusal. It still prints everything as before.
struct CoutTee : std::streambuf {
    std::streambuf* orig;
    std::string text;
    explicit CoutTee() : orig(std::cout.rdbuf()) { std::cout.rdbuf(this); }
    ~CoutTee() override { std::cout.rdbuf(orig); }
    int overflow(int c) override
    {
        if (c == EOF) return 0;
        text.push_back(static_cast<char>(c));
        return orig->sputc(static_cast<char>(c));
    }
    std::streamsize xsputn(const char* s, std::streamsize n) override
    {
        text.append(s, static_cast<std::size_t>(n));
        return orig->sputn(s, n);
    }
    int sync() override { return orig->pubsync(); }
    // The first line that names the trouble, else the last ODBC IMPORT line.
    std::string reason() const
    {
        std::istringstream in(text);
        std::string line, last;
        static const char* keys[] = {"refused", "Refused", "REFUSED", "error", "ERROR", "failed", "not found", "exists --"};
        while (std::getline(in, line)) {
            const std::string t = trim(line);
            if (t.empty()) continue;
            for (const char* k : keys)
                if (t.find(k) != std::string::npos && t.find("IMPORT: FAILED") == std::string::npos) return t;
            last = t;
        }
        return last;
    }
};

void do_import_on(DbArea& area, Entry* e, const std::string& alias_in, Source src,
                  const std::string& target_raw, const std::string& schema_raw, bool append, bool overwrite,
                  dottalk::odbc_catalog::ImportRecord& rec);

void do_import(DbArea& area, const std::string& after_verb)
{
    const char* usage =
        "IMPORT: usage ODBC IMPORT <alias> <table> TO <x64 table> [SCHEMA <file>] [APPEND] [OVERWRITE] [LIMIT <n>]\n"
        "                 ODBC IMPORT <alias> TO <x64 table> [SCHEMA <file>] [APPEND] [OVERWRITE] [LIMIT <n>] QUERY <select ...>";
    std::string head, sql;
    const bool has_query = split_query_tail(after_verb, head, sql);
    std::string rest;
    const std::string alias = next_token(head, rest);
    if (alias.empty()) { say(usage); return; }
    Source src;
    std::string w = next_token(rest, rest);
    if (upper(w) != "TO") {
        if (has_query) { say(usage); return; }
        src.table = w;
        w = next_token(rest, rest);
    } else if (!has_query) { say(usage); return; }
    if (has_query) { src.is_query = true; src.sql = sql; if (sql.empty()) { say(usage); return; } }
    while (!src.sql.empty() && src.sql.back() == ';') src.sql = trim(src.sql.substr(0, src.sql.size() - 1));
    if (upper(w) != "TO") { say(usage); return; }
    const std::string target_raw = next_token(rest, rest);
    if (target_raw.empty()) { say(usage); return; }
    std::string schema_raw;
    bool append = false, overwrite = false;
    for (std::string t = next_token(rest, rest); !t.empty(); t = next_token(rest, rest)) {
        const std::string u = upper(t);
        if (u == "APPEND") { append = true; continue; }
        if (u == "OVERWRITE") { overwrite = true; continue; }
        if (u == "SCHEMA") { schema_raw = next_token(rest, rest); if (schema_raw.empty()) { say(usage); return; } continue; }
        if (u == "LIMIT") {
            const std::string n = next_token(rest, rest);
            if (!all_digits(n) || std::stoul(n) == 0) { say("IMPORT: LIMIT needs a positive number"); return; }
            src.limit = std::stoul(n);
            continue;
        }
        say("IMPORT: unexpected '" + t + "'");
        say(usage);
        return;
    }
    if (append && (overwrite || !schema_raw.empty())) { say("IMPORT: APPEND loads into the open table as it is; leave out OVERWRITE and SCHEMA"); return; }
    if (!gates_ok("IMPORT", false)) return;
    Entry* e = find_conn(alias, "IMPORT");
    if (!e) return;
    if (e->network && !gates_ok("IMPORT", true)) return;

    // From here on the import reached a live connection: it is recorded in
    // SYSODBCIMP whether it lands or is refused (scoping doc section 8).
    dottalk::odbc_catalog::ImportRecord rec;
    rec.alias = e->alias;
    rec.source_table = src.is_query ? std::string() : src.table;
    rec.query = src.is_query ? src.sql : std::string();
    rec.mode = append ? "APPEND" : "CREATE";
    {
        CoutTee tee;
        do_import_on(area, e, alias, src, target_raw, schema_raw, append, overwrite, rec);
        if (!rec.ok) rec.message = tee.reason();
    }
    std::string cerr_text;
    DbArea scratch;
    if (!dottalk::odbc_catalog::record_import(scratch, catalog_dir(), rec, cerr_text))
        say("IMPORT: not recorded in SYSODBCIMP -- " + cerr_text);
}

void do_import_on(DbArea& area, Entry* e, const std::string& /*alias_in*/, Source src,
                  const std::string& target_raw, const std::string& schema_raw, bool append, bool overwrite,
                  dottalk::odbc_catalog::ImportRecord& rec)
{
    std::error_code ec;
    const std::string spec = (src.limit ? "LIMIT " + std::to_string(src.limit) + " " : std::string()) +
                             (src.is_query ? "QUERY " + src.sql : "TABLE " + src.table);

    if (append) {
        // Into the table open in the current area, as IMPORTSQL FILE requires:
        // USE attached its indexes and memo store, so they are kept up to date.
        const std::uint64_t before = area.isOpen() ? area.recCount64() : 0;
        rec.target = area.isOpen() ? area.filename() : target_raw;
        std::istringstream args("FILE " + e->alias + " TO " + fs::path(target_raw).stem().string() + " FORMAT ODBC " + spec);
        cmd_IMPORTSQL(area, args);
        rec.ok = importsql_last_file_ok();
        if (area.isOpen()) {
            rec.columns = static_cast<int>(area.fields().size());
            if (rec.ok) rec.rows = area.recCount64() - before;
        }
        say(std::string("IMPORT: ") + (rec.ok ? "OK (appended)" : "FAILED -- see the IMPORT lines above; nothing was appended"));
        return;
    }

    fs::path target(target_raw);
    if (target.extension().empty()) target += ".dbf";
    if (target.is_relative()) target = dbf_dir() / target;
    rec.target = s8(target);
    if (fs::exists(target, ec) && !overwrite) {
        say("IMPORT: " + s8(target) + " exists -- add OVERWRITE to replace it, or USE it and add APPEND");
        return;
    }
    fs::path schema;
    if (!schema_raw.empty()) {
        schema = fs::path(schema_raw);
        if (schema.is_relative()) {
            const fs::path a = schemas_dir() / schema;
            schema = fs::exists(a, ec) ? a : fs::current_path() / schema;
        }
        if (!fs::exists(schema, ec)) { say("IMPORT: schema file not found: " + s8(schema)); return; }
    } else {
        // The schema is written beside the table, so the landed shape always
        // has a file that can be edited and re-run (ruling OC-g).
        schema = target;
        schema.replace_extension(".schema.json");
        const std::string name = target.stem().string();
        if (!write_schema(*e, src, schema, overwrite, name)) return;
    }
    std::istringstream args("CREATE DBF X64 " + quoted_path(target) + " FROM " + quoted_path(schema) +
                            (overwrite ? " OVERWRITE" : "") + " EMIT SIDECARS SEED ODBC " + e->alias + " " + spec);
    cmd_DDL(area, args);
    const bool landed = importsql_last_file_ok() && fs::exists(target, ec);
    rec.ok = landed;
    if (landed) {
        fs::path lj = target;
        lj.replace_extension(".load.json");
        if (fs::exists(lj, ec)) rec.load_json = s8(lj);
        DbArea probe;
        try {
            probe.open(target.string());
            if (probe.isOpen()) {
                rec.columns = static_cast<int>(probe.fields().size());
                rec.rows = probe.recCount64();
                probe.close();
            }
        } catch (...) {}
    }
    say(std::string("IMPORT: ") + (landed ? "OK -- " + s8(target) + " (schema " + s8(schema) + ")"
                                          : "FAILED -- see the DDL and IMPORT lines above; the new table was removed"));
}

// --- the FORMAT ODBC reader IMPORTSQL calls -------------------------------------------------

// "0x00FF..." (odbc_client get_cell's binary form) -> raw bytes.
bool hex_to_bytes(const std::string& t, std::string& out)
{
    out.clear();
    if (t.size() < 2 || t[0] != '0' || (t[1] != 'x' && t[1] != 'X') || (t.size() % 2) != 0) return false;
    auto nib = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
        if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
        return -1;
    };
    out.reserve((t.size() - 2) / 2);
    for (std::size_t i = 2; i + 1 < t.size(); i += 2) {
        const int hi = nib(t[i]), lo = nib(t[i + 1]);
        if (hi < 0 || lo < 0) return false;
        out.push_back(static_cast<char>((hi << 4) | lo));
    }
    return true;
}

bool import_reader(const std::string& alias, const std::string& spec, importsql_ext::Rows& out, std::string& err)
{
    Source src;
    if (!parse_spec(spec, src, err)) { err = "FORMAT ODBC: " + err; return false; }
    auto& m = connections();
    auto it = m.find(upper(alias));
    if (it == m.end()) { err = "no ODBC connection named " + alias + " (ODBC CONNECT " + alias + " ... first)"; return false; }
    Entry& e = it->second;
    if (!gates_ok("IMPORT", e.network)) { err = "refused by the ODBC gates (the line above says why)"; return false; }
    std::string sql;
    if (!source_sql(e, src, sql, err)) return false;
    std::vector<odbc_client::Column> cols;
    std::string bad;
    bool truncated = false;
    out.columns.clear();
    out.rows.clear();
    out.binary.clear();
    const bool ok = e.conn->query(sql, src.limit,
        [&](const std::vector<odbc_client::Column>& cs) {
            cols = cs;
            for (const auto& c : cs) {
                out.columns.push_back(c.name);
                // BINARY, VARBINARY, LONGVARBINARY: the bytes go to a BLOB field (DQ-0084 B3b).
                out.binary.push_back(c.sql_type == -2 || c.sql_type == -3 || c.sql_type == -4);
            }
        },
        [&](const odbc_client::Row& r) {
            if (!bad.empty()) return;
            std::vector<std::optional<std::string>> cells;
            cells.reserve(r.size());
            for (std::size_t i = 0; i < r.size(); ++i) {
                const auto& c = r[i];
                if (c.null) { cells.emplace_back(); continue; }
                if (i < out.binary.size() && out.binary[i]) {
                    // The client reads binary as 0x-hex text (QUERY prints it so); back to bytes.
                    std::string bytes;
                    if (!hex_to_bytes(c.text, bytes)) {
                        bad = "row " + std::to_string(out.rows.size() + 1) + ", column " + cols[i].name +
                              ": the driver's binary value could not be read";
                        return;
                    }
                    cells.emplace_back(std::move(bytes));
                } else {
                    cells.emplace_back(c.text);
                }
            }
            out.rows.push_back(std::move(cells));
        },
        truncated, err);
    if (!ok) return false;
    if (!bad.empty()) { err = bad; return false; }
    std::cout << "  ODBC rows read: " << out.rows.size() << " from " << e.alias
              << (truncated ? " (LIMIT " + std::to_string(src.limit) + "; more were waiting)" : std::string()) << "\n";
    return true;
}

std::vector<std::pair<std::string, std::string>> import_describer(const std::string& alias)
{
    auto& m = connections();
    auto it = m.find(upper(alias));
    if (it == m.end()) return {};
    const Entry& e = it->second;
    return {{"dbms", trim(e.conn->dbms_name() + " " + e.conn->dbms_version())},
            {"driver", e.driver_label},
            {"driver_file", trim(e.conn->driver_name() + " " + e.conn->driver_version())},
            {"connection", e.shown_conn},
            {"network", e.network ? "yes" : "no"}};
}

// Plugged in when this file is linked (the EXTERNAL component).
struct RegisterFormat {
    RegisterFormat() { importsql_ext::register_format("ODBC", &import_reader, &import_describer); }
} g_register_format;

} // namespace

void cmd_ODBC(DbArea& area, std::istringstream& S)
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
    if (verb == "FORGET") { do_forget(t); return; }
    if (verb == "TABLES") { do_tables(t); return; }
    if (verb == "COLUMNS") { do_columns(t); return; }
    if (verb == "QUERY") { do_query(after_verb); return; }
    if (verb == "CRED") { do_cred(t); return; }
    if (verb == "SCHEMA") { do_schema(after_verb); return; }
    if (verb == "IMPORT") { do_import(area, after_verb); return; }
    say("unknown subcommand " + verb + " -- see ODBC USAGE");
}
