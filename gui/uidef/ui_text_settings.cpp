// @dottalk.file v1
// subsystem: gui
// layer: service
// owns: reading, writing and applying the per-user text size to wx frames, menus, lists and combos (DQ-0118..DQ-0127)
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: candidate
// @dottalk.contract X64BASE_UI_TEXT_SETTINGS_V1
// gui/uidef/ui_text_settings.cpp -- see ui_text_settings.hpp for the contract.
#include "ui_text_settings.hpp"

#include <wx/display.h>
#include <wx/frame.h>
#include <wx/bookctrl.h>
#include <wx/listbox.h>
#include <wx/listctrl.h>
#include <wx/menu.h>
#include <wx/settings.h>
#include <wx/statusbr.h>
#include <wx/textentry.h>
#include <wx/window.h>

#include <nlohmann/json.hpp>


#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>

#include "uidef_words_wx.hpp"

namespace uidef_text {
using uidef::words::trw;
namespace {

namespace fs = std::filesystem;

constexpr int kMin = kSmallest;
constexpr int kMax = kLargest;

struct Settings {
    int size = 0;              // points; 0 = system default
    std::string family;        // "" = system default
    std::string fixed;         // monospace family; "" = system default
};

fs::path file_path() {
#ifdef _WIN32
    if (const char* l = std::getenv("LOCALAPPDATA"); l && *l)
        return fs::path(l) / "x64base" / "ui" / "text_size.json";
    return {};
#else
    if (const char* x = std::getenv("XDG_CONFIG_HOME"); x && *x)
        return fs::path(x) / "x64base" / "ui" / "text_size.json";
    if (const char* h = std::getenv("HOME"); h && *h)
        return fs::path(h) / ".config" / "x64base" / "ui" / "text_size.json";
    return {};
#endif
}

// The whole file as an object; anything missing or bad reads as {}.
nlohmann::json read_object() {
    const fs::path p = file_path();
    if (p.empty()) return nlohmann::json::object();
    std::ifstream in(p, std::ios::binary);
    if (!in) return nlohmann::json::object();
    const nlohmann::json j = nlohmann::json::parse(in, nullptr, /*allow_exceptions=*/false);
    return j.is_object() ? j : nlohmann::json::object();
}

Settings from(const nlohmann::json& j) {
    Settings s;
    if (const auto it = j.find("font_size"); it != j.end() && it->is_number()) {
        const double v = it->get<double>();
        if (v > 0) s.size = std::clamp(static_cast<int>(std::lround(v)), kMin, kMax);
    }
    if (const auto it = j.find("font_family"); it != j.end() && it->is_string()) s.family = it->get<std::string>();
    if (const auto it = j.find("fixed_family"); it != j.end() && it->is_string()) s.fixed = it->get<std::string>();
    return s;
}

// Rewrite the whole file: keys this app does not know are kept. Temp file, then
// replace, so a reader never sees half a file. A failure leaves the old file.
void write_object(nlohmann::json j) {
    const fs::path p = file_path();
    if (p.empty()) return;
    j["version"] = 1;
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    const fs::path tmp = p.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return;
        out << j.dump(2) << "\n";
        if (!out) return;
    }
    fs::rename(tmp, p, ec);
    if (ec) fs::remove(tmp, ec);
}

void save(const Settings& s) {
    nlohmann::json j = read_object();
    if (s.size > 0) j["font_size"] = s.size;
    else j.erase("font_size");
    j["font_family"] = s.family;
    j["fixed_family"] = s.fixed;
    write_object(std::move(j));
}

Settings g_now;
// Each window before any change: its own font, and its kind's toolkit default
// size (read then: on GTK the default follows the live widget, so read after a
// parent changed it reports the new size).
struct Base { wxFont font; int ref = 0; wxSize min; };
std::map<wxWindow*, Base> g_base;

// The size a plain control shows: the main window's own font before any
// change (what the toolkit really gives it), else the system GUI font.
int g_reference = 0;
int system_size() {
    if (g_reference > 0) return g_reference;
    const int pt = wxSystemSettings::GetFont(wxSYS_DEFAULT_GUI_FONT).GetPointSize();
    return pt > 0 ? pt : 9;
}

Base base_of(wxWindow* w) {
    const auto it = g_base.find(w);
    if (it != g_base.end()) return it->second;
    Base b;
    b.font = w->GetFont();
    const wxFont dflt = w->GetDefaultAttributes().font;
    b.ref = dflt.IsOk() ? dflt.GetPointSize() : 0;
    b.min = w->GetMinSize();
    g_base.emplace(w, b);
    w->Bind(wxEVT_DESTROY, [w](wxWindowDestroyEvent& e) {
        if (e.GetEventObject() == w) g_base.erase(w);
        e.Skip();
    });
    return b;
}

void apply_one(wxWindow* w, const Settings& s, int sys) {
    const Base bb = base_of(w);
    const wxFont& base = bb.font;
    if (!base.IsOk()) return;
    wxFont f = base;
    if (s.size > 0) {
        // Each kind of control has its own toolkit default (GTK buttons and
        // tabs are not the list's size). A control at its default gets exactly
        // the chosen size; an authored font keeps its proportion to it.
        const int ref = bb.ref > 0 ? bb.ref : sys;
        const int b = base.GetPointSize() > 0 ? base.GetPointSize() : ref;
        f.SetPointSize(std::max(1, static_cast<int>(std::lround(double(b) * s.size / ref))));
    }
    const bool fixed = base.GetFamily() == wxFONTFAMILY_TELETYPE || base.IsFixedWidth();
    const std::string& face = fixed ? s.fixed : s.family;
    if (!face.empty()) f.SetFaceName(wxString::FromUTF8(face.c_str()));
    const int was = w->GetFont().GetPointSize();
    w->SetFont(f);
    w->InvalidateBestSize();   // buttons and labels re-measure for the new letters
    if (auto* lb = dynamic_cast<wxListBox*>(w)) fit_list(lb);
    // A grid keeps room for its header and a few rows in the new letters, so
    // a page that runs out of room scrolls instead of squeezing a grid to its
    // header (measured: the Cascade lower panel vanished at 24 pt).
    if (dynamic_cast<wxListCtrl*>(w)) {
        const int rows = 5 * (w->GetCharHeight() + 8);
        w->SetMinSize(wxSize(bb.min.x, std::max(bb.min.y, rows)));
    }
    // The status bar keeps the toolkit's height unless told: give it room
    // for one line of the new letters (measured: cut off at 20 pt).
    if (auto* bar = dynamic_cast<wxStatusBar*>(w))
        bar->SetMinHeight(bar->GetCharHeight() + 2 * bar->GetBorderY() + 6);
    // An entry box shows its hint in full at every size: its minimum width
    // follows the hint in the new letters (owner 2026-12-18: the Workbench
    // filter hint was cut off), never below the width it was authored with.
    if (auto* entry = dynamic_cast<wxTextEntry*>(w)) {
        const wxString hint = entry->GetHint();
        if (!hint.empty()) {
            const int need = w->GetTextExtent(hint).x + 3 * w->GetCharWidth();
            w->SetMinSize(wxSize(std::max(bb.min.x, need), bb.min.y));
        }
    }
    // A grid's columns were sized for the old letters: keep them in proportion.
    if (auto* list = dynamic_cast<wxListCtrl*>(w); list && was > 0 && f.GetPointSize() != was) {
        for (int c = 0; c < list->GetColumnCount(); ++c) {
            const int cw = list->GetColumnWidth(c);
            if (cw > 0) list->SetColumnWidth(c, std::max(1, static_cast<int>(std::lround(double(cw) * f.GetPointSize() / was))));
        }
    }
}

void apply_tree(wxWindow* w, const Settings& s, int sys) {
    apply_one(w, s, sys);
    // A list control passes its font to its own header and rows (the generic
    // control's inner windows); setting those one by one left them unequal.
    if (dynamic_cast<wxListCtrl*>(w)) return;
    for (wxWindow* c : w->GetChildren())
        if (!c->IsTopLevel()) apply_tree(c, s, sys);
}

// Every window's own font, read before any is changed: a child with no font
// of its own reports its parent's, so reading after the parent changed took
// the new size as its base (measured: tabs and buttons stuck at the new size
// after Normal text size).
// A page that was hidden when the letters changed measured its controls with
// the old letters (GTK restyles a hidden widget lazily, and wx caches the
// best size): measured, the Workbench Paths page showed squeezed buttons and
// half-height labels at 20 pt. Re-measure a page when it is shown.
void remeasure_tree(wxWindow* w) {
    w->InvalidateBestSize();
    if (dynamic_cast<wxListCtrl*>(w)) return;
    for (wxWindow* c : w->GetChildren())
        if (!c->IsTopLevel()) remeasure_tree(c);
}

#ifdef _WIN32
// Scaling-aware on Windows (owner 2026-12-19, house_dpi_aware.manifest): the
// fonts follow the display's DPI by themselves, but sizes the code gave in
// plain pixels (list column widths, minimum sizes) were written for 96 DPI.
// Scale them once, before anything is measured, so a 150% display does not
// get columns two thirds as wide as their letters.
void scale_for_dpi(wxWindow* w, double f) {
    const wxSize mn = w->GetMinSize();
    if (mn.x > 0 || mn.y > 0)
        w->SetMinSize(wxSize(mn.x > 0 ? static_cast<int>(std::lround(mn.x * f)) : mn.x,
                             mn.y > 0 ? static_cast<int>(std::lround(mn.y * f)) : mn.y));
    if (auto* list = dynamic_cast<wxListCtrl*>(w)) {
        for (int c = 0; c < list->GetColumnCount(); ++c) {
            const int cw = list->GetColumnWidth(c);
            if (cw > 0) list->SetColumnWidth(c, static_cast<int>(std::lround(cw * f)));
        }
        return;
    }
    for (wxWindow* c : w->GetChildren())
        if (!c->IsTopLevel()) scale_for_dpi(c, f);
}
#endif

void capture_tree(wxWindow* w) {
    base_of(w);
    if (dynamic_cast<wxListCtrl*>(w)) return;
    for (wxWindow* c : w->GetChildren())
        if (!c->IsTopLevel()) capture_tree(c);
}

void apply_all(wxWindow* top, const Settings& s) {
    capture_tree(top);
    apply_tree(top, s, system_size());
    top->Layout();
    top->SendSizeEvent();
    top->Refresh();
}

// A top-level window never opens larger than the screen's work area (the
// part the taskbar leaves): at a large text size the sizers ask for more, and
// the pages scroll instead (owner 2026-12-18: the Workbench status bar sat
// under the taskbar).
void fit_screen(wxWindow* top) {
    if (!top || !top->IsTopLevel()) return;
    const int at = wxDisplay::GetFromWindow(top);
    const wxRect area = wxDisplay(at == wxNOT_FOUND ? 0u : static_cast<unsigned>(at)).GetClientArea();
    if (area.IsEmpty()) return;
    const wxSize mn = top->GetMinSize();
    top->SetMinSize(wxSize(mn.x > area.width ? area.width : mn.x, mn.y > area.height ? area.height : mn.y));
    wxRect r = top->GetRect();
    r.width = std::min(r.width, area.width);
    r.height = std::min(r.height, area.height);
    r.x = std::clamp(r.x, area.x, area.GetRight() - r.width + 1);
    r.y = std::clamp(r.y, area.y, area.GetBottom() - r.height + 1);
    if (r != top->GetRect()) top->SetSize(r);
}

// points 0: the system default, which has no families either.
void change(wxFrame* frame, int points) {
    Settings s = g_now;
    if (points == 0) s = Settings{};
    else s.size = std::clamp(points, kMin, kMax);
    g_now = s;
    apply_all(frame, s);
    fit_screen(frame);
    for (wxWindow* c : frame->GetChildren())   // open dialogs too
        if (c->IsTopLevel()) apply_all(c, s);
    save(s);
}

}  // namespace

void fit_list(wxListBox* list) {
    if (!list) return;
    const Base bb = base_of(list);
    int widest = 0;
    for (unsigned i = 0; i < list->GetCount(); ++i)
        widest = std::max(widest, list->GetTextExtent(list->GetString(i)).x);
    const int cap = wxSystemSettings::GetMetric(wxSYS_SCREEN_X) * 2 / 5;
    const int need = widest + 3 * list->GetCharWidth() + wxSystemSettings::GetMetric(wxSYS_VSCROLL_X);
    const int w = std::max(bb.min.x, cap > 0 ? std::min(need, cap) : need);
    if (list->GetMinSize().x == w) return;
    list->SetMinSize(wxSize(w, bb.min.y));
    if (wxWindow* top = wxGetTopLevelParent(list)) top->Layout();
}

Look read_look() {
    const nlohmann::json j = read_object();
    const auto text = [&](const char* key) {
        const auto it = j.find(key);
        return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
    };
    Look out{text("theme"), text("light"), false, text("row_selector"), text("region"), text("date_format"), text("language"), text("time_zone")};
    if (out.light != "light" && out.light != "dark") out.light.clear();
    if (out.selector != "left" && out.selector != "right" && out.selector != "both" && out.selector != "none") out.selector.clear();
    if (const auto it = j.find("grid_lines"); it != j.end() && it->is_boolean()) out.lines = it->get<bool>();
    return out;
}

void keep_look(const Look& look) {
    nlohmann::json j = read_object();
    const auto put = [&](const char* key, const std::string& value) {
        if (value.empty()) j.erase(key);
        else j[key] = value;
    };
    put("theme", look.theme);
    put("light", look.light);
    put("row_selector", look.selector);
    put("region", look.region);
    put("date_format", look.date_format);
    put("language", look.language);
    put("time_zone", look.time_zone);
    if (look.lines) j["grid_lines"] = true;
    else j.erase("grid_lines");
    write_object(std::move(j));
}

int view_menu(const wxMenuBar* bar) {
    const int at = bar->FindMenu("View");
    if (at != wxNOT_FOUND) return at;
    const int own = bar->FindMenu(wxString::FromUTF8(uidef::words::own("&View").c_str()));   // the app's own word for it
    return own != wxNOT_FOUND ? own : bar->FindMenu(trw("&View"));
}

void step(wxFrame* frame, int by) { change(frame, by == 0 ? 0 : std::max(kMin, (g_now.size > 0 ? g_now.size : system_size()) + by)); }

int size() { return g_now.size; }

void set_size(wxFrame* frame, int points) { change(frame, std::max(0, points)); }

void install(wxFrame* frame, bool menu) {
    if (!frame) return;
#ifdef _WIN32
    if (const double f = frame->GetDPIScaleFactor(); f > 1.01) {
        scale_for_dpi(frame, f);
        const wxSize sz = frame->GetSize();   // the authored size is in 96-DPI pixels too
        frame->SetSize(wxSize(static_cast<int>(std::lround(sz.x * f)), static_cast<int>(std::lround(sz.y * f))));
    }
#endif
    g_reference = base_of(frame).font.GetPointSize();
    g_now = from(read_object());
    apply_all(frame, g_now);   // also at the system size: entry hints get their room
    fit_screen(frame);
    frame->CallAfter([frame] { fit_screen(frame); });   // once shown and placed
    frame->Bind(wxEVT_BOOKCTRL_PAGE_CHANGED, [](wxBookCtrlEvent& e) {
        e.Skip();
        auto* book = dynamic_cast<wxBookCtrlBase*>(e.GetEventObject());
        if (!book) return;
        wxWindow* page = book->GetCurrentPage();
        if (!page) return;
        book->CallAfter([page] {
            remeasure_tree(page);
            page->Layout();
            page->SendSizeEvent();
        });
    });

    if (!menu) return;
    wxMenuBar* bar = frame->GetMenuBar();
    if (!bar) { bar = new wxMenuBar; frame->SetMenuBar(bar); }
    // An app that already has a View menu (the Workbench) gets the items there.
    const int at = uidef_text::view_menu(bar);
    wxMenu* view = at != wxNOT_FOUND ? bar->GetMenu(static_cast<size_t>(at)) : new wxMenu;
    if (at != wxNOT_FOUND && view->GetMenuItemCount() > 0) view->AppendSeparator();
    const int up = wxWindow::NewControlId(), down = wxWindow::NewControlId(), normal = wxWindow::NewControlId();
    view->Append(up, trw("&Larger text") + "\tCtrl+=");
    view->Append(down, trw("&Smaller text") + "\tCtrl+-");
    view->Append(normal, trw("&Normal text size") + "\tCtrl+0");
    if (at == wxNOT_FOUND) bar->Append(view, trw("&View"));
    frame->Bind(wxEVT_MENU, [frame](wxCommandEvent&) { step(frame, +1); }, up);
    frame->Bind(wxEVT_MENU, [frame](wxCommandEvent&) { step(frame, -1); }, down);
    frame->Bind(wxEVT_MENU, [frame](wxCommandEvent&) { step(frame, 0); }, normal);
}

void dress(wxWindow* top) {
    if (top && (g_now.size > 0 || !g_now.family.empty() || !g_now.fixed.empty())) {
        capture_tree(top);
        apply_tree(top, g_now, system_size());
        top->Layout();
        top->Fit();
        fit_screen(top);
    }
}

void page(wxWindow* w, const std::function<void()>& make) {
    // A new control takes its first font from its parent, so the page has its
    // own again while they are made: theirs is then read before any change.
    if (const auto it = g_base.find(w); it != g_base.end()) w->SetFont(it->second.font);
    make();
#ifdef _WIN32
    if (const double f = w->GetDPIScaleFactor(); f > 1.01)
        for (wxWindow* c : w->GetChildren())
            if (!c->IsTopLevel()) scale_for_dpi(c, f);
#endif
    capture_tree(w);
    apply_tree(w, g_now, system_size());
}

}  // namespace uidef_text
