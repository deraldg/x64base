// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: the keys a new row is given (declared PRIMARY / registered unique, SID)
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: supported

// src/cli/row_key_plan.cpp
//
// WM-11 (AIF-177): moved here from append_support.cpp, unchanged but for the
// trace switch, so the shared commit (table_commit_core.cpp) and journal
// replay (table_state.cpp) mint a SQL-inserted row's keys exactly as APPEND
// does, without linking APPEND's console output into the ODBC driver.

#include "cli/row_key_plan.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstdint>
#include <iostream>
#include <limits>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "xbase.hpp"
#include "xbase_64.hpp"
#include "cli/unique_registry.hpp"

namespace
{
    // DQ-0261: where the name-only SID notice goes, and the tables already told.
    dottalk::rowkeys::NoticeSink g_notice_sink = nullptr;
    std::mutex g_notice_mu;
    std::set<std::string> g_notice_told;

    static std::string up_copy(std::string s)
    {
        for (char& ch : s)
            ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        return s;
    }

    static std::string trim_copy(std::string s)
    {
        auto is_space = [](unsigned char ch){ return std::isspace(ch) != 0; };
        while (!s.empty() && is_space(static_cast<unsigned char>(s.front())))
            s.erase(s.begin());
        while (!s.empty() && is_space(static_cast<unsigned char>(s.back())))
            s.pop_back();
        return s;
    }

    static int field_index_by_name_ci(xbase::DbArea& A, const std::string& name)
    {
        const std::string want = up_copy(name);
        const auto defs = A.fields();

        for (size_t i = 0; i < defs.size(); ++i) {
            if (up_copy(defs[i].name) == want)
                return static_cast<int>(i) + 1;
        }

        return 0;
    }

    // Highest numeric value currently held in `field1`, plus one.
    //
    // THIS IS A FULL-TABLE SCAN AND THAT IS O(n) PER APPEND, so appending m rows
    // into a table of n costs O(m*(n+m)). Invisible on teaching data, quadratic
    // on anything real. THE FAST PATH IS NOT WRITTEN HERE ON PURPOSE and the
    // reason is a correctness trap rather than effort -- see the note below, so
    // the next person does not "optimise" this into a duplicate-key generator.
    //
    // WHY NOT ASK THE INDEX. cli/order_nav.hpp::order_last_recno() would give
    // the highest key in one seek instead of n reads, and index_manager carries
    // activeTagMatchesField(). Two things must be settled first, and neither is
    // settleable by reading:
    //   1. DELETED ROWS. The scan below walks them DELIBERATELY -- a deleted row
    //      can be RECALLed and its key stays reserved until PACK. An ordered
    //      container may omit deleted rows depending on SET DELETED. If the
    //      highest key sits on a deleted row the index does not show, the fast
    //      path issues a key that is already taken, and the collision only
    //      appears when somebody recalls the row. That is worse than slow.
    //   2. TAG IDENTITY. A tag can be built on an expression, not a bare field.
    //      Matching by tag NAME (tags are conventionally named for their field,
    //      as CDX ADDTAG SID does) is a guess, and a wrong guess here reads the
    //      wrong column's maximum.
    // Both are answerable with a runtime proof against a table with a deleted
    // high key and an expression tag. Until that proof exists, correct and slow
    // beats fast and occasionally wrong.
    //
    // RECNO64: this loop addresses records through the 64-bit accessors. It used
    // int32_t recno()/recCount()/gotoRec(), whose own declaration in xbase.hpp
    // says "use recno64()/recCount64() for the authoritative value" -- so the key
    // generator could not reach the record space X64_METRICS proves in the
    // default suite on every run. The engine's headline claim and its key
    // generator disagreed, and nothing in the suite could see it.
    static long long compute_next_numeric(xbase::DbArea& A, int field1)
    {
        long long mx = std::numeric_limits<long long>::min();

        const std::uint64_t save  = A.recno64();
        const std::uint64_t total = A.recCount64();

        // A value that is present but not parseable as an integer cannot be
        // compared, so it cannot raise the maximum. SILENCE WAS THE DEFECT: the
        // old catch(...) swallowed these, so an overflowing or corrupt key made
        // the maximum read LOW and the next APPEND could hand out a number that
        // is already in the table -- the one way uniqueness-by-construction
        // fails while everybody is doing everything right. Counted and reported.
        std::uint64_t unreadable = 0;
        std::uint64_t first_unreadable_rec = 0;
        std::string   first_unreadable_val;

        for (std::uint64_t r = 1; r <= total; ++r)
        {
            if (!A.gotoRec64(r)) continue;
            if (!A.readCurrent()) continue;

            // Autokey / unique generation must scan deleted physical records too.
            // Deleted rows can be recalled; their keys remain reserved until PACK.
            std::string v = A.get(field1);
            if (v.empty()) continue;

            try
            {
                long long n = std::stoll(v);
                if (n > mx) mx = n;
            }
            catch (...)
            {
                if (unreadable == 0) {
                    first_unreadable_rec = r;
                    first_unreadable_val = v;
                }
                ++unreadable;
            }
        }

        if (save > 0) {
            A.gotoRec64(save);
            A.readCurrent();
        }

        if (unreadable > 0) {
            std::cout << "APPEND: WARNING -- " << unreadable
                      << " value(s) in the key field could not be read as a number "
                      << "and were skipped when computing the next key (first at "
                      << "record " << first_unreadable_rec << ": \""
                      << first_unreadable_val << "\"). The generated key may "
                      << "collide with one of them.\n";
        }

        if (mx == std::numeric_limits<long long>::min())
            return 1;

        return mx + 1;
    }

    // A PLANNED WRITE AND NOT AN IMMEDIATE ONE, AND THE REASON IS MEASURED.
    //
    // compute_next_numeric() SCANS THE TABLE, and a scan MOVES THE RECORD
    // BUFFER: it ends with A.gotoRec64(save); A.readCurrent();, and
    // readCurrent() RELOADS THAT BUFFER FROM DISK. Anything an earlier
    // generator had set in the buffer and not yet written is gone.
    //
    // MEASURED 2026-09-08 on build Sep 07 2026 16:35:05. Table
    // (EMPNO N(6,0), SID N(6,0), LNAME C(12)), EMPNO declared PRIMARY: APPEND
    // produced SID=1 and EMPNO BLANK -- IN THE DECLARING PROCESS, on a build
    // where every PKPOLICY generation marker read green. The declared,
    // header-stamped primary key was computed, set in the buffer, and then
    // destroyed by the NEXT generator's scan; only the last generator's field
    // survived to writeCurrent(). The row came out with a blank primary key
    // that the write funnel then REFUSES to let anyone fill, because a primary
    // key is minted at creation and never edited.
    //
    // WHY NO SPEC SAW IT: every fixture in this tree that generates a key uses
    // a field named SID, which is both the registry's declared field and the
    // one the SID planner below mints by name. One generator, nothing to
    // destroy. A PROBE separated the two candidate causes in one process: a
    // lone declared field NOT named SID minted correctly, so the registry path
    // works, and the same field beside a SID column did not. It is
    // dottalkpp/data/scripts/pk_gen_probe.dts, and it was WRITTEN AS SCRATCH
    // UNDER THE IGNORED tmp/ AND PROMOTED so this comment could cite a path a
    // reader can open. It is still the only instrument in the tree that tells
    // this defect apart from a dead registry path in one run, so a red
    // PROBE_B1 on a later build is this bug coming back.
    //
    // WHY THIS SHAPE rather than re-setting the value after the last scan: the
    // fix has to survive a THIRD generator being added by somebody who never
    // reads this comment. Planning first and applying once makes the invariant
    // STRUCTURAL -- no generator may write into a buffer another generator is
    // still going to disturb -- instead of a rule the next author has to know.
    struct PlannedKey { int field1; std::string value; };

    // DQ-0149 K3 third part, ruling K-h ("stop minting numbers into blank
    // UNIQUE fields? Yes, only IDENTITY mints"): the only field numbered here
    // is the one-field PRIMARY key, which reads as PRIMARY + IDENTITY (K-b). A
    // field marked only SET UNIQUE FIELD <f> ON stays blank on APPEND, as a
    // C field such as a customer code must (before, APPEND wrote "1" into
    // it). DOTTALK_UNIQUE_MINT=1 brings the old numbering back for a table
    // that relied on it. SID numbered by name is plan_sid_if_needed below.
    // AUTOINC plan, x64 step (owner 2026-12-25 PT: the counter goes behind the
    // existing one-field primary key; card "Old programs refuse it"). The
    // x64 header's autoq_next holds the next number once DBF64_FLAG_AUTOQ_LIVE
    // is set. Before that, the number comes from reading the table, and the
    // counter starts there. Either way it is stored back one higher, so a
    // number is never handed out twice, even after PACK.
    //
    // THE LAST OTHER ROW IS READ AS A FLOOR. Rows can reach the file without
    // drawing from the counter: APPEND n and COMMIT count their keys forward
    // from the first row's number, and a binary that knows the flag still
    // writes those rows at the end of the file. The highest of them is almost
    // always the last row, so one extra record read keeps the counter ahead of
    // them; identity_written() below moves it for those paths as well.
    //
    // THAT IS ENOUGH FOR X64 ONLY, whose counter no other program can pass by.
    // Another program can add rows to a VFP or classic table, in any order: 5
    // and then 2 made this one hand out 5 again (measured 2026-12-30). There
    // every row is read once per open, and later only the rows added since
    // (DbArea::highestAutoInc).
    //
    // VFP STEP (2026-12-30). A VFP field declared AUTOINC keeps the same
    // counter in its own field descriptor, with a step (DbArea::readAutoInc).
    // It is in use from the moment it is declared. CLASSIC STEP, the same day:
    // a dBASE or FoxPro 2.6 table keeps one in spare bytes of the same
    // descriptor, behind the same DbArea calls.
    static bool is_x64_key(const xbase::DbArea& A, int field1)
    {
        return A.versionByte() == xbase::DBF_VERSION_64 && field1 > 0 &&
               A.primaryFieldIndex() == field1;
    }

    static bool is_identity_field(const xbase::DbArea& A, int field1)
    {
        return is_x64_key(A, field1) || A.isAutoIncField(field1);
    }

    // Every field of the table that has a counter.
    static std::vector<int> identity_fields(const xbase::DbArea& A)
    {
        std::vector<int> out;
        A.refreshAutoInc();   // classic: maybe declared by another program since this open
        for (int f = 1; f <= static_cast<int>(A.fields().size()); ++f)
            if (is_identity_field(A, f)) out.push_back(f);
        return out;
    }

    struct Counter { bool live = false; long long next = 0; long long step = 1; };

    // False when the header cannot be read. `live` false: not in use yet.
    static bool read_counter(xbase::DbArea& A, int field1, Counter& c)
    {
        c = Counter{};
        if (A.isAutoIncField(field1)) {
            int step = 1;
            if (!A.readAutoInc(field1, c.next, step)) return false;
            c.step = step;
            c.live = true;
            return true;
        }
        std::uint64_t stored = 0;
        bool live = false;
        if (!is_x64_key(A, field1) || !A.readAutoQNext64(stored, live)) return false;
        c.live = live && stored <= static_cast<std::uint64_t>(std::numeric_limits<long long>::max());
        c.next = c.live ? static_cast<long long>(stored) : 0;
        return true;
    }

    static bool store_counter(xbase::DbArea& A, int field1, long long next)
    {
        if (A.isAutoIncField(field1)) return A.storeAutoIncNext(field1, next);
        return next >= 1 && A.storeAutoQNext64(static_cast<std::uint64_t>(next));
    }

    static long long last_other_row_value(xbase::DbArea& A, int field1)
    {
        if (A.isAutoIncField(field1)) {
            const std::uint64_t n = A.recCount64();
            return A.highestAutoInc(field1, n > 0 && n == A.recno64() ? n - 1 : n);
        }
        const std::uint64_t save = A.recno64();
        std::uint64_t r = A.recCount64();
        if (r > 0 && r == save) --r;
        long long out = std::numeric_limits<long long>::min();
        if (r >= 1 && A.gotoRec64(r) && A.readCurrent()) {
            try {
                const std::string v = A.get(field1);
                if (v.find_first_not_of(' ') != std::string::npos) out = std::stoll(v);
            } catch (...) {}
        }
        if (save > 0) { A.gotoRec64(save); A.readCurrent(); }
        return out;
    }

    static long long identity_next(xbase::DbArea& A, int field1, bool trace)
    {
        Counter c;
        long long next = 0;
        const char* from = "table scan";
        if (read_counter(A, field1, c) && c.live) {
            next = c.next;
            from = "header counter";
            const long long last = last_other_row_value(A, field1);
            if (last != std::numeric_limits<long long>::min() && last >= next) {
                next = last + c.step;
                from = "header counter, raised above the rows";
            }
        } else {
            next = compute_next_numeric(A, field1);
        }
        if (next < std::numeric_limits<long long>::max() - c.step)
            (void)store_counter(A, field1, next + c.step);
        if (trace)
            std::cout << "[APPEND TRACE] numbered field #" << field1 << " next=" << next
                      << " (" << from << ")\n";
        return next;
    }

    static bool mint_every_unique()
    {
        const char* v = std::getenv("DOTTALK_UNIQUE_MINT");
        return v && v[0] == '1' && v[1] == '\0';
    }

    static void plan_registered_uniques(xbase::DbArea& A, std::vector<PlannedKey>& plan, bool trace)
    {
        std::vector<std::string> uniq;
        std::string primary;

        try
        {
            uniq = unique_reg::list_unique_fields(A);
            primary = up_copy(unique_reg::primary_field(A));
        }
        catch (...)
        {
            return;
        }
        const bool every = mint_every_unique();

        for (const auto& f : uniq)
        {
            if (!every && up_copy(f) != primary) continue;   // K-h: only the identity key mints
            const int idx = field_index_by_name_ci(A, f);
            if (idx <= 0) continue;

            const std::string v = A.get(idx);
            if (!trim_copy(v).empty()) continue;

            if (is_identity_field(A, idx)) {
                plan.push_back(PlannedKey{idx, std::to_string(identity_next(A, idx, trace))});
                continue;
            }
            const long long next = compute_next_numeric(A, idx);
            if (trace) {
                std::cout << "[APPEND TRACE] unique field " << f
                          << " (#" << idx << ") next=" << next << "\n";
            }
            plan.push_back(PlannedKey{idx, std::to_string(next)});
        }
    }

    // A field declared AUTOINC, blank on the new row. Its counter is in the
    // field's descriptor (VFP and classic).
    static void plan_autoinc_fields(xbase::DbArea& A, std::vector<PlannedKey>& plan, bool trace)
    {
        for (const int f : identity_fields(A)) {
            if (!A.isAutoIncField(f)) continue;
            if (std::any_of(plan.begin(), plan.end(), [f](const PlannedKey& p) { return p.field1 == f; })) continue;
            if (!trim_copy(A.get(f)).empty()) continue;
            plan.push_back(PlannedKey{f, std::to_string(identity_next(A, f, trace))});
        }
    }

    // DQ-0261: one line per table per process, only when a sink is installed.
    // Keyed by the table's file, so two aliases of one table share the notice.
    static void note_name_only_sid(xbase::DbArea& A, long long next)
    {
        dottalk::rowkeys::NoticeSink sink = nullptr;
        {
            std::lock_guard<std::mutex> lk(g_notice_mu);
            sink = g_notice_sink;
            if (!sink) return;
            std::string key = up_copy(A.filename());
            if (key.empty()) key = up_copy(A.name());
            if (!g_notice_told.insert(key).second) return;
        }
        std::string table = A.name();
        if (table.empty()) table = "this table";
        // AUTOINC ruling A-e (2026-12-25 PT): the advice must be one this
        // table accepts. SET UNIQUE FIELD ... PRIMARY is stored in the x64
        // header only; a VFP or classic table refuses it, so those are told
        // what replaces the name rule instead of a command they cannot run.
        // Same test as DbArea::setPrimaryKeyDurable (x64_field_meta.cpp).
        const bool x64 = (A.versionByte() == xbase::DBF_VERSION_64);
        const auto v = A.versionByte();
        const bool vfp = (v == 0x30 || v == 0x31 || v == 0x32);
        const int sid = field_index_by_name_ci(A, "SID");
        const bool integer = sid > 0 && A.fields()[static_cast<std::size_t>(sid - 1)].type == 'I';
        sink("NOTE: " + table + ".SID was numbered " + std::to_string(next) +
             " only because the field is named SID; nothing declares it. Numbering by"
             " name will end." +
             std::string(x64 ? " To keep it: SET UNIQUE FIELD SID PRIMARY."
                       : vfp ? (integer ? " To keep it: SET AUTOINC FIELD SID."
                                        : " To keep it: make SID an integer (I) field, then"
                                          " SET AUTOINC FIELD SID.")
                       : " To keep it: SET AUTOINC FIELD SID.") +
             " (Shown once per table.)");
    }

    static void plan_sid_if_needed(xbase::DbArea& A, std::vector<PlannedKey>& plan, bool trace)
    {
        const int sid = field_index_by_name_ci(A, "SID");
        if (sid <= 0) return;

        // ALREADY PLANNED BY THE REGISTRY, AND THE BLANK CHECK BELOW CANNOT SEE
        // THAT. A field can be declared PRIMARY and also be named SID -- the
        // PKPOLICY fixture is exactly that table -- and the plan has not been
        // applied to the buffer yet, so A.get() still reads blank. Without this
        // the same field is planned twice; the two values agree today because
        // both come from the same scan of the same column, and relying on that
        // agreement is how a duplicate-key generator gets written by accident.
        for (const PlannedKey& p : plan) {
            if (p.field1 == sid) return;
        }

        const std::string v = A.get(sid);
        if (!trim_copy(v).empty()) return;

        const long long next = compute_next_numeric(A, sid);
        if (trace) {
            std::cout << "[APPEND TRACE] SID field #" << sid << " next=" << next << "\n";
        }
        plan.push_back(PlannedKey{sid, std::to_string(next)});
        note_name_only_sid(A, next);
    }
} // namespace

namespace dottalk::rowkeys {

std::vector<std::string> minted_field_names(xbase::DbArea& A)
{
    std::vector<std::string> out;
    try {
        if (mint_every_unique()) {
            for (const auto& f : unique_reg::list_unique_fields(A)) out.push_back(up_copy(f));
        } else if (const std::string p = up_copy(unique_reg::primary_field(A)); !p.empty()) {
            out.push_back(p);
        }
    } catch (...) {}
    for (int f = 1; f <= static_cast<int>(A.fields().size()); ++f)
        if (A.isAutoIncField(f)) out.push_back(up_copy(A.fields()[static_cast<std::size_t>(f - 1)].name));
    out.push_back("SID");
    return out;
}

long long identity_peek(xbase::DbArea& A, int field1)
{
    Counter c;
    if (!is_identity_field(A, field1) || !read_counter(A, field1, c) || !c.live)
        return compute_next_numeric(A, field1);
    // The same floor identity_next takes; there is no new blank row yet, so the
    // last row is a real one.
    long long next = c.next;
    if (A.isAutoIncField(field1)) {
        const long long highest = A.highestAutoInc(field1, A.recCount64());
        return highest >= next ? highest + c.step : next;
    }
    const std::uint64_t save = A.recno64();
    const std::uint64_t n = A.recCount64();
    if (n >= 1 && A.gotoRec64(n) && A.readCurrent()) {
        try {
            const long long last = std::stoll(A.get(field1));
            if (last >= next) next = last + c.step;
        } catch (...) {}
    }
    if (save > 0) { A.gotoRec64(save); A.readCurrent(); }
    return next;
}

void identity_secure(xbase::DbArea& A)
{
    try {
        for (const int f : identity_fields(A)) {
            const long long scan = compute_next_numeric(A, f);   // deleted rows included
            Counter c;
            if (!read_counter(A, f, c)) continue;
            if (!c.live ? scan >= 1 : scan > c.next) (void)store_counter(A, f, scan);
        }
    } catch (...) {}
}

void identity_written(xbase::DbArea& A, int field1, long long value)
{
    try {
        Counter c;
        if (!is_identity_field(A, field1) || !read_counter(A, field1, c) || !c.live) return;   // not in use: the scan finds it
        if (value >= std::numeric_limits<long long>::max() - c.step) return;
        if (value + c.step > c.next) (void)store_counter(A, field1, value + c.step);
    } catch (...) {}
}

bool has_counter(xbase::DbArea& A)
{
    try {
        const std::uint8_t v = A.versionByte();
        return v == xbase::DBF_VERSION_64 ? is_x64_key(A, A.primaryFieldIndex()) : A.hasAutoIncField();
    } catch (...) { return false; }
}

bool counter_ready(xbase::DbArea& A, std::string& why)
{
    if (!has_counter(A)) return true;
    try {
        for (const int f : identity_fields(A)) {
            Counter c;
            if (read_counter(A, f, c) && (!c.live || store_counter(A, f, c.next))) continue;
            why = "the counter of field " + up_copy(A.fields()[static_cast<std::size_t>(f - 1)].name) +
                  " could not be written, so no row was added";
            return false;
        }
        return true;
    } catch (...) { why = "the counter could not be read, so no row was added"; return false; }
}

bool numbers_fit(xbase::DbArea& A, int field1, std::uint64_t rows, std::string& why)
{
    if (rows == 0 || !is_identity_field(A, field1)) return true;
    const auto& f = A.fields()[static_cast<std::size_t>(field1 - 1)];
    long long top = 0;
    if (f.type == 'I' || f.type == 'i') top = std::numeric_limits<std::int32_t>::max();
    else if ((f.type == 'N' || f.type == 'n') && f.length <= 18) {
        const int digits = f.decimals > 0 ? f.length - f.decimals - 1 : f.length;
        for (int i = 0; i < digits; ++i) top = top * 10 + 9;
        if (A.isAutoIncField(field1)) top = std::min(top, 4294967294LL);   // the counter has four bytes
    } else return true;
    const long long next = identity_peek(A, field1);
    const long long step = rows > 1 ? identity_step(A, field1) : 1;
    if (next <= top && rows - 1 <= static_cast<std::uint64_t>((top - next) / step)) return true;
    why = "22003: " + up_copy(f.name) + " has too few numbers left for " + std::to_string(rows) +
          " new row(s): the next is " + std::to_string(next) + " and the field holds up to " +
          std::to_string(top);
    return false;
}

void number_current_row(xbase::DbArea& A)
{
    // Drawing a number reads the last row, which reloads the record buffer, so
    // every number is drawn before the first one is set.
    std::vector<PlannedKey> plan;
    for (const int f : identity_fields(A))
        if (trim_copy(A.get(f)).empty()) plan.push_back(PlannedKey{f, std::to_string(identity_next(A, f, false))});
    for (const PlannedKey& p : plan) (void)A.set(p.field1, p.value);
}

long long identity_step(xbase::DbArea& A, int field1)
{
    Counter c;
    try { return is_identity_field(A, field1) && read_counter(A, field1, c) ? c.step : 1; }
    catch (...) { return 1; }
}

long long identity_first_free(xbase::DbArea& A, int field1)
{
    return std::max(1LL, compute_next_numeric(A, field1));
}

std::vector<std::pair<int, std::string>> plan_new_row_keys(xbase::DbArea& A, bool trace)
{
    std::vector<std::pair<int, std::string>> out;
    try
    {
        if (!A.readCurrent())
            return out;
        // PLAN FIRST, APPLY ONCE (the note above PlannedKey). Every scan
        // reloads the buffer, so the caller sets nothing until all are planned.
        std::vector<PlannedKey> plan;
        plan_registered_uniques(A, plan, trace);
        plan_autoinc_fields(A, plan, trace);
        plan_sid_if_needed(A, plan, trace);
        // Re-read rather than trust the buffer the last scan left behind.
        if (!A.readCurrent())
            return {};
        for (const PlannedKey& p : plan) out.emplace_back(p.field1, p.value);
    }
    catch (...)
    {
        out.clear();
    }
    return out;
}

namespace {
thread_local bool g_minted_armed = false;
thread_local std::vector<MintedRow> g_minted;
} // namespace

void minted_rows_arm() { g_minted.clear(); g_minted_armed = true; }
std::vector<MintedRow> minted_rows_take() {
    g_minted_armed = false;
    std::vector<MintedRow> out;
    out.swap(g_minted);
    return out;
}
void set_notice_sink(NoticeSink sink) noexcept
{
    std::lock_guard<std::mutex> lk(g_notice_mu);
    g_notice_sink = sink;
}

void minted_rows_note(MintedRow row) { if (g_minted_armed) g_minted.push_back(std::move(row)); }
bool minted_rows_armed() noexcept { return g_minted_armed; }

} // namespace dottalk::rowkeys
