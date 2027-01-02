// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: proof that a menu bar comes from a table: the shipped Cascade menu, a changed row, wrong rows, no table
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_menu_test.cpp -- uidef::menu over the committed Cascade menu
// table and over a scratch copy the engine's own record calls change. Needs a
// display; exits 77 (skipped) without one.
#include "uidef_menu.hpp"
#include "uidef_data.hpp"
#include "uidef_grid.hpp"
#include "uidef_look.hpp"
#include "uidef_paint.hpp"
#include "uidef_paper.hpp"
#include "uidef_words_wx.hpp"
#include "ui_text_settings.hpp"
#include "xbase.hpp"

#include <wx/wx.h>
#include <wx/listctrl.h>
#include <wx/accel.h>
#include <wx/modalhook.h>
#include <wx/notebook.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

const std::vector<uidef::menu::Screen>& uidef_screens();   // generated from the app's document
extern "C" void uidef_host_dress(wxWindow*) {}   // wx_host.cpp's text size

namespace {

namespace fs = std::filesystem;
using uidef::menu::Row;

int g_fail = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++g_fail;
}

struct NoCursor : uidef::data::Cursor {
    int slot() const override { return 0; }
    void set_order_physical() override {}
    void set_order_ordered() override {}
    void set_filter(const std::string&) override {}
    void focus() override {}
    std::vector<dottalk::TupleRow> page(std::size_t) override { return {}; }
    std::string status(std::uint64_t) override { return {}; }
    bool field_text(const std::string&, std::string&, char&) override { return false; }
};

// A database with no tables: enough for a menu.
struct NoData : uidef::data::Provider {
    void attach(const std::vector<uidef::data::Relation>&, const std::string&) override {}
    std::unique_ptr<uidef::data::Cursor> cursor(const std::string&, int, const std::string&) override {
        return std::make_unique<NoCursor>();
    }
    void home() override {}
    std::vector<cli::fielddisp::FieldDescription> describe(int) override { return {}; }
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

// Every message box answers itself, and is remembered.
struct Boxes : wxModalDialogHook {
    std::vector<std::string> said;
    int Enter(wxDialog* d) override {
        auto* m = dynamic_cast<wxMessageDialog*>(d);
        said.push_back(m ? std::string(m->GetMessage().utf8_str()) : std::string("<a dialog>"));
        return wxID_CANCEL;
    }
};

std::string bar_of(wxFrame* f) {
    std::string out;
    for (std::size_t i = 0; i < f->GetMenuBar()->GetMenuCount(); ++i)
        out += (i ? " " : "") + std::string(f->GetMenuBar()->GetMenuLabelText(i).utf8_str());
    return out;
}

wxMenuItem* item(wxFrame* f, const char* menu, const char* caption) {
    const int id = f->GetMenuBar()->FindMenuItem(menu, caption);
    return id == wxNOT_FOUND ? nullptr : f->GetMenuBar()->FindItem(id);
}

void choose(wxFrame* f, const char* menu, const char* caption) {
    wxMenuItem* it = item(f, menu, caption);
    if (!it) { check(false, std::string("there is an item ") + caption); return; }
    wxCommandEvent e(wxEVT_MENU, it->GetId());
    f->ProcessWindowEvent(e);
}

bool has(const std::vector<std::string>& all, const std::string& part) {
    for (const auto& s : all) if (s.find(part) != std::string::npos) return true;
    return false;
}

// What the engine does for REPLACE, on the row with this Menu_ID.
void replace(const std::string& table, const std::string& id, const std::string& field, const std::string& value) {
    xbase::DbArea a;
    a.open(table);
    int key = 0, at = 0;
    for (std::size_t i = 0; i < a.fields().size(); ++i) {
        if (a.fields()[i].name == "Menu_ID") key = static_cast<int>(i) + 1;
        if (a.fields()[i].name == field) at = static_cast<int>(i) + 1;
    }
    for (std::uint64_t n = 1; n <= a.recCount64(); ++n) {
        if (!a.gotoRec64(n)) continue;
        const std::string have = a.get(key);
        if (have.substr(std::min(have.find_first_not_of(' '), have.size())) != id) continue;
        a.set(at, value);
        a.writeCurrent();
    }
    a.close();
}

} // namespace

int main(int argc, char** argv) {
#ifndef _WIN32
    if (!std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY")) { std::printf("SKIP no display\n"); return 77; }
#endif
    // Text size is a per-user file; the test keeps its own.
    const fs::path tmp = fs::temp_directory_path() / ("uidef_menu_test_" + std::to_string(static_cast<long>(wxGetProcessId())));
    fs::create_directories(tmp);
    wxSetEnv("LOCALAPPDATA", wxString(tmp.string()));
    wxSetEnv("XDG_CONFIG_HOME", wxString(tmp.string()));
    wxApp::SetInstance(new wxApp());
    if (!wxEntryStart(argc, argv) || !wxTheApp->CallOnInit()) { std::printf("SKIP wx could not start\n"); return 77; }
    {
        NoData data;
        Boxes boxes;
        boxes.Register();
        // The top row of Cascade app's screens, named as the generator names them.
        auto* frame = new wxFrame(nullptr, wxID_ANY, "Cascade");
        auto* book = new wxNotebook(frame, wxID_ANY);
        for (const auto& [id, caption] : uidef_screens()) {
            if (caption.find('/') != std::string::npos) continue;   // the top row of tabs
            auto* page = new wxPanel(book);
            page->SetName(id);
            book->AddPage(page, caption);
            if (id != "INVENTORY") continue;
            auto* inner = new wxNotebook(page, wxID_ANY);
            for (const char* t : {"ITEMS", "WAREHOUSES"}) {
                auto* tab = new wxPanel(inner);
                tab->SetName(t);
                inner->AddPage(tab, t);
            }
        }
        frame->CreateStatusBar();
        frame->Show();
        const auto actions = uidef::menu::standard_actions(frame, data, {"Cascade", "About text", "Where text"});

        uidef::look::preferences_from(HOUSE_PREFS_DBF, {});   // as an app's start does: Edit, Preferences asks for it

        // 1. The table the app ships.
        const auto shipped = uidef::menu::read(CASCADE_MENU_DBF);
        check(shipped.error.empty(), "the shipped menu table can be read " + shipped.error);
        auto problems = uidef::menu::install(frame, shipped.rows, actions);
        for (const auto& p : problems) std::printf("  %s\n", p.c_str());
        check(problems.empty(), "nothing is wrong with the shipped rows");
        check(bar_of(frame) == "File Edit View Help", "the bar is File, Edit, View, Help: " + bar_of(frame));
        auto* open = item(frame, "File", "Open table...");
        check(open && open->GetItemLabel().EndsWith("\tCtrl+O") && open->GetHelp() == "Open any table in the database",
              "an item has its key and its message");
        choose(frame, "View", "Finance");
        check(book->GetSelection() == 6, "View, Go to, Finance shows the Finance screen");
        choose(frame, "Help", "About Cascade");
        check(boxes.said.size() == 1 && boxes.said.back() == "About text", "Help, About Cascade says what the app says");
        choose(frame, "File", "Open table...");
        check(boxes.said.size() == 2 && boxes.said.back().find("No tables were found") == 0, "File, Open table runs the table picker");
        wxUpdateUIEvent ask(item(frame, "File", "Commit edits")->GetId());
        frame->ProcessWindowEvent(ask);
        check(ask.GetSetEnabled() && !ask.GetEnabled(), "Commit edits is grey where no list can be changed");
        const int before = frame->GetFont().GetPointSize();
        choose(frame, "View", "Larger text");
        check(frame->GetFont().GetPointSize() == before + 1, "View, Larger text makes the letters larger");
        choose(frame, "View", "Normal text size");

        // 2. Change rows, read again: the menu has changed.
        const std::string mine = (tmp / "MYMENU.dbf").string();
        fs::copy_file(CASCADE_MENU_DBF, mine);
        replace(mine, "1", "Caption", "&Tables");
        replace(mine, "57", "Target", "warehouses");
        replace(mine, "57", "Caption", "&Warehouses");
        problems = uidef::menu::install(frame, uidef::menu::read(mine).rows, actions);
        check(problems.empty() && bar_of(frame) == "Tables Edit View Help", "a changed caption is on the bar: " + bar_of(frame));
        choose(frame, "View", "Warehouses");
        auto* inner = dynamic_cast<wxNotebook*>(book->GetPage(2)->GetChildren().front());
        check(book->GetSelection() == 2 && inner && inner->GetSelection() == 1, "a changed target goes to the tab inside a screen");
        // Fixed ids (step 2): a tab with a new caption is still the same screen.
        book->SetSelection(0);
        book->SetPageText(2, "Stock on hand");
        problems = uidef::menu::install(frame, uidef::menu::read(mine).rows, actions);
        choose(frame, "View", "Inventory");
        check(problems.empty() && book->GetSelection() == 2, "a screen whose tab was renamed still opens");

        // 3. Wrong rows are named, and the rest of the menu works.
        problems = uidef::menu::install(frame, {
            {1, 0, 1, "&File", "", "", "", ""},
            {2, 1, 1, "No such action", "", "file.explode", "", "m"},
            {3, 1, 2, "No such screen", "", "open.screen", "Nowhere", "m"},
            {4, 1, 3, "Good", "Ctrl+G", "help.about", "", "m"},
            {5, 1, 4, "Same key", "Ctrl+G", "help.about", "", "m"},
            {6, 1, 5, "Takes Delete", "Delete", "help.about", "", "m"},
            {7, 1, 6, "Takes F2", "F2", "help.about", "", "m"},
            {8, 1, 7, "No such key", "Ctrl+Banana", "help.about", "", "m"},
            {9, 99, 1, "Orphan", "", "help.about", "", "m"},
            {10, 11, 1, "Ring a", "", "", "", ""},
            {11, 10, 1, "Ring b", "", "", "", ""},
            {4, 1, 9, "Same number", "", "help.about", "", "m"},
            {12, 1, 10, "", "", "help.about", "", "m"},
            {13, 0, 2, "&Empty", "", "", "", ""},
        }, actions);
        for (const auto& p : problems) std::printf("  %s\n", p.c_str());
        check(problems.size() == 12 && has(problems, "no action named file.explode") && has(problems, "no screen \"Nowhere\"") &&
              has(problems, "already used by \"Good\"") && has(problems, "cannot use Delete") && has(problems, "cannot use F2") &&
              has(problems, "is not a key") && has(problems, "no row 99") && has(problems, "same Menu_ID") &&
              has(problems, "no caption") && has(problems, "needs rows under it"),
              "every wrong row is named, with why (" + std::to_string(problems.size()) + ")");
        check(bar_of(frame) == "File" && item(frame, "File", "Good") && item(frame, "File", "Takes F2")->IsEnabled(),
              "the rest is there; an item whose key was refused still works");
        check(!item(frame, "File", "No such action")->IsEnabled() &&
              item(frame, "File", "No such action")->GetHelp().StartsWith("Not available"), "a row that cannot work is grey and says so");
        boxes.said.clear();
        actions.at("help.menu").run("");
        check(has(boxes.said, "Where text") && has(boxes.said, "file.explode"), "About this menu lists the rows to fix");

        // The rules the app and the checker share.
        std::string names;
        for (const auto& [name, takes] : uidef::menu::actions()) if (!actions.count(name)) names += name + " ";
        for (const auto& [name, a] : actions) if (!uidef::menu::actions().count(name)) names += name + " ";
        check(names.empty(), "the checker knows the actions the app has " + names);
        using uidef::menu::normal_key;
        check(normal_key("ctrl + shift+o") == "Ctrl+Shift+O" && normal_key("Ctrl+=") == "Ctrl+=" && normal_key("Ctrl+-") == "Ctrl+-" &&
              normal_key("Ctrl++") == "Ctrl++" && normal_key("Alt+F4") == "Alt+F4" && normal_key("Ctrl+pgup") == "Ctrl+PageUp",
              "keys are read however they are typed");
        check(normal_key("Ctrl+").empty() && normal_key("Ctrl+F99").empty() && normal_key("Ctrl+Ctrl+A").empty() && normal_key("Fast+A").empty(),
              "what is not a key is refused");
        bool same = true;
        for (const char* k : {"Ctrl+O", "Ctrl+=", "Ctrl+-", "Ctrl++", "Ctrl+0", "Alt+F4", "F5", "F24", "Ctrl+Shift+S", "Ctrl+Alt+Delete", "Ctrl+Insert",
                              "Ctrl+Enter", "Ctrl+PageUp", "Ctrl+PageDown", "Ctrl+Left", "Ctrl+Right", "Ctrl+Up", "Ctrl+Down", "Ctrl+Home",
                              "Ctrl+End", "Ctrl+Space", "Ctrl+Tab", "Ctrl+Esc", "Ctrl+Back"}) {
            wxAcceleratorEntry e;
            if (normal_key(k) != k || !e.FromString(wxString("\t") + k)) { same = false; std::printf("  %s\n", k); }
        }
        check(same, "every key the rules allow is a key to wx");
        const auto hints = uidef::menu::advice({
            {1, 0, 1, "&File", "", "", "", ""},
            {2, 1, 1, "&Stock", "", "open.screen", "Inventory / Items", ""},
            {3, 1, 2, "&Save", "", "row.commit", "me", ""},
        }, uidef_screens());
        check(hints.size() == 3 && has(hints, "Use the screen's id, ITEMS") && has(hints, "does not use a target") && has(hints, "letter S"),
              "advice: a caption as a target, a target not used, one letter twice");

        // 4. No table, or something that is not one.
        check(uidef::menu::read((tmp / "NOPE.dbf").string()).error.find("There is no menu table") == 0, "a missing table is said");
        { std::FILE* f = std::fopen((tmp / "JUNK.dbf").string().c_str(), "wb"); std::fputs("this is not a table", f); std::fclose(f); }
        const auto junk = uidef::menu::read((tmp / "JUNK.dbf").string());
        check(!junk.error.empty() && junk.rows.empty(), "a file that is not a table is refused: " + junk.error);

        boxes.Unregister();
        frame->Destroy();
        wxTheApp->ProcessPendingEvents();
    }
    {
        // View, Colors (uidef_look.hpp): what a person picks shows at once, in
        // every window, and is there the next time an app starts.
        auto* frame = new wxFrame(nullptr, wxID_ANY, "Look");
        auto* bar = new wxMenuBar;
        bar->Append(new wxMenu, "&View");
        frame->SetMenuBar(bar);
        auto* list = new wxListCtrl(frame, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
        list->AppendColumn("Name");
        auto* around = new wxBoxSizer(wxVERTICAL);
        around->Add(list, 1, wxEXPAND);
        frame->SetSizer(around);
        // The row selector: the windows beside the list, from left to right.
        const auto strips = [&] {
            std::string seen;
            for (wxWindow* w : frame->GetChildren())
                if (w != list && w->IsShown() && w->GetContainingSizer() && w->GetContainingSizer() != around)
                    seen += w->GetPosition().x < list->GetPosition().x ? 'L' : 'R';
            return seen;
        };
        auto* other = new wxFrame(nullptr, wxID_ANY, "Other");
        auto* box = new wxTextCtrl(other, wxID_ANY);
        auto* shut = new wxTextCtrl(other, wxID_ANY);
        const wxColour plain = box->GetBackgroundColour();
        uidef_text::step(frame, +1);   // a text size, which the choices below must keep
        std::ifstream before(tmp / "x64base" / "ui" / "text_size.json");
        const std::string size((std::istreambuf_iterator<char>(before)), {});
        before.close();
        uidef::look::start(HOUSE_THEMES_DBF, "GREENBAR");
        for (int i = 0; i < 6; ++i) { list->InsertItem(i, "row"); uidef::grid::paint_row(list, i); }
        shut->SetBackgroundColour(uidef::grid::locked_colour());
        uidef::look::menu(frame);
        frame->Layout();
        wxMenu* colors = nullptr;
        for (auto* item : bar->GetMenu(0)->GetMenuItems()) if (item->GetSubMenu()) colors = item->GetSubMenu();
        check(colors && colors->FindItem("Green-bar paper (this app's own)") != wxNOT_FOUND && colors->FindItem("FoxPro") != wxNOT_FOUND,
              "View, Colors lists the themes and says which is the app's own");
        const auto pick = [&](const char* label) {
            const int id = colors ? colors->FindItem(label) : wxNOT_FOUND;
            if (id == wxNOT_FOUND) { check(false, std::string("there is no item ") + label); return; }
            wxCommandEvent e(wxEVT_MENU, id);
            e.SetEventObject(frame);
            frame->GetEventHandler()->ProcessEvent(e);
        };
        uidef::paint::apply(frame);
        check(strips() == "L", "a theme has the row selector at the left: " + strips());
        uidef::paper::row_selector(list, "right");
        uidef::paint::apply(frame);
        check(strips() == "R", "but the screen can say where: " + strips());
        for (wxWindow* w : frame->GetChildren())
            if (w != list && w->IsShown() && w->GetContainingSizer() && w->GetContainingSizer() != around) {
                wxRect at;
                list->GetItemRect(2, at);
                wxMouseEvent click(wxEVT_LEFT_DOWN);
                click.SetY(w->ScreenToClient(list->ClientToScreen(wxPoint(0, at.y + at.height / 2))).y);
                w->GetEventHandler()->ProcessEvent(click);
            }
        check(list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED) == 2, "a click on a hole selects its row");
        pick("Both");
        check(strips() == "LR" && uidef_text::read_look().selector == "both", "and what a person picks goes before that: " + strips());
        pick("None");
        check(strips().empty(), "none");
        pick("As the screen says");
        check(strips() == "R" && uidef_text::read_look().selector.empty(), "back to what the screen says");
        pick("Light");
        check(list->GetItemBackgroundColour(3) == wxColour("#e2f6e9") && box->GetBackgroundColour() == wxColour("#ffffff"), "light green-bar paper");
        pick("FoxPro");
        pick("Dark");
        check(list->GetBackgroundColour() == wxColour("#0000aa") && list->GetItemBackgroundColour(1) == wxColour("#1414be") &&
              list->GetItemBackgroundColour(3) == wxColour("#1414be") && list->GetItemBackgroundColour(4) == wxColour("#0000aa"),
              "another theme colors the rows of an open list again");
        check(box->GetBackgroundColour() == wxColour("#0000aa") && shut->GetBackgroundColour() == uidef::grid::locked_colour(),
              "and the other window, where a box that cannot be typed in still says so");
        check(!(list->GetWindowStyleFlag() & wxLC_HRULES), "no grid lines at first");
        pick("Grid lines");
        check((list->GetWindowStyleFlag() & wxLC_HRULES) && (list->GetWindowStyleFlag() & wxLC_VRULES), "grid lines on");
        const auto kept = uidef_text::read_look();
        check(kept.theme == "FOXPRO" && kept.light == "dark" && kept.lines, "the choices are kept");
        std::ifstream after(tmp / "x64base" / "ui" / "text_size.json");
        const std::string now((std::istreambuf_iterator<char>(after)), {});
        after.close();   // on Windows an open file cannot be replaced, and the picks below replace it
        const auto at = size.find("\"font_size\"");
        check(at != std::string::npos && now.find(size.substr(at, 15)) != std::string::npos, "with the text size beside them");
        uidef::look::start(HOUSE_THEMES_DBF, "GREENBAR");   // the next app
        check(uidef::grid::paper_colour() == wxColour("#0000aa"), "and the next app starts with them");
        pick("Grid lines");
        pick("No theme");
        check(box->GetBackgroundColour() == plain && shut->GetBackgroundColour() == uidef::grid::locked_colour() &&
              !(list->GetWindowStyleFlag() & wxLC_HRULES), "no theme: the computer's own colors again");
        pick("Green-bar paper (this app's own)");
        check(uidef_text::read_look().theme.empty(), "the app's own theme is no choice of another");

        // The Preferences window and the older menu change the same settings (HOUSE_Prefs).
        const auto file = [&] {
            std::ifstream in(tmp / "x64base" / "ui" / "text_size.json");
            return std::string((std::istreambuf_iterator<char>(in)), {});
        };
        uidef::look::preferences_from((tmp / "NOPE.dbf").string(), {});
        check(!uidef::look::no_preferences().empty() && !uidef::look::preferences_window(frame), "no table of preferences: no window, and a reason");
        uidef::look::preferences_from(HOUSE_PREFS_DBF, {});
        check(uidef::look::no_preferences().empty(), "the preferences that ship can be used: " + uidef::look::no_preferences());
        // Opens the window, looks at one line, and picks `to` in it unless it is empty.
        const auto prefer = [&](const char* id, const wxString& to = {}) {
            wxDialog* window = uidef::look::preferences_window(frame);
            auto* choice = window ? dynamic_cast<wxChoice*>(wxWindow::FindWindowByName(id, window)) : nullptr;
            if (!choice) { check(false, std::string("the window has no line ") + id); return wxString(); }
            if (!to.empty()) {
                check(choice->SetStringSelection(to), std::string(id) + " offers " + std::string(to.utf8_str()));
                wxCommandEvent e(wxEVT_CHOICE, choice->GetId());
                e.SetEventObject(choice);
                e.SetInt(choice->GetSelection());
                choice->GetEventHandler()->ProcessEvent(e);
            }
            const wxString shown = choice->GetStringSelection();
            delete window;
            return shown;
        };
        const wxString own_theme = "Same as the app (Green-bar paper)";
        pick("System default");   // dark was picked above
        uidef_text::step(frame, 0);
        check(prefer("TEXT_SIZE") == "Normal" && prefer("THEME") == own_theme && prefer("LIGHT") == "System default" &&
              prefer("GRID_LINES") == "Off" && prefer("ROW_SELECTOR") == "As the screen says", "nothing picked: every line says so");
        struct Case { const char *id, *words, *item, *unset, *back; };
        for (const Case& c : {Case{"THEME", "FoxPro", "FoxPro", "Same as the app (Green-bar paper)", "Green-bar paper (this app's own)"},
                              Case{"THEME", "No theme", "No theme", "Same as the app (Green-bar paper)", "Green-bar paper (this app's own)"},
                              Case{"LIGHT", "Dark", "Dark", "System default", "System default"},
                              Case{"GRID_LINES", "On", "Grid lines", "Off", "Grid lines"},
                              Case{"ROW_SELECTOR", "Both", "Both", "As the screen says", "As the screen says"}}) {
            const std::string none = file();
            prefer(c.id, c.words);
            const std::string window = file();
            check(window != none, std::string(c.id) + ": the window's choice is kept");
            prefer(c.id, c.unset);
            check(file() == none, std::string(c.id) + ": and it can be put back");
            pick(c.item);
            check(file() == window && prefer(c.id) == c.words, std::string(c.id) + ": the menu keeps the same, and the window shows it");
            pick(c.back);
            check(file() == none && prefer(c.id) == c.unset, std::string(c.id) + ": back from the menu too");
        }
        const std::string normal = file();
        uidef_text::step(frame, +1);
        const int larger = uidef_text::size();
        const std::string by_key = file();
        check(prefer("TEXT_SIZE") == wxString::Format("%d points", larger), "the window shows the size the keys made");
        prefer("TEXT_SIZE", "20 points");
        check(uidef_text::size() == 20 && list->GetFont().GetPointSize() == 20, "a size picked shows at once");
        prefer("TEXT_SIZE", wxString::Format("%d points", larger));
        check(file() == by_key, "the window and the keys keep the same size in the same place");
        prefer("TEXT_SIZE", "Normal");
        check(file() == normal && uidef_text::size() == 0, "and Normal is the keys' normal size");

        // An app with a region: two lines more, and every list writes dates and numbers that way.
        {
            cli::fielddisp::FieldDescription day, gpa;
            day.name = "DOB"; day.type = 'D';
            gpa.name = "GPA"; gpa.type = 'N';
            const auto seen = [&] { return uidef::grid::shown_text(&day, "20260405") + " " + uidef::grid::shown_text(&gpa, "3.75"); };
            check(seen() == "2026-04-05 3.75", "no region: as always: " + seen());
            uidef::look::regions_from(HOUSE_REGIONS_DBF, "en-GB");
            uidef::look::preferences_from(HOUSE_PREFS_DBF, {"Region"});
            check(seen() == "05/04/2026 3.75", "the app's own region: " + seen());
            check(prefer("REGION") == "Same as the app: United Kingdom (English)" && prefer("DATE_FORMAT") == "Same as the region: 31/12/2026", "nothing picked: both lines say what that is");
            const std::string none = file();
            prefer("REGION", "Germany (German): 31.12.2026, 1.234,56");
            check(seen() == "05.04.2026 3,75" && uidef_text::read_look().region == "de-DE", "the person's region shows at once, and is kept: " + seen());
            check(prefer("DATE_FORMAT") == "Same as the region: 31.12.2026", "and the date format follows it");
            prefer("DATE_FORMAT", "American: 12/31/2026");
            check(seen() == "04/05/2026 3,75" && uidef_text::read_look().date_format == "AMERICAN", "a date format goes before the region: " + seen());
            uidef::look::regions_from(HOUSE_REGIONS_DBF, "fr-FR");   // the next app
            check(seen() == "04/05/2026 3,75", "and the next app starts with both: " + seen());
            uidef::look::regions_from(HOUSE_REGIONS_DBF, "en-GB");
            prefer("DATE_FORMAT", "Same as the region: 31.12.2026");
            // One window: another region changes what "Same as the region" says in the line below.
            wxDialog* window = uidef::look::preferences_window(frame);
            auto* region = dynamic_cast<wxChoice*>(wxWindow::FindWindowByName("REGION", window));
            auto* format = dynamic_cast<wxChoice*>(wxWindow::FindWindowByName("DATE_FORMAT", window));
            region->SetSelection(0);
            wxCommandEvent e(wxEVT_CHOICE, region->GetId());
            e.SetEventObject(region);
            e.SetInt(0);
            region->GetEventHandler()->ProcessEvent(e);
            check(format->GetStringSelection() == "Same as the region: 31/12/2026", "the open window says the new date: " + std::string(format->GetStringSelection().utf8_str()));
            delete window;
            check(seen() == "05/04/2026 3.75" && file() == none, "and both can be put back: " + seen());
        }

        // An app with a time zone: one line more, and every list shows a moment in that zone.
        {
            cli::fielddisp::FieldDescription at;
            at.name = "STAMP"; at.type = 'T';
            const auto seen = [&] { return uidef::grid::shown_text(&at, "20261231214505"); };
            const std::string stored = seen(), none = file();
            uidef::look::zone_from("America/Los_Angeles");
            uidef::look::preferences_from(HOUSE_PREFS_DBF, {"Time_Zone"});
            check(seen().find("13:45:05 UTC-8") != std::string::npos, "the app's own time zone: " + seen());
            check(prefer("TIME_ZONE").StartsWith("Same as the app: America/Los Angeles (UTC-"), "nothing picked: the line says what that is");
            prefer("TIME_ZONE", "Asia/Kolkata (UTC+5:30)");
            check(seen().find("03:15:05 UTC+5:30") != std::string::npos && uidef_text::read_look().time_zone == "Asia/Kolkata", "the person's time zone shows at once, and is kept: " + seen());
            uidef::look::zone_from("UTC");   // the next app
            check(seen().find("UTC+5:30") != std::string::npos, "and the next app starts with it");
            uidef::look::zone_from("");
            check(seen() == stored, "an app without the piece shows what is stored");
            uidef::look::zone_from("UTC");
            prefer("TIME_ZONE", "Same as the app: UTC");
            check(seen().find("21:45:05 UTC") != std::string::npos && file() == none, "and it can be put back: " + seen());
            uidef::look::zone_from("");
        }

        // An app with a language: one line more, and the shared words in it from the next start.
        {
            uidef::look::preferences_from(HOUSE_PREFS_DBF, {"Language"});
            uidef::look::language_from("fr");
            const auto line = [](const char* unset, const char* name) { return uidef::words::trw(unset) + ": " + wxString::FromUTF8(name); };
            check(uidef::words::tr("Cancel") == "Annuler" && uidef::words::tr("no row for this") == "no row for this", "the app's own language; a text without a row stays English");
            check(uidef::words::tr("{n} rows", {{"n", "3"}}) == "3 lignes", "a value stands where its name was");
            check(prefer("LANGUAGE") == line("Same as the app", "Fran\303\247ais") && prefer("LIGHT") == uidef::words::trw("System default"), "the window is in that language");
            wxDialog* window = uidef::look::preferences_window(frame);
            auto* close = window ? wxWindow::FindWindowById(wxID_CLOSE, window) : nullptr;
            check(window && window->GetTitle() == uidef::words::trw("Preferences") && close && close->GetLabel() == "Fermer", "its title and its button too");
            delete window;
            const std::string none = file();
            prefer("LANGUAGE", "Deutsch");
            check(uidef_text::read_look().language == "de" && uidef::words::tr("Cancel") == "Annuler", "the pick is kept, and shows at the next start");
            uidef::look::language_from("fr");
            check(uidef::words::tr("Cancel") == "Abbrechen", "the next app speaks it");
            prefer("LANGUAGE", line("Same as the app", "Fran\303\247ais"));
            check(file() == none, "and it can be put back");
            uidef::look::language_from("xx");
            check(uidef::words::tr("Cancel") == "Cancel", "a language without words is English");
        }
        frame->Destroy();
        other->Destroy();
    }
    wxEntryCleanup();
    std::error_code ec;
    fs::remove_all(tmp, ec);
    std::printf("%s\n", g_fail ? "uidef_menu_test: FAIL" : "uidef_menu_test: PASS");
    return g_fail ? 1 : 0;
}
