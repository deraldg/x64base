// @dottalk.file v1
// subsystem: xbase
// layer: test
// owns: the T field codec (xbase/field_codec.cpp)
// project: project.x64base.runtime
// lane: AIF-211
// owner: member.derald
// status: supported
//
// DQ-0250 step 3: a T field reads and writes milliseconds. The bytes on disk
// are checked as bytes, so reading and writing cannot be wrong together.

#include "xbase.hpp"
#include "xbase/field_codec.hpp"
#include "xindex/datetime_key.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>

namespace {

int failures = 0;

void check(bool ok, const std::string& what)
{
    if (!ok) { ++failures; std::cout << "datetime_codec: FAIL -- " << what << "\n"; }
}

std::string bytes_of(std::uint32_t day, std::uint32_t ms)
{
    std::string b;
    for (const std::uint32_t v : {day, ms})
        for (int i = 0; i < 4; ++i) b += static_cast<char>((v >> (8 * i)) & 0xFF);
    return b;
}

constexpr std::uint32_t kDay = 2460325;          // 2024-01-15 as a Julian day number
constexpr std::uint32_t kNoon = 12u * 3600000u;

} // namespace

int main()
{
    using namespace xbase;
    const auto& codec = fieldcodec::codec_for('T');
    FieldDef f{};
    f.type = 'T';
    f.length = 8;

    const auto write = [&](const std::string& text, std::string& out) {
        char b[8];
        std::memset(b, 0x55, sizeof b);
        std::string err;
        const bool ok = codec.encode(text, f, b, &err);
        out.assign(b, sizeof b);
        return ok;
    };
    const auto stores = [&](const std::string& text, std::uint32_t day, std::uint32_t ms) {
        std::string b;
        check(write(text, b) && b == bytes_of(day, ms), "'" + text + "' stored other bytes");
    };
    const auto refuses = [&](const std::string& text) {
        std::string b, out;
        check(!write(text, b), "'" + text + "' was stored");
        check(!fieldcodec::normalize_datetime_text(text, out), "'" + text + "' passed the write check");
    };
    const auto reads = [&](std::uint32_t day, std::uint32_t ms, const std::string& want) {
        const std::string got = codec.decode(bytes_of(day, ms).data(), 8, f);
        check(got == want, "read '" + got + "', expected '" + want + "'");
    };

    // Every millisecond of a second: bytes, text and index key agree.
    for (std::uint32_t ms = 0; ms < 1000; ++ms) {
        char t[32];
        std::snprintf(t, sizeof t, ms ? "20240115120000.%03u" : "20240115120000", static_cast<unsigned>(ms));
        stores(t, kDay, kNoon + ms);
        reads(kDay, kNoon + ms, t);
        std::string back;
        check(xindex::dtkey::key_text(xindex::dtkey::key(t), back) && back == t, std::string(t) + " as an index key");
    }

    // Whole seconds are the same bytes and the same text as before.
    stores("20240115", kDay, 0);
    stores("20240115120000", kDay, kNoon);
    stores("20240115120000.000", kDay, kNoon);
    stores("", 0, 0);
    reads(0, 0, "");
    reads(kDay, 0, "20240115000000");

    // Rounding, half away from zero, across a second, midnight, a leap day and a year.
    stores("20240115120000.5", kDay, kNoon + 500);
    stores("20240115120000.0004999", kDay, kNoon);
    stores("20240115120000.0005", kDay, kNoon + 1);
    stores("20240115120000.9995", kDay, kNoon + 1000);
    stores("20240115235959.9994", kDay, 86399999);
    stores("20240115235959.9995", kDay + 1, 0);
    stores("20240228235959.9999", kDay + 45, 0);
    reads(kDay + 45, 0, "20240229000000");
    std::string a, b;
    check(write("20231231235959.9995", a) && write("20240101", b) && a == b, "rounding into the next year");

    // The last moment of year 9999, and what is refused.
    check(write("99991231235959.9994", a) && codec.decode(a.data(), 8, f) == "99991231235959.999", "the last moment");
    for (const char* bad : {"99991231235959.9995", "20240115120000.", "20240115.5", "20240115120000.12x",
                            "20240115120000.1.2", ".5", "2024011512", "20240115240000", "20240115126000",
                            "20240230", "20230229", "21000229", "20241301", "20240100", "2024-01-15"})
        refuses(bad);
    stores("20240229", kDay + 45, 0);
    check(write("20000229", a), "29 February 2000");

    // The write check gives the text a read gives, and says when it rounded.
    const auto normal = [&](const std::string& in, const std::string& want, bool rounds) {
        std::string out;
        bool rounded = !rounds;
        check(fieldcodec::normalize_datetime_text(in, out, &rounded) && out == want && rounded == rounds,
              "'" + in + "' became '" + out + "'");
    };
    normal("20240115120000.2504", "20240115120000.250", true);
    normal("20240115120000.2500", "20240115120000.250", false);
    normal("20240115120000.000", "20240115120000", false);
    normal("20240115235959.9999", "20240116000000", true);
    normal("20240115", "20240115", false);
    normal("  ", "", false);

    std::cout << (failures ? "datetime_codec: FAIL\n" : "datetime_codec: PASS\n");
    return failures ? 1 : 0;
}
