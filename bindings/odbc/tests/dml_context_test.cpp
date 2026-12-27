// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: SQL DML in caller-created contexts, with no shell
// project: project.x64base.odbc
// lane: AIF-177
// owner: member.derald
// status: experimental
//
// WM-3e-3 (AIF-177). The SQL DML and transaction path used to compile only into
// the CLI. Now it is shared, and a caller that is not the CLI runs it through
// sqlsel::create_dml_context(resolver, out) and execute_dml_statement. Two
// contexts here stand for two ODBC connections, each with its own tables:
//
//   D1  autocommit INSERT in A lands in A's table, not B's; lines to A's sink
//   D2  BEGIN + INSERT in B stages: B's table unchanged on disk, B active, A not
//   D3  COMMIT in B lands the row
//   D4  BEGIN + UPDATE + ROLLBACK in B leaves the row as it was
//   D5  a table the resolver does not know is refused, not looked up elsewhere
//   D6  two contexts on ONE table: while A holds it in a transaction, B's write
//       is refused, and A's COMMIT then lands
//   D7  nothing reached stdout; every line went to a context's sink
//
// WM-4b (AIF-177, OW6 statement savepoints; SQL transactions run history ON):
//
//   D8  a statement that fails to stage inside a transaction has no effect and
//       the transaction goes on: the earlier INSERT stays staged and COMMIT
//       lands it (the failure is the buffer's capacity, 10001 rows at once)
//   D9  two UPDATEs of one row in a transaction: the second reads the first's
//       value (read-your-own-writes folds the history entries), COMMIT lands it
//
// WM-4c (AIF-177, OW5): a created context's commit-failure policy is RollBack.
//
//   D10 in a manual transaction, a refused enlistment lock (another context
//       holds the table) is 40001 AND rolls the whole transaction back: the
//       earlier INSERT into the connection's own table is gone, nothing active
//   D11 a COMMIT whose table fence is refused (another owner took the table)
//       reports 40001, the transaction is over, and nothing reached disk
//
// WM-6 (AIF-177, OW4 option A): the write-intent ladder.
//
//   D12 while A's transaction stages rows in S, a SELECT on S under another
//       owner is admitted (an intent lock admits readers), and the statement's
//       reader lease is gone when it returns
//   D13 a reader lease held on S when A commits: COMMIT is refused 40001 and
//       rolled back, nothing reached disk, no pending sidecar is left
//   D14 with no reader, COMMIT lands; neither the table lock nor the pending
//       sidecar is left behind
//   D15 a SELECT on a table another owner holds with a plain table lock is
//       refused 40001 (single-table SELECT now takes a reader lease, F6)
// D1-D15 run with DOTTALK_ROW_WRITE_LOCKS=0 (the table-level rule). RL1-RL3:
// record-level writers, the default since R4 (DQ-0194). RL4-RL6 (OI-101): a row
// another writer commits after this statement read it, and before it locks it,
// is read again: the values and the WHERE are worked out from what stands now.
//
// AIF-184 RD1: REQUIRED and DEFAULT on a new row (rules read from the table's
// own SCHEMAS folder).
//
//   RD_S1  a column the INSERT does not name gets its DEFAULT
//   RD_S2  a missing REQUIRED column is 23000 and refuses that statement only
//   RD_S3  a rule declared after the row was staged is asked at COMMIT: 23000,
//          rolled back, nothing on disk
//   RD_S4  a default filled at COMMIT is in the journal: a second process dies
//          right after the C marker, and recovery writes the row with it
//          (only in a build with X64BASE_ODBC_TEST_HOOKS, as the crash needs it)
//
// OI-101: a change another writer commits while a statement runs is kept. The
// other writer commits at the one point between the statement's read of its
// rows and its row locks (the stop check of DQ-0051, driven by its poll).
//
//   LU1  UPDATE ID = ID + 1 beside another: both count, or one is refused
//   LU2  UPDATE whose WHERE no longer matches the row changes nothing
//   LU3  DELETE whose WHERE no longer matches the row deletes nothing
//   LU4  UPDATE of a row the other writer deleted changes nothing
//   LU5  LU1 inside a transaction that already has a staged row
//   LU6  LU1 when the statement escalates to the table (SET LOCKESCALATE)
//   LU7  LU1 with DOTTALK_ROW_WRITE_LOCKS=0: the table lock, taken first
//   LU8  a two-row UPDATE where the other writer changed one of the rows

#include "sqlsel/dml_context.hpp"
#include "sqlsel/interrupt.hpp"
#include "sqlsel/select_context.hpp"
#include "sqlsel/statement_result.hpp"
#include "common/path_state.hpp"
#include "cli/table_state.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase_locks.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

int g_failed = 0;

void check(bool ok, const std::string& marker, const std::string& detail) {
    std::cout << marker << ":" << (ok ? ".T." : ".F.") << "\n";
    if (!ok) {
        ++g_failed;
        std::cerr << "FAIL: " << marker << " -- " << detail << "\n";
    }
}

void set_row_locks(bool on) {
#ifdef _WIN32
    _putenv_s("DOTTALK_ROW_WRITE_LOCKS", on ? "1" : "0");
#else
    setenv("DOTTALK_ROW_WRITE_LOCKS", on ? "1" : "0", 1);
#endif
}

bool make_table(const fs::path& path) {
    std::string err;
    xbase::dbf_create::FieldSpec id;
    id.name = "ID"; id.type = 'N'; id.len = 6; id.dec = 0;
    return xbase::dbf_create::create_dbf(path.string(),
                                         std::vector<xbase::dbf_create::FieldSpec>{id},
                                         xbase::dbf_create::Flavor::X64, err);
}

// The rows on disk, read through a fresh handle: "1,2".
std::string rows_on_disk(const fs::path& path) {
    xbase::DbArea a;
    a.open(path.string());
    std::string out;
    for (std::int64_t r = 1; r <= static_cast<std::int64_t>(a.recCount64()); ++r) {
        if (!a.gotoRec(static_cast<int>(r)) || !a.readCurrent()) return "<unreadable>";
        std::string v = a.get(1);
        while (!v.empty() && v.front() == ' ') v.erase(v.begin());
        while (!v.empty() && v.back() == ' ') v.pop_back();
        if (!out.empty()) out += ",";
        out += v;
    }
    return out;
}

// As rows_on_disk, without the deleted rows.
std::string live_rows(const fs::path& path) {
    xbase::DbArea a;
    a.open(path.string());
    std::string out;
    for (std::uint64_t r = 1; r <= a.recCount64(); ++r) {
        if (!a.gotoRec64(r) || !a.readCurrent()) return "<unreadable>";
        if (a.isDeleted()) continue;
        std::string v = a.get(1);
        v.erase(std::remove(v.begin(), v.end(), ' '), v.end());
        out += (out.empty() ? "" : ",") + v;
    }
    return out;
}

std::string text_of(const sqlsel::StatementResult& r) {
    std::string out;
    for (const auto& d : r.diagnostics) out += std::string(d.sqlstate()) + " " + d.text + " | ";
    return out;
}

struct Connection {
    std::map<std::string, std::unique_ptr<xbase::DbArea>> tables;
    std::ostringstream sink;
    sqlsel::DmlContextPtr context;

    void open(const std::string& name, const fs::path& path) {
        auto area = std::make_unique<xbase::DbArea>();
        area->open(path.string());
        tables[name] = std::move(area);
    }
    void start() {
        context = sqlsel::create_dml_context(
            [this](const std::string& name) -> xbase::DbArea* {
                std::string up;
                for (char c : name) up.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
                auto it = tables.find(up);
                return it == tables.end() ? nullptr : it->second.get();
            },
            &sink);
    }
    sqlsel::StatementResult run(const std::string& sql) {
        return sqlsel::execute_dml_statement(*context, sql);
    }
};

// ---- OI-101: another writer commits while a statement runs ------------------
// Runs `sql` on `c`; between its read of the rows and its row locks, `other`
// runs once, on a thread of its own (a second connection). The stop check polls
// every 64th call per thread, so the count is first brought to a multiple of 64:
// a small table's rows are then read before the poll comes.
sqlsel::StatementResult run_with_intruder(Connection& c, const std::string& sql,
                                          const std::function<void()>& other, bool& ran) {
    namespace stop = sqlsel::interrupt;
    ran = false;
    bool aligned = false;
    stop::set_poll([&] { aligned = true; return false; });
    stop::arm(0);
    while (!aligned) (void)stop::should_stop();
    stop::set_poll([&] {
        stop::disarm();
        ran = true;
        std::thread(other).join();
        return false;
    });
    stop::arm(0);
    auto result = c.run(sql);
    stop::disarm();
    stop::set_poll({});
    return result;
}

// ---- AIF-184 RD1: REQUIRED and DEFAULT on a new row ------------------------
fs::path rd_make(const fs::path& dir) {
    std::error_code ec;
    fs::create_directories(dir / "SCHEMAS" / "tables", ec);
    std::string err;
    std::vector<xbase::dbf_create::FieldSpec> specs(2);
    specs[0].name = "ID";  specs[0].type = 'N'; specs[0].len = 6;
    specs[1].name = "QTY"; specs[1].type = 'N'; specs[1].len = 4;
    const fs::path table = dir / "n.dbf";
    return xbase::dbf_create::create_dbf(table.string(), specs,
                                         xbase::dbf_create::Flavor::X64, err) ? table : fs::path{};
}
void rd_rules(const fs::path& dir, const std::string& bindings) {
    std::ofstream(dir / "SCHEMAS" / "rules.meta")
        << "[RULE NEEDED]\nREQUIRED=ON\n\n[RULE FIVE]\nDEFAULT=5\n";
    std::ofstream(dir / "SCHEMAS" / "tables" / "N.rules") << "[TABLE N]\n" << bindings;
}
// "ID/QTY" per row.
std::string rd_rows(const fs::path& path) {
    xbase::DbArea a;
    a.open(path.string());
    std::string out;
    for (std::uint64_t r = 1; r <= a.recCount64(); ++r) {
        if (!a.gotoRec64(r) || !a.readCurrent()) return "<unreadable>";
        std::string row = a.get(1) + "/" + a.get(2);
        row.erase(std::remove(row.begin(), row.end(), ' '), row.end());
        out += (out.empty() ? "" : ",") + row;
    }
    return out;
}
#if defined(X64BASE_TEST_CRASH_HOOKS)
// RD_S4's other process. The row is staged before the DEFAULT exists, so only
// COMMIT can fill it; the process then dies after the C marker, before the row
// is in the table. X64BASE_ODBC_TEST_CRASH_AT=decision comes from the parent.
int rd_crash_child(const fs::path& dir) {
    dottalk::paths::set_slot(dottalk::paths::Slot::SYS, dir / "sys");
    Connection e;
    e.open("N", dir / "n.dbf");
    e.start();
    e.run("BEGIN");
    e.run("INSERT INTO N (ID) VALUES (7)");
    rd_rules(dir, "QTY=FIVE\n");
    e.run("COMMIT");
    return 3;   // the crash point did not fire
}
#endif

} // namespace

int main([[maybe_unused]] int argc, [[maybe_unused]] char** argv) {
#if defined(X64BASE_TEST_CRASH_HOOKS)
    if (argc == 3 && std::string(argv[1]) == "--rd-crash-child") return rd_crash_child(argv[2]);
#endif
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) /
        ("odbc_dml_context_" +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root / "a", ec);
    fs::create_directories(root / "b", ec);
    fs::create_directories(root / "sys", ec);
    dottalk::paths::set_slot(dottalk::paths::Slot::SYS, root / "sys");
    // D1-D15 measure the TABLE-LEVEL write rule (WM-3e/WM-4c/WM-6). Record-level
    // writers are the default since R4 (DQ-0194), so these ask for the table-level
    // rule; the RL markers at the end switch it back on.
    set_row_locks(false);

    const fs::path ta = root / "a" / "t.dbf";
    const fs::path tb = root / "b" / "t.dbf";
    const fs::path shared = root / "a" / "s.dbf";
    if (!make_table(ta) || !make_table(tb) || !make_table(shared)) {
        std::cerr << "create failed\n";
        return 2;
    }

    std::string dump;
    std::ostringstream captured;
    auto* prior = std::cout.rdbuf(captured.rdbuf());
    std::vector<std::pair<bool, std::pair<std::string, std::string>>> marks;
    auto mark = [&](bool ok, const std::string& m, const std::string& d) {
        marks.push_back({ok, {m, d}});
    };

    {
        Connection a, b;
        a.open("T", ta);
        a.open("S", shared);
        b.open("T", tb);
        b.open("S", shared);
        a.start();
        b.start();

        // ---- D1 ---------------------------------------------------------------
        auto r = a.run("INSERT INTO T (ID) VALUES (1)");
        mark(r.kind == sqlsel::StatementKind::RowCount && r.affected == 1 &&
                 rows_on_disk(ta) == "1" && rows_on_disk(tb).empty() &&
                 a.sink.str().find("INSERT affected 1 row(s)") != std::string::npos,
             "WM3E3_D1_autocommit_in_own_table",
             text_of(r) + " A='" + rows_on_disk(ta) + "' B='" + rows_on_disk(tb) + "'");

        // ---- D2 ---------------------------------------------------------------
        r = b.run("BEGIN");
        const bool begun = r.kind == sqlsel::StatementKind::TransactionControl;
        r = b.run("INSERT INTO T (ID) VALUES (2)");
        mark(begun && r.kind == sqlsel::StatementKind::RowCount && rows_on_disk(tb).empty() &&
                 sqlsel::dml_context_transaction_active(*b.context) &&
                 !sqlsel::dml_context_transaction_active(*a.context),
             "WM3E3_D2_begin_stages_in_own_context",
             text_of(r) + " B='" + rows_on_disk(tb) + "'");

        // ---- D3 ---------------------------------------------------------------
        r = b.run("COMMIT");
        mark(r.kind == sqlsel::StatementKind::TransactionControl && rows_on_disk(tb) == "2" &&
                 rows_on_disk(ta) == "1",
             "WM3E3_D3_commit_lands", text_of(r) + " B='" + rows_on_disk(tb) + "'");

        // ---- D4 ---------------------------------------------------------------
        b.run("BEGIN");
        r = b.run("UPDATE T SET ID = 9 WHERE ID = 2");
        const bool staged = r.kind == sqlsel::StatementKind::RowCount && r.affected == 1;
        r = b.run("ROLLBACK");
        mark(staged && r.kind == sqlsel::StatementKind::TransactionControl &&
                 rows_on_disk(tb) == "2" && !sqlsel::dml_context_transaction_active(*b.context),
             "WM3E3_D4_rollback_discards", text_of(r) + " B='" + rows_on_disk(tb) + "'");

        // ---- D5 ---------------------------------------------------------------
        r = a.run("INSERT INTO NOSUCH (ID) VALUES (5)");
        mark(r.kind == sqlsel::StatementKind::Refused && rows_on_disk(ta) == "1",
             "WM3E3_D5_unknown_table_refused", text_of(r));

        // ---- D6 ---------------------------------------------------------------
        a.run("BEGIN");
        r = a.run("INSERT INTO S (ID) VALUES (10)");
        const bool a_holds = r.kind == sqlsel::StatementKind::RowCount;
        r = b.run("INSERT INTO S (ID) VALUES (20)");
        const bool b_refused = r.kind == sqlsel::StatementKind::Refused;
        const std::string b_text = text_of(r);
        r = a.run("COMMIT");
        mark(a_holds && b_refused && r.kind == sqlsel::StatementKind::TransactionControl &&
                 rows_on_disk(shared) == "10",
             "WM3E3_D6_one_table_two_contexts",
             "B: " + b_text + " A commit: " + text_of(r) + " S='" + rows_on_disk(shared) + "'");
        // ---- D8 ---------------------------------------------------------------
        a.run("BEGIN");
        r = a.run("INSERT INTO T (ID) VALUES (3)");
        const bool first_staged = r.kind == sqlsel::StatementKind::RowCount;
        std::string big = "INSERT INTO T (ID) VALUES ";
        for (int i = 0; i < 10001; ++i) big += (i ? ",(" : "(") + std::to_string(100000 + i) + ")";
        r = a.run(big);
        const bool big_refused = r.kind == sqlsel::StatementKind::Refused;
        const std::string big_text = text_of(r);
        const bool still_open = sqlsel::dml_context_transaction_active(*a.context);
        r = a.run("COMMIT");
        mark(first_staged && big_refused && still_open &&
                 r.kind == sqlsel::StatementKind::TransactionControl && rows_on_disk(ta) == "1,3",
             "WM4B_D8_failed_statement_keeps_transaction",
             "big: " + big_text + " open " + (still_open ? "yes" : "no") + " commit: " +
                 text_of(r) + " A='" + rows_on_disk(ta) + "'");

        // ---- D9 ---------------------------------------------------------------
        b.run("BEGIN");
        b.run("INSERT INTO T (ID) VALUES (5)");
        const auto u1 = b.run("UPDATE T SET ID = 6 WHERE ID = 5");
        const auto u2 = b.run("UPDATE T SET ID = 7 WHERE ID = 6");
        r = b.run("COMMIT");
        mark(u1.affected == 1 && u2.affected == 1 && rows_on_disk(tb) == "2,7",
             "WM4B_D9_history_read_your_own_writes",
             "u1 " + std::to_string(u1.affected) + " u2 " + std::to_string(u2.affected) +
                 " B='" + rows_on_disk(tb) + "' " + text_of(r));

        // ---- D10 --------------------------------------------------------------
        a.run("BEGIN");
        a.run("INSERT INTO S (ID) VALUES (11)");          // A holds S
        b.run("BEGIN");
        r = b.run("INSERT INTO T (ID) VALUES (8)");
        const bool b_staged = r.kind == sqlsel::StatementKind::RowCount;
        r = b.run("INSERT INTO S (ID) VALUES (21)");      // refused: A holds S
        const std::string d10_text = text_of(r);
        const bool d10_40001 = !r.diagnostics.empty() &&
                               std::string(r.diagnostics.front().sqlstate()) == "40001";
        const bool b_over = !sqlsel::dml_context_transaction_active(*b.context);
        r = b.run("COMMIT");                               // nothing to commit now
        const bool b_nothing = r.kind == sqlsel::StatementKind::Refused;
        mark(b_staged && d10_40001 && b_over && b_nothing && rows_on_disk(tb) == "2,7" &&
                 d10_text.find("rolled back") != std::string::npos,
             "WM4C_D10_refused_enlistment_rolls_back",
             d10_text + " over " + (b_over ? "yes" : "no") + " B='" + rows_on_disk(tb) + "'");
        a.run("ROLLBACK");

        // ---- D11 --------------------------------------------------------------
        a.run("BEGIN");
        r = a.run("INSERT INTO T (ID) VALUES (12)");
        const bool a_staged = r.kind == sqlsel::StatementKind::RowCount;
        xbase::DbArea& at = *a.tables["T"];
        std::string lock_err;
        const bool released = xbase::locks::unlock_table(
            at, sqlsel::dml_context_owner(*a.context), &lock_err);
        const xbase::locks::Owner foreign = xbase::locks::new_owner();
        const bool taken = xbase::locks::try_lock_table(at, foreign, &lock_err);
        r = a.run("COMMIT");
        const std::string d11_text = text_of(r);
        const bool d11_40001 = !r.diagnostics.empty() &&
                               std::string(r.diagnostics.front().sqlstate()) == "40001";
        const bool a_over = !sqlsel::dml_context_transaction_active(*a.context);
        (void)xbase::locks::unlock_table(at, foreign, &lock_err);
        mark(a_staged && released && taken && d11_40001 && a_over && rows_on_disk(ta) == "1,3" &&
                 d11_text.find("rolled back") != std::string::npos,
             "WM4C_D11_refused_commit_rolls_back",
             d11_text + " released " + (released ? "yes" : "no") + " taken " +
                 (taken ? "yes" : "no") + " over " + (a_over ? "yes" : "no") + " A='" +
                 rows_on_disk(ta) + "'");

        // ---- D12 --------------------------------------------------------------
        sqlsel::SelectContext reader_ctx;
        reader_ctx.resolve_table = [&b](const std::string& name) -> xbase::DbArea* {
            auto it = b.tables.find(name == "s" ? std::string("S") : name);
            return it == b.tables.end() ? nullptr : it->second.get();
        };
        xbase::DbArea& bs = *b.tables["S"];
        const std::string s_before = rows_on_disk(shared);
        const fs::path s_lock(shared.string() + ".lock");
        const fs::path s_pending(shared.string() + ".lock.pending");
        a.run("BEGIN");
        r = a.run("INSERT INTO S (ID) VALUES (12)");
        const bool d12_staged = r.kind == sqlsel::StatementKind::RowCount;
        xbase::locks::LockHolder d12_holder;
        const bool d12_intent = xbase::locks::table_lock_holder(bs, &d12_holder) &&
                                d12_holder.intent && !d12_holder.pending;
        auto sel = sqlsel::execute_select(reader_ctx, "SELECT ID FROM S");
        std::string d12_text;
        bool d12_clean = sel.rows.ok;
        for (const auto& d : sel.diagnostics) {
            if (d.is_error()) d12_clean = false;
            d12_text += std::string(d.sqlstate()) + " " + d.text + " | ";
        }
        mark(d12_staged && d12_intent && d12_clean &&
                 xbase::locks::reader_lock_holders(bs).empty(),
             "WM6_D12_reader_admitted_while_staging",
             d12_text + " intent " + (d12_intent ? "yes" : "no"));

        // ---- D13 --------------------------------------------------------------
        const xbase::locks::Owner reader = xbase::locks::new_owner("reader.d13");
        const bool leased = xbase::locks::try_lock_read(bs, reader, &lock_err);
        r = a.run("COMMIT");
        const std::string d13_text = text_of(r);
        const bool d13_40001 = !r.diagnostics.empty() &&
                               std::string(r.diagnostics.front().sqlstate()) == "40001";
        const bool d13_over = !sqlsel::dml_context_transaction_active(*a.context);
        (void)xbase::locks::unlock_read(bs, reader, &lock_err);
        mark(leased && d13_40001 && d13_over && rows_on_disk(shared) == s_before &&
                 !fs::exists(s_pending) && !fs::exists(s_lock) &&
                 d13_text.find("rolled back") != std::string::npos,
             "WM6_D13_reader_refuses_commit",
             d13_text + " leased " + (leased ? "yes" : "no") + " over " +
                 (d13_over ? "yes" : "no") + " S='" + rows_on_disk(shared) + "'");

        // ---- D14 --------------------------------------------------------------
        a.run("BEGIN");
        a.run("INSERT INTO S (ID) VALUES (13)");
        r = a.run("COMMIT");
        const std::string d14_rows = rows_on_disk(shared);
        mark(r.kind == sqlsel::StatementKind::TransactionControl &&
                 d14_rows == (s_before.empty() ? std::string("13") : s_before + ",13") &&
                 !fs::exists(s_pending) && !fs::exists(s_lock),
             "WM6_D14_commit_without_readers",
             text_of(r) + " S='" + d14_rows + "'");

        // ---- D15 --------------------------------------------------------------
        const xbase::locks::Owner fencer = xbase::locks::new_owner("fencer.d15");
        const bool fenced = xbase::locks::try_lock_table(bs, fencer, &lock_err);
        sel = sqlsel::execute_select(reader_ctx, "SELECT ID FROM S");
        std::string d15_text;
        for (const auto& d : sel.diagnostics) d15_text += std::string(d.sqlstate()) + " " + d.text + " | ";
        (void)xbase::locks::unlock_table(bs, fencer, &lock_err);
        mark(fenced && d15_text.find("40001") != std::string::npos &&
                 xbase::locks::reader_lock_holders(bs).empty(),
             "WM6_D15_plain_table_lock_refuses_select", d15_text);

        dump = "A:\n" + a.sink.str() + "\nB:\n" + b.sink.str();
    }

    // ---- RL1-RL3: record-level writers (the default since R4) ----------------
    // Two contexts on one table: both write; a same-row clash refuses only that
    // statement (HYT00) and the other transaction keeps its staged edit (RL-1).
    set_row_locks(true);
    {
        const fs::path rl = root / "a" / "r.dbf";
        if (!make_table(rl)) mark(false, "RL_setup", "create r.dbf failed");
        Connection c, d;
        c.open("R", rl);
        d.open("R", rl);
        c.start();
        d.start();

        c.run("BEGIN");
        auto r = c.run("INSERT INTO R (ID) VALUES (30)");
        const bool c_staged = r.kind == sqlsel::StatementKind::RowCount;
        r = d.run("INSERT INTO R (ID) VALUES (40)");   // autocommit beside c's open transaction
        const bool d_landed = r.kind == sqlsel::StatementKind::RowCount && rows_on_disk(rl) == "40";
        const std::string d_text = text_of(r);
        r = c.run("COMMIT");
        mark(c_staged && d_landed && r.kind == sqlsel::StatementKind::TransactionControl &&
                 rows_on_disk(rl) == "40,30",
             "RL1_second_writer_beside_open_transaction",
             d_text + text_of(r) + " R='" + rows_on_disk(rl) + "'");

        // The session reopens a write table at each new transaction (session.cpp),
        // so a connection sees rows other writers committed; do the same here.
        c.open("R", rl);
        d.open("R", rl);
        c.run("BEGIN");
        r = c.run("UPDATE R SET ID = 31 WHERE ID = 30");
        const bool held = r.kind == sqlsel::StatementKind::RowCount && r.affected == 1;
        d.run("BEGIN");
        const auto other = d.run("UPDATE R SET ID = 41 WHERE ID = 40");
        r = d.run("UPDATE R SET ID = 39 WHERE ID = 30");   // c holds this row
        const bool hyt00 = !r.diagnostics.empty() && std::string(r.diagnostics.front().sqlstate()) == "HYT00";
        const bool d_open = sqlsel::dml_context_transaction_active(*d.context);
        const std::string clash = text_of(r);
        r = d.run("COMMIT");
        const auto cr = c.run("COMMIT");
        mark(held && other.kind == sqlsel::StatementKind::RowCount && hyt00 && d_open &&
                 r.kind == sqlsel::StatementKind::TransactionControl &&
                 cr.kind == sqlsel::StatementKind::TransactionControl && rows_on_disk(rl) == "41,31",
             "RL2_same_row_refuses_statement_only",
             clash + " d open " + (d_open ? "yes" : "no") + " R='" + rows_on_disk(rl) + "'");

        // RL3: while c has a staged row, a plain table lock (FLOCK) is refused.
        c.open("R", rl);
        c.run("BEGIN");
        c.run("UPDATE R SET ID = 32 WHERE ID = 31");
        xbase::DbArea probe;
        probe.open(rl.string());
        std::string lock_err;
        const xbase::locks::Owner flocker = xbase::locks::new_owner("flocker.rl3");
        const bool took = xbase::locks::try_lock_table(probe, flocker, &lock_err);
        if (took) (void)xbase::locks::unlock_table(probe, flocker, &lock_err);
        c.run("ROLLBACK");
        mark(!took && rows_on_disk(rl) == "41,31", "RL3_flock_refused_while_writer_open",
             "took " + std::string(took ? "yes" : "no") + " " + lock_err);

        // RL4-RL6 (OI-101). d has read the row and waits for its lock, because
        // another writer's commit fence is up; that writer then changes the row
        // and lets the fence go. d's own transaction is enlisted beforehand, so
        // the only wait is the one between its read and its lock.
        const auto while_waiting = [&](const std::string& sql, const char* was_id, const char* now_id,
                                       std::string& text) {
            xbase::DbArea other_writer;
            other_writer.open(rl.string());
            const auto put = [&](const char* id) {
                return other_writer.gotoRec(2) && other_writer.readCurrent() &&
                       other_writer.set(1, id) && other_writer.writeCurrent();
            };
            const bool ready = put(was_id);
            other_writer.close();
            other_writer.open(rl.string());
            const xbase::locks::Owner committer = xbase::locks::new_owner("committer.rl4");
            d.open("R", rl);
            d.run("BEGIN");
            const auto enlist = d.run("UPDATE R SET ID = 41 WHERE ID = 41");
            std::string err;
            const bool fenced = xbase::locks::try_lock_table_commit_fence(other_writer, committer, &err);
            sqlsel::StatementResult answer;
            std::thread statement([&] { answer = d.run(sql); });
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            const bool wrote = ready && put(now_id);
            other_writer.close();
            other_writer.open(rl.string());
            const bool let_go = xbase::locks::unlock_table(other_writer, committer, &err);
            statement.join();
            const auto commit = d.run("COMMIT");
            text = text_of(enlist) + text_of(answer) + text_of(commit) + err + " fenced " + (fenced ? "yes" : "no") +
                   " wrote " + (wrote ? "yes" : "no") + " affected " + std::to_string(answer.affected) +
                   " R='" + rows_on_disk(rl) + "'";
            return fenced && wrote && let_go && commit.kind == sqlsel::StatementKind::TransactionControl
                       ? static_cast<long long>(answer.affected) : -1LL;
        };
        std::string text;
        long long affected = while_waiting("UPDATE R SET ID = ID + 1 WHERE ID > 20 AND ID < 40", "31", "35", text);
        mark(affected == 1 && rows_on_disk(rl) == "41,36", "RL4_update_uses_the_value_that_stands_now", text);
        affected = while_waiting("UPDATE R SET ID = 99 WHERE ID = 36", "36", "50", text);
        mark(affected == 0 && rows_on_disk(rl) == "41,50", "RL5_update_asks_where_again", text);
        affected = while_waiting("DELETE FROM R WHERE ID = 50", "50", "60", text);
        xbase::DbArea after;
        after.open(rl.string());
        const bool kept = after.gotoRec(2) && after.readCurrent() && !after.isDeleted();
        mark(affected == 0 && kept && rows_on_disk(rl) == "41,60", "RL6_delete_asks_where_again", text);
    }

    // ---- LU1-LU8 (OI-101): no accepted change is lost ------------------------
    {
        const fs::path dir = root / "lost";
        std::error_code ignored;
        fs::create_directories(dir, ignored);
        struct Case {
            const char* marker;
            const char* sql;        // the statement under test, on connection c
            const char* other;      // what connection d commits meanwhile
            const char* accepted;   // rows on disk when both were accepted
            const char* refused;    // rows on disk when c was refused
            std::int64_t affected;  // c's count when accepted
            bool transaction = false, escalate = false, table_locks = false;
        };
        const Case cases[] = {
            {"LU1_update_keeps_the_other_change", "UPDATE L SET ID = ID + 1 WHERE ID < 50",
             "UPDATE L SET ID = ID + 10 WHERE ID < 50", "21,60,70", "20,60,70", 1},
            {"LU2_update_where_no_longer_matches", "UPDATE L SET ID = 11 WHERE ID = 10",
             "UPDATE L SET ID = 20 WHERE ID = 10", "20,60,70", "20,60,70", 0},
            {"LU3_delete_where_no_longer_matches", "DELETE FROM L WHERE ID = 10",
             "UPDATE L SET ID = 20 WHERE ID = 10", "20,60,70", "20,60,70", 0},
            {"LU4_update_of_a_deleted_row", "UPDATE L SET ID = 11 WHERE ID = 10",
             "DELETE FROM L WHERE ID = 10", "60,70", "60,70", 0},
            {"LU5_update_inside_a_transaction", "UPDATE L SET ID = ID + 1 WHERE ID < 50",
             "UPDATE L SET ID = ID + 10 WHERE ID < 50", "21,60,71", "20,60,71", 1, true},
            {"LU6_update_that_escalates", "UPDATE L SET ID = ID + 1 WHERE ID < 50",
             "UPDATE L SET ID = ID + 10 WHERE ID < 50", "21,60,70", "20,60,70", 1, false, true},
            {"LU7_update_under_table_locks", "UPDATE L SET ID = ID + 1 WHERE ID < 50",
             "UPDATE L SET ID = ID + 10 WHERE ID < 50", "11,60,70", "20,60,70", 1, false, false, true},
            {"LU8_update_of_two_rows", "UPDATE L SET ID = ID + 1 WHERE ID < 65",
             "UPDATE L SET ID = ID + 10 WHERE ID < 50", "21,61,70", "20,60,70", 2},
        };
        int n = 0;
        for (const Case& k : cases) {
            const fs::path file = dir / ("l" + std::to_string(++n) + ".dbf");
            set_row_locks(!k.table_locks);
            Connection c, d;
            const bool made = make_table(file);
            c.open("L", file);
            c.start();
            c.run("INSERT INTO L (ID) VALUES (10),(60),(70)");
            c.open("L", file);
            d.open("L", file);
            d.start();
            if (k.escalate) xbase::locks::set_row_lock_escalation(1);
            if (k.transaction) {
                c.run("BEGIN");
                c.run("UPDATE L SET ID = 71 WHERE ID = 70");
            }
            bool ran = false;
            sqlsel::StatementResult dr;
            auto r = run_with_intruder(c, k.sql, [&] {
                if (k.escalate) xbase::locks::set_row_lock_escalation(0);
                dr = d.run(k.other);
                if (k.escalate) xbase::locks::set_row_lock_escalation(1);
            }, ran);
            std::string text = "c: " + text_of(r) + " d: " + text_of(dr);
            if (k.transaction) text += " commit: " + text_of(c.run("COMMIT"));
            if (k.escalate) xbase::locks::clear_row_lock_escalation();
            const bool accepted = r.kind == sqlsel::StatementKind::RowCount;
            const std::string got = live_rows(file);
            // With table locks the other writer is the one refused.
            const bool other_ok = (dr.kind == sqlsel::StatementKind::RowCount) != k.table_locks;
            mark(made && ran && other_ok &&
                     (accepted ? got == k.accepted && r.affected == k.affected : got == k.refused),
                 k.marker,
                 text + " accepted " + (accepted ? "yes, " + std::to_string(r.affected) : "no") +
                     " L='" + got + "'" + (ran ? "" : " (the other writer did not run)"));
        }
        set_row_locks(true);
    }

    // ---- AIF-117: no answer is not the number 0 -----------------------------
    {
        const fs::path dir = root / "zero";
        const fs::path table = rd_make(dir);
        Connection e;
        e.open("N", table);
        e.start();
        e.run("INSERT INTO N (ID,QTY) VALUES (1,0)");
        std::string why;
        const auto refused = [&](const char* sql, const char* state) {
            const auto r = e.run(sql);
            // The error follows the note that the autocommit transaction rolled back.
            const bool ok = !r.diagnostics.empty() && std::string(r.diagnostics.back().sqlstate()) == state &&
                            rd_rows(table) == "1/0";
            if (!ok) why += std::string(sql) + ": " + text_of(r) + " N='" + rd_rows(table) + "' ";
            return ok;
        };
        const bool zero = refused("UPDATE N SET QTY = ID / QTY WHERE ID = 1", "22012") &&
                          refused("UPDATE N SET QTY = MOD(ID, QTY) WHERE ID = 1", "22012") &&
                          refused("UPDATE N SET QTY = 5 WHERE ID / QTY = 1", "22012") &&
                          refused("DELETE FROM N WHERE ID / QTY = 0", "22012") &&
                          refused("INSERT INTO N (ID,QTY) VALUES (2, 1/0)", "22012");
        mark(zero, "Z_S1_division_by_zero_22012", why);
        const bool text = refused("UPDATE N SET QTY = CAST('abc' AS INTEGER) WHERE ID = 1", "22018");
        mark(text, "Z_S2_cast_of_text_22018", why);
        dump += "[Z]\n" + e.sink.str();
    }
    // ---- AIF-117: "QTY" on its own is the column QTY -------------------------
    // It was the text QTY, so "QTY" > 3 was true for every row and an UPDATE or
    // DELETE changed the whole table. A quoted word that is no column, beside
    // constants only, is refused.
    {
        const fs::path dir = root / "quoted";
        const fs::path table = rd_make(dir);
        Connection e;
        e.open("N", table);
        e.start();
        e.run("INSERT INTO N (ID,QTY) VALUES (1,2),(2,5)");
        std::string why = rd_rows(table) + " ";
        auto r = e.run("UPDATE N SET QTY = 9 WHERE \"QTY\" > 3");
        why += text_of(r) + " N='" + rd_rows(table) + "' ";
        const bool updated = r.kind == sqlsel::StatementKind::RowCount && rd_rows(table) == "1/2,2/9";
        r = e.run("DELETE FROM N WHERE \"QQTY\" > 3");
        why += text_of(r) + " N='" + rd_rows(table) + "' ";
        const bool refused = !r.diagnostics.empty() && std::string(r.diagnostics.back().sqlstate()) == "42S22" &&
                             rd_rows(table) == "1/2,2/9";
        mark(updated, "Q_S1_quoted_column_updates_its_rows", why);
        mark(refused, "Q_S2_quoted_word_no_column_42S22", why);
        dump += "[Q]\n" + e.sink.str();
    }
    // ---- AIF-184 RD1 --------------------------------------------------------
    {
        const fs::path dir = root / "rd";
        const fs::path table = rd_make(dir);
        rd_rules(dir, "ID=NEEDED\nQTY=FIVE\n");
        Connection e;
        e.open("N", table);
        e.start();
        auto r = e.run("INSERT INTO N (ID) VALUES (1)");
        mark(r.kind == sqlsel::StatementKind::RowCount && rd_rows(table) == "1/5",
             "RD_S1_default_filled", text_of(r) + " N='" + rd_rows(table) + "'");

        e.run("BEGIN");
        e.run("INSERT INTO N (ID,QTY) VALUES (2,DEFAULT)");
        r = e.run("INSERT INTO N (QTY) VALUES (3)");
        const bool is23000 = !r.diagnostics.empty() &&
                             std::string(r.diagnostics.front().sqlstate()) == "23000";
        const std::string why = text_of(r);
        r = e.run("COMMIT");
        mark(is23000 && r.kind == sqlsel::StatementKind::TransactionControl &&
                 rd_rows(table) == "1/5,2/5",
             "RD_S2_required_23000_keeps_transaction", why + text_of(r) + " N='" + rd_rows(table) + "'");

        // The rule arrives while the row is only staged: COMMIT asks.
        rd_rules(dir, "QTY=FIVE\n");
        e.open("N", table);
        e.run("BEGIN");
        e.run("INSERT INTO N (QTY) VALUES (4)");
        rd_rules(dir, "ID=NEEDED\nQTY=FIVE\n");
        r = e.run("COMMIT");
        mark(!r.diagnostics.empty() && std::string(r.diagnostics.front().sqlstate()) == "23000" &&
                 !sqlsel::dml_context_transaction_active(*e.context) && rd_rows(table) == "1/5,2/5",
             "RD_S3_commit_refuses_23000", text_of(r) + " N='" + rd_rows(table) + "'");
        dump += "[E]\n" + e.sink.str();
    }
#if defined(X64BASE_TEST_CRASH_HOOKS)
    {
        const fs::path dir = root / "rdcrash";
        const fs::path table = rd_make(dir);
        std::error_code ignored;
        fs::create_directories(dir / "sys", ignored);
        rd_rules(dir, "");
#ifdef _WIN32
        _putenv_s("X64BASE_ODBC_TEST_CRASH_AT", "decision");
        const std::string cmd = "\"\"" + std::string(argv[0]) + "\" --rd-crash-child \"" + dir.string() + "\"\"";
#else
        setenv("X64BASE_ODBC_TEST_CRASH_AT", "decision", 1);
        const std::string cmd = "\"" + std::string(argv[0]) + "\" --rd-crash-child \"" + dir.string() + "\"";
#endif
        const int status = std::system(cmd.c_str());
#ifdef _WIN32
        _putenv_s("X64BASE_ODBC_TEST_CRASH_AT", "");
#else
        unsetenv("X64BASE_ODBC_TEST_CRASH_AT");
#endif
        const std::string before = rd_rows(table);
        std::string after;
        {
            xbase::DbArea area;
            area.open(table.string());
            (void)dottalk::table::recover_table_buffer_journal(area);
        }
        after = rd_rows(table);
        mark(status != 0 && before.empty() && after == "7/5",
             "RD_S4_crash_replay_keeps_the_default",
             "child " + std::to_string(status) + " before='" + before + "' after='" + after + "'");
    }
#endif

    std::cout.rdbuf(prior);
    if (std::getenv("WM3E3_DUMP_SINKS")) std::cerr << "--- sinks ---\n" << dump << "\n";
    for (const auto& m : marks) check(m.first, m.second.first, m.second.second);
    check(captured.str().empty(), "WM3E3_D7_nothing_on_stdout", "stdout: '" + captured.str() + "'");

    fs::remove_all(root, ec);
    std::cout << (g_failed == 0 ? "WM3E3 DML CONTEXT: PASS" : "WM3E3 DML CONTEXT: FAIL") << "\n";
    return g_failed == 0 ? 0 : 1;
}
