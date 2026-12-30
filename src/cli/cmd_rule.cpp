// @dottalk.file v1
// subsystem: cli
// layer: command
// owns:
// project: project.x64base.runtime
// lane: AIF-184
// owner: member.derald
// status: supported

// cmd_rule.cpp
// DotTalk++ RULE command: inspect and author per-database field rules.
//
// AIF-184 (2026-12-08). A database is a folder that owns a `schemas/` folder;
// its rules live in <db>/schemas/SYSRULE.dbf and SYSRULEBIND.dbf (x64 tables),
// seeded from and exported to rules.meta + tables/*.rules. Reading and
// resolution: rule_catalog.hpp. Writing: rule_catalog_write.hpp. Design and
// rulings: docs/maintenance/FIELD_RULES_PER_DATABASE_SCOPING_V1.md.
//
// Every authoring verb targets ONE database: the one named by IN <dir> (the
// database folder or its schemas folder), else the current table's own.

// @dottalk.usage v1
// owner: DOT|RULE
// command: RULE
// category: validation
// status: supported
// noargs: report
// effect: mixed
// mutates: rule-catalog filesystem
// usage-access: RULE USAGE
// summary:
//   Inspect, author and move per-database field rules: named rules
//   (SYSRULE) and table.field bindings with value overrides (SYSRULEBIND).
//
// usage:
//   RULE
//   RULE USAGE
//   RULE STATUS
//   RULE SHOW <field|ALL>
//   RULE LIST
//   RULE PATHS
//   RULE IMPORT [IN <dir>]
//   RULE EXPORT [TO <dir>] [IN <dir>] [CONFIRM]
//   RULE DEFINE <name> [MIN v] [MAX v] [ENUM a,b,c] [PATTERN re] [DEFAULT v] [REQUIRED ON|OFF] [DESCR "text"] [NOCHECK] [IN <dir>] [MESSAGE text]
//   RULE DROP <name> [IN <dir>]
//   RULE BIND [<table>.]<field> [TO <name>] [MIN v] [MAX v] [ENUM a,b,c] [PATTERN re] [DEFAULT v] [REQUIRED ON|OFF|-] [NOCHECK] [IN <dir>] [MESSAGE text]
//   RULE UNBIND [<table>.]<field> [IN <dir>]
//
// examples:
//   RULE STATUS
//   RULE SHOW AGE
//   RULE IMPORT
//   RULE DEFINE AGE_RANGE MIN 16 MAX 120 MESSAGE AGE must be 16 to 120
//   RULE BIND STUDENTS.AGE TO AGE_RANGE MIN 18
//   RULE BIND AGE MAX -
//   RULE BIND ORDERS.TERMS DEFAULT "NET 30" REQUIRED ON
//   RULE UNBIND STUDENTS.AGE
//   RULE EXPORT TO tmp/rules_out
//
// notes:
//   RULE with no arguments reports rule status. RULE USAGE needs no open table.
//   MESSAGE takes the rest of the line, so it comes last.
//   On BIND an override value of - clears that limit; a value left out inherits
//   it from the rule. A bound rule name is looked up in this database, then in
//   each database the folder sits inside (inheritance runs downward only).
//   DEFAULT is a plain value, DATE() for today in a date field, or DATETIME()
//   for now in a date-time field. On BIND it is that table's own default. It
//   must fit the field, or the command is refused.
//   Making a field REQUIRED is refused while rows of the table are blank or
//   NULL in it, and the rows are listed; NOCHECK binds it anyway, for new rows.
//   VALIDATE RULES lists the rows that break a rule.
//   IMPORT and every authoring verb create the catalog on first use; from then
//   on the catalog is the database's only rule source and the text files are a
//   seed and an export format. A change never edits a row: the old version is
//   kept with ACTIVE = F.
//
// risk:
//   reads_rule_files: yes except usage
//   mutates_rule_catalog: IMPORT DEFINE DROP BIND UNBIND
//   writes_files: EXPORT (refuses to replace without CONFIRM)
//   mutates_table_data: no
//
// related:
//   VALIDATE
//   WHERE
//

#include "cli/field_constraints.hpp"
#include "cli/rule_catalog.hpp"
#include "cli/rule_catalog_write.hpp"
#include "cli/rule_declare.hpp"
#include "xbase.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace rules = dottalk::constraints::rules;

namespace {

std::string trim_copy(std::string s)
{
    std::size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    std::size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string up_copy(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

bool file_exists(const fs::path& p)
{
    return rules::rule_file_exists(p.string());   // VFS-aware (P3)
}

int find_field1(const xbase::DbArea& A, const std::string& name)
{
    const std::string wanted = up_copy(trim_copy(name));
    const auto& fields = A.fields();
    for (int i = 0; i < static_cast<int>(fields.size()); ++i) {
        if (up_copy(fields[static_cast<std::size_t>(i)].name) == wanted) return i + 1;
    }
    return -1;
}

const char* kind_name(rules::SourceKind k)
{
    switch (k) {
        case rules::SourceKind::Catalog: return "CATALOG";
        case rules::SourceKind::Text:    return "FILE";
        default:                         return "none";
    }
}

// ---- argument scanning ------------------------------------------------------

// The rest of the line, split on blanks; "double quoted" text is one token.
// MESSAGE keeps the raw remainder of the line, so it is captured separately.
struct Args {
    std::vector<std::string> toks;
    std::optional<std::string> message;
};

Args scan_args(std::istringstream& S)
{
    Args out;
    std::string rest;
    std::getline(S, rest);
    std::size_t i = 0;
    while (i < rest.size()) {
        while (i < rest.size() && std::isspace(static_cast<unsigned char>(rest[i]))) ++i;
        if (i >= rest.size()) break;
        if (rest[i] == '"') {
            const std::size_t end = rest.find('"', i + 1);
            const std::size_t stop = end == std::string::npos ? rest.size() : end;
            out.toks.push_back(rest.substr(i + 1, stop - i - 1));
            i = end == std::string::npos ? rest.size() : end + 1;
            continue;
        }
        std::size_t j = i;
        while (j < rest.size() && !std::isspace(static_cast<unsigned char>(rest[j]))) ++j;
        const std::string tok = rest.substr(i, j - i);
        if (up_copy(tok) == "MESSAGE") {
            std::string m = trim_copy(rest.substr(j));
            if (m.size() >= 2 && m.front() == '"' && m.back() == '"') m = m.substr(1, m.size() - 2);
            out.message = m;
            break;
        }
        out.toks.push_back(tok);
        i = j;
    }
    return out;
}

// Pull "KEY value" out of toks (case-insensitive key). Returns the value.
std::optional<std::string> take(std::vector<std::string>& toks, const char* key)
{
    for (std::size_t i = 0; i < toks.size(); ++i) {
        if (up_copy(toks[i]) != key) continue;
        if (i + 1 >= toks.size()) return std::string();
        std::string v = toks[i + 1];
        toks.erase(toks.begin() + static_cast<std::ptrdiff_t>(i), toks.begin() + static_cast<std::ptrdiff_t>(i) + 2);
        return v;
    }
    return std::nullopt;
}

bool take_flag(std::vector<std::string>& toks, const char* key)
{
    for (std::size_t i = 0; i < toks.size(); ++i) {
        if (up_copy(toks[i]) == key) {
            toks.erase(toks.begin() + static_cast<std::ptrdiff_t>(i));
            return true;
        }
    }
    return false;
}

std::optional<std::string> norm_required(const std::string& v)
{
    const std::string u = up_copy(v);
    if (u == "-") return std::string("-");
    if (u == "ON" || u == "YES" || u == "TRUE" || u == "T" || u == "1") return std::string("T");
    if (u == "OFF" || u == "NO" || u == "FALSE" || u == "F" || u == "0") return std::string("F");
    return std::nullopt;
}

// The database a verb targets: IN <dir> (a database folder or its schemas
// folder), else the current table's own. Empty plus a message when neither.
std::string target_schemas(const xbase::DbArea& A, std::vector<std::string>& toks,
                           const char* verb, std::string& err)
{
    if (auto in = take(toks, "IN")) {
        fs::path p(*in);
        std::error_code ec;
        if (p.is_relative()) p = fs::absolute(p, ec);
        for (const char* name : {"SCHEMAS", "schemas"}) {
            if (fs::is_directory(p / name, ec)) return (p / name).string();
        }
        const std::string leaf = up_copy(p.filename().string());
        if (leaf == "SCHEMAS" && fs::is_directory(p, ec)) return p.string();
        err = std::string("RULE ") + verb + ": no schemas folder in or at " + p.string();
        return {};
    }
    if (!A.isOpen()) {
        err = std::string("RULE ") + verb + ": no table open; USE one or name a database with IN <dir>";
        return {};
    }
    const auto chain = rules::schemas_chain_for_area(A);
    if (chain.empty()) {
        err = std::string("RULE ") + verb + ": " + rules::table_name_for_area(A) +
              " is in no database (no schemas folder above " + A.dbfDir() + ")";
        return {};
    }
    return chain.front();
}

void print_notes(const std::vector<std::string>& notes)
{
    for (const auto& n : notes) std::cout << "  NOTE: " << n << "\n";
}

// First authoring on a TEXT database brings the text in first, so creating the
// catalog does not silently drop the rules and bindings the files held (R-c:
// once the catalog exists it is the only source).
bool seed_from_text_if_needed(const std::string& dir, const char* verb)
{
    if (rules::load_database(dir)->kind != rules::SourceKind::Text) return true;
    rules::write::Report rep;
    std::string err;
    if (!rules::write::import_text(dir, rep, err)) { std::cout << err << "\n"; return false; }
    print_notes(rep.notes);
    std::cout << "RULE " << verb << ": imported this database's text rules first ("
              << rep.rules_written << " rule(s), " << rep.bindings_written << " binding(s))\n";
    return true;
}

// ---- report verbs -----------------------------------------------------------

std::string summarize(const dottalk::constraints::FieldConstraint& c)
{
    std::ostringstream out;
    const char* sep = "";
    auto part = [&](const std::string& s) { out << sep << s; sep = "; "; };
    if (c.required) part("REQUIRED");
    if (c.min_value) part("MIN " + *c.min_value);
    if (c.max_value) part("MAX " + *c.max_value);
    if (!c.enum_values.empty()) {
        std::string e = "ENUM ";
        for (std::size_t i = 0; i < c.enum_values.size(); ++i) e += (i ? "," : "") + c.enum_values[i];
        part(e);
    }
    if (c.pattern) part("PATTERN " + *c.pattern);
    if (c.primary) part("PRIMARY");
    if (c.autoinc) part("AUTOINC");
    if (c.unique) part("UNIQUE");
    if (c.default_value) part("DEFAULT " + *c.default_value);
    const std::string s = out.str();
    return s.empty() ? "(constraint has no active checks)" : s;
}

void print_detail(const dottalk::constraints::FieldConstraint& c)
{
    if (c.required) std::cout << "  REQUIRED: yes\n";
    if (c.min_value) std::cout << "  MIN     : " << *c.min_value << "\n";
    if (c.max_value) std::cout << "  MAX     : " << *c.max_value << "\n";
    if (!c.enum_values.empty()) {
        std::cout << "  ENUM    : ";
        for (std::size_t i = 0; i < c.enum_values.size(); ++i) std::cout << (i ? "," : "") << c.enum_values[i];
        std::cout << "\n";
    }
    if (c.pattern) std::cout << "  PATTERN : " << *c.pattern << "\n";
    if (c.primary) std::cout << "  PRIMARY : yes\n";
    if (c.autoinc) std::cout << "  AUTOINC : yes\n";
    if (c.unique) std::cout << "  UNIQUE  : yes\n";
    if (c.default_value) std::cout << "  DEFAULT : " << *c.default_value << "\n";
    if (!c.message.empty()) std::cout << "  MESSAGE : " << c.message << "\n";
}

// Where a field's effective constraint comes from, in RULE SHOW's words.
std::string source_of(const xbase::DbArea& A, int field1, std::optional<rules::Resolved>& res)
{
    res = rules::resolve_field(A, field1);
    if (res) return res->source + (res->overridden ? " (overridden)" : "");
    const auto c = dottalk::constraints::constraint_for_field(A, field1);
    if (!c) return "none";
    if (c->primary && !c->min_value && !c->max_value && c->enum_values.empty() && !c->pattern)
        return "PRIMARY";
    return "BOOTSTRAP";
}

void print_usage()
{
    std::cout
        << "Usage:\n"
        << "  RULE | RULE STATUS | RULE SHOW <field|ALL> | RULE LIST | RULE PATHS\n"
        << "  RULE IMPORT [IN <dir>]\n"
        << "  RULE EXPORT [TO <dir>] [IN <dir>] [CONFIRM]\n"
        << "  RULE DEFINE <name> [MIN v] [MAX v] [ENUM a,b,c] [PATTERN re] [DEFAULT v]\n"
        << "              [REQUIRED ON|OFF] [DESCR \"text\"] [NOCHECK] [IN <dir>] [MESSAGE text]\n"
        << "  RULE DROP <name> [IN <dir>]\n"
        << "  RULE BIND [<table>.]<field> [TO <name>] [MIN v] [MAX v] [ENUM a,b,c]\n"
        << "            [PATTERN re] [DEFAULT v] [REQUIRED ON|OFF|-] [NOCHECK] [IN <dir>] [MESSAGE text]\n"
        << "  RULE UNBIND [<table>.]<field> [IN <dir>]\n"
        << "Notes:\n"
        << "  - A database is a folder with a schemas folder; IN <dir> names one,\n"
        << "    otherwise the current table's own database is used.\n"
        << "  - On BIND, - clears a limit; a value left out inherits it from the rule.\n"
        << "  - DEFAULT is a plain value, DATE() (today) or DATETIME() (now); it must fit the field.\n"
        << "  - REQUIRED is refused while rows are blank in the field; NOCHECK binds it anyway.\n"
        << "    VALIDATE RULES lists the rows that break a rule.\n"
        << "  - MESSAGE takes the rest of the line, so it comes last.\n";
}

void rule_paths(xbase::DbArea& A)
{
    if (!A.isOpen()) { std::cout << "RULE PATHS: no file open\n"; return; }
    const auto chain = rules::schemas_chain_for_area(A);
    std::cout << "RULE paths for " << rules::table_name_for_area(A) << ":\n";
    if (chain.empty()) {
        std::cout << "  (no schemas folder above " << A.dbfDir() << ")\n";
        return;
    }
    for (std::size_t i = 0; i < chain.size(); ++i) {
        const auto db = rules::load_database(chain[i]);
        std::cout << "  " << (i == 0 ? "own   " : "parent") << " : " << chain[i]
                  << "  [" << kind_name(db->kind) << "]\n";
    }
    const fs::path own(chain.front());
    std::cout << "  Catalog : " << (own / "SYSRULEBIND.dbf").string()
              << (file_exists(own / "SYSRULEBIND.dbf") ? "  [found]" : "  [missing]") << "\n";
    std::cout << "  Text    : " << rules::table_rules_path_for_area(A)
              << (file_exists(rules::table_rules_path_for_area(A)) ? "  [found]" : "  [missing]") << "\n";
}

void rule_list(xbase::DbArea& A)
{
    if (!A.isOpen()) { std::cout << "RULE LIST: no file open\n"; return; }
    const auto chain = rules::schemas_chain_for_area(A);
    bool any = false;
    std::vector<std::string> seen;
    for (std::size_t i = 0; i < chain.size(); ++i) {
        const auto db = rules::load_database(chain[i]);
        if (db->rules.empty()) continue;
        std::cout << "RULE " << (i == 0 ? "own" : "inherited") << " [" << kind_name(db->kind) << "] "
                  << chain[i] << "\n";
        for (const auto& [name, r] : db->rules) {
            const bool shadowed = std::find(seen.begin(), seen.end(), name) != seen.end();
            std::cout << "  " << name << (shadowed ? "  (shadowed)" : "") << "\n";
            seen.push_back(name);
            any = true;
        }
    }
    if (!any) std::cout << "RULE LIST: no rules defined for " << rules::table_name_for_area(A) << "\n";
}

void rule_show_one(xbase::DbArea& A, int field1)
{
    const auto& f = A.fields().at(static_cast<std::size_t>(field1 - 1));
    std::optional<rules::Resolved> res;
    const std::string src = source_of(A, field1, res);
    const auto c = dottalk::constraints::constraint_for_field(A, field1);

    std::cout << f.name << " :\n";
    std::cout << "  RULE    : " << ((res && !res->rule.empty()) ? res->rule : "(none)") << "\n";
    std::cout << "  SOURCE  : " << src << "\n";
    if (res && !res->defined_in.empty()) std::cout << "  DEFINED : " << res->defined_in << "\n";
    if (!c) { std::cout << "  STATUS  : no resolved constraint\n"; return; }
    std::cout << "  STATUS  : resolved\n";
    print_detail(*c);
}

void rule_show(xbase::DbArea& A, std::istringstream& S)
{
    if (!A.isOpen()) { std::cout << "RULE SHOW: no file open\n"; return; }
    std::string target;
    S >> target;
    if (target.empty()) { std::cout << "Usage: RULE SHOW <field|ALL>\n"; return; }
    if (up_copy(target) == "ALL") {
        for (int i = 1; i <= static_cast<int>(A.fields().size()); ++i) rule_show_one(A, i);
        return;
    }
    const int field1 = find_field1(A, target);
    if (field1 < 1) { std::cout << "RULE SHOW: unknown field '" << target << "'\n"; return; }
    rule_show_one(A, field1);
}

void rule_status(xbase::DbArea& A)
{
    if (!A.isOpen()) { std::cout << "RULE STATUS: no file open\n"; return; }
    const auto chain = rules::schemas_chain_for_area(A);
    std::cout << "RULE STATUS for " << rules::table_name_for_area(A) << "\n";
    if (chain.empty()) std::cout << "Database: (none)\n";
    else {
        const auto db = rules::load_database(chain.front());
        std::cout << "Database: " << chain.front() << "  [" << kind_name(db->kind) << "]\n";
        for (std::size_t i = 1; i < chain.size(); ++i) std::cout << "Inherits: " << chain[i] << "\n";
        for (const auto& w : db->warnings) std::cout << "WARNING : " << w << "\n";
    }
    std::cout << "\n" << std::left << std::setw(14) << "Field" << std::setw(18) << "Rule"
              << std::setw(22) << "Source" << "Constraint\n";
    std::cout << std::string(80, '-') << "\n";
    for (int i = 1; i <= static_cast<int>(A.fields().size()); ++i) {
        const auto& f = A.fields().at(static_cast<std::size_t>(i - 1));
        std::optional<rules::Resolved> res;
        const std::string src = source_of(A, i, res);
        const auto c = dottalk::constraints::constraint_for_field(A, i);
        std::cout << std::left << std::setw(14) << f.name
                  << std::setw(18) << ((res && !res->rule.empty()) ? res->rule : "(none)")
                  << std::setw(22) << src
                  << (c ? summarize(*c) : "(none)") << "\n";
    }
}

// ---- authoring verbs --------------------------------------------------------

void rule_import(xbase::DbArea& A, std::istringstream& S)
{
    Args a = scan_args(S);
    std::string err;
    const std::string dir = target_schemas(A, a.toks, "IMPORT", err);
    if (dir.empty()) { std::cout << err << "\n"; return; }
    rules::write::Report rep;
    if (!rules::write::import_text(dir, rep, err)) { print_notes(rep.notes); std::cout << err << "\n"; return; }
    print_notes(rep.notes);
    std::cout << "RULE IMPORT: " << dir << "\n"
              << "  rules    : " << rep.rules_written << " written, " << rep.rules_unchanged << " unchanged\n"
              << "  bindings : " << rep.bindings_written << " written, " << rep.bindings_unchanged << " unchanged\n"
              << "  The catalog is now this database's rule source; the text files are seed only.\n";
}

void rule_export(xbase::DbArea& A, std::istringstream& S)
{
    Args a = scan_args(S);
    const bool confirm = take_flag(a.toks, "CONFIRM");
    const auto to = take(a.toks, "TO");
    std::string err;
    const std::string dir = target_schemas(A, a.toks, "EXPORT", err);
    if (dir.empty()) { std::cout << err << "\n"; return; }
    std::string out = dir;
    if (to) {
        std::error_code ec;
        fs::path p(*to);
        if (p.is_relative()) p = fs::absolute(p, ec);
        out = p.string();
    }
    rules::write::Report rep;
    if (!rules::write::export_text(dir, out, confirm, rep, err)) { std::cout << err << "\n"; return; }
    print_notes(rep.notes);
    std::cout << "RULE EXPORT: " << rep.rules_written << " rule(s), " << rep.bindings_written
              << " binding(s) -> " << out << "\n";
}

void rule_define(xbase::DbArea& A, std::istringstream& S)
{
    Args a = scan_args(S);
    if (a.toks.empty()) { std::cout << "Usage: RULE DEFINE <name> [MIN v] ... [MESSAGE text]\n"; return; }
    rules::RuleDef r;
    r.name = up_copy(a.toks.front());
    a.toks.erase(a.toks.begin());
    std::string err;
    const std::string dir = target_schemas(A, a.toks, "DEFINE", err);
    if (dir.empty()) { std::cout << err << "\n"; return; }

    const bool nocheck = take_flag(a.toks, "NOCHECK");
    if (auto v = take(a.toks, "MIN")) r.c.min_value = *v;
    if (auto v = take(a.toks, "MAX")) r.c.max_value = *v;
    if (auto v = take(a.toks, "ENUM")) {
        std::istringstream in(*v);
        std::string part;
        while (std::getline(in, part, ',')) if (!trim_copy(part).empty()) r.c.enum_values.push_back(trim_copy(part));
    }
    if (auto v = take(a.toks, "PATTERN")) r.c.pattern = *v;
    if (auto v = take(a.toks, "DEFAULT")) r.c.default_value = *v;
    if (auto v = take(a.toks, "DESCR")) r.descr = *v;
    if (auto v = take(a.toks, "REQUIRED")) {
        const auto n = norm_required(*v);
        if (!n || *n == "-") { std::cout << "RULE DEFINE: REQUIRED takes ON or OFF\n"; return; }
        r.c.required = (*n == "T");
    }
    if (!a.toks.empty()) { std::cout << "RULE DEFINE: unexpected '" << a.toks.front() << "'\n"; return; }
    if (a.message) r.c.message = *a.message;

    if (!seed_from_text_if_needed(dir, "DEFINE")) return;
    std::vector<std::string> notes;
    if (!rules::declare::check_rule(dir, r, nocheck, notes, err)) {
        std::cout << "RULE DEFINE " << r.name << ": " << err << " Nothing was written.\n";
        return;
    }
    bool changed = false;
    if (!rules::write::put_rule(dir, r, changed, err)) { std::cout << err << "\n"; return; }
    std::cout << "RULE DEFINE " << r.name << ": " << (changed ? "written" : "unchanged") << " in " << dir << "\n";
    print_notes(notes);
}

void rule_drop(xbase::DbArea& A, std::istringstream& S)
{
    Args a = scan_args(S);
    if (a.toks.empty()) { std::cout << "Usage: RULE DROP <name> [IN <dir>]\n"; return; }
    const std::string name = up_copy(a.toks.front());
    a.toks.erase(a.toks.begin());
    std::string err;
    const std::string dir = target_schemas(A, a.toks, "DROP", err);
    if (dir.empty()) { std::cout << err << "\n"; return; }
    if (!seed_from_text_if_needed(dir, "DROP")) return;
    if (!rules::write::drop_rule(dir, name, err)) { std::cout << err << "\n"; return; }
    std::cout << "RULE DROP " << name << ": retired in " << dir << "\n";
}

// "[<table>.]<field>" -> table, field; the table defaults to the current one.
bool split_target(const xbase::DbArea& A, const std::string& raw, std::string& table, std::string& field)
{
    const std::size_t dot = raw.find('.');
    if (dot != std::string::npos) {
        table = up_copy(raw.substr(0, dot));
        field = up_copy(raw.substr(dot + 1));
    } else {
        if (!A.isOpen()) return false;
        table = rules::table_name_for_area(A);
        field = up_copy(raw);
    }
    return !table.empty() && !field.empty();
}

void rule_bind(xbase::DbArea& A, std::istringstream& S)
{
    Args a = scan_args(S);
    if (a.toks.empty()) { std::cout << "Usage: RULE BIND [<table>.]<field> [TO <name>] ...\n"; return; }
    rules::Binding b;
    if (!split_target(A, a.toks.front(), b.table, b.field)) {
        std::cout << "RULE BIND: name the field as <table>.<field>, or USE the table first\n";
        return;
    }
    a.toks.erase(a.toks.begin());
    std::string err;
    const std::string dir = target_schemas(A, a.toks, "BIND", err);
    if (dir.empty()) { std::cout << err << "\n"; return; }

    if (auto v = take(a.toks, "TO")) b.rule = up_copy(*v);
    const bool nocheck = take_flag(a.toks, "NOCHECK");
    if (auto v = take(a.toks, "MIN")) b.ov.min_value = *v;
    if (auto v = take(a.toks, "MAX")) b.ov.max_value = *v;
    if (auto v = take(a.toks, "ENUM")) b.ov.enum_csv = *v;
    if (auto v = take(a.toks, "PATTERN")) b.ov.pattern = *v;
    if (auto v = take(a.toks, "DEFAULT")) {
        if (v->empty()) { std::cout << "RULE BIND: DEFAULT needs a value (- clears it)\n"; return; }
        b.ov.default_value = *v;
    }
    if (auto v = take(a.toks, "REQUIRED")) {
        b.ov.required = norm_required(*v);
        if (!b.ov.required) { std::cout << "RULE BIND: REQUIRED takes ON, OFF or -\n"; return; }
    }
    if (!a.toks.empty()) { std::cout << "RULE BIND: unexpected '" << a.toks.front() << "'\n"; return; }
    if (a.message) b.ov.message = *a.message;
    if (b.rule.empty() && !b.ov.any()) {
        std::cout << "RULE BIND: name a rule with TO <name>, or give at least one override\n";
        return;
    }

    // A binding with no rule of its own carries only overrides. A named rule
    // must resolve somewhere in the chain, or the binding would enforce nothing.
    if (!b.rule.empty()) {
        bool found = false;
        for (const auto& d : rules::schemas_chain_for_dir(fs::path(dir).parent_path().string())) {
            if (rules::load_database(d)->rules.count(b.rule)) { found = true; break; }
        }
        if (!found) {
            std::cout << "RULE BIND: no rule " << b.rule << " in " << dir
                      << " or any database it sits inside; RULE DEFINE it first\n";
            return;
        }
    }

    if (!seed_from_text_if_needed(dir, "BIND")) return;

    // A binding's UNIQUE flag (P4) is SET UNIQUE's, not BIND's: keep it.
    if (const auto db = rules::load_database(dir); db->bindings.count(b.table) &&
        db->bindings.at(b.table).count(b.field)) {
        b.unique = db->bindings.at(b.table).at(b.field).unique;
    }

    std::vector<std::string> notes;
    if (!rules::declare::check_binding(dir, b, nocheck, notes, err)) {
        std::cout << "RULE BIND " << b.table << "." << b.field << ": " << err << " Nothing was written.\n";
        return;
    }
    bool changed = false;
    if (!rules::write::put_binding(dir, b, changed, err)) { std::cout << err << "\n"; return; }
    std::cout << "RULE BIND " << b.table << "." << b.field << ": " << (changed ? "written" : "unchanged")
              << " in " << dir << "\n";
    print_notes(notes);
}

void rule_unbind(xbase::DbArea& A, std::istringstream& S)
{
    Args a = scan_args(S);
    if (a.toks.empty()) { std::cout << "Usage: RULE UNBIND [<table>.]<field> [IN <dir>]\n"; return; }
    std::string table, field;
    if (!split_target(A, a.toks.front(), table, field)) {
        std::cout << "RULE UNBIND: name the field as <table>.<field>, or USE the table first\n";
        return;
    }
    a.toks.erase(a.toks.begin());
    std::string err;
    const std::string dir = target_schemas(A, a.toks, "UNBIND", err);
    if (dir.empty()) { std::cout << err << "\n"; return; }
    if (!seed_from_text_if_needed(dir, "UNBIND")) return;
    bool found = false;
    // UNBIND removes the rule, not a UNIQUE declaration (P4): a binding that
    // carries the flag stays as a flag-only row.
    const auto db = rules::load_database(dir);
    const std::string T = up_copy(table), F = up_copy(field);
    if (db->bindings.count(T) && db->bindings.at(T).count(F) && db->bindings.at(T).at(F).unique) {
        rules::Binding keep;
        keep.table = T; keep.field = F; keep.unique = true;
        bool changed = false;
        if (!rules::write::put_binding(dir, keep, changed, err)) { std::cout << err << "\n"; return; }
        std::cout << "RULE UNBIND " << T << "." << F << ": rule retired, UNIQUE kept in " << dir << "\n";
        return;
    }
    if (!rules::write::drop_binding(dir, table, field, found, err)) { std::cout << err << "\n"; return; }
    std::cout << "RULE UNBIND " << table << "." << field << ": "
              << (found ? "retired" : "no binding") << " in " << dir << "\n";
}

} // namespace

void cmd_RULE(xbase::DbArea& A, std::istringstream& S)
{
    std::string sub;
    S >> sub;
    sub = up_copy(trim_copy(sub));

    if (sub.empty() || sub == "STATUS") { rule_status(A); return; }
    if (sub == "SHOW")   { rule_show(A, S); return; }
    if (sub == "LIST")   { rule_list(A); return; }
    if (sub == "PATHS")  { rule_paths(A); return; }
    if (sub == "IMPORT") { rule_import(A, S); return; }
    if (sub == "EXPORT") { rule_export(A, S); return; }
    if (sub == "DEFINE") { rule_define(A, S); return; }
    if (sub == "DROP")   { rule_drop(A, S); return; }
    if (sub == "BIND")   { rule_bind(A, S); return; }
    if (sub == "UNBIND") { rule_unbind(A, S); return; }
    if (sub == "USAGE" || sub == "HELP" || sub == "?") { print_usage(); return; }

    std::cout << "RULE: unknown option '" << sub << "'\n";
    print_usage();
}
