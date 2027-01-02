// @dottalk.file v1
// subsystem: gui
// layer: host
// owns:
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: supported

// gui/uidef/wx_host.cpp -- AIF-120 R72. The host a generated wx frontend runs in.
//
// This is `run_shell()` MINUS THE REPL. Read src/cli/shell.cpp:506-550 beside it:
// every call below appears there, in that order, because the host contract was
// already written -- it was just written inside a function whose other two thirds
// are a terminal loop. The three parts of run_shell() are
//
//     506-550   host setup      <- this file
//     551-769   the REPL        <- wxWidgets replaces this
//     770-789   teardown        <- this file, symmetric
//
// R70's harness did the first third badly and the third not at all: it leaked a
// function-static engine, never detached the cursor hook, and left DbTupleStream
// objects holding cursor state into static destruction. run_shell() unwinds in
// the exact reverse order and this file follows it.
//
// PRIOR ART, and the reason this is an adoption rather than an invention:
// src/tv/foxtalk_app.cpp:469 and src/tv/cmd_foxpro.cpp:568 already host this
// engine from a non-CLI frontend, and both pass include_ui_cmds=false --
// a frontend with its own UI does not want the shell's UI launchers.
//
// WHAT THIS HOST DELIBERATELY DOES NOT DO, and what it would cost:
//   register_shell_commands(eng, false)  -- the command surface, and where the
//   command ALIASES live (src/cli/shell_commands.cpp:314, 517, 549). The main
//   shell loads them; a frontend that wants to dispatch command text calls the
//   same function rather than re-declaring anything. Text dispatch also owes
//   expand_shortcut_lead() first (shell.cpp:682 -> shell_shortcuts::resolve),
//   because SHORTCUTS are a separate mechanism from ALIASES: a shortcut rewrites
//   the leading token before dispatch, an alias is a second registered name.
//   Measured link cost of adding the command surface is in the ruling; it is not
//   small, and a grid does not need it. See AIF120_HOST_CONTRACT_V1.md.
//   UPDATE 2026-12-17 PT: the ROOT build (UIDEF_HOST_IN_TREE, cascade_app)
//   already links the CLI runtime, so it now registers the command surface and
//   runs INIT at start and CLOSE ALL + SHUTDOWN at exit, as the shell does
//   (owner: "check close all and shutdown.ini", "the init.ini need to be at the
//   beginning"). Standalone samples still do not.

#include <cstdlib>
#include <iostream>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <filesystem>

#include <wx/frame.h>
#include "xbase.hpp"
#include "xbase/cursor_hook.hpp"
#include "set_relations.hpp"
#include "common/path_state.hpp"
#ifdef UIDEF_HOST_IN_TREE
#include "cli/index_upkeep.hpp"   // the table's own index kept current (2026-12-17)
#include "cli/shell_commands.hpp"  // INIT/CLOSE/SHUTDOWN: the shell's own start and exit path
#include "cli/fn_autoreg.hpp"      // dottalk::ensure_builtin_commands_registered
#include "app_icon.hpp"            // src/gui/wx/res: the house x64base icon set
#include "dottalk/version.hpp"      // release_label_of: the app's own version label
#ifdef UIDEF_TEXT_SIZE
#include "ui_text_settings.hpp"         // one text size for the house apps
#endif
#ifdef UIDEF_DEFAULT_FORM
#include "uidef_data.hpp"
#include "uidef_form.hpp"               // the Tables menu: a form for any table
#endif
#ifdef UIDEF_MENU_TABLE
#include <wx/msgdlg.h>
#include <wx/notebook.h>
#include <wx/stattext.h>
#include "uidef_look.hpp"
#include "uidef_paint.hpp"
#include "uidef_app.hpp"                // the whole app as one row
#include "uidef_menu.hpp"               // the menu bar read from a table
#endif
#include <sstream>
#endif

// The document's contribution to setup, emitted by uidef_wx.py --stream.
// Declared, not defined here: the host owns WHEN, the document owns WHAT.
// It sends the document's relations through the data seam (uidef_data.hpp).
void uidef_attach_source();

// R83. WHICH tables, from the document's own SOURCE. Never where.
const std::vector<std::string>& uidef_source_tables();

namespace {

xbase::XBaseEngine* g_engine = nullptr;
std::unique_ptr<xbase::XBaseEngine> g_owned_engine;

// shell.cpp:339. The engine tells the host the cursor moved; the host refreshes
// the relation set. A GUI grid repaints its detail/summary/statusbar from the
// same signal -- this is why selection-follows-record needs no new mechanism.
void on_cursor_changed(xbase::DbArea& moved, const char* /*reason*/,
                       void* user) noexcept {
    auto* eng = static_cast<xbase::XBaseEngine*>(user);
    if (!eng) return;
    try {
        xbase::DbArea* cur = eng->areaPtr(eng->currentArea());
        if (!cur || cur != &moved) return;
    } catch (...) { return; }
    relations_api::refresh_if_enabled();
}

} // namespace

// In the root build (UIDEF_HOST_IN_TREE) the CLI runtime already defines
// shell_engine() over shell_bind_engine() (src/cli/shell_engine.cpp), so the
// host binds instead of defining a second one. Standalone samples keep theirs.
#ifdef UIDEF_HOST_IN_TREE
void shell_bind_engine(xbase::XBaseEngine* engine) noexcept;
// Not in a header; declared the same way gui/uidef/workbench_session.cpp does.
void cmd_INIT_from(xbase::DbArea&, std::istringstream&, const std::filesystem::path&, const std::string&);
#else
extern "C" xbase::XBaseEngine* shell_engine() { return g_engine; }
#endif

namespace uidef_host {

std::string start(const std::vector<std::string>& names);

// run_shell() 506-550, in its order: engine, command surface, INIT. Runs
// BEFORE the table root is read, because INIT (and an init.ini line such as
// SET PATH) is allowed to decide it, as it does for the shell.
//
// Owner 2026-12-17 ("by the same logic, the init.ini need to be at the
// beginning"): the app starts the way the shell starts and stops the way the
// shell stops (uidef::data::Provider close_all + shutdown, then uidef_host_release). Prior art for a GUI host doing this:
// gui/uidef/workbench_session.cpp (paths::initialize, register_shell_commands
// with include_ui_cmds=false, INIT from the BIN slot with the "dottalkpp" stem).
//
// The invocation's locations, all optional, applied BEFORE INIT so INIT keeps
// them (it only fills empty slots) and its stale-lock sweep runs on the app's
// own tables:
//   UIDEF_DATA_ROOT  the installation's data root; its sibling bin\ is the BIN
//                    slot, where dottalkpp.ini and init.ini are read
//   UIDEF_DBF_ROOT   tables (DBF slot) and their CDX files (INDEXES slot)
//   UIDEF_LMDB_ROOT  LMDB envs (LMDB slot); default: the working directory,
//                    which is where the app's envs lived before this change
void boot() {
    if (g_engine) return;
#ifdef UIDEF_HOST_IN_TREE
    using dottalk::paths::Slot;
    if (const char* d = std::getenv("UIDEF_DATA_ROOT"); d && *d) {
        const std::filesystem::path data = std::filesystem::absolute(d).lexically_normal();
        dottalk::paths::initialize(data.parent_path() / "bin", data);
    }
    if (const char* e = std::getenv("UIDEF_DBF_ROOT"); e && *e) {
        const std::filesystem::path dbf = std::filesystem::absolute(e).lexically_normal();
        dottalk::paths::set_slot(Slot::DBF, dbf);
        dottalk::paths::set_slot(Slot::INDEXES, dbf);
        const char* l = std::getenv("UIDEF_LMDB_ROOT");
        dottalk::paths::set_slot(Slot::LMDB, (l && *l)
            ? std::filesystem::absolute(l).lexically_normal()
            : std::filesystem::current_path());
    }
#endif
    // Owned here and destroyed in uidef_host_release() (wxApp::OnExit), not in
    // static teardown: every DbArea's destructor calls close(), which releases
    // locks through xbase::locks' registry, and that registry is itself a
    // static that may already be gone at exit. The shell has the same shape
    // and never hit it because its engine is a local in run_shell().
    g_owned_engine = std::make_unique<xbase::XBaseEngine>();
    xbase::XBaseEngine& eng = *g_owned_engine;
    g_engine = &eng;
    eng.selectArea(0);
#ifdef UIDEF_HOST_IN_TREE
    shell_bind_engine(&eng);
    register_shell_commands(eng, /*include_ui_cmds=*/false);
    dottalk::ensure_builtin_commands_registered();
    try {
        std::istringstream none("");
        const std::filesystem::path bin = dottalk::paths::get_slot(dottalk::paths::Slot::BIN);
        if (!bin.empty()) cmd_INIT_from(eng.area(0), none, bin, "dottalkpp");
        else              cmd_INIT(eng.area(0), none);
    } catch (...) {
        std::cout << "uidef_host: INIT failed\n";
    }
    eng.selectArea(0);
#endif
}

bool begin(const std::vector<std::string>& tables) {
    boot();
    xbase::XBaseEngine& eng = *g_engine;
    eng.selectArea(0);

    xbase::cursor_hook::set_callback(&on_cursor_changed, &eng);

    for (std::size_t i = 0; i < tables.size(); ++i) {
        try {
            eng.selectArea(static_cast<int>(i));
            eng.area(static_cast<int>(i)).open(tables[i]);
#ifdef UIDEF_HOST_IN_TREE
            // The host opens tables directly, not through USE, so nothing kept
            // their own index current and an edit left a CDX answering SEEK
            // with the old key (2026-12-17 PT). Open it for upkeep, as USE
            // NOINDEX now does: physical order, writes maintained, or one line
            // saying it could not be opened. The read-only standalone build
            // has no index support and does not write.
            cli::index_upkeep::report(
                cli::index_upkeep::attach_for_upkeep(eng.area(static_cast<int>(i))));
#endif
        } catch (const std::exception& e) {
            std::cout << "uidef_host: open failed for " << tables[i]
                      << ": " << e.what() << "\n";
            return false;
        }
    }
    eng.selectArea(0);

    // The document's SOURCE graph, sent through the data seam
    // (uidef::data::Provider::attach, which attaches relations_api in-process).
    uidef_attach_source();
    return true;
}

// run_shell() 770-789, reversed. uidef_detach_source() is the generated half and
// runs from wxApp::OnExit; this is the engine half.
void end() {
    xbase::cursor_hook::set_callback(nullptr, nullptr);
    g_engine = nullptr;
}

} // namespace uidef_host

#ifdef UIDEF_MENU_TABLE
namespace uidef_host {
// The app's own row (GUI app harness step 3, uidef_app.hpp), which the launcher
// names: UIDEF_APPS is the table, UIDEF_APP the App_ID. nullptr: none was
// named, or it cannot be read, and why says so.
const uidef::app::App* app(std::string* why) {
    static std::string error;
    static const uidef::app::App* found = [] {
        static uidef::app::Apps apps;
        const char* path = std::getenv("UIDEF_APPS");
        const char* id = std::getenv("UIDEF_APP");
        const uidef::app::App* row = nullptr;
        if (!path || !*path || !id || !*id) {
            error = "No app was named. Start it with house_app.run.ps1 and the app's id, such as students.";
            return row;
        }
        apps = uidef::app::read(path);
        error = apps.error;
        if (error.empty() && !(row = uidef::app::find(apps, id)))
            error = "There is no app \"" + std::string(id) + "\" in " + path + ".";
        std::cout << "uidef_host: " << (row ? "app " + row->id + " from " + path : error) << std::endl;
        if (!row) return row;
        uidef::look::language_from(row->language);   // before any window is made
        // The app's own words: the launcher says which copy of the table (UIDEF_WORDS), else the one that ships.
        if (row->words.empty() || uidef::words::column() == 0) return row;
        const char *named = std::getenv("UIDEF_WORDS"), *root = std::getenv("UIDEF_DATA_ROOT");
        const auto words = uidef::app::read_words(named && *named ? std::string(named) : uidef::app::words_path(*row, root && *root ? root : "."));
        for (const auto& w : words.all) if (w.language == uidef::words::language()) uidef::words::own_words()[w.english] = w.text;
        for (const auto& p : words.problems) std::cout << "uidef_host: " << p << std::endl;
        std::cout << "uidef_host: " << (words.error.empty() ? std::to_string(uidef::words::own_words().size()) + " of the app's own words in " + uidef::words::language()
                                                          : words.error + " The app's own words stay English.") << std::endl;
        static uidef::app::App said;
        said = *row;
        said.title = uidef::words::own(said.title);
        said.about = uidef::words::own(said.about);
        return static_cast<const uidef::app::App*>(&said);
    }();
    if (why) *why = error;
    return found;
}
} // namespace uidef_host
#endif

#ifdef UIDEF_MENU_TABLE
// The app's colors: the row of HOUSE_Themes that its own row names, or the one
// the person picked (uidef_look.hpp). The launcher says which copy of the table (UIDEF_THEMES); else the one beside the
// table of apps. A theme that cannot be used leaves the system's colors.
static void use_theme() {
    static bool done = false;
    if (done) return;
    done = true;
    const auto* row = uidef_host::app(nullptr);
    if (!row) return;
    const char* named = std::getenv("UIDEF_THEMES");
    const std::string path = named && *named ? std::string(named)
        : (std::filesystem::path(std::getenv("UIDEF_APPS")).parent_path() / "HOUSE_Themes.dbf").string();
    uidef::look::start(path, row->theme);
    // The lines of the Preferences window, by the same rule.
    const char* prefs = std::getenv("UIDEF_PREFS");
    std::vector<std::string> pieces;
    for (const auto& [name, value] : {std::pair("Language", row->language), std::pair("Region", row->region), std::pair("Time_Zone", row->time_zone)})
        if (!value.empty()) pieces.push_back(name);
    uidef::look::preferences_from(prefs && *prefs ? std::string(prefs)
        : (std::filesystem::path(std::getenv("UIDEF_APPS")).parent_path() / "HOUSE_Prefs.dbf").string(), pieces);
    const char* regions = std::getenv("UIDEF_REGIONS");
    if (!row->region.empty())
        uidef::look::regions_from(regions && *regions ? std::string(regions)
            : (std::filesystem::path(std::getenv("UIDEF_APPS")).parent_path() / "HOUSE_Regions.dbf").string(), row->region);
    if (!row->time_zone.empty()) uidef::look::zone_from(row->time_zone);
}
#endif

// Called by the generated code right after it creates its frame. The root
// build gives the window the house x64base icon (title bar, taskbar, Alt+Tab),
// the same bundle the Workbench and the wx GUI use (src/gui/wx/res/app_icon.hpp,
// provenance in that folder's README). Owner 2026-12-17: "add our icon".
extern "C" void uidef_host_frame(wxFrame* frame) {
#ifdef UIDEF_HOST_IN_TREE
#ifdef UIDEF_MENU_TABLE
    use_theme();   // before a list is filled
#endif
    if (frame) frame->SetIcons(dottalk::gui::wxui::app_icon_bundle());
#ifdef UIDEF_MENU_TABLE
    // The title is the row's. An app with no designed screens shows a table in
    // its main window, and says which.
    if (const auto* row = uidef_host::app(nullptr); frame && row && !row->title.empty()) {
        const wxString title = wxString::FromUTF8(row->title.c_str());
        frame->SetTitle(row->program == "house_app" && row->screens.empty() ? title + " - " + frame->GetTitle() : title);
    }
#endif
#ifdef CASCADE_APP_VERSION
    // The app's own version (gui/uidef/CMakeLists.txt, cascade_app), in the
    // title, and in the log with the engine compiled into it.
    const std::string label =
        dottalk::version::release_label_of(CASCADE_APP_VERSION, CASCADE_APP_MATURITY);
    if (frame) frame->SetTitle(frame->GetTitle() + " - " + wxString::FromUTF8(label.c_str()));
    std::cout << "uidef_host: cascade_app " << label << " (" << CASCADE_APP_VERSION
              << "); engine " << dottalk::version::display_version() << std::endl;
#endif
#else
    (void)frame;
#endif
}

#ifdef UIDEF_MENU_TABLE
// The menu bar is a table (GUI app harness step 1, uidef_menu.hpp). The
// launcher says which one (UIDEF_MENU). Without it, or when the table cannot be
// used, the app keeps its built-in menus and says why.
static bool menu_from_table(wxFrame* frame) {
    const char* path = std::getenv("UIDEF_MENU");
    if (!path || !*path) return false;
    uidef::menu::Table table = uidef::menu::read(path);
    for (auto& r : table.rows) { r.caption = uidef::words::own(r.caption); r.message = uidef::words::own(r.message); }
    if (!table.error.empty()) {
        std::cout << "uidef_host: " << table.error << " The app uses its built-in menus.\n";
        const wxString why = wxString::FromUTF8((table.error + "\n\nThe app uses its built-in menus.").c_str());
        frame->CallAfter([frame, why] { wxMessageBox(why, "Menu", wxOK | wxICON_INFORMATION, frame); });
        return false;
    }
    const char* server = std::getenv("UIDEF_SERVER");
    const std::string stem = std::filesystem::path(path).stem().string();
    uidef::menu::App app;
    const uidef::app::App* row = uidef_host::app(nullptr);
    const bool only_row = row && row->program == "house_app" && row->screens.empty();
    app.name = only_row ? row->title : std::string(frame->GetTitle().utf8_str());
    app.about = app.name;
    if (row && !row->about.empty()) app.about += "\n\n" + row->about;
#ifdef CASCADE_APP_VERSION
    app.about += "\n\n" + uidef::words::tr("The Cascade sample app, version {version}", {{"version", CASCADE_APP_VERSION " (" CASCADE_APP_MATURITY ")"}});
#endif
    app.about += "\n" + uidef::words::tr("Engine: {version}", {{"version", "x64base " + std::string(dottalk::version::display_version())}});
    app.about += "\n" + (server && *server ? uidef::words::tr("Data: server {server}", {{"server", server}}) : uidef::words::tr("Data: the app's own copy"));
    app.where = uidef::words::tr("This menu is a table. Each row is one item.") + "\n\n" + std::string(path) + "\n\n";
    app.where += server && *server
        ? uidef::words::tr("Change a row with DotTalk++, then start the app again.")
        : uidef::words::tr("To change it, open the table {table} in this app, change a row and commit the change. Then start the app again.", {{"table", stem}});
    app.where += "\n\n" + uidef::words::tr("The program adds View, Colors by itself.");
    if (row) app.where += "\n\n" + uidef::words::tr("The app itself is a row too: {app} in", {{"app", row->id}}) + "\n" + std::getenv("UIDEF_APPS");
    const auto actions = uidef::menu::standard_actions(frame, uidef::data::provider(), app);
    const auto problems = uidef::menu::install(frame, table.rows, actions);
    std::cout << "uidef_host: menus read from " << path << ", " << table.rows.size() << " row(s)" << std::endl;
    for (const auto& p : problems) std::cout << "uidef_host: menu: " << p << std::endl;
    // What the row says to open first; house_app has opened it already.
    if (row && !only_row && !row->first_action.empty()) {
        const auto a = actions.find(row->first_action);
        const std::string why = a == actions.end() ? "this app has no action named " + row->first_action + "."
                              : a->second.refuse ? a->second.refuse(row->first_target) : std::string();
        if (!why.empty()) std::cout << "uidef_host: first screen: " << why << std::endl;
        else frame->CallAfter([run = a->second.run, target = row->first_target] { run(target); });
    }
    return true;
}
#endif

#ifdef UIDEF_MENU_TABLE
// A compiled screen has its English captions in the program, so they are put in
// the person's language here, once the parts are made. house_app's screens come
// from a table and are translated before that (Document::say).
static void say_own(wxWindow* top) {
    const auto* row = uidef_host::app(nullptr);
    if (!top || !row || row->program == "house_app" || uidef::words::own_words().empty()) return;
    const auto own = [](const wxString& english) {
        return wxString::FromUTF8(uidef::words::own(std::string(english.utf8_str())).c_str());
    };
    for (wxWindow* part : top->GetChildren()) {
        if (auto* book = dynamic_cast<wxNotebook*>(part))
            for (std::size_t i = 0; i < book->GetPageCount(); ++i) book->SetPageText(i, own(book->GetPageText(i)));
        else if (auto* label = dynamic_cast<wxStaticText*>(part)) label->SetLabel(own(label->GetLabel()));
        if (!part->IsTopLevel()) say_own(part);
    }
}
#endif

// One text size for the house apps (owner 2026-12-19: "one source of truth for
// all our apps"): the per-user file the LabTalk Portal writes too
// (gui/uidef/ui_text_settings.hpp). Applied after the window is built and before it
// is shown; a build without ui_text_settings.cpp (uidef_wx_demo) leaves fonts alone.
extern "C" void uidef_host_frame_ready(wxFrame* frame) {
    bool menus = false;   // the menu bar came from the app's menu table
#ifdef UIDEF_MENU_TABLE
    say_own(frame);
    if (frame) menus = menu_from_table(frame);
#endif
#ifdef UIDEF_TEXT_SIZE
    uidef_text::install(frame, !menus);
#endif
#ifdef UIDEF_DEFAULT_FORM
    // DESCRIBE step D5: any table, not only the ones the document drew.
    if (frame && menus) uidef::form::guard_close(frame);
    else if (frame) uidef::form::install_menu(frame, uidef::data::provider());
#endif
#ifdef UIDEF_MENU_TABLE
    uidef::look::menu(frame);
    uidef::paint::apply(frame);
#endif
    (void)menus;
    (void)frame;
}

extern "C" void uidef_host_dress(wxWindow* top) {
#ifdef UIDEF_MENU_TABLE
    use_theme();   // a default form fills its list before it says it is a frame
#endif
#ifdef UIDEF_TEXT_SIZE
    uidef_text::dress(top);
#endif
#ifdef UIDEF_MENU_TABLE
    uidef::paint::apply(top);
#endif
    (void)top;
}

// A page made after the window opened (uidef_grid.hpp Host::page).
extern "C" void uidef_host_page(wxWindow* page, const std::function<void()>& make) {
#ifdef UIDEF_TEXT_SIZE
    uidef_text::page(page, make);
#else
    make();
#endif
#ifdef UIDEF_MENU_TABLE
    say_own(page);
    uidef::paint::apply(page);
#endif
    (void)page;
}

// The host's half of shutdown, called by the data seam's shutdown() after the
// engine has closed its files (CLOSE ALL) and run SHUTDOWN (shutdown.ini), all
// from wxApp::OnExit while the program is still running. Owner 2026-12-17:
// "check close all and shutdown.ini" and "the gui can send a message to the
// engine to close the files": those two are messages on uidef::data::Provider
// (uidef_data_local.cpp in-process); destroying the engine is the host's.
//
// Destroyed here, not in static teardown (measured 2026-12-17 PT, Windows
// MSVC, PDB stack: ~DbArea -> close -> xbase::locks::release_held reading a
// destroyed registry, run from the CRT's onexit table). A bare close loop or
// CLOSE ALL alone did not stop it, because every slot's destructor still ran
// close() at teardown.
void uidef_host_release() {
    if (!g_engine) return;
    xbase::cursor_hook::set_callback(nullptr, nullptr);
    relations_api::attach_engine(nullptr);
#ifdef UIDEF_HOST_IN_TREE
    shell_bind_engine(nullptr);
#endif
    g_engine = nullptr;
    g_owned_engine.reset();
}

namespace {
namespace fs = std::filesystem;

// Contract section 10 resolves CASE-INSENSITIVELY (R28.3), and it is not
// decoration on a case-sensitive filesystem: the corpus writes `STUDENTS.DBF`
// and the file on disk is `STUDENTS.dbf`. Without this the host reports every
// table missing and the failure reads like a configuration problem.
fs::path resolve_ci(const fs::path& dir, const std::string& name) {
    std::error_code ec;
    fs::path exact = dir / name;
    if (fs::exists(exact, ec)) return exact;
    std::string low = name;
    for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::string have = it->path().filename().string();
        std::string hl = have;
        for (char& c : hl) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (hl == low) return it->path();
    }
    return exact;
}

// Where the tables are. R82: the DOCUMENT does not say, and this host must not
// invent it. Two sources, in the order the house itself uses -- the engine's
// own DBF slot first (what `SETPATH` and `DO X64` set, and what
// `WORKSPACE OPEN DBF` means), then an explicit override from the invocation.
//
// R82.3 is why the slot comes first: the house's answer to "name a location
// without hard-coding one" is that the INVOCATION names a slot. A frontend
// asking the same slot is asking the same question the shell asks.
fs::path table_root() {
    const fs::path slot = dottalk::paths::get_slot(dottalk::paths::Slot::DBF);
    if (!slot.empty()) return slot;
    if (const char* e = std::getenv("UIDEF_DBF_ROOT")) {
        if (*e) return fs::path(e);
    }
    return {};
}

} // namespace

// Open a document's tables and attach its relations: here for a generated
// program, and from house_app for a screen read from its table. Empty: done.
std::string uidef_host::start(const std::vector<std::string>& names) {
#ifdef UIDEF_WITH_SERVER
    // Client mode: the tables live in x64base_sqld, so this process makes
    // no engine and opens nothing. The relation graph still goes to the
    // data seam (uidef_data_server.cpp keeps it for match counts).
    if (const char* s = std::getenv("UIDEF_SERVER"); s && *s) {
        std::cout << "uidef_host: client mode, server " << s
                  << " (no engine in this process)\n";
        uidef_attach_source();
        return {};
    }
#endif
    uidef_host::boot();                 // engine + INIT first: they may set the root
    const fs::path root = table_root();
    if (root.empty()) {
        // Before R83 this returned in silence and the frontend came up with
        // every grid empty. `WORKSPACE LOAD` refuses a shortfall for this
        // reason -- "standing up empty areas over missing files is the
        // silent-success failure this codebase hunts" -- and a frontend that
        // does it quietly is the same failure with a window in front of it.
        std::cout << "uidef_host: the document declares " << names.size()
                  << " table(s) and NOTHING SAYS WHERE THEY ARE. The DBF path"
                  << " slot is unset and UIDEF_DBF_ROOT is not in the"
                  << " environment, so no area was opened and every bound"
                  << " control will be empty. Location is a workspace fact"
                  << " (AIF-120 R82).\n";
        return uidef::words::tr("Nothing says where the app's tables are. Start it with house_app.run.ps1.");
    }
    std::vector<std::string> t;
    t.reserve(names.size());
    for (const std::string& n : names) t.push_back(resolve_ci(root, n).string());
    if (!uidef_host::begin(t)) return uidef::words::tr("One of the screen's tables cannot be opened. The app's log says which.");
    std::cout << "uidef_host: " << t.size() << " area(s) open from the "
              << "document's SOURCE, cursor hook installed, "
              << "SOURCE relations attached\n";
    return {};
}

namespace {
// wxApp::OnInit runs after static initialization, so the host is up before the
// generated file constructs a stream.
//
// R83 replaced the UIDEF_TABLES environment variable this used to read. The
// tables a generated frontend opens now come from the document that generated
// it, which is what contract section 10 has always said and what this file's
// own comment asked for. Only the ROOT is still an input, because only the
// root is a workspace fact.
struct Boot {
    Boot() {
        const std::vector<std::string>& names = uidef_source_tables();
        if (!names.empty()) (void)uidef_host::start(names);   // none: the document declares no tables
    }
    ~Boot() { uidef_host::end(); }
} g_boot;
}
