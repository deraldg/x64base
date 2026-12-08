// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/tests/test_field_codec.cpp
//
// FIELDTYPE M2 boundary proof for the binary field-type codecs.
//
// Exercises the codec registry directly (no DBF): for each binary type it encodes
// a text value into a field-width byte region and decodes it back, asserting the
// round-trip and the exact on-disk encoding at boundaries.  The text default
// (C/N/F/D/L/M) is unaffected and covered elsewhere.
//
//   I  4-byte little-endian int32            (M1, regressed here)
//   B  8-byte IEEE-754 double
//   Y  8-byte int64 currency scaled 10^4
//   T  8-byte datetime = 4-byte JDN + 4-byte milliseconds
//
// The T test also pins a KNOWN Julian Day Number (1970-01-01 == 2440588) and a
// known millisecond-of-day, so the date/time math is anchored to real values, not
// merely self-consistent.

#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include "xbase.hpp"
#include "xbase/field_codec.hpp"

namespace {

int failures = 0;

void check(bool cond, const std::string& msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        ++failures;
    }
}

// Encode `in` for a `type` field of `len` bytes, then decode the region back.
std::string roundtrip(char type, std::uint32_t len, const std::string& in) {
    xbase::FieldDef f{};
    f.type = type;
    f.length = len;
    std::vector<char> buf(len, ' ');
    std::string err;
    const auto& c = xbase::fieldcodec::codec_for(type);
    if (!c.encode(in, f, buf.data(), &err))
        return std::string("<ENCODE-FAIL:") + err + ">";
    return c.decode(buf.data(), len, f);
}

bool encode_ok(char type, std::uint32_t len, const std::string& in) {
    xbase::FieldDef f{};
    f.type = type;
    f.length = len;
    std::vector<char> buf(len, ' ');
    std::string err;
    return xbase::fieldcodec::codec_for(type).encode(in, f, buf.data(), &err);
}

std::uint32_t raw_u32le(const std::vector<char>& b, std::size_t off) {
    return static_cast<std::uint32_t>(static_cast<unsigned char>(b[off]))
         | (static_cast<std::uint32_t>(static_cast<unsigned char>(b[off + 1])) << 8)
         | (static_cast<std::uint32_t>(static_cast<unsigned char>(b[off + 2])) << 16)
         | (static_cast<std::uint32_t>(static_cast<unsigned char>(b[off + 3])) << 24);
}

// The exact bytes a numeric field gets on disk (N/F codec, 2026-12-08).
std::string numeric_bytes(char type, std::uint32_t len, std::uint8_t dec,
                          const std::string& in) {
    xbase::FieldDef f{};
    f.type = type;
    f.length = len;
    f.decimals = dec;
    std::vector<char> buf(len, ' ');
    std::string err;
    (void)xbase::fieldcodec::codec_for(type).encode(in, f, buf.data(), &err);
    return std::string(buf.begin(), buf.end());
}

std::string numeric_read(char type, const std::string& bytes, std::uint8_t dec) {
    xbase::FieldDef f{};
    f.type = type;
    f.length = static_cast<std::uint32_t>(bytes.size());
    f.decimals = dec;
    return xbase::fieldcodec::codec_for(type).decode(bytes.data(), bytes.size(), f);
}

xbase::fieldcodec::NumericFit fit(const std::string& in, int w, int d, std::string& out) {
    return xbase::fieldcodec::format_fixed_numeric(in, w, d, out);
}

}  // namespace

int main() {
    // ---- N / F: dBASE file format, right-justified fixed point (2026-12-08) ----
    // The finding: REPLACE stored 12.5 in N(8,2) as "12.5    " (left, unscaled).
    check(numeric_bytes('N', 8, 2, "12.5") == "   12.50", "N(8,2) 12.5 -> '   12.50'");
    check(numeric_bytes('N', 8, 2, "-7") == "   -7.00", "N(8,2) -7 -> '   -7.00'");
    check(numeric_bytes('F', 8, 2, "12.5") == "   12.50", "F uses the same rule as N");
    check(numeric_bytes('N', 6, 0, "42") == "    42", "N(6,0) 42 right-justified");
    check(numeric_bytes('N', 8, 2, "3.333") == "    3.33", "extra decimals round down");
    check(numeric_bytes('N', 8, 2, "2.675") == "    2.68",
          "half rounds away from zero on the DIGITS (2.675 is 2.67499.. as a double)");
    check(numeric_bytes('N', 8, 2, "-2.675") == "   -2.68", "negative half rounds away from zero");
    check(numeric_bytes('N', 8, 2, "9.999") == "   10.00", "rounding carries into the integer part");
    check(numeric_bytes('N', 8, 2, ".5") == "    0.50", "a bare fraction gets its leading zero");
    check(numeric_bytes('N', 8, 2, "-0.001") == "    0.00", "a value rounding to zero has no sign");
    check(numeric_bytes('N', 8, 2, "+5") == "    5.00", "a plus sign is accepted and dropped");
    check(numeric_bytes('N', 8, 2, "007.1") == "    7.10", "leading zeros dropped");
    check(numeric_bytes('N', 8, 2, "99999.99") == "99999.99", "exactly full width fits");
    check(numeric_bytes('N', 8, 2, "") == "        ", "blank stays blank");
    check(numeric_bytes('N', 5, 0, "12.7") == "   13", "N(5,0) rounds to an integer");
    // Unvalidated paths (COPY, SORT) must not blank what they cannot format: a
    // foreign overflow marker and odd text keep the legacy copy.
    check(numeric_bytes('N', 8, 2, "********") == "********", "foreign asterisks survive");
    check(numeric_bytes('N', 8, 2, "abc") == "abc     ", "non-number keeps the legacy copy");
    // Reads are lenient: both alignments, NUL padding and asterisks.
    check(numeric_read('N', "   12.50", 2) == "12.50", "right-justified reads trimmed");
    check(numeric_read('N', "12.5    ", 2) == "12.5", "legacy left-aligned still reads");
    check(numeric_read('N', std::string("12.5\0\0\0\0", 8), 2) == "12.5", "NUL pad trims");
    check(numeric_read('N', "********", 2) == "********", "overflow marker reads as asterisks");
    check(numeric_read('N', "        ", 2).empty(), "blank reads empty");
    {
        using xbase::fieldcodec::NumericFit;
        std::string out;
        check(fit("100000", 8, 2, out) == NumericFit::Overflow && out == "100000.00",
              "100000 in N(8,2) is Overflow (9 chars)");
        check(fit("-9999.99", 8, 2, out) == NumericFit::Ok && out == "-9999.99",
              "the sign counts in the width and fits");
        check(fit("-99999.99", 8, 2, out) == NumericFit::Overflow, "sign pushes past width");
        check(fit("99999.995", 8, 2, out) == NumericFit::Overflow,
              "rounding UP past the width is Overflow");
        check(fit("1,234.5", 10, 2, out) == NumericFit::Format, "thousands separator is Format");
        check(fit("1e3", 10, 2, out) == NumericFit::Format, "exponent is Format");
        check(fit("-", 10, 2, out) == NumericFit::Format, "a lone sign is Format");
        check(fit("1.2.3", 10, 2, out) == NumericFit::Format, "two points is Format");
        check(fit("   ", 10, 2, out) == NumericFit::Blank, "spaces are Blank");
    }
    {
        // What COPY TO AS and SORT accept from a stored cell (2026-12-08).
        using xbase::fieldcodec::NumericFit;
        using xbase::fieldcodec::numeric_cell_copyable;
        NumericFit f = NumericFit::Ok;
        check(numeric_cell_copyable("   12.50", 8, 2), "a right-justified cell copies");
        check(numeric_cell_copyable("12.5", 8, 2), "a legacy left-aligned value copies");
        check(numeric_cell_copyable("", 8, 2, &f) && f == NumericFit::Blank, "blank copies");
        check(numeric_cell_copyable(std::string("\0\0\0\0", 4), 4, 0), "NUL pad copies as blank");
        check(numeric_cell_copyable("********", 8, 2), "a foreign asterisk marker copies as is");
        check(!numeric_cell_copyable("abc", 8, 2, &f) && f == NumericFit::Format,
              "text in an N field refuses (Format)");
        check(!numeric_cell_copyable("12*4", 8, 2, &f) && f == NumericFit::Format,
              "a partial asterisk run is not a marker");
        check(!numeric_cell_copyable("123456.7", 8, 2, &f) && f == NumericFit::Overflow,
              "a number wider than its field refuses (Overflow)");
    }

    // ---- I: int32 (M1 regression) ----
    check(roundtrip('I', 4, "50000000") == "50000000", "I 50000000 round-trip (AIF-017)");
    check(roundtrip('I', 4, "2147483647") == "2147483647", "I INT32_MAX round-trip");
    check(roundtrip('I', 4, "-2147483648") == "-2147483648", "I INT32_MIN round-trip");
    check(roundtrip('I', 4, "0") == "0", "I zero round-trip");
    check(!encode_ok('I', 4, "3000000000"), "I rejects > INT32_MAX");
    check(!encode_ok('I', 4, "-3000000000"), "I rejects < INT32_MIN");
    check(!encode_ok('I', 4, "12x"), "I rejects non-numeric");
    {
        xbase::FieldDef f{}; f.type = 'I'; f.length = 4;
        std::vector<char> buf(4, ' ');
        check(xbase::fieldcodec::codec_for('I').decode(buf.data(), 4, f).empty(),
              "I all-spaces decodes to blank");
    }

    // ---- B: IEEE-754 double ----
    check(roundtrip('B', 8, "3.14159") == "3.14159", "B 3.14159 round-trip");
    check(roundtrip('B', 8, "-2.5") == "-2.5", "B -2.5 round-trip");
    check(roundtrip('B', 8, "0") == "0", "B zero round-trip");
    check(roundtrip('B', 8, "123456.789") == "123456.789", "B 123456.789 round-trip");
    check(roundtrip('B', 8, "1000000") == "1000000", "B integral double no separators");
    check(!encode_ok('B', 8, "abc"), "B rejects non-numeric");
    {
        xbase::FieldDef f{}; f.type = 'B'; f.length = 8;
        std::vector<char> buf(8, ' ');
        check(xbase::fieldcodec::codec_for('B').decode(buf.data(), 8, f).empty(),
              "B all-spaces decodes to blank");
    }

    // ---- Y: currency int64 scaled 10^4 ----
    check(roundtrip('Y', 8, "12.3456") == "12.3456", "Y 12.3456 round-trip");
    check(roundtrip('Y', 8, "-99.9999") == "-99.9999", "Y -99.9999 round-trip");
    check(roundtrip('Y', 8, "0") == "0", "Y zero round-trip");
    check(roundtrip('Y', 8, "1000000.5") == "1000000.5", "Y 1000000.5 round-trip");
    check(roundtrip('Y', 8, "1.23456") == "1.2345", "Y truncates beyond 4dp");
    check(roundtrip('Y', 8, "922337203685477.5807") == "922337203685477.5807",
          "Y near-int64-max round-trip");
    check(!encode_ok('Y', 8, "1.2.3"), "Y rejects double decimal point");
    check(!encode_ok('Y', 8, "x"), "Y rejects non-numeric");

    // ---- T: datetime = JDN + milliseconds ----
    check(roundtrip('T', 8, "20240923143000") == "20240923143000",
          "T 2024-09-23 14:30:00 round-trip");
    check(roundtrip('T', 8, "19560214000000") == "19560214000000",
          "T 1956-02-14 midnight round-trip");
    check(roundtrip('T', 8, "20240101") == "20240101000000",
          "T 8-digit date expands to midnight");
    check(roundtrip('T', 8, "") == "", "T blank round-trip");
    check(!encode_ok('T', 8, "2024"), "T rejects short stamp");
    check(!encode_ok('T', 8, "20241301000000"), "T rejects month 13");
    check(!encode_ok('T', 8, "20240101250000"), "T rejects hour 25");

    // Anchor the date/time math to known values (VFP-consistent JDN).
    {
        xbase::FieldDef f{}; f.type = 'T'; f.length = 8;
        std::vector<char> buf(8, ' ');
        std::string err;
        xbase::fieldcodec::codec_for('T').encode("19700101000000", f, buf.data(), &err);
        check(raw_u32le(buf, 0) == 2440588u, "T 1970-01-01 encodes JDN 2440588");
        check(raw_u32le(buf, 4) == 0u, "T midnight encodes 0 ms");

        std::vector<char> buf2(8, ' ');
        xbase::fieldcodec::codec_for('T').encode("20240101143000", f, buf2.data(), &err);
        // 14:30:00 -> ((14*60+30)*60)*1000 = 52,200,000 ms
        check(raw_u32le(buf2, 4) == 52200000u, "T 14:30:00 encodes 52,200,000 ms");
    }

    // ---- X: pronoun (M4 demonstrative custom type) ----
    check(roundtrip('X', 8, "she/her") == "she/her", "X single set round-trip");
    check(roundtrip('X', 8, "she/her; they/them") == "she/her; they/them",
          "X stack (multi-set) round-trip");
    check(roundtrip('X', 8, "THEY/THEM") == "they/them", "X case-insensitive");
    check(roundtrip('X', 8, "she") == "she/her", "X subject-only expands to sub/obj");
    check(roundtrip('X', 8, "he/him/his") == "he/him", "X accepts full triple");
    check(roundtrip('X', 8, "ze/zir; ask") == "ze/zir; ask", "X neopronoun + ask");
    check(roundtrip('X', 8, "") == "", "X blank round-trip");
    check(!encode_ok('X', 8, "foo/bar"), "X rejects unknown set");
    check(encode_ok('X', 8, "she;he;they;ze;xe;it;ask;she"), "X depth-8 full stack OK");
    check(!encode_ok('X', 8, "she;he;they;ze;xe;it;ask;she;he"),
          "X rejects a 9th set past depth-8");

    // ---- register_codec: the public custom-type extension point ----
    // Prove a brand-new type char the engine has never heard of can be installed
    // at runtime and immediately round-trips through the same seam.
    {
        xbase::fieldcodec::Codec demo{};
        demo.name = "demo-upper";
        demo.encode = [](const std::string& text, const xbase::FieldDef& f,
                         char* out, std::string*) -> bool {
            std::memset(out, ' ', f.length);
            const std::size_t n = text.size() < f.length ? text.size() : f.length;
            for (std::size_t i = 0; i < n; ++i) {
                const char c = text[i];
                out[i] = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
            }
            return true;
        };
        demo.decode = [](const char* bytes, std::size_t len,
                         const xbase::FieldDef&) -> std::string {
            std::string s(bytes, bytes + len);
            while (!s.empty() && s.back() == ' ') s.pop_back();
            return s;
        };
        xbase::fieldcodec::register_codec('~', demo);
        check(std::string(xbase::fieldcodec::codec_for('~').name) == "demo-upper",
              "register_codec installs a runtime custom type");
        check(roundtrip('~', 6, "abc") == "ABC",
              "runtime custom codec transforms + round-trips");
    }

    if (failures == 0) {
        std::cout << "field_codec: N/F right-justified fixed point with rounding, overflow "
                     "and lenient read; I/B/Y/T binary codecs round-trip at boundaries; "
                     "X pronoun stack round-trips; register_codec installs a runtime "
                     "custom type; JDN/ms anchored to known values. PASS\n";
        return 0;
    }
    std::cerr << "field_codec: " << failures << " check(s) failed.\n";
    return 1;
}
