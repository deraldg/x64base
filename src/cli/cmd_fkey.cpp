// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: the FKEY command
// project: project.x64base.runtime
// lane: AIF-184
// owner: member.derald
// status: experimental

// cmd_fkey.cpp
// DotTalk++ FKEY command: list, declare, enforce and check foreign keys.
//
// AIF-184 / DQ-0279 (2026-12-27; ruling FK-l names the verb). What a foreign
// key is, where it is kept and what checks it: include/cli/foreign_keys.hpp.
// Plan: docs/maintenance/X64_FOREIGN_KEYS_SCOPING_V1.md.
//
// The verbs work on one database: the open table's, or that of the DBF folder
// when none is open. DDL CREATE stores a schema's HARD relations itself.

// @dottalk.usage v1
// owner: DOT|FKEY
// command: FKEY
// category: validation
// status: supported
// noargs: report
// effect: mixed
// mutates: foreign-key-catalog
// usage-access: FKEY USAGE
// summary:
//   List, declare, enforce and check foreign keys: a field of one table that
//   must name a record of another (SYSFKEY, SYSFKEYFLD).
//
// usage:
//   FKEY
//   FKEY USAGE
//   FKEY LIST
//   FKEY ADD <name> ON <table> (<field>[, <field>...]) REFERENCES <parent> (<field>[, <field>...]) [ON DELETE RESTRICT|CASCADE|SET NULL]
//   FKEY ENFORCE [<table>.]<name>
//   FKEY RELAX [<table>.]<name>
//   FKEY DROP [<table>.]<name>
//   FKEY VALIDATE [[<table>.]<name>]
//
// examples:
//   FKEY LIST
//   FKEY ADD FK_ORDERS_CUST ON ORDERS (CUST_ID) REFERENCES CUSTOMERS (ID)
//   FKEY ENFORCE FK_ORDERS_CUST
//   FKEY VALIDATE
//
// notes:
//   FKEY with no arguments is FKEY LIST. FKEY USAGE needs no open table.
//   ADD only declares. ENFORCE turns the check on, and refuses while a record
//   names no parent; VALIDATE lists those records and changes nothing.
//   The parent fields must be a PRIMARY or UNIQUE key of a table in the same
//   folder. A blank or NULL reference is allowed.
//   Once enforced, a write that would leave a record without its parent is
//   refused with SQLSTATE 23000, from the child side and the parent side.
//   ON DELETE CASCADE and SET NULL are recorded and not carried out yet: the
//   delete is refused.
//   A change keeps the old version with ACTIVE = F.
//
// risk:
//   writes_files: SYSFKEY and SYSFKEYFLD in the database's schemas folder
//   mutates_table_data: no
//
// related:
//   DDL
//   RULE
//   SET UNIQUE
//   VALIDATE UNIQUE
//

#include "cli/append_fence.hpp"
#include "cli/command_output.hpp"
#include "cli/display_catalog_read.hpp"
#include "cli/foreign_keys.hpp"
#include "cli/rule_catalog.hpp"
#include "common/path_state.hpp"
#include "xbase.hpp"

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace rules = dottalk::constraints::rules;
using dottalk::display::detail::up_copy;
using namespace dottalk::fkeys;

namespace {

void say(const std::string& s) { cli::cmdout::print_line(s); }

void print_usage()
{
    say("Usage:");
    say("  FKEY [LIST]");
    say("  FKEY ADD <name> ON <table> (<field>[, ...]) REFERENCES <parent> (<field>[, ...])");
    say("           [ON DELETE RESTRICT|CASCADE|SET NULL]");
    say("  FKEY ENFORCE | RELAX | DROP [<table>.]<name>");
    say("  FKEY VALIDATE [[<table>.]<name>]");
    say("Notes:");
    say("  - ADD declares. ENFORCE turns the check on, and refuses while records name no parent.");
    say("  - The parent fields must be a PRIMARY or UNIQUE key of a table in the same folder.");
    say("  - A blank or NULL reference is allowed.");
    say("  - CASCADE and SET NULL are recorded and not carried out yet; the delete is refused.");
}

struct Database {
    std::string schemas;   // its schemas folder
    fs::path tables;       // the folder its tables are in, as asked
};

bool find_database(const xbase::DbArea& A, Database& db)
{
    db.tables = A.isOpen() ? fs::path(rules::table_dir_for_area(A))
                           : dottalk::paths::get_slot(dottalk::paths::Slot::DBF);
    const auto chain = rules::schemas_chain_for_dir(db.tables.string());
    if (chain.empty()) {
        say("FKEY: no database here (no schemas folder beside or above " + db.tables.string() + ").");
        return false;
    }
    db.schemas = chain.front();
    return true;
}

fs::path dir_of(const Database& db, const FKeyDef& k)
{
    if (rules::path_is_virtual((db.tables / "x").string())) return db.tables;
    return (fs::path(db.schemas) / k.dir).lexically_normal();
}

std::string describe(const FKeyDef& k)
{
    std::string s = k.name + "  " + k.table + " (" + join_fields(k.fields) + ") -> " + k.parent + " " +
                    (k.parent_key == kPrimaryWord ? std::string("primary key") : "unique key " + k.parent_key) +
                    "  " + (k.hard ? "ENFORCED" : "not enforced");
    if (k.on_delete == "CASCADE" || k.on_delete == "SET NULL")
        s += "  [ON DELETE " + k.on_delete + ": not built yet, the delete is refused]";
    return s;
}

// The foreign key `word` names: NAME or TABLE.NAME. More than one table may
// use a name; then the table has to be said.
bool find_one(const std::vector<FKeyDef>& all, const std::string& word, FKeyDef& out)
{
    const std::string w = up_copy(word);
    std::vector<FKeyDef> hits;
    for (const auto& k : all) if (k.name == w || k.table + "." + k.name == w) hits.push_back(k);
    if (hits.size() == 1) { out = hits.front(); return true; }
    if (hits.empty()) say("FKEY: no foreign key named " + w + " here; FKEY LIST shows them.");
    else {
        say("FKEY: " + w + " is declared by more than one table; say which:");
        for (const auto& k : hits) say("  " + k.table + "." + k.name + " in " + k.dir);
    }
    return false;
}

bool open_child(const Database& db, const FKeyDef& k, xbase::DbArea& a)
{
    const fs::path file = table_file(dir_of(db, k), k.table);
    if (!file.empty()) { try { a.open(file.string()); } catch (...) {} }
    if (a.isOpen()) return true;
    say("FKEY: cannot open " + k.table + " in " + dir_of(db, k).string() + ".");
    return false;
}

void print_orphans(const FKeyDef& k, const Orphans& o)
{
    say("  " + k.name + ": " + std::to_string(o.count) + " record(s) of " + k.table + " name no " + k.parent + " record");
    for (const auto& [r, v] : o.first) say("    record " + std::to_string(r) + ": " + join_fields(k.fields) + " = " + v);
    if (o.count > o.first.size()) say("    and " + std::to_string(o.count - o.first.size()) + " more");
}

void list(const Database& db, const std::vector<FKeyDef>& all)
{
    say("FKEY: " + std::to_string(all.size()) + " foreign key(s) in " + db.schemas);
    for (const auto& k : all) say("  " + describe(k));
}

void validate(const Database& db, const std::vector<FKeyDef>& all, const std::string& word)
{
    std::vector<FKeyDef> which = all;
    if (!word.empty()) {
        FKeyDef one;
        if (!find_one(all, word, one)) return;
        which = {one};
    }
    std::size_t bad = 0, unread = 0;
    for (const auto& k : which) {
        xbase::DbArea a;
        Orphans o;
        std::string err;
        if (!open_child(db, k, a)) { ++unread; continue; }
        if (!find_orphans(a, k, o, err)) { say("  " + k.name + ": could not be checked: " + err); ++unread; continue; }
        if (!o.count) { say("  " + k.name + ": every reference names a record of " + k.parent); continue; }
        ++bad;
        print_orphans(k, o);
    }
    say("FKEY VALIDATE: " + std::string(bad || unread ? "FAILED" : "PASS") + " - " + std::to_string(which.size()) +
        " foreign key(s), " + std::to_string(bad) + " with orphans, " + std::to_string(unread) + " not checked");
}

void enforce(const Database& db, const std::vector<FKeyDef>& all, const std::string& word)
{
    FKeyDef k;
    if (!find_one(all, word, k)) return;
    if (k.hard) { say("FKEY: " + k.name + " is enforced already."); return; }
    // Both tables stay locked from the count to the catalog row, so no orphan
    // arrives in between.
    xbase::DbArea c, p;
    if (!open_child(db, k, c)) return;
    try { p.open(table_file(dir_of(db, k), k.parent).string()); } catch (...) {}
    if (!p.isOpen()) { say("FKEY ENFORCE: refused -- table " + k.parent + " cannot be opened."); return; }
    cli::fence::TableFence cf(c), pf(p);
    if (!cf.ready || !pf.ready) {
        say("FKEY ENFORCE: refused -- another session holds " + (cf.ready ? k.parent : k.table) + " (" +
            (cf.ready ? pf.error : cf.error) + ").");
        return;
    }
    Orphans o;
    std::string err;
    if (!find_orphans(c, k, o, err)) { say("FKEY ENFORCE: refused -- " + err + "."); return; }
    if (o.count) {
        say("FKEY ENFORCE: refused -- these must be put right first:");
        print_orphans(k, o);
        return;
    }
    k.hard = true;
    k.origin = "FKEY ENFORCE";
    bool changed = false;
    if (!put_fkey(db.schemas, k, changed, err)) { say("FKEY ENFORCE: " + err); return; }
    say("FKEY: " + describe(k));
    say("  Deleting a " + k.parent + " record now reads " + k.table + " (" + std::to_string(c.recCount64()) +
        " record(s)) to look for its children.");
}

void relax_or_drop(const Database& db, const std::vector<FKeyDef>& all, const std::string& word, bool drop)
{
    FKeyDef k;
    if (!find_one(all, word, k)) return;
    std::string err;
    if (drop) {
        if (!drop_fkey(db.schemas, k, err)) { say("FKEY DROP: " + err); return; }
        say("FKEY: " + k.name + " dropped.");
        return;
    }
    k.hard = false;
    k.origin = "FKEY RELAX";
    bool changed = false;
    if (!put_fkey(db.schemas, k, changed, err)) { say("FKEY RELAX: " + err); return; }
    say("FKEY: " + describe(k));
}

// "ADD" has been read. Tokens, with ( ) and , on their own.
void add(const Database& db, const std::vector<FKeyDef>& all, std::istringstream& in)
{
    std::string rest, spaced;
    std::getline(in, rest);
    for (char ch : rest) {
        if (ch == '(' || ch == ')' || ch == ',') { spaced += ' '; spaced += ch; spaced += ' '; }
        else spaced += ch;
    }
    std::vector<std::string> t;
    std::istringstream ts(spaced);
    for (std::string w; ts >> w;) t.push_back(up_copy(w));
    std::size_t i = 0;
    const auto word = [&](const char* w) { if (i < t.size() && t[i] == w) { ++i; return true; } return false; };
    const auto name = [&](std::string& out) {
        if (i >= t.size() || t[i] == "(" || t[i] == ")" || t[i] == ",") return false;
        out = t[i++];
        return true;
    };
    const auto fields = [&](std::vector<std::string>& out) {
        if (!word("(")) return false;
        std::string f;
        do { if (!name(f)) return false; out.push_back(f); } while (word(","));
        return word(")");
    };
    FKeyDef k;
    std::vector<std::string> parent_fields;
    bool ok = name(k.name) && word("ON") && name(k.table) && fields(k.fields) && word("REFERENCES") && name(k.parent) &&
              fields(parent_fields);
    if (ok && word("ON")) {
        ok = word("DELETE");
        if (ok && word("SET")) { ok = word("NULL"); k.on_delete = "SET NULL"; }
        else if (ok) ok = name(k.on_delete) && (k.on_delete == "RESTRICT" || k.on_delete == "CASCADE");
    }
    if (!ok || i != t.size()) { say("FKEY ADD: not understood."); print_usage(); return; }
    if (!std::all_of(k.name.begin(), k.name.end(), [](unsigned char ch) { return std::isalnum(ch) || ch == '_'; })) {
        say("FKEY ADD: a name is letters, digits and _.");
        return;
    }
    k.dir = relative_dir(db.schemas, db.tables.string());
    for (const auto& e : all) {
        if (e.name == k.name && e.table == k.table && e.dir == k.dir) {
            say("FKEY ADD: " + k.table + " has a foreign key " + k.name + " already; DROP it first.");
            return;
        }
    }
    xbase::DbArea c;
    if (!open_child(db, k, c)) return;
    std::string err;
    if (!bind_parent(c, k, parent_fields, err)) { say("FKEY ADD: refused -- " + err + "."); return; }
    k.origin = "FKEY ADD";
    bool changed = false;
    if (!put_fkey(db.schemas, k, changed, err)) { say("FKEY ADD: " + err); return; }
    say("FKEY: " + describe(k));
    say("  Declared only. FKEY ENFORCE " + k.name + " turns the check on.");
}

} // namespace

void cmd_FKEY(xbase::DbArea& A, std::istringstream& S)
{
    std::string sub, word;
    S >> sub;
    sub = up_copy(sub);
    if (sub == "USAGE" || sub == "HELP" || sub == "?") { print_usage(); return; }
    const bool known = sub.empty() || sub == "LIST" || sub == "ADD" || sub == "ENFORCE" || sub == "RELAX" ||
                       sub == "DROP" || sub == "VALIDATE";
    if (!known) { say("FKEY: unknown option '" + sub + "'"); print_usage(); return; }

    Database db;
    if (!find_database(A, db)) return;
    std::vector<FKeyDef> all;
    std::string err;
    if (!load_database(db.schemas, all, err)) { say("FKEY: " + err + "."); return; }

    if (sub.empty() || sub == "LIST") { list(db, all); return; }
    if (sub == "ADD") { add(db, all, S); return; }
    S >> word;
    if (sub == "VALIDATE") { validate(db, all, word); return; }
    if (word.empty()) { say("FKEY " + sub + ": name the foreign key."); return; }
    if (sub == "ENFORCE") enforce(db, all, word);
    else relax_or_drop(db, all, word, sub == "DROP");
}
