// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: the shared words of the house apps as wx texts, and on the buttons wx makes itself
// project: project.x64base.gui
// lane: AIF-120, AIF-201
// owner: member.derald
// status: experimental
#pragma once

#include <wx/msgdlg.h>
#include <wx/window.h>

#include "uidef_words.hpp"

namespace uidef::words {

inline wxString trw(std::string_view english) { return wxString::FromUTF8(tr(english).c_str()); }
inline wxString trw(std::string_view english, std::initializer_list<std::pair<const char*, std::string>> values) {
    return wxString::FromUTF8(tr(english, values).c_str());
}

// OK, Cancel and Close on a dialog that wx made the buttons of. In English they stay wx's own.
inline void name_buttons(wxWindow* dialog) {
    if (column() == 0) return;
    for (const auto& [id, label] : {std::pair(wxID_OK, "OK"), std::pair(wxID_CANCEL, "Cancel"), std::pair(wxID_CLOSE, "Close")})
        if (wxWindow* button = wxWindow::FindWindowById(id, dialog)) button->SetLabel(trw(label));
}

// Yes and No on a question.
inline void name_buttons(wxMessageDialog& question) {
    if (column() != 0) question.SetYesNoLabels(trw("Yes"), trw("No"));
}

// A message with one button.
inline void tell(wxWindow* parent, const wxString& what, const wxString& title) {
    wxMessageDialog box(parent, what, title, wxOK | wxICON_INFORMATION);
    if (column() != 0) box.SetOKLabel(trw("OK"));
    box.ShowModal();
}

} // namespace uidef::words
