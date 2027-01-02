// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: an app's menu bar read from a table when the app starts
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_menu.cpp -- see uidef_menu.hpp.
#include "uidef_menu.hpp"

#include <wx/wx.h>
#include <wx/bookctrl.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/textentry.h>

#include <cctype>
#include <cstdlib>
#include <utility>

#include "ui_text_settings.hpp"
#include "uidef_data.hpp"
#include "uidef_form.hpp"
#include "uidef_grid.hpp"
#include "uidef_look.hpp"
#include "uidef_record.hpp"
#include "uidef_words_wx.hpp"

namespace uidef::menu {
using uidef::words::tr;
using uidef::words::trw;
namespace {

Actions g_actions;                     // of that menu, for run()
std::function<void(const std::string&)> g_work;
std::function<std::string(const std::string&)> g_no_work;
std::function<void(const std::string&)> g_dot;
std::function<std::string(const std::string&)> g_no_dot;
std::vector<std::string> g_problems;   // of the menu now on screen, for help.menu

wxString text(const std::string& s) {
    const wxString w = wxString::FromUTF8(s.c_str());
    return w.empty() && !s.empty() ? wxString(s.c_str(), wxConvISO8859_1) : w;
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// ---- screens: every page of the window, by the id the generator gave it ----

struct Page { wxBookCtrlBase* book; std::size_t at; };

void pages(wxWindow* in, const std::string& path, std::vector<Screen>& found, std::vector<Page>& where) {
    for (wxWindow* c : in->GetChildren()) {
        if (c->IsTopLevel()) continue;
        auto* book = dynamic_cast<wxBookCtrlBase*>(c);
        if (!book) { pages(c, path, found, where); continue; }
        for (std::size_t p = 0; p < book->GetPageCount(); ++p) {
            const std::string here = path + (path.empty() ? "" : " / ") +
                                     std::string(wxStripMenuCodes(book->GetPageText(p)).utf8_str());
            found.push_back({std::string(book->GetPage(p)->GetName().utf8_str()), here});
            where.push_back({book, p});
            pages(book->GetPage(p), here, found, where);
        }
    }
}

// Finds the screen, and shows it when `go`. False: there is no such screen.
bool screen(wxFrame* frame, const std::string& target, bool go) {
    std::vector<Screen> found;
    std::vector<Page> where;
    pages(frame, {}, found, where);
    int at = find_screen(found, target);
    if (at < 0 && uidef::grid::make_all(frame)) {
        // A tab inside a page nobody has opened yet.
        found.clear();
        where.clear();
        pages(frame, {}, found, where);
        at = find_screen(found, target);
    }
    if (at < 0) return false;
    if (!go) return true;
    // Outer tabs first: a page is read when it comes on screen.
    std::vector<Page> turns{where[static_cast<std::size_t>(at)]};
    for (wxWindow* w = turns.front().book; w && w != frame; w = w->GetParent())
        if (auto* book = dynamic_cast<wxBookCtrlBase*>(w->GetParent()))
            if (const int p = book->FindPage(w); p != wxNOT_FOUND) turns.push_back({book, static_cast<std::size_t>(p)});
    for (auto t = turns.rbegin(); t != turns.rend(); ++t) t->book->SetSelection(t->at);
    return true;
}

// ---- text boxes ------------------------------------------------------------

wxTextEntry* box(wxFrame* frame) {
    wxWindow* w = wxWindow::FindFocus();
    return w && wxGetTopLevelParent(w) == frame ? dynamic_cast<wxTextEntry*>(w) : nullptr;
}

// ---- the plan to menus -----------------------------------------------------

wxMenu* draw(wxFrame* frame, const std::vector<Item>& items, const Actions& actions) {
    auto* menu = new wxMenu;
    for (const Item& it : items) {
        const Row& r = it.row;
        if (it.separator) { menu->AppendSeparator(); continue; }
        if (!it.under.empty()) {
            menu->AppendSubMenu(draw(frame, it.under, actions), text(r.caption), text(r.message));
            continue;
        }
        const int id = wxWindow::NewControlId();
        wxString label = text(r.caption);
        if (!it.key.empty()) label += "\t" + text(it.key);
        menu->Append(id, label, it.why.empty() ? text(r.message) : trw("Not available: {why}", {{"why", it.why}}));
        const auto a = actions.find(lower(r.action));
        if (!it.why.empty() || a == actions.end()) { menu->Enable(id, false); continue; }
        frame->Bind(wxEVT_MENU, [run = a->second.run, target = r.target](wxCommandEvent&) { run(target); }, id);
        if (a->second.ready)
            frame->Bind(wxEVT_UPDATE_UI, [ready = a->second.ready](wxUpdateUIEvent& e) { e.Enable(ready()); }, id);
    }
    return menu;
}

} // namespace

Actions standard_actions(wxFrame* frame, uidef::data::Provider& data, const App& app) {
    using uidef::grid::Do;
    const auto show = [frame, name = app.name](const std::string& what, const wxString& title) {
        uidef::words::tell(frame, text(what), title.empty() ? text(name) : title);
    };
    const auto row = [frame](Do what) {
        // A window with a list: the list. A designed form: its record.
        return Action{[frame, what](const std::string&) {
                          if (uidef::grid::can_act(frame)) uidef::grid::act(frame, what);
                          else uidef::record::act(frame, what);
                      },
                      [frame, what] { return uidef::grid::can_act(frame) ? uidef::grid::can_act(frame, what) : uidef::record::can_act(frame, what); }, {}};
    };
    const auto letters = [frame](int step) {
        return Action{[frame, step](const std::string&) { uidef_text::step(frame, step); }, {}, {}};
    };
    Actions a;
    a["file.open_table"] = {[frame, &data](const std::string&) { uidef::form::pick(frame, data); }, {}, {}};
    // The list on screen as a page in the browser, which can print it or keep it.
    a["file.print_list"] = {[frame, show, app](const std::string&) {
                                const std::string page = uidef::grid::list_page(frame, app.name, tr("Printed {when}",
                                    {{"when", std::string(wxDateTime::Now().Format("%Y-%m-%d %H:%M").utf8_str())}}));
                                if (page.empty()) { show(tr("There is no list with rows on this screen."), trw("Print list")); return; }
                                const char* mine = std::getenv("UIDEF_LMDB_ROOT");
                                wxFileName file(mine && *mine ? text(mine) : wxFileName::GetTempDir(), "list.html");
                                file.AppendDir("papers");
                                file.MakeAbsolute();
                                wxFileName::Mkdir(file.GetPath(), wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
                                wxFFile out;
                                if (!out.Open(file.GetFullPath(), "wb") || out.Write(page.data(), page.size()) != page.size() || !out.Close()) {
                                    show(tr("The page could not be written to {file}.", {{"file", std::string(file.GetFullPath().utf8_str())}}), trw("Print list"));
                                    return;
                                }
                                wxLaunchDefaultBrowser(wxFileName::FileNameToURL(file));
                            }, {}, {}};
    a["file.exit"] = {[frame](const std::string&) { frame->Close(); }, {}, {}};
    a["edit.cut"] = {[frame](const std::string&) { if (auto* b = box(frame)) b->Cut(); },
                     [frame] { auto* b = box(frame); return b && b->CanCut(); }, {}};
    a["edit.paste"] = {[frame](const std::string&) { if (auto* b = box(frame)) b->Paste(); },
                       [frame] { auto* b = box(frame); return b && b->CanPaste(); }, {}};
    a["edit.select_all"] = {[frame](const std::string&) { if (auto* b = box(frame)) b->SelectAll(); },
                            [frame] { return box(frame) != nullptr; }, {}};
    // In a box the marked text; in a list the row, one tab between fields.
    a["edit.copy"] = {[frame](const std::string&) {
                          if (auto* b = box(frame)) b->Copy(); else uidef::grid::copy_row(frame);
                      },
                      [frame] { auto* b = box(frame); return b ? b->CanCopy() : uidef::grid::can_copy(frame); }, {}};
    a["edit.preferences"] = {[frame](const std::string&) { uidef::look::preferences(frame); }, {},
                             [](const std::string&) { return uidef::look::no_preferences(); }};
    a["row.edit"] = row(Do::Edit);
    a["row.add"] = row(Do::Add);
    a["row.delete"] = row(Do::Delete);
    a["row.commit"] = row(Do::Commit);
    a["row.rollback"] = row(Do::RollBack);
    a["view.text_larger"] = letters(+1);
    a["view.text_smaller"] = letters(-1);
    a["view.text_normal"] = letters(0);
    a["open.screen"] = {[frame](const std::string& t) { screen(frame, t, true); }, {},
                        [frame](const std::string& t) {
                            return screen(frame, t, false) ? std::string() : tr("there is no screen \"{screen}\".", {{"screen", t}});
                        }};
    // The table is looked for when the item is used: over a server, asking at
    // the start would cost a request for each row.
    a["open.table"] = {[frame, &data, show](const std::string& t) {
                           std::string error;
                           if (!uidef::form::open(frame, data, t, error)) show(error, trw("Open a table"));
                       }, {},
                       [](const std::string& t) { return t.empty() ? tr("its target names no table.") : std::string(); }};
    a["work.form"] = {[](const std::string& t) { if (g_work) g_work(t); }, {},
                      [](const std::string& t) { return g_no_work ? g_no_work(t) : tr("this app has no work forms."); }};
    a["dot.run"] = {[](const std::string& t) { if (g_dot) g_dot(t); }, {},
                    [](const std::string& t) { return g_no_dot ? g_no_dot(t) : tr("only a house_app can run a Dot program."); }};
    a["help.about"] = {[show, app](const std::string&) { show(app.about, trw("About {app}", {{"app", app.name}})); }, {}, {}};
    a["help.menu"] = {[show, app](const std::string&) {
                          std::string s = app.where;
                          if (!g_problems.empty()) s += "\n\n" + tr("Rows to fix:");
                          for (const auto& p : g_problems) s += "\n- " + p;
                          show(s, trw("About this menu"));
                      }, {}, {}};
    return a;
}

void set_work(std::function<void(const std::string&)> run, std::function<std::string(const std::string&)> refuse) {
    g_work = std::move(run);
    g_no_work = std::move(refuse);
}

void set_dot(std::function<void(const std::string&)> run, std::function<std::string(const std::string&)> refuse) {
    g_dot = std::move(run);
    g_no_dot = std::move(refuse);
}

void run(const std::string& action, const std::string& target) {
    const auto a = g_actions.find(lower(action));
    if (a == g_actions.end() || (a->second.ready && !a->second.ready())) return;
    if (const std::string why = a->second.refuse ? a->second.refuse(target) : std::string(); !why.empty()) {
        uidef::words::tell(nullptr, trw("Not available: {why}", {{"why", why}}), trw("Button"));
        return;
    }
    a->second.run(target);
}

std::vector<std::string> install(wxFrame* frame, const std::vector<Row>& rows, const Actions& actions) {
    Known known;
    for (const auto& [name, a] : actions) known[name] = a.refuse;
    const Plan p = plan(rows, known);
    auto* bar = new wxMenuBar;
    for (const Item& it : p.bar) bar->Append(draw(frame, it.under, actions), text(it.row.caption));
    wxMenuBar* old = frame->GetMenuBar();
    frame->SetMenuBar(bar);
    delete old;
    g_problems = p.problems;
    g_actions = actions;
    return g_problems;
}

} // namespace uidef::menu
