// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_append.cpp -- APPEND
//
// Supported forms:
//   APPEND
//   APPEND RAW
//   APPEND MANY <count>
//   APPEND RAW MANY <count>
//   APPEND <count>
//   APPEND MEMO <field> FROM <file> [OVERWRITE]   (x64 BLOB fields, DQ-0084 B1)
//
// Behavior:
//   APPEND              -> smart append (keys + inline active index update)
//   APPEND RAW          -> raw one-record append (keys, no inline index update)
//   APPEND MANY <n>     -> smart batch append under one lock
//   APPEND RAW MANY <n> -> raw batch append under one lock
//   APPEND <n>          -> shorthand for APPEND MANY <n>

// @dottalk.usage v1
// owner: DOT|APPEND
// command: APPEND
// category: data
// status: supported
// noargs: mutate
// effect: mutate
// mutates: table-data index memo record-pointer
// usage-access: APPEND USAGE
// summary:
//   Append one or more blank records to the current table, using smart append
//   paths that maintain keys and active indexes, or raw append paths when requested.
//
// usage:
//   APPEND USAGE
//   APPEND
//   APPEND <count>
//   APPEND MANY <count>
//   APPEND RAW
//   APPEND RAW MANY <count>
//   APPEND MEMO <field> FROM <file> [OVERWRITE]
//
// notes:
//   APPEND with no arguments appends one blank record through the shared smart append path.
//   APPEND <count> is shorthand for APPEND MANY <count>.
//   APPEND MANY <count> performs smart batch append under one lock.
//   APPEND MANY <count> WRITES IN BULK WHEN NO INDEX IS ATTACHED (2026-12-15,
//   bulk-write lane PR 4). The first row is appended and given its keys as
//   before; every later row is staged through the shared row writer
//   (cli/bulk_rows.hpp) with each minted key counted forward from the first
//   row's value, instead of one table scan per key field per row. The file is
//   byte-identical to the row-by-row path, which still runs with an index
//   attached, with APPEND TRACE on, or with DOTTALK_BULK=0.
//   APPEND RAW appends one record without inline index update.
//   APPEND RAW MANY <count> performs raw batch append under one lock.
//   Count values must be positive integers.
//   A NEW ROW OBEYS THE FIELD RULES (AIF-184 RD2, 2026-12-23 PT). Each field
//   with a DEFAULT rule gets it. If a REQUIRED field is then still blank,
//   APPEND is refused, names the fields and writes nothing. Use TABLE ON,
//   APPEND, REPLACE, COMMIT instead, or SQLSEL INSERT. A table with neither
//   rule gets blank rows as before.
//   UNDER TABLE ON THE NEW ROW WAITS FOR COMMIT (all forms but MEMO). It has a
//   row number past the end of the file, REPLACE changes it, DISPLAY shows it,
//   GOTO <n> returns to it, and ROLLBACK removes it. Defaults, numbered keys
//   and the REQUIRED check come at COMMIT. LIST, COUNT and RECCOUNT() do not
//   see it before that. Before RD2 the row was written at once and ROLLBACK
//   left it in the file.
//   APPEND MEMO <field> FROM <file> [OVERWRITE] (DQ-0084 phase B1, 2026-12-18 PT)
//   reads a file's bytes into an x64 BLOB (W) field of the current record: on
//   the end of the current value, or in place of it with OVERWRITE (as VFP's
//   APPEND MEMO). The bytes become a new Binary object in the table's .dtx and
//   the slot is written through the REPLACE funnel. Refused above SET BLOBMAX
//   (default 1 GiB), for an x64 text memo (use REPLACE) and on FoxPro/VFP
//   tables (lane AIF-180). COPY MEMO <field> TO <file> is the pair. Body:
//   cli::append_memo in cmd_copy_memo.cpp.
//   APPEND is a table-data mutation command; do not classify it as read-only.
//
// risk:
//   writes_dbf_records: yes
//   appends_records: yes
//   updates_indexes: smart append paths
//   writes_memo_sidecar: APPEND MEMO (a new Binary object in the .dtx)
//   raw_path_skips_inline_index_update: yes
//   one_lock_batch: MANY forms
//   requires_open_table: yes
//
// related:
//   APPEND_BLANK
//   REPLACE
//   MULTIREP
//   TABLE
//   COMMIT
//

#include "cli/cmd_copy_memo.hpp"   // cli::append_memo (APPEND MEMO)

#include <cctype>
#include <vector>
#include <cstdint>
#include <limits>
#include <sstream>
#include <string>

#include "xbase.hpp"
#include "cli/command_output.hpp"
#include "cli/append_support.hpp"

namespace
{
    static std::string upcase_copy(std::string s)
    {
        for (char& ch : s)
            ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        return s;
    }


    static bool is_append_usage_request(const std::string& raw)
    {
        std::string t = upcase_copy(raw);
        while (!t.empty() && std::isspace(static_cast<unsigned char>(t.front()))) t.erase(t.begin());
        while (!t.empty() && std::isspace(static_cast<unsigned char>(t.back()))) t.pop_back();

        if (t.rfind("APPEND ", 0) == 0) {
            t = t.substr(7);
            while (!t.empty() && std::isspace(static_cast<unsigned char>(t.front()))) t.erase(t.begin());
        }

        return t == "USAGE" || t == "HELP" || t == "?";
    }

    static void print_append_usage()
    {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::AppendUsageText);
    }

    static bool parse_count_token(const std::string& s, std::size_t& out)
    {
        if (s.empty()) return false;

        for (unsigned char ch : s)
            if (!std::isdigit(ch)) return false;

        try
        {
            const unsigned long long v = std::stoull(s);
            if (v == 0) return false;
            if (v > static_cast<unsigned long long>(std::numeric_limits<std::size_t>::max()))
                return false;

            out = static_cast<std::size_t>(v);
            return true;
        }
        catch (...)
        {
            return false;
        }
    }
}

void cmd_APPEND(xbase::DbArea& A, std::istringstream& iss)
{
    const std::string raw_args = iss.str();
    if (is_append_usage_request(raw_args))
    {
        print_append_usage();
        return;
    }

    std::string tok1;
    if (!(iss >> tok1))
    {
        std::istringstream none;
        (void)dottalk_append_blank_core(A, none);
        return;
    }

    std::size_t count = 0;
    if (parse_count_token(tok1, count))
    {
        (void)dottalk_append_many_core(A, count);
        return;
    }

    const std::string u1 = upcase_copy(tok1);

    if (u1 == "MEMO")
    {
        std::vector<std::string> tok{tok1};
        std::string w;
        while (iss >> w)
        {
            if (w.size() >= 2 && (w.front() == '"' || w.front() == '\'') && w.back() == w.front())
                w = w.substr(1, w.size() - 2);
            tok.push_back(w);
        }
        ::cli::append_memo(A, tok);
        return;
    }

    if (u1 == "RAW")
    {
        std::string tok2;
        if (!(iss >> tok2))
        {
            std::uint32_t rn = 0;
            (void)dottalk_append_blank_raw(A, rn);
            return;
        }

        const std::string u2 = upcase_copy(tok2);

        if (u2 == "MANY")
        {
            std::string tok3;
            if (!(iss >> tok3))
            {
                cli::cmdout::print_message(dottalk::helpdata::MessageId::AppendUsageRawManyLine);
                return;
            }

            if (!parse_count_token(tok3, count))
            {
                cli::cmdout::print_prefixed_message(
                    "APPEND",
                    dottalk::helpdata::MessageId::AppendInvalidCount,
                    {{"value", tok3}});
                return;
            }

            (void)dottalk_append_many_raw(A, count);
            return;
        }

        cli::cmdout::print_message(dottalk::helpdata::MessageId::AppendUsageRawSummaryLine);
        return;
    }

    if (u1 == "MANY")
    {
        std::string tok2;
        if (!(iss >> tok2))
        {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::AppendUsageManyLine);
            return;
        }

        if (!parse_count_token(tok2, count))
        {
            cli::cmdout::print_prefixed_message(
                "APPEND",
                dottalk::helpdata::MessageId::AppendInvalidCount,
                {{"value", tok2}});
            return;
        }

        (void)dottalk_append_many_core(A, count);
        return;
    }

    print_append_usage();
}
