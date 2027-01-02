// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: the window of a work form, and running the app's program for it
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_work.cpp -- see uidef_work.hpp.
#include "uidef_work.hpp"

#include <wx/wx.h>
#include <wx/combobox.h>
#include <wx/display.h>
#include <wx/filename.h>
#include <wx/utils.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

#include "uidef_data.hpp"
#include "uidef_date_text.hpp"
#include "uidef_grid.hpp"
#include "uidef_words_wx.hpp"

extern "C" void uidef_host_dress(wxWindow* top);

namespace uidef::work {
using uidef::words::tr;
using uidef::words::trw;
namespace {

namespace fs = std::filesystem;

wxString text(const std::string& s) {
    const wxString w = wxString::FromUTF8(s.c_str());
    return w.empty() && !s.empty() ? wxString(s.c_str(), wxConvISO8859_1) : w;
}
std::string from_env(const char* name) {
    const char* v = std::getenv(name);
    return v ? v : "";
}
// One line: a box cannot smuggle a second field into the request.
std::string one_line(std::string s) {
    std::replace_if(s.begin(), s.end(), [](unsigned char c) { return c < 32; }, ' ');
    const auto b = s.find_first_not_of(' ');
    return b == std::string::npos ? std::string() : s.substr(b, s.find_last_not_of(' ') - b + 1);
}

// Who signed in, for as long as the app runs.
struct SignedIn { wxString who, secret; };
SignedIn& signed_in() { static SignedIn s; return s; }

struct Box {
    const Field* field = nullptr;
    wxTextCtrl* line = nullptr;
    wxComboBox* list = nullptr;
    wxCheckBox* check = nullptr;
    std::vector<std::string> values, shown;     // of a choice
    bool offered = false;                       // its lines are offered while one types
};

class Window final : public wxDialog {
public:
    Window(wxFrame* frame, uidef::data::Provider& data, const Setup& setup, const Form& form)
        : wxDialog(frame, wxID_ANY, text(form.title), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
          frame_(frame), data_(data), setup_(setup), form_(form) {
        SetName(text("work." + form.id));
        auto* all = new wxBoxSizer(wxVERTICAL);
        if (!form.about.empty()) {
            auto* about = new wxStaticText(this, wxID_ANY, text(form.about));
            about->Wrap(FromDIP(620));
            all->Add(about, 0, wxALL, 10);
        }
        auto* boxes = new wxFlexGridSizer(2, 8, 10);
        boxes->AddGrowableCol(1, 1);
        // The boxes scroll when the screen is too low for them; the buttons and the answer always stay in sight.
        auto* pane = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxTAB_TRAVERSAL);
        pane->SetScrollRate(0, FromDIP(10));
        const auto is_short = [](const Field& f) { return f.kind == "number" || f.kind == "date"; };
        const Field* before = nullptr;              // a small box that still has room beside it
        wxBoxSizer* line = nullptr;
        for (const Field& f : form.fields) {
            Box b;
            b.field = &f;
            wxWindow* made = nullptr;
            const wxSize wide(FromDIP(440), -1);
            if (f.kind == "choice") made = b.list = new wxComboBox(pane, wxID_ANY, wxEmptyString, wxDefaultPosition, wide);
            else if (f.kind == "check") made = b.check = new wxCheckBox(pane, wxID_ANY, wxEmptyString);
            else made = b.line = new wxTextCtrl(pane, wxID_ANY, wxEmptyString, wxDefaultPosition, f.kind == "text" ? wide : wxSize(FromDIP(f.kind == "secret" ? 260 : 150), -1),
                                                      f.kind == "secret" ? wxTE_PASSWORD : 0);
            if (f.kind == "date") b.line->SetHint(trw("YYYY-MM-DD"));
            made->SetName(text(f.name));
            made->SetToolTip(text(f.help));
            auto* caption = new wxStaticText(pane, wxID_ANY, text(f.caption + (f.needed ? " *" : "")));
            auto* cell = new wxBoxSizer(wxVERTICAL);
            cell->Add(made, 0, f.kind == "choice" || f.kind == "text" ? wxEXPAND : 0);
            if (!f.help.empty()) {
                auto* help = new wxStaticText(pane, wxID_ANY, text(f.help));
                help->SetForegroundColour(uidef::grid::soft_colour());
                cell->Add(help, 0, wxTOP, 2);
            }
            // Two small boxes share a line when what is said under them fits there too.
            if (before && is_short(f) && before->help.size() + f.help.size() <= 70) {
                line->Add(caption, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(10));
                line->Add(cell);
                before = nullptr;
            } else {
                boxes->Add(caption, 0, wxALIGN_CENTER_VERTICAL);
                line = new wxBoxSizer(wxHORIZONTAL);
                line->Add(cell, is_short(f) ? 0 : 1);
                boxes->Add(line, 1, wxEXPAND);
                before = is_short(f) ? &f : nullptr;
            }
            boxes_.push_back(std::move(b));
        }
        pane->SetSizer(boxes);
        const wxSize need = boxes->GetMinSize();
        pane->SetMinSize(need);
        wxSizerItem* fields = all->Add(pane, 0, wxEXPAND | wxLEFT | wxRIGHT, 10);
        auto* row = new wxBoxSizer(wxHORIZONTAL);
        do_ = new wxButton(this, wxID_ANY, text(form.button));
        do_->SetName("work.do");
        try_ = new wxButton(this, wxID_ANY, trw("Try it, save nothing"));
        try_->SetName("work.try");
        auto* close = new wxButton(this, wxID_CANCEL, trw("Close"));
        row->Add(do_, 0, wxRIGHT, 8);
        row->Add(try_, 0, wxRIGHT, 8);
        row->AddStretchSpacer();
        row->Add(close);
        all->Add(row, 0, wxEXPAND | wxALL, 10);
        said_ = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(FromDIP(660), FromDIP(150)),
                               wxTE_MULTILINE | wxTE_READONLY);
        said_->SetName("work.said");
        said_->SetFont(wxFont(wxFontInfo(GetFont().GetPointSize()).Family(wxFONTFAMILY_TELETYPE)));
        wxSizerItem* answer = all->Add(said_, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);
        const int screen = wxDisplay::GetFromWindow(frame);
        const int shown = wxDisplay(screen == wxNOT_FOUND ? 0u : static_cast<unsigned>(screen)).GetClientArea().GetHeight() - FromDIP(60);     // the title bar and a margin
        if (const int over = all->GetMinSize().GetHeight() - shown; over > 0) {
            pane->SetMinSize(wxSize(need.GetWidth() + wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, this), std::max(FromDIP(150), need.GetHeight() - over)));
            fields->SetProportion(1);
            answer->SetProportion(0);
        }
        SetSizerAndFit(all);
        do_->SetDefault();
        do_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { run(false); });
        try_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { run(true); });
        for (Box& b : boxes_) {
            if (b.list) {
                choices(b);
                // Offered from the first key on: GTK opens the offer for text
                // set by the program too, over the box below.
                b.list->Bind(wxEVT_KEY_DOWN, [&b](wxKeyEvent& e) {
                    if (!b.offered) {
                        wxArrayString names;
                        for (const auto& line : b.shown) names.Add(text(line));
                        b.list->AutoComplete(names);
                        b.offered = true;
                    }
                    e.Skip();
                });
            }
            start(b);
        }
        uidef_host_dress(this);
        CentreOnParent();
        first()->SetFocus();
    }

private:
    // The first box that has to be filled in and is not; else the button.
    wxWindow* first() const {
        for (const Box& b : boxes_) {
            if (!b.field->needed) continue;
            if (b.list && b.list->GetValue().empty()) return b.list;
            if (b.line && b.line->GetValue().empty()) return b.line;
        }
        return do_;
    }

    void choices(Box& b) {
        const std::string select = setup_.select(b.field->choices);
        auto rows = data_.view(b.field->choices, select, "", -1);
        // The same thing stays chosen, though its line can say more by now.
        std::string had;
        for (std::size_t i = 0; i < b.shown.size(); ++i)
            if (text(b.shown[i]) == b.list->GetValue()) had = b.values[i];
        b.values.clear();
        b.shown.clear();
        wxArrayString names;
        if (rows)
            for (const auto& r : rows->page(5000)) {
                if (r.values.empty()) continue;
                std::string line;
                for (std::size_t i = r.values.size() > 1 ? 1 : 0; i < r.values.size(); ++i) {
                    const char type = i < r.columns.size() ? r.columns[i].ftype : 'C';
                    const std::string v = one_line(uidef::datetext::shown(type, r.values[i]));
                    if (!v.empty()) line += (line.empty() ? "" : ", ") + v;
                }
                b.values.push_back(one_line(r.values[0]));
                b.shown.push_back(line);
                names.Add(text(line));
            }
        b.list->Set(names);
        const auto at = had.empty() ? b.values.end() : std::find(b.values.begin(), b.values.end(), had);
        b.list->SetValue(at == b.values.end() ? wxString() : names[static_cast<std::size_t>(at - b.values.begin())]);
        b.offered = false;
    }

    // What the box starts with: the row selected behind the form, else the preset.
    void start(Box& b) {
        std::string v;
        const bool taken = !b.field->take.empty() && uidef::grid::selected_field(frame_, b.field->take, v) && !v.empty();
        if (!taken) v = b.field->preset;
        if (b.check) { b.check->SetValue(v == "Y"); return; }
        if (b.line) { b.line->SetValue(text(b.field->kind == "date" ? uidef::datetext::shown('D', v) : v)); return; }
        const auto at = std::find(b.values.begin(), b.values.end(), v);
        if (at != b.values.end()) b.list->SetValue(text(b.shown[static_cast<std::size_t>(at - b.values.begin())]));
    }

    // What was typed or chosen; why says what is wrong with it.
    std::string value(const Box& b, std::string& why) const {
        if (b.check) return b.check->GetValue() ? "Y" : "";
        const std::string v = one_line(std::string((b.list ? b.list->GetValue() : b.line->GetValue()).utf8_str()));
        const std::string& name = b.field->caption;
        if (v.empty()) { if (b.field->needed) why = tr("{field} is needed.", {{"field", name}}); return v; }
        if (b.list) {
            const auto at = std::find(b.shown.begin(), b.shown.end(), v);
            if (at != b.shown.end()) return b.values[static_cast<std::size_t>(at - b.shown.begin())];
            if (std::find(b.values.begin(), b.values.end(), v) != b.values.end()) return v;   // the code itself, typed
            // Typed only in part: good enough when one line has it.
            std::vector<std::size_t> like;
            for (std::size_t i = 0; i < b.shown.size(); ++i)
                if (text(b.shown[i]).Lower().Contains(text(v).Lower())) like.push_back(i);
            if (like.size() == 1) return b.values[like.front()];
            why = tr(like.empty() ? "{field}: nothing in the list is called \"{value}\". Pick one." : "{field}: {n} in the list have \"{value}\". Pick one.",
                     {{"field", name}, {"value", v}, {"n", std::to_string(like.size())}});
            return v;
        }
        if (b.field->kind == "number") {
            char* end = nullptr;
            (void)std::strtod(v.c_str(), &end);
            if (*end) why = tr("{field} must be a number.", {{"field", name}});
        }
        if (b.field->kind == "date" && !uidef::datetext::is_day(v)) why = tr("{field} must be a day such as 2026-01-15.", {{"field", name}});
        return v;
    }

    void say(const std::string& s) { said_->SetValue(text(s)); said_->ShowPosition(0); }

    void run(bool only_try) {
        wxExecuteEnv its;
        wxGetEnvMap(&its.env);
        if (!signed_in().who.empty()) { its.env["UIDEF_WHO"] = signed_in().who; its.env["UIDEF_SECRET"] = signed_in().secret; }
        const std::string dbf = from_env("UIDEF_DBF_ROOT"), lmdb = from_env("UIDEF_LMDB_ROOT");
        std::ostringstream ask;
        ask << "form=" << form_.id << "\ntry=" << (only_try ? 1 : 0) << "\ndbf=" << dbf << "\nlmdb=" << lmdb << "\n";
        for (const Box& b : boxes_) {
            std::string why;
            if (b.field->kind == "secret") {        // as it was typed, and never in the request
                const wxString typed = b.line->GetValue();
                if (b.field->needed && typed.empty()) { say(tr("{field} is needed.", {{"field", b.field->caption}})); return; }
                its.env["UIDEF_SECRET_" + text(b.field->name)] = typed;
                continue;
            }
            const std::string v = value(b, why);
            if (!why.empty()) { say(why); return; }
            if (b.list)     // typed in part: show the whole of what it was taken for
                if (const auto at = std::find(b.values.begin(), b.values.end(), v); at != b.values.end())
                    b.list->SetValue(text(b.shown[static_cast<std::size_t>(at - b.values.begin())]));
            ask << b.field->name << "=" << v << "\n";
        }
        std::string python = from_env("UIDEF_PYTHON");
        if (python.empty()) python = wxGetOsVersion() & wxOS_WINDOWS ? "python" : "python3";
        const fs::path room = fs::path(lmdb.empty() ? "." : lmdb) / "work";
        std::error_code ec;
        fs::create_directories(room, ec);
        const fs::path request = room / "request.txt", answer = room / "answer.txt";
        fs::remove(answer, ec);
        if (std::ofstream out(request, std::ios::binary); !(out << ask.str())) { say(tr("The request could not be written to {file}.", {{"file", request.string()}})); return; }
        do_->Disable();
        try_->Disable();
        say(tr("Working..."));
        Update();
        const Ran ran = run_aside(data_, {python, "-I", setup_.program, request.string(), answer.string()}, &its);
        do_->Enable();
        try_->Enable();
        if (!ran.why.empty()) { say(ran.why); return; }
        const std::string& back = ran.back;
        std::cout << "uidef_work: " << form_.id << (only_try ? " (try)" : "") << " ended " << ran.code << " after " << ran.ms << " ms" << std::endl;
        std::string first_line, rest, page, signs;
        bool signing = false;
        if (std::ifstream in(answer, std::ios::binary); in) {
            std::getline(in, first_line);
            for (std::string line; std::getline(in, line);) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.rfind("OPEN ", 0) == 0) page = line.substr(5);
                else if (line.rfind("SIGNEDIN", 0) == 0) { signing = true; signs = line.substr(std::min<std::size_t>(9, line.size())); }
                else rest += line + "\n";
            }
            if (!first_line.empty() && first_line.back() == '\r') first_line.pop_back();
        }
        fs::remove(answer, ec);      // it can hold a setup code, which is shown once
        if (first_line.empty()) {
            say(tr("The step did not answer, so look at the lists before you do it again.") + "\n\n" + tr("It ran: {program}", {{"program", python + "\n" + setup_.program}}) +
                "\n" + tr("(ended with {code})", {{"code", std::to_string(ran.code)}}) + (back.empty() ? "" : "\n\n" + back));
            uidef::grid::read_all_again();
            return;
        }
        std::cout << "uidef_work: " << first_line << std::endl;
        say(rest + (back.empty() ? "" : "\n" + back));
        if (!page.empty()) show_page(page, lmdb);
        uidef::grid::read_all_again();
        if (only_try || first_line != "OK") return;
        if (signing) {
            const auto gap = signs.find(' ');
            const auto at = its.env.find("UIDEF_SECRET_" + text(signs.substr(0, gap)));
            signed_in() = gap == std::string::npos || at == its.env.end() ? SignedIn{} : SignedIn{text(signs.substr(gap + 1)), at->second};
        }
        for (Box& b : boxes_) if (b.field->kind == "secret") b.line->Clear();
        for (Box& b : boxes_) if (b.list) choices(b);   // an order just paid is not offered again
    }

    // Only a page inside the app's data copy.
    void show_page(const std::string& page, const std::string& lmdb) {
        std::error_code ec;
        const fs::path p = fs::weakly_canonical(fs::path(text(page).ToStdWstring()), ec), root = fs::weakly_canonical(fs::path(lmdb), ec);
        const auto [at, _] = std::mismatch(root.begin(), root.end(), p.begin(), p.end());
        if (at != root.end() || p.extension() != ".html") { std::cout << "uidef_work: not opened: " << page << std::endl; return; }
        wxLaunchDefaultBrowser(wxFileName::FileNameToURL(wxFileName(p.wstring())));
    }

    wxFrame* frame_;
    uidef::data::Provider& data_;
    const Setup& setup_;
    const Form& form_;
    std::vector<Box> boxes_;
    wxButton *do_ = nullptr, *try_ = nullptr;
    wxTextCtrl* said_ = nullptr;
};

} // namespace

Ran run_aside(uidef::data::Provider& data, const std::vector<std::string>& words, const wxExecuteEnv* its) {
    Ran ran;
    ran.why = data.step_aside();
    if (!ran.why.empty()) return ran;
    uidef::grid::hold(true);       // no list is read while the tables are closed
    const wxLongLong began = wxGetUTCTimeMillis();
    {
        const wxBusyCursor busy;
        std::vector<wxString> line;
        for (const auto& w : words) line.push_back(text(w));
#ifdef __WXMSW__
        std::vector<const wchar_t*> argv;
        for (const auto& w : line) argv.push_back(w.wc_str());
#else
        std::vector<wxCharBuffer> kept;
        for (const auto& w : line) kept.push_back(w.utf8_str());
        std::vector<const char*> argv;
        for (const auto& k : kept) argv.push_back(k.data());
#endif
        argv.push_back(nullptr);
        wxExecuteEnv env;
        if (its) env = *its; else wxGetEnvMap(&env.env);
        env.env["DOTTALK_INDEX_TRACE"] = "0";   // lines for a programmer, not for an answer
        ran.code = wxExecute(argv.data(), wxEXEC_SYNC | wxEXEC_HIDE_CONSOLE, nullptr, &env);
    }
    ran.back = data.come_back();
    uidef::grid::hold(false);
    ran.ms = (wxGetUTCTimeMillis() - began).GetValue();
    return ran;
}

void open(wxFrame* frame, uidef::data::Provider& data, const Setup& setup, const std::string& form) {
    std::string id = form;
    std::transform(id.begin(), id.end(), id.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    const auto at = setup.forms.all.find(id);
    if (at == setup.forms.all.end()) return;
    Window(frame, data, setup, at->second).ShowModal();
}

} // namespace uidef::work
