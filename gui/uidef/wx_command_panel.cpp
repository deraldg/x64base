// @dottalk.file v1
// subsystem: gui
// layer: adapter
// owns: the TupTalk page's controls: form list, one control per blank, command line, response, state grid
// project: project.x64base.gui
// lane: self-describing-objects
// owner: member.derald
// status: candidate
#include "wx_command_panel.hpp"
#include "ui_text_settings.hpp"
#include "uidef_grid.hpp"   // the house's row colors
#include <wx/clipbrd.h>
#include <wx/dataobj.h>
#include <wx/notebook.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <algorithm>
#include <sstream>
#include <stdexcept>

namespace uidef::panel {
namespace {
using dottalk::workbench::PanelForm;

wxString wstr(const std::string& s) { return wxString::FromUTF8(s.data(), s.size()); }
template<class T> T* named(wxWindow* frame, const char* name) {
    if (auto* found = dynamic_cast<T*>(wxWindow::FindWindowByName(name, frame))) return found;
    throw std::runtime_error(std::string("Generated document has no control named ") + name);
}
// The generator names panels, not grids: a grid is found in its panel.
wxListCtrl* grid_in(wxWindow* frame, const char* panel) {
    for (auto* child : named<wxWindow>(frame, panel)->GetChildren())
        if (auto* grid = dynamic_cast<wxListCtrl*>(child)) return grid;
    throw std::runtime_error(std::string("Generated document has no grid in ") + panel);
}
// A grid's own best width is the sum of its columns; let the page's weights
// decide instead, and scroll sideways (as the Metadata page does).
void one_line(wxStaticText* label) {
    label->SetWindowStyleFlag(label->GetWindowStyleFlag() | wxST_ELLIPSIZE_END | wxST_NO_AUTORESIZE);
    label->SetMinSize(wxSize(1, -1));
}
void set_note(wxStaticText* label, const std::string& text) {
    // An ampersand in a label marks a shortcut key.
    auto shown = wstr(text); shown.Replace("&", "&&");
    label->SetLabel(shown); label->SetToolTip(wstr(text));
}
void add_row(wxListCtrl* grid, const std::vector<std::string>& cells) {
    const auto n = grid->InsertItem(grid->GetItemCount(), wstr(cells.front()));
    for (std::size_t i = 1; i < cells.size(); ++i) grid->SetItem(n, static_cast<int>(i), wstr(cells[i]));
    uidef::grid::paint_row(grid, n);
}
void fit_columns(wxListCtrl* grid, int widest) {
    for (int c = 0; c < grid->GetColumnCount(); ++c) {
        wxListItem head; head.SetMask(wxLIST_MASK_TEXT); grid->GetColumn(c, head);
        int width = grid->GetTextExtent(head.GetText()).GetWidth();
        const auto rows = std::min(grid->GetItemCount(), 200);
        for (int r = 0; r < rows; ++r) width = std::max(width, grid->GetTextExtent(grid->GetItemText(r, c)).GetWidth());
        grid->SetColumnWidth(c, std::min(width + 18, widest));
    }
}
std::string heading(std::string key) {
    // DESCRIBE's words, as short as the Metadata page's headings.
    if (key == "index") return "#";
    if (key == "length") return "Len";
    if (key == "decimals") return "Dec";
    std::replace(key.begin(), key.end(), '_', ' ');
    if (!key.empty() && key[0] >= 'a' && key[0] <= 'z') key[0] = static_cast<char>(key[0] - 'a' + 'A');
    return key;
}
}

CommandPanelPage::CommandPanelPage(wxWindow* frame, Ask ask, Send send)
    : frame_(frame), ask_(std::move(ask)), send_(std::move(send)),
      commands_(named<wxComboBox>(frame, "PNL_CMD")),
      note_(named<wxStaticText>(frame, "PNL_NOTE")), why_(named<wxStaticText>(frame, "PNL_WHY")),
      state_note_(named<wxStaticText>(frame, "PNL_STAT_L")),
      forms_(grid_in(frame, "PNL_FORMBX")), blanks_(new wxScrolledWindow(named<wxWindow>(frame, "PNL_BLANKS"))),
      text_(named<wxTextCtrl>(frame, "PNL_LINE")),
      response_(grid_in(frame, "PNL_OUT")), grid_(grid_in(frame, "PNL_GRID")) {
    for (const auto& name : dottalk::workbench::panel_commands()) commands_->Append(wstr(name));
    commands_->SetSelection(0);
    for (auto* label : {note_, why_, state_note_}) one_line(label);
    // The page is not large, and less so with large text: the weights share it
    // and each part scrolls, so the command line and Run stay in view.
    for (auto* grid : {forms_, response_, grid_}) { grid->ClearAll(); grid->SetMinSize(wxSize(1, 1)); }
    named<wxWindow>(frame, "PNL_RESULT")->SetMinSize(wxSize(1, 1));
    blanks_->SetMinSize(wxSize(1, 1)); blanks_->SetScrollRate(8, 8);
    blanks_->GetParent()->GetSizer()->Add(blanks_, 1, wxEXPAND);
    forms_->SetSingleStyle(wxLC_SINGLE_SEL);
    forms_->InsertColumn(0, "Forms", wxLIST_FORMAT_LEFT, 200);
    text_->SetEditable(false);
    response_->InsertColumn(0, "Engine response", wxLIST_FORMAT_LEFT, 600);
    response_->SetFont(wxFontInfo(10).Family(wxFONTFAMILY_TELETYPE));
    commands_->Bind(wxEVT_COMBOBOX, [this](wxCommandEvent&) { action("refresh"); });
    forms_->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent&) { select_form(); });
    update_line();
}

const PanelForm* CommandPanelPage::form() const {
    const auto n = forms_->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    return n >= 0 && static_cast<std::size_t>(n) < command_.forms.size() ? &command_.forms[static_cast<std::size_t>(n)] : nullptr;
}

void CommandPanelPage::action(const std::string& name) {
    if (!enabled_) return;
    const auto command = commands_->GetStringSelection().ToStdString();
    if (name == "refresh") ask_(command, {});
    else if (name == "run") { if (ready_) ask_(command, line_); }
    else if (name == "send") { if (!line_.empty()) send_(line_); }
    else if (name == "copy" && !line_.empty() && wxTheClipboard->Open()) {
        wxTheClipboard->SetData(new wxTextDataObject(text_->GetValue()));
        wxTheClipboard->Close();
        set_note(why_, "Copied.");
    }
}

void CommandPanelPage::show(const dottalk::workbench::SessionSnapshot& snapshot) {
    if (!snapshot.panel.filled) return;
    const auto same = [&] {
        const auto& next = snapshot.panel.command.forms;
        return snapshot.panel.command.name == command_.name && next.size() == command_.forms.size() &&
            std::equal(next.begin(), next.end(), command_.forms.begin(), [](const auto& a, const auto& b) {
                return a.line == b.line && a.readable == b.readable; });
    }();
    const std::string selected = form() ? form()->line : std::string();
    command_ = snapshot.panel.command;
    report_ = snapshot.panel.report;
    if (!command_.ok()) set_note(note_, command_.error);
    else set_note(note_, std::to_string(command_.forms.size()) + " forms, from the HELP store built " +
        (command_.store_built.empty() ? "on an unknown date" : command_.store_built) + "." +
        (command_.warning.empty() ? "" : " " + command_.warning));
    if (command_.ok()) {
        std::string about = command_.summary;
        for (const auto& n : command_.notes) about += "\n- " + n;
        note_->SetToolTip(wstr(about));
    }
    // What is typed stays while the forms are the same; reading them again
    // after a Run must not clear the blanks.
    if (!same) {
        forms_->DeleteAllItems();
        for (const auto& f : command_.forms) {
            const auto prefix = command_.name + " ";
            const auto shown = f.line.rfind(prefix, 0) == 0 ? f.line.substr(prefix.size()) : f.line;
            add_row(forms_, {shown + (f.readable ? "" : "   (text only)")});
        }
        fit_columns(forms_, 600);
        if (!command_.forms.empty() && !pick_form(selected)) pick_form(command_.forms.front().line);
        if (command_.forms.empty()) rebuild_blanks();
    }
    update_line();
    if (!snapshot.transcript.empty() || !snapshot.error.empty()) {
        response_->DeleteAllItems();
        std::istringstream lines(snapshot.transcript);
        std::string line; int count = 0;
        while (count < 2000 && std::getline(lines, line)) { add_row(response_, {line}); ++count; }
        if (std::getline(lines, line)) add_row(response_, {"... the rest is on the Engine response page"});
        if (!snapshot.error.empty()) add_row(response_, {"Refused: " + snapshot.error});
        fit_columns(response_, 2000);
    }
    show_state();
    // After a Run, the first thing the command said, beside the button. With no
    // state to show, or a refusal, the whole response comes forward.
    if (!snapshot.error.empty() || !snapshot.transcript.empty()) {
        std::istringstream lines(snapshot.transcript);
        std::string said, line; std::getline(lines, line);   // the echoed command
        while (said.empty() && std::getline(lines, line)) said = line;
        if (!snapshot.error.empty()) said = "Refused: " + snapshot.error;
        if (!said.empty()) set_note(why_, said);
        named<wxNotebook>(frame_, "PNL_RESULT")->ChangeSelection(
            snapshot.error.empty() && !command_.state_report.empty() ? 0 : 1);
    }
}

void CommandPanelPage::show_state() {
    grid_->Freeze();
    grid_->ClearAll();
    if (command_.state_report.empty()) set_note(state_note_, "This command reports no state; see Response.");
    else {
        set_note(state_note_, report_.error.empty() ? report_.note : report_.error);
        state_note_->SetToolTip(wstr("From " + command_.state_report));
        // A column nobody fills takes room from the ones that matter.
        std::vector<std::size_t> used;
        for (std::size_t c = 0; c < report_.columns.size(); ++c)
            if (std::any_of(report_.rows.begin(), report_.rows.end(), [c](const auto& cells) { return !cells[c].empty(); }))
                used.push_back(c);
        for (const auto c : used)
            grid_->InsertColumn(grid_->GetColumnCount(), wstr(heading(report_.columns[c])));
        for (const auto& all : report_.rows) {
            std::vector<std::string> cells;
            for (const auto c : used) cells.push_back(all[c]);
            if (!cells.empty()) add_row(grid_, cells);
        }
        fit_columns(grid_, 260);
    }
    grid_->Thaw();
}

void CommandPanelPage::enable(bool on) {
    enabled_ = on;
    for (const char* name : {"PNL_TOOLS", "PNL_FORMS", "PNL_BLANKS", "PNL_ACTS"}) named<wxWindow>(frame_, name)->Enable(on);
    if (on) update_line();
}

bool CommandPanelPage::pick_command(const std::string& name) {
    if (!commands_->SetStringSelection(wstr(name))) return false;
    wxCommandEvent chosen(wxEVT_COMBOBOX, commands_->GetId()); chosen.SetEventObject(commands_);
    return commands_->GetEventHandler()->ProcessEvent(chosen);
}

bool CommandPanelPage::pick_form(const std::string& usage_line) {
    for (std::size_t i = 0; i < command_.forms.size(); ++i)
        if (command_.forms[i].line == usage_line) {
            forms_->SetItemState(static_cast<long>(i), wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
            forms_->EnsureVisible(static_cast<long>(i));
            select_form(); return true;
        }
    return false;
}

void CommandPanelPage::select_form() { rebuild_blanks(); update_line(); }

void CommandPanelPage::rebuild_blanks() {
    inputs_.clear();
    blanks_->Freeze();
    blanks_->DestroyChildren();
    auto* rows = new wxFlexGridSizer(2, 6, 8);
    rows->AddGrowableCol(1, 1);
    const auto* f = form();
    if (f) {
        const auto kept = typed_.find(f->line);
        for (std::size_t i = 0; i < f->inputs.size(); ++i) {
            const auto& in = f->inputs[i];
            const auto value = kept != typed_.end() && i < kept->second.size() ? kept->second[i] : std::string();
            wxWindow* control = nullptr;
            if (in.is_switch) {
                rows->AddSpacer(1);
                auto* box = new wxCheckBox(blanks_, wxID_ANY, wstr(in.label));
                box->SetValue(!value.empty());
                box->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { update_line(); });
                control = box;
            } else {
                rows->Add(new wxStaticText(blanks_, wxID_ANY,
                    wstr(in.label + (in.repeats ? " ..." : ""))), 0, wxALIGN_CENTER_VERTICAL);
                if (!in.choices.empty()) {
                    auto* box = new wxComboBox(blanks_, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, nullptr, wxCB_READONLY);
                    if (!in.required) box->Append(wxEmptyString);
                    for (const auto& c : in.choices) box->Append(wstr(c));
                    if (!value.empty()) box->SetStringSelection(wstr(value));
                    box->Bind(wxEVT_COMBOBOX, [this](wxCommandEvent&) { update_line(); });
                    control = box;
                } else {
                    auto* box = new wxTextCtrl(blanks_, wxID_ANY, wstr(value));
                    if (!in.required) box->SetHint("optional");
                    box->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { update_line(); });
                    control = box;
                }
            }
            control->SetName(wxString::Format("PNL_IN_%d", static_cast<int>(i)));
            rows->Add(control, 1, wxEXPAND);
            inputs_.push_back(control);
        }
        if (f->readable && f->inputs.empty()) rows->Add(new wxStaticText(blanks_, wxID_ANY, "Nothing to fill in."));
    }
    blanks_->SetSizer(rows, true);
    if (f) for (std::size_t i = 0; i < inputs_.size(); ++i)
        if (!f->inputs[i].required) inputs_[i]->SetToolTip("May be left out.");
    // New controls take their parent's letters, which are already at the chosen
    // size, and dress() would enlarge them again. Start them from the system's.
    for (auto* child : blanks_->GetChildren()) {
        child->SetFont(wxSystemSettings::GetFont(wxSYS_DEFAULT_GUI_FONT));
        uidef_text::dress(child);
    }
    // GTK applies a font to a new control later, so its first best size is that
    // of the old letters: measure once now and once when they are in.
    const auto fit = [this] {
        for (auto* child : blanks_->GetChildren()) child->InvalidateBestSize();
        for (auto* control : inputs_) control->SetMinSize(wxSize(60, -1));
        blanks_->FitInside(); blanks_->Layout();
    };
    fit();
    blanks_->CallAfter(fit);
    blanks_->Thaw();
}

std::vector<std::string> CommandPanelPage::values() const {
    std::vector<std::string> out;
    for (auto* control : inputs_) {
        // The same conversion as the command box, so both send the same bytes.
        if (auto* box = dynamic_cast<wxCheckBox*>(control)) out.push_back(box->GetValue() ? "on" : "");
        else if (auto* pick = dynamic_cast<wxComboBox*>(control)) out.push_back(pick->GetStringSelection().ToStdString());
        else out.push_back(static_cast<wxTextCtrl*>(control)->GetValue().ToStdString());
    }
    return out;
}

void CommandPanelPage::fill(const std::vector<std::string>& given) {
    for (std::size_t i = 0; i < inputs_.size() && i < given.size(); ++i) {
        if (auto* box = dynamic_cast<wxCheckBox*>(inputs_[i])) box->SetValue(!given[i].empty());
        else if (auto* pick = dynamic_cast<wxComboBox*>(inputs_[i])) pick->SetStringSelection(wstr(given[i]));
        else static_cast<wxTextCtrl*>(inputs_[i])->ChangeValue(wstr(given[i]));
    }
    update_line();
}

void CommandPanelPage::update_line() {
    const auto* f = form();
    ready_ = false; line_.clear();
    bool usable = false;
    if (f && !f->readable) {
        // Shown for the command box, never guessed at.
        line_ = f->line; usable = true;
        set_note(why_, "Not a form: " + f->why_not + ". Use the command box.");
    } else if (f) {
        const auto now = values();
        typed_[f->line] = now;
        std::string why;
        ready_ = usable = dottalk::workbench::build_command_line(*f, now, line_, why);
        set_note(why_, ready_ ? command_.changes : why);
    } else set_note(why_, "Nothing runs until you press Run.");
    text_->ChangeValue(wstr(line_));
    named<wxWindow>(frame_, "PNL_RUN")->Enable(ready_);
    for (const char* name : {"PNL_COPY", "PNL_SEND"}) named<wxWindow>(frame_, name)->Enable(usable);
}

}
