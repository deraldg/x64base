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
#include <set>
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

std::string utf8(const wxString& s) { return std::string(s.utf8_str()); }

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
        // The designed screens' four, with their names (uidef_wx.py, EDIT).
        add_ = new wxButton(all, wxID_ANY, "Add row...");
        delete_ = new wxButton(all, wxID_ANY, "Delete row");
        commit_ = new wxButton(all, wxID_ANY, "Commit edits");
        rollback_ = new wxButton(all, wxID_ANY, "Roll back");
        for (wxButton* b : {add_, delete_, commit_, rollback_}) bar->Add(b, 0, wxALL, 3);
        column->Add(bar, 0, wxEXPAND);
        all->SetSizer(column);

        previous_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { if (settle()) turn(skip_ > kPage ? skip_ - kPage : 0); });
        next_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { if (settle()) turn(skip_ + kPage); });
        refresh->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { if (settle()) turn(skip_); });
        grid_->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent& e) {
            e.Skip();
            if (reading_) return;   // the grid is being filled: whoever fills it shows the record
            // A typed value belongs to the row it was typed for: stage it
            // first. That reads the grid again, so not inside its own event.
            if (typed()) CallAfter([this] { if (settle()) show_record(selected()); });
            else show_record(e.GetIndex());
        });
        Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& e) {
            if (e.CanVeto() && !may_close()) { e.Veto(); return; }
            e.Skip();
        });

        const wxSize size = FromDIP(wxSize(900, 640));
        SetSize(size);
        lay_out_record(size.x);
        uidef_host_dress(this);
        SetSize(size);   // dress() fits the window to its controls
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
        });
        // Bound last, so asked first: a value still being typed is staged
        // before the button does its work, or the button does nothing.
        for (wxButton* b : {commit_, rollback_, add_, delete_})
            b->Bind(wxEVT_BUTTON, [this](wxCommandEvent& e) { if (settle()) e.Skip(); });
        after_read();
    }

    // True when the window can go: nothing is staged here, or the user said
    // what to do with it.
    bool may_close() {
        if (!settle()) return false;
        const auto n = data_.staged(table_.slot);
        if (!n.here) return true;
        Raise();
        const Busy busy(*this);
        wxString ask = wxString::Format("%s has %d change(s) that are not written yet.", text(table_.table), n.here);
        if (n.elsewhere)
            ask += wxString::Format("\n\n%d more, made in other windows, are in the same transaction and go with them.",
                                    n.elsewhere);
        wxMessageDialog dlg(this, ask, "Close " + text(table_.table), wxYES_NO | wxCANCEL | wxICON_QUESTION);
        dlg.SetYesNoCancelLabels("Commit edits", "Roll back", "Keep open");
        const int said = dlg.ShowModal();
        if (said != wxID_YES && said != wxID_NO) return false;
        say(data_.edit_finish(table_.slot, said == wxID_YES));
        if (!data_.staged(table_.slot).here) return true;
        turn(skip_);   // refused: the changes are still here to see
        return false;
    }

    // The cursor goes before its table is closed.
    ~DefaultForm() override {
        g_open.erase(this);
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
                                         (memo ? wxTE_MULTILINE : wxTE_PROCESS_ENTER) |
                                             (d.align == "right" ? wxTE_RIGHT : 0));
            value->SetName(text(d.name));
            if (!d.help.empty()) { label->SetToolTip(text(d.help)); value->SetToolTip(text(d.help)); }
            auto* into = memo ? memos : lines;
            into->Add(label, 0, memo ? wxALIGN_TOP : wxALIGN_CENTER_VERTICAL);
            into->Add(value, 1, wxEXPAND);
            values_[d.name] = value;
            value->SetEditable(false);
            wire_box(value, d.name);
        }
        form->Add(lines, 0, wxEXPAND | wxALL, FromDIP(8));
        form->Add(memos, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
        record_->SetSizer(form);
        record_->FitInside();
    }

    // ---- editing in the record form --------------------------------------
    // A box shows the value as the grid does (formatted) until the cursor is
    // in it; then it holds the stored value, which is what gets edited. Moving
    // on stages the change: the seam's edit_begin / edit_stage, the same two
    // calls the grid's own cell editor makes.

    struct Busy {
        explicit Busy(DefaultForm& f) : form(f) { ++form.busy_; }
        ~Busy() { --form.busy_; }
        Busy(const Busy&) = delete;
        Busy& operator=(const Busy&) = delete;
        DefaultForm& form;
    };

    void say(const std::string& what) {
        const Busy busy(*this);   // the message box moves the focus; that is not the user moving on
        wxMessageBox(text(what), text(table_.table), wxOK | wxICON_INFORMATION, this);
    }

    std::string caption(const std::string& field) const {
        for (const auto& d : fields_) if (d.name == field) return caption_of(d);
        return field;
    }
    long selected() const { return grid_->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED); }
    std::uint64_t record_at(long row) const {
        return row < 0 ? 0 : static_cast<std::uint64_t>(grid_->GetItemData(row));
    }

    void wire_box(wxTextCtrl* box, const std::string& field) {
        // Both wait for the focus change to finish. They keep their order, so
        // the box left is staged before the next one is read.
        box->Bind(wxEVT_SET_FOCUS, [this, box, field](wxFocusEvent& e) {
            e.Skip();
            if (!busy_) CallAfter([this, box, field] { if (box->HasFocus()) enter(box, field); });
        });
        box->Bind(wxEVT_KILL_FOCUS, [this, box](wxFocusEvent& e) {
            e.Skip();
            // Gone to another program: the value waits, still being typed.
            if (!busy_) CallAfter([this, box] { if (box_ == box && !box->HasFocus() && IsActive()) settle(); });
        });
        // Enter moves on to the next field, Esc puts the stored value back.
        if (!box->IsMultiLine()) box->Bind(wxEVT_TEXT_ENTER, [box](wxCommandEvent&) { box->Navigate(); });
        box->Bind(wxEVT_CHAR_HOOK, [this, box](wxKeyEvent& e) {
            if (e.GetKeyCode() == WXK_ESCAPE && box_ == box) box->ChangeValue(loaded_);
            else e.Skip();
        });
    }

    void enter(wxTextCtrl* box, const std::string& field) {
        if (busy_ || box_ == box) return;
        if (!settle()) return;
        const auto record = record_at(selected());
        if (!record) return;
        auto f = data_.edit_begin(table_.slot, record, field);
        if (!f.error.empty() || !f.editable) {
            SetStatusText(text(f.error.empty() ? f.reason : f.error));
            return;
        }
        box->ChangeValue(text(f.text));
        box->SelectAll();
        box_ = box;
        box_field_ = field;
        edit_ = std::move(f);
        loaded_ = box->GetValue();   // as the control gives it back (line ends)
    }

    bool typed() const { return box_ && box_->GetValue() != loaded_; }

    // Finish with the box being edited. False when its new value was refused:
    // the reason was shown, and the value is back in its box to be corrected.
    bool settle() {
        if (busy_ || !box_) return true;
        wxTextCtrl* box = box_;
        const std::string field = box_field_;
        const auto f = edit_;
        const wxString value = box->GetValue();
        if (value == loaded_) {
            box_ = nullptr;
            box->ChangeValue(shown_[field]);
            return true;
        }
        const std::string refused = data_.edit_stage(table_.slot, f, utf8(value));
        turn(skip_);   // what the table now holds, also after a refusal
        if (refused.empty()) return true;
        say(caption(field) + ": " + refused);
        for (long i = 0; i < grid_->GetItemCount(); ++i)
            if (record_at(i) == f.record) { select(i); break; }
        if (record_at(selected()) != f.record) return false;   // the row is gone
        box->SetFocus();
        enter(box, field);
        if (box_ == box) box->ChangeValue(value);
        return false;
    }

    // Which fields can be typed in, for this row: the seam says, with why not.
    void mark_editable(std::uint64_t record) {
        std::string why;
        int open = 0;
        for (auto& [name, box] : values_) {
            const auto f = record ? data_.edit_begin(table_.slot, record, name) : uidef::data::EditField{};
            const bool can = record && f.error.empty() && f.editable;
            if (can) ++open;
            else why = f.error.empty() ? f.reason : f.error;
            if (box->IsEditable() != can) box->SetEditable(can);
            box->SetBackgroundColour(wxSystemSettings::GetColour(can ? wxSYS_COLOUR_WINDOW : wxSYS_COLOUR_BTNFACE));
            box->Refresh();
        }
        const auto n = data_.staged(table_.slot);
        wxString line = text(table_.table);
        if (n.here || n.elsewhere)
            line += wxString::Format("  %d change(s) not written yet: Commit edits writes them, Roll back drops them",
                                     n.here + n.elsewhere);
        else if (record && !open && !values_.empty()) line += "  " + text(why);
        SetStatusText(line);
    }

    void show_record(long row) {
        box_ = nullptr;
        for (auto& [name, box] : values_) { box->ChangeValue(wxEmptyString); shown_[name].clear(); }
        for (const auto& f : uidef::grid::record_text(grid_, row))
            for (auto& [name, box] : values_)
                if (wxString(name).IsSameAs(f.field, false)) {
                    shown_[name] = text(f.text);
                    box->ChangeValue(shown_[name]);
                    break;
                }
        mark_editable(record_at(row));
        // The cursor stayed in a box while the record under it was read again.
        for (auto& [name, box] : values_)
            if (box->HasFocus())
                CallAfter([this, b = box, field = name] { if (b->HasFocus()) enter(b, field); });
    }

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
        select(std::clamp(row, 0L, shown - 1));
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
    wxButton* add_ = nullptr;
    wxButton* delete_ = nullptr;
    wxButton* commit_ = nullptr;
    wxButton* rollback_ = nullptr;
    wxStaticText* count_ = nullptr;
    std::map<std::string, wxString> shown_;   // what each box shows when it is not being edited
    wxTextCtrl* box_ = nullptr;               // the box being edited, its field, the cell as read
    std::string box_field_;
    uidef::data::EditField edit_;
    wxString loaded_;                         // what the box held when editing began
    int busy_ = 0;                            // a message is on screen
    bool reading_ = false;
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
    // The app asks its forms before it goes, so nothing typed is lost unasked.
    frame->Bind(wxEVT_CLOSE_WINDOW, [](wxCloseEvent& e) {
        const auto forms = g_open;
        for (auto* f : forms)
            if (e.CanVeto() && g_open.count(f) && !f->may_close()) { e.Veto(); return; }
        e.Skip();
    });
    frame->Bind(wxEVT_MENU, [frame, &data](wxCommandEvent&) { pick(frame, data); }, id);
}

} // namespace uidef::form
