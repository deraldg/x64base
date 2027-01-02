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
#include <wx/wrapsizer.h>

#include <algorithm>
#include <memory>
#include <set>
#include <utility>
#include <vector>

#include "cli/field_fit.hpp"
#include "uidef_data.hpp"
#include "uidef_grid.hpp"
#include "uidef_record.hpp"
#include "uidef_words_wx.hpp"

// The app's text size (wx_host.cpp; every generated app links it).
extern "C" void uidef_host_dress(wxWindow* top);

namespace uidef::form {
using uidef::words::trw;
namespace {

using cli::fielddisp::FieldDescription;

constexpr std::size_t kPage = 200;   // the house's page cap (uidef_grid.cpp)

wxString text(const std::string& s) { return wxString::FromUTF8(s.c_str()); }

const std::string& caption_of(const FieldDescription& d) { return d.caption.empty() ? d.name : d.caption; }

class DefaultForm;
std::set<DefaultForm*> g_open;   // every form on screen: the app asks them before it closes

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
        boxes_ = std::make_unique<uidef::record::Boxes>(this, data_, table_.slot, table_.table, fields_,
            uidef::record::Boxes::Owner{
                [this] { return record_at(selected()); },
                [this] { turn(skip_); },
                [this](std::uint64_t record) { return bring_back(record); },
                [this] { return text(table_.table); }});

        auto* all = new wxPanel(this);
        auto* column = new wxBoxSizer(wxVERTICAL);
        auto* split = new wxSplitterWindow(all, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                           wxSP_LIVE_UPDATE | wxSP_3DSASH);
        auto* sheet = new wxPanel(split);   // room for the row selector beside the list (uidef_paper.hpp)
        grid_ = new wxListCtrl(sheet, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
        auto* beside = new wxBoxSizer(wxHORIZONTAL);
        beside->Add(grid_, 1, wxEXPAND);
        sheet->SetSizer(beside);
        record_ = new wxScrolledWindow(split);
        record_->SetScrollRate(10, 10);
        split->SetMinimumPaneSize(FromDIP(80));
        split->SetSashGravity(0.5);
        split->SplitHorizontally(sheet, record_);
        column->Add(split, 1, wxEXPAND);

        auto* bar = new wxWrapSizer(wxHORIZONTAL, 0);   // large letters: a second line, not cut-off buttons
        previous_ = new wxButton(all, wxID_ANY, trw("Previous rows"));
        next_ = new wxButton(all, wxID_ANY, trw("Next rows"));
        auto* refresh = new wxButton(all, wxID_ANY, trw("Refresh"));
        count_ = new wxStaticText(all, wxID_ANY, wxEmptyString);
        for (wxButton* b : {previous_, next_, refresh}) bar->Add(b, 0, wxALL, 3);
        bar->Add(count_, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 8);
        // The designed screens' four, with their names (uidef_wx.py, EDIT).
        add_ = new wxButton(all, wxID_ANY, trw("Add row..."));
        delete_ = new wxButton(all, wxID_ANY, trw("Delete row"));
        commit_ = new wxButton(all, wxID_ANY, trw("Commit edits"));
        rollback_ = new wxButton(all, wxID_ANY, trw("Roll back"));
        for (wxButton* b : {add_, delete_, commit_, rollback_}) bar->Add(b, 0, wxALL, 3);
        column->Add(bar, 0, wxEXPAND);
        all->SetSizer(column);

        previous_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { if (boxes_->settle()) turn(skip_ > kPage ? skip_ - kPage : 0); });
        next_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { if (boxes_->settle()) turn(skip_ + kPage); });
        refresh->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { if (boxes_->settle()) turn(skip_); });
        grid_->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent& e) {
            e.Skip();
            if (reading_) return;   // the grid is being filled: whoever fills it shows the record
            // A typed value belongs to the row it was typed for: stage it
            // first. That reads the grid again, so not inside its own event.
            if (boxes_->typed()) CallAfter([this] { if (boxes_->settle()) show_record(selected()); });
            else show_record(e.GetIndex());
        });
        Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& e) {
            if (e.CanVeto() && !may_close()) { e.Veto(); return; }
            e.Skip();
        });
        // Commit edits and Roll back in one window take every window's changes,
        // so a window that comes back reads its rows again when they went.
        Bind(wxEVT_ACTIVATE, [this](wxActivateEvent& e) {
            e.Skip();
            if (e.GetActive() && cursor_)
                CallAfter([this] {
                    const auto n = data_.staged(table_.slot);
                    if (!boxes_->busy() && !boxes_->typed() && (n.here != staged_.here || n.elsewhere != staged_.elsewhere)) turn(skip_);
                });
        });

        const wxSize size = FromDIP(wxSize(900, 640));
        SetSize(size);
        make_record();
        uidef_host_dress(this);
        SetSize(size);   // dress() fits the window to its controls
        lay_out_record();
        // The text size changed (ui_text_settings.cpp sends a size event).
        Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
            e.Skip();
            if (record_->GetCharHeight() != letters_) CallAfter([this] { lay_out_record(); });
        });
        CentreOnParent();
        g_open.insert(this);
    }

    // The grid is bound after Show(): it reads only what is on screen.
    void start() {
        uidef::grid::Options o;
        o.keep_text = true;
        // No relation anchor: the app's own window keeps its own.
        auto cursor = data_.cursor(table_.spec, table_.slot, "");
        cursor->set_order_physical();
        reading_ = true;
        cursor_ = &uidef::grid::bind(grid_, std::move(cursor), kPage, data_, o);
        reading_ = false;
        // The shared grid's own editing: a cell, a new row, a delete, Commit
        // and Roll back are the designed screens' code.
        uidef::grid::edit_wire(grid_, *cursor_, table_.slot, static_cast<int>(kPage),
                               commit_, rollback_, add_, delete_, data_);
        uidef::grid::on_edited(grid_, [this] {
            // The last row of a page went away: show the page before it.
            if (grid_->GetItemCount() == 0 && skip_ > 0) turn(skip_ > kPage ? skip_ - kPage : 0);
            else after_read(selected());
        }, [this] { return boxes_->typed(); });
        // Bound last, so asked first: a value still being typed is staged
        // before the button does its work, or the button does nothing.
        for (wxButton* b : {commit_, rollback_, add_, delete_})
            b->Bind(wxEVT_BUTTON, [this](wxCommandEvent& e) { if (boxes_->settle()) e.Skip(); });
        after_read();
        // Half for the rows, half for the record, once the window has its size.
        CallAfter([this] {
            Layout();
            auto* split = static_cast<wxSplitterWindow*>(record_->GetParent());
            split->SetSashPosition(split->GetClientSize().y / 2);
        });
    }

    bool may_close() { return boxes_->may_close(); }

    // The cursor goes before its table is closed.
    ~DefaultForm() override {
        g_open.erase(this);
        uidef::grid::forget(grid_);
        data_.close_table(table_.slot);
        DestroyChildren();   // while boxes_, which their handlers use, is still here
    }

    // Closing the app's window closes the app, forms and all.
    bool ShouldPreventAppExit() const override { return false; }

private:
    // A label and a box for every field that is not hidden.
    void make_record() {
        for (const auto& d : fields_) {
            if (d.hidden) continue;
            auto* label = new wxStaticText(record_, wxID_ANY, text(caption_of(d)));
            auto* value = new wxTextCtrl(record_, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize,
                                         (cli::fielddisp::is_memo_like(d.type) ? wxTE_MULTILINE : wxTE_PROCESS_ENTER) |
                                             (d.align == "right" ? wxTE_RIGHT : 0));
            value->SetName(text(d.name));
            if (!d.help.empty()) { label->SetToolTip(text(d.help)); value->SetToolTip(text(d.help)); }
            boxes_->add(d.name, value);
            lines_.push_back({&d, label, value});
        }
    }

    // The record form, by DESCRIBE FIT's rule: hidden fields left out, one
    // label column as wide as the widest caption, two fields side by side when
    // the widest value fits in half the window.
    // Laid out with the letters on screen, so again when their size changes.
    void lay_out_record() {
        letters_ = record_->GetCharHeight();
        if (lines_.empty()) return;   // an XWP 1.0 server describes nothing: grid only
        const int width = GetClientSize().x;
        const int cell = std::max(1, record_->GetCharWidth());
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
            for (const auto& l : lines_) px = std::max(px, l.label->GetTextExtent(l.label->GetLabel()).x);
            return px;
        }();
        record_->SetSizer(nullptr);   // a control belongs to one sizer
        for (const auto& [d, label, value] : lines_) {
            const bool memo = cli::fielddisp::is_memo_like(d->type);
            label->SetMinSize(wxSize(label_px, -1));
            const int cells = std::clamp(uidef::grid::shown_width(*d), 6, 40);
            value->SetMinSize(wxSize((cells + 3) * cell, memo ? 5 * record_->GetCharHeight() : -1));
            auto* into = memo ? memos : lines;
            into->Add(label, 0, memo ? wxALIGN_TOP : wxALIGN_CENTER_VERTICAL);
            into->Add(value, 1, wxEXPAND);
        }
        form->Add(lines, 0, wxEXPAND | wxALL, FromDIP(8));
        form->Add(memos, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
        record_->SetSizer(form);
        record_->FitInside();
        record_->Layout();
    }

    long selected() const { return grid_->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED); }
    std::uint64_t record_at(long row) const {
        return row < 0 ? 0 : static_cast<std::uint64_t>(grid_->GetItemData(row));
    }

    bool bring_back(std::uint64_t record) {
        for (long i = 0; i < grid_->GetItemCount(); ++i)
            if (record_at(i) == record) { select(i); return true; }
        return false;
    }

    void show_record(long row) { boxes_->show(uidef::grid::record_text(grid_, row)); }

    void select(long row) {
        const bool was = reading_;
        reading_ = true;
        grid_->SetItemState(row, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED,
                            wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
        reading_ = was;
        grid_->EnsureVisible(row);
        show_record(row);
    }

    void turn(std::size_t skip) {
        const long keep = skip == skip_ ? selected() : 0;
        const std::size_t was = skip_;
        skip_ = skip;
        reading_ = true;
        if (uidef::grid::page_to(grid_, skip_) == 0 && skip_ > 0) {
            // The page before ended exactly at the last row (or rows went
            // away since): stay where there is something to see.
            skip_ = was < skip ? was : 0;
            uidef::grid::page_to(grid_, skip_);
            ended_ = true;
        } else {
            ended_ = false;
        }
        reading_ = false;
        after_read(keep);
    }

    void after_read(long row = 0) {
        staged_ = data_.staged(table_.slot);
        const long shown = grid_->GetItemCount();
        const std::size_t reach = cursor_->reach();
        const bool at_reach = reach && skip_ + static_cast<std::size_t>(shown) >= reach;
        previous_->Enable(skip_ > 0);
        next_->Enable(shown == static_cast<long>(kPage) && !ended_ && !at_reach);
        if (shown == 0) {
            head_empty_grid();
            show_record(-1);
            count_->SetLabel(trw("No rows to show."));
            // Why there are none (no connection, a refused read), if the source says.
            SetStatusText(text(cursor_->status(0)));
            return;
        }
        count_->SetLabel(trw("Rows {from} to {to}", {{"from", std::to_string(skip_ + 1)}, {"to", std::to_string(skip_ + static_cast<std::size_t>(shown))}}) +
                         (at_reach ? ". " + trw("The server sends this window at most {n} rows.", {{"n", std::to_string(reach)}})
                                   : wxString()));
        count_->GetParent()->Layout();   // the words above are longer or shorter now
        select(std::clamp(row, 0L, shown - 1));
    }

    // The shared grid takes its columns from its first row. A table with no
    // rows still has fields, and the descriptor knows them.
    void head_empty_grid() {
        if (grid_->GetColumnCount() > 0) return;
        const int cell = std::max(1, grid_->GetCharWidth());
        int c = 0;
        for (const auto& d : fields_) {
            const int cells = d.hidden ? 0 : std::max(uidef::grid::shown_width(d), cli::fielddisp::text_cells(caption_of(d)));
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
    struct Line { const FieldDescription* d; wxStaticText* label; wxTextCtrl* value; };
    std::vector<Line> lines_;   // one for each field on the form
    int letters_ = 0;           // their height when the record was last laid out
    std::unique_ptr<uidef::record::Boxes> boxes_;   // typing in the record form
    wxButton* previous_ = nullptr;
    wxButton* next_ = nullptr;
    wxButton* add_ = nullptr;
    wxButton* delete_ = nullptr;
    wxButton* commit_ = nullptr;
    wxButton* rollback_ = nullptr;
    wxStaticText* count_ = nullptr;
    bool reading_ = false;
    std::size_t skip_ = 0;
    uidef::data::Staged staged_;   // when the rows were last read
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
        uidef::words::tell(parent, trw("No tables were found. If the app uses a server, its status bar says why it is not connected."), trw("Open a table"));
        return;
    }
    wxSingleChoiceDialog ask(parent, trw("Which table? Its form is made from the table's own description."),
                             trw("Open a table"), names);
    uidef::words::name_buttons(&ask);
    uidef_host_dress(&ask);
    if (ask.ShowModal() != wxID_OK) return;
    std::string error;
    if (!open(parent, data, std::string(ask.GetStringSelection().utf8_str()), error))
        uidef::words::tell(parent, text(error), trw("Open a table"));
}

void guard_close(wxFrame* frame) {
    frame->Bind(wxEVT_CLOSE_WINDOW, [](wxCloseEvent& e) {
        const auto forms = g_open;
        for (auto* f : forms)
            if (e.CanVeto() && g_open.count(f) && !f->may_close()) { e.Veto(); return; }
        e.Skip();
    });
}

void install_menu(wxFrame* frame, uidef::data::Provider& data) {
    wxMenuBar* bar = frame->GetMenuBar();
    if (!bar) { bar = new wxMenuBar; frame->SetMenuBar(bar); }
    auto* menu = new wxMenu;
    const int id = wxWindow::NewControlId();
    menu->Append(id, trw("&Open a table...") + "\tCtrl+T");
    bar->Insert(0, menu, trw("&Tables"));
    guard_close(frame);
    frame->Bind(wxEVT_MENU, [frame, &data](wxCommandEvent&) { pick(frame, data); }, id);
}

} // namespace uidef::form
