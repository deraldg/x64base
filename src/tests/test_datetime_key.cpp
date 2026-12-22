// @dottalk.file v1
// subsystem: xindex
// layer: test
// owns: the T field index key (xindex/datetime_key.hpp)
// project: project.x64base.runtime
// lane: AIF-211
// owner: member.derald
// status: supported
//
// DQ-0250 step 2: byte order of the 8-byte key is time order, the key reads
// back as the text it came from, and a blank sorts below every value.

#include "cli/inx_key.hpp"
#include "xindex/datetime_key.hpp"
#include "xindex/lmdb_key.hpp"
#include "xindex/sort_key.hpp"

#include <cstdio>
#include <iostream>
#include <random>
#include <string>

namespace {

int failures = 0;

void check(bool ok, const std::string& what)
{
    if (!ok) { ++failures; std::cout << "datetime_key: FAIL -- " << what << "\n"; }
}

std::string stamp(int y, int mo, int d, int h, int mi, int s, int ms)
{
    char buf[40];
    std::snprintf(buf, sizeof buf, "%04d%02d%02d%02d%02d%02d.%03d", y, mo, d, h, mi, s, ms);
    std::string t(buf);
    return ms == 0 ? t.substr(0, 14) : t;   // the display form (ruling MS-a)
}

} // namespace

int main()
{
    using namespace xindex;

    // Random stamps: the display text's own order is time order.
    std::mt19937 rng(250);
    const auto pick = [&rng](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    std::string prev = stamp(1, 1, 1, 0, 0, 0, 0);
    for (int i = 0; i < 200000; ++i) {
        const std::string t = i % 3 == 0
            ? prev.substr(0, 8) + stamp(2000, 1, 1, pick(0, 23), pick(0, 59), pick(0, 59), pick(0, 999)).substr(8)
            : stamp(pick(1, 9999), pick(1, 12), pick(1, 28), pick(0, 23), pick(0, 59), pick(0, 59), pick(0, 999));
        const std::string a = dtkey::key(prev), b = dtkey::key(t);
        if ((a < b) != (prev < t) || (a == b) != (prev == t)) { check(false, "order of " + prev + " and " + t); break; }
        std::string back;
        if (b.size() != dtkey::kKeyLen || !dtkey::key_text(b, back) || back != t) {
            check(false, t + " reads back as " + back);
            break;
        }
        prev = t;
    }

    // Every millisecond of one second is its own key, in order.
    std::string last = dtkey::key("20240115115959.999");
    for (int ms = 0; ms < 1000; ++ms) {
        const std::string k = dtkey::key(stamp(2024, 1, 15, 12, 0, 0, ms));
        if (!(last < k)) { check(false, "millisecond " + std::to_string(ms)); break; }
        last = k;
    }

    const std::string blank = dtkey::key("");
    check(blank == dtkey::key("              ") && blank < dtkey::key("00010101"), "a blank is below every value");
    check(dtkey::key("20240115") == dtkey::key("20240115000000"), "a date is midnight");
    check(dtkey::key("20240115120000.5") == dtkey::key("20240115120000.500000"), "zeros at the end");
    check(dtkey::key("20231231235959.999") < dtkey::key("20240101"), "year end");
    check(dtkey::key("20240229") != blank && dtkey::key("20230229") == blank, "29 February");
    for (const char* bad : {"2024", "20241301", "20240115240000", "20240115126000", "2024-01-15", "20240115.5",
                            "20240115120000.", "20240115120000.5x", "ABCDEFGH"})
        check(dtkey::key(bad) == blank, std::string("not a datetime: ") + bad);

    // Finer than a millisecond: a lower bound that equals nothing.
    bool between = false;
    const std::string lower = dtkey::key("20240115120000.2505", &between);
    check(between && lower == dtkey::key("20240115120000.251"), "finer than a millisecond");
    check(dtkey::key("20240115235959.9995", &between) < dtkey::key("20240116") && between, "last half millisecond of a day");

    // The builders route T through it; other types keep their bytes.
    check(lmdbkey::base_key_text('T', 8, "20240115120000") == dtkey::key("20240115120000"), "LMDB builder");
    check(lmdbkey::base_key_length('T', 8) == 8 && lmdbkey::base_key_text('D', 8, "20240115") == "20240115", "D unchanged");
    const xbase::FieldDef t_field{"STAMP", 'T', 8, 0}, d_field{"DAY", 'D', 8, 0};
    check(dottalk::inxkey::version_for(t_field) == 4 && dottalk::inxkey::version_for(d_field) == 3, "INX version");
    check(!dottalk::inxkey::version_keys_comparable(t_field, 3) && dottalk::inxkey::version_keys_comparable(d_field, 2),
          "INX version check");

    // CNX and the B+tree sort by the same key.
    const auto kind = sortkey::kind_for_field_type('T');
    const auto entry = [&](const char* raw, std::uint64_t rn) { return sortkey::derive(raw, kind, rn, false); };
    check(sortkey::less(entry("20240115060000", 2), entry("20240115120000", 1), kind), "CNX order in a day");
    check(!sortkey::less(entry("20240115120000", 1), entry("20240115120000.000", 1), kind) &&
          !sortkey::less(entry("20240115120000.000", 1), entry("20240115120000", 1), kind), "CNX equal times");
    check(sortkey::less(entry("", 9), entry("00010101", 1), kind), "CNX blank first");

    if (failures == 0) std::cout << "datetime_key: PASS\n";
    return failures == 0 ? 0 : 1;
}
