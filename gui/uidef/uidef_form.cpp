// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: the default form: a window for any table, built at run time from its DESCRIBE descriptor
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental

// gui/uidef/uidef_form.cpp -- see uidef_form.hpp.
#include "uidef_form.hpp"

#include <wx/wx.h>
#include <wx/choicdlg.h>
#include <wx/listctrl.h>
#include <wx/scrolwin.h>
#include <wx/splitter.h>

#include <algorithm>
#include <map>
#include <utility>
#include <vector>

#include "cli/field_fit.hpp"
#include "uidef_data.hpp"
#include "uidef_grid.hpp"

// The app's text size (wx_host.cpp; every generated app links it).
extern "C" void uidef_host_dress(wxWindow* top);

namespace uidef::form {
namespace {

using cli::fielddisp::FieldDescription;

constexpr std::size_t kPage = 200;   // the house's page cap (uidef_grid.cpp)

wxString text(const std::string& s) { return wxString::FromUTF8(s.c_str()); }

const std::string& caption_of(const FieldDescription& d) { return d.caption.empty() ? d.name : d.caption; }

class DefaultForm final : public wxFrame {
public:
    DefaultForm(wxWindow* parent, uidef::data::Provider& data, uidef::data::OpenTable table)
        : wxFrame(parent, wxID_ANY, text(table.table)), data_(data), table_(std::move(table)) {
        // A row picked here is not a row picked in the app's own window: that
        // window's handlers would move the table's record and its status bar.
        SetExtraStyle(GetExtraStyle() | wxWS_EX_BLOCK_EVENTS);
        CreateStatusBar();
        if (auto* top = dynamic_cast<wxTopLevelWindow*>(parent)) SetIcons(top->GetIcons());
        fields_ = data_.describe(table_.slot);

        auto* all = new wxPanel(this);
        auto* column = new wxBoxSizer(wxVERTICAL);
        auto* split = new wxSplitterWindow(all, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                           wxSP_LIVE_UPDATE | wxSP_3DSASH);
        grid_ = new wxListCtrl(split, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
        record_ = new wxScrolledWindow(split);
        record_->SetScrollRate(10, 10);
        split->SetMinimumPaneSize(FromDIP(80));
        split->SetSashGravity(0.5);
        split->SplitHorizontally(grid_, record_);
        column->Add(split, 1, wxEXPAND);

        auto* bar = new wxBoxSizer(wxHORIZONTAL);
        previous_ = new wxButton(all, wxID_ANY, "Previous rows");
        next_ = new wxButton(all, wxID_ANY, "Next rows");
        auto* refresh = new wxButton(all, wxID_ANY, "Refresh");
        count_ = new wxStaticText(all, wxID_ANY, wxEmptyString);
        for (wxButton* b : {previous_, next_, refresh}) bar->Add(b, 0, wxALL, 3);
        bar->Add(count_, 1, wxALIGN_CENTER_VERTICAL | wxLEFT, 8);
        column->Add(bar, 0, wxEXPAND);
        all->SetSizer(column);

        previous_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { turn(skip_ > kPage ? skip_ - kPage : 0); });
        next_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { turn(skip_ + kPage); });
        refresh->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { turn(skip_); });
        grid_->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent& e) { show_record(e.GetIndex()); e.Skip(); });

        const wxSize size = FromDIP(wxSize(900, 640));
        SetSize(size);
        lay_out_record(size.x);
        uidef_host_dress(this);
        SetSize(size);   // dress() fits the window to its controls
        CentreOnParent();
    }

    // The grid is bound after Show(): it reads only what is on screen.
    void start() {
        uidef::grid::Options o;
        o.keep_text = true;
        // No relation anchor: the app's own window keeps its own.
        auto cursor = data_.cursor(table_.spec, table_.slot, "");
        cursor->set_order_physical();
        cursor_ = &uidef::grid::bind(grid_, std::move(cursor), kPage, data_, o);
        after_read();
    }

    // The cursor goes before its table is closed.
    ~DefaultForm() override {
        uidef::grid::forget(grid_);
        data_.close_table(table_.slot);
    }

    // Closing the app's window closes the app, forms and all.
    bool ShouldPreventAppExit() const override { return false; }

private:
    // The record form, by DESCRIBE FIT's rule: hidden fields left out, one
    // label column as wide as the widest caption, two fields side by side when
    // the widest value fits in half the window.
    void lay_out_record(int width) {
        if (fields_.empty()) return;   // an XWP 1.0 server describes nothing: grid only
        const int cell = std::max(1, GetCharWidth());
        const int cols = std::clamp(width / cell, cli::fielddisp::kFitMinCols, cli::fielddisp::kFitMaxCols);
        const auto fit = cli::fielddisp::fit(fields_, cols, cli::fielddisp::kFitMaxRows);
        const int pairs = fit.form_two_up ? 2 : 1;

        auto* form = new wxBoxSizer(wxVERTICAL);
        auto* lines = new wxFlexGridSizer(pairs * 2, FromDIP(4), FromDIP(8));
        auto* memos = new wxFlexGridSizer(2, FromDIP(4), FromDIP(8));
        for (int p = 0; p < pairs; ++p) lines->AddGrowableCol(p * 2 + 1, 1);
        memos->AddGrowableCol(1, 1);
        const int label_px = [&] {
            int px = 0;
            for (const auto& d : fields_)
                if (!d.hidden) px = std::max(px, record_->GetTextExtent(text(caption_of(d))).x);
            return px;
        }();
        for (const auto& d : fields_) {
            if (d.hidden) continue;
            const bool memo = cli::fielddisp::is_memo_like(d.type);
            auto* label = new wxStaticText(record_, wxID_ANY, text(caption_of(d)));
            label->SetMinSize(wxSize(label_px, -1));
            const int cells = std::clamp(d.display_width, 6, 40);
            auto* value = new wxTextCtrl(record_, wxID_ANY, wxEmptyString, wxDefaultPosition,
                                         wxSize((cells + 3) * cell, memo ? FromDIP(90) : -1),
                                         wxTE_READONLY | (memo ? wxTE_MULTILINE : 0) |
                                             (d.align == "right" ? wxTE_RIGHT : 0));
            value->SetName(text(d.name));
            if (!d.help.empty()) { label->SetToolTip(text(d.help)); value->SetToolTip(text(d.help)); }
            auto* into = memo ? memos : lines;
            into->Add(label, 0, memo ? wxALIGN_TOP : wxALIGN_CENTER_VERTICAL);
            into->Add(value, 1, wxEXPAND);
            values_[d.name] = value;
        }
        form->Add(lines, 0, wxEXPAND | wxALL, FromDIP(8));
        form->Add(memos, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
        record_->SetSizer(form);
        record_->FitInside();
    }

    void show_record(long row) {
        for (auto& [name, box] : values_) box->ChangeValue(wxEmptyString);
        for (const auto& f : uidef::grid::record_text(grid_, row))
            for (auto& [name, box] : values_)
                if (wxString(name).IsSameAs(f.field, false)) { box->ChangeValue(text(f.text)); break; }
    }

    void turn(std::size_t skip) {
        const long keep = skip == skip_ ? grid_->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED) : 0;
        const std::size_t was = skip_;
        skip_ = skip;
        if (uidef::grid::page_to(grid_, skip_) == 0 && skip_ > 0) {
            // The page before ended exactly at the last row (or rows went
            // away since): stay where there is something to see.
            skip_ = was < skip ? was : 0;
            uidef::grid::page_to(grid_, skip_);
            ended_ = true;
        } else {
            ended_ = false;
        }
        after_read(keep);
    }

    void after_read(long select = 0) {
        const long shown = grid_->GetItemCount();
        const std::size_t reach = cursor_->reach();
        const bool at_reach = reach && skip_ + static_cast<std::size_t>(shown) >= reach;
        previous_->Enable(skip_ > 0);
        next_->Enable(shown == static_cast<long>(kPage) && !ended_ && !at_reach);
        if (shown == 0) {
            head_empty_grid();
            show_record(-1);
            count_->SetLabel("No rows to show.");
            // Why there are none (no connection, a refused read), if the source says.
            SetStatusText(text(cursor_->status(0)));
            return;
        }
        count_->SetLabel(wxString::Format("Rows %zu to %zu", skip_ + 1, skip_ + static_cast<std::size_t>(shown)) +
                         (at_reach ? wxString::Format(". The server sends this window at most %zu rows.", reach)
                                   : wxString()));
        SetStatusText(text(table_.table + "  read-only"));
        const long at = std::clamp(select, 0L, shown - 1);
        grid_->SetItemState(at, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED,
                            wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
        grid_->EnsureVisible(at);
        show_record(at);
    }

    // The shared grid takes its columns from its first row. A table with no
    // rows still has fields, and the descriptor knows them.
    void head_empty_grid() {
        if (grid_->GetColumnCount() > 0) return;
        const int cell = std::max(1, grid_->GetCharWidth());
        int c = 0;
        for (const auto& d : fields_) {
            const int cells = d.hidden ? 0 : std::max(d.display_width, cli::fielddisp::text_cells(caption_of(d)));
            grid_->InsertColumn(c++, text(caption_of(d)),
                                d.align == "right" ? wxLIST_FORMAT_RIGHT : wxLIST_FORMAT_LEFT,
                                cells == 0 ? 0 : (cells * 6 / 5 + 2) * cell);
        }
    }

    uidef::data::Provider& data_;
    uidef::data::OpenTable table_;
    std::vector<FieldDescription> fields_;
    uidef::data::Cursor* cursor_ = nullptr;   // the grid owns it
    wxListCtrl* grid_ = nullptr;
    wxScrolledWindow* record_ = nullptr;
    std::map<std::string, wxTextCtrl*> values_;
    wxButton* previous_ = nullptr;
    wxButton* next_ = nullptr;
    wxStaticText* count_ = nullptr;
    std::size_t skip_ = 0;
    bool ended_ = false;
};

} // namespace

wxFrame* open(wxWindow* parent, uidef::data::Provider& data, const std::string& table, std::string& error) {
    auto t = data.open_table(table);
    error = t.error;
    if (!error.empty()) return nullptr;
    auto* form = new DefaultForm(parent, data, std::move(t));
    form->Show();
    form->start();
    return form;
}

void pick(wxWindow* parent, uidef::data::Provider& data) {
    wxArrayString names;
    for (const auto& n : data.tables()) names.Add(text(n));
    if (names.empty()) {
        wxMessageBox("No tables were found. If the app uses a server, its status bar says why it is not connected.",
                     "Open a table", wxOK | wxICON_INFORMATION, parent);
        return;
    }
    wxSingleChoiceDialog ask(parent, "Which table? Its form is made from the table's own description.",
                             "Open a table", names);
    uidef_host_dress(&ask);
    if (ask.ShowModal() != wxID_OK) return;
    std::string error;
    if (!open(parent, data, std::string(ask.GetStringSelection().utf8_str()), error))
        wxMessageBox(text(error), "Open a table", wxOK | wxICON_INFORMATION, parent);
}

void install_menu(wxFrame* frame, uidef::data::Provider& data) {
    wxMenuBar* bar = frame->GetMenuBar();
    if (!bar) { bar = new wxMenuBar; frame->SetMenuBar(bar); }
    auto* menu = new wxMenu;
    const int id = wxWindow::NewControlId();
    menu->Append(id, "&Open a table...\tCtrl+T");
    bar->Insert(0, menu, "&Tables");
    frame->Bind(wxEVT_MENU, [frame, &data](wxCommandEvent&) { pick(frame, data); }, id);
}

} // namespace uidef::form
