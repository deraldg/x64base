// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: proof of a designed form's record over a fake provider: move, type, check, add, delete, close, layout (step 4)
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_record_test.cpp -- the calls uidef_wx.py writes for a form
// whose boxes name fields, made here by hand. No engine: every value comes from
// the fake below. Needs a display; exits 77 (skipped) without one.
#include "uidef_record.hpp"

#include <wx/wx.h>
#include <wx/modalhook.h>
#include <wx/scrolwin.h>

#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

extern "C" void uidef_host_dress(wxWindow*) {}   // wx_host.cpp's text size

namespace {

int g_fail = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++g_fail;
}

// PETS: PET_ID (the key), NAME, WEIGHT (a picture), TAME (logical).
using Row = std::map<std::string, std::string>;
std::vector<Row> g_rows;
std::map<std::pair<std::uint64_t, std::string>, std::string> g_staged;
std::map<std::uint64_t, bool> g_deletes;
int g_alive = 0, g_pages = 0;

struct FakeCursor : uidef::data::Cursor {
    FakeCursor() { ++g_alive; }
    ~FakeCursor() override { --g_alive; }
    int slot() const override { return 3; }
    void set_order_physical() override {}
    void set_order_ordered() override {}
    void set_filter(const std::string&) override {}
    void focus() override {}
    std::vector<dottalk::TupleRow> page(std::size_t max_rows) override {
        ++g_pages;
        std::vector<dottalk::TupleRow> out;
        for (std::size_t r = 1; r <= g_rows.size() && r <= max_rows; ++r) {
            dottalk::TupleRow t;
            for (const char* f : {"PET_ID", "NAME", "WEIGHT", "TAME"}) {
                dottalk::TupleColumn c; c.name = f; c.field = f; c.area_slot = 3;
                t.columns.push_back(c);
                const auto s = g_staged.find({r, f});
                t.values.push_back(s != g_staged.end() ? s->second : g_rows[r - 1][f]);
            }
            dottalk::TupleFragment fr; fr.area_slot = 3; fr.recno = static_cast<std::int64_t>(r);
            t.fragments.push_back(fr);
            out.push_back(t);
        }
        return out;
    }
    std::string status(std::uint64_t) override { return "nothing here"; }
    bool field_text(const std::string&, std::string&, char&) override { return false; }
};

struct FakeProvider : uidef::data::Provider {
    std::unique_ptr<uidef::data::Cursor> cursor(const std::string&, int, const std::string&) override {
        return std::make_unique<FakeCursor>();
    }
    std::vector<cli::fielddisp::FieldDescription> describe(int) override {
        std::vector<cli::fielddisp::FieldDescription> d(4);
        d[0].name = "PET_ID"; d[0].type = 'N';
        d[1].name = "NAME"; d[1].type = 'C'; d[1].caption = "Name"; d[1].help = "What it answers to";
        d[2].name = "WEIGHT"; d[2].type = 'N'; d[2].display_width = 8; d[2].format = "999.99";
        d[3].name = "TAME"; d[3].type = 'L';
        return d;
    }
    uidef::data::EditField edit_begin(int, std::uint64_t record, const std::string& field) override {
        uidef::data::EditField f;
        f.field_name = field; f.record = record;
        if (field == "PET_ID") { f.reason = "The key is never changed."; return f; }
        const auto s = g_staged.find({record, field});
        f.text = s != g_staged.end() ? s->second : g_rows[record - 1][field];
        f.editable = true;
        return f;
    }
    std::string edit_stage(int, const uidef::data::EditField& f, const std::string& value) override {
        if (value == "bad") return "Not that.";
        g_staged[{f.record, f.field_name}] = value;
        return {};
    }
    std::string edit_finish(int, bool commit) override {
        if (commit) {
            for (const auto& [at, v] : g_staged) g_rows[at.first - 1][at.second] = v;
            for (auto it = g_deletes.rbegin(); it != g_deletes.rend(); ++it)
                g_rows.erase(g_rows.begin() + static_cast<std::ptrdiff_t>(it->first - 1));
        }
        g_staged.clear(); g_deletes.clear();
        return commit ? "Committed." : "Rolled back.";
    }
    uidef::data::Staged staged(int) override { return {static_cast<int>(g_staged.size() + g_deletes.size()), 0}; }
    uidef::data::EditField row_delete_begin(int, std::uint64_t record) override {
        uidef::data::EditField f; f.record = record; f.editable = true; f.text = "PET " + g_rows[record - 1]["PET_ID"];
        return f;
    }
    std::string row_delete(int, const uidef::data::EditField& f) override { g_deletes[f.record] = true; return {}; }
    uidef::data::NewRow row_add_begin(int) override {
        uidef::data::NewRow n;
        n.key = "PET_ID"; n.fields = {"NAME", "WEIGHT", "TAME"}; n.types = {'C', 'N', 'L'};
        n.required = {true, false, false}; n.defaults = {"", "1.00", ""};
        return n;
    }
    std::string row_add(int, const std::vector<std::pair<std::string, std::string>>& values, std::string& key) override {
        Row r;
        for (const auto& [f, v] : values) r[f] = v;
        if (r["NAME"].empty()) return "NAME needs a value.";
        key = r["PET_ID"] = std::to_string(1000 + g_rows.size());
        g_rows.push_back(r);
        return {};
    }
    std::uint64_t row_of_key(int, const std::string& key) override {
        for (std::size_t i = 0; i < g_rows.size(); ++i) if (g_rows[i]["PET_ID"] == key) return i + 1;
        return 0;
    }
    std::vector<std::string> tables() override { return {}; }
    uidef::data::OpenTable open_table(const std::string&) override { return {}; }
    void close_table(int) override {}
    void attach(const std::vector<uidef::data::Relation>&, const std::string&) override {}
    void home() override {}
    int match_count(const std::string&) override { return 0; }
    std::vector<std::string> tree_lines(int) override { return {}; }
    void detach() override {}
    void close_all() override {}
    void shutdown() override {}
};

struct Answers : wxModalDialogHook {
    int answer = wxID_CANCEL, shown = 0;
    int Enter(wxDialog*) override { ++shown; return answer; }
};

wxButton* button(wxWindow* w, const wxString& label) {
    if (auto* b = dynamic_cast<wxButton*>(w); b && b->GetLabel() == label) return b;
    for (wxWindow* c : w->GetChildren()) if (auto* b = button(c, label)) return b;
    return nullptr;
}
void settle_events() { for (int i = 0; i < 5; ++i) { wxTheApp->Yield(true); wxMilliSleep(10); wxTheApp->ProcessPendingEvents(); } }
void press(wxWindow* f, const char* label) {
    auto* b = button(f, label);
    if (!b || !b->IsEnabled()) { check(false, std::string("there is a button to press: ") + label); return; }
    wxCommandEvent e(wxEVT_BUTTON, b->GetId());
    e.SetEventObject(b);
    b->GetEventHandler()->ProcessEvent(e);
    settle_events();
}
void click(wxCheckBox* c) {
    c->SetValue(!c->GetValue());
    wxCommandEvent e(wxEVT_CHECKBOX, c->GetId());
    e.SetEventObject(c);
    c->GetEventHandler()->ProcessEvent(e);
    settle_events();
}
bool go_to(wxWindow* b) { b->SetFocus(); settle_events(); return b->HasFocus(); }

// What uidef_wx.py writes for a form drawn at fixed positions, rows 24 pixels
// apart as FoxPro's wizard puts them.
struct Screen {
    wxFrame* frame;
    wxScrolledWindow* body;
    wxTextCtrl *id, *name, *weight, *look, *nowhere;
    wxCheckBox* tame;
    wxPanel* bar;
    Screen(uidef::data::Provider& data, bool edit) {
        frame = new wxFrame(nullptr, wxID_ANY, "Pets");
        body = new wxScrolledWindow(frame);
        body->SetScrollRate(10, 10);
        auto& f = uidef::record::form(frame, data, "PETS.*", 3, "PETS", edit);
        const auto text = [&](int row, const char* label, const char* field, bool locked = false) {
            new wxStaticText(body, wxID_ANY, label, wxPoint(10, 20 + row * 24));
            auto* t = new wxTextCtrl(body, wxID_ANY, "", wxPoint(60, 18 + row * 24), wxSize(80, -1), wxTE_PROCESS_ENTER);
            uidef::record::box(f, t, field, locked);
            return t;
        };
        id = text(0, "Pet", "PET_ID");
        name = text(1, "Name of the pet", "name");
        weight = text(2, "Weight", "WEIGHT");
        look = text(3, "Name", "NAME", true);
        nowhere = text(4, "Color", "COLOR");
        tame = new wxCheckBox(body, wxID_ANY, "", wxPoint(60, 140));
        uidef::record::box(f, tame, "TAME");
        bar = new wxPanel(body, wxID_ANY, wxPoint(10, 170), wxSize(50, 20));
        uidef::record::buttons_in(f, bar);
        uidef::record::start(f, body);
        frame->Show();
        settle_events();
    }
    std::string status() const { return std::string(frame->GetStatusBar()->GetStatusText().utf8_str()); }
};

void fill(std::size_t n) {
    g_rows.clear();
    for (std::size_t i = 1; i <= n; ++i)
        g_rows.push_back({{"PET_ID", std::to_string(i)}, {"NAME", "Pet " + std::to_string(i)}, {"WEIGHT", "2.5"}, {"TAME", i % 2 ? "T" : "F"}});
}

// Whether wx would show this button ready now (it asks each one when idle).
bool ready(wxButton* b) {
    wxUpdateUIEvent ask(b->GetId());
    ask.SetEventObject(b);
    b->GetEventHandler()->ProcessEvent(ask);
    return ask.GetSetEnabled() && ask.GetEnabled();
}

} // namespace

int main(int argc, char** argv) {
#ifndef _WIN32
    if (!std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY")) { std::printf("SKIP no display\n"); return 77; }
#endif
    wxApp::SetInstance(new wxApp());
    if (!wxEntryStart(argc, argv) || !wxTheApp->CallOnInit()) { std::printf("SKIP wx could not start\n"); return 77; }
    {
        FakeProvider data;
        Answers user;
        user.Register();
        wxTheApp->SetExitOnFrameDelete(false);

        // Showing and moving. 450 rows: three pages of 200.
        fill(450);
        {
            Screen s(data, true);
            check(s.id->GetValue() == "1" && s.name->GetValue() == "Pet 1" && s.weight->GetValue() == "  2.50" && s.tame->GetValue(),
                  "the first record is in the boxes, formatted: '" + std::string(s.weight->GetValue().utf8_str()) + "'");
            check(s.nowhere->GetValue().empty() && !s.nowhere->IsEditable() && s.nowhere->GetToolTipText().Contains("no field COLOR"),
                  "a box whose field is not in the table stays empty and says so");
            check(s.name->GetToolTipText() == "What it answers to", "a box has its field's help");
            check(!s.id->IsEditable() && s.name->IsEditable() && !s.look->IsEditable(), "the key and a read-only box cannot be typed in");
            check(!button(s.frame, "Previous")->IsEnabled() && button(s.frame, "Next")->IsEnabled(), "at the start: only forward");
            press(s.frame, "Next");
            check(s.id->GetValue() == "2" && !s.tame->GetValue() && s.status() == "PETS  Record 2", "Next: " + s.status());
            press(s.frame, "Last");
            check(s.id->GetValue() == "450" && s.status() == "PETS  Record 450 of 450" && !button(s.frame, "Next")->IsEnabled(), "Last: " + s.status());
            for (int i = 0; i < 50; ++i) press(s.frame, "Previous");
            check(s.id->GetValue() == "400", "Previous goes back over a page");
            press(s.frame, "First");
            check(s.id->GetValue() == "1", "First");

            // No row of the drawing covers the next, and a label ends before its box.
            const wxTextCtrl* rows[] = {s.id, s.name, s.weight, s.look, s.nowhere};
            bool clear = s.tame->GetRect().y >= s.nowhere->GetRect().GetBottom();
            for (int i = 0; i + 1 < 5; ++i) clear = clear && rows[i + 1]->GetRect().y > rows[i]->GetRect().GetBottom();
            for (wxWindow* w : s.body->GetChildren())
                if (dynamic_cast<wxStaticText*>(w)) clear = clear && w->GetRect().GetRight() < s.name->GetRect().x;
            check(clear, "the drawing is stretched until nothing overlaps");
            check(s.bar->GetRect().y > s.tame->GetRect().GetBottom() && s.bar->GetSize().x >= s.bar->GetSizer()->GetMinSize().x,
                  "the buttons fill the place the form has for them");

            // Editing.
            if (!go_to(s.name)) std::printf("SKIP typing: this display gives no keyboard focus\n");
            else {
                const auto can = [&s](uidef::grid::Do what) { return uidef::record::can_act(s.frame, what); };
                using uidef::grid::Do;
                check(!ready(button(s.frame, "Commit edits")) && !ready(button(s.frame, "Roll back")) && !can(Do::Commit) &&
                      !can(Do::RollBack) && can(Do::Add), "with nothing changed, Commit edits and Roll back are grey");
                s.name->ChangeValue("Rex");
                check(ready(button(s.frame, "Commit edits")) && ready(button(s.frame, "Roll back")) && can(Do::Commit),
                      "typing makes them ready");
                go_to(s.weight);
                check(g_staged.size() == 1 && s.look->GetValue() == "Rex" && s.status().find("1 change(s)") != std::string::npos,
                      "leaving a box stages it, and every box of that field shows it");
                check(s.weight->GetValue() == "2.5", "in a box: the stored value");
                s.weight->ChangeValue("bad"); user.shown = 0;
                press(s.frame, "Next");
                check(user.shown == 1 && s.id->GetValue() == "1" && s.weight->GetValue() == "bad", "a refused value: the reason, and the record stays");
                s.weight->ChangeValue("3");
                press(s.frame, "Next");
                check(g_staged[{1, "WEIGHT"}] == "3" && s.id->GetValue() == "2", "a corrected one is staged, and Next moves");
                press(s.frame, "Commit edits");
                check(g_staged.empty() && g_rows[0]["NAME"] == "Rex" && g_rows[0]["WEIGHT"] == "3", "Commit edits writes them");
                check(!ready(button(s.frame, "Commit edits")) && !can(Do::RollBack), "and they are grey again");
            }
            click(s.tame);
            check(g_staged[{2, "TAME"}] == "T" && s.tame->GetValue(), "a click on a check box is a change");
            user.answer = wxID_CANCEL;
            check(!s.frame->Close() && !g_staged.empty(), "closing asks, and Keep open keeps it");
            uidef::record::act(s.frame, uidef::grid::Do::RollBack);   // as the menu does
            check(g_staged.empty() && !s.tame->GetValue(), "Roll back from the menu puts it back");

            // A new row.
            press(s.frame, "Add row");
            check(s.name->GetValue().empty() && s.name->IsEditable() && !s.id->IsEditable() && !s.look->IsEditable() &&
                  s.id->GetHint() == "made when saved" && s.name->GetHint() == "needs a value" && s.weight->GetHint() == "1.00 if left blank" &&
                  !button(s.frame, "Next")->IsEnabled(), "Add row empties the boxes and says what each one needs");
            check(!ready(button(s.frame, "Commit edits")) && ready(button(s.frame, "Cancel")), "Cancel is ready, Commit edits is not");
            user.shown = 0;
            press(s.frame, "Save row");
            check(user.shown == 1 && g_rows.size() == 450 && button(s.frame, "Save row"), "a row without a name is refused and stays on screen");
            s.name->ChangeValue("New one");
            press(s.frame, "Save row");
            check(g_rows.size() == 451 && s.name->GetValue() == "New one" && s.id->GetValue() == "1450" && button(s.frame, "Add row"),
                  "Save row writes it and shows it, with its key");
            press(s.frame, "Add row");
            press(s.frame, "Cancel");
            check(g_rows.size() == 451 && s.id->GetValue() == "1450", "Cancel drops the new row");

            // Deleting.
            user.answer = wxID_NO;
            press(s.frame, "Delete row");
            check(g_deletes.empty(), "Delete asks first");
            user.answer = wxID_YES;
            press(s.frame, "Delete row");
            press(s.frame, "Commit edits");
            check(g_rows.size() == 450 && s.id->GetValue() == "450" && s.status() == "PETS  Record 450 of 450", "a deleted last row: the one before it shows");

            check(uidef::record::can_act(s.frame), "the menu can act on this window");
            check(s.frame->Close(), "with nothing staged it closes without asking");
            settle_events();
            check(g_alive == 0, "and lets go of its cursor");
        }

        // A table that ends exactly on a page.
        fill(200);
        {
            Screen s(data, false);
            press(s.frame, "Last");
            check(s.status().find("Record 200 of 200") != std::string::npos, "a table that fills its last page: " + s.status());
            check(!s.name->IsEditable() && !button(s.frame, "Add row") && !uidef::record::can_act(s.frame), "a form built to look only");
            delete s.frame;
        }
        fill(0);
        {
            Screen s(data, true);
            check(s.status() == "PETS  No records.  nothing here" && !s.name->IsEditable() && !button(s.frame, "Next")->IsEnabled(),
                  "an empty table: " + s.status());
            delete s.frame;
        }
        uidef::record::clear();
        user.Unregister();
        check(g_alive == 0, "no cursor is left");
    }
    wxEntryCleanup();
    std::printf("%s uidef_record_test (%d failure(s))\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
