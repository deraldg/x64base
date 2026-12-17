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
#include <sstream>
#endif

// The document's contribution to setup, emitted by uidef_wx.py --stream.
// Declared, not defined here: the host owns WHEN, the document owns WHAT.
void uidef_attach_source(xbase::XBaseEngine& eng);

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
void cmd_SHUTDOWN_from(xbase::DbArea&, std::istringstream&, const std::filesystem::path&);
#else
extern "C" xbase::XBaseEngine* shell_engine() { return g_engine; }
#endif

namespace uidef_host {

// run_shell() 506-550, in its order: engine, command surface, INIT. Runs
// BEFORE the table root is read, because INIT (and an init.ini line such as
// SET PATH) is allowed to decide it, as it does for the shell.
//
// Owner 2026-12-17 ("by the same logic, the init.ini need to be at the
// beginning"): the app starts the way the shell starts and stops the way the
// shell stops (uidef_host_shutdown). Prior art for a GUI host doing this:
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
    // Owned here and destroyed in uidef_host_shutdown() (wxApp::OnExit), not in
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

    // The document's SOURCE graph. relations_api::attach_engine happens inside,
    // because the generated function is what knows which engine the document
    // was written against.
    uidef_attach_source(eng);
    return true;
}

// run_shell() 770-789, reversed. uidef_detach_source() is the generated half and
// runs from wxApp::OnExit; this is the engine half.
void end() {
    xbase::cursor_hook::set_callback(nullptr, nullptr);
    g_engine = nullptr;
}

} // namespace uidef_host

// Called by the generated uidef_detach_source() from wxApp::OnExit, while the
// program is still running. The engine is a function-local static, so without
// this its tables closed during static teardown, after the registries their
// close calls into (memo sidecars, index managers) could already be destroyed.
// Measured 2026-12-17 PT on Windows MSVC: cascade_app.exe faulted
// (0xC0000005) right at close, before and after PR 352, and Windows took
// 7-9 s to report it. A bare DbArea::close() loop did not stop it; the
// engine's own CLOSE ALL does more (memo sidecars, order state, slot state),
// so the host runs what the shell runs at QUIT: CLOSE ALL, then SHUTDOWN
// (shutdown.ini beside the exe, when there is one). Owner hint 2026-12-17:
// "check close all and shutdown.ini".
// Called by the generated code right after it creates its frame. The root
// build gives the window the house x64base icon (title bar, taskbar, Alt+Tab),
// the same bundle the Workbench and the wx GUI use (src/gui/wx/res/app_icon.hpp,
// provenance in that folder's README). Owner 2026-12-17: "add our icon".
extern "C" void uidef_host_frame(wxFrame* frame) {
#ifdef UIDEF_HOST_IN_TREE
    if (frame) frame->SetIcons(dottalk::gui::wxui::app_icon_bundle());
#else
    (void)frame;
#endif
}

extern "C" void uidef_host_shutdown() {
    xbase::XBaseEngine* eng = g_engine;
    if (!eng) return;
#ifdef UIDEF_HOST_IN_TREE
    try {
        xbase::DbArea& cur = eng->area(eng->currentArea());
        std::istringstream all("ALL");
        cmd_CLOSE(cur, all);
        std::istringstream none("");
        const std::filesystem::path bin = dottalk::paths::get_slot(dottalk::paths::Slot::BIN);
        if (!bin.empty()) cmd_SHUTDOWN_from(cur, none, bin);
        else              cmd_SHUTDOWN(cur, none);
    } catch (...) {}
#else
    // Standalone samples have no CLI runtime: close what the engine holds.
    for (int i = 0; i < xbase::MAX_AREA; ++i) {
        if (auto* a = eng->areaPtr(i); a && a->isOpen()) { try { a->close(); } catch (...) {} }
    }
#endif
    // Then the engine itself, while the statics its areas call into are alive
    // (measured 2026-12-17 PT, Windows MSVC, PDB stack: ~DbArea -> close ->
    // xbase::locks::release_held reading a destroyed registry, run from the
    // CRT's onexit table). A bare close loop or CLOSE ALL alone did not stop
    // it, because every slot's destructor still ran close() at teardown.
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
        if (names.empty()) return;          // the document declares no tables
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
            return;
        }
        std::vector<std::string> t;
        t.reserve(names.size());
        for (const std::string& n : names) t.push_back(resolve_ci(root, n).string());
        if (uidef_host::begin(t)) {
            std::cout << "uidef_host: " << t.size() << " area(s) open from the "
                      << "document's SOURCE, cursor hook installed, "
                      << "SOURCE relations attached\n";
        }
    }
    ~Boot() { uidef_host::end(); }
} g_boot;
}
