// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: DOT|IMPORT
// command: IMPORT
// category: io
// status: supported
// noargs: usage
// effect: import
// mutates: table-data cursor
// usage-access: IMPORT USAGE
// summary:
//   Import records from a CSV file into the current open table by matching CSV
//   headers to field names case-insensitively.
//
// usage:
//   IMPORT USAGE
//   IMPORT <csvfile>
//
// notes:
//   IMPORT requires an open table except for IMPORT USAGE.
//   IMPORT appends .csv to the file name when the extension is omitted.
//   IMPORT TAKES THE TABLE FENCE ONCE, BEFORE THE FIRST ROW (OI-043,
//   2026-09-19), and refuses with "IMPORT: table locked (<reason>)" when
//   another process holds the table. One fence for the whole file, so a
//   refusal costs nothing rather than leaving a partial import. It did not
//   take one until that date: measured against a planted foreign lock, it
//   appended to the fenced table and reported success.
//   The FIRST csv record is read as HEADERS and mapped to fields by name; a
//   column that matches no field is skipped, so a feed with no header line
//   appends rows and writes nothing.
//   The first CSV row is interpreted as headers.
//   Headers are mapped to current table fields case-insensitively.
//   Each data row appends a record with the mapped fields set.
//   Unmapped CSV columns are ignored.
//   EVERY VALUE IS CHECKED BEFORE ANY ROW IS APPENDED (2026-12-08). Each
//   mapped, non-empty cell goes through the same type gate REPLACE uses; one
//   bad cell -- text in a numeric field, a number too wide for its N/F field,
//   a bad date -- refuses the whole import, names the data row, column and
//   field, and appends nothing. An empty cell still stores a blank. Before
//   that date values were written unchecked, and a failed store still wrote
//   and counted its row.
//   DEFAULT AND REQUIRED RULES APPLY (AIF-184 RD2, 2026-12-23 PT). A field
//   with no column in the file gets its DEFAULT. A column that is there but
//   empty was given as empty, so it keeps the blank. A REQUIRED field left
//   blank refuses the whole file in pass one, naming the row and the field.
//   THE ATTACHED INDEX IS KEPT CURRENT (2026-12-08). Each appended row is
//   placed in the attached index as COMMIT does; before that date imported
//   rows were missing from the order (COUNT under it stayed short and SEEK
//   missed them). A row that cannot be placed marks the order stale and
//   prints a WARNING naming the rebuild. Graded by REGRESSION IMPORT_INDEX.
//   THE FILE IS READ TWICE, NOT HELD (2026-12-15, ruling B-g). Pass one
//   checks every row; pass two reads the file again and writes. Memory no
//   longer grows with the file. A row that fails the gate only in pass two
//   (the file changed between passes) stops the import there and says so.
//   ROWS GO THROUGH THE SHARED ROW WRITER (cli/bulk_rows.hpp, 2026-12-15).
//   With no memo field and no attached index they are written in bulk;
//   otherwise row by row, storing memo text and keeping the index current as
//   before. DOTTALK_BULK=0 forces the row-by-row path. Same bytes either way.
//   A FIELD THE TABLE NUMBERS (2026-12-30). An x64 table's one-field key, or a
//   VFP AUTOINC field, that has no column in the file is numbered row by row.
//   A column for a VFP AUTOINC field refuses the whole file.
//   IMPORT mutates table data by appending records.
//
// risk:
//   reads_files: yes
//   appends_records: yes
//   writes_table_data: yes
//   mutates_cursor: yes
//   requires_open_table: yes except usage
//
// related:
//   EXPORT
//   APPEND
//   APPEND_BLANK
//   DDL
//

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <vector>
#include <set>
#include <cstdint>
#include <string_view>
#include "xbase.hpp"
#include "cli/rule_catalog.hpp"
#include "cli/append_fence.hpp"
#include "cli/row_key_plan.hpp"
#include "cli/new_row.hpp"
#include "cli/bulk_rows.hpp"
#include "cli/import_rounding.hpp"
#include "cli/import_index.hpp"
#include "cli/key_index.hpp"
#include "cli/foreign_keys.hpp"
#include "cli/table_state.hpp"
#include "workarea_util.hpp"
#include "cli/command_output.hpp"
#include "cli/field_store_validation.hpp"
#include "cli/memo_field_store.hpp"
#include "xbase_64.hpp"
#include "memo/memo_auto.hpp"
#include "memo/memostore.hpp"
#include "csv.hpp"
#include "textio.hpp"
#include "predicates.hpp"

using namespace xbase;


namespace {
static std::string import_upper(std::string s)
{
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

static bool is_import_usage_request(std::string raw)
{
    std::string t = import_upper(textio::trim(std::move(raw)));
    if (t.rfind("IMPORT ", 0) == 0) {
        t = import_upper(textio::trim(t.substr(7)));
    }
    return t == "USAGE" || t == "HELP" || t == "?";
}

static void strip_import_trailing_cr(std::string& line)
{
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
}

static void strip_import_utf8_bom(std::string& s)
{
    if (s.size() >= 3 &&
        static_cast<unsigned char>(s[0]) == 0xEF &&
        static_cast<unsigned char>(s[1]) == 0xBB &&
        static_cast<unsigned char>(s[2]) == 0xBF) {
        s.erase(0, 3);
    }
}

static std::vector<std::string> split_import_csv_record(std::string line, bool stripFirstColumnBom)
{
    strip_import_trailing_cr(line);
    std::vector<std::string> cols = csv::split_line(line);
    if (stripFirstColumnBom && !cols.empty()) {
        strip_import_utf8_bom(cols[0]);
    }
    return cols;
}


static void print_import_usage()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::ImportUsageText);
}
} // namespace

void cmd_IMPORT(DbArea& a, std::istringstream& iss) {
    const std::string raw_args = iss.str();
    if (is_import_usage_request(raw_args)) {
        print_import_usage();
        return;
    }

    if (!a.isOpen()) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::ImportNoFileOpenText);
        return;
    }
    std::string csvfile; iss >> csvfile;
    if (csvfile.empty()) { print_import_usage(); return; }
    if (!textio::ends_with_ci(csvfile, ".csv")) csvfile += ".csv";

    std::ifstream in(csvfile, std::ios::binary);
    if (!in) {
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::ImportCannotOpenText, {{"file", csvfile}});
        return;
    }

    std::string record;
    if (!csv::read_record(in, record)) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::ImportEmptyCsvText);
        return;
    }
    auto headers = split_import_csv_record(record, true);

    std::vector<int> col2fld; col2fld.reserve(headers.size());
    for (auto &h : headers)
        col2fld.push_back(predicates::field_index_ci(a, textio::trim(h)));

    // AUTOINC plan, VFP step: a field the table numbers takes no value from a
    // file, as in IMPORTSQL and in Visual FoxPro.
    for (std::size_t c = 0; c < col2fld.size(); ++c) {
        if (col2fld[c] <= 0 || !a.isAutoIncField(col2fld[c])) continue;
        const std::string name = textio::trim(a.fields()[static_cast<std::size_t>(col2fld[c] - 1)].name);
        cli::cmdout::print_line("IMPORT: refused -- " + name + " is an AUTOINC field; the table numbers it. Leave column " +
                                std::to_string(c + 1) + " out of the file, or import first and then SET AUTOINC FIELD " +
                                name + ". Nothing was imported.");
        return;
    }

    // OI-043: ONE FENCE FOR THE WHOLE IMPORT, not one per row.
    //
    // MEASURED 2026-09-19. A foreign LIVE table lock was planted beside a table
    // and five doors were tried. APPEND BLANK, SQLSEL INSERT and REPLACE were
    // all refused by name; THIS LOOP APPENDED TO THE FENCED TABLE AND REPORTED
    // SUCCESS. IMPORT takes the CURRENT area -- its own contract says it
    // "requires an open table" -- so the table it grows is the one another
    // engine may be holding.
    //
    // Taken HERE rather than per row for two reasons. A refusal stops the FIRST
    // row instead of leaving a partial import behind, and the per-row
    // append_fenced() calls below (per-row path) BORROW this fence rather than taking N locks:
    // try_lock_table is re-entrant for its own process, and cli::fence::TableFence
    // releases only what it actually acquired.
    cli::fence::TableFence import_fence(a);
    if (!import_fence.ready) {
        cli::cmdout::print_line("IMPORT: table locked (" + import_fence.error + ").");
        return;
    }
    if (std::string why; !dottalk::rowkeys::counter_ready(a, why)) {
        cli::cmdout::print_line("IMPORT: refused -- " + why + ".");
        return;
    }

    // OI-077: one field-rule snapshot for the whole import (rule_catalog.hpp).
    dottalk::constraints::rules::SnapshotScope rule_snapshot;

    // ONE GATE FOR BOTH PASSES. Each mapped, non-empty cell goes through the
    // same type gate REPLACE uses and is replaced by its normalized form; an
    // empty cell stores a blank. Returns false with the refusal line printed.
    dottalk::importing::RoundedDatetimes rounded_times;   // counted in pass one
    bool counting = true;
    auto gate_row = [&](std::vector<std::string>& cols, std::size_t data_row,
                        const char* tail) -> bool {
        for (std::size_t c = 0; c < cols.size() && c < col2fld.size(); ++c) {
            const int fi = col2fld[c];
            if (fi <= 0) continue;
            if (textio::trim(cols[c]).empty()) { cols[c].clear(); continue; }
            const auto& fd = a.fields()[static_cast<std::size_t>(fi - 1)];
            std::string value = cols[c];
            std::string gate_err;
            dottalk::fieldstore::StoreRefusal refusal;
            if (dottalk::fieldstore::validate_and_normalize(a, fi, value, gate_err, &refusal)) {
                if (counting && (fd.type == 'T' || fd.type == 't'))
                    rounded_times.look(static_cast<std::size_t>(fi - 1), cols[c]);
                cols[c] = std::move(value);
                continue;
            }
            const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(fd.type)));
            std::string why = gate_err;
            if ((t == 'N' || t == 'F') &&
                refusal.reason == dottalk::fieldstore::StoreRefusal::Reason::Range) {
                why = "value does not fit " + std::string(1, t) + "(" +
                      std::to_string(fd.length) + "," + std::to_string(fd.decimals) + ")";
            }
            cli::cmdout::print_line(
                "IMPORT: refused -- data row " + std::to_string(data_row) + ", column " +
                std::to_string(c + 1) + " (" + textio::trim(fd.name) + "): " + why +
                ": \"" + cols[c] + "\". " + tail);
            return false;
        }
        return true;
    };

    // AIF-184 RD2: a field the file has no column for gets its DEFAULT, and a row
    // left without a REQUIRED value refuses the file. A column that is there
    // gave its value, also when the cell is empty. `fills` gets what to store.
    const auto new_row_rules = dottalk::newrow::Rules::load(a);
    std::vector<std::pair<int, std::string>> fills;
    auto complete_row = [&](const std::vector<std::string>& cols, std::size_t data_row,
                            const char* tail) -> bool {
        fills.clear();
        if (!new_row_rules.any()) return true;
        dottalk::newrow::Row row;
        for (std::size_t c = 0; c < cols.size() && c < col2fld.size(); ++c)
            if (col2fld[c] > 0) row.values[col2fld[c]] = cols[c];
        std::vector<int> filled;
        std::string why;
        if (!new_row_rules.complete(row, filled, why)) {
            cli::cmdout::print_line("IMPORT: refused -- data row " + std::to_string(data_row) +
                                    ": " + why + ". " + tail);
            return false;
        }
        for (const int fi : filled) fills.emplace_back(fi, row.values[fi]);
        return true;
    };

    // PASS ONE: read and check every row before the first append (2026-12-08).
    // A refusal leaves the table exactly as it was -- stricter than VFP's
    // APPEND FROM, which keeps the rows written before the bad one.
    //
    // STREAMED, NOT HELD (ruling B-g, 2026-12-14). Pass one used to keep every
    // parsed row in memory for pass two, so memory grew with the file. Now it
    // only checks; pass two reads the file again from the start and gates each
    // row a second time. The gate is deterministic, so the second answer is
    // the first one. The table fence is held across both passes.
    // DQ-0149 K3: the new rows may not repeat a key, against the stored rows
    // or each other. Only the key fields of each row are held, so memory grows
    // with the key, not the file. A key field the append mints is not checked.
    std::set<int> key_fields;
    if (dottalk::keys::key_check_enabled()) {
        for (const auto& k : dottalk::keys::write_keys(a))
            for (const auto& f : k.fields) {
                const int fi = predicates::field_index_ci(a, f);
                if (fi > 0) key_fields.insert(fi);
            }
    }
    // AIF-184 FK2: the reference fields too, for the same one check.
    for (const auto& f : dottalk::fkeys::referencing_fields(a)) {
        const int fi = predicates::field_index_ci(a, f);
        if (fi > 0) key_fields.insert(fi);
    }
    std::vector<dottalk::keys::KeyChange> import_checks;   // held until the rows are in
    std::vector<dottalk::keys::RowWrite> key_rows;
    std::uint64_t key_next = a.recCount64();

    std::size_t data_rows = 0;
    while (csv::read_record(in, record)) {
        auto cols = split_import_csv_record(record, false);
        if (cols.empty()) continue;
        ++data_rows;
        if (!gate_row(cols, data_rows, "Nothing was imported.")) return;
        if (!complete_row(cols, data_rows, "Nothing was imported.")) return;
        // PER-ROW CHECKS GO HERE (triggers): the row is complete,
        // the table fence is held, and nothing has been written.
        if (!key_fields.empty()) {
            dottalk::keys::RowWrite w;
            w.new_recno = ++key_next;
            w.row.from_current = false;
            for (std::size_t c = 0; c < cols.size() && c < col2fld.size(); ++c)
                if (key_fields.count(col2fld[c])) w.row.values[col2fld[c]] = cols[c];
            for (const auto& f : fills)
                if (key_fields.count(f.first)) w.row.values[f.first] = f.second;
            dottalk::keys::mark_minted(a, w.row);
            key_rows.push_back(std::move(w));
        }
    }
    if (!key_rows.empty()) {
        dottalk::keys::KeyRefusal refusal;
        std::string kerr;
        if (!dottalk::keys::check_writes(a, key_rows, import_checks, refusal, kerr)) {
            std::string line = "IMPORT: refused -- " +
                (kerr.empty() ? refusal.message() : ("the key check could not run: " + kerr));
            if (kerr.empty() && refusal.other_recno > a.recCount64())
                line += " (record " + std::to_string(refusal.other_recno) + " is a row of this import)";
            cli::cmdout::print_line(line + ".");
            return;
        }
    }
    key_rows.clear();
    counting = false;
    in.clear();
    in.seekg(0, std::ios::beg);
    if (!in || !csv::read_record(in, record)) {
        cli::cmdout::print_line("IMPORT: could not re-read " + csvfile +
                                " for the write pass. Nothing was imported.");
        return;
    }

    // PASS TWO: append through the shared row writer (cli/bulk_rows.hpp).
    // Bulk when the table has no memo field and no attached index; otherwise
    // the per-row path, which stores memo text and keeps the index current
    // exactly as before. DOTTALK_BULK=0 forces the per-row path.
    const std::uint64_t before = a.recCount64();
    // A numbered field the file has no column for (the x64 one-field key, a VFP
    // AUTOINC field) gets its number here, as APPEND gives it. The table fence
    // is held, so the numbers can be counted forward and the counter stored
    // once at the end. Until 2026-12-30 these rows were left without a number.
    struct Numbered { int field1; long long next; long long step; };
    std::vector<Numbered> numbered;
    bool key_from_file = false;
    for (int f = 1; f <= static_cast<int>(a.fields().size()); ++f) {
        if (!a.isAutoIncField(f) && a.primaryFieldIndex() != f) continue;
        if (std::find(col2fld.begin(), col2fld.end(), f) != col2fld.end()) key_from_file = true;
        else numbered.push_back({f, dottalk::rowkeys::identity_peek(a, f), dottalk::rowkeys::identity_step(a, f)});
    }
    cli::bulk::Options sink_opts;
    sink_opts.writes_memo_payloads = true;
    sink_opts.per_row_append = [](DbArea& area) { return cli::fence::append_fenced(area) != 0; };
    // The raw append and writeCurrent() run no index hooks; put each row's
    // keys into every attached tag (cli/import_index.hpp, 2026-12-08).
    sink_opts.per_row_after_write = [](DbArea& area) { return cli::importidx::index_appended_row(area); };
    cli::bulk::RowSink sink(a, std::move(sink_opts));
    const bool bulk = sink.path() == cli::bulk::Path::Bulk;
    if (!sink.ok()) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::ImportAppendFailedText);
        return;
    }

    std::uint64_t written = 0;
    std::size_t row_no = 0;
    bool stopped = false;
    while (!stopped && csv::read_record(in, record)) {
        auto cols = split_import_csv_record(record, false);
        if (cols.empty()) continue;
        ++row_no;
        if (row_no > data_rows) break;   // the file grew between passes
        // Only a file changed between the passes can refuse here.
        constexpr const char* kChanged =
            "The file changed during the import; rows before this one were imported.";
        if (!gate_row(cols, row_no, kChanged) || !complete_row(cols, row_no, kChanged)) {
            stopped = true;
            break;
        }
        if (!sink.stage()) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::ImportAppendFailedText);
            break;
        }
        const std::string recno_text = std::to_string(before + written + 1);
        for (size_t c = 0; c < cols.size() && c < col2fld.size(); ++c) {
            int fi = col2fld[c];
            if (fi <= 0) continue;
            std::string import_err;
            if (!dottalk::cli::memo_field_store::store_user_value(a, fi, cols[c], import_err)) {
                cli::cmdout::print_prefixed_message(
                    "IMPORT", dottalk::helpdata::MessageId::ImportStoreErrorText,
                    {{"detail", import_err},
                     {"recno", recno_text},
                     {"column", std::to_string(c + 1)}});
                stopped = true;
                break;
            }
        }
        for (const auto& f : fills) {
            if (a.fieldIsNullable(f.first)) (void)a.setFieldNull(f.first, false);
            (void)sink.set(f.first, f.second);
        }
        for (const auto& n : numbered) (void)sink.set(n.field1, std::to_string(n.next));
        // A store that failed after the gate (a memo backend error) stops the
        // import; before 2026-12-08 the half-filled row was written and counted.
        if (stopped) break;
        if (!sink.commit()) {
            cli::cmdout::print_message(
                dottalk::helpdata::MessageId::ImportWriteFailedText,
                {{"recno", recno_text}});
            break;
        }
        ++written;
        for (auto& n : numbered) n.next += n.step;
    }
    const bool finished = sink.finish();
    if (written > 0) {
        for (const auto& n : numbered) dottalk::rowkeys::identity_written(a, n.field1, n.next - n.step);
        // Keys the file brought, in any order: the counter goes above them all.
        if (key_from_file) dottalk::rowkeys::identity_secure(a);
    }
    const std::uint64_t imported_rows = bulk ? (a.recCount64() - before) : written;
    if (bulk && !finished) {
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::ImportWriteFailedText,
            {{"recno", std::to_string(a.recCount64() + 1)}});
    }
    const int imported = static_cast<int>(imported_rows);
    const int index_misses = static_cast<int>(sink.index_misses());
    if (index_misses > 0) {
        const int area0 = cli::slot_of_area(&a);
        if (area0 >= 0) dottalk::table::set_stale(area0, true);
        cli::cmdout::print_line(
            "IMPORT: WARNING -- " + std::to_string(index_misses) +
            " imported row(s) are not in the attached index; the order is marked stale. "
            "Rebuild it (BUILDLMDB YES for a CDX, REINDEX otherwise) before relying on it.");
    }
    rounded_times.report([&](std::size_t k) { return textio::trim(a.fields()[k].name); },
                         [](const std::string& l) { cli::cmdout::print_line(l); });
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::ImportedCountText,
        {{"count", std::to_string(imported)}, {"file", csvfile}});
}



