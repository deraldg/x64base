// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: the SET AUTOINC command (declare, list and end a field the table numbers)
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: supported

// @dottalk.usage.voluntary v1
// NOT UNDER CONTRACT -- voluntary description, offered not promised.
// The binding identity for this surface is the @dottalk.subusage
// contract on its ladder arm in src/cli/cmd_set.cpp.
// owner: DOT|SET AUTOINC
// documents: SET AUTOINC
// category: constraints
// status: supported
// noargs: report
// effect: configure
// mutates: table-header (VFP); the key catalog (dBASE, FoxPro 2.6)
// usage-access: SET AUTOINC USAGE
// summary:
//   Declare the field whose value the table numbers on every new row.
//
// usage:
//   SET AUTOINC
//   SET AUTOINC USAGE
//   SET AUTOINC FIELD <name> [NEXT <n>] [STEP <s>]
//   SET AUTOINC FIELD <name> OFF
//
// notes:
//   AUTOINC plan, step A2 (owner 2026-12-25 PT, rulings A-a..A-e). The number
//     is kept in the table file: in a VFP table, in the field's own descriptor,
//     exactly as Visual FoxPro stores it.
//   A VFP AUTOINC field is an integer (I) field that does not allow NULL.
//   Step A3: a dBASE or FoxPro 2.6 file has no room for it, so its counter is a
//     row of SYSKEYSEQ in the table's database (cli/autoinc_catalog.hpp). The
//     field is numeric (N) without decimals; a table with no database is refused.
//   One AUTOINC field per table. A table made by Visual FoxPro may have more;
//     all of them are numbered.
//   Declared on a table with rows, numbering starts one above the highest
//     number in the field, deleted rows included. NEXT may start it higher,
//     never lower; the counter never goes back, and PACK and ZAP keep it.
//   The field is read-only from then on, as in Visual FoxPro.
//   An x64 table numbers its one-field primary key instead:
//     SET UNIQUE FIELD <name> PRIMARY.
//
// risk:
//   mutates_table_header: yes
//   writes_files: SYSKEYSEQ in the database's schemas folder (dBASE, FoxPro 2.6)
//   mutates_table_data: no
//
// related:
//   SET UNIQUE
//   CREATE
//   APPEND
//

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <sstream>
#include <string>

#include "xbase.hpp"
#include "xbase_64.hpp"
#include "xbase_field_getters.hpp"
#include "xbase_locks.hpp"
#include "cli/command_output.hpp"
#include "cli/row_key_plan.hpp"

namespace {

using cli::cmdout::print_line;

std::string upcopy(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

void usage()
{
    print_line("Usage:");
    print_line("  SET AUTOINC");
    print_line("  SET AUTOINC FIELD <name> [NEXT <n>] [STEP <s>]   (the table numbers this field)");
    print_line("  SET AUTOINC FIELD <name> OFF");
    print_line("Notes:");
    print_line("  - A VFP table: an integer (I) field. The table file keeps the next number.");
    print_line("  - A dBASE or FoxPro 2.6 table: a numeric (N) field without decimals. The table must be");
    print_line("    in a database; the next number is kept in its key catalog (schemas/SYSKEYSEQ).");
    print_line("  - An x64 table numbers its primary key: SET UNIQUE FIELD <name> PRIMARY.");
}

void refuse(const std::string& why) { print_line("SET AUTOINC: refused -- " + why + ". Nothing was changed."); }

bool whole_number(const std::string& t, long long& out)
{
    try {
        std::size_t used = 0;
        out = std::stoll(t, &used);
        return used == t.size();
    } catch (...) { return false; }
}

std::string field_name(const xbase::DbArea& A, int f1)
{
    return A.fields()[static_cast<std::size_t>(f1 - 1)].name;
}

std::string status_line(xbase::DbArea& A, int f1)
{
    long long next = 0;
    int step = 1;
    if (!A.readAutoInc(f1, next, step)) return "AUTOINC " + field_name(A, f1) + ": the counter could not be read";
    return "AUTOINC " + field_name(A, f1) + ": next " + std::to_string(next) + ", step " + std::to_string(step);
}

// Rows whose field is blank or 0: written before the field was declared.
std::uint64_t rows_without_a_number(xbase::DbArea& A, int f1)
{
    const std::uint64_t save = A.recno64();
    std::uint64_t n = 0;
    for (std::uint64_t r = 1; r <= A.recCount64(); ++r) {
        if (!A.gotoRec64(r) || !A.readCurrent()) continue;
        long long v = 0;
        if (!whole_number(A.get(f1), v) || v == 0) ++n;
    }
    if (save > 0) { A.gotoRec64(save); A.readCurrent(); }
    return n;
}

} // namespace

void cmd_SET_AUTOINC(xbase::DbArea& A, std::istringstream& in)
{
    std::string word;
    const bool any = static_cast<bool>(in >> word);
    if (any && upcopy(word) != "FIELD") { usage(); return; }
    if (!A.isOpen()) { print_line("SET AUTOINC: no table is open."); return; }

    if (!any) {
        A.refreshAutoInc();
        if (!A.hasAutoIncField()) { print_line("AUTOINC: (none)"); return; }
        for (int f = 1; f <= static_cast<int>(A.fields().size()); ++f)
            if (A.isAutoIncField(f)) print_line(status_line(A, f));
        return;
    }

    std::string name;
    if (!(in >> name)) { usage(); return; }
    const int f1 = xfg::resolve_field_index_std(A, name) + 1;
    if (f1 < 1) { refuse("there is no field " + upcopy(name)); return; }
    name = field_name(A, f1);

    bool off = false, has_next = false, has_step = false;
    long long next = 0, step = 1;
    while (in >> word) {
        const std::string U = upcopy(word);
        std::string value;
        if (U == "OFF" && !has_next && !has_step) {
            off = true;
        } else if (U == "NEXT" && !off && !has_next && (in >> value)) {
            if (!whole_number(value, next)) { refuse("NEXT needs a whole number, not " + value); return; }
            has_next = true;
        } else if (U == "STEP" && !off && !has_step && (in >> value)) {
            if (!whole_number(value, step) || step < 1 || step > 255) {
                refuse("STEP must be 1 to 255");
                return;
            }
            has_step = true;
        } else {
            usage();
            return;
        }
    }

    if (A.versionByte() == xbase::DBF_VERSION_64) {
        refuse("an x64 table numbers its primary key; use SET UNIQUE FIELD " + name + " PRIMARY");
        return;
    }

    // The header or the catalog changes, and another session's open copy would not see it.
    xbase::locks::ExclusiveTableHold hold;
    std::string err;
    if (!hold.acquire(A, &err)) { refuse("the table is in use (" + err + ")"); return; }

    A.refreshAutoInc();
    if (off) {
        if (!A.isAutoIncField(f1)) { refuse(name + " is not an AUTOINC field"); return; }
        if (!A.clearAutoIncDurable(f1, &err)) { refuse(err); return; }
        print_line("AUTOINC OFF for FIELD " + name + ". Its numbers stay; new rows leave it blank.");
        return;
    }

    for (int f = 1; f <= static_cast<int>(A.fields().size()); ++f) {
        if (f != f1 && A.isAutoIncField(f)) {
            refuse("this table already numbers " + field_name(A, f) + ", and a table has one AUTOINC field");
            return;
        }
    }

    // Ruling A-c: start above every number in the table, and never go back.
    long long lowest = dottalk::rowkeys::identity_first_free(A, f1);
    if (A.isAutoIncField(f1)) {
        long long held = 0;
        int held_step = 1;
        if (!A.readAutoInc(f1, held, held_step)) { refuse("the counter could not be read"); return; }
        lowest = std::max(lowest, held);
        if (!has_step) step = held_step;
    }
    if (!has_next) next = lowest;
    if (next < lowest) {
        refuse("NEXT " + std::to_string(next) + " is too low; the lowest free number is " + std::to_string(lowest));
        return;
    }
    if (!A.setAutoIncDurable(f1, next, static_cast<int>(step), &err)) { refuse(name + ": " + err); return; }
    print_line(status_line(A, f1));
    if (const std::uint64_t blank = rows_without_a_number(A, f1); blank > 0)
        print_line("  " + std::to_string(blank) + " existing row(s) have no number, and stay that way.");
}
