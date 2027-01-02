// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: the look a person picks in a desktop app: theme, light or dark, grid lines, and the Preferences window
// project: project.x64base.gui
// lane: AIF-120, AIF-215
// owner: member.derald
// status: experimental
#include "uidef_look.hpp"

#include <wx/wx.h>
#include <wx/uilocale.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>
#include <utility>
#include <vector>

#include "help/helpdata_messages.hpp"
#include "ui_text_settings.hpp"
#include "uidef_grid.hpp"
#include "uidef_paint.hpp"
#include "uidef_paper.hpp"
#include "uidef_prefs.hpp"
#include "uidef_record.hpp"
#include "uidef_region.hpp"
#include "uidef_theme.hpp"
#include "uidef_words_wx.hpp"
#include "uidef_zone.hpp"

namespace uidef::look {
using uidef::words::tr;
using uidef::words::trw;
namespace {

const char* const kNone = "none";
std::string g_path, g_own;
uidef_text::Look g_look;
std::vector<std::pair<std::string, std::string>> g_themes;
std::string g_prefs;
std::vector<std::string> g_pieces;
std::string g_region, g_computer;   // the app row's Region; empty = the app has no such piece
uidef::region::Table g_regions;
std::string g_zone, g_clock;         // the app row's Time_Zone, and this computer's zone
std::string g_language;             // the app row's Language; empty = the app has no such piece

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

uidef::region::Wishes wishes() { return {g_region, g_computer, g_look.region, g_look.date_format}; }

void use_region() {
    if (!g_region.empty()) uidef::grid::set_style(uidef::region::style(g_regions, wishes()));
}

// A change of the region or the date format: no color changes, but every value does.
void change_region(const std::function<void()>& pick) {
    g_look = uidef_text::read_look();
    pick();
    uidef_text::keep_look(g_look);
    use_region();
    uidef::record::read_all_again();
}

void use_zone() {
    if (g_zone.empty()) return uidef::grid::set_moment({});
    const std::string zone = uidef::zone::chosen(g_zone, g_clock, g_look.time_zone);
    uidef::grid::set_moment([zone](const std::string& stored, const std::string& picture, const cli::picture::Style& style, std::string& text) {
        if (!uidef::zone::is_moment(picture)) return false;
        text = uidef::zone::shown(stored, picture, zone, style);
        return true;
    });
}

// Every change of the look, from the menu or the Preferences window, is made here.
void change(const std::function<void()>& pick) {
    g_look = uidef_text::read_look();   // another app may have written the file since this one read it
    pick();
    uidef_text::keep_look(g_look);
    use();
    uidef::paint::apply_all();
}

void pick_theme(const std::string& id) { g_look.theme = same(id, g_own) ? "" : id; }

// Room for every line in the letters of now. Once more when the system has
// taken the new letters in: GTK restyles a window late, and a control then
// measures itself again (ui_text_settings.cpp, remeasure_tree).
void refit(wxDialog* window) {
    const auto fit = [window] {
        for (wxWindow* c : window->GetChildren()) c->InvalidateBestSize();
        window->SetMinSize(wxDefaultSize);
        window->Fit();
    };
    fit();
    window->CallAfter(fit);
}

// What this computer asks for, of: language, region. Windows: the person's display
// language, "Regional format". Elsewhere: LC_ALL and its companions.
std::string computer(const wxString& system, const char* part) {
    std::string out(system.utf8_str());
    for (const char* name : {"LC_ALL", part, "LANG"})   // Linux without that locale's files: what it was asked for
        if (const char* said = std::getenv(name); out.empty() && said) out = said;
    return out;
}

// A code there are words in, or "" for a language there are none in.
std::string spoken(const std::string& code) {
    const std::string own = dottalk::helpdata::normalize_locale(code.substr(0, code.find_first_of(".@")));
    for (const auto& l : uidef::words::generated::kLanguages) if (own == l.code) return own;
    return {};
}

// The language when the person picked none: the row's, or with auto this computer's, or English.
std::string own_language() {
    std::string code = g_language;
    if (code == "auto") {
        const auto asked = wxUILocale::GetPreferredUILanguages();
        code = computer(asked.empty() ? wxString() : asked[0], "LC_MESSAGES");
    }
    code = spoken(code);
    return code.empty() ? uidef::words::generated::kLanguages[0].code : code;
}

const char* language_name(const std::string& code) {
    for (const auto& l : uidef::words::generated::kLanguages) if (code == l.code) return l.name;
    return "";
}

// One line of the Preferences window: what can be picked, the one in use now,
// and what picking does. The first choice, "", is the row's Unset.
struct Line {
    std::vector<std::pair<std::string, std::string>> choices;
    std::function<std::string()> now;
    std::function<void(const std::string&)> pick;
};

Line line(wxFrame* frame, const uidef::prefs::Pref& p) {
    Line out;
    for (const auto& [value, words] : p.choices) out.choices.emplace_back(value, tr(words));
    std::string unset = tr(p.unset);
    if (p.id == "TEXT_SIZE") {
        for (int n = uidef_text::kSmallest; n <= uidef_text::kLargest; ++n) out.choices.emplace_back(std::to_string(n), tr("{n} points", {{"n", std::to_string(n)}}));
        out.now = [] { return uidef_text::size() > 0 ? std::to_string(uidef_text::size()) : std::string(); };
        out.pick = [frame](const std::string& v) { uidef_text::set_size(frame, std::atoi(v.c_str())); };
    } else if (p.id == "THEME") {
        for (const auto& t : g_themes) {
            if (same(t.first, g_own)) unset += " (" + tr(t.second) + ")";
            else out.choices.emplace_back(t.first, tr(t.second));
        }
        out.choices.emplace_back(kNone, tr("No theme"));
        out.now = [] { return g_look.theme == kNone ? std::string(kNone) : same(now(), g_own) ? std::string() : now(); };
        out.pick = [](const std::string& v) { change([v] { pick_theme(v); }); };
    } else if (p.id == "GRID_LINES") {
        out.now = [] { return std::string(g_look.lines ? "on" : ""); };
        out.pick = [](const std::string& v) { change([v] { g_look.lines = !v.empty(); }); };
    } else if (p.id == "REGION") {
        const auto like = [](const uidef::region::Region& r) {
            return tr(r.title) + ": " + uidef::region::day_like(r.style) + ", " + uidef::region::number_like(r.style);
        };
        for (const auto& r : g_regions.rows) out.choices.emplace_back(r.id, like(r));
        std::sort(out.choices.begin(), out.choices.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
        if (const auto* r = uidef::region::own(g_regions, wishes())) unset += ": " + tr(r->title);
        out.now = [] { return g_look.region; };
        out.pick = [](const std::string& v) { change_region([v] { g_look.region = v; }); };
    } else if (p.id == "TIME_ZONE") {
        unset += ": " + uidef::zone::title(uidef::zone::chosen(g_zone, g_clock, {}));
        for (const auto& name : uidef::zone::names()) out.choices.emplace_back(name, uidef::zone::title(name));
        out.now = [] { return g_look.time_zone.empty() || !uidef::zone::known(g_look.time_zone) ? std::string() : uidef::zone::present_name(g_look.time_zone); };
        out.pick = [](const std::string& v) {
            g_look = uidef_text::read_look();
            g_look.time_zone = v;
            uidef_text::keep_look(g_look);
            use_zone();
            uidef::record::read_all_again();
        };
    } else if (p.id == "LANGUAGE") {
        // Each language by its own name, whatever the app speaks now.
        unset += ": " + std::string(language_name(own_language()));
        for (const auto& l : uidef::words::generated::kLanguages) out.choices.emplace_back(l.code, l.name);
        out.now = [] { return g_look.language; };
        // Every window is made already, so the words change at the next start.
        out.pick = [](const std::string& v) { g_look = uidef_text::read_look(); g_look.language = v; uidef_text::keep_look(g_look); };
    } else if (p.id == "DATE_FORMAT") {
        auto w = wishes();
        for (auto& [value, words] : out.choices) {
            w.format = value;
            words += ": " + uidef::region::day_like(uidef::region::style(g_regions, w));
        }
        w.format.clear();
        unset += ": " + uidef::region::day_like(uidef::region::style(g_regions, w));
        out.now = [] { return g_look.date_format; };
        out.pick = [](const std::string& v) { change_region([v] { g_look.date_format = v; }); };
    } else {
        std::string uidef_text::Look::*const part = p.id == "LIGHT" ? &uidef_text::Look::light : &uidef_text::Look::selector;
        out.now = [part] { return g_look.*part; };
        out.pick = [part](const std::string& v) { change([part, v] { g_look.*part = v; }); };
    }
    out.choices.insert(out.choices.begin(), {"", unset});
    return out;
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
        frame->Bind(wxEVT_MENU, [pick](wxCommandEvent&) { change(pick); }, id);
        frame->Bind(wxEVT_UPDATE_UI, [checked, themed](wxUpdateUIEvent& e) {
            e.Enable(!themed || uidef::paint::on());
            if (checked()) e.Check(true);
            else if (e.IsCheckable() && !themed) e.Check(false);
        }, id);
    };
    for (const auto& [id, title] : g_themes)
        add(wxITEM_RADIO, same(id, g_own) ? trw("{theme} (this app's own)", {{"theme", tr(title)}}) : trw(title), trw("Use these colors in every house app"),
            [id = id] { return same(now(), id); }, [id = id] { pick_theme(id); });
    add(wxITEM_RADIO, trw("No theme"), trw("Use the colors of this computer"), [] { return now().empty(); }, [] { g_look.theme = kNone; });
    colors->AppendSeparator();
    for (const auto& [value, label] : {std::pair<const char*, const char*>{"", "System default"}, {"light", "Light"}, {"dark", "Dark"}})
        add(wxITEM_RADIO, trw(label), trw("Which of the theme's two sets of colors to use"),
            [value = std::string(value)] { return g_look.light == value; }, [value = std::string(value)] { g_look.light = value; }, true);
    colors->AppendSeparator();
    add(wxITEM_CHECK, trw("Grid lines"), trw("Lines around every row and column of a list"), [] { return g_look.lines; }, [] { g_look.lines = !g_look.lines; });
    into = new wxMenu;
    for (const auto& [value, label] : {std::pair<const char*, const char*>{"", "As the screen says"}, {"none", "None"}, {"left", "Left"}, {"right", "Right"}, {"both", "Both"}})
        add(wxITEM_RADIO, trw(label), trw("One hole for each row; click it to select the row"),
            [value = std::string(value)] { return g_look.selector == value; }, [value = std::string(value)] { g_look.selector = value; });
    colors->AppendSubMenu(into, trw("Row selector"), trw("The holes beside a list, one for each row"));

    const int at = uidef_text::view_menu(bar);
    wxMenu* view = at != wxNOT_FOUND ? bar->GetMenu(static_cast<size_t>(at)) : new wxMenu;
    if (view->GetMenuItemCount() > 0) view->AppendSeparator();
    view->AppendSubMenu(colors, trw("&Colors"), trw("Theme, light or dark, and grid lines"));
    if (at == wxNOT_FOUND) bar->Append(view, trw("&View"));
}

void preferences_from(const std::string& path, std::vector<std::string> pieces) {
    g_prefs = path;
    g_pieces = std::move(pieces);
}

void regions_from(const std::string& path, const std::string& own) {
    g_regions = uidef::region::read(path);
    for (const auto& p : g_regions.problems) std::cout << "uidef_look: " << p << std::endl;
    if (!g_regions.error.empty()) std::cout << "uidef_look: " << g_regions.error << " Dates and numbers look as they do without a region." << std::endl;
    g_region = own;
    g_computer = computer(wxUILocale::GetSystemLocaleId().GetName(), "LC_TIME");
    g_look = uidef_text::read_look();
    const auto* r = uidef::region::chosen(g_regions, wishes());
    std::cout << "uidef_look: the region is " << (r ? r->id : "not known") << " (the app says " << own << ", this computer "
              << (g_computer.empty() ? "nothing" : g_computer) << ")" << std::endl;
    use_region();
}

void zone_from(const std::string& own) {
    g_zone = own;
    g_clock = uidef::zone::computer();
    g_look = uidef_text::read_look();
    if (!own.empty())
        std::cout << "uidef_look: the time zone is " << uidef::zone::chosen(g_zone, g_clock, g_look.time_zone) << " (the app says " << own << ", this computer "
                  << (g_clock.empty() ? "nothing" : g_clock) << ")" << (uidef::zone::listed() ? "" : "; this system has no list of time zones, so times read as UTC") << std::endl;
    use_zone();
}

void language_from(const std::string& own) {
    g_language = own;
    if (own.empty()) return;
    const std::string wish = uidef_text::read_look().language, picked = wish.empty() ? wish : spoken(wish);
    const std::string code = picked.empty() ? own_language() : picked;
    uidef::words::use(code);
    std::cout << "uidef_look: the language is " << code << " (the app says " << own << ")" << std::endl;
}

std::string no_preferences() { return uidef::prefs::read(g_prefs, g_pieces).error; }

wxDialog* preferences_window(wxFrame* frame) {
    const auto table = uidef::prefs::read(g_prefs, g_pieces);
    for (const auto& p : table.problems) std::cout << "uidef_look: " << p << std::endl;
    if (!table.error.empty()) return nullptr;
    g_look = uidef_text::read_look();
    auto* window = new wxDialog(frame, wxID_ANY, trw("Preferences"));
    auto* all = new wxBoxSizer(wxVERTICAL);
    auto* lines = new wxFlexGridSizer(2, wxSize(window->FromDIP(16), window->FromDIP(10)));
    lines->AddGrowableCol(1);
    auto boxes = std::make_shared<std::vector<std::pair<wxChoice*, uidef::prefs::Pref>>>();
    for (const auto& p : table.rows) {
        const Line l = line(frame, p);
        auto* label = new wxStaticText(window, wxID_ANY, trw(p.caption) + ":");
        auto* box = new wxChoice(window, wxID_ANY);
        box->SetName(text(p.id));
        box->SetToolTip(trw(p.message));
        label->SetToolTip(trw(p.message));
        const std::string current = l.now();
        int at = 0;
        for (const auto& [value, words] : l.choices) {
            box->Append(text(words));
            if (same(value, current)) at = static_cast<int>(box->GetCount()) - 1;
        }
        box->SetSelection(at);
        boxes->emplace_back(box, p);
        box->Bind(wxEVT_CHOICE, [window, frame, boxes, l](wxCommandEvent& e) {
            l.pick(l.choices.at(static_cast<std::size_t>(e.GetSelection())).first);
            // "Same as the region: 31.12.2026" says another date after another region.
            for (const auto& [other, pref] : *boxes)
                if (const wxString words = text(line(frame, pref).choices.front().second); other->GetString(0) != words) {
                    const int was = other->GetSelection();
                    other->SetString(0, words);
                    other->SetSelection(was);
                }
            refit(window);
        });
        // Light or dark is a choice between a theme's two sets of colors.
        if (p.id == "LIGHT") box->Bind(wxEVT_UPDATE_UI, [](wxUpdateUIEvent& e) { e.Enable(uidef::paint::on()); });
        lines->Add(label, 0, wxALIGN_CENTER_VERTICAL);
        lines->Add(box, 1, wxEXPAND);
    }
    const int gap = window->FromDIP(14);
    all->Add(lines, 1, wxEXPAND | wxALL, gap);
    wxString below = trw("A change shows at once, and holds for every house app\nthat you start on this computer.");
    if (!g_language.empty()) below += "\n" + trw("Another language shows when the app starts again.");
    if (uidef::words::column() != 0) below += "\n" + trw("These words were translated by a machine, and no native speaker has checked them.");
    auto* note = new wxStaticText(window, wxID_ANY, below);
    note->Wrap(window->FromDIP(460));
    all->Add(note, 0, wxLEFT | wxRIGHT | wxBOTTOM, gap);
    all->Add(window->CreateButtonSizer(wxCLOSE), 0, wxEXPAND | wxBOTTOM, gap / 2);
    uidef::words::name_buttons(window);
    window->SetEscapeId(wxID_CLOSE);
    window->SetSizerAndFit(all);
    uidef_text::dress(window);
    uidef::paint::apply(window);
    refit(window);
    window->CentreOnParent();
    return window;
}

void preferences(wxFrame* frame) {
    wxDialog* window = preferences_window(frame);
    if (!window) return;
    window->ShowModal();
    window->Destroy();
}

} // namespace uidef::look
