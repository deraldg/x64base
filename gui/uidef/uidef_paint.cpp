// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: which part of a theme each kind of control gets
// project: project.x64base.gui
// lane: AIF-120, AIF-215
// owner: member.derald
// status: experimental
#include "uidef_paint.hpp"

#include <wx/wx.h>
#include <wx/bookctrl.h>
#include <wx/listctrl.h>
#include <wx/treectrl.h>
#include <set>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

#include "uidef_grid.hpp"
#include "uidef_paper.hpp"

namespace uidef::paint {
namespace {

struct Colors { wxColour paper, ground, text, button, button_text; };
Colors g_now;
bool g_on = false;
bool g_painted = false;   // some window has a theme's colors: with none they must go again
bool g_lines = false;
std::vector<wxListCtrl*> g_lists;   // the ones apply() came by
// The two colors by which a control says what it is, as they were before the
// last use(): the open windows still have them.
wxColour g_was_locked, g_was_soft;

bool high_contrast() {
#ifdef _WIN32
    HIGHCONTRASTW hc{};
    hc.cbSize = sizeof(hc);
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON);
#else
    return false;
#endif
}

void both(wxWindow* w, const wxColour& ground, const wxColour& text) {
    w->SetBackgroundColour(ground);
    w->SetForegroundColour(text);
}

// A button that cannot be pressed must look like one, and a color given to a
// button hides the system's way of showing that. Nothing is sent when a button
// is enabled or disabled, so each looks when the app is idle.
std::set<wxWindow*> g_buttons;
void paint_button(wxWindow* w) {
    const bool can = w->IsEnabled();
    const wxColour ground = can ? g_now.button : uidef::grid::locked_colour();
    if (w->GetBackgroundColour() == ground) return;
    both(w, ground, can ? g_now.button_text : uidef::grid::soft_colour());
    w->Refresh();
}
void add_button(wxWindow* w) {
    paint_button(w);
    if (!g_buttons.insert(w).second) return;
    w->Bind(wxEVT_IDLE, [w](wxIdleEvent& e) { e.Skip(); if (g_on) paint_button(w); });
    w->Bind(wxEVT_DESTROY, [w](wxWindowDestroyEvent& e) { e.Skip(); if (e.GetEventObject() == w) g_buttons.erase(w); });
}

void lines(wxListCtrl* list) {
    const long flags = wxLC_HRULES | wxLC_VRULES, now = list->GetWindowStyleFlag();
    if (((now & flags) == flags) != g_lines) list->SetWindowStyleFlag(g_lines ? now | flags : now & ~flags);
}

bool locked(const wxWindow* w) {
    const wxColour c = w->GetBackgroundColour();
    return c == uidef::grid::locked_colour() || (g_was_locked.IsOk() && c == g_was_locked);
}
bool soft(const wxWindow* w) {
    const wxColour c = w->GetForegroundColour();
    return c == uidef::grid::soft_colour() || (g_was_soft.IsOk() && c == g_was_soft);
}

// The system's own colors again.
void plain_one(wxWindow* w) {
    const bool entry = dynamic_cast<wxTextEntry*>(w) != nullptr, quiet = dynamic_cast<wxStaticText*>(w) && soft(w);
    const bool shut = entry && locked(w);
    both(w, shut ? uidef::grid::locked_colour() : wxNullColour, quiet ? uidef::grid::soft_colour() : wxNullColour);
}

void paint_one(wxWindow* w) {
    if (dynamic_cast<wxListCtrl*>(w) || dynamic_cast<wxTreeCtrl*>(w) || dynamic_cast<wxListBox*>(w)) {
        both(w, g_now.paper, g_now.text);
    } else if (dynamic_cast<wxTextEntry*>(w) || dynamic_cast<wxChoice*>(w)) {
        // A box that cannot be typed in has its own ground (uidef_record.cpp).
        both(w, locked(w) ? uidef::grid::locked_colour() : g_now.paper, g_now.text);
    } else if (dynamic_cast<wxButton*>(w)) {
        add_button(w);
    } else if (dynamic_cast<wxStaticText*>(w)) {
        // The quieter words, such as a box's help, say so themselves.
        w->SetForegroundColour(soft(w) ? uidef::grid::soft_colour() : g_now.text);
        w->SetBackgroundColour(g_now.ground);
    } else {
        both(w, g_now.ground, g_now.text);
    }
}

void paint_tree(wxWindow* w) {
    if (g_on) paint_one(w);
    else if (g_painted) plain_one(w);
    if (auto* list = dynamic_cast<wxListCtrl*>(w)) {   // its inner windows are its own
        lines(list);
        g_lists.push_back(list);
        if (g_on || g_painted) uidef::grid::repaint(list);
        return;
    }
    for (wxWindow* c : w->GetChildren())
        if (!c->IsTopLevel()) paint_tree(c);
}

} // namespace

void use(const uidef::theme::Theme& theme, const std::string& ends, bool lines) {
    g_was_locked = uidef::grid::locked_colour();
    g_was_soft = uidef::grid::soft_colour();
    g_lines = lines;
    g_on = !theme.id.empty() && !high_contrast();
    if (!g_on) { uidef::grid::set_look({}); return; }
    const char* const end = ends == "dark" || (ends != "light" && uidef::grid::dark_desktop()) ? "_Dark" : "_Light";
    const auto color = [&](const char* part) { return wxColour(wxString::FromUTF8(theme.colors.at(std::string(part) + end).c_str())); };
    g_now = {color("Paper"), color("Background"), color("Text"), color("Button"), color("Button_Text")};
    // A box that cannot be typed in: the ground of the window with a little of
    // the text's color in it, so it is neither the window nor a box to type in.
    const auto mix = [](unsigned char a, unsigned char b) { return static_cast<unsigned char>((a * 88 + b * 12) / 100); };
    const wxColour& g = g_now.ground;
    const wxColour& t = g_now.text;
    uidef::grid::Look look;
    look.on = true;
    look.stripe = theme.stripe;
    look.paper = g_now.paper;
    look.band = color("Stripe");
    look.soft = color("Soft_Text");
    look.ground = g_now.ground;
    look.locked = wxColour(mix(g.Red(), t.Red()), mix(g.Green(), t.Green()), mix(g.Blue(), t.Blue()));
    uidef::grid::set_look(look);
}

bool on() { return g_on; }

void apply(wxWindow* top) {
    if (!top) return;
    if (g_on) g_painted = true;
    g_lists.clear();
    paint_tree(top);
    // Afterwards: a row selector is a new window beside its list.
    for (wxListCtrl* list : g_lists) uidef::paper::apply(list);
    top->Refresh();
}

void apply_all() {
    for (wxWindow* top : wxTopLevelWindows) apply(top);
    g_painted = g_on;
    g_was_locked = g_was_soft = wxColour();
}

} // namespace uidef::paint
