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
#include <wx/accel.h>
#include <wx/bookctrl.h>
#include <wx/textentry.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <set>
#include <utility>

#include "ui_text_settings.hpp"
#include "uidef_data.hpp"
#include "uidef_form.hpp"
#include "uidef_grid.hpp"
#include "xbase.hpp"

namespace uidef::menu {
namespace {

std::vector<std::string> g_problems;   // of the menu now on screen, for help.menu

wxString text(const std::string& s) {
    const wxString w = wxString::FromUTF8(s.c_str());
    return w.empty() && !s.empty() ? wxString(s.c_str(), wxConvISO8859_1) : w;
}

std::string trim(const std::string& s) {
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return {};
    return s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// The caption as read, without its mnemonic mark ("&&" is a real ampersand).
std::string plain(const std::string& caption) {
    std::string out;
    for (std::size_t i = 0; i < caption.size(); ++i) {
        if (caption[i] == '&' && ++i == caption.size()) break;
        out += caption[i];
    }
    return out;
}

std::string named(const Row& r) {
    return "Row " + std::to_string(r.id) + (r.caption.empty() ? "" : " (" + plain(r.caption) + ")");
}

// ---- screens: a path of tab captions, "Inventory / Items" ------------------

wxBookCtrlBase* first_book(wxWindow* w) {
    for (wxWindow* c : w->GetChildren()) {
        if (c->IsTopLevel()) continue;
        if (auto* b = dynamic_cast<wxBookCtrlBase*>(c)) return b;
        if (auto* b = first_book(c)) return b;
    }
    return nullptr;
}

std::vector<std::string> steps_of(const std::string& path) {
    std::vector<std::string> out;
    for (std::size_t at = 0; at <= path.size();) {
        const auto slash = std::min(path.find('/', at), path.size());
        out.push_back(lower(trim(path.substr(at, slash - at))));
        at = slash + 1;
    }
    return out;
}

// Finds the screen, and shows it when `go`. False: there is no such screen.
bool screen(wxFrame* frame, const std::string& path, bool go) {
    std::vector<std::pair<wxBookCtrlBase*, std::size_t>> turns;
    wxWindow* in = frame;
    for (const auto& step : steps_of(path)) {
        wxBookCtrlBase* book = first_book(in);
        if (!book) return false;
        std::size_t p = 0;
        while (p < book->GetPageCount() &&
               lower(std::string(wxStripMenuCodes(book->GetPageText(p)).utf8_str())) != step) ++p;
        if (p == book->GetPageCount()) return false;
        turns.emplace_back(book, p);
        in = book->GetPage(p);
    }
    if (go) for (const auto& [book, p] : turns) book->SetSelection(p);
    return true;
}

// ---- text boxes ------------------------------------------------------------

wxTextEntry* box(wxFrame* frame) {
    wxWindow* w = wxWindow::FindFocus();
    return w && wxGetTopLevelParent(w) == frame ? dynamic_cast<wxTextEntry*>(w) : nullptr;
}

// ---- rows to menus ---------------------------------------------------------

struct Builder {
    wxFrame* frame;
    const Actions& actions;
    std::map<long, std::vector<const Row*>> under;   // parent -> its rows, in order
    std::set<long> placed;
    std::vector<std::pair<wxAcceleratorEntry, std::string>> keys;
    std::vector<std::string> problems;

    void say(const Row& r, const std::string& what) { problems.push_back(named(r) + ": " + what); }

    // The key this row gets, or "" when it cannot have the one it asks for. The
    // rows on screen use plain keys (F2 edits a cell, Delete deletes a row), so
    // a menu may take only a key with Ctrl or Alt, or another function key.
    std::string key_of(const Row& r) {
        if (r.shortcut.empty()) return {};
        wxAcceleratorEntry e;
        const bool read = [&] {
            wxLogNull quiet;   // wx logs a key it does not know; we say it ourselves
            return e.FromString("\t" + text(r.shortcut));
        }();
        if (!read) { say(r, "\"" + r.shortcut + "\" is not a key."); return {}; }
        const bool function = e.GetKeyCode() >= WXK_F1 && e.GetKeyCode() <= WXK_F24;
        if (!(e.GetFlags() & (wxACCEL_CTRL | wxACCEL_ALT)) && (!function || e.GetKeyCode() == WXK_F2)) {
            say(r, "a menu cannot use " + r.shortcut + ", because lists and boxes use it. Add Ctrl or Alt.");
            return {};
        }
        for (const auto& [have, who] : keys)
            if (have.GetFlags() == e.GetFlags() && have.GetKeyCode() == e.GetKeyCode()) {
                say(r, r.shortcut + " is already used by " + who + ".");
                return {};
            }
        keys.emplace_back(e, plain(r.caption));
        return r.shortcut;
    }

    void item(wxMenu* menu, const Row& r) {
        if (r.caption == "-") { menu->AppendSeparator(); return; }
        const auto a = actions.find(lower(r.action));
        std::string why;
        if (r.action.empty()) why = "it has no action, and no row is under it.";
        else if (a == actions.end()) why = "this app has no action named " + r.action + ".";
        else if (a->second.refuse) why = a->second.refuse(r.target);
        const std::string key = why.empty() ? key_of(r) : std::string();
        const int id = wxWindow::NewControlId();
        wxString label = text(r.caption);
        if (!key.empty()) label += "\t" + text(key);
        menu->Append(id, label, text(why.empty() ? r.message : "Not available: " + why));
        if (!why.empty()) { say(r, why); menu->Enable(id, false); return; }
        frame->Bind(wxEVT_MENU, [run = a->second.run, target = r.target](wxCommandEvent&) { run(target); }, id);
        if (a->second.ready)
            frame->Bind(wxEVT_UPDATE_UI, [ready = a->second.ready](wxUpdateUIEvent& e) { e.Enable(ready()); }, id);
    }

    wxMenu* fill(long parent) {
        auto* menu = new wxMenu;
        for (const Row* r : under[parent]) {
            placed.insert(r->id);
            if (r->caption.empty()) { say(*r, "it has no caption, so it is left out."); continue; }
            if (under.count(r->id)) {
                if (!r->action.empty()) say(*r, "it has rows under it, so its action is not used.");
                menu->AppendSubMenu(fill(r->id), text(r->caption), text(r->message));
            }
            else item(menu, *r);
        }
        return menu;
    }
};

} // namespace

Table read(const std::string& path) {
    Table t;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(std::filesystem::path(path), ec)) {
        t.error = "There is no menu table at " + path + ".";
        return t;
    }
    try {
        xbase::DbArea area;
        area.open(path, xbase::DbArea::OpenMode::ReadOnly);
        std::map<std::string, int> at;   // column -> 1-based field
        for (std::size_t i = 0; i < area.fields().size(); ++i)
            at[lower(area.fields()[i].name)] = static_cast<int>(i) + 1;
        for (const char* need : {"menu_id", "parent_id", "ordinal", "caption", "shortcut", "action", "target", "message"})
            if (!at.count(need)) t.error += (t.error.empty() ? "" : ", ") + std::string(need);
        if (!t.error.empty()) { t.error = path + " is not a menu table. It has no column " + t.error + "."; return t; }
        const auto get = [&](const char* c) { return trim(area.get(at[c])); };
        const auto num = [&](const char* c) { return std::strtol(get(c).c_str(), nullptr, 10); };
        for (std::uint64_t n = 1; n <= area.recCount64(); ++n) {
            if (!area.gotoRec64(n) || area.isDeleted()) continue;
            t.rows.push_back({num("menu_id"), num("parent_id"), num("ordinal"), get("caption"), get("shortcut"),
                              get("action"), get("target"), get("message")});
        }
        area.close();
    } catch (const std::exception& e) {
        t.rows.clear();
        t.error = "The menu table " + path + " cannot be read: " + e.what();
        return t;
    }
    if (std::none_of(t.rows.begin(), t.rows.end(), [](const Row& r) { return r.parent == 0 && !r.caption.empty(); }))
        t.error = "The menu table " + path + " has no row for the menu bar (Parent_ID 0).";
    return t;
}

Actions standard_actions(wxFrame* frame, uidef::data::Provider& data, const App& app) {
    using uidef::grid::Do;
    const auto show = [frame, name = app.name](const std::string& what, const wxString& title) {
        wxMessageBox(text(what), title.empty() ? text(name) : title, wxOK | wxICON_INFORMATION, frame);
    };
    const auto row = [frame](Do what) {
        return Action{[frame, what](const std::string&) { uidef::grid::act(frame, what); },
                      [frame] { return uidef::grid::can_act(frame); }, {}};
    };
    const auto letters = [frame](int step) {
        return Action{[frame, step](const std::string&) { uidef_text::step(frame, step); }, {}, {}};
    };
    Actions a;
    a["file.open_table"] = {[frame, &data](const std::string&) { uidef::form::pick(frame, data); }, {}, {}};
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
                            return screen(frame, t, false) ? std::string() : "there is no screen \"" + t + "\".";
                        }};
    // The table is looked for when the item is used: over a server, asking at
    // the start would cost a request for each row.
    a["open.table"] = {[frame, &data, show](const std::string& t) {
                           std::string error;
                           if (!uidef::form::open(frame, data, t, error)) show(error, "Open a table");
                       }, {},
                       [](const std::string& t) { return t.empty() ? std::string("its target names no table.") : std::string(); }};
    a["help.about"] = {[show, app](const std::string&) { show(app.about, "About " + text(app.name)); }, {}, {}};
    a["help.menu"] = {[show, app](const std::string&) {
                          std::string s = app.where;
                          if (!g_problems.empty()) s += "\n\nRows to fix:";
                          for (const auto& p : g_problems) s += "\n- " + p;
                          show(s, "About this menu");
                      }, {}, {}};
    return a;
}

std::vector<std::string> install(wxFrame* frame, const std::vector<Row>& rows, const Actions& actions) {
    Builder b{frame, actions, {}, {}, {}, {}};
    std::map<long, const Row*> by_id;
    std::vector<const Row*> order;
    for (const Row& r : rows) {
        if (r.id == 0) { b.say(r, "it has no Menu_ID, so it is left out."); continue; }
        if (!by_id.emplace(r.id, &r).second) { b.say(r, "another row has the same Menu_ID, so it is left out."); continue; }
        order.push_back(&r);
    }
    std::stable_sort(order.begin(), order.end(), [](const Row* x, const Row* y) {
        return std::pair(x->ordinal, x->id) < std::pair(y->ordinal, y->id);
    });
    for (const Row* r : order) b.under[r->parent].push_back(r);

    auto* bar = new wxMenuBar;
    for (const Row* r : std::vector<const Row*>(b.under[0])) {
        b.placed.insert(r->id);
        if (r->caption.empty() || r->caption == "-") { b.say(*r, "a menu on the bar needs a caption, so it is left out."); continue; }
        if (!b.under.count(r->id)) { b.say(*r, "a menu on the bar needs rows under it, so it is left out."); continue; }
        if (!r->action.empty()) b.say(*r, "it has rows under it, so its action is not used.");
        bar->Append(b.fill(r->id), text(r->caption));
    }
    // Left over: under a row that is not there, or under each other in a ring.
    for (const Row* r : order)
        if (!b.placed.count(r->id))
            b.say(*r, by_id.count(r->parent) ? "the row it is under (" + std::to_string(r->parent) + ") is not on the menu, so it is left out."
                                             : "there is no row " + std::to_string(r->parent) + " for it to be under, so it is left out.");
    wxMenuBar* old = frame->GetMenuBar();
    frame->SetMenuBar(bar);
    delete old;
    g_problems = b.problems;
    return g_problems;
}

} // namespace uidef::menu
