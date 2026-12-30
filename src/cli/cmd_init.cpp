// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_init.cpp
// Initializes runtime environment before the REPL (paths, locks, init scripts)

// @dottalk.usage v1
// owner: DOT|INIT
// command: INIT
// category: script
// status: supported
// noargs: execute
// effect: initialize
// mutates: path-state lock-state delegates-command-effects
// usage-access: INIT USAGE
// summary:
//   Initialize runtime paths, cleanup stale locks, and run system/user init
//   scripts from the executable directory.
//
// usage:
//   INIT
//   INIT USAGE
//
// notes:
//   INIT with no arguments initializes default paths when needed and reports path slots.
//   INIT cleans stale DBF locks best-effort.
//   INIT runs dottalkpp.ini and init.ini from the executable directory when present.
//   INIT then runs init_interactive.ini from the same directory, when present, only
//   when stdin and stdout are a console (not under --script or a pipe); a GUI host
//   always runs it.
//   INIT runs init_local.ini last, under the same rule: your own console settings on
//   this computer, such as SET LANGUAGE TO it. Git ignores that file.
//   With DOTTALK_RUN_PROFILE=test or =server in the environment, INIT skips both files
//   and starts with English messages and the standard color.
//   INIT USAGE prints usage and does not initialize paths, cleanup locks, or run scripts.
//   Script commands run through the shell command executor and may have their own side effects.
//
// risk:
//   mutates_path_state: yes
//   cleans_lock_files: yes
//   reads_ini_files: yes
//   executes_commands: yes
//   mutates_table_data: depends on init script contents
//
// related:
//   SHUTDOWN
//   SETPATH
//   DOTSCRIPT
//

#include <exception>
#include "cli/dotscript_functions.hpp"   // AIF-218
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include <cctype>
#include "cli/dotscript_lexing.hpp"  // canonical comment/line lexing (AIF-037)

#if defined(_WIN32)
#  include <windows.h>
#  include <io.h>      // _isatty, _fileno: init_interactive.ini gate
#  include <cstdio>
#elif defined(__APPLE__)
#  include <mach-o/dyld.h>
#  include <unistd.h>  // isatty: init_interactive.ini gate
#elif defined(__linux__)
#  include <unistd.h>
#endif

#include "xbase.hpp"
#include "cli/run_profile.hpp"
#include "cli/settings.hpp"
#include "colors.hpp"
#include "sqlsel_statement.hpp"   // script_depth
#include "cli/cmd_setpath.hpp"     // uses dottalk::paths API
#include "cli/path_resolver.hpp"
#include "cli/script_reader.hpp"
#include "lock_cleanup.hpp"

namespace fs = std::filesystem;

// Match the real signature that already exists in your program.
bool shell_execute_line(xbase::DbArea& current, const std::string& line);


static std::string init_trim(std::string s)
{
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

static std::string init_upper(std::string s)
{
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

static bool is_init_usage_request(const std::string& raw)
{
    std::string t = init_upper(init_trim(raw));
    if (t.rfind("INIT ", 0) == 0) {
        t = init_upper(init_trim(t.substr(5)));
    }
    return t == "USAGE" || t == "HELP" || t == "?";
}

static void print_init_usage()
{
    std::cout
        << "Usage:\n"
        << "  INIT\n"
        << "  INIT USAGE\n";
}

static fs::path get_executable_dir() {
#if defined(_WIN32)
    std::wstring buf(MAX_PATH, L'\0');
    DWORD len = ::GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    while (len == buf.size()) {
        buf.resize(buf.size() * 2);
        len = ::GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    }
    if (len > 0) {
        buf.resize(len);
        return fs::path(buf).parent_path();
    }
#elif defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::vector<char> buf(size + 1, '\0');
    if (_NSGetExecutablePath(buf.data(), &size) == 0) {
        return fs::weakly_canonical(fs::path(buf.data())).parent_path();
    }
#elif defined(__linux__)
    std::vector<char> buf(4096, '\0');
    const ssize_t len = ::readlink("/proc/self/exe", buf.data(), buf.size() - 1);
    if (len > 0) {
        buf[static_cast<std::size_t>(len)] = '\0';
        return fs::weakly_canonical(fs::path(buf.data())).parent_path();
    }
#endif
    return fs::current_path();
}

// A real data root holds a `dbf` folder. Walking up without that check stops
// at the first folder that merely has a child named `data` -- on Android
// (Termux) every path starts with /data/data, so the walk ended at /data/data.
// An unmarked match is still kept as the fallback, so nothing that worked
// before changes.
static bool is_marked_data_dir(const fs::path& cand) {
    std::error_code ec;
    return fs::is_directory(cand / "dbf", ec) && !ec;
}

static fs::path find_data_root_guess() {
    fs::path fallback;
    // Prefer data relative to the executable folder first.
    fs::path p = get_executable_dir();
    for (int i = 0; i < 14; ++i) {
        const fs::path cand = p / "data";
        if (fs::exists(cand) && fs::is_directory(cand)) {
            if (is_marked_data_dir(cand)) return fs::absolute(cand);
            if (fallback.empty()) fallback = fs::absolute(cand);
        }
        if (!p.has_parent_path() || p.parent_path() == p) {
            break;
        }
        p = p.parent_path();
    }

    // Fallback to current working directory search.
    p = fs::current_path();
    for (int i = 0; i < 14; ++i) {
        const fs::path cand = p / "data";
        if (fs::exists(cand) && fs::is_directory(cand)) {
            if (is_marked_data_dir(cand)) return fs::absolute(cand);
            if (fallback.empty()) fallback = fs::absolute(cand);
        }
        if (!p.has_parent_path() || p.parent_path() == p) {
            break;
        }
        p = p.parent_path();
    }

    if (!fallback.empty()) return fallback;
    return fs::absolute(get_executable_dir());
}

static std::string exe_stem_lower() {
    fs::path exe = get_executable_dir();
#if defined(_WIN32)
    std::wstring buf(MAX_PATH, L'\0');
    DWORD len = ::GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    while (len == buf.size()) {
        buf.resize(buf.size() * 2);
        len = ::GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    }
    if (len > 0) {
        buf.resize(len);
        exe = fs::path(buf);
    }
#elif defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::vector<char> buf(size + 1, '\0');
    if (_NSGetExecutablePath(buf.data(), &size) == 0) {
        exe = fs::weakly_canonical(fs::path(buf.data()));
    }
#elif defined(__linux__)
    std::vector<char> buf(4096, '\0');
    const ssize_t len = ::readlink("/proc/self/exe", buf.data(), buf.size() - 1);
    if (len > 0) {
        buf[static_cast<std::size_t>(len)] = '\0';
        exe = fs::weakly_canonical(fs::path(buf.data()));
    }
#endif

    std::string stem = exe.stem().string();
    for (char& c : stem) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return stem;
}

static fs::path find_system_ini_in_bin(const fs::path& bin, const std::string& stem) {

    if (!stem.empty()) {
        const fs::path exact = bin / (stem + ".ini");
        if (fs::exists(exact) && fs::is_regular_file(exact)) {
            return exact;
        }
    }

    return {};
}

static fs::path find_user_ini_in_bin(const fs::path& bin) {
    const fs::path user_ini = bin / "init.ini";

    if (fs::exists(user_ini) && fs::is_regular_file(user_ini)) {
        return user_ini;
    }

    return {};
}

static bool begins_with_comment(const std::string& s) {
    return dottalk::lexing::is_comment_line(s);
}

static void run_init_script(xbase::DbArea& current, const fs::path& ini_path, const char* label) {
    std::ifstream in(ini_path, std::ios::binary);
    if (!in) {
        std::cout << "INIT: unable to open " << ini_path.string() << "\n";
        return;
    }

    std::cout << "INIT: processing " << label << " " << ini_path.string() << "\n";

    std::string line;
    std::size_t line_no = 0;

    dottalk::dotscript::FunctionReader functions(dottalk::dotscript::ReaderKind::NoCapture, ini_path.string());
    while (read_script_command(in, line)) {
        ++line_no;
        functions.at_line(line_no);

        if (line.empty()) {
            continue;
        }

        if (begins_with_comment(line)) {
            continue;
        }

        try {
            (void)shell_execute_line(current, line);
        } catch (const std::exception& ex) {
            std::cout << "INIT: " << ini_path.filename().string()
                      << ":" << line_no << ": " << ex.what() << "\n";
        } catch (...) {
            std::cout << "INIT: " << ini_path.filename().string()
                      << ":" << line_no << ": unknown error\n";
        }
    }
}

// init_interactive.ini (2026-12-17 PT, owner "agreed to all", thread "Measure
// per-command polling and logging overhead"). The banner lines Derald keeps in
// init.ini (VERSION, SQLVER, CHRISTMAS, BIBLETALK QUOTE) cost about 450 ms on
// Grimwood and ran before EVERY --script and datarun call: startup measured
// 540 ms with them and 90 ms without. A shell's own answer is the
// .bash_profile / .bashrc split -- one file for every start, one for an
// interactive session -- so init.ini keeps the settings every run needs and
// init_interactive.ini, when present beside it, runs after it ONLY when stdin
// and stdout are both a console. A GUI host calls cmd_INIT_from and keeps
// running both, exactly as before.
//
// init_local.ini (owner 2026-12-30 PT) is one person's own console settings, kept out of
// Git. It runs last, so it wins.
static fs::path find_console_ini_in_bin(const fs::path& bin, const char* name) {
    const fs::path p = bin / name;
    std::error_code ec;
    if (fs::exists(p, ec) && fs::is_regular_file(p, ec)) return p;
    return {};
}

// --script swaps std::cin's buffer and leaves the real stdin alone, so a script started in a
// console window with its output not captured still looks interactive to isatty.
static bool console_is_interactive() {
    if (sqlsel::script_depth > 0) return false;
#ifdef _WIN32
    return _isatty(_fileno(stdin)) != 0 && _isatty(_fileno(stdout)) != 0;
#else
    return ::isatty(STDIN_FILENO) != 0 && ::isatty(STDOUT_FILENO) != 0;
#endif
}

static void cmd_INIT_impl(xbase::DbArea& current, std::istringstream& in,
                          const fs::path& bin, const std::string& system_stem,
                          bool run_interactive_ini);

// Shared initializer for a native host with a configured installation BIN.
// The CLI wrapper below retains its executable-relative behavior.
void cmd_INIT_from(xbase::DbArea& current, std::istringstream& in,
                   const fs::path& bin, const std::string& system_stem) {
    cmd_INIT_impl(current, in, bin, system_stem, /*run_interactive_ini=*/true);
}

static void cmd_INIT_impl(xbase::DbArea& current, std::istringstream& in,
                          const fs::path& bin, const std::string& system_stem,
                          bool run_interactive_ini) {
    if (is_init_usage_request(in.str())) {
        print_init_usage();
        return;
    }

    using namespace dottalk::paths;

    if (state().data_root.empty()
        || get_slot(Slot::DBF).empty()
        || get_slot(Slot::INDEXES).empty()
        || get_slot(Slot::LMDB).empty()) {
        const fs::path root = find_data_root_guess();
        init_defaults(root);
    }

    std::cout << "INIT: Paths\n";
    std::cout << "  BIN        : " << bin.string() << "\n";
    std::cout << "  DATA       : " << state().data_root.string() << "\n";
    std::cout << "  DBF        : " << get_slot(Slot::DBF).string() << "\n";
    std::cout << "  INDEXES    : " << get_slot(Slot::INDEXES).string() << "\n";
    std::cout << "  LMDB       : " << get_slot(Slot::LMDB).string() << "\n";
    std::cout << "  WORKSPACES : " << get_slot(Slot::WORKSPACES).string() << "\n";
    std::cout << "  SCHEMAS    : " << get_slot(Slot::SCHEMAS).string() << "\n";
    std::cout << "  PROJECTS   : " << get_slot(Slot::PROJECTS).string() << "\n";
    std::cout << "  SCRIPTS    : " << get_slot(Slot::SCRIPTS).string() << "\n";
    std::cout << "  TESTS      : " << get_slot(Slot::TESTS).string() << "\n";
    std::cout << "  HELP       : " << get_slot(Slot::HELP).string() << "\n";
    std::cout << "  LOGS       : " << get_slot(Slot::LOGS).string() << "\n";
    std::cout << "  SYS        : " << get_slot(Slot::SYS).string() << "\n";
    std::cout << "  TMP        : " << get_slot(Slot::TMP).string() << "\n";

    try {
        dottalk::locks::cleanup_stale_locks(get_slot(Slot::DBF));
    } catch (...) {
        std::cout << "INIT: lock cleanup failed (ignored)\n";
    }

    try {
        const fs::path system_ini = find_system_ini_in_bin(bin, system_stem);
        const fs::path user_ini   = find_user_ini_in_bin(bin);

        bool ran_any = false;

        if (!system_ini.empty()) {
            run_init_script(current, system_ini, "system .ini");
            ran_any = true;
        }

        if (!user_ini.empty()) {
            bool same_file = false;
            try {
                same_file = fs::equivalent(system_ini, user_ini);
            } catch (...) {
                same_file = (!system_ini.empty() && system_ini == user_ini);
            }

            if (!same_file) {
                run_init_script(current, user_ini, "user .ini");
                ran_any = true;
            }
        }

        if (cli::run_profile::fixed_settings()) {
            // After init.ini, so a line there cannot change what a test or a server starts with.
            cli::Settings::instance().message_locale = "en-US";
            if (dli::colors::currentTheme() != dli::colors::Theme::Green)
                dli::colors::applyTheme(dli::colors::Theme::Green);
            if (cli::run_profile::current() == cli::run_profile::Profile::Unknown)
                std::cout << "INIT: " << cli::run_profile::kVariable << " is test or server, not '"
                          << cli::run_profile::text() << "'; using the fixed settings\n";
            std::cout << "INIT: fixed settings (" << cli::run_profile::kVariable << "="
                      << cli::run_profile::text() << "): English, no console .ini, no saved preferences\n";
        } else if (run_interactive_ini) {
            const std::pair<const char*, const char*> console_inis[] = {
                {"init_interactive.ini", "interactive .ini"}, {"init_local.ini", "local .ini"}};
            for (const auto& [name, label] : console_inis) {
                const fs::path ini = find_console_ini_in_bin(bin, name);
                if (ini.empty()) continue;
                run_init_script(current, ini, label);
                ran_any = true;
            }
        }

        if (!ran_any) {
            std::cout << "INIT: no .ini file found in " << bin.string() << "\n";
        }
    } catch (const std::exception& ex) {
        std::cout << "INIT: ini processing failed: " << ex.what() << "\n";
    } catch (...) {
        std::cout << "INIT: ini processing failed (unknown error)\n";
    }
}
void cmd_INIT(xbase::DbArea& current, std::istringstream& in) {
    cmd_INIT_impl(current, in, get_executable_dir(), exe_stem_lower(),
                  console_is_interactive());
}
