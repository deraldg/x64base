// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_validate.cpp -- VALIDATE router
// Forwards subcommands like "VALIDATE UNIQUE ..." to their handlers.

// @dottalk.usage v1
// owner: DOT|VALIDATE
// command: VALIDATE
// category: validation
// status: supported
// noargs: usage
// effect: validate
// mutates: delegated-subcommand
// usage-access: VALIDATE USAGE
// summary:
//   Route validation subcommands such as VALIDATE UNIQUE to their handlers.
//
// usage:
//   VALIDATE USAGE
//   VALIDATE UNIQUE USAGE
//   VALIDATE UNIQUE FIELD <name> [IGNORE DELETED] [REPAIR] [REPORT TO <path>]
//   VALIDATE UNIQUE KEY <name>|ALL [FOR <condition>]
//   VALIDATE RULES [<field>|ALL] [FOR <condition>]
//
// examples:
//   VALIDATE UNIQUE FIELD SID
//   VALIDATE UNIQUE FIELD EMAIL IGNORE DELETED
//   VALIDATE UNIQUE FIELD SID REPAIR
//   VALIDATE UNIQUE FIELD SID REPORT TO tmp\sid_dupes.txt
//   VALIDATE UNIQUE KEY ALL
//   VALIDATE RULES
//   VALIDATE RULES CODE FOR REGION = "WEST"
//
// notes:
//   VALIDATE with no arguments prints usage.
//   VALIDATE USAGE prints usage and does not scan or repair records.
//   VALIDATE UNIQUE is delegated to the UNIQUE validator.
//   VALIDATE RULES lists, per field with a rule, how many rows break it and the
//   first of them, however the rows got in. It reads every live row whatever
//   SET FILTER says, reads what is stored (not rows waiting for COMMIT), and
//   changes nothing.
//   REPAIR may mutate field values; use it intentionally.
//
// risk:
//   scans_records: VALIDATE UNIQUE FIELD, VALIDATE RULES
//   writes_files: REPORT TO <path>
//   mutates_table_data: VALIDATE UNIQUE ... REPAIR
//
// related:
//   RULE
//   WHERE
//

#include <sstream>
#include <string>
#include <iostream>
#include <algorithm>

#include "xbase.hpp"
#include <cctype>
#include "cli/command_output.hpp"
#include "cli/rule_declare.hpp"

void cmd_VALIDATE_UNIQUE(xbase::DbArea&, std::istringstream&);


static void print_validate_usage()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::ValidateUsageText);
}

static inline std::string upcopy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char c){ return static_cast<char>(std::toupper(static_cast<unsigned char>(c))); });
    return s;
}

// VALIDATE RULES [<field>|ALL] [FOR <condition>]; `in` stands after RULES.
static void validate_rules(xbase::DbArea& A, std::istringstream& in)
{
    std::string field, extra, for_text;
    if (in >> field && upcopy(field) == "FOR") { extra = field; field.clear(); }
    else in >> extra;
    if (!extra.empty()) {
        std::getline(in >> std::ws, for_text);
        while (!for_text.empty() && std::isspace(static_cast<unsigned char>(for_text.back()))) for_text.pop_back();
        if (upcopy(extra) != "FOR" || for_text.empty()) {
            std::cout << "VALIDATE RULES: expected [<field>|ALL] [FOR <condition>]\n";
            return;
        }
    }
    if (!A.isOpen()) { std::cout << "VALIDATE RULES: no file open\n"; return; }
    dottalk::constraints::rules::declare::report_breaches(A, field, for_text);
}

void cmd_VALIDATE(xbase::DbArea& A, std::istringstream& in)
{
    std::streampos pos = in.tellg();
    std::string tok;
    if (!(in >> tok)) {
        print_validate_usage();
        return;
    }
    const std::string U = upcopy(tok);

    if (U == "USAGE" || U == "HELP" || U == "?") {
        print_validate_usage();
        return;
    }

    if (U == "RULES") {
        validate_rules(A, in);
        return;
    }

    in.clear();
    in.seekg(pos);

    if (U == "UNIQUE") {
        cmd_VALIDATE_UNIQUE(A, in);
        return;
    }

    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::ValidateUnknownSubcommandText,
        {{"command", tok}});
    print_validate_usage();
}
