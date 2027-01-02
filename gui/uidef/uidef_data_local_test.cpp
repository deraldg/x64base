// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: proof that an in-process grid cursor finds FOR matches past its first page
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_data_local_test.cpp -- LocalCursor::page over 205 rows.
//
// DbTupleStream::next_page(n) steps n records and keeps the ones a FOR filter
// passes, so a page that stopped at the first short read missed every match
// past the first n records (found by the Workbench shared-grids thread,
// 2026-12-19: FOR NUMBER > 200, page(100) gave 0 rows). This pins the fix for
// both SET DELETED OFF and ON, and that the last record is not repeated.
#include "uidef_data.hpp"
#include "uidef_sql_literal.hpp"

#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "cli/key_catalog.hpp"
#include "cli/settings.hpp"
#include "cli/shell_commands.hpp"
#include "common/path_state.hpp"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

void shell_bind_engine(xbase::XBaseEngine* engine) noexcept;
// The host's half of shutdown (wx_host.cpp); this test never shuts down.
void uidef_host_release() {}

namespace {
int g_fail = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++g_fail;
}
std::string first_last(const std::vector<dottalk::TupleRow>& rows) {
    if (rows.empty()) return "none";
    auto num = [](const dottalk::TupleRow& r) {
        std::string v = r.values.empty() ? "" : r.values.back();
        const auto b = v.find_first_not_of(' ');
        return b == std::string::npos ? std::string() : v.substr(b);
    };
    return num(rows.front()) + ".." + num(rows.back());
}
} // namespace

// What the Add row form shows when the engine refuses (text as SQLSEL says it).
void refusal_text() {
    using uidef::sqllit::plain_refusal;
    using uidef::sqllit::without_trace;
    const std::vector<std::string> f{"CUST_CODE", "Cust_Name"}, c{"Customer code", "Customer name"};
    auto is = [](const std::string& got, const std::string& want, const std::string& what) {
        check(got == want, what + ", got: " + got);
    };
    is(plain_refusal("SQLSEL: transaction rolled back -- Cust_Name: a value is required (CUST_NAME is required).\n"
                     "SQLSEL: INSERT refused -- Cust_Name: a value is required (CUST_NAME is required).", f, c),
       "Customer name: a value is required.", "a refusal is said once, by caption");
    is(plain_refusal("SQLSEL: INSERT refused -- CUST_CODE: a value is required (CUST_CODE is required); "
                     "Cust_Name: a value is required (every customer has a name).", f, c),
       "Customer code: a value is required.\nCustomer name: a value is required (every customer has a name).",
       "two missing values, one line each; a rule's own message is kept");
    is(plain_refusal("SQLSEL: INSERT refused -- OTHER: a value is required (OTHER is required).", f, c),
       "OTHER: a value is required.", "a field that is not on the form keeps its name");
    is(plain_refusal("23000 INSERT refused -- key 7 is already used.", f, c), "key 7 is already used.",
       "another reason is kept");
    is(plain_refusal("group aborted in pass 1 -- a member refused before any durable write (23000: the write would repeat "
                     "unique key UK (CUST_CODE, Other) = A1, x, already held by record 4; nothing was written); rolled back.", f, c),
       "Customer code, Other: A1, x is already used by another row. Nothing was written.", "a repeated code, by caption");
    is(plain_refusal("connection lost", f, c), "connection lost", "text that is no refusal is untouched");
    is(plain_refusal("", f, c), "", "nothing said stays nothing");
    is(without_trace("[INDEX TRACE] apply_replace rec=1\r\nCOMMIT: 1 row.\n[INDEX TRACE] x\n\n"),
       "COMMIT: 1 row.", "trace lines are left out");
}

int main() {
    refusal_text();
    namespace fs = std::filesystem;
    const auto base = fs::temp_directory_path() /
        ("uidef_data_local_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto root = base / "dbf";   // beside it, schemas: the database's own catalogs
    fs::create_directories(root);
    const auto table = root / "PEOPLE.dbf";
    std::string error;
    if (!xbase::dbf_create::create_dbf(table.string(), {{"NAME", 'C', 24}, {"NUMBER", 'N', 8}},
                                       xbase::dbf_create::Flavor::X64, error)) {
        std::printf("FAIL fixture: %s\n", error.c_str());
        return 1;
    }
    {
        xbase::DbArea area; area.open(table.string());
        for (int n = 1; n <= 205; ++n)
            if (!(area.appendBlank() && area.set(1, "Person " + std::to_string(n)) &&
                  area.set(2, std::to_string(n)) && area.writeCurrent())) {
                std::printf("FAIL fixture row %d\n", n);
                return 1;
            }
    }
    {
        xbase::XBaseEngine eng;
        shell_bind_engine(&eng);
        eng.selectArea(0);
        eng.area(0).open(table.string());
        auto& data = uidef::data::provider();
        for (const bool deleted_on : {false, true}) {
            cli::Settings::instance().deleted_on = deleted_on;
            const std::string mode = deleted_on ? " (SET DELETED ON)" : " (SET DELETED OFF)";
            auto cur = data.cursor("PEOPLE.*", 0, "PEOPLE");
            auto all = cur->page(200);
            check(all.size() == 200 && first_last(all) == "1..200", "200 of 205 rows, 1..200" + mode);
            auto rest = cur->page(300);
            check(rest.size() == 205 && first_last(rest) == "1..205", "all 205 rows once, no repeat" + mode);
            cur->set_filter("NUMBER > 200");
            auto late = cur->page(100);
            check(late.size() == 5 && first_last(late) == "201..205",
                  "FOR NUMBER > 200 finds 201..205 past the first page" + mode + ", got " +
                  std::to_string(late.size()));
            cur->set_filter("NUMBER < 6");
            auto early = cur->page(100);
            check(early.size() == 5 && first_last(early) == "1..5", "FOR NUMBER < 6 finds 1..5" + mode);
            cur->set_filter("NUMBER > 1000");
            check(cur->page(50).empty(), "a filter nothing passes gives no rows and stops" + mode);
            cur->set_filter("NUMBER > 150");
            auto capped = cur->page(20);
            check(capped.size() == 20 && first_last(capped) == "151..170", "max_rows still caps the page" + mode);
            // DQ-0134: paging. Skipped rows count after the filter.
            cur->set_filter("");
            auto second = cur->page_from(100, 100);
            check(second.size() == 100 && first_last(second) == "101..200", "page_from(100, 100) = 101..200" + mode);
            auto last = cur->page_from(200, 100);
            check(last.size() == 5 && first_last(last) == "201..205", "page_from(200, 100) = 201..205" + mode);
            cur->set_filter("NUMBER > 150");
            auto fpage = cur->page_from(10, 10);
            check(fpage.size() == 10 && first_last(fpage) == "161..170", "filtered page_from(10, 10) = 161..170" + mode);
            cur->set_filter("");
        }
        cli::Settings::instance().deleted_on = false;
        {
            // DQ-0134: states() and current_record().
            auto cur = data.cursor("PEOPLE.*", 0, "PEOPLE");
            xbase::DbArea& a = eng.area(0);
            check(a.gotoRec64(4) && a.deleteCurrent() && a.writeCurrent(), "fixture: record 4 deleted");
            (void)a.gotoRec64(9);
            check(cur->current_record() == 9, "current_record() is the table's record (9)");
            const auto st = cur->states({3, 4, 0});
            check(st.size() == 3 && st[0] == uidef::data::Cursor::RowState::Current &&
                  st[1] == uidef::data::Cursor::RowState::Deleted, "states(): 3 Current, 4 Deleted");
            check(a.recno() == 9, "states() leaves the record pointer where it was");
            (void)cur->page_from(0, 50);
            check(a.recno() == 9, "page_from() leaves the record pointer where it was (DQ-0135)");
            eng.selectArea(3);
            (void)cur->page(20);
            check(eng.currentArea() == 3, "a page read puts the selected area back");
            eng.selectArea(0);
            cli::Settings::instance().deleted_on = true;
            auto hidden = cur->page_from(0, 10);
            check(hidden.size() == 10 && first_last(hidden) == "1..11", "SET DELETED ON: record 4 not shown, skip counts shown rows");
            cli::Settings::instance().deleted_on = false;
        }
        {
            // The default form's tables (DESCRIBE step D5): list, open, close.
            // The host registers the commands (wx_host.cpp); USE is one.
            register_shell_commands(eng, /*include_ui_cmds=*/false);
            dottalk::paths::init_defaults(base);
            dottalk::paths::set_slot(dottalk::paths::Slot::DBF, root);
            dottalk::paths::set_slot(dottalk::paths::Slot::INDEXES, root);
            fs::copy_file(table, root / "Others.dbf");
            if (fs::exists(root / "PEOPLE.dtx")) fs::copy_file(root / "PEOPLE.dtx", root / "Others.dtx");
            std::ofstream(root / "Others.ddl.json")
                << R"({"relations": [{"name": "a", "parent_table": "PEOPLE", "child_table": "Others", "cardinality": "N:1",)"
                << R"( "enforce": "HARD", "on": [{"parent": "NUMBER", "child": "NUMBER"}]},)"
                << R"({"name": "b", "parent_table": "PEOPLE", "child_table": "Others", "cardinality": "N:1",)"
                << R"( "on": [{"parent": "NAME", "child": "NAME"}]}]})";
            check(data.tables() == std::vector<std::string>{"Others", "PEOPLE"}, "tables() lists the folder, sorted");
            const auto none = data.open_table("NOPE");
            check(!none.error.empty() && none.slot < 0, "a table that is not there is refused: " + none.error);

            (void)eng.area(0).gotoRec64(9);
            const auto same = data.open_table("people");
            check(same.error.empty() && same.slot == 0, "a table already open answers with its own area");
            {
                auto cur = data.cursor(same.spec, same.slot, "");
                check(cur->page(10).size() == 10 && eng.area(0).recno() == 9, "reading it leaves its record alone");
            }
            data.close_table(same.slot);
            check(eng.area(0).isOpen(), "close_table() leaves an area it did not open");

            const auto t = data.open_table("OTHERS");
            check(t.error.empty() && t.slot > 0 && t.table == "Others", "another table opens in a free area: " + t.error);
            check(eng.currentArea() == 0, "opening it leaves the selected area alone");
            const auto twice = data.open_table("Others");
            check(twice.slot == t.slot, "a second form shares the area");
            if (t.slot > 0) {
                {
                    auto cur = data.cursor(t.spec, t.slot, "");
                    const auto rows = cur->page_from(200, 200);
                    check(rows.size() == 5 && first_last(rows) == "201..205", "its rows page, got " + first_last(rows));
                }
                check(data.describe(t.slot).size() == 2, "and it describes itself");
                // Editing it (the default form's calls), with area 0 the app's.
                const auto shows = [&](std::uint64_t record) {
                    xbase::DbArea& a = eng.area(t.slot);
                    (void)a.gotoRec64(record); (void)a.readCurrent();
                    std::string v = a.get(1);
                    v.erase(v.find_last_not_of(' ') + 1);
                    return v;
                };
                auto f = data.edit_begin(t.slot, 5, "NAME");
                check(f.editable && f.error.empty() && eng.currentArea() == 0, "a cell reads for editing: " + f.error + f.reason);
                std::string said = data.edit_stage(t.slot, f, "Changed");
                check(said.empty() && data.staged(t.slot).here == 1 && data.staged(0).here == 0 && shows(5) == "Person 5",
                      "a change is staged on its own table and not written: " + said);
                f = data.edit_begin(t.slot, 5, "NAME");
                check(f.text.rfind("Changed", 0) == 0, "reading the cell again gives the staged value: " + f.text);
                said = data.edit_finish(t.slot, true);
                check(shows(5) == "Changed" && data.staged(t.slot).here == 0 && eng.currentArea() == 0, "Commit writes it: " + said);
                check(data.edit_finish(t.slot, true) == "There is nothing to commit." &&
                      data.edit_finish(t.slot, false) == "There is nothing to roll back.", "with nothing staged it says so and does nothing");
                const auto gone = data.row_delete_begin(t.slot, 6);
                check(gone.editable && data.row_delete(t.slot, gone).empty() && data.staged(t.slot).here == 1 &&
                      eng.currentArea() == 0, "a delete is staged: " + gone.error + gone.reason);
                said = data.edit_finish(t.slot, false);
                (void)eng.area(t.slot).gotoRec64(6);
                check(!eng.area(t.slot).isDeleted() && data.staged(t.slot).here == 0, "Roll back keeps the row: " + said);
                check(!data.row_add_begin(t.slot).reason.empty(), "no key, no Add row, and it says so");
                // A table that asks for a permission (AIF-045), with nobody signed in here.
                {
                    // In the file, as another program does it while this one has the table open.
                    const auto mark = [&](const xbase::protect::Rule& r) { std::string err; check(xbase::protect::stamp(eng.area(t.slot).filename(), r, err), "the mark is in the file " + err); };
                    mark({true, 1, 0});
                    f = data.edit_begin(t.slot, 5, "NAME");
                    check(!f.editable && f.text.rfind("Changed", 0) == 0 && f.reason.find("protected") != std::string::npos &&
                          data.edit_stage(t.slot, f, "By hand").find("protected") != std::string::npos, "a protected table says so before anything is typed: " + f.reason);
                    mark({});             // staged while it was open, or while signed in
                    f = data.edit_begin(t.slot, 5, "NAME");
                    (void)data.edit_stage(t.slot, f, "By hand");
                    mark({true, 1, 0});
                    said = data.edit_finish(t.slot, true);
                    (void)data.edit_finish(t.slot, false);
                    check(said.find("protected") != std::string::npos && shows(5) == "Changed" && data.staged(t.slot).here == 0,
                          "a protected table is shown and not changed: " + said);
                    mark({});
                    f = data.edit_begin(t.slot, 5, "NAME");
                    check(f.editable && data.edit_stage(t.slot, f, "Again").empty() && !data.edit_finish(t.slot, false).empty(), "without the protection it is edited as before");
                }
                // A HARD relation: the value must be in the table it points to.
                {
                    (void)eng.area(0).gotoRec64(9);
                    f = data.edit_begin(t.slot, 5, "NUMBER");
                    said = data.edit_stage(t.slot, f, "9999");
                    check(said.rfind("9999 is not in PEOPLE", 0) == 0 && data.staged(t.slot).here == 0,
                          "a number its parent table does not have is refused: " + said);
                    said = data.edit_stage(t.slot, f, "4");
                    check(said.find("is not in PEOPLE") != std::string::npos, "so is a deleted parent's: " + said);
                    said = data.edit_stage(t.slot, f, "12");
                    check(said.empty() && data.staged(t.slot).here == 1, "one it has is staged: " + said);
                    check(eng.area(0).recno() == 9 && eng.currentArea() == 0, "looking it up moves nothing");
                    (void)data.edit_finish(t.slot, false);
                    f = data.edit_begin(t.slot, 5, "NAME");
                    said = data.edit_stage(t.slot, f, "Nobody");
                    check(said.empty(), "a relation not marked HARD is not checked: " + said);
                    (void)data.edit_finish(t.slot, false);
                }
                // A field of a declared unique key is not edited on a saved row
                // (owner 2026-12-24 PT); the other fields of the row still are.
                {
                    dottalk::keys::KeyDef key;
                    key.table = "PEOPLE"; key.name = "UK_PEOPLE"; key.fields = {"NAME"};
                    int written = 0, unchanged = 0;
                    std::string err;
                    fs::create_directories(base / "schemas");
                    const bool put = dottalk::keys::put_keys(eng.area(0), {key}, written, unchanged, err);
                    check(put && written == 1, "a unique key is declared: " + err);
                    f = data.edit_begin(0, 5, "NAME");
                    check(!f.editable && f.reason == "NAME is set when the row is added and can't be changed." && f.text.rfind("Person 5", 0) == 0,
                          "a unique code on a saved row is shown and locked: " + f.reason + f.error);
                    f = data.edit_begin(0, 5, "NUMBER");
                    check(f.editable, "the row's other fields are not: " + f.reason + f.error);
                    f = data.edit_begin(t.slot, 5, "NAME");
                    check(f.editable, "nor is the same field of another table: " + f.reason + f.error);
                }
                // Left staged: the last close drops it and still closes.
                f = data.edit_begin(t.slot, 7, "NAME");
                check(data.edit_stage(t.slot, f, "Never").empty(), "another change is staged");
                data.close_table(twice.slot);
                check(eng.area(t.slot).isOpen(), "it stays open while one form is on it");
                data.close_table(t.slot);
                check(!eng.area(t.slot).isOpen() && eng.currentArea() == 0, "the last close closes it");
                xbase::DbArea again; again.open((root / "Others.dbf").string());
                (void)again.gotoRec64(7); (void)again.readCurrent();
                check(again.get(1).rfind("Person 7", 0) == 0, "and what was not committed was not written");
            }
        }
        // A view (a report): its SELECT runs at every read, so it follows the
        // table; the application's record pointer and area stay where they were.
        {
            auto& a = eng.area(0);
            auto v = data.view("v_Last", "SELECT p.NUMBER, p.NAME FROM PEOPLE p WHERE p.NUMBER > 203 ORDER BY p.NUMBER DESC", "PEOPLE", 0);
            check(v != nullptr, "the app can run a view");
            if (v) {
                (void)a.gotoRec64(9); (void)a.readCurrent();
                const auto second_name = [&] {
                    const auto rows = v->page(100);
                    std::string s = rows.size() == 2 && rows[1].values.size() == 2 ? rows[1].values[1] : "?";
                    return s.erase(s.find_last_not_of(' ') + 1);
                };
                check(second_name() == "Person 204" && v->page(1).size() == 1, "a view gives its rows, up to the row limit");
                check(a.recno() == 9 && eng.currentArea() == 0, "reading a view leaves the record and area where they were");
                (void)a.gotoRec64(204); (void)a.readCurrent();
                check(a.set(1, "Renamed") && a.writeCurrent(), "fixture: record 204 renamed");
                check(second_name() == "Renamed", "read again, the view shows the change");
                check(v->status(2).find("LIVE  [v_Last]  row 2 / 2") == 0, "the status bar says it is live: " + v->status(2));
                std::string value; char type = 0;
                check(v->field_text("name", value, type) && value == "Renamed", "a field of the selected row reads by name");
            }
            {   // a list that follows another one: FIELD = value, and nothing else
                auto some = data.view("v_Some", "SELECT p.NUMBER, p.NAME FROM PEOPLE p WHERE p.NUMBER > 200", "PEOPLE", 0);
                some->set_filter("NUMBER = 203");
                const auto one = some->page(10);
                std::string got = one.size() == 1 && one[0].values.size() == 2 ? one[0].values[1] : "?";
                check(got.erase(got.find_last_not_of(' ') + 1) == "Person 203", "a view follows a row by FIELD = value: " + got);
                some->set_filter("NUMBER = 7");
                check(some->page(10).empty() && some->status(0).find("no rows") != std::string::npos, "none of its rows: said as no rows");
                some->set_filter("NOPE = 7");
                check(some->page(10).empty() && some->status(0).find("no column NOPE") != std::string::npos, "a column the view has not: said");
                some->set_filter("NUMBER > 7");
                check(some->page(10).empty() && some->status(0).find("only FIELD = value") != std::string::npos, "any other filter is refused");
            }
            auto bad = data.view("v_Bad", "SELECT NOPE FROM PEOPLE", "PEOPLE", 0);
            const bool none = bad && bad->page(10).empty();
            const std::string why = bad ? bad->status(0) : "";
            check(none && why.find("NOPE") != std::string::npos, "a view that cannot run shows no rows and says why: " + why);
        }
        // since_read(): may a list keep its rows. The other program is a second
        // open of the file, which stays open, as a CLI does: the header's write
        // generation moves only at its first write.
        {
            using Since = uidef::data::Cursor::Since;
            xbase::DbArea other; other.open(table.string());
            const auto writes = [&](std::uint64_t rn, const std::string& name) {
                return other.gotoRec64(rn) && other.readCurrent() && other.set(1, name) && other.writeCurrent(); };
            auto list = data.cursor("PEOPLE.*", 0, "PEOPLE");
            list->set_filter("NUMBER < 6");
            auto report = data.view("v_Some", "SELECT p.NAME FROM PEOPLE p WHERE p.NUMBER < 6", "PEOPLE", 0);
            check(list->since_read() == Since::Unknown && report->since_read() == Since::Unknown, "nothing read yet: read");
            const auto name1 = [&] {
                const auto rows = list->page(10);
                std::string s = rows.empty() ? "?" : rows[0].values[0];
                return s.erase(s.find_last_not_of(' ') + 1);
            };
            (void)list->page(10); (void)report->page(10);
            check(list->since_read() == Since::Same && report->since_read() == Since::Same, "nothing written: the rows are kept");
            check(writes(1, "First") && list->since_read() == Since::Changed && report->since_read() == Since::Changed,
                  "another program wrote a row: read again");
            check(name1() == "First" && list->since_read() == Since::Same, "and then the new value shows");
            (void)report->page(10);
            const auto generation = other.writeGeneration();
            check(writes(1, "Second") && other.writeGeneration() == generation && list->since_read() == Since::Changed &&
                  report->since_read() == Since::Changed && name1() == "Second",
                  "so is its second write, which the header does not count");
            {
                auto all = data.cursor("PEOPLE.*", 0, "PEOPLE");
                (void)all->page(1000);
                check(other.appendBlank() && other.set(1, "New") && other.set(2, "900") && other.writeCurrent() &&
                      all->since_read() == Since::Changed, "another program's new row is a change");
            }
            check(writes(200, "Far off") && list->since_read() == Since::Changed, "a row the filter hides counts too");
            (void)list->page(10);
            cli::Settings::instance().deleted_on = !cli::Settings::deletedOn();
            check(list->since_read() == Since::Changed, "SET DELETED changes what is shown");
            cli::Settings::instance().deleted_on = !cli::Settings::deletedOn();
            check(list->since_read() == Since::Same, "and back");
            list->set_filter("NUMBER < 7");
            check(list->since_read() != Since::Same, "another filter: other rows");
            list->set_filter("UPPER(NAME) = 'X'"); (void)list->page(10);
            check(list->since_read() == Since::Unknown, "a filter that calls a function: it cannot tell");
            list->set_filter("NUMBER < 6");
            list->set_order_ordered(); (void)list->page(10);
            check(list->since_read() == Since::Unknown, "nor by an index's order");
            list->set_order_physical(); (void)list->page(10);
#ifdef UIDEF_HOST_IN_TREE
            const auto f = data.edit_begin(0, 2, "NAME");
            check(data.edit_stage(0, f, "Staged").empty() && list->since_read() == Since::Unknown, "a change is staged: it cannot tell");
            (void)list->page(10);
            check(data.edit_finish(0, false).rfind("Rolled back", 0) == 0 && list->since_read() == Since::Unknown,
                  "rows read with it staged are read again after Roll back");
#endif
            check(uidef::data::provider().cursor("NAME", 0, "PEOPLE")->since_read() == Since::Unknown, "a bare field name: it cannot tell");
        }
        eng.area(0).close();
        shell_bind_engine(nullptr);
    }
    std::error_code ec;
    fs::remove_all(base, ec);
    std::printf("%s uidef_data_local_test (%d failure(s))\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
