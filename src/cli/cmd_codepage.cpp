// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: CODEPAGE, the code page a table's text is read in and its override
// project: project.x64base.runtime
// lane: AIF-206 (DQ-0243)
// owner: member.derald
// status: experimental

// src/cli/cmd_codepage.cpp
// @dottalk.usage v1
// owner: DOT|CODEPAGE
// command: CODEPAGE
// category: diagnostics
// status: experimental
// noargs: report
// effect: report
// mutates: filesystem
// usage-access: CODEPAGE USAGE
// summary:
//   Show which code page the current table's text is read in, or set or remove
//   an override for a table whose header names the wrong one.
//
// usage:
//   CODEPAGE
//   CODEPAGE TO <page>
//   CODEPAGE TO DEFAULT
//   CODEPAGE USAGE
//
// examples:
//   CODEPAGE
//   CODEPAGE TO 850
//   CODEPAGE TO UTF-8
//   CODEPAGE TO DEFAULT
//
// notes:
//   How one value is read: the override decides when there is one; else text
//   that is already UTF-8 is left alone; else the header byte decides, and a
//   blank or unknown byte means Windows-1252 (include/xbase/code_page.hpp).
//   TO <page> writes <table>.cpg beside the DBF, the file ESRI and GDAL use for
//   the same purpose; TO DEFAULT removes it. The DBF is never changed.
//   Pages: 437 737 850 852 857 861 865 866 874 1250..1256 and UTF-8, with or
//   without CP, WINDOWS-, ANSI, OEM or DOS in front.
//   Covers what LIST, SMARTLIST and DISPLAY show. Comparisons, index keys and
//   writes keep using the stored bytes.
//   Same idea as CPDBF() and CPZERO in Visual FoxPro; CPZERO rewrites the
//   header byte, this does not.
//
// risk:
//   requires_open_table: yes except usage
//   destructive: no -- writes or removes only <table>.cpg
//   mutates_table_file: no
//
// related:
//   LIST
//   DISPLAY
//   STRUCT

#include <cctype>
#include <cstdio>
#include <sstream>
#include <string>

#include "xbase.hpp"
#include "xbase/code_page.hpp"
#include "command_output.hpp"

namespace {

namespace cp = xbase::codepage;

constexpr const char* kPages = "437 737 850 852 857 861 865 866 874 1250 1251 1252 1253 1254 1255 1256 UTF-8";

void say(const std::string& s) { cli::cmdout::print_line(s); }

void usage()
{
    say("Usage: CODEPAGE                 (which code page this table's text is read in)");
    say("       CODEPAGE TO <page>       (override it for this table; writes <table>.cpg)");
    say("       CODEPAGE TO DEFAULT      (remove the override)");
    say("  Pages: " + std::string(kPages));
    say("  The table file itself is never changed.");
}

std::string upper(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string trimmed(const std::string& s)
{
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

std::string header_words(const cp::TablePage& tp)
{
    char byte[8];
    std::snprintf(byte, sizeof byte, "0x%02X", static_cast<unsigned>(tp.header_byte));
    if (tp.header_page) return std::string("header byte ") + byte + " = " + cp::label(tp.header_page);
    return std::string("header byte ") + byte +
           (tp.header_byte ? " names no known code page" : " names no code page");
}

void report(const xbase::DbArea& A)
{
    const cp::TablePage tp = cp::table_page(A.filename());
    const std::string file = cp::override_path(A.filename()).filename().string();
    if (tp.source == cp::Source::Override) {
        say("CODEPAGE: " + cp::label(tp.page) + ", from the override " + file + " (" + header_words(tp) + ")");
        return;
    }
    if (tp.override_present)
        say("CODEPAGE: the override " + file + " is ignored: '" + tp.override_text +
            "' is not a code page this build reads");
    if (!cp::supported(tp.page)) {
        say("CODEPAGE: " + header_words(tp) + ", which this build does not convert; text is shown as stored");
        return;
    }
    say("CODEPAGE: " + cp::label(tp.page) + " (" + header_words(tp) +
        "); text that is already UTF-8 is left alone");
}

} // namespace

void cmd_CODEPAGE(xbase::DbArea& A, std::istringstream& S)
{
    std::string rest;
    std::getline(S, rest);
    rest = trimmed(rest);
    const std::string u = upper(rest);
    if (u == "USAGE" || u == "HELP" || u == "?") { usage(); return; }

    const bool is_to = u == "TO" || u.rfind("TO ", 0) == 0;
    if (!rest.empty() && !is_to) {
        say("CODEPAGE: unexpected '" + rest + "'. See CODEPAGE USAGE.");
        return;
    }
    if (!A.isOpen()) {
        say("CODEPAGE: no table is open in this area.");
        return;
    }
    if (rest.empty()) { report(A); return; }

    const std::string value = trimmed(rest.substr(2));
    std::string err;
    if (upper(value) == "DEFAULT") {
        if (!cp::clear_override(A.filename(), err)) {
            say("CODEPAGE: refused, " + err);
            return;
        }
        report(A);
        return;
    }
    const int page = cp::parse_name(value);
    if (!cp::supported(page)) {
        say("CODEPAGE: refused, '" + value + "' is not a code page this build reads (" + kPages +
            "). Nothing was changed.");
        return;
    }
    if (!cp::set_override(A.filename(), page, err)) {
        say("CODEPAGE: refused, " + err);
        return;
    }
    report(A);
}
