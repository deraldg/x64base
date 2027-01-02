// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: running a function of a Dot program from an app, and the window with its answer
// project: project.x64base.gui
// lane: AIF-224
// owner: member.derald
// status: experimental

// gui/uidef/uidef_dot.cpp -- see uidef_dot.hpp.
#include "uidef_dot.hpp"

#include <wx/wx.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

#include "uidef_data.hpp"
#include "uidef_grid.hpp"
#include "uidef_words_wx.hpp"
#include "uidef_work.hpp"

extern "C" void uidef_host_dress(wxWindow* top);

namespace uidef::dot {
namespace {

namespace fs = std::filesystem;
using uidef::words::tr;
using uidef::words::trw;

std::string from_env(const char* name) {
    const char* v = std::getenv(name);
    return v ? v : "";
}

class Said final : public wxDialog {
public:
    Said(wxFrame* frame, const std::string& title, const std::string& said)
        : wxDialog(frame, wxID_ANY, wxString::FromUTF8(title.c_str()), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER) {
        SetName("dot.answer");
        auto* all = new wxBoxSizer(wxVERTICAL);
        wxString shown = wxString::FromUTF8(said.c_str());
        if (shown.empty() && !said.empty()) shown = wxString(said.c_str(), wxConvISO8859_1);
        auto* text = new wxTextCtrl(this, wxID_ANY, shown, wxDefaultPosition, FromDIP(wxSize(660, 260)), wxTE_MULTILINE | wxTE_READONLY);
        text->SetName("dot.said");
        text->SetFont(wxFont(wxFontInfo(GetFont().GetPointSize()).Family(wxFONTFAMILY_TELETYPE)));
        all->Add(text, 1, wxEXPAND | wxALL, 10);
        auto* close = new wxButton(this, wxID_CANCEL, trw("Close"));
        all->Add(close, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxBOTTOM, 10);
        SetSizerAndFit(all);
        uidef_host_dress(this);
        CentreOnParent();
        close->SetDefault();
        close->SetFocus();
    }
};

// What came out, or why it could not run.
std::string ask(wxFrame* frame, uidef::data::Provider& data, const Function& f, bool& ok) {
    std::vector<std::string> values;
    for (const auto& name : f.fields) {
        std::string value;
        char type = 'C';
        if (!uidef::grid::selected_field(frame, name, value, &type))
            return tr("Select a row first, in a list that has the field {field}.", {{"field", name}});
        values.push_back(literal(type, value));
        if (values.back().empty()) return tr("The field {field} of this row cannot be given to the program: {value}", {{"field", name}, {"value", value}});
    }
    const std::string engine = from_env("UIDEF_ENGINE"), dbf = from_env("UIDEF_DBF_ROOT"), lmdb = from_env("UIDEF_LMDB_ROOT");
    if (std::error_code ec; engine.empty() || !fs::is_regular_file(engine, ec)) return tr("The program that runs Dot was not found ({file}). Start the app with its launcher.", {{"file", engine.empty() ? "UIDEF_ENGINE" : engine}});
    const fs::path room = fs::absolute(fs::path(lmdb.empty() ? "." : lmdb) / "work");
    std::error_code ec;
    fs::create_directories(room, ec);
    const std::string program = (room / "run_dot.prg").generic_string(), script = (room / "run_dot.dts").generic_string(), out = (room / "run_dot.txt").generic_string();
    fs::remove(out, ec);
    std::ofstream(program, std::ios::binary) << call(f, values);
    std::ofstream to(script, std::ios::binary);
    to << "SET PATH DBF " << dbf << "\nSET PATH INDEXES " << dbf << "\nSET PATH LMDB " << lmdb << "\nDO \"" << program << "\" OUT \"" << out << "\"\n";
    if (!to.flush()) return tr("The program could not be written to {file}.", {{"file", room.string()}});
    to.close();
    const auto ran = uidef::work::run_aside(data, {engine, "--script", script});
    if (!ran.why.empty()) return ran.why;
    std::ifstream in(out, std::ios::binary);
    std::stringstream printed;
    printed << in.rdbuf();
    const Answer a = answer(printed.str());
    ok = a.ok;
    std::cout << "uidef_dot: " << f.name << (a.ok ? " done" : " stopped") << ", ended " << ran.code << " after " << ran.ms << " ms" << std::endl;
    uidef::grid::read_all_again();
    return (!a.text.empty() ? a.text : tr("Done.") + "\n") + (ran.back.empty() ? "" : "\n" + ran.back);
}

} // namespace

void run(wxFrame* frame, uidef::data::Provider& data, const std::string& title, const std::string& folder, const std::string& target) {
    const Function f = find(folder, target);
    bool ok = false;
    const std::string said = f.error.empty() ? ask(frame, data, f, ok) : tr("Not available: {why}", {{"why", f.error}});
    Said(frame, title, said).ShowModal();
}

} // namespace uidef::dot
