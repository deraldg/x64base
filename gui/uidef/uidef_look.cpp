// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: the look a person picks in a desktop app: theme, light or dark, grid lines
// project: project.x64base.gui
// lane: AIF-120, AIF-215
// owner: member.derald
// status: experimental
#include "uidef_look.hpp"

#include <wx/wx.h>

#include <cctype>
#include <functional>
#include <iostream>
#include <utility>
#include <vector>

#include "ui_text_settings.hpp"
#include "uidef_paint.hpp"
#include "uidef_paper.hpp"
#include "uidef_theme.hpp"

namespace uidef::look {
namespace {

const char* const kNone = "none";
std::string g_path, g_own;
uidef_text::Look g_look;
std::vector<std::pair<std::string, std::string>> g_themes;

wxString text(const std::string& s) { return wxString::FromUTF8(s.c_str()); }
bool same(const std::string& a, const std::string& b) { return text(a).CmpNoCase(text(b)) == 0; }

bool there(const std::string& id) {
    for (const auto& t : g_themes) if (same(t.first, id)) return true;
    return false;
}

// The theme in use: the person's, when this table has it, else the app's own.
std::string now() {
    if (g_look.theme == kNone) return {};
    return !g_look.theme.empty() && there(g_look.theme) ? g_look.theme : g_own;
}

void use() {
    const std::string id = now();
    const auto theme = uidef::theme::read(g_path, id);
    for (const auto& p : theme.problems) std::cout << "uidef_look: " << p << std::endl;
    std::cout << "uidef_look: " << (theme.id.empty() ? "the system's colors" : "theme " + theme.id + " from " + g_path) << std::endl;
    uidef::paint::use(theme, g_look.light, g_look.lines);
    uidef::paper::use(g_look.selector, uidef::paint::on() ? "left" : kNone);
}

} // namespace

void start(const std::string& path, const std::string& own) {
    g_path = path;
    g_own = own;
    g_themes = uidef::theme::all(path);
    g_look = uidef_text::read_look();
    use();
}

void menu(wxFrame* frame) {
    wxMenuBar* bar = frame ? frame->GetMenuBar() : nullptr;
    if (!bar) return;
    auto* colors = new wxMenu;
    // One item of a group: checked says whether it is the one in use now.
    wxMenu* into = colors;
    const auto add = [&](wxItemKind kind, const wxString& label, const wxString& help,
                         std::function<bool()> checked, std::function<void()> pick, bool themed = false) {
        const int id = wxWindow::NewControlId();
        into->Append(id, label, help, kind);
        frame->Bind(wxEVT_MENU, [pick](wxCommandEvent&) {
            // Another app may have written the file since this one read it.
            g_look = uidef_text::read_look();
            pick();
            uidef_text::keep_look(g_look);
            use();
            uidef::paint::apply_all();
        }, id);
        frame->Bind(wxEVT_UPDATE_UI, [checked, themed](wxUpdateUIEvent& e) {
            e.Enable(!themed || uidef::paint::on());
            if (checked()) e.Check(true);
            else if (e.IsCheckable() && !themed) e.Check(false);
        }, id);
    };
    for (const auto& [id, title] : g_themes)
        add(wxITEM_RADIO, text(title) + (same(id, g_own) ? " (this app's own)" : ""), "Use these colors in every house app",
            [id = id] { return same(now(), id); }, [id = id] { g_look.theme = same(id, g_own) ? "" : id; });
    add(wxITEM_RADIO, "No theme", "Use the colors of this computer", [] { return now().empty(); }, [] { g_look.theme = kNone; });
    colors->AppendSeparator();
    for (const auto& [value, label] : {std::pair<const char*, const char*>{"", "System default"}, {"light", "Light"}, {"dark", "Dark"}})
        add(wxITEM_RADIO, label, "Which of the theme's two sets of colors to use",
            [value = std::string(value)] { return g_look.light == value; }, [value = std::string(value)] { g_look.light = value; }, true);
    colors->AppendSeparator();
    add(wxITEM_CHECK, "Grid lines", "Lines around every row and column of a list", [] { return g_look.lines; }, [] { g_look.lines = !g_look.lines; });
    into = new wxMenu;
    for (const auto& [value, label] : {std::pair<const char*, const char*>{"", "As the screen says"}, {"none", "None"}, {"left", "Left"}, {"right", "Right"}, {"both", "Both"}})
        add(wxITEM_RADIO, label, "One hole for each row; click it to select the row",
            [value = std::string(value)] { return g_look.selector == value; }, [value = std::string(value)] { g_look.selector = value; });
    colors->AppendSubMenu(into, "Row selector", "The holes beside a list, one for each row");

    const int at = bar->FindMenu("View");
    wxMenu* view = at != wxNOT_FOUND ? bar->GetMenu(static_cast<size_t>(at)) : new wxMenu;
    if (view->GetMenuItemCount() > 0) view->AppendSeparator();
    view->AppendSubMenu(colors, "&Colors", "Theme, light or dark, and grid lines");
    if (at == wxNOT_FOUND) bar->Append(view, "&View");
}

} // namespace uidef::look
