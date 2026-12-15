// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: unit test of the driver's text boundary (odbc_text.hpp)
// project: project.x64base.odbc
// lane: AIF-203
// owner: member.derald
// status: experimental
//
// AIF-203 L2. Golden strings for the UTF-8 codec, the SQLWCHAR crossings in
// both unit widths (2 = Windows and unixODBC, 4 = iODBC), and the parity
// helpers. On Windows it also checks the codec against MultiByteToWideChar
// (CP_UTF8, MB_ERR_INVALID_CHARS), the call the driver used before L2.
#ifdef _WIN32
#include <windows.h>
#endif
#include "../src/odbc_text.hpp"
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace x64text;
namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { ++failures; std::cout << "FAIL: " << what << "\n"; }
}
struct Utf8Case { const char* name; std::string bytes; bool ok; wtext want; };
}

int main() {
    const std::vector<Utf8Case> cases = {
        {"empty", "", true, u""},
        {"ascii", "SELECT 1", true, u"SELECT 1"},
        {"e-acute", "\xC3\xA9", true, u"\u00E9"},
        {"euro", "\xE2\x82\xAC", true, u"\u20AC"},
        {"emoji -> surrogate pair", "\xF0\x9F\x98\x80", true, wtext{char16_t(0xD83D), char16_t(0xDE00)}},
        {"U+10FFFF", "\xF4\x8F\xBF\xBF", true, wtext{char16_t(0xDBFF), char16_t(0xDFFF)}},
        {"overlong NUL", std::string("\xC0\x80", 2), false, u""},
        {"overlong slash", "\xE0\x80\xAF", false, u""},
        {"encoded surrogate", "\xED\xA0\x80", false, u""},
        {"above U+10FFFF", "\xF4\x90\x80\x80", false, u""},
        {"lone continuation", "\x80", false, u""},
        {"truncated 3-byte", "\xE2\x82", false, u""},
        {"bad continuation", "\xC3\x41", false, u""},
        {"0xFF byte", "\xFF", false, u""},
    };
    for (const auto& c : cases) {
        wtext got;
        const bool ok = utf8_to_utf16(c.bytes, got);
        check(ok == c.ok, c.name);
        if (ok && c.ok) check(got == c.want, c.name);
#ifdef _WIN32
        // Parity with the Windows call the driver used before L2.
        const int n = c.bytes.empty() ? 0 : MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
            c.bytes.data(), int(c.bytes.size()), nullptr, 0);
        const bool win_ok = c.bytes.empty() || n > 0;
        check(win_ok == ok, c.name);
        if (win_ok && n > 0) {
            std::wstring w(size_t(n), L'\0');
            MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, c.bytes.data(), int(c.bytes.size()), w.data(), n);
            check(wtext(w.begin(), w.end()) == got, c.name);
        }
#endif
    }

    // SQLWCHAR crossings, two-byte units (Windows, unixODBC): unit for unit.
    const std::vector<std::uint16_t> u16 = {0x0041, 0x00E9, 0xD83D, 0xDE00, 0xDC00 /* unpaired, kept */};
    const wtext from16 = from_sql(u16.data(), u16.size());
    check(from16.size() == 5 && from16[4] == 0xDC00, "from_sql 2-byte keeps units");
    const auto back16 = to_sql<std::uint16_t>(from16);
    check(std::vector<std::uint16_t>(back16.begin(), back16.end()) == u16, "to_sql 2-byte round trip");

    // Four-byte units (iODBC, UCS-4): code points.
    const std::vector<std::uint32_t> u32 = {0x41, 0xE9, 0x1F600};
    const wtext from32 = from_sql(u32.data(), u32.size());
    check(from32 == (wtext{u'A', char16_t(0xE9), char16_t(0xD83D), char16_t(0xDE00)}), "from_sql 4-byte -> UTF-16");
    const auto back32 = to_sql<std::uint32_t>(from32);
    check(std::vector<std::uint32_t>(back32.begin(), back32.end()) == u32, "to_sql 4-byte round trip");
    const auto lone32 = to_sql<std::uint32_t>(wtext{char16_t(0xD800)});
    check(lone32.size() == 1 && lone32[0] == 0xFFFD, "to_sql 4-byte unpaired surrogate -> U+FFFD");

    // Lengths.
    const std::uint16_t z[] = {0x61, 0x62, 0x63, 0};
    check(sql_len(z) == 3, "sql_len NTS");
    check(sql_len(z, 2) == 2, "sql_len stops at max");
    check(length(u"SELECT") == 6, "length of a literal");

    // Parity helpers.
    check(widen_bytes("\xE9") == wtext{char16_t(0xFFE9)}, "widen_bytes sign-extends like std::wstring(begin,end) on Windows");

    // Windows-1252 (MW1 / LX-m, 0.3.6): what narrow engine text means.
    check(cp1252_to_utf16("Caf\xE9") == u"Caf\u00E9", "cp1252 e-acute is U+00E9, not U+FFE9");
    check(cp1252_unit(0x80) == 0x20AC, "cp1252 0x80 is the euro sign");
    check(cp1252_unit(0x92) == 0x2019 && cp1252_unit(0x96) == 0x2013, "cp1252 curly quote and en dash");
    check(cp1252_unit(0x9F) == 0x0178 && cp1252_unit(0xFF) == 0x00FF, "cp1252 0x9F and 0xFF");
    check(cp1252_unit(0x81) == 0x0081 && cp1252_unit(0x9D) == 0x009D, "cp1252 undefined bytes pass through");
    check(cp1252_to_utf16("Ab") == u"Ab", "cp1252 ASCII");
#ifdef _WIN32
    // Every byte against Windows' own 1252 table.
    for (int b = 0; b < 256; ++b) {
        const char c = static_cast<char>(b);
        wchar_t w = 0;
        const int n = MultiByteToWideChar(1252, 0, &c, 1, &w, 1);
        if (n != 1 || static_cast<char16_t>(w) != cp1252_unit(static_cast<unsigned char>(b))) {
            ++failures; std::cout << "FAIL: cp1252 byte " << b << " differs from MultiByteToWideChar(1252)\n";
        }
    }
#endif
    // 0.3.8 (MW1 write side): the inverse. Every byte round-trips through
    // cp1252_to_utf16 and utf16_to_cp1252; a character 1252 has no byte for,
    // and a lone surrogate, are refused, never stored as '?'.
    {
        std::string all(256, '\0');
        for (int b = 0; b < 256; ++b) all[static_cast<std::size_t>(b)] = static_cast<char>(b);
        std::string back;
        check(utf16_to_cp1252(cp1252_to_utf16(all), back) && back == all, "cp1252 round trip, all 256 bytes");
        check(utf16_to_cp1252(u"caf\u00E9 \u20AC5", back) && back == "caf\xE9 \x80" "5", "cp1252 write: e-acute and euro");
        check(!utf16_to_cp1252(u"\u4E2D", back), "cp1252 write refuses a CJK character");
        check(!utf16_to_cp1252(wtext{char16_t(0xD83D), char16_t(0xDE00)}, back), "cp1252 write refuses an emoji");
        std::string u8;
        check(utf16_to_utf8(u"caf\u00E9 \u20AC \U0001F600", u8) && u8 == "caf\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80", "utf16_to_utf8");
        wtext again;
        check(utf8_to_utf16(u8, again) && again == u"caf\u00E9 \u20AC \U0001F600", "utf8 round trip");
        check(!utf16_to_utf8(wtext{u'a', char16_t(0xD83D)}, u8), "utf16_to_utf8 refuses an unpaired high surrogate");
        check(!utf16_to_utf8(wtext{char16_t(0xDE00), u'a'}, u8), "utf16_to_utf8 refuses an unpaired low surrogate");
#ifdef _WIN32
        // The write table against Windows' own 1252 encoder, every byte.
        for (int b = 0; b < 256; ++b) {
            const wchar_t w = static_cast<wchar_t>(cp1252_unit(static_cast<unsigned char>(b)));
            char c = 0; BOOL used = FALSE;
            const int n = WideCharToMultiByte(1252, WC_NO_BEST_FIT_CHARS, &w, 1, &c, 1, nullptr, &used);
            std::string mine;
            const bool ok = utf16_to_cp1252(wtext{static_cast<char16_t>(w)}, mine);
            if (n != 1 || used || !ok || mine.size() != 1 || mine[0] != c) {
                ++failures; std::cout << "FAIL: cp1252 write byte " << b << " differs from WideCharToMultiByte(1252)\n";
            }
        }
#endif
    }
    check(widen_bytes("Ab") == u"Ab", "widen_bytes ASCII");
    check(narrow_units(u"VARCHAR") == "VARCHAR", "narrow_units ASCII");
    check(upper_ascii(u'a') == u'A' && upper_ascii(char16_t(0xE9)) == 0xE9, "upper_ascii is ASCII-only");
    check(is_space(u' ') && is_space(u'\t') && is_space(char16_t(0x3000)) && !is_space(u'x'), "is_space");
    check(number(-5) == u"-5" && number(12001) == u"12001", "number");

    if (failures) { std::cout << failures << " failure(s)\n"; return 1; }
    std::cout << "PASS: odbc_text codec, SQLWCHAR 2- and 4-byte crossings, parity helpers, cp1252 both ways, UTF-16 to UTF-8"
#ifdef _WIN32
              << ", parity with MultiByteToWideChar (UTF-8 and 1252)"
#endif
              << "\n";
    return 0;
}
