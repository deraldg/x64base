// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: data_formats
// owner: member.derald
// status: experimental

// src/cli/ddl_schema_sqlite.cpp -- DDL SCHEMA FROM SQLITE (lane M3, step S2).
//
// One SQLite table or view -> one schema_json_v1 file. The engine's own
// version of what two Python generators already did for their bundles
// (tools/cascade_erp/generate_dual_schema_contract.py and
// systems/chinook/scripts/generate_chinook_mirror.py): declared types drive
// the x64 types (include/sqlite/sqlite_type_map.hpp, ruling S-b), NOT NULL or
// a primary-key column makes a field required and every other field nullable,
// indexes become "indexes" (engine CNX), foreign keys become "relations"
// (SOFT). Every field carries "source_name" (the SQLite column name), so
// IMPORTSQL FORMAT SQLITE and xfmt can map back by name.
//
// The database is opened read-only (sqlite_open_mode ReadOnly), so a path
// typo is an error, never a new empty file. Nothing is written unless every
// column maps; the file is written to a side name and renamed into place.

#include "cli/ddl_schema_sqlite.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include <nlohmann/json.hpp>

#include "import/import_normalize.hpp"
#include "security/token_crypto.hpp"
#include "sqlite/sqlite_adapter.hpp"
#include "sqlite/sqlite_type_map.hpp"

namespace fs = std::filesystem;
namespace sq = dottalk::sqlite;
using ojson = nlohmann::ordered_json;

namespace cli_ddl {
namespace {

std::string s8(const fs::path& p) {
#if defined(_WIN32)
    const auto u = p.u8string();
    return std::string(u.begin(), u.end());
#else
    return p.string();
#endif
}

std::string upper(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string x64_name(const std::string& source) {
    if (sq::is_plain_identifier(source)) return source;
    return dottalkpp::import::normalize_field_name(source);
}

struct Column {
    std::string source;
    std::string name;
    std::string declared;
    bool notnull{false};
    int pk{0};
    std::string kept;            // the DEFAULT the schema carries, "" when none
    std::string dflt;            // the DEFAULT clause as written, "" when there is none
    sq::X64FieldType ft;
};

// A SQLite DEFAULT as a schema "default" (AIF-184 RD3). SQLite hands back the
// SQL text of the clause. False with `why` when a DEFAULT here cannot hold it:
// only a plain value, today or now is one (RD-e).
bool default_value(const Column& c, std::string& out, std::string& why) {
    std::string s = c.dflt;
    while (s.size() >= 2 && s.front() == '(' && s.back() == ')') s = s.substr(1, s.size() - 2);
    const std::string word = upper(s);
    if (s.empty() || word == "NULL") { out.clear(); return true; }
    if (c.ft.type == 'M' || c.ft.type == 'W') { why = "a default on a memo field is not applied yet"; return false; }
    if ((word == "CURRENT_DATE" && c.ft.type == 'D') || (word == "CURRENT_TIMESTAMP" && c.ft.type == 'T')) {
        out = word;
        return true;
    }
    if (s.size() >= 2 && s.front() == '\'' && s.back() == '\'') {
        out.clear();
        for (std::size_t i = 1; i + 1 < s.size(); ++i) {
            if (s[i] == '\'' && s[i + 1] != '\'') { why = "an expression, not a plain value"; return false; }
            out += s[i];
            if (s[i] == '\'') ++i;
        }
        if (out.find_first_not_of(' ') == std::string::npos) {
            why = c.notnull ? "empty text, which a REQUIRED field refuses" : "empty text, which is a blank field anyway";
            return false;
        }
    } else if (c.ft.type == 'L' && (word == "0" || word == "FALSE" || word == "1" || word == "TRUE")) {
        out = (word == "1" || word == "TRUE") ? "T" : "F";
    } else {
        char* end = nullptr;
        (void)std::strtod(s.c_str(), &end);
        if (s.find_first_not_of("0123456789+-.eE") != std::string::npos || end == s.c_str() || *end != '\0') {
            why = "an expression, not a plain value";
            return false;
        }
        out = s;
    }
    if (out.size() > 40) { why = "longer than the 40 characters a default holds"; return false; }
    if (out == "-") { why = "a single dash means no default in a table's rule"; return false; }
    return true;
}

bool query(sq::SqliteDb& db, const std::string& sql, const std::string& arg,
           std::vector<sq::TypedRow>& rows, std::string& err) {
    rows.clear();
    return sq::sqlite_query_typed(db, sql, {sq::Cell::text_value(arg)},
        [&](const sq::TypedCols&, const sq::TypedRow& r) { rows.push_back(r); return true; },
        err);
}

std::string text_of(const sq::Cell& c) { return c.kind == sq::CellKind::Null ? std::string() : c.text; }

std::string cascade_action(const std::string& a) {
    const std::string u = upper(a);
    if (u == "CASCADE") return "CASCADE";
    if (u == "RESTRICT") return "RESTRICT";
    return "NONE";   // NO ACTION, SET NULL, SET DEFAULT: kept verbatim in x-opts
}

void refuse(const std::vector<std::string>& problems) {
    std::cout << "DDL SCHEMA: REFUSED\n";
    for (const auto& p : problems) std::cout << "  " << p << "\n";
    std::cout << "Nothing was written.\n";
}

} // namespace

bool ddl_schema_from_sqlite(const fs::path& db_path, const std::string& table,
                            const fs::path& out, bool overwrite) {
    std::cout << "DDL SCHEMA: " << table << " FROM " << s8(db_path) << "\n";

    std::error_code ec;
    if (!fs::is_regular_file(db_path, ec)) {
        refuse({"SQLite file not found: " + s8(db_path)});
        return false;
    }
    if (fs::exists(out, ec) && !overwrite) {
        refuse({"output exists (add OVERWRITE): " + s8(out)});
        return false;
    }

    unsigned long long src_bytes = 0;
    const std::string src_sha = dottalk::security::sha256_hex_file(s8(db_path), &src_bytes);

    sq::SqliteDb db;
    std::string err;
    if (!sq::sqlite_open_mode(db, s8(db_path), sq::OpenMode::ReadOnly, err)) {
        refuse({err});
        return false;
    }
    struct Closer { sq::SqliteDb& d; ~Closer() { sq::sqlite_close(d); } } closer{db};

    std::vector<sq::TypedRow> rows;
    if (!query(db, "SELECT type, name FROM sqlite_schema WHERE name = ?1 AND type IN ('table','view')",
               table, rows, err)) {
        refuse({err});
        return false;
    }
    if (rows.empty()) {
        refuse({"no table or view named '" + table + "' in " + s8(db_path.filename())});
        return false;
    }
    const std::string kind = text_of(rows[0][0]);

    // Columns: cid, name, type, notnull, dflt_value, pk
    if (!query(db, "SELECT name, type, \"notnull\", pk, dflt_value FROM pragma_table_info(?1) ORDER BY cid",
               table, rows, err)) {
        refuse({err});
        return false;
    }
    std::vector<Column> cols;
    std::vector<std::string> problems;
    std::map<std::string, std::string> taken;   // UPPER(x64 name) -> source column
    std::map<std::string, std::string> name_of; // source column -> x64 name
    for (const auto& r : rows) {
        Column c;
        c.source = text_of(r[0]);
        c.declared = text_of(r[1]);
        c.notnull = r[2].kind == sq::CellKind::Integer && r[2].i != 0;
        c.pk = r[3].kind == sq::CellKind::Integer ? static_cast<int>(r[3].i) : 0;
        c.dflt = text_of(r[4]);
        c.name = x64_name(c.source);
        const sq::TypeMapResult m = sq::map_sqlite_declared_type(c.declared);
        if (!m.ok) problems.push_back("column " + c.source + ": " + m.reason);
        c.ft = m.field;
        if (c.name.empty()) problems.push_back("column '" + c.source + "' has no usable field name");
        auto [it, fresh] = taken.emplace(upper(c.name), c.source);
        if (!fresh)
            problems.push_back("columns '" + it->second + "' and '" + c.source +
                               "' both become field " + c.name);
        name_of[c.source] = c.name;
        cols.push_back(std::move(c));
    }
    if (cols.empty()) problems.push_back("'" + table + "' has no columns");
    if (!problems.empty()) { refuse(problems); return false; }

    ojson doc;
    doc["version"] = "1.0";
    doc["name"] = x64_name(table);
    doc["encoding"] = "UTF-8";
    doc["date_policy"] = "ISO";
    doc["null_policy"] = "EMPTY_AS_NULL";
    doc["logical_policy"] = "TF";

    ojson fields = ojson::array();
    ojson xcols = ojson::array();
    ojson skipped = ojson::array();
    std::size_t defaults = 0;
    std::vector<std::string> pk_cols;
    std::vector<std::pair<int, std::string>> pk_order;
    for (auto& c : cols) {
        ojson f;
        f["name"] = c.name;
        f["type"] = std::string(1, c.ft.type);
        if (c.ft.type == 'C' || c.ft.type == 'N') f["length"] = c.ft.length;
        if (c.ft.type == 'N') f["decimals"] = c.ft.decimals;
        const bool required = c.notnull || c.pk > 0;
        f["required"] = required;
        if (!required) f["nullable"] = true;
        std::string why;
        if (!default_value(c, c.kept, why)) { c.kept.clear(); skipped.push_back({{"default", c.source}, {"value", c.dflt}, {"why", why}}); }
        else if (!c.kept.empty()) { f["default"] = c.kept; ++defaults; }
        f["source_name"] = c.source;
        fields.push_back(std::move(f));
        xcols.push_back({{"name", c.source}, {"declared", c.declared},
                         {"notnull", c.notnull}, {"pk", c.pk}});
        if (!c.dflt.empty()) xcols.back()["default"] = c.dflt;
        if (c.pk > 0) pk_order.emplace_back(c.pk, c.name);
    }
    std::sort(pk_order.begin(), pk_order.end());
    for (const auto& p : pk_order) pk_cols.push_back(p.second);

    // Indexes: seq, name, unique, origin, partial
    ojson indexes = ojson::array();
    if (kind == "table") {
        if (!query(db, "SELECT name, \"unique\", origin, partial FROM pragma_index_list(?1) ORDER BY seq DESC",
                   table, rows, err)) {
            refuse({err});
            return false;
        }
        const auto index_rows = rows;
        for (const auto& ir : index_rows) {
            const std::string iname = text_of(ir[0]);
            const bool unique = ir[1].kind == sq::CellKind::Integer && ir[1].i != 0;
            const bool partial = ir[3].kind == sq::CellKind::Integer && ir[3].i != 0;
            std::vector<sq::TypedRow> keys;
            if (!query(db, "SELECT name FROM pragma_index_info(?1) ORDER BY seqno", iname, keys, err)) {
                refuse({err});
                return false;
            }
            ojson order = ojson::array();
            bool expr = false;
            for (const auto& k : keys) {
                if (k[0].kind == sq::CellKind::Null) { expr = true; break; }
                order.push_back(name_of.at(k[0].text));
            }
            if (expr || partial || order.empty()) {
                skipped.push_back({{"name", iname},
                                   {"why", expr ? "expression key" : partial ? "partial index" : "no key columns"}});
                continue;
            }
            ojson ix;
            ix["name"] = x64_name(iname);
            ix["engine"] = "CNX";
            ix["order"] = order;
            ix["unique"] = unique;
            ix["x-opts"] = {{"sqlite_name", iname}, {"sqlite_origin", text_of(ir[2])}};
            indexes.push_back(std::move(ix));
        }
    }

    // Foreign keys: id, seq, table, from, to, on_update, on_delete, match
    ojson relations = ojson::array();
    if (kind == "table") {
        if (!query(db, "SELECT id, seq, \"table\", \"from\", \"to\", on_update, on_delete "
                       "FROM pragma_foreign_key_list(?1) ORDER BY id, seq",
                   table, rows, err)) {
            refuse({err});
            return false;
        }
        std::map<long long, std::vector<sq::TypedRow>> grouped;
        for (const auto& r : rows) grouped[r[0].i].push_back(r);
        for (const auto& [id, edges] : grouped) {
            const std::string parent = text_of(edges[0][2]);
            // A NULL "to" means the parent's primary key, in key order.
            std::vector<std::string> parent_pk;
            bool needs_pk = false;
            for (const auto& e : edges) if (e[4].kind == sq::CellKind::Null) needs_pk = true;
            if (needs_pk) {
                std::vector<sq::TypedRow> prow;
                if (query(db, "SELECT name, pk FROM pragma_table_info(?1) WHERE pk > 0 ORDER BY pk",
                          parent, prow, err))
                    for (const auto& p : prow) parent_pk.push_back(p[0].text);
            }
            ojson on = ojson::array();
            bool nullable = false;
            bool usable = true;
            for (std::size_t i = 0; i < edges.size(); ++i) {
                const auto& e = edges[i];
                const std::string from = text_of(e[3]);
                std::string to = text_of(e[4]);
                if (e[4].kind == sq::CellKind::Null) {
                    if (i < parent_pk.size()) to = parent_pk[i];
                    else { usable = false; break; }
                }
                for (const auto& c : cols)
                    if (c.source == from && !c.notnull && c.pk == 0) nullable = true;
                on.push_back({{"parent", x64_name(to)}, {"child", name_of.at(from)}});
            }
            if (!usable) {
                skipped.push_back({{"relation", "fk_" + x64_name(table) + "_" + std::to_string(id)},
                                   {"why", "parent key of '" + parent + "' not found"}});
                continue;
            }
            ojson rel;
            rel["name"] = "fk_" + x64_name(table) + "_" + std::to_string(id);
            rel["parent_table"] = x64_name(parent);
            rel["child_table"] = x64_name(table);
            rel["cardinality"] = "N:1";
            rel["enforce"] = "SOFT";
            rel["nullable_fk"] = nullable ? "ALLOW" : "DISALLOW";
            rel["cascade"] = {{"delete", cascade_action(text_of(edges[0][6]))},
                              {"update", cascade_action(text_of(edges[0][5]))}};
            rel["on"] = on;
            rel["x-opts"] = {{"sqlite_on_delete", text_of(edges[0][6])},
                             {"sqlite_on_update", text_of(edges[0][5])}};
            relations.push_back(std::move(rel));
        }
    }

    if (!indexes.empty()) doc["indexes"] = indexes;
    if (!relations.empty()) doc["relations"] = relations;
    doc["fields"] = fields;
    ojson xs;
    xs["source"] = s8(db_path.filename());
    xs["source_sha256"] = src_sha;
    xs["source_bytes"] = src_bytes;
    xs["sqlite_version"] = sq::sqlite_version();
    xs["object"] = table;
    xs["kind"] = kind;
    xs["primary_key"] = pk_cols;
    xs["columns"] = xcols;
    if (!skipped.empty()) xs["skipped"] = skipped;
    doc["x-sqlite"] = xs;

    if (!out.parent_path().empty()) fs::create_directories(out.parent_path(), ec);
    fs::path side = out;
    side += ".partial";
    {
        std::ofstream f(side, std::ios::binary | std::ios::trunc);
        if (!f) { refuse({"cannot write " + s8(side)}); return false; }
        f << doc.dump(2) << "\n";
        if (!f.good()) { refuse({"write failed: " + s8(side)}); return false; }
    }
    fs::rename(side, out, ec);
    if (ec) {
        fs::remove(out, ec);
        fs::rename(side, out, ec);
        if (ec) { refuse({"cannot rename into place: " + s8(out) + " (" + ec.message() + ")"}); return false; }
    }

    std::cout << "DDL SCHEMA: OK\n";
    std::cout << "  object        = " << kind << " " << table << " -> " << doc["name"].get<std::string>() << "\n";
    std::cout << "  fields        = " << fields.size() << "\n";
    for (const auto& c : cols) {
        std::cout << "    " << c.name << " " << c.ft.type;
        if (c.ft.type == 'C') std::cout << "(" << c.ft.length << ")";
        if (c.ft.type == 'N') std::cout << "(" << c.ft.length << "," << c.ft.decimals << ")";
        std::cout << "  <- " << c.source << " " << (c.declared.empty() ? "(none)" : c.declared)
                  << (c.kept.empty() ? "" : "  default " + c.kept) << "\n";
    }
    if (defaults) std::cout << "  defaults      = " << defaults << "\n";
    std::cout << "  indexes       = " << indexes.size() << "\n";
    std::cout << "  relations     = " << relations.size() << "\n";
    if (!skipped.empty()) std::cout << "  skipped       = " << skipped.size() << " (listed in x-sqlite.skipped)\n";
    std::cout << "  source_bytes  = " << src_bytes << "\n";
    std::cout << "  source_sha256 = " << src_sha << "\n";
    std::cout << "  written       = " << s8(out) << "\n";
    return true;
}

} // namespace cli_ddl
