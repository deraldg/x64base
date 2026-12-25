// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: proof of the default form over a fake provider: layout from DESCRIBE, record under the grid, paging, close (AIF-201 D5)
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental

// gui/uidef/uidef_form_test.cpp -- uidef::form::open for a table no document
// describes. No engine: the form is made from describe() and page_from() alone,
// which is the claim; editing goes through the seam's edit calls and no others. Needs a display; exits 77 (skipped) without one.
#include "uidef_form.hpp"
#include "uidef_data.hpp"
#include "uidef_grid.hpp"

#include <wx/wx.h>
#include <wx/listctrl.h>
#include <wx/modalhook.h>

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <string>
#include <vector>

// wx_host.cpp's text size: here, every window's letters grow by g_larger points.
int g_larger = 0;
void enlarge(wxWindow* w, int by) {
    wxFont f = w->GetFont();
    f.SetPointSize(f.GetPointSize() + by);
    for (wxWindow* c : w->GetChildren()) enlarge(c, by);
    w->SetFont(f);
    w->InvalidateBestSize();
}
extern "C" void uidef_host_dress(wxWindow* w) { if (g_larger) enlarge(w, g_larger); }

namespace {

int g_fail = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++g_fail;
}

int g_alive = 0, g_closed = 0;
std::size_t g_reach = 0;
std::map<std::string, std::string> g_staged, g_written;   // "record FIELD" -> value

// Slot 7 = PARTS, `rows` rows: PART_ID, PRICE (a picture), NOTES (memo),
// SECRET (hidden). Slot 8 = EMPTY, the same fields and no rows.
struct FakeCursor : uidef::data::Cursor {
    int slot_; std::size_t rows_;
    FakeCursor(int s, std::size_t n) : slot_(s), rows_(n) { ++g_alive; }
    ~FakeCursor() override { --g_alive; }
    int slot() const override { return slot_; }
    void set_order_physical() override {}
    void set_order_ordered() override {}
    void set_filter(const std::string&) override {}
    void focus() override {}
    std::vector<dottalk::TupleRow> page(std::size_t max_rows) override {
        std::vector<dottalk::TupleRow> out;
        for (std::size_t r = 1; r <= rows_ && r <= max_rows; ++r) {
            dottalk::TupleRow t;
            const std::string n = std::to_string(r);
            const std::pair<const char*, std::string> cells[] = {
                {"PART_ID", n}, {"PRICE", r == 2 ? "" : "1234.5"}, {"NOTES", "line one\nline two of " + n}, {"SECRET", "x"}, {"MADE", "20260406"}};
            for (const auto& [f, v] : cells) {
                dottalk::TupleColumn c; c.name = f; c.field = f; c.area_slot = slot_;
                t.columns.push_back(c);
                const std::string at = n + " " + f;
                t.values.push_back(g_staged.count(at) ? g_staged[at] : g_written.count(at) ? g_written[at] : v);
            }
            dottalk::TupleFragment fr; fr.area_slot = slot_; fr.recno = static_cast<std::int64_t>(r);
            t.fragments.push_back(fr);
            out.push_back(t);
        }
        return out;
    }
    std::string status(std::uint64_t) override { return "why there is nothing"; }
    bool field_text(const std::string&, std::string&, char&) override { return false; }
    std::size_t reach() const override { return g_reach; }
};

struct FakeProvider : uidef::data::Provider {
    std::size_t rows = 450;
    std::vector<std::string> tables() override { return {"EMPTY", "PARTS"}; }
    uidef::data::OpenTable open_table(const std::string& name) override {
        uidef::data::OpenTable t;
        if (name != "PARTS" && name != "EMPTY") { t.error = "There is no table " + name + "."; return t; }
        t.table = name; t.spec = name + ".*"; t.slot = name == "PARTS" ? 7 : 8;
        return t;
    }
    void close_table(int) override { check(g_alive == 0, "the cursor went before its table was closed"); ++g_closed; }
    std::unique_ptr<uidef::data::Cursor> cursor(const std::string&, int slot, const std::string&) override {
        return std::make_unique<FakeCursor>(slot, slot == 7 ? rows : 0);
    }
    std::vector<cli::fielddisp::FieldDescription> describe(int) override {
        std::vector<cli::fielddisp::FieldDescription> d;
        auto add = [&](const char* n, const char* cap, char type, int width) -> cli::fielddisp::FieldDescription& {
            cli::fielddisp::FieldDescription x; x.name = n; x.caption = cap; x.type = type; x.display_width = width;
            d.push_back(x);
            return d.back();
        };
        add("PART_ID", "Part", 'N', 8).align = "right";
        auto& price = add("PRICE", "Unit price", 'N', 12);
        price.format = "99,999.99"; price.help = "Before tax";
        add("NOTES", "", 'M', 40);
        add("SECRET", "Secret", 'C', 4).hidden = true;
        add("MADE", "Made in the shop on", 'D', 8);
        return d;
    }
    void attach(const std::vector<uidef::data::Relation>&, const std::string&) override {}
    void home() override {}
    // PART_ID is the key. A price must not be negative.
    uidef::data::EditField edit_begin(int slot, std::uint64_t record, const std::string& field) override {
        uidef::data::EditField f;
        f.field_name = field; f.record = record; f.title = field;
        if (read_only || field == "PART_ID") { f.key = !read_only; f.reason = read_only ? "This table is read-only here." : "The key is never changed."; return f; }
        for (const auto& row : FakeCursor(slot, rows).page(static_cast<std::size_t>(record)))
            for (std::size_t c = 0; c < row.values.size(); ++c)
                if (row.columns[c].field == field) f.text = row.values[c];   // the last one is the record's
        f.editable = true;
        return f;
    }
    std::string edit_stage(int, const uidef::data::EditField& f, const std::string& value) override {
        ++stages;
        if (f.field_name == "PRICE" && !value.empty() && value[0] == '-') return "A price must not be negative.";
        g_staged[std::to_string(f.record) + " " + f.field_name] = value;
        return {};
    }
    std::string edit_finish(int, bool commit) override {
        if (commit) for (const auto& [at, v] : g_staged) g_written[at] = v;
        g_staged.clear();
        return commit ? "Committed." : "Rolled back.";
    }
    uidef::data::Staged staged(int) override { return {static_cast<int>(g_staged.size()), 0}; }
    bool read_only = false;
    int stages = 0;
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

// The first control of a type below `w` that `want` accepts.
template <class T, class F> T* find(wxWindow* w, F want) {
    if (auto* t = dynamic_cast<T*>(w); t && want(t)) return t;
    for (wxWindow* c : w->GetChildren()) if (auto* t = find<T>(c, want)) return t;
    return nullptr;
}
std::string value(wxWindow* f, const char* field) {
    auto* box = find<wxTextCtrl>(f, [&](wxTextCtrl* t) { return t->GetName() == field; });
    return box ? std::string(box->GetValue().utf8_str()) : "<no box>";
}
bool label(wxWindow* f, const wxString& text) {
    return find<wxStaticText>(f, [&](wxStaticText* t) { return t->GetLabel() == text; }) != nullptr;
}
bool said(wxWindow* f, const wxString& part) {
    return find<wxStaticText>(f, [&](wxStaticText* t) { return t->GetLabel().Contains(part); }) != nullptr;
}
wxButton* button(wxWindow* f, const wxString& text) {
    return find<wxButton>(f, [&](wxButton* b) { return b->GetLabel() == text; });
}
void press(wxButton* b) {
    wxCommandEvent e(wxEVT_BUTTON, b->GetId());
    e.SetEventObject(b);
    b->GetEventHandler()->ProcessEvent(e);
}
// Whether wx would show this button ready now (it asks each one when idle).
bool ready(wxButton* b) {
    wxUpdateUIEvent ask(b->GetId());
    ask.SetEventObject(b);
    b->GetEventHandler()->ProcessEvent(ask);
    return ask.GetSetEnabled() && ask.GetEnabled();
}
void pick_row(wxListCtrl* g, long row) {
    g->SetItemState(row, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    wxListEvent e(wxEVT_LIST_ITEM_SELECTED, g->GetId());
    e.SetEventObject(g);
    e.m_itemIndex = row;
    g->GetEventHandler()->ProcessEvent(e);
}

// Answers every dialog, so the test needs nobody: OK to a message, `answer` to
// a question. Remembers what was asked.
struct Answers : wxModalDialogHook {
    int answer = wxID_CANCEL, shown = 0;
    int Enter(wxDialog*) override { ++shown; return answer; }
};
wxTextCtrl* box(wxWindow* f, const char* field) {
    return find<wxTextCtrl>(f, [&](wxTextCtrl* t) { return t->GetName() == field; });
}
void settle_events() { for (int i = 0; i < 5; ++i) { wxTheApp->Yield(true); wxMilliSleep(10); wxTheApp->ProcessPendingEvents(); } }
bool go_to(wxTextCtrl* b) { b->SetFocus(); settle_events(); return b->HasFocus(); }

} // namespace

int main(int argc, char** argv) {
#ifndef _WIN32
    if (!std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY")) { std::printf("SKIP no display\n"); return 77; }
#endif
    wxApp::SetInstance(new wxApp());
    if (!wxEntryStart(argc, argv) || !wxTheApp->CallOnInit()) { std::printf("SKIP wx could not start\n"); return 77; }
    {
        FakeProvider data;
        auto* app = new wxFrame(nullptr, wxID_ANY, "app");
        int leaked = 0;
        app->Bind(wxEVT_LIST_ITEM_SELECTED, [&](wxListEvent&) { ++leaked; });
        app->Show();
        std::string error;

        check(!uidef::form::open(app, data, "NOPE", error) && error == "There is no table NOPE.",
              "a table that cannot be opened: no window, and the reason");

        wxFrame* form = uidef::form::open(app, data, "PARTS", error);
        check(form && error.empty() && form->GetTitle() == "PARTS", "a form opens for a table nobody designed");
        auto* grid = find<wxListCtrl>(form, [](wxListCtrl*) { return true; });
        check(grid && grid->GetItemCount() == 200 && grid->GetColumnCount() == 5, "the grid shows the first 200 rows");
        check(label(form, "Part") && label(form, "Unit price") && label(form, "NOTES"),
              "labels are the captions, or the field name where there is none");
        check(!label(form, "Secret") && value(form, "SECRET") == "<no box>", "a hidden field is not on the form");
        check(value(form, "PART_ID") == "1" && value(form, "PRICE") == " 1,234.50",
              "the first row is shown, formatted as the grid shows it: '" + value(form, "PRICE") + "'");
        check(value(form, "NOTES") == "line one\nline two of 1", "a memo is shown whole");
        auto* price = find<wxTextCtrl>(form, [](wxTextCtrl* t) { return t->GetName() == "PRICE"; });
        check(price && price->IsEditable() && price->GetToolTipText() == "Before tax", "a field can be typed in, and has its help");
        check(!box(form, "PART_ID")->IsEditable(), "the key cannot");
        check(value(form, "MADE") == "2026-04-06" && grid->GetItemText(0, 4) == "2026-04-06",
              "a date with no format of its own reads YYYY-MM-DD, in the box and in the grid");

        leaked = 0;
        pick_row(grid, 1);
        check(value(form, "PART_ID") == "2" && value(form, "PRICE").empty(), "picking a row shows it; a blank stays blank");
        check(leaked == 0, "the app's own window does not hear a pick in the form");

        auto* next = button(form, "Next rows");
        auto* previous = button(form, "Previous rows");
        check(next && previous && next->IsEnabled() && !previous->IsEnabled(), "first page: only Next");
        press(next);
        check(value(form, "PART_ID") == "201" && said(form, "Rows 201 to 400"), "Next shows rows 201 to 400");
        press(next);
        check(grid->GetItemCount() == 50 && !next->IsEnabled() && previous->IsEnabled() && said(form, "Rows 401 to 450"),
              "the last page is short and ends there");
        press(previous);
        check(value(form, "PART_ID") == "201", "Previous goes back");
        delete form;
        check(g_closed == 1 && g_alive == 0, "closing the form closes its table");

        // Editing. A box holds the stored value while the cursor is in it, and
        // leaving it stages what was typed.
        {
            Answers user;
            user.Register();
            data.rows = 3; g_closed = 0;
            form = uidef::form::open(app, data, "PARTS", error);
            grid = find<wxListCtrl>(form, [](wxListCtrl*) { return true; });
            wxTextCtrl* p = box(form, "PRICE");
            wxTextCtrl* n = box(form, "NOTES");
            settle_events();
            if (!go_to(p)) std::printf("SKIP editing: this display gives no keyboard focus\n");
            else {
                check(p->GetValue() == "1234.5", "in the box: the stored value, not the formatted one");
                check(go_to(n) && value(form, "PRICE") == " 1,234.50" && data.stages == 0, "leaving it unchanged stages nothing");
                check(!ready(button(form, "Commit edits")) && !ready(button(form, "Roll back")) &&
                      !uidef::grid::can_act(form, uidef::grid::Do::Commit) && uidef::grid::can_act(form, uidef::grid::Do::Add),
                      "with nothing changed, Commit edits and Roll back are grey");
                go_to(p); p->ChangeValue("99");
                check(ready(button(form, "Commit edits")) && ready(button(form, "Roll back")), "typing makes them ready");
                check(go_to(n) && g_staged["1 PRICE"] == "99" && g_written.empty(), "leaving a changed box stages it");
                check(value(form, "PRICE") == "    99.00" && form->GetStatusBar()->GetStatusText().Contains("1 change(s)"),
                      "the form shows it and says it is not written: '" + value(form, "PRICE") + "'");

                // A row picked while a value is still being typed.
                go_to(p); p->ChangeValue("77");
                pick_row(grid, 2); settle_events();
                check(g_staged["1 PRICE"] == "77" && value(form, "PART_ID") == "3" && !g_staged.count("3 PRICE"),
                      "a value typed for one row is staged there when another row is picked");

                // A date is typed as it is shown, and staged as it is stored.
                wxTextCtrl* made = box(form, "MADE");
                go_to(made);
                check(made->GetValue() == "2026-04-06", "in the box a date still reads YYYY-MM-DD");
                made->ChangeValue("2026-05-01");
                go_to(n);
                check(g_staged["3 MADE"] == "20260501" && value(form, "MADE") == "2026-05-01", "and goes to the table as it is stored");

                g_staged.erase("3 MADE");
                go_to(box(form, "PART_ID"));
                check(form->GetStatusBar()->GetStatusText() == "Part is made by the engine and can't be changed.",
                      "the key says so in few words, by its caption: '" + std::string(form->GetStatusBar()->GetStatusText().utf8_str()) + "'");

                // A refusal keeps the typed value in its box.
                go_to(p); p->ChangeValue("-5"); user.shown = 0;
                press(button(form, "Commit edits")); settle_events();
                check(user.shown == 1 && g_written.empty() && value(form, "PART_ID") == "3" && p->GetValue() == "-5",
                      "a refused value: the reason, no commit, and the text still there to correct");
                p->ChangeValue("5");
                press(button(form, "Commit edits")); settle_events();
                check(g_staged.empty() && g_written["1 PRICE"] == "77" && g_written["3 PRICE"] == "5",
                      "Commit edits stages what is being typed, then writes it all");
                check(!ready(button(form, "Commit edits")) && !ready(button(form, "Roll back")), "and they are grey again");

                // Closing with a change not written asks.
                go_to(n); n->ChangeValue("a\nb");
                user.answer = wxID_CANCEL;
                check(!form->Close() && g_staged["3 NOTES"] == "a\nb", "Keep open keeps the form and the change");
                user.answer = wxID_CANCEL;
                uidef::form::install_menu(app, data);
                check(!app->Close(), "the app asks too, and stays when told to");
                user.answer = wxID_NO;
                check(form->Close() && g_staged.empty() && !g_written.count("3 NOTES"), "Roll back closes and drops it");
                settle_events();
                check(g_closed == 1, "and the table is closed");
                form = nullptr;
            }
            if (form) delete form;
            data.read_only = true;
            form = uidef::form::open(app, data, "PARTS", error);
            check(!box(form, "PRICE")->IsEditable() && form->GetStatusBar()->GetStatusText().Contains("read-only here"),
                  "a table that cannot be edited says why");
            delete form;
            data.read_only = false; g_closed = 1; g_written.clear();
            app->SetMenuBar(nullptr);
            user.Unregister();
        }

        // Labels are whole at any text size: the size the form opens with, and
        // the size it is changed to while open.
        const auto labels_whole = [&] {
            for (const char* t : {"Part", "Unit price", "Made in the shop on", "NOTES"}) {
                auto* l = find<wxStaticText>(form, [&](wxStaticText* s) { return s->GetLabel() == t; });
                if (!l || l->GetSize().x < l->GetTextExtent(t).x) return false;
            }
            return true;
        };
        g_larger = 8;
        form = uidef::form::open(app, data, "PARTS", error);
        settle_events();
        check(labels_whole(), "large text: no label is cut off");
        enlarge(form, 6);
        form->SendSizeEvent();
        settle_events();
        check(labels_whole(), "larger still while the form is open: the same");
        delete form;
        g_larger = 0; g_closed = 1;

        // A table that ends exactly on a page: Next finds nothing and stays.
        data.rows = 200;
        form = uidef::form::open(app, data, "PARTS", error);
        press(button(form, "Next rows"));
        check(said(form, "Rows 1 to 200") && !button(form, "Next rows")->IsEnabled(), "no empty page after the last row");
        delete form;

        // A source that can reach only so far says so.
        data.rows = 450; g_reach = 200;
        form = uidef::form::open(app, data, "PARTS", error);
        check(!button(form, "Next rows")->IsEnabled() && said(form, "at most 200 rows"), "the reach of a source is said");
        delete form;
        g_reach = 0;

        form = uidef::form::open(app, data, "EMPTY", error);
        grid = find<wxListCtrl>(form, [](wxListCtrl*) { return true; });
        wxListItem li; li.SetMask(wxLIST_MASK_TEXT);
        check(grid->GetColumnCount() == 5 && grid->GetColumn(1, li) && li.GetText() == "Unit price" &&
              said(form, "No rows"), "an empty table still shows its headings");
        check(form->GetStatusBar()->GetStatusText() == "why there is nothing", "and why, when the source says");

        // The app's window closes with a form open.
        uidef::form::install_menu(app, data);
        check(app->GetMenuBar() && app->GetMenuBar()->FindMenu("Tables") == 0, "the Tables menu comes first");
        delete app;
        check(g_alive == 0 && g_closed == 4, "closing the app closes the forms still open");
        uidef::grid::clear();
    }
    wxEntryCleanup();
    std::printf("%s uidef_form_test (%d failure(s))\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
