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
#include <fstream>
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
        check("another memo of that row", says("UPDATE m SET NAME = OTHER WHERE ID = 2"), "1");
        // The word in a text is not the field.
        check("the field's name as a text", run(s, "UPDATE m SET NAME = 'NOTES' WHERE ID = 2"), "1");
        check("that text in WHERE", run(s, "UPDATE m SET NAME = 'it''s NOTES' WHERE NAME = 'NOTES'"), "1");
        check("the field itself, inside CASE", says("UPDATE m SET NAME = CASE WHEN m.NOTES IS NULL THEN 'x' ELSE m.NOTES END WHERE ID = 2"), broken);
        // A statement sees the rows as its transaction left them: a memo that it
        // has replaced, or whose row it has deleted, is not read.
        s.set_manual_commit(true);
        check("staged repair", run(s, "UPDATE m SET NOTES = 'again NOTES' WHERE ID = 2"), "1");
        check("finds the repair", run(s, "UPDATE m SET NAME = NOTES WHERE NOTES = 'again NOTES'"), "1");
        check("undo the repair", s.end_transaction(false).has_error() ? "refused" : "ok", "ok");
        check("broken again", says("DELETE FROM m WHERE NOTES = 'x'"), broken);
        check("other field staged", run(s, "UPDATE m SET NAME = 'staged' WHERE ID = 2"), "1");
        check("SET reads kept rows only", run(s, "UPDATE m SET NAME = NOTES WHERE ID = 5"), "1");
        check("still broken", says("UPDATE m SET NAME = 'no' WHERE NOTES = 'newer'"), broken);
        check("staged delete", run(s, "DELETE FROM m WHERE ID = 2"), "1");
        check("past the staged delete", run(s, "UPDATE m SET NAME = 'past' WHERE NOTES = 'newer'"), "1");
        check("undo the delete", s.end_transaction(false).has_error() ? "refused" : "ok", "ok");
        s.set_manual_commit(false);
        check("a new text repairs it", run(s, "UPDATE m SET NOTES = 'again' WHERE ID = 2"), "1");
        check("repaired", rows(s, "SELECT NOTES FROM m WHERE ID = 2"), "again");
        {
            xbase::DbArea other;
            other.open((root / "m.dbf").string());
            other.gotoRec(5);
            other.readCurrent();
            check("break the last memo", other.set(3, "99999") && other.writeCurrent() ? "ok" : "no", "ok");
        }
        check("committed delete", run(s, "DELETE FROM m WHERE ID = 5"), "1");
        check("past the committed delete", run(s, "UPDATE m SET NAME = 'past' WHERE NOTES = 'again'"), "1");

        // A row that cannot be read at all: the file ends inside the last record.
        // First before the statement starts, then between its read and its lock.
        check("a row to lose", run(s, "INSERT INTO m (ID, NAME, NOTES) VALUES (6, 'f', 'six')"), "1");
        const fs::path table = root / "m.dbf";
        const auto size = fs::file_size(table);
        const std::string before = rows(s, all);
        std::string tail(30, '\0');
        const auto cut = [&] {
            std::ifstream in(table, std::ios::binary);
            in.seekg(static_cast<std::streamoff>(size - tail.size()));
            in.read(tail.data(), static_cast<std::streamsize>(tail.size()));
            in.close();
            fs::resize_file(table, size - tail.size());
        };
        const auto mend = [&] {
            std::fstream out(table, std::ios::binary | std::ios::in | std::ios::out);
            out.seekp(static_cast<std::streamoff>(size - tail.size()));
            out.write(tail.data(), static_cast<std::streamsize>(tail.size()));
        };
        const auto unread = [](const std::string& got) { return got.find("could not read record 6") == std::string::npos ? got : std::string("unread"); };
        cut();
        check("UPDATE, a row that cannot be read", unread(run(s, "UPDATE m SET NAME = NOTES WHERE ID >= 1")), "unread");
        check("UPDATE without a memo", unread(run(s, "UPDATE m SET NAME = 'no' WHERE ID >= 1")), "unread");
        check("DELETE", unread(run(s, "DELETE FROM m WHERE ID >= 1")), "unread");
        check("one record, asked by its number", unread(run(s, "DELETE FROM m WHERE RECNO() = 6")), "unread");
        mend();
        check("nothing changed by them", rows(s, all), before);
        {
            s.set_manual_commit(true);
            check("enlist again", run(s, "UPDATE m SET NAME = 'here' WHERE ID = 1"), "1");
            xbase::DbArea other;
            other.open(table.string());
            const xbase::locks::Owner committer = xbase::locks::new_owner("committer.unread");
            std::string err, answer;
            check("fence again", xbase::locks::try_lock_table_commit_fence(other, committer, &err) ? "ok" : err, "ok");
            std::thread statement([&] { answer = run(s, "UPDATE m SET NAME = NOTES WHERE ID >= 1"); });
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            cut();
            xbase::locks::unlock_table(other, committer, &err);
            statement.join();
            mend();
            check("the second read", unread(answer), "unread");
            check("undo", s.end_transaction(false).has_error() ? "refused" : "ok", "ok");
            check("nothing changed by it", rows(s, all), before);
            s.set_manual_commit(false);
        }
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << e.what() << "\n";
        ++failed;
    }
    std::error_code ec; fs::remove_all(root, ec);
    std::cout << "odbc_memo_write_test: " << (failed ? "FAIL" : "PASS") << "\n";
    return failed ? 1 : 0;
}
