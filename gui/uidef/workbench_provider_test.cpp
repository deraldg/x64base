// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: the uidef::data seam over the Workbench session (shared-grids phase 1)
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental
//
// Shared-grids plan phase 1 (WORKBENCH_SHARED_GRIDS_PLAN_V1.md, gap G3): the
// Cascade app's data seam answers over the Workbench's own engine worker, and
// what it reads and stages agrees with the session's own TablePage.
#include "workbench_session.hpp"
#include "uidef_data_session.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include <chrono>
#include <cstdio>
#include <iostream>
#include <thread>
namespace fs = std::filesystem;
using namespace dottalk::workbench;
static void require(bool value, const std::string& why) { if (!value) throw std::runtime_error(why); }

static std::size_t col(const dottalk::TupleRow& row, const std::string& field) {
    for (std::size_t i = 0; i < row.columns.size(); ++i)
        if (row.columns[i].field == field || row.columns[i].name == field) return i;
    throw std::runtime_error("no column " + field);
}
static std::uint64_t recno(const dottalk::TupleRow& row, int slot) {
    for (const auto& f : row.fragments) if (f.area_slot == slot) return f.recno;
    return 0;
}
static std::string trim(std::string v) {
    while (!v.empty() && v.back() == ' ') v.pop_back();
    while (!v.empty() && v.front() == ' ') v.erase(0, 1);
    return v;
}

int main() {
    try {
        const auto root = fs::temp_directory_path() /
            ("workbench provider " + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        require(fs::create_directory(root), "fixture directory");
        const auto source = root / "PEOPLE.dbf";
        std::string error;
        require(xbase::dbf_create::create_dbf(source.string(), {{"NAME", 'C', 24}, {"NUMBER", 'N', 8}},
            xbase::dbf_create::Flavor::X64, error), error);
        {
            xbase::DbArea area; area.open(source.string());
            for (int n = 1; n <= 205; ++n)
                require(area.appendBlank() && area.set(1, "Person " + std::to_string(n)) &&
                        area.set(2, std::to_string(n)) && area.writeCurrent(), "row fixture");
        }

        WorkbenchSession session;
        auto run = [&](Request request) {
            auto value = session.submit(std::move(request)).get();
            require(value.ok(), value.error + "\n" + value.transcript);
            return value;
        };
        auto command = [&](const std::string& line) { Request r; r.action = Action::Command; r.name = line; return run(r); };
        Request open; open.action = Action::OpenCopy; open.path = source; auto s = run(open);
        s = command("BROWSE");
        require(s.table.open && s.table.rows.size() == 100, "session BROWSE first page");
        const int slot = s.table.slot;
        std::string alias;
        for (const auto& a : s.areas) if (a.slot == slot) alias = a.name;
        require(!alias.empty(), "alias of the open copy");

        auto provider = uidef::data::make_session_provider(session, uidef::data::provider());

        // DESCRIBE through the seam: the same fields the session's TablePage has.
        const auto ds = provider->describe(slot);
        require(ds.size() == s.table.fields.size() && ds.size() == 2, "describe field count");

        {
            auto cur = provider->cursor(alias + ".*", slot, "");
            require(cur->slot() == slot, "cursor slot");
            auto rows = cur->page(100);
            require(rows.size() == 100, "seam first page: " + std::to_string(rows.size()));
            require(recno(rows.front(), slot) == 1 && recno(rows.back(), slot) == 100, "seam page recnos");
            const auto name = col(rows.front(), "NAME");
            for (std::size_t i = 0; i < rows.size(); ++i)
                require(trim(rows[i].values[name]) == trim(s.table.rows[i].values[0]),
                        "seam and TablePage agree on row " + std::to_string(i + 1));

            // Matches past the first page's scan window (the gap this test found,
            // fixed by DQ-0129 / PR 509): the seam agrees with the session's page.
            cur->set_filter("NUMBER > 200");
            rows = cur->page(100);
            require(rows.size() == 5 && recno(rows.front(), slot) == 201 && recno(rows.back(), slot) == 205,
                    "seam filter past the first window: " + std::to_string(rows.size()) + " rows");
            cur->set_filter("NUMBER < 6");
            rows = cur->page(100);
            require(rows.size() == 5 && recno(rows.back(), slot) == 5, "seam filter in the first window");
            cur->set_filter("");

            // A grid read leaves the user's record pointer where it was.
            command("GO 7");
            (void)cur->page(100); (void)cur->page_from(100, 100);
            require(command("BROWSE").table.current_record == 7, "page read keeps the record pointer");
            command("GO BOTTOM"); command("SKIP");
            (void)cur->page(100);
            require(command("? EOF()").transcript.find(".T.") != std::string::npos, "page read keeps EOF");
            command("GO 1");

            // DQ-0134 paging through the seam: the session's second page.
            rows = cur->page_from(100, 100);
            require(rows.size() == 100 && recno(rows.front(), slot) == 101 && recno(rows.back(), slot) == 200,
                    "page_from(100, 100)");
            rows = cur->page_from(200, 100);
            require(rows.size() == 5 && recno(rows.back(), slot) == 205, "last partial page");

            (void)cur->status(7);
            std::string v; char t = ' ';
            require(cur->field_text("NAME", v, t) && v == "Person 7" && t == 'C', "field_text on record 7");
            require(!cur->field_text("NOPE", v, t), "unknown field refused");

            // A call made ON the worker runs directly (no self-deadlock).
            std::size_t inner = 0;
            session.on_engine([&] { inner = provider->describe(slot).size(); }).get();
            require(inner == 2, "seam call from the worker");
        }

        {
            // The default form's table (DESCRIBE step D5) through the seam: the
            // area the session already has answers, and stays open.
            command("SET PATH DBF " + root.string());
            const auto names = provider->tables();
            require(names.size() == 1 && names[0] == "PEOPLE", "tables() through the seam");
            const auto t = provider->open_table("people");
            require(t.error.empty() && t.slot == slot, "open_table answers with the session's area: " + t.error);
            provider->close_table(t.slot);
            require(command("BROWSE").table.open, "close_table leaves the session's area open");
            require(!provider->open_table("NOPE").error.empty(), "a table that is not there is refused");
        }

        // Staged edit through the seam = the Workbench's own write path: the
        // session sees it pending, rollback clears it, commit writes it.
        auto f = provider->edit_begin(slot, 7, "NAME");
        require(f.error.empty() && f.editable && f.text == "Person 7", "edit_begin: " + f.error + f.reason);
        require(provider->edit_stage(slot, f, "Staged name").empty(), "edit_stage");
        s = command("BROWSE");
        require(s.table.rows[6].pending && s.table.rows[6].values[0] == "Staged name", "session sees staged edit");
        {
            auto cur = provider->cursor(alias + ".*", slot, "");
            const auto st = cur->states({6, 7});
            require(st.size() == 2 && st[1] == uidef::data::Cursor::RowState::Buffered &&
                    st[0] != uidef::data::Cursor::RowState::Buffered, "row states: record 7 buffered");
            (void)cur->status(7);
            require(cur->current_record() == 7, "current_record through the seam");
        }
        (void)provider->edit_finish(slot, false);
        s = command("BROWSE");
        require(!s.table.rows[6].pending && s.table.rows[6].values[0] == "Person 7", "rollback through the seam");

        f = provider->edit_begin(slot, 8, "NAME");
        require(provider->edit_stage(slot, f, "Committed name").empty(), "edit_stage 2");
        (void)provider->edit_finish(slot, true);
        s = command("BROWSE");
        require(!s.table.rows[7].pending && s.table.rows[7].values[0] == "Committed name", "commit through the seam");

        // Delete is staged in the TABLE buffer, then rolled back.
        auto d = provider->row_delete_begin(slot, 9);
        require(d.error.empty() && d.reason.empty() && d.editable, "row_delete_begin: " + d.error + d.reason);
        require(provider->row_delete(slot, d).empty(), "row_delete staged");
        (void)provider->edit_finish(slot, false);
        s = command("BROWSE");
        require(s.table.rows[8].recno == 9 && !s.table.rows[8].deleted, "staged delete rolled back");

        // The session owns lifetime: these do nothing, and the session still works.
        provider->detach(); provider->close_all(); provider->shutdown();
        require(command("BROWSE").table.open, "session still open after provider shutdown");

        // A cursor that outlives the session is released without touching the engine.
        auto late = provider->cursor(alias + ".*", slot, "");
        session.shutdown();
        late.reset();
        provider.reset();

        std::error_code ec; fs::remove_all(root, ec);
        std::fprintf(stderr, "uidef_provider_test: PASS\n");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "uidef_provider_test: FAIL: %s\n", e.what());
        return 1;
    }
}
