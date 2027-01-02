// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: UPDATE and DELETE that read a memo, over the session the ODBC driver and the SQL server share
// project: project.x64base.odbc
// lane: AIF-177
// owner: member.derald
// status: experimental
// DQ-0466. A memo cell holds the number of an object in the memo file. UPDATE
// and DELETE used that number as the memo's value: SET NOTES = NOTES + ' more'
// stored "2 more", and DELETE ... WHERE NOTES = '2' deleted the row whose memo
// is object 2. The CLI side is src/tests/test_memo_in_sql_cli.py.
#include "session/session.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase_locks.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <thread>
namespace fs = std::filesystem;
static int failed = 0;
static void check(const std::string& what, const std::string& got, const std::string& want) {
    if (got == want) return;
    ++failed;
    std::cerr << "FAIL " << what << "\n  got  " << got << "\n  want " << want << "\n";
}
static std::string rows(x64odbc::Session& s, const std::string& sql) {
    const auto r = s.execute_select(sql);
    std::string out;
    if (!r.rows.ok) return "refused";
    for (const auto& row : r.rows.rows) {
        out += out.empty() ? "" : ";";
        for (std::size_t i = 0; i < row.values.size(); ++i)
            out += (i ? "," : "") + (dottalk::is_null_cell(row.cell_kind(i)) ? std::string("NULL") : row.values[i]);
    }
    return out;
}
// The number of changed rows, or the refusal.
static std::string run(x64odbc::Session& s, const std::string& sql) {
    const auto r = s.execute_dml(sql);
    if (!r.has_error()) return std::to_string(r.affected);
    for (const auto& d : r.diagnostics) if (!d.text.empty()) return "refused: " + d.text;
    return "refused";
}
int main() {
    const fs::path root = fs::temp_directory_path() /
        ("odbc-memo-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);
    const std::string all = "SELECT ID, NAME, NOTES FROM m ORDER BY ID";
    try {
        std::string error;
        if (!xbase::dbf_create::create_dbf((root / "m.dbf").string(),
                {{"ID", 'N', 4, 0}, {"NAME", 'C', 20, 0, "", true}, {"NOTES", 'M', 8, 0, "", true},
                 {"OTHER", 'M', 8, 0, "", true}, {"PIC", 'W', 8, 0, "", true}},
                xbase::dbf_create::Flavor::X64, error)) throw std::runtime_error(error);
        x64odbc::Session s(root, true);
        check("insert", run(s, "INSERT INTO m (ID, NAME, NOTES, PIC) VALUES (1, 'a', 'first', X'010203'), (2, 'b', 'second', NULL), "
                               "(3, 'c', NULL, NULL), (4, 'd', 'fourth', NULL)"), "4");

        // Each row's memo is an object whose number is small, so '1' to '9' would
        // find a row if a number were compared.
        for (const char* n : {"1", "2", "3", "4", "5"}) {
            check(std::string("DELETE, memo number ") + n, run(s, std::string("DELETE FROM m WHERE NOTES = '") + n + "'"), "0");
            check(std::string("UPDATE, memo number ") + n, run(s, std::string("UPDATE m SET NAME = 'no' WHERE NOTES = '") + n + "'"), "0");
        }
        check("SET memo from itself", run(s, "UPDATE m SET NOTES = NOTES + ' more' WHERE ID = 1"), "1");
        check("SET memo, two bars", run(s, "UPDATE m SET NOTES = NOTES || '!' WHERE NOTES = 'first more'"), "1");
        check("SET text from a memo", run(s, "UPDATE m SET NAME = NOTES WHERE ID = 2"), "1");
        check("SET two memos", run(s, "UPDATE m SET NOTES = UPPER(NOTES), OTHER = NOTES WHERE NOTES LIKE 'four%'"), "1");
        check("SET from a NULL memo", run(s, "UPDATE m SET NOTES = NOTES + 'x' WHERE ID = 3"), "1");
        check("SET from a BLOB's length", run(s, "UPDATE m SET OTHER = 'bytes ' + STR(LENGTH(PIC), 1) WHERE ID = 1"), "1");
        check("rows", rows(s, all), "1,a,first more!;2,second,second;3,c,NULL;4,d,FOURTH");
        check("other", rows(s, "SELECT ID, OTHER FROM m WHERE OTHER IS NOT NULL ORDER BY ID"), "1,bytes 3;4,fourth");
        check("join", rows(s, "SELECT a.ID, b.NOTES FROM m a JOIN m b ON a.NOTES = b.NOTES ORDER BY a.ID"),
              "1,first more!;2,second;4,FOURTH");

        // A transaction reads the memos it staged itself.
        s.set_manual_commit(true);
        check("staged 1", run(s, "UPDATE m SET NOTES = NOTES + ' t1' WHERE ID = 2"), "1");
        check("staged 2", run(s, "UPDATE m SET NOTES = NOTES + ' t2' WHERE NOTES = 'second t1'"), "1");
        check("staged insert", run(s, "INSERT INTO m (ID, NOTES) VALUES (5, 'new')"), "1");
        check("staged insert changed", run(s, "UPDATE m SET NOTES = NOTES + 'er', NAME = NOTES WHERE NOTES = 'new'"), "1");
        check("staged delete", run(s, "DELETE FROM m WHERE NOTES = 'FOURTH'"), "1");
        const std::string after = "1,a,first more!;2,second,second t1 t2;3,c,NULL;5,new,newer";
        check("inside", rows(s, all), after);
        check("commit", s.end_transaction(true).has_error() ? "refused" : "ok", "ok");
        check("committed", rows(s, all), after);
        check("to undo", run(s, "UPDATE m SET NOTES = NOTES + ' gone' WHERE ID = 1"), "1");
        check("rollback", s.end_transaction(false).has_error() ? "refused" : "ok", "ok");
        check("rolled back", rows(s, all), after);

        // The second read, under the row's lock (reread_locked_rows). Another
        // writer's commit fence holds the statement between its read and its
        // lock, and meanwhile record 2 gets the memo of record 1.
        {
            xbase::DbArea other;
            other.open((root / "m.dbf").string());
            other.gotoRec(1);
            other.readCurrent();
            const std::string first = other.get(3);
            check("enlist", run(s, "UPDATE m SET NAME = 'here' WHERE ID = 1"), "1");
            const xbase::locks::Owner committer = xbase::locks::new_owner("committer.memo");
            std::string err, answer;
            check("fence", xbase::locks::try_lock_table_commit_fence(other, committer, &err) ? "ok" : err, "ok");
            std::thread statement([&] { answer = run(s, "UPDATE m SET NOTES = NOTES + '+' WHERE ID = 2"); });
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            const bool wrote = other.gotoRec(2) && other.readCurrent() && other.set(3, first) && other.writeCurrent();
            other.close();
            other.open((root / "m.dbf").string());
            xbase::locks::unlock_table(other, committer, &err);
            statement.join();
            check("other writer", wrote ? "ok" : "no", "ok");
            check("waited", answer, "1");
            check("commit 2", s.end_transaction(true).has_error() ? "refused" : "ok", "ok");
            check("read again", rows(s, "SELECT NOTES FROM m WHERE ID = 2"), "first more!+");
        }
        s.set_manual_commit(false);

        // A memo that cannot be read: the statement that needs it changes nothing,
        // and one that does not need it goes on.
        {
            xbase::DbArea other;
            other.open((root / "m.dbf").string());
            other.gotoRec(2);
            other.readCurrent();
            check("break a memo", other.set(3, "99999") && other.writeCurrent() ? "ok" : "no", "ok");
        }
        const std::string broken = "refused: NOTES: the memo of record 2 could not be read, so nothing was changed";
        const auto says = [&](const std::string& sql) {
            const std::string got = run(s, sql);
            return got.find(broken.substr(9)) == std::string::npos ? got : broken;
        };
        check("SET of a broken memo", says("UPDATE m SET NAME = NOTES WHERE ID = 2"), broken);
        check("WHERE over a broken memo", says("DELETE FROM m WHERE NOTES LIKE 'f%'"), broken);
        check("another row", run(s, "UPDATE m SET NAME = NOTES WHERE ID = 5"), "1");
        check("nothing changed", rows(s, "SELECT ID, NAME FROM m ORDER BY ID"), "1,here;2,second;3,c;5,newer");
        check("a new text repairs it", run(s, "UPDATE m SET NOTES = 'again' WHERE ID = 2"), "1");
        check("repaired", rows(s, "SELECT NOTES FROM m WHERE ID = 2"), "again");
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << e.what() << "\n";
        ++failed;
    }
    std::error_code ec; fs::remove_all(root, ec);
    std::cout << "odbc_memo_write_test: " << (failed ? "FAIL" : "PASS") << "\n";
    return failed ? 1 : 0;
}
