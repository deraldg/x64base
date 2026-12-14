// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported
//
// DTSCHEMA 4 reader (owner 2026-12-13, rulings S-a/S-b, PR 1 of 3): the shared
// posture-header parser in include/dottalk/dtschema.hpp. Every old spelling a
// file on disk carries must keep opening; DTSCHEMA 4 must carry a KIND line;
// anything newer or malformed is version 0 (refused). Header-only, no I/O.

#include "dottalk/dtschema.hpp"

#include <cstdio>
#include <string_view>

namespace d = dottalk::dtschema;

static int g_fail = 0, g_run = 0;
#define CHECK(cond) do { ++g_run; if (!(cond)) { ++g_fail; \
    std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

int main() {
    // Old spelling, versions 1-3: still read, flagged as legacy.
    CHECK(d::header_version("DTSHEMA 1") == 1);
    CHECK(d::header_version("DTSHEMA 2") == 2);
    CHECK(d::header_version("DTSHEMA 3") == 3);
    CHECK(d::header_version("dtshema 2") == 2);           // case-insensitive
    CHECK(d::header_version("  DTSHEMA 3\r") == 3);       // CRLF file, blanks
    CHECK(d::header_is_legacy_spelling("DTSHEMA 2"));
    // The right spelling, 1-4.
    CHECK(d::header_version("DTSCHEMA 2") == 2);
    CHECK(d::header_version("DTSCHEMA 3") == 3);
    CHECK(d::header_version("DTSCHEMA 4") == 4);
    CHECK(!d::header_is_legacy_spelling("DTSCHEMA 4"));
    // Refused: never written, newer, malformed, the plural extension word.
    CHECK(d::header_version("DTSHEMA 4") == 0);
    CHECK(d::header_version("DTSCHEMA 5") == 0);
    CHECK(d::header_version("DTSCHEMA 2.5") == 0);
    CHECK(d::header_version("DTSCHEMA") == 0);
    CHECK(d::header_version("DTSCHEMAS 2") == 0);
    CHECK(d::header_version("DTSCHEMA 0") == 0);
    CHECK(d::header_version("DTWSSNAP 1") == 0);
    CHECK(d::header_version("MINIDB 1") == 0);
    CHECK(!d::header_is_legacy_spelling("DTSHEMA 4"));

    // KIND line.
    CHECK(d::parse_kind_line("KIND DEFINITION") == d::Kind::Definition);
    CHECK(d::parse_kind_line("kind session") == d::Kind::Session);
    CHECK(d::parse_kind_line("KIND BOGUS") == d::Kind::Unknown);
    CHECK(d::parse_kind_line("AREA 0 | dbf=X.dbf") == d::Kind::None);

    // Whole-text header: v1-3 carry their kind in the number.
    {
        const auto h = d::read_header("DTSHEMA 2\nAREA 0 | dbf=X.dbf\n");
        CHECK(h.version == 2 && h.kind == d::Kind::Definition && h.legacy_spelling);
    }
    {
        const auto h = d::read_header("DTSHEMA 3\r\nDBFROOT /x\r\n");
        CHECK(h.version == 3 && h.kind == d::Kind::Session && h.legacy_spelling);
    }
    {
        const auto h = d::read_header("DTSHEMA 1\nAREA 0 | dbf=X.dbf\n");
        CHECK(h.version == 1 && h.kind == d::Kind::Definition);
    }
    // v4 must name its kind on the next non-blank line.
    {
        const auto h = d::read_header("DTSCHEMA 4\nKIND DEFINITION\nAREA 0 | dbf=X.dbf\n");
        CHECK(h.version == 4 && h.kind == d::Kind::Definition && !h.legacy_spelling);
    }
    {
        const auto h = d::read_header("DTSCHEMA 4\n\nKIND SESSION\nDBFROOT /x\n");
        CHECK(h.version == 4 && h.kind == d::Kind::Session);
    }
    CHECK(d::read_header("DTSCHEMA 4\nAREA 0 | dbf=X.dbf\n").version == 0);   // no KIND
    CHECK(d::read_header("DTSCHEMA 4\nKIND BOGUS\n").version == 0);
    CHECK(d::read_header("DTSCHEMA 4").version == 0);                          // nothing after
    CHECK(d::read_header("").version == 0);
    CHECK(d::read_header("DTSCHEMA 5\nKIND SESSION\n").version == 0);

    // The SQLSEL container sniff: session postures only, any spelling.
    CHECK(d::is_session_posture("DTSHEMA 3\nCURRENT 1\n"));
    CHECK(d::is_session_posture("DTSCHEMA 3\n"));
    CHECK(d::is_session_posture("DTSCHEMA 4\nKIND SESSION\n"));
    CHECK(!d::is_session_posture("DTSCHEMA 4\nKIND DEFINITION\n"));
    CHECK(!d::is_session_posture("DTSHEMA 2\n"));
    CHECK(!d::is_session_posture("hello"));

    // header_block_end (PR 2): where WSID / DBFROOT lines may be inserted.
    {
        const std::string_view v2 = "DTSHEMA 2\nAREA 0 | dbf=X.dbf\n";
        CHECK(d::header_block_end(v2) == 10);                 // after line one
        const std::string_view v4 = "DTSCHEMA 4\nKIND SESSION\nAREA 0 | dbf=X.dbf\n";
        CHECK(d::header_block_end(v4) == 24);                 // after the KIND line
        const std::string_view v4end = "DTSCHEMA 4\nKIND DEFINITION";
        CHECK(d::header_block_end(v4end) == v4end.size());
        CHECK(d::header_block_end("DTSCHEMA 4") == 10);
    }

    std::printf("%s -- %d of %d checks\n", g_fail ? "FAIL" : "PASS", g_run - g_fail, g_run);
    return g_fail ? 1 : 0;
}
