// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns:
// project: project.x64base.runtime
// lane: data_formats
// owner: member.derald
// status: supported

// src/cli/export_sqlite.cpp -- EXPORT ... SQLITE TABLE <t> (lane M3, step S4).
//
// AIF-206 section 4a, rulings S-a..S-e (owner approved 2026-12-16 PT):
//   S-a one table per command.
//   S-b no type guessing: each x64 field type has ONE declared SQLite type,
//       chosen so DDL SCHEMA FROM SQLITE (include/sqlite/sqlite_type_map.hpp)
//       maps it back to the same x64 type; a field type with no rule is
//       refused by name before anything is opened.
//   S-c a blank N/F/I/B/Y, D, L or T and an x64 NULL are written as SQLite NULL.
//   S-d plain tables, not STRICT.
//   S-e an existing table is refused unless REPLACE. All or nothing: a NEW
//       database file is built under a side name and renamed into place; an
//       EXISTING database is changed inside one transaction (BEGIN IMMEDIATE)
//       and rolled back on any refusal, so other tables in it are never at risk.
//
// Rows are read the way EXPORT ... JSON reads them: through the shared block
// reader (cli/bulk_source.hpp) when the view is unfiltered, row by row when a
// SET FILTER is active. Memo fields export their TEXT through the strict reader
// (a memo object id means nothing outside the table). Each row is one execution
// of a single prepared INSERT with bound values, all inside one transaction.

#include "cli/export_sqlite.hpp"

#include <cerrno>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "xbase.hpp"
#include "textio.hpp"
#include "cli/bulk_source.hpp"
#include "cli/command_output.hpp"
#include "cli/memo_display.hpp"
#include "cli/blob_tally.hpp"   // DQ-0084 B3: length + SHA-256 per BLOB field
#include "cli/workarea_cursor_restore.hpp"
#include "filters/filter_registry.hpp"
#include "sqlite/sqlite_adapter.hpp"
#include "xbase/code_page.hpp"

namespace fs = std::filesystem;
namespace sq = dottalk::sqlite;

namespace cli_export {
namespace {

void say_refused(const std::string& detail)
{
    cli::cmdout::print_prefixed_message(
        "EXPORT", dottalk::helpdata::MessageId::ExportErrorDetailText,
        {{"detail", detail}});
}

char up(char c) { return static_cast<char>(std::toupper(static_cast<unsigned char>(c))); }

// The declared type for one x64 field, or "" (refused) with the reason.
// Each choice maps back through sqlite_type_map.hpp:
//   C(n)/V(n) -> VARCHAR(n) -> C(n)        M   -> TEXT     -> M
//   I         -> INTEGER    -> I           B   -> DOUBLE   -> B
//   N/F(l,d)  -> DECIMAL(l-2,d) -> N(l,d)  Y   -> DECIMAL(17,4) -> N(19,4)
//   L         -> BOOLEAN    -> L           D   -> DATE     -> D
//   T         -> DATETIME   -> T
//   W         -> BLOB       -> W            (DQ-0084 B3, ruling B-m)
std::string declared_type(const xbase::FieldDef& f, std::string& why)
{
    switch (up(f.type)) {
    case 'C': case 'V':
        return "VARCHAR(" + std::to_string(f.length) + ")";
    case 'M':
        return "TEXT";
    case 'I':
        return "INTEGER";
    case 'B':
        return "DOUBLE";
    case 'N': case 'F': {
        // The x64 width counts the sign and the point; SQL precision does not.
        long p = static_cast<long>(f.length) - 2;
        const long s = static_cast<long>(f.decimals);
        if (p < s) p = s;
        if (p < 1) p = 1;
        return "DECIMAL(" + std::to_string(p) + "," + std::to_string(s) + ")";
    }
    case 'Y':
        return "DECIMAL(17,4)";
    case 'L':
        return "BOOLEAN";
    case 'D':
        return "DATE";
    case 'T':
        return "DATETIME";
    case 'W':
        return "BLOB";
    default:
        why = std::string("field type ") + f.type + " has no SQLite rule (ruling S-b)";
        return {};
    }
}

bool all_digits(const std::string& s)
{
    if (s.empty()) return false;
    for (char c : s) if (c < '0' || c > '9') return false;
    return true;
}

bool parse_int64(const std::string& t, long long& v)
{
    if (t.empty()) return false;
    errno = 0;
    char* end = nullptr;
    v = std::strtoll(t.c_str(), &end, 10);
    return errno == 0 && end && *end == '\0';
}

bool parse_double(const std::string& t, double& v)
{
    if (t.empty()) return false;
    errno = 0;
    char* end = nullptr;
    v = std::strtod(t.c_str(), &end);
    return errno == 0 && end && *end == '\0';
}

// One x64 value -> one bound SQLite value. `raw` is the decoded field text,
// memo fields already replaced by their text.
bool to_cell(const xbase::FieldDef& f, const std::string& raw, bool is_null,
             sq::Cell& out, std::string& why)
{
    if (is_null) { out = sq::Cell::null(); return true; }
    const std::string t = textio::trim(raw);
    switch (up(f.type)) {
    case 'C': case 'V': {
        std::string text = raw;
        while (!text.empty() && text.back() == ' ') text.pop_back();
        out = sq::Cell::text_value(std::move(text));
        return true;
    }
    case 'M':
        out = sq::Cell::text_value(raw);
        return true;
    case 'W':   // raw is the BLOB's bytes here (one_row reads them)
        out = sq::Cell::blob(raw);
        return true;
    case 'I': {
        if (t.empty()) { out = sq::Cell::null(); return true; }
        long long v = 0;
        if (!parse_int64(t, v)) { why = "'" + t + "' is not an integer"; return false; }
        out = sq::Cell::integer(v);
        return true;
    }
    case 'N': case 'F': case 'Y': case 'B': {
        if (t.empty()) { out = sq::Cell::null(); return true; }
        long long iv = 0;
        if (t.find_first_of(".eE") == std::string::npos && parse_int64(t, iv)) {
            out = sq::Cell::integer(iv);
            return true;
        }
        double dv = 0;
        if (!parse_double(t, dv)) { why = "'" + t + "' is not a number"; return false; }
        out = sq::Cell::real(dv);
        return true;
    }
    case 'L': {
        const char c = t.empty() ? ' ' : up(t[0]);
        if (c == 'T' || c == 'Y') { out = sq::Cell::integer(1); return true; }
        if (c == 'F' || c == 'N') { out = sq::Cell::integer(0); return true; }
        out = sq::Cell::null();
        return true;
    }
    case 'D':
        if (t.empty()) { out = sq::Cell::null(); return true; }
        if (t.size() == 8 && all_digits(t)) {
            out = sq::Cell::text_value(t.substr(0, 4) + "-" + t.substr(4, 2) + "-" + t.substr(6, 2));
            return true;
        }
        why = "'" + t + "' is not a date";
        return false;
    case 'T':
        if (t.empty()) { out = sq::Cell::null(); return true; }
        // YYYYMMDDHHMMSS, or .mmm after it when there are milliseconds.
        if (((t.size() == 14 || t.size() == 8) && all_digits(t)) ||
            (t.size() == 18 && t[14] == '.' && all_digits(t.substr(0, 14)) && all_digits(t.substr(15)))) {
            const std::string hms = t.size() >= 14
                ? t.substr(8, 2) + ":" + t.substr(10, 2) + ":" + t.substr(12)
                : std::string("00:00:00");
            out = sq::Cell::text_value(t.substr(0, 4) + "-" + t.substr(4, 2) + "-" +
                                       t.substr(6, 2) + " " + hms);
            return true;
        }
        why = "'" + t + "' is not a datetime";
        return false;
    default:
        why = "no SQLite rule for this field type";
        return false;
    }
}

} // namespace

bool export_area_to_sqlite(xbase::DbArea& area,
                           const std::string& db_path,
                           const std::string& table,
                           bool replace,
                           bool restore_cursors)
{
    const auto& fields = area.fields();

    // 1. Every field needs a declared type before anything is opened.
    std::vector<std::string> decls;
    std::string problems;
    for (const auto& f : fields) {
        std::string why;
        std::string d = declared_type(f, why);
        if (d.empty()) problems += "\n  " + textio::trim(f.name) + ": " + why;
        decls.push_back(std::move(d));
    }
    if (!problems.empty()) {
        say_refused("SQLITE refused:" + problems + "\nNothing was exported.");
        return false;
    }
    if (fields.empty()) {
        say_refused("the table has no fields. Nothing was exported.");
        return false;
    }

    std::unique_ptr<dottalk::tupleaugment::WorkAreaCursorRestore> restore_guard;
    if (restore_cursors)
        restore_guard = std::make_unique<dottalk::tupleaugment::WorkAreaCursorRestore>();
    auto restore = [&]() {
        if (restore_guard) {
            std::string e;
            (void)restore_guard->restore(e);
            restore_guard.reset();
        }
    };

    // 2. New file -> side file + rename; existing file -> one transaction.
    std::error_code ec;
    const bool new_file = !fs::exists(fs::path(db_path), ec);
    const std::string work_path = new_file ? db_path + ".exporting" : db_path;
    if (new_file) {
        fs::remove(fs::path(work_path), ec);
        fs::remove(fs::path(work_path + "-journal"), ec);
    }

    sq::SqliteDb db;
    std::string err;
    if (!sq::sqlite_open_mode(db, work_path,
                              new_file ? sq::OpenMode::ReadWriteCreate : sq::OpenMode::ReadWrite,
                              err)) {
        restore();
        say_refused("cannot open " + db_path + ": " + err + ". Nothing was exported.");
        return false;
    }

    sq::SqliteStmt ins;
    auto fail = [&](const std::string& detail) {
        sq::sqlite_finalize(ins);
        std::string ignore;
        (void)sq::sqlite_rollback(db, ignore);
        sq::sqlite_close(db);
        if (new_file) {
            std::error_code e2;
            fs::remove(fs::path(work_path), e2);
            fs::remove(fs::path(work_path + "-journal"), e2);
        }
        restore();
        say_refused(detail + ". Nothing was exported.");
        return false;
    };

    if (!sq::sqlite_begin(db, err)) return fail("cannot start a transaction in " + db_path + ": " + err);

    // 3. The target table: refused if it exists, unless REPLACE (S-e).
    std::string existing_kind;
    if (!sq::sqlite_query_typed(
            db, "SELECT type FROM sqlite_schema WHERE name = ?1 COLLATE NOCASE AND type IN ('table','view')",
            {sq::Cell::text_value(table)},
            [&](const sq::TypedCols&, const sq::TypedRow& row) {
                existing_kind = row.empty() ? std::string() : row[0].text;
                return false;
            },
            err))
        return fail("cannot read " + db_path + ": " + err);
    if (existing_kind == "view")
        return fail("'" + table + "' is a view in " + db_path + "; REPLACE replaces tables only");
    if (!existing_kind.empty() && !replace)
        return fail("table '" + table + "' already exists in " + db_path + " (add REPLACE)");
    if (!existing_kind.empty()) {
        if (!sq::sqlite_query_typed(db, "DROP TABLE " + sq::sqlite_quote_ident(table), {},
                                    [](const sq::TypedCols&, const sq::TypedRow&) { return true; }, err))
            return fail("cannot drop table '" + table + "': " + err);
    }

    // 4. CREATE TABLE (plain, S-d) and one prepared INSERT.
    std::string create = "CREATE TABLE " + sq::sqlite_quote_ident(table) + " (";
    std::string insert = "INSERT INTO " + sq::sqlite_quote_ident(table) + " VALUES (";
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i) { create += ", "; insert += ", "; }
        create += sq::sqlite_quote_ident(textio::trim(fields[i].name)) + " " + decls[i];
        insert += "?" + std::to_string(i + 1);
    }
    create += ")";
    insert += ")";
    if (!sq::sqlite_query_typed(db, create, {},
                                [](const sq::TypedCols&, const sq::TypedRow&) { return true; }, err))
        return fail("cannot create table '" + table + "': " + err);
    if (!sq::sqlite_prepare(db, insert, ins, err))
        return fail("cannot prepare the INSERT: " + err);

    // 5. Rows: block reads when unfiltered, else row by row (as EXPORT JSON).
    std::uint64_t exported = 0;
    std::vector<sq::Cell> cells(fields.size());
    std::string why;
    std::string bad_field;
    std::uint64_t bad_row = 0;
    cli_blob::BlobTally blobTally;

    auto one_row = [&](bool from_buffer, std::uint64_t rowno) -> bool {
        for (std::size_t i = 0; i < fields.size(); ++i) {
            const int f1 = static_cast<int>(i + 1);
            std::string raw = from_buffer ? area.decodeFieldFromBuffer(f1) : area.get(f1);
            const bool is_null = from_buffer ? area.fieldIsNullFromBuffer(f1) : area.fieldIsNull(f1);
            if (!is_null && up(fields[i].type) == 'M') {
                std::string text;
                switch (cli_memo::read_memo_text_strict(area, f1, raw, text, why)) {
                case cli_memo::MemoTextAnswer::NotMemo: break;
                case cli_memo::MemoTextAnswer::Text: raw = std::move(text); break;
                case cli_memo::MemoTextAnswer::Refused:
                    bad_row = rowno; bad_field = fields[i].name; return false;
                }
            }
            if (up(fields[i].type) == 'W') {
                if (is_null) blobTally.add_null(i);
                else {
                    std::string bytes;
                    bool rd = true;
                    std::string rwhy;
                    cli_memo::x64_blob_bytes(area, f1, raw, bytes, &rd, &rwhy);
                    if (!rd) {
                        why = "the BLOB could not be read" + (rwhy.empty() ? std::string() : ": " + rwhy);
                        bad_row = rowno; bad_field = fields[i].name; return false;
                    }
                    raw = std::move(bytes);
                    blobTally.add(i, raw);
                }
            }
            raw = xbase::codepage::field_text(area, f1, std::move(raw));   // UTF-8, as SQLite text must be (DQ-0243)
            if (!to_cell(fields[i], raw, is_null, cells[i], why)) {
                bad_row = rowno; bad_field = fields[i].name; return false;
            }
        }
        if (!sq::sqlite_run_bound(ins, cells, why)) {
            bad_row = rowno; bad_field.clear(); return false;
        }
        ++exported;
        return true;
    };

    bool ok = true;
    if (!filter::view_is_filtered(&area)) {
        cli::bulk::RowSource src(area);
        while (ok && src.next()) ok = one_row(true, exported + 1);
        src.finish();
    } else {
        const std::uint64_t nrecs = area.recCount64();
        for (std::uint64_t recno = 1; ok && recno <= nrecs; ++recno) {
            try {
                if (!area.gotoRec64(recno)) continue;
            } catch (...) {
                continue;
            }
            if (!filter::visible(&area, nullptr)) continue;
            ok = one_row(false, recno);
        }
    }
    if (!ok) {
        return fail("SQLITE refused at row " + std::to_string(bad_row) +
                    (bad_field.empty() ? std::string() : ", field " + textio::trim(bad_field)) +
                    ": " + why);
    }

    sq::sqlite_finalize(ins);
    if (!sq::sqlite_commit(db, err)) return fail("COMMIT failed in " + db_path + ": " + err);
    sq::sqlite_close(db);

    if (new_file) {
        if (fs::exists(fs::path(db_path), ec)) {
            fs::remove(fs::path(work_path), ec);
            restore();
            say_refused(db_path + " appeared while exporting; it was left alone. Nothing was exported.");
            return false;
        }
        fs::rename(fs::path(work_path), fs::path(db_path), ec);
        if (ec) {
            fs::remove(fs::path(work_path), ec);
            restore();
            say_refused("could not move the export into place at " + db_path + ". Nothing was exported.");
            return false;
        }
    }

    restore();
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::ExportedCountText,
        {{"count", std::to_string(exported)},
         {"dest", db_path + " (SQLite table " + table + ")"}});
    {
        std::ostringstream lines;
        blobTally.print("EXPORT", [&](std::size_t k) { return textio::trim(fields[k].name); }, lines);
        std::istringstream in(lines.str());
        for (std::string ln; std::getline(in, ln);) cli::cmdout::print_line(ln);
    }
    return true;
}

} // namespace cli_export
