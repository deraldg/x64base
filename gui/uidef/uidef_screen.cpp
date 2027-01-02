// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: drawing a designed screen's window from its table when an app starts
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_screen.cpp -- see uidef_screen.hpp. The order of the calls is
// uidef_wx.py's; a change to one is a change to the other.
#include "uidef_screen.hpp"
#include "uidef_paper.hpp"

#include <wx/wx.h>
#include <wx/listctrl.h>
#include <wx/notebook.h>
#include <wx/scrolwin.h>
#include <wx/wrapsizer.h>

#include <algorithm>
#include <cctype>
#include <iostream>
#include <memory>
#include <sstream>
#include <vector>

#include "uidef_data.hpp"
#include "uidef_document.hpp"
#include "uidef_grid.hpp"
#include "uidef_record.hpp"

// The host's window half (wx_host.cpp): the icon and title, then the menu bar
// and the text size.
extern "C" void uidef_host_frame(wxFrame* frame);
extern "C" void uidef_host_frame_ready(wxFrame* frame);

namespace uidef::screen {
namespace {

using uidef::document::Document;
using uidef::document::Object;

std::vector<std::unique_ptr<uidef::data::Cursor>> g_cursors;

wxString text(const std::string& s) {
    const wxString w = wxString::FromUTF8(s.c_str());
    return w.empty() && !s.empty() ? wxString(s.c_str(), wxConvISO8859_1) : w;
}
std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// One list, as the lists under it need to know it.
struct List {
    std::string id, table;                 // table: its alias in capitals
    wxListCtrl* control;
    uidef::data::Cursor* cursor;
    int slot, rows;
    std::vector<std::string> above;        // the pages and the window it is in, nearest first
};

class Builder : public std::enable_shared_from_this<Builder> {
public:
    Builder(const Document& doc, uidef::data::Provider& data, Press press) : doc_(doc), data_(data), press_(std::move(press)) {}

    wxFrame* window() {
        const Object& o = doc_.objects.at(doc_.form);
        const std::string caption = o.prop("caption");
        for (const auto& [id, part] : doc_.objects) {
            lists_in_all_ += part.kind == "grid";
            status_ = status_ || part.kind == "statusbar";
        }
        frame_ = new wxFrame(nullptr, wxID_ANY, text(caption.empty() ? "UIDEF" : caption), wxDefaultPosition,
                             wxSize(o.place("origin_width", 620), o.place("origin_height", 420) + 40));
        uidef_host_frame(frame_);
        wxWindow* inside = frame_;
        if (!doc_.record_fields.empty()) {
            // The boxes stand in a scrolled panel: the Tab key moves between
            // them there, and not in a bare frame on Windows.
            auto* body = new wxScrolledWindow(frame_);
            body->SetScrollRate(10, 10);
            inside = body;
            record_ = &uidef::record::form(frame_, data_, upper(doc_.record_alias) + ".*", doc_.slot(doc_.record_alias),
                                           upper(doc_.record_alias), true);
        }
        wxSizer* sizer = children(o, inside);
        if (record_ && sizer && !buttons_) add(sizer, uidef::record::buttons(*record_, inside), 0, false);
        if (sizer) inside->SetSizer(sizer);
        if (frame_->GetStatusBar()) {
            if (lists_in_all_ == 1 && lists_.size() == 1) frame_->SetStatusText(text(lists_.front().cursor->status(0)));
            else if (lists_in_all_ > 1) {
                follow(0);
                uidef::grid::make_shown(frame_);
                uidef::grid::status_follow(frame_);
            }
        }
        if (sizer) frame_->Layout();
        uidef_host_frame_ready(frame_);
        if (record_) uidef::record::start(*record_, inside);
        frame_->Show();
        if (!lists_.empty()) uidef::grid::fill_start(frame_);
        return frame_;
    }

private:
    static void add(wxSizer* to, wxWindow* w, int weight, bool fill) {
        to->Add(w, weight, wxALL | (fill ? wxEXPAND : 0), 6);
    }

    // A page that holds a list itself, not only on tabs of its own, is made when
    // it is first shown, with all it holds: a list follows only lists on its
    // page or a page around it, so none is left waiting for one of another
    // page (uidef_wx.py makes the same choice).
    bool made_later(const Object& page) const {
        return !record_ && !making_ && lists_in_all_ > 1 && status_ && holds_list(page);
    }
    bool holds_list(const Object& o) const {
        const auto kids = doc_.children.find(o.id);
        if (kids == doc_.children.end()) return false;
        for (const auto& c : kids->second) {
            const Object& kid = doc_.objects.at(c);
            if (kid.kind == "grid" || (kid.kind != "page" && kid.kind != "pageset" && holds_list(kid))) return true;
        }
        return false;
    }

    // The parts inside one, and the sizer they are in; null when each stands
    // where its ORIGIN says.
    wxSizer* children(const Object& o, wxWindow* owner) {
        const auto kids = doc_.children.find(o.id);
        const bool flows = o.flow == "row" || o.flow == "column";
        bool placed = kids == doc_.children.end();
        if (!placed) for (const auto& c : kids->second) placed = placed || !doc_.objects.at(c).origin.empty();
        // A row of buttons goes on to a second line when the window or a longer
        // language leaves too little room. 0: the last button keeps its size.
        bool buttons = o.flow == "row" && kids != doc_.children.end();
        if (buttons) for (const auto& c : kids->second) buttons = buttons && doc_.objects.at(c).kind == "button";
        wxSizer* sizer = !flows && placed ? nullptr
                         : buttons        ? static_cast<wxSizer*>(new wxWrapSizer(wxHORIZONTAL, 0))
                                          : new wxBoxSizer(o.flow == "row" ? wxHORIZONTAL : wxVERTICAL);
        if (kids != doc_.children.end())
            for (const auto& c : kids->second) part(doc_.objects.at(c), owner, sizer, o.flow == "free");
        return sizer;
    }

    void part(const Object& o, wxWindow* parent, wxSizer* sizer, bool free) {
        const wxPoint at = free && o.placed() ? wxPoint(o.place("origin_left"), o.place("origin_top")) : wxDefaultPosition;
        wxSize size = wxDefaultSize;
        const bool own_size = o.kind == "label" || o.kind == "check" || o.kind == "button" || o.kind == "page";   // its words give its size
        if (free && o.placed() && o.origin.count("origin_width") && !own_size) size = wxSize(o.place("origin_width"), -1);
        if (const std::string mask = o.prop("mask"); !mask.empty() && !own_size && size == wxDefaultSize)
            size = wxSize(7 * static_cast<int>(mask.size()) + 10, -1);

        const auto bound = doc_.record_fields.find(o.id);
        const std::string field = bound == doc_.record_fields.end() ? std::string() : bound->second;
        wxWindow* made = nullptr;
        if (o.kind == "statusbar") {
            status_bar(o);
            return;
        } else if (o.kind == "grid") {
            made = list(o, parent, at, size);
        } else if (o.kind == "label") {
            made = new wxStaticText(parent, wxID_ANY, text(o.prop("caption")), at, size);
        } else if (o.kind == "button") {
            auto* button = new wxButton(parent, wxID_ANY, text(o.prop("caption")), at, size);
            button->SetToolTip(text(o.prop("message")));
            button->Bind(wxEVT_BUTTON, [press = press_, action = o.prop("action"), target = o.prop("target")](wxCommandEvent&) {
                if (press) press(action, target);
            });
            made = button;
        } else if (o.kind == "check") {
            auto* box = new wxCheckBox(parent, wxID_ANY, text(o.prop("caption")), at, size);
            if (!field.empty()) uidef::record::box(*record_, box, field, o.on("readonly"));
            made = box;
        } else if (o.kind == "text") {
            const bool many = o.on("multiline");
            long style = field.empty() && !many ? 0 : many ? wxTE_MULTILINE : wxTE_PROCESS_ENTER;
            if (style && o.prop("alignment") == "1") style |= wxTE_RIGHT;
            if (many) size = wxSize(o.place("origin_width", 290), o.place("origin_height", 48));
            auto* box = new wxTextCtrl(parent, wxID_ANY, wxEmptyString, at, size, style);
            if (!field.empty()) uidef::record::box(*record_, box, field, o.on("readonly"));
            made = box;
        } else if (o.kind == "pageset") {
            auto* book = new wxNotebook(parent, wxID_ANY, at, size);
            if (const auto kids = doc_.children.find(o.id); kids != doc_.children.end())
                for (const auto& c : kids->second) {
                    const Object& page = doc_.objects.at(c);
                    // A page scrolls when its content no longer fits (a large
                    // text size). Its name is the screen's id for the menu.
                    auto* w = new wxScrolledWindow(book, wxID_ANY);
                    w->SetScrollRate(10, 10);
                    w->SetName(text(page.id));
                    dress(page, w);
                    if (made_later(page)) {
                        uidef::grid::later(w, [self = shared_from_this(), &page, w] {
                            const std::size_t had = self->lists_.size();
                            self->making_ = true;
                            if (wxSizer* inside = self->children(page, w)) w->SetSizer(inside);
                            self->making_ = false;
                            self->follow(had);
                        });
                    } else if (wxSizer* inside = children(page, w)) w->SetSizer(inside);
                    book->AddPage(w, text(page.prop("caption")));
                }
            made = book;
        } else {   // a panel
            auto* panel = new wxPanel(parent, wxID_ANY, at, size);
            const std::string made_from = lower(o.prop("class"));   // FoxPro's row of buttons: ours go in its place
            if (record_ && !buttons_ && !doc_.children.count(o.id) && (made_from == "txtbtns" || made_from == "picbtns")) {
                buttons_ = true;
                uidef::record::buttons_in(*record_, panel);
            }
            if (wxSizer* inside = children(o, panel)) panel->SetSizer(inside);
            made = panel;
        }
        if (o.kind == "label" || o.kind == "check" || o.kind == "text" || o.kind == "button") made->SetName(text(o.id));
        dress(o, made);
        const bool wraps = dynamic_cast<wxWrapSizer*>(made->GetSizer()) != nullptr;   // it needs the whole width to know its lines
        if (sizer) add(sizer, made, std::max(0, o.number("weight")), wraps || o.on("fill"));
        if (edit_row_) {
            if (sizer) sizer->Add(edit_row_, 0, wxALL | wxEXPAND, 6);
            edit_row_ = nullptr;
        }
    }

    void dress(const Object& o, wxWindow* w) const {
        if (o.font < 1 || o.font > static_cast<int>(doc_.fonts.size())) return;
        uidef::document::Object f;
        f.props = doc_.fonts[static_cast<std::size_t>(o.font) - 1];
        if (f.prop("name").empty() || f.number("size") < 1) return;
        w->SetFont(wxFont(f.number("size"), wxFONTFAMILY_DEFAULT, f.on("italic") ? wxFONTSTYLE_ITALIC : wxFONTSTYLE_NORMAL,
                          f.on("bold") ? wxFONTWEIGHT_BOLD : wxFONTWEIGHT_NORMAL, false, text(f.prop("name"))));
    }

    wxListCtrl* list(const Object& o, wxWindow* parent, const wxPoint& at, const wxSize& size) {
        auto* grid = new wxListCtrl(parent, wxID_ANY, at, size, wxLC_REPORT | wxLC_SINGLE_SEL);
        uidef::paper::row_selector(grid, lower(o.prop("rowselector")));
        // Column heads until the rows are read.
        std::istringstream parts(o.binding);
        for (std::string part; std::getline(parts, part, ',');) {
            part = upper(part.substr(part.find_first_not_of(' ')));
            const bool whole = part.size() > 1 && part.compare(part.size() - 2, 2, ".*") == 0;
            grid->InsertColumn(grid->GetColumnCount(), text(whole ? part : part.substr(part.rfind('.') + 1)), wxLIST_FORMAT_LEFT, 90);
        }
        const std::string alias = lower(o.binding.substr(0, o.binding.find('.')));
        const int slot = doc_.slot(alias);
        std::unique_ptr<uidef::data::Cursor> cursor;
        const auto view = doc_.views.find(lower(o.prop("view")));
        if (view != doc_.views.end()) {
            cursor = data_.view(view->second.name, view->second.select, alias, slot);
            if (!cursor) std::cout << "uidef: this build cannot run view " << view->second.name << "; the list shows the rows saved in "
                                   << doc_.tables[static_cast<std::size_t>(slot)] << std::endl;
        }
        if (!cursor) cursor = data_.cursor(o.binding, slot, upper(alias));
        g_cursors.push_back(std::move(cursor));
        uidef::data::Cursor& rows = *g_cursors.back();
        const std::string order = lower(o.prop("order"));
        if (order == "physical") rows.set_order_physical();
        else if (!order.empty()) rows.set_order_ordered();
        if (const std::string filter = o.prop("filter"); !filter.empty()) rows.set_filter(filter);
        if (view != doc_.views.end()) uidef::grid::reread_on_show(grid);
        if (o.on("fit")) {
            uidef::grid::fit_columns(grid);
            grid->SetMinSize(grid->FromDIP(wxSize(200, 80)));    // it scrolls itself, so the page need not be as wide as its columns
        }
        const int most = std::clamp(o.number("rowlimit", 20), 1, 200);
        uidef::grid::fill(grid, rows, static_cast<std::size_t>(most), data_);
        if (slot > 0) data_.home();

        List l{o.id, upper(alias), grid, &rows, slot, most, {}};
        for (std::string up = o.parent; !up.empty(); up = doc_.objects.at(up).parent)
            if (const auto& kind = doc_.objects.at(up).kind; kind == "page" || kind == "form") l.above.push_back(up);
        lists_.push_back(std::move(l));
        if (o.props.count("readonly") && !o.on("readonly")) edit_row_ = uidef::grid::edit_row(grid, rows, slot, most, parent, data_);
        uidef::grid::bind_status(grid, rows, slot);
        return grid;
    }

    // Each list follows one other: the nearest one above it, on its page or a
    // page around that, whose table SOURCE makes a parent of its own. from: the
    // first of the lists made together.
    void follow(std::size_t from) {
        for (std::size_t c = from + 1; c < lists_.size(); ++c) {
            const List& child = lists_[c];
            for (std::size_t p = c; p-- > from;) {
                const List& parent = lists_[p];
                if (parent.above.empty() || child.above.empty()) continue;
                const std::string& page = parent.above.front();
                const bool around = doc_.objects.at(page).kind == "page" &&
                                    std::find(child.above.begin(), child.above.end(), page) != child.above.end();
                if (child.above.front() != page && !around) continue;
                const auto r = std::find_if(doc_.relations.begin(), doc_.relations.end(), [&](const uidef::data::Relation& x) {
                    return x.parent == parent.table && x.child == child.table; });
                if (r == doc_.relations.end()) continue;
                uidef::grid::add_drill(parent.control, child.control, *parent.cursor, *child.cursor, r->on, child.rows);
                break;
            }
        }
    }

    void status_bar(const Object& o) {
        std::string shows = lower(o.prop("shows")), all;
        std::replace(shows.begin(), shows.end(), ',', ' ');
        std::istringstream in(shows);
        for (std::string one; in >> one;) {
            if (one == "rows") one = "rows shown";
            else if (one != "limit" && one != "order" && one != "root" && one != "recno" && one != "status") continue;
            all += (all.empty() ? "" : " | ") + upper(one) + ": --";
        }
        frame_->CreateStatusBar();
        frame_->SetStatusText(text(all));
    }

    const Document doc_;               // its own: a page can be made long after open() returned
    uidef::data::Provider& data_;
    Press press_;
    wxFrame* frame_ = nullptr;
    uidef::record::Form* record_ = nullptr;
    bool buttons_ = false;             // the record buttons have a place in the document
    wxSizer* edit_row_ = nullptr;      // the list just made has one, to go under it
    std::vector<List> lists_;
    int lists_in_all_ = 0;             // in the document, made or not
    bool status_ = false;              // it has a status bar
    bool making_ = false;              // inside a page that was made later: its tabs come with it
};

} // namespace

wxFrame* open(const Document& doc, uidef::data::Provider& data, Press press) {
    return std::make_shared<Builder>(doc, data, std::move(press))->window();
}

void clear() { g_cursors.clear(); }

} // namespace uidef::screen
