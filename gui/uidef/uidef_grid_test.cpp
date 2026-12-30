// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: proof of the shared grid runtime's run-time binding (DQ-0128)
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_grid_test.cpp -- uidef::grid::bind / rebind over a fake
// provider (no engine): the grid reads only through Provider and Cursor, a
// rebind drops the old cursor, clears the columns and reads DESCRIBE for the
// new area (R146), and the status bar follows the new cursor.
//
// Needs a display (wx creates real windows). Without one it exits 77, which
// ctest reports as skipped.
#include "uidef_grid.hpp"
#include "uidef_paint.hpp"

#include <wx/wx.h>
#include <wx/listctrl.h>
#include <wx/notebook.h>

#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace {

int g_fail = 0;
void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_fail;
}

int g_alive = 0;               // cursors not yet destroyed
std::map<int, int> g_describes; // DESCRIBE calls per slot

// One table per slot: slot 1 = CUSTOMER (ID, NAME), slot 2 = ITEM (SKU, DESC,
// PRICE), 3 rows each; slot 3 = LOG (N), 10 rows, with states and a current
// record (DQ-0134).
struct FakeCursor : uidef::data::Cursor {
    int slot_;
    std::uint64_t at = 1;
    explicit FakeCursor(int s) : slot_(s) { ++g_alive; }
    ~FakeCursor() override { --g_alive; }
    int slot() const override { return slot_; }
    void set_order_physical() override {}
    void set_order_ordered() override {}
    void set_filter(const std::string&) override {}
    void focus() override {}
    int pages = 0;
    Since since = Since::Unknown;   // what since_read() answers until the next read
    Since since_read() override { return since; }
    std::vector<dottalk::TupleRow> page(std::size_t max_rows) override {
        ++pages;
        if (since == Since::Changed) since = Since::Same;
        const std::vector<std::string> f = slot_ == 1
            ? std::vector<std::string>{"ID", "NAME"}
            : slot_ == 2 ? std::vector<std::string>{"SKU", "DESC", "PRICE"}
                         : std::vector<std::string>{"N"};
        std::vector<dottalk::TupleRow> out;
        const std::size_t n = slot_ == 3 ? 10 : 3;
        for (std::size_t r = 1; r <= n && r <= max_rows; ++r) {
            dottalk::TupleRow t;
            for (const auto& n : f) {
                dottalk::TupleColumn c;
                c.name = n; c.area_slot = slot_; c.field = n;
                t.columns.push_back(c);
                t.values.push_back(n + std::to_string(r));
            }
            dottalk::TupleFragment fr;
            fr.area_slot = slot_; fr.recno = static_cast<std::int64_t>(r);
            t.fragments.push_back(fr);
            out.push_back(t);
        }
        return out;
    }
    std::string status(std::uint64_t recno) override {
        if (recno) at = recno;
        return "slot " + std::to_string(slot_) + " rec " + std::to_string(at);
    }
    bool field_text(const std::string&, std::string& v, char& t) override { v = "1"; t = 'N'; return true; }
    int states_calls = 0;
    std::vector<RowState> states(const std::vector<std::uint64_t>& recs) override {
        ++states_calls;
        std::vector<RowState> out;
        for (auto r : recs)
            out.push_back(r == 6 ? RowState::Buffered : r == 7 ? RowState::DeletePending
                        : r == 8 ? RowState::Deleted : RowState::Current);
        return out;
    }
    std::uint64_t current_record() override { return slot_ == 3 ? 5 : 0; }
};

struct FakeProvider : uidef::data::Provider {
    void attach(const std::vector<uidef::data::Relation>&, const std::string&) override {}
    std::unique_ptr<uidef::data::Cursor> cursor(const std::string&, int slot, const std::string&) override {
        return std::make_unique<FakeCursor>(slot);
    }
    void home() override {}
    std::vector<cli::fielddisp::FieldDescription> describe(int slot) override {
        ++g_describes[slot];
        std::vector<cli::fielddisp::FieldDescription> d;
        auto add = [&](const char* n, const char* cap) {
            cli::fielddisp::FieldDescription x; x.name = n; x.caption = cap; x.display_width = 8;
            d.push_back(x);
        };
        if (slot == 1) { add("ID", "Customer ID"); add("NAME", "Customer"); }
        else { add("SKU", "Item SKU"); add("DESC", "Description"); add("PRICE", "Unit price"); }
        return d;
    }
    uidef::data::EditField edit_begin(int, std::uint64_t, const std::string&) override { return {}; }
    std::string edit_stage(int, const uidef::data::EditField&, const std::string&) override { return {}; }
    std::string edit_finish(int, bool) override { return {}; }
    uidef::data::EditField row_delete_begin(int, std::uint64_t) override { return {}; }
    std::string row_delete(int, const uidef::data::EditField&) override { return {}; }
    uidef::data::NewRow row_add_begin(int) override { return {}; }
    std::string row_add(int, const std::vector<std::pair<std::string, std::string>>&, std::string&) override { return {}; }
    std::uint64_t row_of_key(int, const std::string&) override { return 0; }
    int match_count(const std::string&) override { return 0; }
    std::vector<std::string> tree_lines(int) override { return {}; }
    void detach() override {}
    void close_all() override {}
    void shutdown() override {}
};

std::string heading(wxListCtrl* g, int c) {
    wxListItem li; li.SetMask(wxLIST_MASK_TEXT);
    g->GetColumn(c, li);
    return std::string(li.GetText().utf8_str());
}

} // namespace

int main(int argc, char** argv) {
#ifndef _WIN32
    if (!std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY")) {
        std::printf("SKIP no display\n");
        return 77;
    }
#endif
    wxApp::SetInstance(new wxApp());
    if (!wxEntryStart(argc, argv) || !wxTheApp->CallOnInit()) {
        std::printf("SKIP wx could not start\n");
        return 77;
    }
    {
        FakeProvider data;
        auto* frame = new wxFrame(nullptr, wxID_ANY, "uidef_grid_test");
        frame->CreateStatusBar();
        auto* grid = new wxListCtrl(frame, wxID_ANY, wxDefaultPosition, wxSize(400, 200),
                                    wxLC_REPORT | wxLC_SINGLE_SEL);
        frame->Show();

        // bind: the grid owns the cursor and reads it through the provider.
        uidef::grid::Cursor& a = uidef::grid::bind(grid, data.cursor("", 1, ""), 20, data);
        uidef::grid::status_follow(frame);
        check(a.slot() == 1, "bind returns the slot-1 cursor");
        check(g_alive == 1, "one cursor alive after bind");
        check(grid->GetColumnCount() == 2 && grid->GetItemCount() == 3, "bound grid shows 2 columns, 3 rows");
        check(heading(grid, 0) == "Customer ID" && heading(grid, 1) == "Customer",
              "headings are the DESCRIBE captions of slot 1");
        check(g_describes[1] == 1, "DESCRIBE read once for slot 1");
        check(std::string(frame->GetStatusBar()->GetStatusText().utf8_str()) == "slot 1 rec 1",
              "status bar shows the bound cursor");

        // rebind: old cursor dropped, columns re-derived from the new area.
        uidef::grid::Cursor& b = uidef::grid::rebind(grid, data.cursor("", 2, ""));
        check(b.slot() == 2, "rebind returns the slot-2 cursor");
        check(g_alive == 1, "the old cursor was dropped (one alive)");
        check(grid->GetColumnCount() == 3 && grid->GetItemCount() == 3, "rebound grid shows 3 columns, 3 rows");
        check(heading(grid, 0) == "Item SKU" && heading(grid, 2) == "Unit price",
              "headings are the DESCRIBE captions of slot 2 (R146)");
        check(g_describes[2] == 1, "DESCRIBE read for slot 2");
        check(grid->GetItemData(1) == 2, "row 2 carries record number 2");

        // The status bar follows the new cursor on a row click.
        grid->SetItemState(1, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
        wxListEvent ev(wxEVT_LIST_ITEM_SELECTED, grid->GetId());
        ev.SetEventObject(grid);
        ev.m_itemIndex = 1;
        grid->GetEventHandler()->ProcessEvent(ev);
        check(std::string(frame->GetStatusBar()->GetStatusText().utf8_str()) == "slot 2 rec 2",
              "a row click reports the NEW cursor and its record");

        // Row colors: every second row banded, the selected row bold.
        const auto bold = [&](long r) { const wxFont f = grid->GetItemFont(r); return f.IsOk() && f.GetWeight() >= wxFONTWEIGHT_BOLD; };
        const auto idle = [&] { wxIdleEvent e; e.SetEventObject(grid); grid->GetEventHandler()->ProcessEvent(e); };
        const wxColour band = uidef::grid::band_colour(), ground = wxSystemSettings::GetColour(wxSYS_COLOUR_LISTBOX);
        check(grid->GetItemBackgroundColour(1) == band && grid->GetItemBackgroundColour(0) != band &&
              grid->GetItemBackgroundColour(2) != band, "rows alternate: the second is banded, its neighbors are not");
        check(std::abs(band.Red() - ground.Red()) >= 24 && uidef::grid::locked_colour() != band,
              "the band stands off the list's own color, and is not a locked box's");
        idle();
        check(bold(1) && !bold(0), "the selected row is bold");
        grid->SetItemState(1, 0, wxLIST_STATE_SELECTED);
        grid->SetItemState(2, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
        idle();
        check(bold(2) && !bold(1), "and only that one, when the selection moves");

        // The same with a theme (HOUSE_Themes): its colors, its stripe, and none again.
        uidef::theme::Theme theme;
        theme.id = "TEST";
        theme.stripe = 2;
        for (const char* part : {"Paper", "Header", "Stripe", "Tab", "Selected", "Selected_Text", "Background", "Text",
                                 "Soft_Text", "Border", "Grid_Line", "Button", "Button_Text"})
            for (const char* end : {"_Light", "_Dark"}) theme.colors[std::string(part) + end] = "#010203";
        theme.colors["Paper_Light"] = theme.colors["Paper_Dark"] = "#fff0e0";
        theme.colors["Stripe_Light"] = theme.colors["Stripe_Dark"] = "#ffcc99";
        theme.colors["Button_Light"] = theme.colors["Button_Dark"] = "#334455";
        auto* typed = new wxTextCtrl(frame, wxID_ANY);
        auto* locked = new wxTextCtrl(frame, wxID_ANY);
        auto* button = new wxButton(frame, wxID_ANY, "Go");
        uidef::paint::use(theme);
        locked->SetBackgroundColour(uidef::grid::locked_colour());
        uidef::paint::apply(frame);
        const wxColour paper(255, 240, 224), stripe(255, 204, 153);
        check(grid->GetBackgroundColour() == paper && typed->GetBackgroundColour() == paper &&
              button->GetBackgroundColour() == wxColour(0x33, 0x44, 0x55), "a theme colors a list, a box and a button");
        button->Disable();
        wxIdleEvent quiet;
        quiet.SetEventObject(button);
        button->GetEventHandler()->ProcessEvent(quiet);
        check(button->GetBackgroundColour() == uidef::grid::locked_colour(), "a button that cannot be pressed looks like one");
        check(locked->GetBackgroundColour() == uidef::grid::locked_colour() && uidef::grid::locked_colour() != paper,
              "a box that cannot be typed in keeps its own");
        uidef::grid::rebind(grid, data.cursor("", 2, ""));
        check(grid->GetItemBackgroundColour(1) != stripe && grid->GetItemBackgroundColour(2) == stripe,
              "a stripe is as many rows wide as the theme says");
        uidef::paint::use({});
        check(uidef::grid::band_colour() == band, "no theme: the house's own colors");
        for (wxWindow* w : {static_cast<wxWindow*>(typed), static_cast<wxWindow*>(locked), static_cast<wxWindow*>(button)}) w->Destroy();

        // Rebinding back to slot 1 shrinks the columns again.
        uidef::grid::rebind(grid, data.cursor("", 1, ""));
        check(grid->GetColumnCount() == 2 && heading(grid, 1) == "Customer",
              "rebind back to slot 1 shows its 2 columns");

        // A hidden grid is remembered and read when it shows.
        grid->Hide();
        uidef::grid::rebind(grid, data.cursor("", 2, ""));
        check(grid->GetItemCount() == 0, "a hidden grid is not read");
        grid->Show();
        check(uidef::grid::fill_if_pending(grid) && grid->GetItemCount() == 3,
              "it is read with the new cursor when it shows");

        // DQ-0134: paging, Record/State columns, keep the current record.
        grid->Show();
        uidef::grid::Options opts;
        opts.record_column = true;
        opts.state_column = true;
        opts.keep_current = true;
        auto* log_grid = new wxListCtrl(frame, wxID_ANY, wxDefaultPosition, wxSize(400, 200),
                                        wxLC_REPORT | wxLC_SINGLE_SEL);
        auto& lg = uidef::grid::bind(log_grid, data.cursor("", 3, ""), 4, data, opts);
        auto* fc = dynamic_cast<FakeCursor*>(&lg);
        check(log_grid->GetColumnCount() == 3 && heading(log_grid, 0) == "Record" &&
              heading(log_grid, 1) == "State" && heading(log_grid, 2) == "N",
              "Record and State lead, then the table's columns");
        check(log_grid->GetItemCount() == 4 && log_grid->GetItemText(0, 0) == "1" &&
              log_grid->GetItemText(3, 2) == "N4", "first page: records 1..4");
        check(fc && fc->states_calls == 1, "one states() call per page");
        check(uidef::grid::page_to(log_grid, 4) == 4 && log_grid->GetItemText(0, 0) == "5" &&
              uidef::grid::skip_of(log_grid) == 4, "page_to(4): records 5..8");
        check(log_grid->GetItemText(1, 1) == "Buffered" && log_grid->GetItemText(2, 1) == "Delete pending" &&
              log_grid->GetItemText(3, 1) == "Deleted" && log_grid->GetItemText(0, 1) == "Current",
              "State column: Current (the current record 5), Buffered, Delete pending, Deleted");
        check(log_grid->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED) == 0,
              "keep_current selects record 5 on its page");
        check(uidef::grid::page_to(log_grid, 8) == 2 && log_grid->GetItemText(1, 0) == "10",
              "last page: records 9..10");
        check(log_grid->GetItemText(0, 1).empty() && log_grid->GetItemText(1, 1).empty(),
              "a plain row that is not the current record has a blank State");
        uidef::grid::Options plain;
        uidef::grid::set_options(log_grid, plain);
        check(log_grid->GetColumnCount() == 1 && heading(log_grid, 0) == "N" &&
              log_grid->GetItemText(0, 0) == "N9", "set_options off: table columns only, same page");
        uidef::grid::rebind(log_grid, data.cursor("", 3, ""));
        check(uidef::grid::skip_of(log_grid) == 0 && log_grid->GetItemText(0, 0) == "N1",
              "rebind starts on the first page");

        // A report: read again when its tab shows and when its window is
        // activated; a plain grid is not.
        {
            auto* book = new wxNotebook(frame, wxID_ANY, wxDefaultPosition, wxSize(400, 200));
            auto list = [&](const char* tab) {
                auto* page = new wxPanel(book);
                auto* g = new wxListCtrl(page, wxID_ANY, wxDefaultPosition, wxSize(300, 100), wxLC_REPORT | wxLC_SINGLE_SEL);
                book->AddPage(page, tab);
                return g;
            };
            wxListCtrl* other = list("Table");
            wxListCtrl* report = list("Report");
            auto& oc = dynamic_cast<FakeCursor&>(uidef::grid::bind(other, data.cursor("", 1, ""), 20, data));
            auto& rc = dynamic_cast<FakeCursor&>(uidef::grid::bind(report, data.cursor("", 2, ""), 20, data));
            uidef::grid::reread_on_show(report);
            uidef::grid::fill_start(frame);
            const auto settle = [&] { wxTheApp->ProcessPendingEvents(); };
            const auto wake = [&] {
                wxActivateEvent e(wxEVT_ACTIVATE, true, frame->GetId());
                e.SetEventObject(frame);
                frame->GetEventHandler()->ProcessEvent(e);
                settle();
            };
            settle();
            check(rc.pages == 0 && oc.pages == 1, "a report on a tab not shown is not read");
            book->SetSelection(1); settle();
            check(rc.pages == 1 && report->GetItemCount() == 3, "it is read once when its tab shows");
            report->SetItemState(2, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
            wake();
            check(rc.pages == 2 && report->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED) == 2,
                  "and again when its window is activated, with the same row selected");
            book->SetSelection(0); settle(); wake();
            check(rc.pages == 2 && oc.pages == 1, "not while another tab shows, and the plain grid is not read again");
            book->SetSelection(1); settle();
            check(rc.pages == 3, "and again when its tab comes back");
        }

        // A tab that comes back: a list whose rows are as they were keeps them,
        // with the row picked, and the others are read.
        uidef::grid::clear();
        {
            using Since = uidef::data::Cursor::Since;
            auto* window = new wxFrame(nullptr, wxID_ANY, "back", wxDefaultPosition, wxSize(500, 300));
            window->CreateStatusBar();
            auto* book = new wxNotebook(window, wxID_ANY);
            auto* page = new wxPanel(book);
            auto* sizer = new wxBoxSizer(wxVERTICAL);
            const auto list = [&](wxWindow* in) {
                auto* g = new wxListCtrl(in, wxID_ANY, wxDefaultPosition, wxSize(300, 80), wxLC_REPORT | wxLC_SINGLE_SEL);
                if (in == page) sizer->Add(g, 1, wxEXPAND);
                return g;
            };
            wxListCtrl* master = list(page);
            wxListCtrl* detail = list(page);
            page->SetSizer(sizer);
            wxListCtrl* report = list(book);
            book->AddPage(page, "Area");
            book->AddPage(report, "Report");
            const auto open = [&](wxListCtrl* g, int slot) -> FakeCursor& {
                return dynamic_cast<FakeCursor&>(uidef::grid::bind(g, data.cursor("", slot, ""), 20, data)); };
            FakeCursor& m = open(master, 1);
            FakeCursor& d = open(detail, 2);
            FakeCursor& r = open(report, 1);
            uidef::grid::reread_on_show(report);
            uidef::grid::edit_wire(master, m, 1, 20, nullptr, nullptr, nullptr, nullptr, data);
            uidef::grid::add_drill(master, detail, m, d, "ID", 20);
            uidef::grid::status_follow(window);
            window->Show();
            uidef::grid::fill_start(window);
            const auto settle = [&] { wxTheApp->Yield(); };
            settle();
            book->SetSelection(1); settle();
            book->SetSelection(0); settle();
            master->SetItemState(1, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED); settle();
            // Away and back, with what the three cursors say; the reads of master, detail and report.
            const auto back = [&](Since sm, Since sd, Since sr) {
                m.since = sm; d.since = sd; r.since = sr;
                const int m0 = m.pages, d0 = d.pages, r0 = r.pages;
                book->SetSelection(1); settle();
                book->SetSelection(0); settle();
                const bool kept = master->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED) == 1 && master->GetItemCount() == 3;
                return std::to_string(m.pages - m0) + " " + std::to_string(d.pages - d0) + " " + std::to_string(r.pages - r0) + (kept ? "" : " lost");
            };
            const auto U = Since::Unknown, S = Since::Same, C = Since::Changed;
            const auto is = [&](const std::string& got, const char* want, const char* what) {
                check(got == want, what);
                if (got != want) std::printf("  reads: %s, not %s\n", got.c_str(), want);
            };
            is(back(S, S, S), "0 0 0", "nothing changed: no list is read, and the picked row stays");
            is(back(U, U, U), "1 1 1", "cursors that cannot tell: each is read once, as before");
            is(back(S, C, S), "0 1 0", "only the detail's table changed: only it is read");
            is(back(S, U, S), "0 1 0", "a detail that cannot tell is read though its master is not");
            is(back(C, S, C), "1 1 1", "the master's table changed: it is read, and its detail follows");
            is(back(S, S, S), "0 0 0", "and after that nothing");
            uidef::grid::clear();
            window->Destroy();
        }

        // A page made the first time it is shown: the one on screen before the
        // window opens, the others with their tabs, dressed by the host, and
        // each once.
        uidef::grid::clear();
        {
            auto* window = new wxFrame(nullptr, wxID_ANY, "later", wxDefaultPosition, wxSize(500, 300));
            window->CreateStatusBar();
            auto* book = new wxNotebook(window, wxID_ANY);
            struct Made { int times = 0; wxListCtrl* master = nullptr; wxListCtrl* detail = nullptr; };
            static Made made[3];
            static std::vector<std::unique_ptr<uidef::data::Cursor>> cursors;
            static int dressed = 0;
            uidef::grid::set_host({"Test", nullptr, [](wxWindow*, const std::function<void()>& make) { ++dressed; make(); }});
            for (int p = 0; p < 3; ++p) {
                auto* page = new wxPanel(book);
                uidef::grid::later(page, [page, p, &data] {
                    auto* sizer = new wxBoxSizer(wxVERTICAL);
                    const auto list = [&](int slot) {
                        auto* g = new wxListCtrl(page, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
                        cursors.push_back(data.cursor("", slot, ""));
                        uidef::grid::fill(g, *cursors.back(), 20, data);
                        uidef::grid::bind_status(g, *cursors.back(), slot);
                        sizer->Add(g, 1, wxEXPAND);
                        return g;
                    };
                    ++made[p].times;
                    made[p].master = list(1);
                    auto& master = *cursors.back();
                    made[p].detail = list(2);
                    uidef::grid::add_drill(made[p].master, made[p].detail, master, *cursors.back(), "ID", 20);
                    page->SetSizer(sizer);
                });
                book->AddPage(page, wxString::Format("Page %d", p));
            }
            const auto settle = [&] { wxTheApp->ProcessPendingEvents(); };
            const auto pages = [](std::size_t c) { return dynamic_cast<FakeCursor&>(*cursors.at(c)).pages; };
            uidef::grid::make_shown(window);
            uidef::grid::status_follow(window);
            check(made[0].times == 1 && made[1].times == 0 && made[2].times == 0, "only the page on screen is made at the start");
            window->Show();
            uidef::grid::fill_start(window);
            wxTheApp->Yield();
            check(dressed == 0 && made[0].master->GetItemCount() == 3, "the host dresses the window itself, and its list is read");
            book->SetSelection(1); settle();
            check(made[1].times == 1 && made[2].times == 0 && dressed == 1, "a page is made and dressed when its tab is shown");
            wxTheApp->Yield();   // GTK gives a page its size in its own time
            check(made[1].master->GetItemCount() == 3 && made[1].detail->GetItemCount() == 3 && made[1].detail->GetSize().x > 100,
                  "its lists are read and have their place");
            check(pages(2) == 1 && pages(3) == 1, "each of them once");
            made[1].master->SetItemState(2, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED); settle();
            check(pages(3) == 2 && window->GetStatusBar()->GetStatusText() == "slot 1 rec 3",
                  "a click on its first list moves the second, and the status bar follows");
            book->SetSelection(0); settle();
            book->SetSelection(1); settle();
            check(made[1].times == 1 && dressed == 1, "it is made once");
            check(uidef::grid::make_all(window) && made[2].times == 1 && !uidef::grid::make_all(window),
                  "make_all makes the rest, and only once");
            uidef::grid::clear();
            cursors.clear();
            uidef::grid::set_host({"Test"});
            window->Destroy();
        }

        uidef::grid::clear();
        check(g_alive == 0, "clear() drops the bound cursors");
        frame->Destroy();
    }
    wxEntryCleanup();
    std::printf("%s uidef_grid_test (%d failure(s))\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
