// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: recovery puts each new row of a killed COMMIT in the table once (TBJ5 B and L records), and writes an existing row only where nothing else did (TBJ6 V and W records)
// project: project.x64base.runtime
// lane: engine_integrity
// owner: member.derald
// status: supported
//
// A COMMIT killed halfway leaves some of its new rows in the table and the whole
// transaction in the log. Each case builds one such table by hand, forges the
// log a commit writes, lets recovery run, and compares every row.
//
// The last cases are the controls: a log without a B record is an older build's
// and is replayed as before (every insert appends), and a header that does not
// allow a B record is refused.
//
// What it does not cover: that COMMIT writes the B record at the right place.
// The kill sweep in the pull request that added this file did that with the
// real program.

#include "cli/table_state.hpp"
#include "common/path_state.hpp"
#include "xbase.hpp"
#include "xbase_locks.hpp"
#include "xbase/dbf_create.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using Rows = std::vector<std::string>;

int g_failures = 0;
int g_cases = 0;

std::string hex(const std::string& s) {
    static const char* d = "0123456789abcdef";
    std::string out;
    for (const unsigned char c : s) { out.push_back(d[c >> 4]); out.push_back(d[c & 15]); }
    return out;
}

std::string slurp(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void spew(const fs::path& p, const std::string& s) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out.write(s.data(), static_cast<std::streamsize>(s.size()));
}

// NOTE is wider than a disk sector, so a row can be torn inside it.
const std::string kNote(1200, 'n');

struct Table {
    fs::path dbf;
    std::uint64_t data = 0, reclen = 0;

    explicit Table(const fs::path& dir, const std::string& name) : dbf(dir / (name + ".dbf")) {
        using xbase::dbf_create::FieldSpec;
        FieldSpec mark, qty, note;
        mark.name = "MARK"; mark.type = 'C'; mark.len = 8;
        qty.name = "QTY";   qty.type = 'N';  qty.len = 6; qty.nullable = true;
        note.name = "NOTE"; note.type = 'C'; note.len = 1200;
        std::string err;
        if (!xbase::dbf_create::create_dbf(dbf.string(), std::vector<FieldSpec>{mark, qty, note},
                                           xbase::dbf_create::Flavor::X64, err))
            std::cout << "create failed: " << err << "\n";
        xbase::DbArea a;
        a.open(dbf.string());
        data = a.dataStart64();
        reclen = a.recLength64();
        a.close();
    }

    void add(const std::string& mark, bool deleted = false) {
        xbase::DbArea a;
        a.open(dbf.string());
        a.appendBlank();
        a.readCurrent();
        if (!mark.empty()) { a.set(1, mark); a.set(2, "7"); a.set(3, kNote); a.writeCurrent(); }
        if (deleted) a.deleteCurrent();
        a.close();
    }

    // MARK of each row; "*" in front when deleted, "~" behind when QTY is NULL,
    // "!" behind when the rest of a filled row is not whole.
    Rows rows() const {
        xbase::DbArea a;
        a.open(dbf.string());
        Rows out;
        for (std::uint64_t r = 1; r <= a.recCount64(); ++r) {
            a.gotoRec64(r);
            a.readCurrent();
            std::string m = a.get(1);
            m.erase(m.find_last_not_of(' ') + 1);
            const bool null = a.fieldIsNullFromBuffer(2);
            if (!m.empty() && a.get(3).compare(0, kNote.size(), kNote) != 0) m += "!";
            out.push_back((a.isDeleted() ? "*" : "") + m + (null ? "~" : ""));
        }
        a.close();
        return out;
    }

    std::uint64_t at(std::uint64_t recno) const { return data + (recno - 1) * reclen; }
    void log(const std::string& text) const { spew(dbf.string() + ".tbj", text); }
    bool has_log() const { return fs::exists(dbf.string() + ".tbj"); }
    void recover() const {
        xbase::DbArea a;
        a.open(dbf.string());
        (void)dottalk::table::recover_table_buffer_journal(a);
        a.close();
    }
};

// The V record of a row as it stands in the file now: one FNV-1a hash for each
// piece a write can be cut into.
std::string before(const Table& t, std::uint64_t recno) {
    const std::string all = slurp(t.dbf);
    std::string out = "V " + std::to_string(recno);
    for (std::uint64_t from = 0; from < t.reclen;) {
        const std::uint64_t to = std::min({from + 512 - (t.at(recno) + from) % 512, (from / 4096 + 1) * 4096, t.reclen});
        std::uint64_t h = 1469598103934665603ULL;
        for (auto i = from; i < to; ++i) {
            h ^= static_cast<unsigned char>(all[static_cast<std::size_t>(t.at(recno) + i)]);
            h *= 1099511628211ULL;
        }
        std::string x(16, '0');
        for (int i = 15; i >= 0; --i, h >>= 4) x[static_cast<std::size_t>(i)] = "0123456789abcdef"[h & 15];
        out += " " + x;
        from = to;
    }
    return out + "\n";
}

void put(const Table& t, std::uint64_t recno, const std::string& mark, const std::string& qty = "7",
         const std::string& note = kNote) {
    xbase::DbArea a;
    a.open(t.dbf.string());
    a.gotoRec64(recno); a.readCurrent();
    a.set(1, mark); a.set(2, qty); a.set(3, note);
    a.writeCurrent();
    a.close();
}

std::string change(int recno, const std::string& mark) {
    return "U " + std::to_string(recno) + " 1 S 1:" + hex(mark) + "\n";
}

std::string insert(int key, const std::string& mark) {
    return "I " + std::to_string(key) + " 1 S\n"     // APPEND BLANK, then the values
           "U " + std::to_string(key) + " 1 S 1:" + hex(mark) + " 2:" + hex("7") + " 3:" + hex(kNote) + "\n";
}

// Three new rows, A, B and C, behind a table of one row.
std::string log_of(const std::string& tail = "B 1\nC 6\n", const std::string& head = "TBJ5 T\n") {
    return head + insert(2, "A") + insert(3, "B") + insert(4, "C") + tail;
}

std::string show(const Rows& r) {
    std::string s;
    for (const auto& m : r) s += "[" + m + "]";
    return s;
}

void expect(const std::string& what, const Table& t, const Rows& want, bool log_left = false) {
    ++g_cases;
    const Rows got = t.rows();
    const bool ok = got == want && t.has_log() == log_left;
    std::cout << (ok ? "ok    " : "FAIL  ") << what << "\n";
    if (ok) return;
    ++g_failures;
    std::cout << "      want " << show(want) << (log_left ? " and the log kept" : "")
              << "\n      got  " << show(got) << (t.has_log() ? " and the log kept" : "") << "\n";
}

} // namespace

int main() {
    const fs::path dir = fs::temp_directory_path() /
        ("x64_insert_once_" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir / "sys");
    dottalk::paths::set_slot(dottalk::paths::Slot::SYS, dir / "sys");
    int n = 0;
    const auto table = [&] { Table t(dir, "T" + std::to_string(++n)); t.add("seed"); return t; };
    const Rows whole{"seed", "A", "B", "C"};
    const std::vector<std::string> marks{"A", "B", "C"};

    // Killed after k whole rows, with and without the blank of the next one.
    for (int k = 0; k <= 3; ++k) {
        for (int blank = 0; blank <= (k < 3 ? 1 : 0); ++blank) {
            Table t = table();
            for (int i = 0; i < k; ++i) t.add(marks[static_cast<std::size_t>(i)]);
            if (blank) t.add("");
            t.log(log_of());
            t.recover();
            const std::string what = std::to_string(k) + " rows written" + (blank ? " and one blank" : "");
            expect(what, t, whole);
            t.log(log_of());          // the log outlived its replay: nothing may move
            t.recover();
            expect(what + ", replayed again", t, whole);
        }
    }

    {   // The row is in the file, the header does not count it yet.
        Table t = table();
        const std::string head = slurp(t.dbf).substr(0, static_cast<std::size_t>(t.data));
        t.add("");
        std::string all = slurp(t.dbf);
        all.replace(0, head.size(), head);
        spew(t.dbf, all);
        t.log(log_of());
        t.recover();
        expect("the header count is one behind", t, whole);
    }
    {   // The append itself was cut off.
        Table t = table();
        t.add("A");
        fs::resize_file(t.dbf, t.at(2) + 100);
        t.log(log_of());
        t.recover();
        expect("the file ends inside a row", t, whole);
    }
    {   // The header counts rows the disk never got.
        Table t = table();
        t.add("A"); t.add("B");
        fs::resize_file(t.dbf, t.at(3));
        t.log(log_of());
        t.recover();
        expect("the header count is ahead of the file", t, whole);
    }
    for (const char rest : {' ', '\0'}) {   // Half a row reached the disk.
        Table t = table();
        t.add("A"); t.add("");
        const std::string before = slurp(t.dbf);      // the blank row the append wrote
        xbase::DbArea a;
        a.open(t.dbf.string());
        a.gotoRec64(3); a.readCurrent(); a.set(1, "B"); a.set(2, "7"); a.set(3, kNote); a.writeCurrent();
        a.close();
        std::string all = slurp(t.dbf);
        const std::uint64_t cut = (t.at(3) / 512 + 2) * 512;
        for (auto i = static_cast<std::size_t>(cut); i < t.at(4); ++i) all[i] = rest ? before[i] : '\0';
        spew(t.dbf, all);
        t.log(log_of());
        t.recover();
        expect(rest ? "a row torn at a sector, then blanks" : "a row torn at a sector, then zeros", t, whole);
    }
    {
        Table t = table();
        t.add("A"); t.add("B"); t.add("C");
        std::string all = slurp(t.dbf);
        for (std::uint64_t i = t.at(3); i < t.at(4); ++i) all[static_cast<std::size_t>(i)] = '\0';
        spew(t.dbf, all);
        t.log(log_of());
        t.recover();
        expect("a row of zeros inside the run", t, whole);
    }

    // Somebody else added a row after the crash. It is never written over.
    {
        Table t = table();
        t.add("other");
        t.log(log_of());
        t.recover();
        expect("somebody else's row, none of ours", t, {"seed", "other", "A", "B", "C"});
    }
    {
        Table t = table();
        t.add("A"); t.add("other");
        t.log(log_of());
        t.recover();
        expect("one of ours, then somebody else's", t, {"seed", "A", "other", "B", "C"});
    }
    {   // Its values start like ours and it does not end where a write is cut.
        Table t = table();
        xbase::DbArea a;
        a.open(t.dbf.string());
        a.appendBlank(); a.readCurrent(); a.set(1, "A"); a.writeCurrent();
        a.close();
        t.log(log_of());
        t.recover();
        expect("a row that starts like ours", t, {"seed", "A!", "A", "B", "C"});
    }
    {
        Table t = table();
        t.add("A"); t.add("edited"); t.add("C");
        t.log(log_of());
        t.recover();
        expect("one of ours, changed since, keeps the change", t, {"seed", "A", "edited", "C"});
    }

    // A recovery that was killed itself, behind somebody else's row.
    {
        Table t = table();
        t.add("A"); t.add("other"); t.add("B");
        t.log(log_of("B 1\nC 6\nL 2 2\nB 3\n"));
        t.recover();
        expect("the second recovery goes on", t, {"seed", "A", "other", "B", "C"});
    }
    {
        Table t = table();
        t.add("A"); t.add("other");
        t.log(log_of("B 1\nC 6\nL 2 2\nB 1"));   // cut inside the number
        t.recover();
        expect("half a B record is not used", t, {"seed", "A", "other", "B", "C"});
    }
    {   // COMMIT failed on B, kept it, and was killed when it was given again.
        Table t = table();
        t.add("A"); t.add(""); t.add("C"); t.add("B");
        t.log(log_of("B 1\nC 6\nL 2 2\nL 4 4\nB 4\nC 6\n"));
        t.recover();
        expect("a COMMIT given twice", t, {"seed", "A", "", "C", "B"});
    }

    {   // Two logs of one group on one table: the second one's row follows the first one's.
        Table t = table();
        t.add("A");
        t.log("TBJ5 T\n" + insert(2, "A") + insert(3, "B") + "B 1\nC 4\n");
        spew(t.dbf.string() + ".tbj2", "TBJ5 T\n" + insert(2, "C") + "B 3\nC 2\n");
        t.recover();
        expect("two logs for one table", t, whole);
    }

    {   // A deleted new row, a NULL, a new row left blank, and a change to an old row.
        const std::string log = "TBJ5 T\n" + insert(2, "A") + "D 2 1\n" + insert(3, "B") + "U 3 1 S 2:~\n"
                                "I 4 1 S\nU 1 1 S 1:" + hex("SEED") + "\nB 1\nC 9\n";
        for (int k = 0; k <= 2; ++k) {
            Table t = table();
            if (k > 0) t.add("A");           // killed before its delete flag
            if (k > 1) t.add("");
            t.log(log);
            t.recover();
            expect("deleted, NULL and blank rows, " + std::to_string(k) + " written", t, {"SEED", "*A", "B~", ""});
        }
    }

    // Changes to existing rows (TBJ6). Rows 1 to 3 are seed, b, c; the log makes them X, Y, Z.
    const auto three = [&] { Table t = table(); t.add("b"); t.add("c"); return t; };
    const auto changes = [&](const Table& t, const std::string& tail = "C 3\n") {
        return "TBJ6 T\n" + change(1, "X") + change(2, "Y") + change(3, "Z") + before(t, 1) + before(t, 2) +
               before(t, 3) + tail;
    };
    const auto aside = [](const Table& t, int n = 1) {
        return fs::exists(t.dbf.string() + ".tbj.conflict" + (n == 1 ? "" : std::to_string(n)));
    };
    const auto expect_aside = [&](const std::string& what, const Table& t, const Rows& want, bool want_aside) {
        expect(what, t, want);
        ++g_cases;
        if (aside(t) == want_aside) return;
        ++g_failures;
        std::cout << "FAIL  " << what << ": the log was " << (want_aside ? "not " : "") << "set aside\n";
    };
    for (int k = 0; k <= 3; ++k) {
        Table t = three();
        const std::string log = changes(t);
        const Rows want{"X", "Y", "Z"};
        for (int i = 1; i <= k; ++i) put(t, static_cast<std::uint64_t>(i), want[static_cast<std::size_t>(i - 1)]);
        t.log(log);
        t.recover();
        expect_aside(std::to_string(k) + " changes written", t, want, false);
        t.log(log);
        t.recover();
        expect_aside(std::to_string(k) + " changes written, replayed again", t, want, false);
    }
    {
        Table t = three();
        const std::string log = changes(t);
        put(t, 1, "X");
        put(t, 3, "theirs");
        t.log(log);
        t.recover();
        expect_aside("somebody else changed a row before its turn", t, {"X", "Y", "theirs"}, true);
        t.log(log);
        t.recover();
        expect("the next one does not replace the log set aside", t, {"X", "Y", "theirs"});
        ++g_cases;
        if (!aside(t, 2)) { ++g_failures; std::cout << "FAIL  no second log set aside\n"; }
    }
    {
        Table t = three();
        const std::string log = changes(t);
        put(t, 2, "theirs");
        t.log(log);
        t.recover();
        expect_aside("or after it", t, {"X", "theirs", "Z"}, true);
    }
    {
        Table t = three();
        const std::string log = changes(t);
        put(t, 1, "X", "9");   // another field of a row that had its change
        t.log(log);
        t.recover();
        expect_aside("another field of a written row", t, {"X", "Y", "Z"}, false);
        ++g_cases;
        xbase::DbArea a;
        a.open(t.dbf.string());
        a.gotoRec64(1); a.readCurrent();
        if (a.get(2).find('9') == std::string::npos) { ++g_failures; std::cout << "FAIL  their field is gone\n"; }
        a.close();
    }
    {   // COMMIT stopped short, alive: only row 2 waits. Row 3 was changed again since.
        Table t = three();
        const std::string log = changes(t, "C 3\nW 2\n");
        put(t, 1, "X"); put(t, 3, "later");
        t.log(log);
        t.recover();
        expect_aside("a W record: the rows it does not name are done", t, {"X", "Y", "later"}, false);
    }
    {   // Stopped short on row 2, typed again with a new value for row 1, which is done by the K.
        Table t = three();
        const std::string first = changes(t, "C 3\nK 1 1\nW 2 3\n");
        put(t, 1, "X");
        t.log(first + change(1, "XX") + before(t, 1) + before(t, 2) + before(t, 3) + "C 4\n");
        t.recover();
        expect_aside("a COMMIT given twice, with a later change", t, {"XX", "Y", "Z"}, false);
    }
    {
        Table t = three();
        const std::string log = changes(t, "C 3\nW 2\n" + change(3, "never committed"));
        put(t, 1, "X"); put(t, 3, "Z");
        t.log(log);
        t.recover();
        expect_aside("a change logged after the marker was not committed", t, {"X", "Y", "Z"}, false);
    }
    {   // Changed and deleted: killed between the two writes; and only deleted.
        Table t = three();
        const std::string log = "TBJ6 T\n" + change(1, "X") + "D 1 2\nD 2 1\nD 3 1\n" + before(t, 1) + before(t, 2) +
                                before(t, 3) + "C 4\n";
        put(t, 1, "X"); put(t, 3, "theirs");
        t.log(log);
        t.recover();
        expect_aside("deletes", t, {"*X", "*b", "theirs"}, true);
    }
    {   // A change of the long field, cut off at a disk sector.
        Table t = three();
        const std::string note(1200, 'm');
        const std::string old = slurp(t.dbf);
        const std::string log = "TBJ6 T\nU 2 1 S 1:" + hex("Y") + " 3:" + hex(note) + "\n" + before(t, 2) + "C 1\n";
        put(t, 2, "Y", "7", note);
        std::string all = slurp(t.dbf);
        for (auto i = static_cast<std::size_t>((t.at(2) / 512 + 2) * 512); i < t.at(3); ++i) all[i] = old[i];
        spew(t.dbf, all);
        t.log(log);
        t.recover();
        ++g_cases;
        xbase::DbArea a;
        a.open(t.dbf.string());
        a.gotoRec64(2); a.readCurrent();
        if (a.get(1).compare(0, 1, "Y") != 0 || a.get(3).compare(0, 1200, note) != 0 || aside(t)) {
            ++g_failures; std::cout << "FAIL  a change torn at a sector is not finished\n";
        }
        a.close();
    }
    {
        Table t = three();
        t.log("TBJ5 T\n" + change(1, "X") + before(t, 1) + "C 1\n");
        t.recover();
        expect("a V record in a TBJ5 log is refused", t, {"seed", "b", "c"}, true);
    }

    // A value that cannot be used: damaged, for no field, or a NULL where none is
    // allowed. The row is written whole or not at all, and the log is not thrown away.
    for (const std::string& bad : std::vector<std::string>{" 1:5Z", " 9:59", " 1:~", " 1:59 2:3Z", " 1:59 9:59", " 1x:59", " 1:59 2x:39", " +1:59"}) {
        Table t = three();
        t.log("TBJ6 T\nU 2 1 S" + bad + "\n" + change(3, "Z") + before(t, 2) + before(t, 3) + "C 2\n");
        t.recover();
        expect_aside("a changed row with" + bad, t, {"seed", "b", "Z"}, true);
    }
    {   // No V record: an older build's log, and a group with two areas on one table.
        Table t = three();
        t.log("TBJ4 T\nU 2 1 S 1:59\nU 2 2 S 2:3Z\nD 2 3\n" + change(3, "Z") + "C 4\n");
        t.recover();
        expect_aside("the same without V records", t, {"seed", "b", "Z"}, true);
    }
    {
        Table t = table();
        t.log("TBJ5 T\n" + insert(2, "A") + "I 3 1 S\nU 3 1 S 1:59 2:3Z\nU 1 1 S 1:" + hex("SEED") + "\nB 1\nC 5\n");
        t.recover();
        expect_aside("a new row with a damaged value", t, {"SEED"}, true);
    }
    {   // Somebody holds row 2: it alone waits, and a later change to row 1 stays.
        Table t = three();
        t.log(changes(t));
        const auto other = xbase::locks::new_owner("other");
        xbase::DbArea a;
        a.open(t.dbf.string());
        ++g_cases;
        if (!xbase::locks::try_lock_path(t.dbf.string() + ".lock.2", other)) { ++g_failures; std::cout << "FAIL  no lock\n"; }
        t.recover();
        expect("a row somebody holds waits", t, {"X", "b", "Z"}, true);
        put(t, 1, "seed");
        (void)xbase::locks::unlock_path(t.dbf.string() + ".lock.2", other);
        t.recover();
        expect("and is written at the next USE, alone", t, {"seed", "Y", "Z"});
        a.close();
    }
    {   // Nobody writes beside a log that waits; one USE could not settle refuses no more.
        Table t = three();
        xbase::DbArea a;
        a.open(t.dbf.string());
        const auto check = [&](const std::string& what, bool refused) {
            std::string why;
            const bool got = !xbase::locks::try_lock_record(a, 1, &why);
            if (!got) xbase::locks::unlock_record(a, 1);
            ++g_cases;
            if (got != refused) { ++g_failures; std::cout << "FAIL  " << what << ": " << why << "\n"; }
        };
        check("no log", false);
        t.log("TBJ6 T\n" + change(1, "X") + before(t, 1));
        check("a log that was never decided", false);
        t.log(changes(t));
        check("a decided one", true);
        t.recover();
        check("replayed", false);
        t.log("TBJ9 T\nC 1\n");
        check("a newer build's", true);
        t.recover();
        check("the same after USE", false);
        spew(t.dbf.string() + ".tbj2", "TBJ1 T\n" + change(1, "X") + "C 1\n");
        check("the second writer's log", true);
        {   // Also for a program that has a row staged since before that log.
            const auto me = xbase::locks::current_owner();
            const auto staged = [&](std::uint64_t recno) {
                return xbase::locks::try_lock_record_staged(a, recno, me) == xbase::locks::StageLockResult::Locked;
            };
            const fs::path log2 = t.dbf.string() + ".tbj2", away = t.dbf.string() + ".away";
            fs::rename(log2, away);
            const bool first = staged(1);
            fs::rename(away, log2);
            ++g_cases;
            if (!first || staged(2)) { ++g_failures; std::cout << "FAIL  a row staged after the second writer's log\n"; }
            (void)xbase::locks::release_staged_records(a, me);
        }
        fs::remove(t.dbf.string() + ".tbj2");
        fs::remove(t.dbf.string() + ".tbj");

        // USE beside a program in COMMIT judges nothing: if that program dies
        // now, its log refuses as any other. A COMMIT that ended unfinished says so.
        const std::string lock = t.dbf.string() + ".tbj.lock";
        auto other = xbase::locks::new_owner("other");
        t.log(changes(t));
        (void)xbase::locks::try_lock_path(lock, other);
        check("another program in COMMIT", false);
        t.recover();
        check("the same after USE", false);
        (void)xbase::locks::unlock_path(lock, other);
        check("it died after that USE", true);
        other.member = "journal.unfinished";
        (void)xbase::locks::try_lock_path(lock, other);
        check("another program's unfinished COMMIT", true);
        t.recover();
        check("the same after USE there", true);
        (void)xbase::locks::unlock_path(lock, other);

        // A row somebody holds: this USE did not settle the log, so it refuses on.
        (void)xbase::locks::try_lock_path(t.dbf.string() + ".lock.2", other);
        t.recover();
        check("a USE that had to leave a held row", true);
        (void)xbase::locks::unlock_path(t.dbf.string() + ".lock.2", other);
        t.recover();
        check("the USE that wrote it", false);

        // This program's own unfinished COMMIT: only that COMMIT goes on.
        namespace tt = dottalk::table;
        tt::set_enabled(3, true);
        tt::set_persistence_mode(3, tt::BufferPersistenceMode::RamJournal);
        (void)tt::journal_note_buffer_on(3, t.dbf.string());
        tt::ChangeEntry e;
        e.recno = 2; e.dirty_flags = tt::CHANGE_UPDATE; e.priority = 1; e.new_values[1] = "Q";
        (void)tt::journal_note_change(3, e);
        (void)tt::journal_begin_commit(3);
        check("this program in COMMIT", false);
        tt::journal_note_unfinished(3, true);
        check("its unfinished COMMIT", true);
        {   // Its lock says so to other programs, and was not away for that.
            xbase::locks::LockHolder said;
            ++g_cases;
            if (!xbase::locks::path_lock_holder(lock, &said) || said.member != "journal.unfinished" ||
                xbase::locks::set_path_lock_member(lock, xbase::locks::new_owner("x"), "x")) {
                ++g_failures; std::cout << "FAIL  the lock of an unfinished COMMIT: " << said.member << "\n";
            }
        }
        {
            const tt::CommittingScope again({3});
            check("the same COMMIT again", false);
        }
        check("and after it", true);
        tt::journal_note_unfinished(3, false);
        check("nothing of it unprotected any more", false);
        tt::journal_leave_to_recovery(3);
        check("left to recovery", true);
        t.recover();
        check("and recovered", false);
        a.close();
    }
    {   // Half a W names too few rows: it is no W. A damaged one neither.
        for (const std::string& w : std::vector<std::string>{"W 2 ", "W 2 x3\n"}) {
            Table t = three();
            t.log(changes(t) + w);
            t.recover();
            expect("a log that ends in a damaged W", t, {"X", "Y", "Z"});
        }
        Table t = three();
        t.log(changes(t) + "W 2 3\n");
        t.recover();
        expect("a whole W", t, {"seed", "Y", "Z"});
    }

    // Codex, board.worklog #3656. A list that is no list of numbers settles nothing.
    for (const std::string& w : std::vector<std::string>{"W 2 18446744073709551616", "W 2 -3", "W 2 +3", "W 2x", "W"}) {
        Table t = three();
        t.log(changes(t) + w + "\n");
        t.recover();
        expect("a log with " + w, t, {"X", "Y", "Z"});
    }
    // Nor does a mark that was cut off: the rows are written again.
    for (const std::string& k : std::vector<std::string>{"K", "K 1", "K 1 ", "K 1 3", "B 1", "U 3 1 S 1:", "V 1 12"}) {
        Table t = three();
        t.log(changes(t) + k);
        t.recover();
        expect("a log cut off at " + k, t, {"X", "Y", "Z"});
    }
    // A record number that is none: nothing of that log is written, and it is kept.
    for (const std::string& u : std::vector<std::string>{"U 2x 1 S 1:59", "D -1 1", "U 18446744073709551616 1 S 1:59", "U 0 1 S 1:59", "D"}) {
        Table t = three();
        t.log("TBJ6 T\n" + change(1, "X") + u + "\n" + before(t, 1) + "C 2\n");
        t.recover();
        expect("a log with " + u, t, {"seed", "b", "c"}, true);
    }
    // USE, a change, USE again: a log that names a row the table lacks is done after the first.
    for (const bool checked : {false, true}) {
        Table t = three();
        t.log((checked ? "TBJ6 T\n" : "TBJ4 T\n") + change(1, "X") + change(9, "Y") + (checked ? before(t, 1) + "V 9 0000000000000000\n" : "") + "C 2\n");
        t.recover();
        expect_aside("a row the table does not have" + std::string(checked ? "" : ", an older log"), t, {"X", "b", "c"}, true);
        put(t, 1, "seed");
        t.recover();
        expect("the same after a change and another USE", t, {"seed", "b", "c"});
    }

    {   // Only a second writer's log: refused, the lock given back, and USE finishes it.
        Table t = three();
        xbase::DbArea a;
        a.open(t.dbf.string());
        const fs::path log2 = t.dbf.string() + ".tbj2";
        spew(log2, changes(t));
        ++g_cases;
        if (xbase::locks::try_lock_record(a, 1) || xbase::locks::try_lock_table(a) ||
            fs::exists(t.dbf.string() + ".lock.1") || fs::exists(t.dbf.string() + ".lock")) {
            ++g_failures; std::cout << "FAIL  a second writer's log alone\n";
        }
        t.recover();
        ++g_cases;
        if (fs::exists(log2) || !xbase::locks::try_lock_record(a, 1)) { ++g_failures; std::cout << "FAIL  the same after USE\n"; }
        xbase::locks::unlock_record(a, 1);
        expect("and its changes are written", t, {"X", "Y", "Z"});
        a.close();
    }
    {   // What cannot be read has not said that it decided nothing: the log stays, and refuses.
        Table t = three();
        xbase::DbArea a;
        a.open(t.dbf.string());
        const auto refused = [&](const std::string& what) {
            t.recover();
            ++g_cases;
            if (!xbase::locks::try_lock_record(a, 1) && t.has_log()) return;
            ++g_failures; std::cout << "FAIL  " << what << "\n";
            xbase::locks::unlock_record(a, 1);
        };
        const fs::path log = t.dbf.string() + ".tbj", groups = dir / "sys" / "GROUPS.dbf";
        fs::create_directory(log);
        refused("a log that cannot be read");
        fs::remove(log);
        spew(groups, "no table");
        t.log("TBJ2 T\n" + change(1, "X") + "P some:1:1#1 2\n");
        refused("a group COMMIT whose list of decisions cannot be read");
        fs::remove(groups);
        t.recover();
        expect("the same with no list: never decided", t, {"seed", "b", "c"});
        a.close();
    }

    // Controls.
    {
        Table t = table();
        t.add("A");
        t.log(log_of("C 6\n", "TBJ1 T\n"));
        t.recover();
        expect("no B record: replayed as before", t, {"seed", "A", "A", "B", "C"});
    }
    {
        Table t = table();
        t.log(log_of("B 1\nC 6\n", "TBJ4 T\n"));
        t.recover();
        expect("a B record in a TBJ4 log is refused", t, {"seed"}, true);
    }
    {
        Table t = table();
        t.log(log_of("B 1\nR\n"));
        t.recover();
        expect("no C marker: thrown away", t, {"seed"});
    }

    std::error_code ec;
    fs::remove_all(dir, ec);
    std::cout << g_cases << " cases, " << g_failures << " failed\n";
    if (g_cases != 147) { std::cout << "FAIL: 147 cases were expected\n"; return 1; }
    return g_failures == 0 ? 0 : 1;
}
