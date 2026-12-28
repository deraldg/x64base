// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: proof that a house app follows the same rules over its own copy and over x64base_sqld
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_SQLD_SERVER_V1
//
// uidef_same_rules_test <x64base_sqld> <dottalkpp> [--keep]
//
// Owner 2026-12-25 PT: "all must sync ... processes and code". Builds the
// student app's tables as its launcher does, copies them, and puts the same
// questions to both data layers the app can run on: the in-process one
// (uidef_data_local.cpp) over one copy, the client one (uidef_data_server.cpp)
// over a scratch server on the other. Each answer is checked against what is
// wanted, and the two answers against each other, word for word.
// Exit 0 = PASS. The scratch folder is removed unless --keep.

// Engine headers before the XWP ones (two_client_test.cpp says why).
#include "xbase.hpp"
#include "cli/shell_commands.hpp"
#include "common/path_state.hpp"
#include "identity/identity_admin.hpp"
#include "identity/identity_bootstrap.hpp"

#include "uidef_data.hpp"
#include "xwp/xwp_client.hpp"
#include "../../src/tools/sqld_test_server.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using uidef::data::Provider;
void shell_bind_engine(xbase::XBaseEngine* engine) noexcept;
void uidef_host_release() {}   // the host's half of shutdown; there is no host here

namespace {
int g_fail = 0;
void check(bool ok, const std::string& what) {
    std::cout << (ok ? "PASS " : "FAIL ") << what << "\n";
    if (!ok) ++g_fail;
}
void set_env(const char* k, const std::string& v) {
#ifdef _WIN32
    _putenv_s(k, v.c_str());
#else
    setenv(k, v.c_str(), 1);
#endif
}
std::string q(const fs::path& p) { return "\"" + p.string() + "\""; }
bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

const char* kTables[] = {"BUILDING", "CLASSES", "COURSES", "DEPT", "ENROLL", "MAJORS",
                         "ROOMS", "STUDENTS", "STUD_MAJ", "TASSIGN", "TEACHERS", "TERMS"};

// The launcher's first run (start_house_app.sh): tables, captions, keys, indexes.
bool build_tables(const fs::path& cli, const fs::path& data) {
    const fs::path house = fs::path(DOTTALK_SOURCE_ROOT) / "dottalkpp" / "data";
    const fs::path app = house / "systems" / "student_app", dbf = data / "dbf";
    fs::create_directories(dbf);
    fs::create_directories(data / "schemas");
    const fs::path script = data / "make.dts";
    {
        std::ofstream out(script);
        out << "SET PATH DBF " << dbf.string() << "\nSET PATH INDEXES " << dbf.string() << "\nSET PATH LMDB "
            << data.string() << "\nSET PATH TMP " << dbf.string() << "\nDOTSCRIPT "
            << (app / "tables" / "student_app_tables.dts").string() << "\n";
        for (const char* t : kTables)
            out << "DDL DISPLAY FROM " << (app / "display" / (std::string(t) + ".display.json")).string() << " TO "
                << (dbf / (std::string(t) + ".dbf")).string() << "\n";
        for (const auto& [t, f] : {std::pair<const char*, const char*>{"STUDENTS", "SID"}, {"TEACHERS", "TID"}, {"ENROLL", "ENR_ID"}})
            out << "USE " << t << " NOINDEX\nSET UNIQUE FIELD " << f << " PRIMARY\nCLOSE ALL\n";
        for (const char* t : kTables) out << "USE " << t << "\nBUILDLMDB YES QUIET\nCLOSE ALL\n";
    }
    const std::string cmd = "cd " +
#ifdef _WIN32
        std::string("/d ") +
#endif
        q(house) + " && " + q(cli) + " --script " + q(script) + " > " + q(data / "make.log") + " 2>&1";
    (void)std::system(cmd.c_str());
    for (const char* t : kTables)
        if (!fs::exists(dbf / (std::string(t) + ".dbf")) || !fs::is_directory(data / (std::string(t) + ".cdx.d"))) {
            std::cout << "FAIL " << t << " was not built, see " << (data / "make.log").string() << "\n";
            return false;
        }
    return true;
}

// One open table of one data layer: what a window of the app holds.
struct Window {
    Provider& p;
    uidef::data::OpenTable t;
    std::unique_ptr<uidef::data::Cursor> grid;
    Window(Provider& provider, const std::string& table) : p(provider), t(p.open_table(table)) {
        check(t.error.empty(), table + " opens: " + t.error);
        grid = p.cursor(t.spec, t.slot, "");
        (void)grid->page(500);
    }
    ~Window() { grid.reset(); p.close_table(t.slot); }
    // The row with this key as the grid names it (uidef_grid.cpp, recno_of).
    // The key is the first field of every table asked about.
    std::uint64_t record(const std::string& key) {
        const auto rows = grid->page(500);
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const auto& v = rows[i].values;
            if (v.empty() || v[0].substr(std::min(v[0].size(), v[0].find_first_not_of(' '))) != key) continue;
            for (const auto& f : rows[i].fragments) if (f.recno > 0) return static_cast<std::uint64_t>(f.recno);
            return i + 1;
        }
        return p.row_of_key(t.slot, key);   // a row added past the rows read
    }
    uidef::data::EditField cell(const std::string& key, const std::string& field) {
        const auto at = record(key);
        return p.edit_begin(t.slot, at, field);
    }
    std::string shows(const std::string& key, const std::string& field) {
        std::string v = cell(key, field).text;
        return v.erase(v.find_last_not_of(' ') + 1);
    }
    // What the app says when `value` is typed there; "staged" when it takes it.
    std::string type(const std::string& key, const std::string& field, const std::string& value) {
        const auto f = cell(key, field);
        if (!f.error.empty()) return f.error;
        if (!f.editable) return f.reason;
        const std::string said = p.edit_stage(t.slot, f, value);
        return said.empty() ? "staged" : said;
    }
    std::string staged() {
        const auto n = p.staged(t.slot);
        return std::to_string(n.here) + " here, " + std::to_string(n.elsewhere) + " elsewhere";
    }
    std::string add(const std::vector<std::pair<std::string, std::string>>& values, std::string& key) {
        const std::string said = p.row_add(t.slot, values, key);
        (void)grid->page(500);
        return said.empty() ? "added" : said;
    }
    std::string remove(const std::string& key) {
        const auto at = record(key);
        const auto f = p.row_delete_begin(t.slot, at);
        if (!f.error.empty()) return f.error;
        if (!f.editable) return f.reason;
        const std::string said = p.row_delete(t.slot, f);
        return said.empty() ? "staged" : said;
    }
    std::string finish(bool commit) { return p.edit_finish(t.slot, commit); }
    // The Add row form: each box, * when it must be filled, = its default.
    std::string form() {
        const auto n = p.row_add_begin(t.slot);
        if (!n.error.empty()) return n.error;
        if (!n.reason.empty()) return n.reason;
        std::string out;
        for (std::size_t i = 0; i < n.fields.size(); ++i)
            out += (i ? ", " : "") + n.captions[i] + (n.required[i] ? "*" : "") + (n.defaults[i].empty() ? "" : "=" + n.defaults[i]);
        return out;
    }
};

using Answers = std::vector<std::pair<std::string, std::string>>;

// The questions. `want` is part of the answer; the whole answer is compared.
Answers ask(Provider& p, const std::string& mode) {
    Answers said;
    const auto step = [&](const std::string& what, const std::string& got, const std::string& want) {
        check(has(got, want), mode + ": " + what + ": " + got);
        said.emplace_back(what, got);
    };
    Window students(p, "STUDENTS"), courses(p, "COURSES"), dept(p, "DEPT"), enroll(p, "ENROLL");
    const std::string kStudent = "50000000", nothing = "0 here, 0 elsewhere";
    std::string key;

    step("nothing staged, Commit edits", courses.finish(true), "There is nothing to commit.");
    step("nothing staged, Roll back", courses.finish(false), "There is nothing to roll back.");
    step("the Add row form of COURSES", courses.form(), "*");
    step("the Add row form of STUDENTS", students.form(), "");
    step("the Add row form of ENROLL", enroll.form(), "*");

    // A saved code is locked; the row's other boxes are not.
    step("a saved course's code", courses.type("1", "CID", "ZZZZ999"), "is set when the row is added and can't be changed.");
    step("a saved enrollment's student", enroll.type("1", "SID", "50000001"), "is set when the row is added and can't be changed.");
    check(!courses.cell("1", "CRS_NO").editable, mode + ": the number key is not typed");

    // An ID must exist in the table it points to, edited or added.
    step("a department that is not there", courses.type("1", "DEPT_ID", "NOPE"), "NOPE is not in DEPT. Nothing was changed.");
    step("a major that is not there", students.type(kStudent, "MAJOR", "NOPE"), "NOPE is not in MAJORS. Nothing was changed.");
    step("still nothing staged", courses.staged(), nothing);
    step("a new course of no department", courses.add({{"CID", "TEST101"}, {"DEPT_ID", "NOPE"}}, key), "NOPE is not in DEPT. Nothing was changed.");
    step("an enrollment of no student", enroll.add({{"SID", "12345678"}, {"CLS_ID", "S26PHYS210-06"}}, key), "12345678 is not in STUDENTS. Nothing was changed.");
    step("the same enrollment again", enroll.add({{"SID", kStudent}, {"CLS_ID", "S26PHYS210-06"}}, key),
         "Student ID, Class ID: 50000000, S26PHYS210-06 is already used by another row. Nothing was written.");
    step("a new department without its code", dept.add({{"NAME", "Nowhere"}}, key), "a value is required");
    step("a new row with every box empty", dept.add({}, key), "Fill in at least one field.");

    // Adding: a code once, and a new parent can be pointed to at once.
    step("a new department", dept.add({{"DEPT_ID", "TST"}, {"NAME", "Testing"}}, key), "added");
    const std::string testing = key;
    step("its number", testing, "");
    check(!testing.empty(), mode + ": the engine gave it a number");
    step("the same code again", dept.add({{"DEPT_ID", "TST"}, {"NAME", "Twice"}}, key), "TST is already used by another row.");
    step("a course of the new department", courses.add({{"CID", "TEST101"}, {"TITLE", "Trying out"}, {"DEPT_ID", "TST"}}, key), "added");
    const std::string course = key;

    step("a new student, with a note", students.add({{"LNAME", "O'Neil"}, {"MAJOR", "CSCI"}, {"DOB", "20050401"}, {"GPA", "3.5"}, {"NOTES", "Met at the open day"}}, key), "added");
    const std::string student = key;
    step("the student is saved", students.shows(student, "LNAME") + ", " + students.shows(student, "DOB") + ", " + students.shows(student, "NOTES"), "O'Neil, 20050401, Met at the open day");
    step("the note changed", students.type(student, "NOTES", "Called back"), "staged");
    step("its commit", students.finish(true), "Committed 1 change(s).");
    step("and read", students.shows(student, "NOTES"), "Called back");

    // Two windows, one Commit edits.
    step("a title", courses.type(course, "TITLE", "First title"), "staged");
    step("a name in another window", dept.type(testing, "NAME", "First name"), "staged");
    step("COURSES counts", courses.staged(), "1 here, 1 elsewhere");
    step("DEPT counts", dept.staged(), "1 here, 1 elsewhere");
    step("STUDENTS, untouched, counts", students.staged(), "0 here, 2 elsewhere");
    step("Add row while they wait", students.form(), "Commit or roll back the 2 staged change(s) first.");
    step("Roll back in one window", dept.finish(false), "Rolled back 2 change(s); nothing was written.");
    step("both are undone", courses.shows(course, "TITLE") + " / " + dept.shows(testing, "NAME"), "Trying out / Testing");
    step("nothing waits", courses.staged(), nothing);
    step("the title again", courses.type(course, "TITLE", "Second title"), "staged");
    step("the name again", dept.type(testing, "NAME", "Second name"), "staged");
    step("Commit edits in a third window", students.finish(true), "Committed 2 change(s).");
    step("both are saved", courses.shows(course, "TITLE") + " / " + dept.shows(testing, "NAME"), "Second title / Second name");
    step("nothing waits after it", students.staged(), nothing);

    // A change waiting in the app's first table stops no other table opening,
    // for a window or for a look-up.
    step("a name in the first table", students.type(kStudent, "FNAME", "Waiting"), "staged");
    step("a look-up meanwhile", students.type(kStudent, "MAJOR", "NOPE"), "NOPE is not in MAJORS. Nothing was changed.");
    {
        Window terms(p, "TERMS");
        step("a table opened meanwhile", terms.staged(), "0 here, 1 elsewhere");
    }
    step("the name dropped", students.finish(false), "Rolled back 1 change(s); nothing was written.");

    // A cleared ID means none. A deleted parent does not count.
    step("the department cleared", courses.type(course, "DEPT_ID", ""), "staged");
    step("its commit", courses.finish(true), "Committed 1 change(s).");
    step("the department deleted", dept.remove(testing), "staged");
    step("that commit", dept.finish(true), "Committed 1 change(s).");
    step("a course of a deleted department", courses.type(course, "DEPT_ID", "TST"), "TST is not in DEPT. Nothing was changed.");
    return said;
}

const char* kMember = "member.ai.samerules";

bool start_server(const fs::path& root, const fs::path& tables, const std::string& exe, sqldtest::Server& server, std::uint16_t& port) {
    using namespace dottalk::identity;
    fs::create_directories(root / "house");
    dottalk::paths::set_slot(dottalk::paths::Slot::DATA, root / "house");
    std::string token, init_err;
    if (!init_identity_store(init_err) || !login("member.derald", "", LoginChannel::Console).ok || !admit_member(kMember, MemberKind::AI, RoleId{5}).ok ||
        !grant_permission_to(kMember, "data.sql.read", 24).ok || !grant_permission_to(kMember, "data.sql.write", 24).ok ||
        !issue_token(kMember, token).ok) {
        std::cout << "FAIL the test member\n";
        return false;
    }
    logout();
    { std::ofstream o(root / "app.token", std::ios::binary); o << token << "\n"; }
    port = sqldtest::free_port();
    const fs::path cfg = root / "sqld.json";
    {
        std::ofstream out(cfg);
        out << "{ \"listen\": { \"host\": \"127.0.0.1\", \"port\": " << port << " },\n"
            << "  \"databases\": { \"students\": { \"path\": \"" << (tables / "dbf").generic_string()
            << "\", \"access\": \"read_write\", \"lmdb\": \"" << tables.generic_string() << "\" } },\n"
            << "  \"access\": \"read_only\", \"data_root\": \"" << (root / "house").generic_string()
            << "\", \"log\": \"" << (root / "sqld.log").generic_string() << "\" }\n";
    }
    return server.start(exe, cfg, root / "listener.out") && sqldtest::listening(port);
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 3) { std::cout << "usage: uidef_same_rules_test <x64base_sqld> <dottalkpp> [--keep]\n"; return 2; }
    const bool keep = argc > 3 && std::string(argv[3]) == "--keep";
    xwp::net::Startup wsa;
    std::random_device rd;
    const fs::path root = fs::temp_directory_path() / ("samerules_" + std::to_string(rd()));
    const fs::path mine = root / "mine", served = root / "served";
    fs::create_directories(root);
    if (build_tables(fs::absolute(argv[2]), mine)) {
        fs::copy(mine, served, fs::copy_options::recursive);
        Answers with_server, on_its_own;
        sqldtest::Server server;
        std::uint16_t port = 0;
        const bool up = start_server(root, served, argv[1], server, port);
        check(up, "a scratch server on the second copy");
        if (up) {
            set_env("UIDEF_SERVER", "127.0.0.1:" + std::to_string(port) + "/students");
            set_env("UIDEF_SERVER_MEMBER", kMember);
            set_env("UIDEF_SERVER_TOKEN_FILE", (root / "app.token").string());
            {
                const auto client = uidef::data::make_server_provider();
                with_server = ask(*client, "server");
            }
            server.stop();
        }
        {
            xbase::XBaseEngine eng;
            shell_bind_engine(&eng);
            register_shell_commands(eng, /*include_ui_cmds=*/false);
            dottalk::paths::init_defaults(mine);
            dottalk::paths::set_slot(dottalk::paths::Slot::DBF, mine / "dbf");
            dottalk::paths::set_slot(dottalk::paths::Slot::INDEXES, mine / "dbf");
            dottalk::paths::set_slot(dottalk::paths::Slot::LMDB, mine);
            eng.selectArea(0);
            on_its_own = ask(uidef::data::provider(), "local");
            shell_bind_engine(nullptr);
        }
        check(on_its_own.size() == with_server.size(), "both were asked the same");
        for (std::size_t i = 0; i < on_its_own.size() && i < with_server.size(); ++i)
            check(on_its_own[i] == with_server[i], "same answer: " + on_its_own[i].first +
                  (on_its_own[i] == with_server[i] ? "" : "\n  local:  " + on_its_own[i].second + "\n  server: " + with_server[i].second));
    } else ++g_fail;
    std::error_code ec;
    if (keep) std::cout << "kept " << root.string() << "\n"; else fs::remove_all(root, ec);
    std::cout << (g_fail ? "FAIL" : "PASS") << " uidef_same_rules_test (" << g_fail << " failure(s))\n";
    return g_fail ? 1 : 0;
}
