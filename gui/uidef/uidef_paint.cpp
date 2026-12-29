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
#ifdef _WIN32
#include <windows.h>
#endif

#include "uidef_grid.hpp"

namespace uidef::paint {
namespace {

struct Colors { wxColour paper, ground, text, button, button_text; };
Colors g_now;
bool g_on = false;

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

void paint_one(wxWindow* w) {
    if (dynamic_cast<wxListCtrl*>(w) || dynamic_cast<wxTreeCtrl*>(w) || dynamic_cast<wxListBox*>(w)) {
        both(w, g_now.paper, g_now.text);
    } else if (dynamic_cast<wxTextEntry*>(w) || dynamic_cast<wxChoice*>(w)) {
        // A box that cannot be typed in has its own ground (uidef_record.cpp).
        both(w, w->GetBackgroundColour() == uidef::grid::locked_colour() ? uidef::grid::locked_colour() : g_now.paper, g_now.text);
    } else if (dynamic_cast<wxButton*>(w)) {
        add_button(w);
    } else if (dynamic_cast<wxStaticText*>(w)) {
        // The quieter words, such as a box's help, say so themselves.
        if (w->GetForegroundColour() != uidef::grid::soft_colour()) w->SetForegroundColour(g_now.text);
    } else {
        both(w, g_now.ground, g_now.text);
    }
}

void paint_tree(wxWindow* w) {
    paint_one(w);
    if (dynamic_cast<wxListCtrl*>(w)) return;   // its own inner windows
    for (wxWindow* c : w->GetChildren())
        if (!c->IsTopLevel()) paint_tree(c);
}

} // namespace

void use(const uidef::theme::Theme& theme) {
    g_on = !theme.id.empty() && !high_contrast();
    if (!g_on) { uidef::grid::set_look({}); return; }
    const char* const end = uidef::grid::dark_desktop() ? "_Dark" : "_Light";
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
    look.locked = wxColour(mix(g.Red(), t.Red()), mix(g.Green(), t.Green()), mix(g.Blue(), t.Blue()));
    uidef::grid::set_look(look);
}

void apply(wxWindow* top) {
    if (!g_on || !top) return;
    paint_tree(top);
    top->Refresh();
}

} // namespace uidef::paint
