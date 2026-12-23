// @dottalk.file v1
// subsystem: gui
// layer: adapter
// owns: the TupTalk page's controls: form list, one control per blank, command line, response, state grid
// project: project.x64base.gui
// lane: self-describing-objects
// owner: member.derald
// status: candidate
#pragma once
#include "workbench_session.hpp"
#include <wx/checkbox.h>
#include <wx/combobox.h>
#include <wx/listctrl.h>
#include <wx/scrolwin.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <functional>
#include <map>
#include <string>
#include <vector>

// DQ-0069 step 3. The frame is authored (author_workbench.py, LIVE_PANEL); the
// forms and blanks come from DESCRIBE COMMAND. Nothing runs until Run is
// pressed, and the line shown is the line that runs (choice P-h).
namespace uidef::panel {

class CommandPanelPage {
public:
    // ask(command, line): describe the command and read its state, after running
    // the line when there is one. send(line): put it in the command box.
    using Ask = std::function<void(const std::string& command, const std::string& line)>;
    using Send = std::function<void(const std::string& line)>;
    CommandPanelPage(wxWindow* frame, Ask ask, Send send);

    void action(const std::string& name);   // refresh | copy | run | send
    void show(const dottalk::workbench::SessionSnapshot& snapshot);
    void enable(bool on);

    // For the smoke: the same controls a person uses.
    bool pick_command(const std::string& name);
    bool pick_form(const std::string& usage_line);
    void fill(const std::vector<std::string>& values);
    std::string line() const { return line_; }
    std::size_t form_count() const { return command_.forms.size(); }
    std::size_t blank_count() const { return inputs_.size(); }
    const dottalk::workbench::PanelReport& report() const { return report_; }

private:
    void select_form();
    void rebuild_blanks();
    void update_line();
    void show_state();
    std::vector<std::string> values() const;
    const dottalk::workbench::PanelForm* form() const;

    wxWindow* frame_;
    Ask ask_;
    Send send_;
    wxComboBox* commands_;
    wxStaticText *note_, *why_, *state_note_;
    wxListCtrl* forms_;
    wxScrolledWindow* blanks_;
    wxTextCtrl* text_;
    wxListCtrl *response_, *grid_;
    dottalk::workbench::PanelCommand command_;
    dottalk::workbench::PanelReport report_;
    std::vector<wxWindow*> inputs_;                             // owned by blanks_
    std::map<std::string, std::vector<std::string>> typed_;     // by usage line
    std::string line_;
    bool ready_{}, enabled_{true};
};

}
