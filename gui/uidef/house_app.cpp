// @dottalk.file v1
// subsystem: gui
// layer: app
// owns: an app that is only a row: its main window is a designed screen read from its table, or a table's default form
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/house_app.cpp -- GUI app harness step 3 (owner "yes" 2026-12-24 PT).
// One program for every app that is only rows. The launcher names the row
// (UIDEF_APPS, UIDEF_APP; uidef_app.hpp), and its menu table is the menu bar.
// When the row names a table of designed screens (step 5, owner "good"
// 2026-12-25 PT), the main window is drawn from it (uidef_screen.hpp).
// Otherwise its First_Target table opens there as the default form
// (uidef_form.hpp). Nothing is generated, so what a generated file gives the
// host (wx_host.cpp) is given below.
#include <wx/wx.h>

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "uidef_app.hpp"
#include "uidef_data.hpp"
#include "uidef_document.hpp"
#include "uidef_dot.hpp"
#include "uidef_form.hpp"
#include "uidef_grid.hpp"
#include "uidef_record.hpp"
#include "uidef_menu.hpp"
#include "uidef_screen.hpp"
#include "uidef_words.hpp"
#include "uidef_work.hpp"

namespace uidef_host { void boot(); std::string start(const std::vector<std::string>& tables); const uidef::app::App* app(std::string* why); }
extern "C" void uidef_host_frame(wxFrame* frame);
extern "C" void uidef_host_frame_ready(wxFrame* frame);
extern "C" void uidef_host_dress(wxWindow* top);
extern "C" void uidef_host_page(wxWindow* page, const std::function<void()>& make);

const std::vector<std::string>& uidef_source_tables() { static const std::vector<std::string> none; return none; }
static uidef::document::Document g_document;   // empty when the app has no designed screens
void uidef_attach_source() {
    uidef::data::provider().attach(g_document.relations, g_document.anchor());
}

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
        uidef::grid::set_host({app->title, &uidef_host_dress, &uidef_host_page});
        dot(*app);
        if (!app->screens.empty()) return designed(*app) ? true : stop(why_);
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
    // The main window, from the app's table of designed screens.
    bool designed(const uidef::app::App& app) {
        const char* root = std::getenv("UIDEF_DATA_ROOT");
        const std::string path = uidef::app::screens_path(app, root && *root ? root : ".");
        g_document = uidef::document::read(path);
        why_ = g_document.error;
        if (!why_.empty()) return false;
        g_document.say(uidef::words::own);     // the app's own words in the person's language
        why_ = uidef_host::start(g_document.tables);
        if (!why_.empty()) { finish(); return false; }
        work(app, root && *root ? root : ".");
        uidef::screen::open(g_document, uidef::data::provider(), uidef::menu::run);
        std::cout << "house_app: screens read from " << path << ", " << g_document.objects.size() << " part(s)" << std::endl;
        for (const auto& p : g_document.problems) std::cout << "house_app: screen: " << p << std::endl;
        return true;
    }
    // The app's work forms (uidef_work.hpp), for its menu and its buttons.
    void work(const uidef::app::App& app, const std::string& root) {
        const std::string path = uidef::app::work_path(app, root);
        if (path.empty()) return;
        work_.forms = uidef::work::read(path, [](const std::string& v) { return g_document.views.count(lower_case(v)) > 0; });
        work_.forms.say(uidef::words::own);
        work_.program = (std::filesystem::absolute(path).parent_path() / "work.py").string();
        work_.select = [](const std::string& v) { return g_document.views.at(lower_case(v)).select; };
        if (!work_.forms.error.empty()) std::cout << "house_app: " << work_.forms.error << std::endl;
        for (const auto& p : work_.forms.problems) std::cout << "house_app: work form: " << p << std::endl;
        uidef::menu::set_work([this](const std::string& form) {
            if (auto* frame = dynamic_cast<wxFrame*>(GetTopWindow())) uidef::work::open(frame, uidef::data::provider(), work_, form);
        }, [this](const std::string& form) { return uidef::work::refuse(work_.forms, form); });
    }
    // The app's Dot programs (uidef_dot.hpp), for its menu and its buttons.
    void dot(const uidef::app::App& app) {
        const char* root = std::getenv("UIDEF_DATA_ROOT");
        const std::string folder = (std::filesystem::path(root && *root ? root : ".") / app.folder).string();
        uidef::menu::set_dot([this, folder, title = app.title](const std::string& target) {
            if (auto* frame = dynamic_cast<wxFrame*>(GetTopWindow())) uidef::dot::run(frame, uidef::data::provider(), title, folder, target);
        }, [folder](const std::string& target) { return uidef::dot::find(folder, target).error; });
    }
    // Not "small": rpcndr.h, which windows.h brings in, defines that name as char.
    static std::string lower_case(std::string s) {
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    }
    uidef::work::Setup work_;
    std::string why_;

    // As a generated app's uidef_detach_source() does: cursors first, then the
    // relations, the files and the engine.
    static void finish() {
        uidef::grid::clear();
        uidef::record::clear();
        uidef::screen::clear();
        auto& data = uidef::data::provider();
        data.detach();
        data.close_all();
        data.shutdown();
    }
};

} // namespace

wxIMPLEMENT_APP(HouseApp);
