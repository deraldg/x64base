// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: what an open x64 table allows while its header cannot be read (AIF-045)
// project: project.x64base.runtime
// lane: AIF-045
// owner: member.derald
// status: supported

// src/tests/test_open_table_read_fault.cpp
//
// An open table asks its own header again, before every write and every lock for
// writing, whether it is protected (DbArea::mayWriteNow). Here that one read
// fails, short or with an I/O error, by a buffer put between the table and its
// file. Codex asked for this in its review of PR 1374 (BBS post 3666).
//
//   F1  every direct write and every new lock for writing is refused, the file is
//       as it was, and no lock file is left
//   F2  once reads work again, the rule in the file counts: written when the table
//       is open, refused when it was protected meanwhile
//   F3  COMMIT, with one change, two, and a new row, with the read failing from the
//       n-th time on, for each n: as long as nothing is decided or written, it
//       stops, with the file as it was, the changes waiting, no decision in the log and
//       no lock. The same COMMIT then works, and finishes one that had begun: no row
//       is missing, none is there twice
//   F4  a decided change in the log of a table that is opened again waits there
//       while the header cannot be read, and is written once it can

#include "cli/table_buffer.hpp"
#include "cli/table_state.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase_locks.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <ios>
#include <iostream>
#include <iterator>
#include <sstream>
#include <streambuf>
#include <memory>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace tbl = dottalk::table;
namespace locks = xbase::locks;

int failures = 0, checks = 0;
void check(bool ok, const std::string& what) {
    ++checks;
    if (!ok) { ++failures; std::cerr << "FAIL: " << what << "\n"; }
}

enum class Fault { None, Short, Error };
constexpr std::streamoff kRuleAt = 64;      // flags, the two reserved bytes' words, and the two permissions
constexpr std::streamsize kRuleSize = 32;

// Between a table and its file: passes everything on, except the read of the rule when told to.
class FaultBuf : public std::streambuf {
public:
    explicit FaultBuf(std::streambuf* file) : file_(file) {}
    Fault fault = Fault::None;
    int from = 1;       // the first read of the rule that fails
    int seen = 0;       // reads of the rule since it was armed
    int failed = 0;
    void arm(Fault f, int first = 1) { fault = f; from = first; seen = failed = 0; }

protected:
    pos_type seekoff(off_type o, std::ios_base::seekdir d, std::ios_base::openmode m) override { return file_->pubseekoff(o, d, m); }
    pos_type seekpos(pos_type p, std::ios_base::openmode m) override { return file_->pubseekpos(p, m); }
    int sync() override { return file_->pubsync(); }
    int_type underflow() override { return file_->sgetc(); }
    int_type uflow() override { return file_->sbumpc(); }
    int_type overflow(int_type c) override { return traits_type::eq_int_type(c, traits_type::eof()) ? traits_type::not_eof(c) : file_->sputc(traits_type::to_char_type(c)); }
    std::streamsize xsputn(const char* s, std::streamsize n) override { return file_->sputn(s, n); }
    std::streamsize xsgetn(char* s, std::streamsize n) override {
        if (n == kRuleSize && file_->pubseekoff(0, std::ios::cur, std::ios::in) == pos_type(kRuleAt) && ++seen >= from && fault != Fault::None) {
            ++failed;
            if (fault == Fault::Error) throw std::ios_base::failure("injected");
            return file_->sgetn(s, n / 3);
        }
        return file_->sgetn(s, n);
    }

private:
    std::streambuf* file_;
};

// An open table with the buffer in place.
struct Table {
    explicit Table(xbase::DbArea& area, const std::string& path) : a(area) {
        a.open(path);
        was = a.io().rdbuf();
        buf = std::make_unique<FaultBuf>(was);
        set(buf.get());
    }
    ~Table() { set(was); a.close(); }
    void set(std::streambuf* b) { static_cast<std::ios&>(a.io()).rdbuf(b); }
    xbase::DbArea& a;
    std::streambuf* was = nullptr;
    std::unique_ptr<FaultBuf> buf;
};

std::string slurp(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}

// The lock files beside the table. The log's own stays while the changes wait.
std::string beside(const fs::path& table) {
    std::string out;
    for (const auto& e : fs::directory_iterator(table.parent_path()))
        if (e.path().filename().string().find("lock") != std::string::npos && e.path().filename() != table.filename().string() + ".tbj.lock") out += e.path().filename().string() + " ";
    return out;
}

bool decided(const fs::path& table) {      // a C line in its log
    std::istringstream in(slurp(table.string() + ".tbj"));
    for (std::string line; std::getline(in, line);) if (line.rfind("C ", 0) == 0) return true;
    return false;
}

void make(const fs::path& path) {
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(path.parent_path())) fs::remove(e.path(), ec);
    xbase::dbf_create::FieldSpec f;
    f.name = "NAME"; f.type = 'C'; f.len = 10;
    std::string err;
    check(xbase::dbf_create::create_dbf(path.string(), {f}, xbase::dbf_create::Flavor::X64, err), "create: " + err);
    xbase::DbArea a;
    a.open(path.string());
    for (const char* v : {"one", "two", "three"}) check(a.appendBlank() && a.set(1, v) && a.writeCurrent(), "first rows");
    a.close();
}

std::string value(const fs::path& path, int row) {
    xbase::DbArea a;
    a.open(path.string());
    if (a.recCount64() < static_cast<std::uint64_t>(row) || !a.gotoRec(row) || !a.readCurrent()) return "<none>";
    std::string v = a.get(1);
    v.erase(v.find_last_not_of(' ') + 1);
    return v;
}

// The flag in the file, as another program sets it. Its two permissions are nobody's.
void protect_file(const fs::path& path) {
    std::fstream f(path, std::ios::in | std::ios::out | std::ios::binary);
    char flags = 0;
    f.seekg(kRuleAt); f.read(&flags, 1);
    flags = static_cast<char>(flags | 0x80);
    f.seekp(kRuleAt); f.write(&flags, 1);
    const char key[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    f.seekp(80); f.write(key, 8);
}

void direct(xbase::DbArea& a, const fs::path& path, Fault fault, const std::string& how) {
    const locks::Owner me = locks::current_owner();
    std::string why;
    const std::vector<std::pair<std::string, std::function<bool()>>> ways = {
        {"a row", [&] { return a.set(1, "changed") && a.writeCurrent(); }},
        {"a new row", [&] { return a.appendBlank(); }},
        {"many rows", [&] { return a.bulkAppendBegin(0); }},
        {"delete", [&] { return a.deleteCurrent(); }},
        {"recall", [&] { return a.recallCurrent(); }},
        {"a field", [&] { return a.replaceFieldStored(1, "changed", &why); }},
        {"the key", [&] { return a.setPrimaryKeyDurable({1}, &why); }},
        {"table lock", [&] { return locks::try_lock_table(a, me, &why); }},
        {"intent lock", [&] { return locks::try_lock_table_intent(a, me, &why); }},
        {"writer lock", [&] { return locks::try_lock_table_writer(a, me, &why); }},
        {"commit fence", [&] { return locks::try_lock_table_commit_fence(a, me, &why); }},
        {"row lock", [&] { return locks::try_lock_record(a, 1, me, &why); }},
        {"waiting row lock", [&] { return locks::try_lock_record_staged(a, 1, me, &why) == locks::StageLockResult::Locked; }},
        {"row write lock", [&] { locks::RecordWriteLock l; return l.acquire(a, 1, &why); }},
    };
    for (const auto& [name, go] : ways) {
        make(path);
        Table t(a, path.string());
        const std::string was = slurp(path);
        // Each read of the rule on the way by itself: the one before a lock, and the one after it.
        int refused = 0;
        for (int n = 1; n <= 5; ++n) {
            const std::string what = how + name + ", read " + std::to_string(n) + ": ";
            check(a.gotoRec(1) && a.readCurrent(), what + "reading goes on");
            why.clear();
            t.buf->arm(fault, n);
            const bool done = go();
            const int failed = t.buf->failed;
            t.buf->arm(Fault::None);
            if (!failed) break;             // it asks fewer times than that
            ++refused;
            check(!done, what + "allowed");
            check(why.find("permission") == std::string::npos, what + "blames a permission: " + why);
            check(beside(path).empty(), what + "left a lock: " + beside(path));
            check(slurp(path) == was, what + "changed the file");
        }
        check(refused > 0, how + name + " does not ask the file");
        locks::unlock_record(a, 1);
        locks::unlock_table(a);
    }
}

void commits(xbase::DbArea& a, const fs::path& path, Fault fault, const std::string& how) {
    const cli::commit::CommitOptions quiet = [] { static std::ostringstream sink; cli::commit::CommitOptions o; o.out = &sink; return o; }();
    for (int kind = 0; kind < 3; ++kind) for (bool logged : {false, true}) {
        bool ran_clean = false;
        int stopped = 0;
        for (int n = 1; n <= 40 && !ran_clean; ++n) {
            const std::string what = how + (kind == 0 ? "one change" : kind == 1 ? "two changes" : "a new row") + (logged ? ", logged" : "") + ", read " + std::to_string(n) + ": ";
            make(path);
            tbl::reset_all();
            Table t(a, path.string());
            tbl::set_enabled(0, true);
            tbl::set_persistence_mode(0, logged ? tbl::BufferPersistenceMode::RamJournal : tbl::BufferPersistenceMode::RamOnly);
            if (logged) check(tbl::journal_note_buffer_on(0, path.string()), what + "log");
            const auto stage = [&](std::uint64_t row, std::uint64_t flag, const std::string& v) {
                const auto p = tbl::get_tb(0).add_change(row, flag, nullptr, 1, v);
                tbl::ChangeEntry e;
                e.recno = row; e.dirty_flags = flag; e.priority = p; e.new_values[1] = v;
                check(p != 0 && tbl::journal_note_change(0, e), what + "stage");
            };
            if (kind == 2) stage(tbl::next_insert_key(0, a.recCount64()), tbl::CHANGE_INSERT, "new");
            else stage(1, tbl::CHANGE_UPDATE, "first");
            if (kind == 1) stage(2, tbl::CHANGE_UPDATE, "second");
            const std::string was = slurp(path);
            const std::size_t waiting = tbl::get_tb(0).changes.size();

            t.buf->arm(fault, n);
            const auto r = cli::commit::commit_one(a, 0, quiet);
            const int failed = t.buf->failed;
            t.buf->arm(Fault::None);
            if (!failed) { ran_clean = true; check(r.complete(), what + "a commit without a fault"); }
            else if (!r.complete()) {
                ++stopped;
                const bool late = decided(path);
                if (n == 1) check(!late && slurp(path) == was, what + "went past the decision");
                if (!late && r.applied_ok > 0) check(!logged && tbl::get_tb(0).changes.size() + static_cast<std::size_t>(r.applied_ok) == waiting, what + "a row that is neither written nor waiting");
                else if (!late) {
                    check(slurp(path) == was, what + "changed the file without a decision (" + std::to_string(r.applied_ok) + " written)");
                    check(tbl::get_tb(0).changes.size() == waiting, what + "lost the waiting changes");
                }
                check(beside(path).empty(), what + "left a lock: " + beside(path));
                const auto again = cli::commit::commit_one(a, 0, quiet);
                check(again.complete(), what + "the next commit does not finish it");
            }
            check(value(path, kind == 2 ? 4 : 1) == (kind == 2 ? "new" : "first") && (kind != 1 || value(path, 2) == "second"), what + "the rows afterwards");
            check(value(path, kind == 2 ? 5 : 4) == "<none>", what + "a row twice");
            check(beside(path).empty(), what + "a lock afterwards: " + beside(path));
        }
        check(ran_clean && stopped > 0, how + "never ran to its end, or never stopped");
    }
}

void recovery(xbase::DbArea& a, const fs::path& path, Fault fault, const std::string& how) {
    make(path);
    tbl::reset_all();
    const std::string log = path.string() + ".tbj";
    tbl::set_enabled(0, true);
    tbl::set_persistence_mode(0, tbl::BufferPersistenceMode::RamJournal);
    check(tbl::journal_note_buffer_on(0, path.string()), how + "log");
    tbl::ChangeEntry e;
    e.recno = 1; e.dirty_flags = tbl::CHANGE_UPDATE; e.priority = 1; e.new_values[1] = "logged";
    check(tbl::journal_note_change(0, e) && tbl::journal_begin_commit(0), how + "decided");
    tbl::clear_journal_state(0);            // as a program that ended there
    tbl::reset_all();
    const std::string was = slurp(path), waits = slurp(log);
    Table t(a, path.string());
    tbl::RecoverStats stats;
    t.buf->arm(fault);
    tbl::recover_table_buffer_journal(a, &stats);
    check(t.buf->failed > 0 && stats.log_kept && slurp(log) == waits && slurp(path) == was, how + "the log did not wait");
    t.buf->arm(Fault::None);
    tbl::recover_table_buffer_journal(a, &stats);
    check(value(path, 1) == "logged" && !fs::exists(log), how + "the log was not written afterwards: " + value(path, 1));
}

} // namespace

int main() {
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / ("dottalkpp_read_fault_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root, ec);
    const fs::path path = root / "T.dbf";
    {
        xbase::DbArea a;
        for (const Fault fault : {Fault::Short, Fault::Error}) {
            const std::string how = fault == Fault::Short ? "short read, " : "I/O error, ";
            direct(a, path, fault, how);
            for (const bool guarded : {false, true}) {      // F2
                make(path);
                Table t(a, path.string());
                a.gotoRec(1); a.readCurrent();
                t.buf->arm(fault);
                check(a.set(1, "x") && !a.writeCurrent(), how + "refused first");
                t.buf->arm(Fault::None);
                if (guarded) protect_file(path);
                a.gotoRec(1); a.readCurrent();
                check((a.set(1, "later") && a.writeCurrent()) == !guarded && a.protectRule().on == guarded, how + "the rule in the file, afterwards");
                check(value(path, 1) == (guarded ? "one" : "later"), how + "the row, afterwards");
            }
            commits(a, path, fault, how + "commit, ");
            recovery(a, path, fault, how + "recovery, ");
        }
        tbl::reset_all();
    }
    fs::remove_all(root, ec);
    std::cout << (failures ? "FAILED " : "ALL PASS ") << checks << " checks, " << failures << " failures\n";
    return failures ? 1 : 0;
}
