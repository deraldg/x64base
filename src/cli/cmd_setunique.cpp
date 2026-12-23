// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// SET UNIQUE FIELD <name> ON|OFF
// Lists current unique fields if called without args.

// @dottalk.usage.voluntary v1
// NOT UNDER CONTRACT -- voluntary description, offered not promised.
// Nothing verifies this block and nothing may fail because of it.
// The binding identity for this surface is the @dottalk.subusage
// contract on its ladder arm in src/cli/cmd_set.cpp.
// owner: DOT|SET UNIQUE
// documents: SET UNIQUE
// category: constraints
// status: supported
// noargs: report
// effect: configure
// mutates: unique-field-registry
// usage-access: SET UNIQUE USAGE
// summary:
//   Report or configure per-table unique-field registry entries.
//
// usage:
//   SET UNIQUE
//   SET UNIQUE USAGE
//   SET UNIQUE FIELD <name> ON
//   SET UNIQUE FIELD <name> OFF
//   SET UNIQUE FIELD <name> PRIMARY
//
// notes:
//   SET UNIQUE with no arguments lists current unique fields, then (DQ-0149
//     K2) the table's multi-field PRIMARY key and its UNIQUE keys, if any.
//   FIELD <name> ON marks a field as unique in the registry.
//   FIELD <name> OFF clears the unique marker.
//   WHERE THE MARKER LIVES (AIF-184 P4, 2026-12-08). In a database that keeps
//     its rules in SYSRULE/SYSRULEBIND, ON|OFF writes the field binding's
//     UNIQUE_FLG, so it survives a restart and is read by SET UNIQUE, VALIDATE
//     UNIQUE and APPEND minting; RULE BIND keeps the flag and RULE UNBIND keeps
//     a flag-only row. A database whose rules are still text files is never
//     converted implicitly (owner ruling A; opt-in conversion is AIF-185).
//   FIELD <name> PRIMARY designates the table's primary key (implies ON):
//     the designation is stamped DURABLY into the x64 field header
//     (AIF-156, 2026-09-07) and REFUSED where the header cannot carry it
//     (VFP/classic flavors). A primary key is minted at append and never
//     edited afterwards; the write funnel enforces that from then on.
//     (This spelling shipped 2026-09-06 and was undocumented here until
//     2026-09-23 -- the gap PKP_G1's comment recorded.)
//   This mutates uniqueness metadata only (registry, or the rule catalog as
//   above); it does not rewrite table records.
//
// risk:
//   mutates_unique_registry: yes
//   mutates_table_data: no
//
// related:
//   SET
//   FIELDMGR
//   CREATE
//

#include "cli/key_index.hpp"
#include <sstream>
#include <string>
#include <algorithm>

#include "xbase.hpp"
#include "textio.hpp"
#include "cli/command_output.hpp"
#include "cli/unique_registry.hpp"
#include "cli/rule_catalog.hpp"        // AIF-184 P4
#include "cli/rule_catalog_write.hpp"
#include <iostream>
#include "xbase_field_getters.hpp"
#include "help/helpdata_messages.hpp"

using namespace textio;

static inline std::string upcopy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char c){ return static_cast<char>(std::toupper(c)); });
    return s;
}


static void print_setunique_usage()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::SetUniqueUsageText);
}

void cmd_SET_UNIQUE(xbase::DbArea& A, std::istringstream& in) {
    std::string tok1;
    if (!(in >> tok1)) {
        // DQ-0149 K2: after the unique fields, the table's multi-field keys
        // (a PRIMARY key of 2..15 parts, UNIQUE keys from SYSKEY), one line
        // each. Printed only when the table has any, so this form's output for
        // every other table is unchanged.
        const auto print_keys = [&]() {
            if (!A.isOpen()) return;
            for (const auto& k : dottalk::keys::table_keys(A)) {
                std::cout << "  " << k.kind << " KEY " << k.name << ": " << dottalk::keys::join_fields(k)
                          << " (refused by REPLACE, COMMIT and SQLSEL so far)\n";
            }
        };
        auto fields = unique_reg::list_unique_fields(A);
        if (fields.empty()) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetUniqueNoneText);
            print_keys();
            return;
        }

        const std::string prim = unique_reg::primary_field(A);
        std::string joined;
        for (size_t i = 0; i < fields.size(); ++i) {
            if (i) joined += ", ";
            joined += fields[i];
            if (!prim.empty() && fields[i] == prim) joined += " (PRIMARY)";
        }
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SetUniqueFieldsText,
            {{"fields", joined}});
        print_keys();
        return;
    }

    const std::string U1 = upcopy(tok1);
    if (U1 == "USAGE" || U1 == "HELP" || U1 == "?") {
        print_setunique_usage();
        return;
    }
    if (U1 != "FIELD") {
        print_setunique_usage();
        return;
    }

    std::string fname, onoff;
    if (!(in >> fname >> onoff)) {
        print_setunique_usage();
        return;
    }

    const std::string Uon = upcopy(onoff);
    if (Uon == "PRIMARY") {
        // AIF-074 P1.1: PRIMARY designates the table's primary key (implies ON).
        //
        // AIF-156: THE DESIGNATION IS NOW WRITTEN INTO THE FILE, and this
        // command REFUSES if it cannot be. Falling back to the process-local
        // map when the header cannot carry the flag would mint exactly the
        // defect this change removes -- a key that holds until you quit, which
        // is worse than no key, because it looks like one. A VFP or classic
        // table has nowhere in its header to record this; that is a consequence
        // of the ruling that the designation lives in the x64 header, and the
        // right place to learn it is here, at the moment somebody asks.
        const int field1 = xfg::resolve_field_index_std(A, fname);
        if (field1 < 0) {
            cli::cmdout::print_prefixed_message(
                "SET UNIQUE", dottalk::helpdata::MessageId::SetUniqueFieldStatusText,
                {{"state", "no such field"}, {"field", upcopy(fname)}});
            return;
        }

        std::string stamp_err;
        if (!A.setFieldPrimaryDurable(field1 + 1, true, &stamp_err)) {
            cli::cmdout::print_prefixed_message(
                "SET UNIQUE", dottalk::helpdata::MessageId::SetUniqueFieldStatusText,
                {{"state", "REFUSED -- " + stamp_err},
                 {"field", upcopy(fname)}});
            return;
        }

        // The map is a cache behind the file now, kept in step so an in-session
        // listing agrees with what was just written.
        unique_reg::set_primary_field(A, fname);
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SetUniqueFieldStatusText,
            {
                {"state", "PRIMARY"},
                {"field", upcopy(fname)}
            });
        return;
    }
    if (Uon != "ON" && Uon != "OFF") {
        print_setunique_usage();
        return;
    }

    // AIF-184 P4 (R-f): a database that keeps its rules in SYSRULE/SYSRULEBIND
    // holds the declaration durably, on the field's binding (UNIQUE_FLG). Any
    // other database keeps today's session-only behaviour; an ordinary command
    // never converts a text-ruled database (pending the owner's ruling).
    std::string stored_in;
    if (dottalk::constraints::rules::own_database_is_catalog(A)) {
        const int field1 = xfg::resolve_field_index_std(A, fname);
        if (field1 < 0) {
            cli::cmdout::print_prefixed_message(
                "SET UNIQUE", dottalk::helpdata::MessageId::SetUniqueFieldStatusText,
                {{"state", "no such field"}, {"field", upcopy(fname)}});
            return;
        }
        const std::string dir = dottalk::constraints::rules::own_schemas_dir_for_area(A);
        bool changed = false;
        std::string err;
        if (!dottalk::constraints::rules::write::set_unique(
                dir, dottalk::constraints::rules::table_name_for_area(A), fname, Uon == "ON", changed, err)) {
            cli::cmdout::print_prefixed_message(
                "SET UNIQUE", dottalk::helpdata::MessageId::SetUniqueFieldStatusText,
                {{"state", "REFUSED -- " + err}, {"field", upcopy(fname)}});
            return;
        }
        stored_in = dir;
    }

    // The session map holds only what no database holds: a declaration the
    // catalog took is NOT cached too, or it would outlive the catalog row and
    // follow the next same-named table into its APPEND (measured: RULES_DB's
    // RLA minted CODE after this spec's RLA declared it). OFF always clears.
    if (stored_in.empty() || Uon == "OFF") unique_reg::set_unique_field(A, fname, Uon == "ON");
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::SetUniqueFieldStatusText,
        {
            {"state", Uon == "ON" ? "ON" : "OFF"},
            {"field", upcopy(fname)}
        });
    if (!stored_in.empty()) std::cout << "  stored in " << stored_in << "\n";
}


