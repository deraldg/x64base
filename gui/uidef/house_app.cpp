// @dottalk.file v1
// subsystem: gui
// layer: app
// owns: an app that is only a row: its main window is a table's default form
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/house_app.cpp -- GUI app harness step 3 (owner "yes" 2026-12-24 PT).
// One program for every app with no designed screens. The launcher names the
// row (UIDEF_APPS, UIDEF_APP; uidef_app.hpp). Its First_Target table opens in
// the main window as the default form (uidef_form.hpp), and its menu table is
// the menu bar. There is no UIDEF document here, so the three things a
// generated file gives the host (wx_host.cpp) are given empty below.
#include <wx/wx.h>

#include <cstdlib>
#include <string>
#include <vector>

#include "uidef_app.hpp"
#include "uidef_data.hpp"
#include "uidef_form.hpp"
#include "uidef_grid.hpp"

namespace uidef_host { void boot(); const uidef::app::App* app(std::string* why); }
extern "C" void uidef_host_frame(wxFrame* frame);
extern "C" void uidef_host_frame_ready(wxFrame* frame);
extern "C" void uidef_host_dress(wxWindow* top);

const std::vector<std::string>& uidef_source_tables() { static const std::vector<std::string> none; return none; }
void uidef_attach_source() { uidef::data::provider().attach({}, ""); }

namespace {

class HouseApp final : public wxApp {
public:
    bool OnInit() override {
        const auto stop = [](const std::string& why) {
            wxMessageBox(wxString::FromUTF8(why.c_str()), "House app", wxOK | wxICON_INFORMATION);
            return false;
        };
        std::string why;
        const uidef::app::App* app = uidef_host::app(&why);
        if (!app) return stop(why);
        // The rules the checker uses; whether the table is there, open() says.
        const auto wrong = uidef::app::problems(*app, {});
        if (!wrong.empty()) {
            why = "The row for \"" + app->id + "\" in the table of apps needs fixing:";
            for (const auto& w : wrong) why += "\n- " + w;
            return stop(why);
        }
        uidef::grid::set_host({app->title, &uidef_host_dress});
        const char* server = std::getenv("UIDEF_SERVER");
        if (!server || !*server) uidef_host::boot();
        uidef_attach_source();
        wxFrame* frame = uidef::form::open(nullptr, uidef::data::provider(), app->first_target, why);
        if (!frame) { finish(); return stop(why); }
        uidef_host_frame(frame);
        uidef_host_frame_ready(frame);
        return true;
    }

    int OnExit() override { finish(); return 0; }

private:
    // As a generated app's uidef_detach_source() does: cursors first, then the
    // relations, the files and the engine.
    static void finish() {
        uidef::grid::clear();
        auto& data = uidef::data::provider();
        data.detach();
        data.close_all();
        data.shutdown();
    }
};

} // namespace

wxIMPLEMENT_APP(HouseApp);
