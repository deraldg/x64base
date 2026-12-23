// @dottalk.file v1
// subsystem: tests
// layer: test
// owns:
// project: project.x64base.runtime
// lane: AIF-206 (DQ-0243)
// owner: member.derald
// status: experimental

// test_code_page.cpp -- the code page tables, the reading rule, the .cpg
// override and column fitting (xbase/code_page.hpp, cli/text_cells.hpp).

#include "cli/text_cells.hpp"
#include "xbase/code_page.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace fs = std::filesystem;
namespace cp = xbase::codepage;

static int g_fail = 0;
#define CHECK(cond) do { if (!(cond)) { ++g_fail; \
    std::cerr << "FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

static cp::TablePage by_header(int page)
{
    cp::TablePage t;
    t.page = page;
    t.source = cp::Source::Header;
    return t;
}

static std::string slurp(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

static void make_dbf(const fs::path& p, unsigned char language)
{
    std::string h(33, '\0');
    h[0] = 0x03; h[8] = 33; h[10] = 1; h[29] = static_cast<char>(language); h[32] = '\r';
    std::ofstream(p, std::ios::binary) << h;
}

int main()
{
    // One known letter per page.
    CHECK(cp::decode(1252, "For\xEAt") == "For\xC3\xAAt");
    CHECK(cp::decode(1252, "\x80") == "\xE2\x82\xAC");
    CHECK(cp::decode(850, "For\x88t") == "For\xC3\xAAt");
    CHECK(cp::decode(437, "\xE1") == "\xC3\x9F");
    CHECK(cp::decode(1250, "\xA3") == "\xC5\x81");
    CHECK(cp::decode(1251, "\xC6") == "\xD0\x96");
    CHECK(cp::decode(866, "\x86") == "\xD0\x96");
    CHECK(cp::decode(1253, "\xD9") == "\xCE\xA9");
    CHECK(cp::decode(1252, "\x81") == "\xEF\xBF\xBD");   // undefined there
    CHECK(cp::decode(932, "\x93\xFA") == "\x93\xFA");     // not converted

    CHECK(cp::page_from_header_byte(0x01) == 437);
    CHECK(cp::page_from_header_byte(0x02) == 850);
    CHECK(cp::page_from_header_byte(0x03) == 1252);
    CHECK(cp::page_from_header_byte(0xC8) == 1250);
    CHECK(cp::page_from_header_byte(0x00) == 0);
    CHECK(cp::page_from_header_byte(0x55) == 0);

    CHECK(cp::parse_name("850") == 850);
    CHECK(cp::parse_name("cp850") == 850);
    CHECK(cp::parse_name("OEM 850") == 850);
    CHECK(cp::parse_name("windows-1252") == 1252);
    CHECK(cp::parse_name("ISO-8859-1") == 1252);
    CHECK(cp::parse_name("utf-8") == cp::kUtf8);
    CHECK(cp::parse_name("") == 0);
    CHECK(cp::parse_name("CP") == 0);
    CHECK(cp::parse_name("85x") == 0);
    CHECK(cp::parse_name("../850") == 0);
    CHECK(!cp::supported(cp::parse_name("932")));

    CHECK(cp::is_utf8("For\xC3\xAAt"));
    CHECK(!cp::is_utf8("For\xEAt"));
    CHECK(!cp::is_utf8("\xC0\xAF"));           // overlong
    CHECK(!cp::is_utf8("\xED\xA0\x80"));       // surrogate
    CHECK(!cp::is_utf8("abc\xC3"));            // incomplete

    // The rule: UTF-8 is left alone under a header byte, and is not under an
    // override.
    CHECK(cp::to_utf8(by_header(1252), "For\xC3\xAAt") == "For\xC3\xAAt");
    CHECK(cp::to_utf8(by_header(1252), "For\xEAt") == "For\xC3\xAAt");
    cp::TablePage forced = by_header(1252);
    forced.source = cp::Source::Override;
    CHECK(cp::to_utf8(forced, "\xC3\xAA") == "\xC3\x83\xC2\xAA");
    // A full field can cut the last UTF-8 character; a lone accent at the end
    // is not that.
    CHECK(cp::to_utf8(by_header(1252), "\xC3\xA9t\xC3") == "\xC3\xA9t\xEF\xBF\xBD");
    CHECK(cp::to_utf8(by_header(1252), "Caf\xE9") == "Caf\xC3\xA9");

    // Columns count characters.
    CHECK(cli::cells::width("For\xC3\xAAt") == 5);
    CHECK(cli::cells::fit("For\xC3\xAAt", 7) == "For\xC3\xAAt  ");
    CHECK(cli::cells::fit("For\xC3\xAAt", 4) == "For\xC3\xAA");
    CHECK(cli::cells::fit("For\xC3\xAAt", 3) == "For");
    CHECK(cli::cells::fit("12", 4, true) == "  12");
    CHECK(cli::cells::fit("abc", 2) == "ab");
    CHECK(cli::cells::fit("\xEA\xEA\xEA", 2) == "\xEA\xEA");

    // The override file, and that the DBF is never written.
    const fs::path dir = fs::temp_directory_path() / "x64base_code_page_test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const fs::path a = dir / "A.dbf", b = dir / "B.dbf";
    make_dbf(a, 0x02);
    const std::string before = slurp(a);
    std::string err;
    CHECK(cp::table_page(a.string()).page == 850);
    CHECK(cp::table_page(a.string()).source == cp::Source::Header);
    CHECK(cp::set_override(a.string(), 1250, err));
    CHECK(slurp(dir / "A.cpg") == "1250");
    CHECK(cp::table_page(a.string()).page == 1250);
    CHECK(cp::table_page(a.string()).source == cp::Source::Override);
    CHECK(!cp::set_override(a.string(), 932, err));
    CHECK(cp::table_page(a.string()).page == 1250);

    // Unicode text back to a page's bytes: every byte of every page returns.
    for (const int page : {437, 850, 852, 866, 1250, 1251, 1252, 1253, 1254, 1255, 1256}) {
        std::string bytes, back;
        for (int b = 0x20; b <= 0xFF; ++b)
            if (b < 0x80 || cp::unit(page, static_cast<unsigned char>(b))) bytes.push_back(static_cast<char>(b));
        CHECK(cp::encode(page, cp::decode(page, bytes), back) && back == bytes);
    }
    std::string enc;
    CHECK(cp::encode(850, "Guaran\xC3\xA1", enc) && enc == "Guaran\xA0");
    CHECK(cp::encode(cp::kUtf8, "Guaran\xC3\xA1", enc) && enc == "Guaran\xC3\xA1");
    CHECK(cp::encode(1252, "\xC2\x81", enc) && enc == "\x81");   // a byte 1252 leaves undefined
    CHECK(!cp::encode(850, "\xC5\x81", enc));                    // no L-stroke in DOS 850
    CHECK(!cp::encode(1252, "\xF0\x9F\x98\x80", enc));
    CHECK(!cp::encode(1252, "Guaran\xE1", enc));                 // not UTF-8
    CHECK(!cp::encode(932, "\xC3\xA1", enc));                    // no table for a double-byte page

    // A new table gets the header byte and the override; a stale one goes.
    make_dbf(b, 0x03);
    CHECK(cp::carry(a.string(), b.string(), err));
    CHECK(static_cast<unsigned char>(slurp(b)[29]) == 0x02);
    CHECK(slurp(dir / "B.cpg") == "1250");
    CHECK(cp::clear_override(a.string(), err));
    CHECK(!fs::exists(dir / "A.cpg"));
    CHECK(cp::clear_override(a.string(), err));
    CHECK(cp::table_page(a.string()).page == 850);
    CHECK(cp::carry(a.string(), b.string(), err));
    CHECK(!fs::exists(dir / "B.cpg"));
    CHECK(slurp(a) == before);

    // A file another program wrote: a line end is fine, a page we cannot read
    // falls back to the header byte and says it was there.
    { std::ofstream(dir / "C.cpg", std::ios::binary) << "UTF-8\r\n"; }
    make_dbf(dir / "C.dbf", 0x03);
    CHECK(cp::table_page((dir / "C.dbf").string()).page == cp::kUtf8);
    { std::ofstream(dir / "D.cpg", std::ios::binary) << "Big5"; }
    make_dbf(dir / "D.dbf", 0x00);
    const auto d = cp::table_page((dir / "D.dbf").string());
    CHECK(d.override_present && d.source == cp::Source::Default && d.page == 1252);
    fs::remove_all(dir);

    if (g_fail) { std::cerr << g_fail << " check(s) failed\n"; return 1; }
    std::cout << "code page: all checks passed\n";
    return 0;
}
