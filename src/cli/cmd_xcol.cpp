// @dottalk.file v1
// subsystem: cli
// layer: command
// owns:
// project: project.x64base.runtime
// lane: columnar_storage
// owner: member.derald
// status: supported

// src/cli/cmd_xcol.cpp
// BUILDCOL / DROPCOL -- build or remove the column copy (<table>.xcol) of the
// current x64 table. Columnar storage phase C1b (white paper option C,
// docs/maintenance/lanes/columnar_storage/X64BASE_COLUMNAR_C1_PLAN_V1.md).
//
// The row table stays the truth. The column copy is rebuildable at any time,
// so DROPCOL never loses data and a damaged or stale copy is simply rebuilt.
// Format and freshness rules: include/cli/xcol_store.hpp.

// @dottalk.usage v1
// owner: DOT|BUILDCOL
// command: BUILDCOL
// category: index
// status: supported
// noargs: mutate
// effect: rebuild
// mutates: filesystem
// usage-access: BUILDCOL USAGE
// summary:
//   Build (or rebuild) the column copy <table>.xcol of the current x64 table.
//
// usage:
//   BUILDCOL USAGE
//   BUILDCOL
//   BUILDCOL FIELDS <field> [, <field> ...]
//   BUILDCOL [FIELDS ...] VERIFY
//   BUILDCOL STATUS
//   BUILDCOL VERIFY ONLY
//   BUILDCOL SKIP ON|OFF
//   BUILDCOL TRACE ON|OFF
//
// examples:
//   BUILDCOL
//   BUILDCOL FIELDS AMOUNT, REGION VERIFY
//   BUILDCOL STATUS
//
// notes:
//   Without FIELDS every field with a column form is copied (C N F D L I Y T);
//   memo and BLOB fields (M W) are skipped and named in the report.
//   VERIFY re-reads every value of the new copy against the table.
//   STATUS prints one line: fresh, stale (which stamp moved) or absent.
//   VERIFY ONLY checks an existing copy without rebuilding it.
//   SKIP ON|OFF turns block skipping (columnar C2a) on or off for this session:
//   a whole-table FOR scan passes over blocks whose min/max make the condition
//   false for every row, when the copy is fresh. TRACE ON prints one
//   "XCOL: skipped k of n blocks" line per such scan. Environment defaults:
//   DOTTALK_XCOL_SKIP=0 (off), DOTTALK_XCOL_TRACE=1 (on).
//   The build holds the table lock and refuses if the table changes under it.
//   The file is written beside the table and renamed into place when complete.
//
// risk:
//   requires_open_table: yes except usage
//   destructive: no -- replaces only the rebuildable .xcol file
//   mutates_table_file: no
//
// related:
//   DROPCOL
//   MERGECOL
//   STATUS
//   BUILDLMDB

// @dottalk.usage v1
// owner: DOT|DROPCOL
// command: DROPCOL
// category: index
// status: supported
// noargs: mutate
// effect: remove
// mutates: filesystem
// usage-access: DROPCOL USAGE
// summary:
//   Remove the column copy <table>.xcol of the current table.
//
// usage:
//   DROPCOL USAGE
//   DROPCOL
//
// notes:
//   Nothing is lost: the copy is rebuilt from the table by BUILDCOL.
//   Says so plainly when there is no copy to remove.
//
// risk:
//   requires_open_table: yes except usage
//   destructive: no -- the copy is derived data
//   mutates_table_file: no
//
// related:
//   BUILDCOL
//   MERGECOL

// @dottalk.usage v1
// owner: DOT|MERGECOL
// command: MERGECOL
// category: index
// status: supported
// noargs: mutate
// effect: rebuild
// mutates: filesystem
// usage-access: MERGECOL USAGE
// summary:
//   Fold the record of changed rows (<table>.xcold) into the column copy.
//
// usage:
//   MERGECOL USAGE
//   MERGECOL
//   MERGECOL VERIFY
//
// examples:
//   MERGECOL
//   MERGECOL VERIFY
//
// notes:
//   Columnar C3c (ruling C3-e). Only the blocks holding a row changed since
//   the copy was built, and the rows appended since, are encoded from the
//   table; every other block is taken from the old copy. The new copy is the
//   one BUILDCOL would write (VERIFY agrees), written beside the table and
//   renamed into place; the record of changes is removed only after that.
//   Refused, with the reason, when the record does not cover every write
//   (a crash, PACK, a writer without the hook): run BUILDCOL instead.
//   Says so and writes nothing when the copy is already fresh.
//   The trace suggests MERGECOL once more than a quarter of the blocks changed.
//
// risk:
//   requires_open_table: yes except usage
//   destructive: no -- replaces only the rebuildable .xcol file
//   mutates_table_file: no
//
// related:
//   BUILDCOL
//   DROPCOL
//   STATUS

#include <cctype>
#include <cstdio>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

#include "xbase.hpp"
#include "cli/xcol_store.hpp"
#include "command_output.hpp"

namespace {

std::string up(std::string s)
{
    for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

void buildcol_usage()
{
    cli::cmdout::print_line("Usage: BUILDCOL [FIELDS <field> [, <field> ...]] [VERIFY]");
    cli::cmdout::print_line("       BUILDCOL STATUS | BUILDCOL VERIFY ONLY | BUILDCOL SKIP ON|OFF | BUILDCOL TRACE ON|OFF | BUILDCOL USAGE");
    cli::cmdout::print_line("  Builds the column copy <table>.xcol of the current x64 table.");
}

void print_verify(xbase::DbArea& A)
{
    const cli::xcol::VerifyReport v = cli::xcol::verify(A);
    if (v.ok) {
        cli::cmdout::print_line("BUILDCOL VERIFY: PASS, " + std::to_string(v.rows) + " rows, " +
                                std::to_string(v.values) + " values match the table");
    } else {
        cli::cmdout::print_line("BUILDCOL VERIFY: FAIL, " + v.error);
    }
}

} // namespace

void cmd_BUILDCOL(xbase::DbArea& A, std::istringstream& S)
{
    std::string rest;
    std::getline(S, rest);
    // Commas separate field names; treat them as spaces for tokenising.
    for (auto& c : rest) if (c == ',') c = ' ';
    std::istringstream in(rest);
    std::vector<std::string> toks;
    for (std::string t; in >> t;) toks.push_back(t);

    if (!toks.empty() && (up(toks[0]) == "USAGE" || up(toks[0]) == "HELP" || toks[0] == "?")) {
        buildcol_usage();
        return;
    }
    if (!A.isOpen()) {
        cli::cmdout::print_line("BUILDCOL: no table is open in this area.");
        return;
    }
    if (toks.size() == 1 && up(toks[0]) == "STATUS") {
        const std::string line = cli::xcol::status_line(A);
        cli::cmdout::print_line(line.empty() ? std::string("XCOL        : absent") : line);
        const std::string dl = cli::xcol::delta_line(A);
        if (!dl.empty()) cli::cmdout::print_line(dl);
        return;
    }
    if (toks.size() == 2 && (up(toks[0]) == "SKIP" || up(toks[0]) == "TRACE") &&
        (up(toks[1]) == "ON" || up(toks[1]) == "OFF")) {
        const bool on = up(toks[1]) == "ON";
        if (up(toks[0]) == "SKIP") cli::xcol::set_skip(on); else cli::xcol::set_trace(on);
        cli::cmdout::print_line("BUILDCOL: block skipping " + std::string(cli::xcol::skip_enabled() ? "ON" : "OFF") +
                                ", trace " + (cli::xcol::trace_enabled() ? "ON" : "OFF"));
        return;
    }
    if (toks.size() == 2 && up(toks[0]) == "VERIFY" && up(toks[1]) == "ONLY") {
        print_verify(A);
        return;
    }

    std::vector<std::string> fields;
    bool verify = false, in_fields = false;
    for (const auto& t : toks) {
        const std::string u = up(t);
        if (u == "FIELDS") { in_fields = true; continue; }
        if (u == "VERIFY") { verify = true; in_fields = false; continue; }
        if (!in_fields) {
            cli::cmdout::print_line("BUILDCOL: unexpected '" + t + "'. " +
                                    "Usage: BUILDCOL [FIELDS <field> [, <field> ...]] [VERIFY]");
            return;
        }
        fields.push_back(t);
    }
    if (in_fields && fields.empty()) {
        cli::cmdout::print_line("BUILDCOL: FIELDS needs at least one field name.");
        return;
    }

    const cli::xcol::BuildReport r = cli::xcol::build(A, fields);
    if (!r.ok) {
        cli::cmdout::print_line("BUILDCOL: refused, " + r.error + ". Nothing was written.");
        return;
    }
    char secs[32];
    std::snprintf(secs, sizeof secs, "%.2f", r.seconds);
    cli::cmdout::print_line("BUILDCOL: " + std::to_string(r.rows) + " rows, " +
                            std::to_string(r.columns) + " columns, " +
                            std::to_string(r.blocks) + " blocks, " +
                            std::to_string((r.file_bytes + 1023) / 1024) + " KB in " + secs + " s -> " + r.path);
    if (!r.skipped.empty()) {
        std::string s;
        for (const auto& n : r.skipped) { if (!s.empty()) s += ", "; s += n; }
        cli::cmdout::print_line("BUILDCOL: skipped (no column form): " + s);
    }
    if (verify) print_verify(A);
}

void cmd_DROPCOL(xbase::DbArea& A, std::istringstream& S)
{
    std::string t;
    S >> t;
    if (!t.empty() && (up(t) == "USAGE" || up(t) == "HELP" || t == "?")) {
        cli::cmdout::print_line("Usage: DROPCOL   (removes <table>.xcol; BUILDCOL rebuilds it)");
        return;
    }
    if (!t.empty()) {
        cli::cmdout::print_line("DROPCOL: unexpected '" + t + "'. Usage: DROPCOL");
        return;
    }
    if (!A.isOpen()) {
        cli::cmdout::print_line("DROPCOL: no table is open in this area.");
        return;
    }
    const std::string path = cli::xcol::sidecar_path(A);
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        cli::cmdout::print_line("DROPCOL: no column copy to remove (" + path + ").");
        return;
    }
    std::string err;
    if (!cli::xcol::drop(A, &err)) {
        cli::cmdout::print_line("DROPCOL: could not remove " + path + ": " + err);
        return;
    }
    cli::cmdout::print_line("DROPCOL: removed " + path);
}

void cmd_MERGECOL(xbase::DbArea& A, std::istringstream& S)
{
    std::string t;
    S >> t;
    if (!t.empty() && (up(t) == "USAGE" || up(t) == "HELP" || t == "?")) {
        cli::cmdout::print_line("Usage: MERGECOL [VERIFY]   (folds <table>.xcold into <table>.xcol; BUILDCOL rebuilds whole)");
        return;
    }
    bool verify = false;
    if (!t.empty()) {
        if (up(t) != "VERIFY") {
            cli::cmdout::print_line("MERGECOL: unexpected '" + t + "'. Usage: MERGECOL [VERIFY]");
            return;
        }
        verify = true;
        std::string extra;
        if (S >> extra) {
            cli::cmdout::print_line("MERGECOL: unexpected '" + extra + "'. Usage: MERGECOL [VERIFY]");
            return;
        }
    }
    if (!A.isOpen()) {
        cli::cmdout::print_line("MERGECOL: no table is open in this area.");
        return;
    }
    const cli::xcol::MergeReport m = cli::xcol::merge(A);
    if (!m.build.ok) {
        cli::cmdout::print_line("MERGECOL: refused, " + m.build.error + ". Nothing was written.");
        return;
    }
    if (m.already_fresh) {
        cli::cmdout::print_line("MERGECOL: the column copy is already fresh; nothing to merge (" + m.build.path + ").");
        if (verify) print_verify(A);
        return;
    }
    char secs[32];
    std::snprintf(secs, sizeof secs, "%.2f", m.build.seconds);
    cli::cmdout::print_line("MERGECOL: " + std::to_string(m.build.rows) + " rows, " +
                            std::to_string(m.build.columns) + " columns, " +
                            std::to_string(m.build.blocks) + " blocks (" +
                            std::to_string(m.encoded) + " encoded from the table, " +
                            std::to_string(m.kept) + " kept), " +
                            std::to_string((m.build.file_bytes + 1023) / 1024) + " KB in " + secs + " s -> " + m.build.path);
    if (verify) print_verify(A);
}
