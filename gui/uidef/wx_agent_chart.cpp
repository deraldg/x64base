// @dottalk.file v1
// subsystem: gui
// layer: view
// owns: the Workbench chart dialog and agent output window (Agents menu)
// project: project.x64base.runtime
// lane: agent_objects
// owner: member.derald
// status: experimental

// gui/uidef/wx_agent_chart.cpp -- see wx_agent_chart.hpp for why the
// Workbench runs the in-line AGENT command instead of drawing charts itself.

#include "wx_agent_chart.hpp"

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/combobox.h>
#include <wx/dialog.h>
#include <wx/frame.h>
#include <wx/image.h>
#include <wx/radiobox.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/statbmp.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/utils.h>

#include <algorithm>
#include <cctype>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

namespace uidef::agents {

namespace {

wxString w(const std::string& s) { return wxString::FromUTF8(s.c_str()); }

std::string up(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string word(const wxString& v)
{
    std::istringstream in(v.ToStdString());
    std::string t;
    in >> t;
    return up(t);
}

// The agent's last "AGENT MERMAID: ..." line that is not the "written to"
// summary: the drawing note, or the refusal.
std::string agent_note(const std::string& transcript)
{
    std::istringstream in(transcript);
    std::string line, note;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        const auto at = line.find("AGENT MERMAID: ");
        if (at == std::string::npos || line.find(" written to ") != std::string::npos) continue;
        note = line.substr(at + 15);
    }
    return note;
}

} // namespace

std::string ask_chart(wxWindow* parent, const ChartChoices& c)
{
    wxDialog dialog(parent, wxID_ANY, "Chart table data", wxDefaultPosition, wxDefaultSize,
                    wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER, "AGENT_CHART_DIALOG");
    auto* top = new wxBoxSizer(wxVERTICAL);
    top->Add(new wxStaticText(&dialog, wxID_ANY,
                 "The MERMAID agent counts or totals one field with a SQLSEL GROUP BY,\n"
                 "shows you the numbers, and draws them. The same command works in a script."),
             0, wxALL, 10);
    auto* grid = new wxFlexGridSizer(2, 6, 8);
    grid->AddGrowableCol(1, 1);

    auto* table = new wxChoice(&dialog, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, nullptr, 0,
                               wxDefaultValidator, "AGENT_TABLE");
    for (const auto& t : c.tables) table->Append(w(t));
    {
        const auto it = std::find(c.tables.begin(), c.tables.end(), c.table);
        table->SetSelection(it != c.tables.end() ? static_cast<int>(it - c.tables.begin()) : (c.tables.empty() ? -1 : 0));
    }
    grid->Add(new wxStaticText(&dialog, wxID_ANY, "Table"), 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(table, 1, wxEXPAND);

    const wxString kinds[] = {"Pie", "Bar", "Line"};
    auto* kind = new wxRadioBox(&dialog, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, 3, kinds, 3,
                                wxRA_SPECIFY_COLS, wxDefaultValidator, "AGENT_KIND");
    grid->Add(new wxStaticText(&dialog, wxID_ANY, "Chart"), 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(kind, 1, wxEXPAND);

    auto* by = new wxComboBox(&dialog, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(220, -1), 0, nullptr, 0,
                              wxDefaultValidator, "AGENT_BY");
    auto* measure_field = new wxComboBox(&dialog, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(220, -1), 0,
                                         nullptr, 0, wxDefaultValidator, "AGENT_MEASURE_FIELD");
    auto fill_fields = [&]() {
        by->Clear();
        measure_field->Clear();
        const int sel = table->GetSelection();
        if (sel >= 0 && static_cast<std::size_t>(sel) < c.tables.size() && c.tables[sel] == c.table)
            for (const auto& f : c.fields) { by->Append(w(f)); measure_field->Append(w(f)); }
    };
    fill_fields();
    table->Bind(wxEVT_CHOICE, [&](wxCommandEvent&) { fill_fields(); });
    grid->Add(new wxStaticText(&dialog, wxID_ANY, "Group by field"), 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(by, 1, wxEXPAND);

    const wxString measures[] = {"COUNT", "SUM", "AVG", "MIN", "MAX"};
    auto* measure = new wxChoice(&dialog, wxID_ANY, wxDefaultPosition, wxDefaultSize, 5, measures, 0,
                                 wxDefaultValidator, "AGENT_MEASURE");
    measure->SetSelection(0);
    auto* mrow = new wxBoxSizer(wxHORIZONTAL);
    mrow->Add(measure, 0, wxRIGHT, 6);
    mrow->Add(new wxStaticText(&dialog, wxID_ANY, "of"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
    mrow->Add(measure_field, 1, wxEXPAND);
    grid->Add(new wxStaticText(&dialog, wxID_ANY, "Measure"), 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(mrow, 1, wxEXPAND);
    auto sync_measure = [&]() {
        measure_field->Enable(measure->GetSelection() > 0);
    };
    sync_measure();
    measure->Bind(wxEVT_CHOICE, [&](wxCommandEvent&) { sync_measure(); });

    top->Add(grid, 1, wxEXPAND | wxLEFT | wxRIGHT, 10);
    auto* problem = new wxStaticText(&dialog, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0,
                                     "AGENT_PROBLEM");
    top->Add(problem, 0, wxEXPAND | wxALL, 10);
    top->Add(dialog.CreateSeparatedButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, 10);
    dialog.SetSizerAndFit(top);

    std::string command;
    dialog.Bind(wxEVT_BUTTON, [&](wxCommandEvent& e) {
        if (e.GetId() != wxID_OK) { e.Skip(); return; }
        const int t = table->GetSelection();
        const std::string field = word(by->GetValue());
        const std::string mf = word(measure_field->GetValue());
        const int m = measure->GetSelection();
        if (t < 0) { problem->SetLabel("Open a table first."); return; }
        if (field.empty()) { problem->SetLabel("Choose the field to group by."); return; }
        if (m > 0 && mf.empty()) { problem->SetLabel("Choose the numeric field to measure."); return; }
        if (kind->GetSelection() == 0 && m > 1) {
            problem->SetLabel("A pie shows parts of a whole: use COUNT or SUM, or choose Bar or Line.");
            return;
        }
        command = "AGENT MERMAID " + c.tables[static_cast<std::size_t>(t)] + " BY " + field + " " +
                  (kind->GetSelection() == 0 ? "PIE" : kind->GetSelection() == 1 ? "BAR" : "LINE");
        if (m > 0) command += " " + measures[m].ToStdString() + " " + mf;
        dialog.EndModal(wxID_OK);
    });
    if (dialog.ShowModal() != wxID_OK) return {};
    return command;
}

fs::path written_file(const std::string& transcript, const fs::path& agents_dir)
{
    std::istringstream in(transcript);
    std::string line, name;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.find("AGENT MERMAID: ") == std::string::npos) continue;
        const auto at = line.rfind(" written to ");
        if (at == std::string::npos) continue;
        name = line.substr(at + 12);
    }
    if (name.empty()) return {};
    const fs::path p(name);
    return p.is_absolute() ? p : agents_dir / p;
}

wxFrame* show_output(wxWindow* parent, const std::string& command, const std::string& transcript,
                     const fs::path& agents_dir)
{
    if (!wxImage::FindHandler(wxBITMAP_TYPE_PNG)) wxImage::AddHandler(new wxPNGHandler);
    const fs::path mmd = written_file(transcript, agents_dir);
    fs::path png = mmd, svg = mmd;
    if (!mmd.empty()) { png.replace_extension(".png"); svg.replace_extension(".svg"); }
    std::error_code ec;
    const bool have_png = !mmd.empty() && fs::is_regular_file(png, ec);
    const bool have_svg = !mmd.empty() && fs::is_regular_file(svg, ec);

    auto* frame = new wxFrame(parent, wxID_ANY, w("Agent output -- " + (mmd.empty() ? command : mmd.filename().string())),
                              wxDefaultPosition, wxSize(1000, 820), wxDEFAULT_FRAME_STYLE | wxFRAME_FLOAT_ON_PARENT,
                              "AGENT_OUTPUT");
    auto* top = new wxBoxSizer(wxVERTICAL);
    top->Add(new wxStaticText(frame, wxID_ANY, w(command), wxDefaultPosition, wxDefaultSize, 0, "AGENT_COMMAND"),
             0, wxALL, 8);

    std::string note = agent_note(transcript);
    if (mmd.empty() && note.empty()) note = "the agent wrote nothing; the transcript below says why.";
    auto* label = new wxStaticText(frame, wxID_ANY, w(note), wxDefaultPosition, wxDefaultSize, 0, "AGENT_NOTE");
    top->Add(label, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

    if (have_png) {
        wxImage img;
        if (img.LoadFile(w(png.string()), wxBITMAP_TYPE_PNG) && img.IsOk()) {
            // Fit the picture in the window's width, keeping its shape; never
            // enlarge it.
            const int max_w = 960, max_h = 560;
            const double s = std::min({1.0, static_cast<double>(max_w) / img.GetWidth(),
                                       static_cast<double>(max_h) / img.GetHeight()});
            if (s < 1.0) img.Rescale(static_cast<int>(img.GetWidth() * s), static_cast<int>(img.GetHeight() * s),
                                     wxIMAGE_QUALITY_HIGH);
            auto* scroll = new wxScrolledWindow(frame, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                                wxHSCROLL | wxVSCROLL, "AGENT_PICTURE");
            scroll->SetBackgroundColour(*wxWHITE);
            auto* pic = new wxStaticBitmap(scroll, wxID_ANY, wxBitmap(img), wxDefaultPosition, wxDefaultSize, 0,
                                           "AGENT_IMAGE");
            auto* ps = new wxBoxSizer(wxVERTICAL);
            ps->Add(pic, 0, wxALIGN_CENTER_HORIZONTAL | wxALL, 4);
            scroll->SetSizer(ps);
            scroll->SetScrollRate(10, 10);
            scroll->SetMinSize(wxSize(-1, std::min(max_h, img.GetHeight() + 12)));
            top->Add(scroll, 3, wxEXPAND | wxLEFT | wxRIGHT, 8);
        }
    }

    auto* text = new wxTextCtrl(frame, wxID_ANY, w(transcript), wxDefaultPosition, wxDefaultSize,
                                wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP, wxDefaultValidator, "AGENT_TEXT");
    text->SetFont(wxFont(wxFontInfo(9).Family(wxFONTFAMILY_TELETYPE)));
    text->SetInsertionPoint(0);   // start at the SQLSEL and its rows, not the last line
    text->ShowPosition(0);
    top->Add(text, have_png ? 2 : 5, wxEXPAND | wxALL, 8);

    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    auto add_open = [&](const char* caption, const fs::path& target, bool enabled) {
        auto* b = new wxButton(frame, wxID_ANY, caption);
        b->Enable(enabled);
        const wxString where = w(target.string());
        b->Bind(wxEVT_BUTTON, [where](wxCommandEvent&) { wxLaunchDefaultApplication(where); });
        buttons->Add(b, 0, wxRIGHT, 6);
    };
    add_open("Open SVG", svg, have_svg);
    add_open("Open .mmd", mmd, !mmd.empty());
    add_open("Open folder", agents_dir, true);
    buttons->AddStretchSpacer(1);
    auto* close = new wxButton(frame, wxID_CLOSE, "Close");
    close->Bind(wxEVT_BUTTON, [frame](wxCommandEvent&) { frame->Close(); });
    buttons->Add(close, 0);
    top->Add(buttons, 0, wxEXPAND | wxALL, 8);

    frame->SetSizer(top);
    frame->Layout();
    frame->CentreOnParent();
    frame->Show();
    return frame;
}

} // namespace uidef::agents
