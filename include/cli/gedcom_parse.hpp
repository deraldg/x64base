// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: GEDCOM reader
// project: project.x64base.runtime
// lane: AIF-206
// owner: member.derald
// status: supported

// cli/gedcom_parse.hpp -- GEDCOM reading shared by IMPORTSQL FILE ... FORMAT
// GEDLINE|GEDINDI|GEDFAM|GEDCHILD and DDL SEED of the same names (AIF-206 M6,
// owner-approved plan with rulings D-a..D-i, 2026-12-16 PT). EXPORT ... GEDCOM
// (step D2) writes what this reads back.
//
// Sources (credited in the lane doc): the FamilySearch GEDCOM 7.0
// specification (7.0.18, Apache-2.0; Intellectual Reserve, Inc.), GEDCOM 5.5.1
// (1999, re-released 2019) and GEDCOM 5.5.5 (gedcom.org, 2019); ANSEL is
// ANSI/NISO Z39.47 with the GEDCOM 5.5.1 additions (BE, BF, CD, CE, CF, FC).
// The ANSEL table was cross-checked against the MIT-licensed Python package
// "ansel" 1.0.0 (David Haney); no code was copied.
//
//   parse_gedcom   file bytes -> records -> lines, or a refusal naming the
//                  physical line
//   Document       version (HEAD.GEDC.VERS), declared charset, records, and
//                  the count of pointers to records not in the file
//   Record / Line  one level-0 record and its lines in order (CONT and CONC
//                  already joined into the line they continue)
//   pointer_id     "@I1@" -> "I1" for a pointer value, "" otherwise
//
// What the reader does (rulings D-b..D-g):
//   * Versions 5.5, 5.5.1 and 5.5.5 (read the same way) and 7.0.x. Any other
//     HEAD.GEDC.VERS, or none, is refused.
//   * Character sets: a UTF-8 BOM, a UTF-16 BOM (or a UTF-16 file without
//     one, seen from its first two bytes), HEAD.CHAR UTF-8 / ASCII / ANSEL /
//     UNICODE. 7.0 is UTF-8 only. ANSEL is decoded to UTF-8 with each accent
//     moved after the letter it applies to and composed into it where a
//     precomposed Latin letter exists (NFC for Latin text). A byte the
//     charset does not assign, an accent with no letter after it, and an
//     ASCII file with a byte above 0x7F are refused.
//   * Line ends CR, LF or CRLF. Blank lines are skipped. Leading spaces or
//     tabs before the level are skipped in 5.5.x and refused in 7.0.
//   * CONT joins with a line break, CONC (5.5.x only) joins with nothing.
//   * "@@" is one "@": everywhere in a 5.5.x value, only at the start of a
//     7.0 line string. A whole value "@X@" is a pointer and is kept as
//     written; "@VOID@" (7.0) points at nothing on purpose.
//   * Tags are kept as written (underscore and extension tags included).
//     PATH is the tags from the record down, joined with ".".
//   * Refused: a file that does not start with 0 HEAD or end with 0 TRLR,
//     text after TRLR, a level that jumps by more than one, a line with no
//     tag, a malformed cross-reference id, a duplicate id, a CONT/CONC that
//     is not directly under the line it continues or that carries an id,
//     CONC in 7.0. A pointer to an id not in the file is kept and counted.
#pragma once

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace cli_gedcom {

struct Line
{
    std::size_t line = 0;   // physical line of the line (not of its CONT/CONC)
    int level = 0;
    std::string xref;       // without the @ signs; may be empty
    std::string tag;        // as written
    std::string path;       // e.g. INDI.BIRT.DATE
    std::string value;      // CONT/CONC joined, @@ decoded; a pointer as @X@
};

struct Record
{
    std::vector<Line> lines;   // lines[0] is the level-0 line
};

struct Document
{
    std::string version;   // HEAD.GEDC.VERS as written
    std::string charset;   // HEAD.CHAR as written, or "UTF-8" for 7.0 without CHAR
    std::vector<Record> records;   // HEAD first; TRLR is not kept
    std::size_t dangling = 0;      // pointer values naming an id not in the file
};

// "@I1@" -> "I1"; "" for anything that is not a whole pointer value.
inline std::string pointer_id(const std::string& v)
{
    if (v.size() < 3 || v.front() != '@' || v.back() != '@' || v[1] == '#')
        return std::string();
    const std::string id = v.substr(1, v.size() - 2);
    if (id.find('@') != std::string::npos || id.empty())
        return std::string();
    return id;
}

namespace detail {

inline std::string upper(std::string s)
{
    for (char& c : s)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

inline void put_utf8(std::string& out, std::uint32_t cp)
{
    if (cp < 0x80)
        out.push_back(static_cast<char>(cp));
    else if (cp < 0x800)
    {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    else if (cp < 0x10000)
    {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    else
    {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

inline bool valid_utf8(const std::string& s)
{
    std::size_t i = 0;
    while (i < s.size())
    {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        std::size_t n = 0;
        std::uint32_t cp = 0;
        if (c < 0x80) { ++i; continue; }
        if ((c & 0xE0) == 0xC0) { n = 1; cp = c & 0x1F; }
        else if ((c & 0xF0) == 0xE0) { n = 2; cp = c & 0x0F; }
        else if ((c & 0xF8) == 0xF0) { n = 3; cp = c & 0x07; }
        else return false;
        for (std::size_t k = 1; k <= n; ++k)
        {
            if (i + k >= s.size()) return false;
            const unsigned char cc = static_cast<unsigned char>(s[i + k]);
            if ((cc & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (cc & 0x3F);
        }
        if ((n == 1 && cp < 0x80) || (n == 2 && cp < 0x800) || (n == 3 && cp < 0x10000) ||
            cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
            return false;
        i += n + 1;
    }
    return true;
}

// UTF-16 (little or big endian, BOM already removed) -> UTF-8.
inline bool utf16_to_utf8(const std::string& bytes, bool little, std::string& out, std::string& why)
{
    if (bytes.size() % 2 != 0)
    {
        why = "a UTF-16 file with an odd number of bytes";
        return false;
    }
    out.clear();
    out.reserve(bytes.size() / 2);
    auto unit = [&](std::size_t i) -> std::uint32_t {
        const unsigned char a = static_cast<unsigned char>(bytes[i]);
        const unsigned char b = static_cast<unsigned char>(bytes[i + 1]);
        return little ? (static_cast<std::uint32_t>(b) << 8) | a : (static_cast<std::uint32_t>(a) << 8) | b;
    };
    for (std::size_t i = 0; i < bytes.size(); i += 2)
    {
        std::uint32_t u = unit(i);
        if (u >= 0xD800 && u <= 0xDBFF)
        {
            if (i + 3 >= bytes.size())
            {
                why = "a UTF-16 high surrogate at the end of the file";
                return false;
            }
            const std::uint32_t lo = unit(i + 2);
            if (lo < 0xDC00 || lo > 0xDFFF)
            {
                why = "a UTF-16 high surrogate without its low half";
                return false;
            }
            u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
            i += 2;
        }
        else if (u >= 0xDC00 && u <= 0xDFFF)
        {
            why = "a UTF-16 low surrogate without its high half";
            return false;
        }
        put_utf8(out, u);
    }
    return true;
}

// ANSEL (Z39.47 + GEDCOM 5.5.1) spacing characters 0xA1..0xCF; 0 = not assigned.
inline std::uint32_t ansel_char(unsigned char c)
{
    switch (c)
    {
    case 0xA1: return 0x0141; case 0xA2: return 0x00D8; case 0xA3: return 0x0110;
    case 0xA4: return 0x00DE; case 0xA5: return 0x00C6; case 0xA6: return 0x0152;
    case 0xA7: return 0x02B9; case 0xA8: return 0x00B7; case 0xA9: return 0x266D;
    case 0xAA: return 0x00AE; case 0xAB: return 0x00B1; case 0xAC: return 0x01A0;
    case 0xAD: return 0x01AF; case 0xAE: return 0x02BC; case 0xB0: return 0x02BB;
    case 0xB1: return 0x0142; case 0xB2: return 0x00F8; case 0xB3: return 0x0111;
    case 0xB4: return 0x00FE; case 0xB5: return 0x00E6; case 0xB6: return 0x0153;
    case 0xB7: return 0x02BA; case 0xB8: return 0x0131; case 0xB9: return 0x00A3;
    case 0xBA: return 0x00F0; case 0xBC: return 0x01A1; case 0xBD: return 0x01B0;
    case 0xBE: return 0x25A1; case 0xBF: return 0x25A0;                         // GEDCOM
    case 0xC0: return 0x00B0; case 0xC1: return 0x2113; case 0xC2: return 0x2117;
    case 0xC3: return 0x00A9; case 0xC4: return 0x266F; case 0xC5: return 0x00BF;
    case 0xC6: return 0x00A1;
    case 0xCD: return 0x0065; case 0xCE: return 0x006F; case 0xCF: return 0x00DF; // GEDCOM
    default: return 0;
    }
}

// ANSEL combining marks 0xE0..0xFE (written BEFORE the letter); 0 = not assigned.
inline std::uint32_t ansel_mark(unsigned char c)
{
    static const std::uint32_t t[31] = {
        0x0309, 0x0300, 0x0301, 0x0302, 0x0303, 0x0304, 0x0306, 0x0307,   // E0..E7
        0x0308, 0x030C, 0x030A, 0xFE20, 0xFE21, 0x0315, 0x030B, 0x0310,   // E8..EF
        0x0327, 0x0328, 0x0323, 0x0324, 0x0325, 0x0333, 0x0332, 0x0326,   // F0..F7
        0x031C, 0x032E, 0xFE22, 0xFE23, 0x0338, 0, 0x0313};               // F8..FE (FC GEDCOM)
    if (c < 0xE0 || c > 0xFE) return 0;
    return t[c - 0xE0];
}

// Canonical compositions of a Latin letter and one combining mark (Unicode
// 15.1, U+00C0..U+024F and U+1E00..U+1EFF, made with Python's unicodedata:
// every two-code-point canonical decomposition that NFC recomposes). ANSEL
// text is composed with it, so "e" + acute is stored as U+00E9 and a query
// typed with a precomposed letter matches (NFC, as UTF-8 GEDCOM files are
// usually written).
struct Compose { std::uint32_t base, mark, composed; };
inline std::uint32_t compose_pair(std::uint32_t base, std::uint32_t mark)
{
    static const Compose t[] = {
    {0x0041,0x0300,0x00C0}, {0x0041,0x0301,0x00C1}, {0x0041,0x0302,0x00C2}, {0x0041,0x0303,0x00C3}, {0x0041,0x0304,0x0100},
    {0x0041,0x0306,0x0102}, {0x0041,0x0307,0x0226}, {0x0041,0x0308,0x00C4}, {0x0041,0x0309,0x1EA2}, {0x0041,0x030A,0x00C5},
    {0x0041,0x030C,0x01CD}, {0x0041,0x030F,0x0200}, {0x0041,0x0311,0x0202}, {0x0041,0x0323,0x1EA0}, {0x0041,0x0325,0x1E00},
    {0x0041,0x0328,0x0104}, {0x0042,0x0307,0x1E02}, {0x0042,0x0323,0x1E04}, {0x0042,0x0331,0x1E06}, {0x0043,0x0301,0x0106},
    {0x0043,0x0302,0x0108}, {0x0043,0x0307,0x010A}, {0x0043,0x030C,0x010C}, {0x0043,0x0327,0x00C7}, {0x0044,0x0307,0x1E0A},
    {0x0044,0x030C,0x010E}, {0x0044,0x0323,0x1E0C}, {0x0044,0x0327,0x1E10}, {0x0044,0x032D,0x1E12}, {0x0044,0x0331,0x1E0E},
    {0x0045,0x0300,0x00C8}, {0x0045,0x0301,0x00C9}, {0x0045,0x0302,0x00CA}, {0x0045,0x0303,0x1EBC}, {0x0045,0x0304,0x0112},
    {0x0045,0x0306,0x0114}, {0x0045,0x0307,0x0116}, {0x0045,0x0308,0x00CB}, {0x0045,0x0309,0x1EBA}, {0x0045,0x030C,0x011A},
    {0x0045,0x030F,0x0204}, {0x0045,0x0311,0x0206}, {0x0045,0x0323,0x1EB8}, {0x0045,0x0327,0x0228}, {0x0045,0x0328,0x0118},
    {0x0045,0x032D,0x1E18}, {0x0045,0x0330,0x1E1A}, {0x0046,0x0307,0x1E1E}, {0x0047,0x0301,0x01F4}, {0x0047,0x0302,0x011C},
    {0x0047,0x0304,0x1E20}, {0x0047,0x0306,0x011E}, {0x0047,0x0307,0x0120}, {0x0047,0x030C,0x01E6}, {0x0047,0x0327,0x0122},
    {0x0048,0x0302,0x0124}, {0x0048,0x0307,0x1E22}, {0x0048,0x0308,0x1E26}, {0x0048,0x030C,0x021E}, {0x0048,0x0323,0x1E24},
    {0x0048,0x0327,0x1E28}, {0x0048,0x032E,0x1E2A}, {0x0049,0x0300,0x00CC}, {0x0049,0x0301,0x00CD}, {0x0049,0x0302,0x00CE},
    {0x0049,0x0303,0x0128}, {0x0049,0x0304,0x012A}, {0x0049,0x0306,0x012C}, {0x0049,0x0307,0x0130}, {0x0049,0x0308,0x00CF},
    {0x0049,0x0309,0x1EC8}, {0x0049,0x030C,0x01CF}, {0x0049,0x030F,0x0208}, {0x0049,0x0311,0x020A}, {0x0049,0x0323,0x1ECA},
    {0x0049,0x0328,0x012E}, {0x0049,0x0330,0x1E2C}, {0x004A,0x0302,0x0134}, {0x004B,0x0301,0x1E30}, {0x004B,0x030C,0x01E8},
    {0x004B,0x0323,0x1E32}, {0x004B,0x0327,0x0136}, {0x004B,0x0331,0x1E34}, {0x004C,0x0301,0x0139}, {0x004C,0x030C,0x013D},
    {0x004C,0x0323,0x1E36}, {0x004C,0x0327,0x013B}, {0x004C,0x032D,0x1E3C}, {0x004C,0x0331,0x1E3A}, {0x004D,0x0301,0x1E3E},
    {0x004D,0x0307,0x1E40}, {0x004D,0x0323,0x1E42}, {0x004E,0x0300,0x01F8}, {0x004E,0x0301,0x0143}, {0x004E,0x0303,0x00D1},
    {0x004E,0x0307,0x1E44}, {0x004E,0x030C,0x0147}, {0x004E,0x0323,0x1E46}, {0x004E,0x0327,0x0145}, {0x004E,0x032D,0x1E4A},
    {0x004E,0x0331,0x1E48}, {0x004F,0x0300,0x00D2}, {0x004F,0x0301,0x00D3}, {0x004F,0x0302,0x00D4}, {0x004F,0x0303,0x00D5},
    {0x004F,0x0304,0x014C}, {0x004F,0x0306,0x014E}, {0x004F,0x0307,0x022E}, {0x004F,0x0308,0x00D6}, {0x004F,0x0309,0x1ECE},
    {0x004F,0x030B,0x0150}, {0x004F,0x030C,0x01D1}, {0x004F,0x030F,0x020C}, {0x004F,0x0311,0x020E}, {0x004F,0x031B,0x01A0},
    {0x004F,0x0323,0x1ECC}, {0x004F,0x0328,0x01EA}, {0x0050,0x0301,0x1E54}, {0x0050,0x0307,0x1E56}, {0x0052,0x0301,0x0154},
    {0x0052,0x0307,0x1E58}, {0x0052,0x030C,0x0158}, {0x0052,0x030F,0x0210}, {0x0052,0x0311,0x0212}, {0x0052,0x0323,0x1E5A},
    {0x0052,0x0327,0x0156}, {0x0052,0x0331,0x1E5E}, {0x0053,0x0301,0x015A}, {0x0053,0x0302,0x015C}, {0x0053,0x0307,0x1E60},
    {0x0053,0x030C,0x0160}, {0x0053,0x0323,0x1E62}, {0x0053,0x0326,0x0218}, {0x0053,0x0327,0x015E}, {0x0054,0x0307,0x1E6A},
    {0x0054,0x030C,0x0164}, {0x0054,0x0323,0x1E6C}, {0x0054,0x0326,0x021A}, {0x0054,0x0327,0x0162}, {0x0054,0x032D,0x1E70},
    {0x0054,0x0331,0x1E6E}, {0x0055,0x0300,0x00D9}, {0x0055,0x0301,0x00DA}, {0x0055,0x0302,0x00DB}, {0x0055,0x0303,0x0168},
    {0x0055,0x0304,0x016A}, {0x0055,0x0306,0x016C}, {0x0055,0x0308,0x00DC}, {0x0055,0x0309,0x1EE6}, {0x0055,0x030A,0x016E},
    {0x0055,0x030B,0x0170}, {0x0055,0x030C,0x01D3}, {0x0055,0x030F,0x0214}, {0x0055,0x0311,0x0216}, {0x0055,0x031B,0x01AF},
    {0x0055,0x0323,0x1EE4}, {0x0055,0x0324,0x1E72}, {0x0055,0x0328,0x0172}, {0x0055,0x032D,0x1E76}, {0x0055,0x0330,0x1E74},
    {0x0056,0x0303,0x1E7C}, {0x0056,0x0323,0x1E7E}, {0x0057,0x0300,0x1E80}, {0x0057,0x0301,0x1E82}, {0x0057,0x0302,0x0174},
    {0x0057,0x0307,0x1E86}, {0x0057,0x0308,0x1E84}, {0x0057,0x0323,0x1E88}, {0x0058,0x0307,0x1E8A}, {0x0058,0x0308,0x1E8C},
    {0x0059,0x0300,0x1EF2}, {0x0059,0x0301,0x00DD}, {0x0059,0x0302,0x0176}, {0x0059,0x0303,0x1EF8}, {0x0059,0x0304,0x0232},
    {0x0059,0x0307,0x1E8E}, {0x0059,0x0308,0x0178}, {0x0059,0x0309,0x1EF6}, {0x0059,0x0323,0x1EF4}, {0x005A,0x0301,0x0179},
    {0x005A,0x0302,0x1E90}, {0x005A,0x0307,0x017B}, {0x005A,0x030C,0x017D}, {0x005A,0x0323,0x1E92}, {0x005A,0x0331,0x1E94},
    {0x0061,0x0300,0x00E0}, {0x0061,0x0301,0x00E1}, {0x0061,0x0302,0x00E2}, {0x0061,0x0303,0x00E3}, {0x0061,0x0304,0x0101},
    {0x0061,0x0306,0x0103}, {0x0061,0x0307,0x0227}, {0x0061,0x0308,0x00E4}, {0x0061,0x0309,0x1EA3}, {0x0061,0x030A,0x00E5},
    {0x0061,0x030C,0x01CE}, {0x0061,0x030F,0x0201}, {0x0061,0x0311,0x0203}, {0x0061,0x0323,0x1EA1}, {0x0061,0x0325,0x1E01},
    {0x0061,0x0328,0x0105}, {0x0062,0x0307,0x1E03}, {0x0062,0x0323,0x1E05}, {0x0062,0x0331,0x1E07}, {0x0063,0x0301,0x0107},
    {0x0063,0x0302,0x0109}, {0x0063,0x0307,0x010B}, {0x0063,0x030C,0x010D}, {0x0063,0x0327,0x00E7}, {0x0064,0x0307,0x1E0B},
    {0x0064,0x030C,0x010F}, {0x0064,0x0323,0x1E0D}, {0x0064,0x0327,0x1E11}, {0x0064,0x032D,0x1E13}, {0x0064,0x0331,0x1E0F},
    {0x0065,0x0300,0x00E8}, {0x0065,0x0301,0x00E9}, {0x0065,0x0302,0x00EA}, {0x0065,0x0303,0x1EBD}, {0x0065,0x0304,0x0113},
    {0x0065,0x0306,0x0115}, {0x0065,0x0307,0x0117}, {0x0065,0x0308,0x00EB}, {0x0065,0x0309,0x1EBB}, {0x0065,0x030C,0x011B},
    {0x0065,0x030F,0x0205}, {0x0065,0x0311,0x0207}, {0x0065,0x0323,0x1EB9}, {0x0065,0x0327,0x0229}, {0x0065,0x0328,0x0119},
    {0x0065,0x032D,0x1E19}, {0x0065,0x0330,0x1E1B}, {0x0066,0x0307,0x1E1F}, {0x0067,0x0301,0x01F5}, {0x0067,0x0302,0x011D},
    {0x0067,0x0304,0x1E21}, {0x0067,0x0306,0x011F}, {0x0067,0x0307,0x0121}, {0x0067,0x030C,0x01E7}, {0x0067,0x0327,0x0123},
    {0x0068,0x0302,0x0125}, {0x0068,0x0307,0x1E23}, {0x0068,0x0308,0x1E27}, {0x0068,0x030C,0x021F}, {0x0068,0x0323,0x1E25},
    {0x0068,0x0327,0x1E29}, {0x0068,0x032E,0x1E2B}, {0x0068,0x0331,0x1E96}, {0x0069,0x0300,0x00EC}, {0x0069,0x0301,0x00ED},
    {0x0069,0x0302,0x00EE}, {0x0069,0x0303,0x0129}, {0x0069,0x0304,0x012B}, {0x0069,0x0306,0x012D}, {0x0069,0x0308,0x00EF},
    {0x0069,0x0309,0x1EC9}, {0x0069,0x030C,0x01D0}, {0x0069,0x030F,0x0209}, {0x0069,0x0311,0x020B}, {0x0069,0x0323,0x1ECB},
    {0x0069,0x0328,0x012F}, {0x0069,0x0330,0x1E2D}, {0x006A,0x0302,0x0135}, {0x006A,0x030C,0x01F0}, {0x006B,0x0301,0x1E31},
    {0x006B,0x030C,0x01E9}, {0x006B,0x0323,0x1E33}, {0x006B,0x0327,0x0137}, {0x006B,0x0331,0x1E35}, {0x006C,0x0301,0x013A},
    {0x006C,0x030C,0x013E}, {0x006C,0x0323,0x1E37}, {0x006C,0x0327,0x013C}, {0x006C,0x032D,0x1E3D}, {0x006C,0x0331,0x1E3B},
    {0x006D,0x0301,0x1E3F}, {0x006D,0x0307,0x1E41}, {0x006D,0x0323,0x1E43}, {0x006E,0x0300,0x01F9}, {0x006E,0x0301,0x0144},
    {0x006E,0x0303,0x00F1}, {0x006E,0x0307,0x1E45}, {0x006E,0x030C,0x0148}, {0x006E,0x0323,0x1E47}, {0x006E,0x0327,0x0146},
    {0x006E,0x032D,0x1E4B}, {0x006E,0x0331,0x1E49}, {0x006F,0x0300,0x00F2}, {0x006F,0x0301,0x00F3}, {0x006F,0x0302,0x00F4},
    {0x006F,0x0303,0x00F5}, {0x006F,0x0304,0x014D}, {0x006F,0x0306,0x014F}, {0x006F,0x0307,0x022F}, {0x006F,0x0308,0x00F6},
    {0x006F,0x0309,0x1ECF}, {0x006F,0x030B,0x0151}, {0x006F,0x030C,0x01D2}, {0x006F,0x030F,0x020D}, {0x006F,0x0311,0x020F},
    {0x006F,0x031B,0x01A1}, {0x006F,0x0323,0x1ECD}, {0x006F,0x0328,0x01EB}, {0x0070,0x0301,0x1E55}, {0x0070,0x0307,0x1E57},
    {0x0072,0x0301,0x0155}, {0x0072,0x0307,0x1E59}, {0x0072,0x030C,0x0159}, {0x0072,0x030F,0x0211}, {0x0072,0x0311,0x0213},
    {0x0072,0x0323,0x1E5B}, {0x0072,0x0327,0x0157}, {0x0072,0x0331,0x1E5F}, {0x0073,0x0301,0x015B}, {0x0073,0x0302,0x015D},
    {0x0073,0x0307,0x1E61}, {0x0073,0x030C,0x0161}, {0x0073,0x0323,0x1E63}, {0x0073,0x0326,0x0219}, {0x0073,0x0327,0x015F},
    {0x0074,0x0307,0x1E6B}, {0x0074,0x0308,0x1E97}, {0x0074,0x030C,0x0165}, {0x0074,0x0323,0x1E6D}, {0x0074,0x0326,0x021B},
    {0x0074,0x0327,0x0163}, {0x0074,0x032D,0x1E71}, {0x0074,0x0331,0x1E6F}, {0x0075,0x0300,0x00F9}, {0x0075,0x0301,0x00FA},
    {0x0075,0x0302,0x00FB}, {0x0075,0x0303,0x0169}, {0x0075,0x0304,0x016B}, {0x0075,0x0306,0x016D}, {0x0075,0x0308,0x00FC},
    {0x0075,0x0309,0x1EE7}, {0x0075,0x030A,0x016F}, {0x0075,0x030B,0x0171}, {0x0075,0x030C,0x01D4}, {0x0075,0x030F,0x0215},
    {0x0075,0x0311,0x0217}, {0x0075,0x031B,0x01B0}, {0x0075,0x0323,0x1EE5}, {0x0075,0x0324,0x1E73}, {0x0075,0x0328,0x0173},
    {0x0075,0x032D,0x1E77}, {0x0075,0x0330,0x1E75}, {0x0076,0x0303,0x1E7D}, {0x0076,0x0323,0x1E7F}, {0x0077,0x0300,0x1E81},
    {0x0077,0x0301,0x1E83}, {0x0077,0x0302,0x0175}, {0x0077,0x0307,0x1E87}, {0x0077,0x0308,0x1E85}, {0x0077,0x030A,0x1E98},
    {0x0077,0x0323,0x1E89}, {0x0078,0x0307,0x1E8B}, {0x0078,0x0308,0x1E8D}, {0x0079,0x0300,0x1EF3}, {0x0079,0x0301,0x00FD},
    {0x0079,0x0302,0x0177}, {0x0079,0x0303,0x1EF9}, {0x0079,0x0304,0x0233}, {0x0079,0x0307,0x1E8F}, {0x0079,0x0308,0x00FF},
    {0x0079,0x0309,0x1EF7}, {0x0079,0x030A,0x1E99}, {0x0079,0x0323,0x1EF5}, {0x007A,0x0301,0x017A}, {0x007A,0x0302,0x1E91},
    {0x007A,0x0307,0x017C}, {0x007A,0x030C,0x017E}, {0x007A,0x0323,0x1E93}, {0x007A,0x0331,0x1E95}, {0x00C2,0x0300,0x1EA6},
    {0x00C2,0x0301,0x1EA4}, {0x00C2,0x0303,0x1EAA}, {0x00C2,0x0309,0x1EA8}, {0x00C4,0x0304,0x01DE}, {0x00C5,0x0301,0x01FA},
    {0x00C6,0x0301,0x01FC}, {0x00C6,0x0304,0x01E2}, {0x00C7,0x0301,0x1E08}, {0x00CA,0x0300,0x1EC0}, {0x00CA,0x0301,0x1EBE},
    {0x00CA,0x0303,0x1EC4}, {0x00CA,0x0309,0x1EC2}, {0x00CF,0x0301,0x1E2E}, {0x00D4,0x0300,0x1ED2}, {0x00D4,0x0301,0x1ED0},
    {0x00D4,0x0303,0x1ED6}, {0x00D4,0x0309,0x1ED4}, {0x00D5,0x0301,0x1E4C}, {0x00D5,0x0304,0x022C}, {0x00D5,0x0308,0x1E4E},
    {0x00D6,0x0304,0x022A}, {0x00D8,0x0301,0x01FE}, {0x00DC,0x0300,0x01DB}, {0x00DC,0x0301,0x01D7}, {0x00DC,0x0304,0x01D5},
    {0x00DC,0x030C,0x01D9}, {0x00E2,0x0300,0x1EA7}, {0x00E2,0x0301,0x1EA5}, {0x00E2,0x0303,0x1EAB}, {0x00E2,0x0309,0x1EA9},
    {0x00E4,0x0304,0x01DF}, {0x00E5,0x0301,0x01FB}, {0x00E6,0x0301,0x01FD}, {0x00E6,0x0304,0x01E3}, {0x00E7,0x0301,0x1E09},
    {0x00EA,0x0300,0x1EC1}, {0x00EA,0x0301,0x1EBF}, {0x00EA,0x0303,0x1EC5}, {0x00EA,0x0309,0x1EC3}, {0x00EF,0x0301,0x1E2F},
    {0x00F4,0x0300,0x1ED3}, {0x00F4,0x0301,0x1ED1}, {0x00F4,0x0303,0x1ED7}, {0x00F4,0x0309,0x1ED5}, {0x00F5,0x0301,0x1E4D},
    {0x00F5,0x0304,0x022D}, {0x00F5,0x0308,0x1E4F}, {0x00F6,0x0304,0x022B}, {0x00F8,0x0301,0x01FF}, {0x00FC,0x0300,0x01DC},
    {0x00FC,0x0301,0x01D8}, {0x00FC,0x0304,0x01D6}, {0x00FC,0x030C,0x01DA}, {0x0102,0x0300,0x1EB0}, {0x0102,0x0301,0x1EAE},
    {0x0102,0x0303,0x1EB4}, {0x0102,0x0309,0x1EB2}, {0x0103,0x0300,0x1EB1}, {0x0103,0x0301,0x1EAF}, {0x0103,0x0303,0x1EB5},
    {0x0103,0x0309,0x1EB3}, {0x0112,0x0300,0x1E14}, {0x0112,0x0301,0x1E16}, {0x0113,0x0300,0x1E15}, {0x0113,0x0301,0x1E17},
    {0x014C,0x0300,0x1E50}, {0x014C,0x0301,0x1E52}, {0x014D,0x0300,0x1E51}, {0x014D,0x0301,0x1E53}, {0x015A,0x0307,0x1E64},
    {0x015B,0x0307,0x1E65}, {0x0160,0x0307,0x1E66}, {0x0161,0x0307,0x1E67}, {0x0168,0x0301,0x1E78}, {0x0169,0x0301,0x1E79},
    {0x016A,0x0308,0x1E7A}, {0x016B,0x0308,0x1E7B}, {0x017F,0x0307,0x1E9B}, {0x01A0,0x0300,0x1EDC}, {0x01A0,0x0301,0x1EDA},
    {0x01A0,0x0303,0x1EE0}, {0x01A0,0x0309,0x1EDE}, {0x01A0,0x0323,0x1EE2}, {0x01A1,0x0300,0x1EDD}, {0x01A1,0x0301,0x1EDB},
    {0x01A1,0x0303,0x1EE1}, {0x01A1,0x0309,0x1EDF}, {0x01A1,0x0323,0x1EE3}, {0x01AF,0x0300,0x1EEA}, {0x01AF,0x0301,0x1EE8},
    {0x01AF,0x0303,0x1EEE}, {0x01AF,0x0309,0x1EEC}, {0x01AF,0x0323,0x1EF0}, {0x01B0,0x0300,0x1EEB}, {0x01B0,0x0301,0x1EE9},
    {0x01B0,0x0303,0x1EEF}, {0x01B0,0x0309,0x1EED}, {0x01B0,0x0323,0x1EF1}, {0x01B7,0x030C,0x01EE}, {0x01EA,0x0304,0x01EC},
    {0x01EB,0x0304,0x01ED}, {0x0226,0x0304,0x01E0}, {0x0227,0x0304,0x01E1}, {0x0228,0x0306,0x1E1C}, {0x0229,0x0306,0x1E1D},
    {0x022E,0x0304,0x0230}, {0x022F,0x0304,0x0231}, {0x0292,0x030C,0x01EF}, {0x1E36,0x0304,0x1E38}, {0x1E37,0x0304,0x1E39},
    {0x1E5A,0x0304,0x1E5C}, {0x1E5B,0x0304,0x1E5D}, {0x1E62,0x0307,0x1E68}, {0x1E63,0x0307,0x1E69}, {0x1EA0,0x0302,0x1EAC},
    {0x1EA0,0x0306,0x1EB6}, {0x1EA1,0x0302,0x1EAD}, {0x1EA1,0x0306,0x1EB7}, {0x1EB8,0x0302,0x1EC6}, {0x1EB9,0x0302,0x1EC7},
    {0x1ECC,0x0302,0x1ED8}, {0x1ECD,0x0302,0x1ED9}
    };
    std::size_t lo = 0, hi = sizeof(t) / sizeof(t[0]);
    while (lo < hi)
    {
        const std::size_t mid = (lo + hi) / 2;
        if (t[mid].base < base || (t[mid].base == base && t[mid].mark < mark))
            lo = mid + 1;
        else
            hi = mid;
    }
    if (lo < sizeof(t) / sizeof(t[0]) && t[lo].base == base && t[lo].mark == mark)
        return t[lo].composed;
    return 0;
}

inline bool ansel_to_utf8(const std::string& bytes, std::string& out, std::string& why)
{
    out.clear();
    std::vector<std::uint32_t> marks;   // waiting for their letter
    for (unsigned char c : bytes)
    {
        std::uint32_t base = 0;
        if (c < 0x80)
            base = c;
        else if (std::uint32_t m = ansel_mark(c))
        {
            marks.push_back(m);
            continue;
        }
        else if (std::uint32_t ch = ansel_char(c))
            base = ch;
        else
        {
            static const char* hex = "0123456789ABCDEF";
            why = std::string("byte 0x") + hex[c >> 4] + hex[c & 15] + " is not assigned in ANSEL";
            return false;
        }
        // Each accent moves after its letter, composed into it while a
        // precomposed letter exists; any left over follow as combining marks.
        std::size_t k = 0;
        for (; k < marks.size(); ++k)
        {
            const std::uint32_t composed = compose_pair(base, marks[k]);
            if (composed == 0)
                break;
            base = composed;
        }
        put_utf8(out, base);
        for (; k < marks.size(); ++k)
            put_utf8(out, marks[k]);
        marks.clear();
    }
    if (!marks.empty())
    {
        why = "an ANSEL accent with no letter after it";
        return false;
    }
    return true;
}

struct Raw
{
    std::size_t line = 0;
    std::string text;   // bytes of the physical line, no line end
};

// Physical lines; CR, LF and CRLF all end a line.
inline std::vector<Raw> split_lines(const std::string& bytes)
{
    std::vector<Raw> out;
    std::string cur;
    std::size_t n = 1;
    for (std::size_t i = 0; i < bytes.size(); ++i)
    {
        const char c = bytes[i];
        if (c == '\r' || c == '\n')
        {
            out.push_back(Raw{n++, std::move(cur)});
            cur.clear();
            if (c == '\r' && i + 1 < bytes.size() && bytes[i + 1] == '\n')
                ++i;
            continue;
        }
        cur.push_back(c);
    }
    if (!cur.empty())
        out.push_back(Raw{n, std::move(cur)});
    return out;
}

struct Parsed
{
    int level = 0;
    std::string xref, tag, value;
    bool has_value = false;
};

// One line's grammar: Level D [Xref D] Tag [D LineVal]. False with why.
inline bool parse_line(const std::string& text, bool v7, Parsed& p, std::string& why)
{
    std::size_t i = 0;
    if (!v7)
        while (i < text.size() && (text[i] == ' ' || text[i] == '\t')) ++i;
    const std::size_t d0 = i;
    while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) ++i;
    if (i == d0)
    {
        why = v7 && !text.empty() && (text[0] == ' ' || text[0] == '\t')
            ? "white space before the level (7.0 does not allow it)"
            : "the line does not start with a level number";
        return false;
    }
    if (i - d0 > 2 || (i - d0 == 2 && text[d0] == '0'))
    {
        why = "level '" + text.substr(d0, i - d0) + "' is not 0..99 without a leading zero";
        return false;
    }
    p.level = std::stoi(text.substr(d0, i - d0));
    if (i >= text.size() || text[i] != ' ')
    {
        why = "no tag after the level";
        return false;
    }
    while (i < text.size() && text[i] == ' ') ++i;
    if (i < text.size() && text[i] == '@')
    {
        const std::size_t end = text.find('@', i + 1);
        if (end == std::string::npos || end == i + 1)
        {
            why = "a malformed cross-reference id";
            return false;
        }
        p.xref = text.substr(i + 1, end - i - 1);
        if (p.xref[0] == '#' || p.xref.find_first_of(" \t") != std::string::npos ||
            p.xref == "VOID")
        {
            why = "a malformed cross-reference id '@" + p.xref + "@'";
            return false;
        }
        i = end + 1;
        if (i >= text.size() || text[i] != ' ')
        {
            why = "no tag after the cross-reference id";
            return false;
        }
        while (i < text.size() && text[i] == ' ') ++i;
    }
    const std::size_t t0 = i;
    while (i < text.size() &&
           (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '_'))
        ++i;
    if (i == t0)
    {
        why = "a line with no tag";
        return false;
    }
    p.tag = text.substr(t0, i - t0);
    if (i < text.size())
    {
        if (text[i] != ' ')
        {
            why = "the tag '" + p.tag + text.substr(i, 1) + "...' holds a character a tag cannot";
            return false;
        }
        p.value = text.substr(i + 1);
        p.has_value = true;
    }
    return true;
}

// "@@" -> "@": everywhere in 5.5.x, only leading in 7.0. A pointer is kept.
inline std::string decode_at(const std::string& v, bool v7)
{
    if (!pointer_id(v).empty() || v == "@VOID@")
        return v;
    if (v7)
        return v.rfind("@@", 0) == 0 ? v.substr(1) : v;
    std::string out;
    out.reserve(v.size());
    for (std::size_t i = 0; i < v.size(); ++i)
    {
        out.push_back(v[i]);
        if (v[i] == '@' && i + 1 < v.size() && v[i + 1] == '@')
            ++i;
    }
    return out;
}

} // namespace detail

inline bool parse_gedcom(std::istream& in, Document& doc, std::string& error)
{
    using namespace detail;
    doc = Document{};
    std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    // 1. Byte order marks and UTF-16.
    bool bom8 = false, utf16 = false;
    std::string why;
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF &&
        static_cast<unsigned char>(bytes[1]) == 0xBB && static_cast<unsigned char>(bytes[2]) == 0xBF)
    {
        bytes.erase(0, 3);
        bom8 = true;
    }
    else if (bytes.size() >= 2)
    {
        const unsigned char a = static_cast<unsigned char>(bytes[0]);
        const unsigned char b = static_cast<unsigned char>(bytes[1]);
        bool little = false;
        if ((a == 0xFF && b == 0xFE) || (a == 0xFE && b == 0xFF))
        {
            utf16 = true;
            little = a == 0xFF;
            bytes.erase(0, 2);
        }
        else if ((a == '0' && b == 0) || (a == 0 && b == '0'))
        {
            utf16 = true;
            little = a == '0';
        }
        if (utf16)
        {
            std::string u8;
            if (!utf16_to_utf8(bytes, little, u8, why))
            {
                error = why;
                return false;
            }
            bytes = std::move(u8);
        }
    }

    std::vector<Raw> raw = split_lines(bytes);

    // 2. Version and charset from HEAD, read before any value is decoded
    //    (both are ASCII in every charset GEDCOM allows).
    {
        std::vector<std::string> stack;
        bool inHead = false, sawFirst = false;
        for (const Raw& r : raw)
        {
            if (r.text.find_first_not_of(" \t") == std::string::npos)
                continue;
            Parsed p;
            if (!parse_line(r.text, false, p, why))
                break;   // reported properly in pass 3
            if (!sawFirst)
            {
                sawFirst = true;
                inHead = p.level == 0 && p.tag == "HEAD";
            }
            else if (p.level == 0)
                break;
            if (!inHead)
                break;
            stack.resize(static_cast<std::size_t>(p.level));
            stack.push_back(p.tag);
            if (stack.size() == 3 && stack[1] == "GEDC" && stack[2] == "VERS")
                doc.version = p.value;
            else if (stack.size() == 2 && stack[1] == "CHAR")
                doc.charset = p.value;
        }
        if (!sawFirst || !inHead)
        {
            error = "the file does not start with 0 HEAD";
            return false;
        }
    }
    while (!doc.version.empty() && (doc.version.back() == ' ' || doc.version.back() == '\t'))
        doc.version.pop_back();
    const bool v7 = doc.version.rfind("7.0", 0) == 0 &&
                    (doc.version.size() == 3 || doc.version[3] == '.');
    const bool v55 = doc.version == "5.5" || doc.version == "5.5.1" || doc.version == "5.5.5";
    if (doc.version.empty())
    {
        error = "HEAD has no GEDC VERS (the GEDCOM version)";
        return false;
    }
    if (!v7 && !v55)
    {
        error = "GEDCOM version " + doc.version + " is not read (5.5, 5.5.1, 5.5.5, 7.0; ruling D-b)";
        return false;
    }
    std::string cs = upper(doc.charset);
    while (!cs.empty() && cs.back() == ' ') cs.pop_back();
    enum class Cs { Utf8, Ascii, Ansel } mode = Cs::Utf8;
    if (v7)
    {
        if (!cs.empty() && cs != "UTF-8")
        {
            error = "HEAD.CHAR " + doc.charset + " in a 7.0 file (7.0 is UTF-8 only)";
            return false;
        }
        if (utf16)
        {
            error = "a UTF-16 file declaring GEDCOM 7.0 (7.0 is UTF-8 only)";
            return false;
        }
        if (doc.charset.empty())
            doc.charset = "UTF-8";
    }
    else
    {
        if (cs.empty())
        {
            error = "HEAD has no CHAR (5.5.x names its character set)";
            return false;
        }
        if (utf16 && cs != "UNICODE" && cs != "UTF-16")
        {
            error = "a UTF-16 file whose HEAD.CHAR says " + doc.charset;
            return false;
        }
        if (!utf16 && (cs == "UNICODE" || cs == "UTF-16"))
        {
            error = "HEAD.CHAR says " + doc.charset + " but the file is not UTF-16";
            return false;
        }
        if (cs == "UTF-8" || cs == "UNICODE" || cs == "UTF-16")
            mode = Cs::Utf8;
        else if (cs == "ASCII")
            mode = Cs::Ascii;
        else if (cs == "ANSEL")
            mode = Cs::Ansel;
        else
        {
            error = "HEAD.CHAR " + doc.charset +
                    " is not read (UTF-8, ASCII, ANSEL, UNICODE; ruling D-c)";
            return false;
        }
        if (bom8 && mode != Cs::Utf8)
        {
            error = "a UTF-8 byte order mark in a file whose HEAD.CHAR says " + doc.charset;
            return false;
        }
    }

    // 3. Lines -> records.
    std::set<std::string> ids;
    std::vector<std::string> pointers;
    std::vector<std::string> stack;
    bool sawTrlr = false;
    int prevLevel = -1;
    Line* target = nullptr;      // the line a CONT/CONC continues
    for (const Raw& r : raw)
    {
        const std::string where = "line " + std::to_string(r.line) + ": ";
        if (r.text.find_first_not_of(" \t") == std::string::npos)
            continue;
        if (sawTrlr)
        {
            error = where + "text after 0 TRLR";
            return false;
        }
        std::string text;
        if (mode == Cs::Ansel)
        {
            if (!ansel_to_utf8(r.text, text, why))
            {
                error = where + why;
                return false;
            }
        }
        else
        {
            text = r.text;
            if (mode == Cs::Ascii)
            {
                for (unsigned char c : text)
                    if (c > 0x7F)
                    {
                        error = where + "a byte above 0x7F in a file whose HEAD.CHAR says ASCII";
                        return false;
                    }
            }
            else if (!valid_utf8(text))
            {
                error = where + "the line is not valid UTF-8";
                return false;
            }
        }
        Parsed p;
        if (!parse_line(text, v7, p, why))
        {
            error = where + why;
            return false;
        }
        if (prevLevel < 0 && p.level != 0)
        {
            error = where + "the first line is not level 0";
            return false;
        }
        if (p.level > prevLevel + 1)
        {
            error = where + "level " + std::to_string(p.level) + " after level " +
                    std::to_string(prevLevel) + " (a level may rise by one only)";
            return false;
        }
        if (p.tag == "CONT" || p.tag == "CONC")
        {
            if (p.tag == "CONC" && v7)
            {
                error = where + "CONC in a 7.0 file (7.0 has CONT only)";
                return false;
            }
            if (!p.xref.empty())
            {
                error = where + p.tag + " with a cross-reference id";
                return false;
            }
            if (target == nullptr || p.level != target->level + 1)
            {
                error = where + p.tag + " is not directly under the line it continues";
                return false;
            }
            const std::string piece = decode_at(p.value, v7);
            target->value += (p.tag == "CONT" ? "\n" : "") + piece;
            prevLevel = p.level;
            continue;
        }
        if (p.level == 0)
        {
            if (p.tag == "TRLR")
            {
                sawTrlr = true;
                prevLevel = 0;
                target = nullptr;
                continue;
            }
            doc.records.emplace_back();
        }
        if (!p.xref.empty())
        {
            if (!ids.insert(p.xref).second)
            {
                error = where + "the id @" + p.xref + "@ is used twice";
                return false;
            }
        }
        stack.resize(static_cast<std::size_t>(p.level));
        stack.push_back(p.tag);
        Line l;
        l.line = r.line;
        l.level = p.level;
        l.xref = p.xref;
        l.tag = p.tag;
        for (std::size_t k = 0; k < stack.size(); ++k)
        {
            if (k) l.path.push_back('.');
            l.path += stack[k];
        }
        l.value = decode_at(p.value, v7);
        const std::string pid = pointer_id(l.value);
        if (!pid.empty())
            pointers.push_back(pid);
        doc.records.back().lines.push_back(std::move(l));
        target = &doc.records.back().lines.back();
        prevLevel = p.level;
    }
    if (!sawTrlr)
    {
        error = "the file does not end with 0 TRLR";
        return false;
    }
    for (const std::string& pid : pointers)
        if (pid != "VOID" && ids.find(pid) == ids.end())
            ++doc.dangling;
    return true;
}

} // namespace cli_gedcom
