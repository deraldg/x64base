// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: lists that look like report paper: stripes to the edges, and the row selector drawn as holes
// project: project.x64base.gui
// lane: AIF-120, AIF-215
// owner: member.derald
// status: experimental
#include "uidef_paper.hpp"

#include <wx/wx.h>
#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <wx/listctrl.h>

#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <tuple>
#ifdef __WXMSW__
#include <windows.h>
#include <commctrl.h>
#endif

#include "uidef_grid.hpp"
#include "uidef_words_wx.hpp"

namespace uidef::paper {
namespace {

// The window a list draws its rows in: on Windows the list itself.
wxWindow* body_of(wxListCtrl* list) {
#ifdef __WXMSW__
    return list;
#else
    return reinterpret_cast<wxWindow*>(list->m_mainWin);
#endif
}

// Where the rows are, in body_of()'s pixels. Below the last row it goes on in
// the same steps.
struct Rows {
    int first = 0, count = 0;   // the row at the top, and how many there are
    int top = 0, high = 0;
    int left = 0, right = 0;    // of the columns
};

Rows rows_of(wxListCtrl* list) {
    Rows r;
    r.count = list->GetItemCount();
    int wide = 0;
    for (int c = 0; c < list->GetColumnCount(); ++c) wide += list->GetColumnWidth(c);
    wxRect at;
    if (r.count > 0 && list->GetItemRect(r.first = std::max(0L, list->GetTopItem()), at)) {
        r.top = at.y;
        r.high = at.height;
        r.left = at.x;
#ifndef __WXMSW__
        // GetItemRect() counts from the list, whose headings are above the body.
        r.top = body_of(list)->ScreenToClient(list->ClientToScreen(wxPoint(0, at.y))).y;
        r.top -= r.top > 0 && r.top < r.high && r.first == 0 ? r.top : 0;
#endif
    } else {
#ifdef __WXMSW__
        const HWND h = static_cast<HWND>(list->GetHandle());
        RECT head{};
        if (const HWND header = ListView_GetHeader(h); header && ::GetWindowRect(header, &head)) {
            POINT p{head.left, head.bottom};
            ::ScreenToClient(h, &p);
            r.top = p.y;
        }
        r.high = HIWORD(ListView_ApproximateViewRect(h, -1, -1, 2)) - HIWORD(ListView_ApproximateViewRect(h, -1, -1, 1));
        if (r.high < 4) r.high = list->GetCharHeight() + 4;
#else
        int x = 0;
        body_of(list)->GetTextExtent("H", &x, &r.high);
        r.high += 6;   // as wx/generic does for a row
#endif
    }
    r.high = std::max(r.high, 4);   // draw() steps by it
    r.right = r.left + wide;
    return r;
}

bool banded(int row) {
    const int n = uidef::grid::stripe();
    return n > 0 && row / n % 2;
}

// The empty part of the list. each: told about every rectangle that was drawn.
template <class Each> void draw(wxDC& dc, wxListCtrl* list, Each each) {
    const Rows r = rows_of(list);
    const wxSize size = body_of(list)->GetClientSize();
    const bool across = list->HasFlag(wxLC_HRULES), down = list->HasFlag(wxLC_VRULES);
    // The lines as wx has them between the rows.
#ifdef __WXMSW__
    const wxPen line(wxSystemSettings::GetColour(wxSYS_COLOUR_3DLIGHT));
    const int edge = 1;
#else
    const wxPen line(wxSystemSettings::GetColour(wxSYS_COLOUR_3DSHADOW));
    const int edge = 2;
#endif
    for (int row = r.first, y = r.top; y < size.y; ++row, y += r.high) {
        const bool empty = row >= r.count;
        const int x = empty ? 0 : std::max(0, r.right);
        if (x >= size.x) {
            if (r.count - row > 1) { y += (r.count - row - 1) * r.high; row = r.count - 1; }   // straight to the last row
            continue;
        }
        const wxRect at(x, y, size.x - x, std::min(r.high, size.y - y));
#ifdef __WXMSW__
        const int under = y + r.high - 1;   // where wx puts the lines of the other rows
#else
        const int under = y;
#endif
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(banded(row) ? uidef::grid::band_colour() : list->GetBackgroundColour()));
        dc.DrawRectangle(at);
        dc.SetPen(line);
        if (across && under < size.y) dc.DrawLine(x, under, size.x, under);
        if (down && empty)
            for (int c = 0, to = r.left; c < list->GetColumnCount(); ++c) {
                to += list->GetColumnWidth(c);
                dc.DrawLine(to - edge, y, to - edge, y + at.height);
            }
        each(at);
    }
}

std::set<wxListCtrl*> g_watched;

// ---- the row selector ------------------------------------------------------

class Strip final : public wxWindow {
public:
    Strip(wxListCtrl* list, bool left)
        : wxWindow(list->GetParent(), wxID_ANY), list_(list), left_(left) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        fit(list->GetCharHeight() + FromDIP(6));
        SetCursor(wxCursor(wxCURSOR_HAND));
        SetToolTip(uidef::words::trw("Click a hole to select its row"));
        Bind(wxEVT_PAINT, [this](wxPaintEvent&) { paint(); });
        Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { e.Skip(); Refresh(); });
        Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& e) { pick(e.GetY()); });
        // Scrolling, a refill and a selection say nothing to this window.
        Bind(wxEVT_IDLE, [this](wxIdleEvent& e) {
            e.Skip();
            if (!list_ || !IsShownOnScreen()) return;
            const Rows r = rows_of(list_);
            const State now{r.first, r.count, r.top, r.high, chosen(), list_->GetBackgroundColour().GetRGB()};
            if (now != drawn_) { drawn_ = now; fit(r.high); Refresh(); }
        });
    }
    bool AcceptsFocus() const override { return false; }
    void forget() { list_ = nullptr; }

private:
    using State = std::tuple<int, int, int, int, long, wxUint32>;

    long chosen() const { return list_->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED); }
    // The body's pixels to this window's.
    int down_from(int y) const { return ScreenToClient(body_of(list_)->ClientToScreen(wxPoint(0, y))).y; }

    // As wide as a row is high, so the holes grow with the text.
    void fit(int high) {
        if (GetMinWidth() == high) return;
        SetMinSize(wxSize(high, -1));
        if (GetContainingSizer()) GetParent()->Layout();
    }

    void paint() {
        wxAutoBufferedPaintDC dc(this);
        const wxSize size = GetClientSize();
        dc.SetBackground(wxBrush(list_ ? list_->GetBackgroundColour() : GetBackgroundColour()));
        dc.Clear();
        if (!list_) return;
        const Rows r = rows_of(list_);
        const int bottom = down_from(body_of(list_)->GetClientSize().y);
        // The stripes go on to the edge of the paper.
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(uidef::grid::band_colour()));
        for (int row = r.first, y = down_from(r.top); y < bottom; ++row, y += r.high)
            if (banded(row)) dc.DrawRectangle(0, y, size.x, std::min(r.high, bottom - y));
        const wxColour edge = uidef::grid::soft_colour();
        // The perforation between the strip and the page.
        dc.SetPen(wxPen(edge, 1, wxPENSTYLE_DOT));
        const int x = left_ ? size.x - 1 : 0;
        dc.DrawLine(x, 0, x, size.y);
        std::unique_ptr<wxGraphicsContext> g(wxGraphicsContext::Create(dc));
        if (!g) return;
        const long on = chosen();
        const double wide = std::min(r.high * 0.6, size.x * 0.6);
        g->SetPen(wxPen(edge));
        for (int row = r.first, y = down_from(r.top); y + r.high / 2 < bottom; ++row, y += r.high) {
            g->SetBrush(wxBrush(row == on ? wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHT) : uidef::grid::ground_colour()));
            g->DrawEllipse((size.x - wide) / 2, y + (r.high - wide) / 2, wide, wide);
        }
    }

    void pick(int y) {
        if (!list_) return;
        const Rows r = rows_of(list_);
        const int from = down_from(r.top);
        if (y < from) return;
        const long row = r.first + (y - from) / r.high;
        if (row >= r.count) return;
        if (!list_->HasFlag(wxLC_SINGLE_SEL))
            for (long at = chosen(); at >= 0; at = chosen()) list_->SetItemState(at, 0, wxLIST_STATE_SELECTED);
        const long both = wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED;
        list_->SetFocus();
        list_->SetItemState(row, both, both);
    }

    wxListCtrl* list_;
    bool left_;
    State drawn_{};
};

struct Strips { Strip* left = nullptr; Strip* right = nullptr; };
std::map<wxListCtrl*, Strips> g_strips;
std::map<wxListCtrl*, std::string> g_where;   // what each list's screen says
std::string g_chosen, g_usual;

} // namespace

void watch(wxListCtrl* list) {
    if (!list->InReportView() || !g_watched.insert(list).second) return;
    list->Bind(wxEVT_DESTROY, [list](wxWindowDestroyEvent& e) {
        e.Skip();
        if (e.GetEventObject() != list) return;
        g_watched.erase(list);
        g_where.erase(list);
        if (const auto it = g_strips.find(list); it != g_strips.end()) {
            for (Strip* s : {it->second.left, it->second.right}) if (s) s->forget();
            g_strips.erase(it);
        }
    });
    list->Bind(wxEVT_LIST_COL_END_DRAG, [list](wxListEvent& e) { e.Skip(); body_of(list)->Refresh(); });
    wxWindow* body = body_of(list);
#ifdef __WXMSW__
    // Drawn first, and then taken out of what Windows still has to draw, so the
    // list never shows white there for a moment.
    body->Bind(wxEVT_PAINT, [list](wxPaintEvent& e) {
        e.Skip();
        wxClientDC dc(list);
        draw(dc, list, [list](const wxRect& r) {
            const RECT done{r.x, r.y, r.x + r.width, r.y + r.height};
            ::ValidateRect(static_cast<HWND>(list->GetHandle()), &done);
        });
    });
#else
    // The list's own drawing first: it clears the whole window.
    body->Bind(wxEVT_PAINT, [list, body, inside = false](wxPaintEvent& e) mutable {
        if (inside) { e.Skip(); return; }
        inside = true;
        body->GetEventHandler()->ProcessEvent(e);
        inside = false;
        wxPaintDC dc(body);
        draw(dc, list, [](const wxRect&) {});
        e.Skip(false);
    });
#endif
}

void row_selector(wxListCtrl* list, const std::string& where) {
    watch(list);
    if (g_watched.count(list)) g_where[list] = where;
}

void use(const std::string& chosen, const std::string& usual) {
    g_chosen = chosen;
    g_usual = usual;
}

void apply(wxListCtrl* list) {
    if (!g_watched.count(list)) return;
    const auto own = g_where.find(list);
    const std::string& where = !g_chosen.empty() ? g_chosen : own != g_where.end() && !own->second.empty() ? own->second : g_usual;
    const bool left = where == "left" || where == "both", right = where == "right" || where == "both";
    auto it = g_strips.find(list);
    if (it == g_strips.end()) {
        if (!left && !right) return;
        wxSizer* around = list->GetContainingSizer();
        wxSizerItem* place = around ? around->GetItem(list) : nullptr;
        if (!place) return;
        // The list's place in the page now holds strip, list, strip.
        it = g_strips.emplace(list, Strips{new Strip(list, true), new Strip(list, false)}).first;
        auto* three = new wxBoxSizer(wxHORIZONTAL);
        list->SetContainingSizer(nullptr);
        place->AssignSizer(three);
        three->Add(it->second.left, 0, wxEXPAND);
        three->Add(list, 1, wxEXPAND);
        three->Add(it->second.right, 0, wxEXPAND);
    }
    it->second.left->Show(left);
    it->second.right->Show(right);
    list->GetParent()->Layout();
}

} // namespace uidef::paper
