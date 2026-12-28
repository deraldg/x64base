// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: two apps over one x64base_sqld on the same data: stale reads, write conflicts, refresh, rollback, index upkeep (metadata viewer M5c, DQ-0095)
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_SQLD_SERVER_V1
//
// uidef_two_client_test <x64base_sqld> <dottalkpp> [--source <bundle>] [--keep] [--serve <seconds>] [--row-locks [--crash-sqld <hooked x64base_sqld>]]
//
// --row-locks (record-level writers, DQ-0161): the server runs with
// DOTTALK_ROW_WRITE_LOCKS=1. S2 then expects HYT00 for the clashing row (RL-1),
// S2b that B stages another row while A holds one, and S2c that B's earlier
// edit survives the refusal and commits.
//
// Owner, 2026-12-17 PT: "when we get to it we should open two guiapps over the
// server to see how they interact". This is the scripted half of that test.
//
// 1. Copies the Cascade x64 bundle (dbf, indexes/*.cdx, schemas, meta,
//    display) into a scratch folder, as the app launcher lays it out
//    (Start-CascadeApp.ps1: CDX beside the DBF), and builds each table's LMDB
//    index there with BUILDLMDB through the house CLI (same script shape).
// 2. Admits two AI members, A and B, with data.sql.read + data.sql.write, and
//    starts a scratch server with the database read_write and its own "lmdb"
//    folder (contract 9d).
// 3. Runs two copies of the Cascade app's own server data layer
//    (gui/uidef/uidef_data_server.cpp, made by make_server_provider(): the
//    code the app runs, not a re-write) as A and B, a plain XWP connection R
//    that reads what is committed, and the Workbench Metadata page's reader
//    (inspect_metadata_server) as a fourth client.
// 4. Scenarios S0..S7 print "STEP <name> <ms> ms: <what happened>". Checks
//    cover what the contract claims (FAIL lines). What the contract leaves
//    open is printed as "FINDING" and does not fail the run.
// 5. After the server stops, the CLI SEEKs the changed key through the tag,
//    to prove the server's writes kept the CDX/LMDB index current.
// 6. --serve N (instead of the scenarios): a server on a fresh copy stays up
//    N seconds (or until STOP_FILE appears) and the settings for both members
//    are printed, so two Cascade apps and the Workbench can be opened over it
//    by hand.
// Exit 0 = PASS. The scratch folder is removed unless --keep.

// Engine and CDX headers before the XWP ones: <windows.h> (through xwp_net.hpp)
// defines STRICT, which breaks cdx.hpp's BindPolicy::STRICT under MSVC.
#include "common/path_state.hpp"
#include "identity/identity_admin.hpp"
#include "identity/identity_bootstrap.hpp"

#include "uidef_data.hpp"
#include "workbench_metadata_server.hpp"
#include "xwp/xwp_client.hpp"
#include "../../src/tools/sqld_test_server.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
namespace wb = dottalk::workbench;
using Clock = std::chrono::steady_clock;

// uidef_data_server.cpp's shutdown() calls the host's engine release; there is
// no engine host in this test.
void uidef_host_release() {}

namespace {
int g_fail = 0, g_pass = 0, g_findings = 0;
bool g_row_locks = false;   // --row-locks (DQ-0161)
fs::path g_cli;              // dottalkpp, for CLI steps (C1 BUILDLMDB)
void check(bool ok, const std::string& what) {
    if (ok) { ++g_pass; return; }
    ++g_fail;
    std::cout << "FAIL " << what << "\n";
}
void finding(const std::string& what) {
    ++g_findings;
    std::cout << "FINDING " << what << "\n";
}
std::string trim(std::string v) {
    while (!v.empty() && (v.back() == ' ' || v.back() == '\r' || v.back() == '\n')) v.pop_back();
    std::size_t i = 0;
    while (i < v.size() && v[i] == ' ') ++i;
    return v.substr(i);
}
void set_env(const char* k, const std::string& v) {
#ifdef _WIN32
    _putenv_s(k, v.c_str());
#else
    setenv(k, v.c_str(), 1);
#endif
}
std::string q(const fs::path& p) { return "\"" + p.string() + "\""; }

// One timed step: prints its time and what it said.
struct Step {
    std::string name;
    Clock::time_point t0 = Clock::now();
    explicit Step(std::string n) : name(std::move(n)) {}
    long long ms() const { return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count(); }
    void say(const std::string& what) const { std::cout << "STEP " << name << " " << ms() << " ms: " << what << "\n"; }
};

const char* kTable = "CASCADE_Customers";
const char* kKey = "Customer_ID";
const char* kField = "Contact_Name";    // C(11), no tag
const char* kCoded = "Customer_Code";   // C(13), tag CUSTOMER_C

// One app's data layer with its Customers grid (slot 1), as a window holds it.
struct App {
    std::string who;
    std::unique_ptr<uidef::data::Provider> p;
    std::unique_ptr<uidef::data::Cursor> grid;
    std::vector<dottalk::TupleRow> rows;
    App(std::string w, const std::string& server, const std::string& member, const fs::path& token) : who(std::move(w)) {
        set_env("UIDEF_SERVER", server);
        set_env("UIDEF_SERVER_MEMBER", member);
        set_env("UIDEF_SERVER_TOKEN_FILE", token.string());
        p = uidef::data::make_server_provider();
        grid = p->cursor(std::string(kTable) + ".*", 1, kTable);
        grid->set_order_ordered();
    }
    // The grid reads the table again (as the app does on a tab change, an edit, Commit, ...).
    std::size_t refresh() { rows = grid->page(500); return rows.size(); }
    std::uint64_t row(const std::string& key) { return p->row_of_key(1, key); }
    // What this app's grid shows in `field` for `key` (as last read).
    std::string shows(const std::string& key, const std::string& field) {
        const auto n = row(key);
        if (n == 0 || n > rows.size()) return "<not in grid>";
        const auto& r = rows[n - 1];
        for (std::size_t i = 0; i < r.columns.size() && i < r.values.size(); ++i)
            if (r.columns[i].name == field) return trim(r.values[i]);
        return "<no column>";
    }
    // Opens the cell and stages a new value: "" = staged, else what the app would say.
    std::string edit(const std::string& key, const std::string& field, const std::string& value) {
        const auto n = row(key);
        if (n == 0) return "<row not in grid>";
        const auto f = p->edit_begin(1, n, field);
        if (!f.error.empty()) return f.error;
        if (!f.editable) return f.reason;
        return p->edit_stage(1, f, value);
    }
};

// Committed truth, read by a plain connection that never writes.
struct Reader {
    xwp::client::Client c;
    std::string value(const std::string& key, const std::string& field) {
        const auto r = c.query("SELECT " + field + " FROM " + kTable + " WHERE " + kKey + " = " + key);
        if (!r.ok()) return "<" + r.message() + ">";
        if (r.rows.empty() || r.rows[0].empty()) return "<no row>";
        return trim(r.rows[0][0].text);
    }
    long long count(const std::string& where = {}) {
        const auto r = c.query(std::string("SELECT COUNT(*) FROM ") + kTable + (where.empty() ? "" : " WHERE " + where));
        if (!r.ok() || r.rows.empty() || r.rows[0].empty()) return -1;
        const auto& v = r.rows[0][0];
        return v.text.empty() ? v.i : std::stoll(v.text);
    }
};

std::string metadata_rows(const wb::ServerSpec& spec) {
    const auto m = wb::inspect_metadata_server(spec);
    if (!m.ok()) return "<" + m.error + ">";
    for (const auto& t : m.tables) if (t.name == kTable) return t.rows;
    return "<no table>";
}

struct Scratch {
    fs::path root, db, dbf, lmdb, cfg, token_a, token_b;
    std::uint16_t port = 0;
};

// Copy the bundle as the app launcher lays it out and build the LMDB indexes.
bool make_copy(const fs::path& source, const fs::path& cli, Scratch& s, const std::string& tag) {
    std::random_device rd;
    s.root = fs::temp_directory_path() / ("wb2client_" + tag + "_" + std::to_string(rd()) + std::to_string(rd()));
    s.db = s.root / "db";
    s.dbf = s.db / "dbf";
    s.lmdb = s.db / "lmdb";
    std::error_code ec;
    fs::create_directories(s.root / "data", ec);
    fs::create_directories(s.dbf, ec);
    fs::create_directories(s.lmdb, ec);
    for (const auto& e : fs::directory_iterator(source / "dbf")) fs::copy_file(e.path(), s.dbf / e.path().filename(), ec);
    if (fs::is_directory(source / "indexes"))
        for (const auto& e : fs::directory_iterator(source / "indexes"))
            if (e.path().extension() == ".cdx") fs::copy_file(e.path(), s.dbf / e.path().filename(), ec);
    for (const char* sub : {"schemas", "meta", "display"})
        if (fs::is_directory(source / sub)) fs::copy(source / sub, s.db / sub, fs::copy_options::recursive, ec);
    if (ec) { std::cout << "FAIL copy the bundle: " << ec.message() << "\n"; return false; }
    // BUILDLMDB per table that has a CDX (Start-CascadeApp.ps1 / start_cascade_app.sh).
    const fs::path script = s.db / "index_build.dts";
    int tables = 0;
    {
        std::ofstream out(script);
        out << "SET PATH DBF " << s.dbf.string() << "\nSET PATH INDEXES " << s.dbf.string()
            << "\nSET PATH LMDB " << s.lmdb.string() << "\n";
        for (const auto& e : fs::directory_iterator(s.dbf))
            if (e.path().extension() == ".cdx") {
                out << "USE " << e.path().stem().string() << "\nBUILDLMDB YES QUIET\nCLOSE ALL\n";
                ++tables;
            }
    }
    const std::string cmd = "cd " +
#ifdef _WIN32
        std::string("/d ") +
#endif
        q(s.db) + " && " + q(cli) + " --script " + q(script) + " > " + q(s.db / "index_build.log") + " 2>&1";
    (void)std::system(cmd.c_str());
    int envs = 0;
    for (const auto& e : fs::directory_iterator(s.lmdb)) if (e.is_directory()) ++envs;
    std::cout << "copy " << s.root.string() << ": LMDB envs built " << envs << " of " << tables << " CDX tables\n";
    return envs > 0;
}

bool start(Scratch& s, const std::string& exe, sqldtest::Server& server) {
    using namespace dottalk::identity;
    dottalk::paths::set_slot(dottalk::paths::Slot::DATA, s.root / "data");
    std::string init_err;
    check(init_identity_store(init_err), "create the scratch member list: " + init_err);
    std::string ta, tb;
    check(login("member.derald", "", LoginChannel::Console).ok, "owner first-run login");
    for (const char* m : {"member.ai.wbclienta", "member.ai.wbclientb"}) {
        check(admit_member(m, MemberKind::AI, RoleId{5}).ok, std::string("admit ") + m);
        check(grant_permission_to(m, "data.sql.read", 24).ok, std::string("grant data.sql.read to ") + m);
        check(grant_permission_to(m, "data.sql.write", 24).ok, std::string("grant data.sql.write to ") + m);
    }
    check(issue_token("member.ai.wbclienta", ta).ok && !ta.empty(), "token for A");
    check(issue_token("member.ai.wbclientb", tb).ok && !tb.empty(), "token for B");
    logout();
    s.token_a = s.root / "a.token";
    s.token_b = s.root / "b.token";
    { std::ofstream o(s.token_a, std::ios::binary); o << ta << "\n"; }
    { std::ofstream o(s.token_b, std::ios::binary); o << tb << "\n"; }
    s.port = sqldtest::free_port();
    s.cfg = s.root / "sqld.json";
    {
        std::ofstream out(s.cfg);
        auto js = [](const fs::path& p) { return "\"" + p.generic_string() + "\""; };
        out << "{\n  // scratch config written by uidef_two_client_test\n"
            << "  \"listen\": { \"host\": \"127.0.0.1\", \"port\": " << s.port << " },\n"
            << "  \"limits\": { \"max_connections\": 8, \"idle_timeout_s\": 900, \"statement_timeout_s\": 30 },\n"
            << "  \"databases\": { \"cascade\": { \"path\": " << js(s.dbf) << ", \"access\": \"read_write\", \"lmdb\": "
            << js(s.lmdb) << " } },\n"
            << "  \"access\": \"read_only\",\n"
            << "  \"data_root\": " << js(s.root / "data") << ",\n"
            << "  \"log\": " << js(s.root / "sqld.log") << "\n}\n";
    }
    check(server.start(exe, s.cfg, s.root / "listener.out"), "server process started");
    const bool up = sqldtest::listening(s.port);
    check(up, "server listens on 127.0.0.1:" + std::to_string(s.port));
    return up;
}

std::string token_of(const fs::path& f) {
    std::ifstream in(f, std::ios::binary);
    std::string t;
    std::getline(in, t);
    return trim(t);
}

// The members named by the row-lock files beside the table (DQ-0198): what
// LOCK WHO prints for a staged row.
std::string staged_row_members(const Scratch& s) {
    std::vector<std::string> found;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(s.dbf, ec)) {
        const std::string n = e.path().filename().string();
        const auto at = n.rfind(".lock.");
        if (at == std::string::npos || at + 6 >= n.size() ||
            n.find_first_not_of("0123456789", at + 6) != std::string::npos) continue;
        std::ifstream in(e.path());
        std::string line, member = "(none)";
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("member=", 0) == 0) member = line.substr(7);
        }
        found.push_back(member);
    }
    std::sort(found.begin(), found.end());
    std::string out;
    for (const auto& m : found) out += (out.empty() ? "" : ", ") + m;
    return out;
}

void scenarios(const Scratch& s) {
    const std::string server = "127.0.0.1:" + std::to_string(s.port) + "/cascade";
    Reader R;
    std::string err;
    check(R.c.connect("127.0.0.1", s.port, "cascade", {{"blank_as_null", "1"}}, "two-client-reader", err), "reader connects: " + err);
    check(R.c.auth("member.ai.wbclientb", token_of(s.token_b), err), "reader logs in: " + err);
    wb::ServerSpec meta;
    check(wb::parse_server_spec(server, meta, err), "metadata spec: " + err);
    meta.member = "member.ai.wbclientb";
    meta.token_file = s.token_b.string();

    App A("A", server, "member.ai.wbclienta", s.token_a);
    App B("B", server, "member.ai.wbclientb", s.token_b);
    const auto na = A.refresh(), nb = B.refresh();
    check(na > 1 && na == nb, "both grids read " + std::to_string(na) + " / " + std::to_string(nb) + " customers");
    // S0: the default form's table (DESCRIBE step D5): any table the server
    // has, opened beside the app's own grids and never in place of one.
    {
        Step st("S0 A opens a table its document does not name");
        const auto names = A.p->tables();
        check(names.size() > 20 && std::is_sorted(names.begin(), names.end(), [](std::string x, std::string y) {
                  for (auto* v : {&x, &y}) for (char& c : *v) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                  return x < y; }), "S0 the server's tables, sorted: " + std::to_string(names.size()));
        check(!A.p->open_table("NOPE").error.empty(), "S0 a table the server has not is refused");
        const auto t = A.p->open_table("cascade_customers");
        const auto u = A.p->open_table(kTable);
        check(t.error.empty() && t.table == kTable && t.slot != 1 && t.slot != u.slot,
              "S0 it opens under the server's spelling, in a slot of its own: " + t.error);
        {
            auto form = A.p->cursor(t.spec, t.slot, "");
            const auto page = form->page_from(1, 2);
            check(page.size() == 2 && page[0].values == A.rows[1].values, "S0 its second page starts at row 2");
            check(!A.p->describe(t.slot).empty() && form->reach() == 5000, "S0 it describes itself and says its reach");
        }
        A.p->close_table(t.slot);
        A.p->close_table(u.slot);
        check(A.p->describe(t.slot).empty() && !A.p->describe(1).empty(), "S0 closing it leaves the app's grid open");
        st.say(std::to_string(names.size()) + " tables listed");
    }
    // The first customer by key is the row both apps work on.
    const auto first = R.c.query(std::string("SELECT ") + kKey + " FROM " + kTable + " ORDER BY " + kKey, 1);
    check(first.ok() && !first.rows.empty(), "reader finds the first customer");
    if (!first.ok() || first.rows.empty()) return;
    const std::string K = trim(first.rows[0][0].text.empty() ? std::to_string(first.rows[0][0].i) : first.rows[0][0].text);
    const std::string original = R.value(K, kField);
    std::cout << "row " << kKey << " = " << K << ", " << kField << " = '" << original << "'\n";

    // S0b: editing in the default form. It has the app's one connection, so
    // its changes and the app's own are one transaction, and each says so.
    {
        Step st("S0b A edits in a default form");
        const auto t = A.p->open_table(kTable);
        {
            auto form = A.p->cursor(t.spec, t.slot, "");
            form->page(500);
            const auto n = A.p->row_of_key(t.slot, K);
            check(!A.p->edit_begin(t.slot, n, kKey).editable, "S0b the key does not");
            const auto f = A.p->edit_begin(t.slot, n, kField);
            (void)A.p->edit_begin(1, A.row(K), kField);   // another window opens a cell meanwhile
            check(f.editable, "S0b the cell opens: " + f.error + f.reason);
            std::string said = A.p->edit_stage(t.slot, f, "Form A");
            check(said.empty() && A.p->staged(t.slot).here == 1 && A.p->staged(1).here == 0 && A.p->staged(1).elsewhere == 1,
                  "S0b staged by the form, seen from the app's own grid as elsewhere: " + said);
            check(R.value(K, kField) == original, "S0b nobody else sees it yet");
            said = A.p->edit_finish(t.slot, true);
            check(R.value(K, kField) == "Form A" && A.p->staged(t.slot).here == 0, "S0b committed: " + said);
            form->page(500);
            const auto back = A.p->edit_begin(t.slot, A.p->row_of_key(t.slot, K), kField);
            said = A.p->edit_stage(t.slot, back, original);
            if (said.empty()) said = A.p->edit_finish(t.slot, true);
            check(R.value(K, kField) == original, "S0b and put back: " + said);
        }
        A.p->close_table(t.slot);
        A.refresh(); B.refresh();
    }

    // S1: A stages an edit. Nobody else sees it until A commits.
    {
        Step st("S1 A stages an edit");
        const auto said = A.edit(K, kField, "Ann A");
        st.say(said.empty() ? "staged" : said);
        check(said.empty(), "S1 A stages " + std::string(kField) + " = 'Ann A': " + said);
        Step s2("S1 B re-reads its grid");
        B.refresh();
        const auto shown = B.shows(K, kField);
        s2.say("B shows '" + shown + "', reader reads '" + R.value(K, kField) + "'");
        check(shown == original, "S1 B sees the committed value '" + original + "' while A's edit is staged (got '" + shown + "')");
        check(R.value(K, kField) == original, "S1 no dirty read for a third connection");
        A.refresh();
        std::cout << "OBSERVED S1 A's own grid after its staged edit shows '" << A.shows(K, kField) << "'\n";
    }
    // S2: B edits the same cell while A's edit is staged, then both commit.
    {
        Step st("S2 B stages the same cell");
        const auto said = B.edit(K, kField, "Bob B");
        st.say(said.empty() ? "staged (no lock wait, no refusal)" : said);
        Step ca("S2 A commits");
        const auto a = A.p->edit_finish(1, true);
        ca.say(a + " -> reader reads '" + R.value(K, kField) + "'");
        check(a.rfind("Committed", 0) == 0, "S2 A's commit: " + a);
        Step cb("S2 B commits");
        const auto b = said.empty() ? B.p->edit_finish(1, true) : std::string("(nothing staged)");
        const auto final_value = R.value(K, kField);
        cb.say(b + " -> reader reads '" + final_value + "'");
        if (said.empty() && b.rfind("Committed", 0) == 0 && final_value == "Bob B")
            finding("S2 lost update: A committed 'Ann A', then B's edit (staged before A's commit, checked against "
                    "the value before both) committed 'Bob B' over it with no message to either app. The optimistic "
                    "check runs when an edit is staged, not again at COMMIT.");
        else if (said.empty() && b.rfind("Committed", 0) != 0)
            std::cout << "OBSERVED S2 B's commit was refused after A's: " << b << "\n";
        else if (!said.empty()) {
            std::cout << "OBSERVED S2 B could not stage while A's edit was open (refused at once, no wait): " << said << "\n";
            if (g_row_locks)
                check(said.find("HYT00") != std::string::npos && said.find("row") != std::string::npos,
                      "S2 B's edit of the row A holds is refused with HYT00, that row only: " + said);
            else
                check(said.find("40001") != std::string::npos, "S2 B's edit of a row A holds is refused with 40001: " + said);
            check(final_value == "Ann A", "S2 A's committed value stands ('" + final_value + "')");
        }
    }
    // S2b/S2c: is the lock the row or the table? And what happens to B's other
    // staged edit when one of B's statements is refused?
    {
        const auto second = R.c.query(std::string("SELECT ") + kKey + " FROM " + kTable + " ORDER BY " + kKey, 2);
        const std::string K2 = second.ok() && second.rows.size() > 1
            ? trim(second.rows[1][0].text.empty() ? std::to_string(second.rows[1][0].i) : second.rows[1][0].text) : std::string();
        check(!K2.empty(), "S2b a second customer");
        A.refresh(); B.refresh();
        const auto k2_before = R.value(K2, kField);
        const auto said_a = A.edit(K, kField, "Ann Again");
        check(said_a.empty(), "S2b A stages row " + K + " again: " + said_a);
        {
            // Which lock files A's open transaction holds (the engine's .lock sidecars).
            std::string held;
            for (const auto& e : fs::recursive_directory_iterator(s.db))
                if (e.path().extension() == ".lock" || e.path().filename().string().find(".lock") != std::string::npos)
                    held += (held.empty() ? "" : ", ") + fs::relative(e.path(), s.db).generic_string();
            std::cout << "OBSERVED S2b lock files while A's transaction is open: " << (held.empty() ? "none" : held) << "\n";
        }
        Step st("S2b B stages a DIFFERENT row while A holds row " + K);
        const auto other = B.edit(K2, kField, "Dee D");
        st.say(other.empty() ? "staged" : other);
        if (other.empty()) {
            std::cout << "OBSERVED S2b the lock is per row: B staged row " << K2 << " while A held row " << K << "\n";
            Step s3("S2c B (one edit staged) now edits A's row");
            const auto clash = B.edit(K, kField, "Bob Again");
            s3.say(clash.empty() ? "staged" : clash);
            Step s4("S2c B commits what it believes is staged");
            const auto b = B.p->edit_finish(1, true);
            const auto k2_after = R.value(K2, kField);
            s4.say(b + " -> reader reads row " + K2 + " = '" + k2_after + "'");
            if (!clash.empty() && clash.find("rolled back") != std::string::npos && k2_after == k2_before &&
                b.rfind("Committed", 0) == 0)
                finding("S2c a refused statement rolls back the whole server transaction (\"" + clash +
                        "\"), but the app still counted B's earlier staged edit: Commit edits then said \"" + b +
                        "\" while row " + K2 + " kept '" + k2_before + "'. The app's staged count and status bar "
                        "outlive the transaction the server already rolled back.");
            else if (k2_after == "Dee D")
                std::cout << "OBSERVED S2c B's earlier edit survived the refusal and committed\n";
            if (g_row_locks) {
                check(clash.find("HYT00") != std::string::npos, "S2c B's edit of A's row is refused with HYT00: " + clash);
                check(b.rfind("Committed", 0) == 0 && k2_after == "Dee D",
                      "S2c B's earlier edit survived the refusal and committed (RL-1): " + b);
            } else {
                check(false, "S2b with table-level writers B must not stage another row while A holds one");
            }
        } else {
            if (g_row_locks) check(false, "S2b record-level writers: B stages another row while A holds one: " + other);
            std::cout << "OBSERVED S2b the lock is the whole table: B could not stage row " << K2 << ": " << other << "\n";
            // S2c across tables: B stages an Items edit first (a second grid, as
            // the app's other tab), then edits A's locked Customers row.
            auto items = B.p->cursor("CASCADE_Items.*", 2, "CASCADE_Items");
            items->set_order_ordered();
            const auto irows = items->page(5);
            const auto ifirst = R.c.query("SELECT Item_ID, Description FROM CASCADE_Items ORDER BY Item_ID", 1);
            check(ifirst.ok() && !ifirst.rows.empty() && !irows.empty(), "S2c B reads its Items grid");
            if (ifirst.ok() && !ifirst.rows.empty()) {
                const std::string ik = trim(ifirst.rows[0][0].text.empty() ? std::to_string(ifirst.rows[0][0].i) : ifirst.rows[0][0].text);
                const std::string idesc = trim(ifirst.rows[0][1].text);
                auto read_item = [&] {
                    const auto r = R.c.query("SELECT Description FROM CASCADE_Items WHERE Item_ID = " + ik);
                    return r.ok() && !r.rows.empty() ? trim(r.rows[0][0].text) : std::string("<?>");
                };
                const auto f = B.p->edit_begin(2, B.p->row_of_key(2, ik), "Description");
                const auto staged = f.editable ? B.p->edit_stage(2, f, "Two client item") : f.reason + f.error;
                check(staged.empty(), "S2c B stages an Items edit: " + staged);
                Step s3("S2c B (an Items edit staged) now edits A's Customers row");
                const auto clash = B.edit(K, kField, "Bob Again");
                s3.say(clash.empty() ? "staged" : clash);
                Step s4("S2c B presses Commit edits");
                const auto b = B.p->edit_finish(1, true);
                const auto after = read_item();
                s4.say(b + " -> reader reads Items " + ik + " Description = '" + after + "'");
                check(clash.find("were not written either") != std::string::npos,
                      "S2c the app says the server rolled back its earlier staged change: " + clash);
                check(b == uidef::data::nothing_to(true), "S2c Commit edits then has nothing to commit: " + b);
                check(after == idesc, "S2c the rolled-back Items edit is not on the server");
                if (!clash.empty() && after == idesc && b.rfind("Committed", 0) == 0)
                    finding("S2c one refused statement rolls back B's whole server transaction (\"" + clash +
                            "\"), yet the app kept counting its earlier Items edit: Commit edits then said \"" + b +
                            "\" and Items " + ik + " still reads '" + idesc + "'. The app's staged count (status bar "
                            "\"[N staged, not committed]\") outlives the transaction the server already rolled back.");
                else if (after == "Two client item") {
                    std::cout << "OBSERVED S2c B's Items edit survived the refusal and committed\n";
                    B.refresh(); // put it back
                    items->page(5);
                    const auto g = B.p->edit_begin(2, B.p->row_of_key(2, ik), "Description");
                    if (g.editable && B.p->edit_stage(2, g, idesc).empty()) (void)B.p->edit_finish(2, true);
                }
            }
        }
        const auto a = A.p->edit_finish(1, false);
        check(a.rfind("Rolled back", 0) == 0, "S2b A rolls back: " + a);
        // Put row K2 back if B's edit landed, so later steps start from known values.
        if (R.value(K2, kField) != k2_before) { B.refresh(); (void)B.edit(K2, kField, k2_before); (void)B.p->edit_finish(1, true); }
    }
    // S3: B commits a change while A's grid still shows the value before it.
    {
        A.refresh();
        B.refresh();
        const auto bs = B.edit(K, kField, "Bob B");
        const auto bc = bs.empty() ? B.p->edit_finish(1, true) : bs;
        check(bc.rfind("Committed", 0) == 0, "S3 B commits 'Bob B': " + bc);
        const auto before = A.shows(K, kField);
        Step st("S3 A edits from a stale grid");
        const auto said = A.edit(K, kField, "Cy C");
        st.say("A's grid showed '" + before + "'; app says: " + (said.empty() ? std::string("staged") : said));
        const bool changed = before != R.value(K, kField);
        check(changed, "S3 A's grid is stale (shows '" + before + "', committed '" + R.value(K, kField) + "')");
        check(said.find("Someone changed this row") != std::string::npos,
              "S3 a stale-grid edit is refused with the current value: " + said);
        if (said.empty()) A.p->edit_finish(1, false);
        A.refresh();
        check(A.shows(K, kField) == R.value(K, kField), "S3 A's grid shows the committed value after a refresh");
    }
    // S4: A adds a row; B and the Metadata page count it.
    std::string added;
    {
        const auto before = R.count();
        const auto meta_before = metadata_rows(meta);
        Step st("S4 A adds a row");
        const auto said = A.p->row_add(1, {{kCoded, "M5C-NEW"}, {"Customer_Name", "Two client test"}}, added);
        st.say((said.empty() ? "added, key " + added : said));
        check(said.empty() && !added.empty(), "S4 A adds a row and gets its key: " + said);
        B.refresh();
        A.refresh();
        const auto meta_after = metadata_rows(meta);
        std::cout << "STEP S4 counts: reader " << before << " -> " << R.count() << ", Metadata page rows "
                  << meta_before << " -> " << meta_after << ", B's grid holds the row: "
                  << (B.row(added) ? "yes" : "no") << "\n";
        check(R.count() == before + 1, "S4 the reader counts one more row");
        check(meta_after == std::to_string(before + 1), "S4 the Metadata page counts " + std::to_string(before + 1) + " rows (got " + meta_after + ")");
        check(B.row(added) != 0, "S4 B's refreshed grid holds the new row");
    }
    // S5: A deletes the new row (staged); B still sees it; after the commit B's edit is refused.
    if (!added.empty()) {
        Step st("S5 A stages a delete");
        const auto n = A.row(added);
        const auto f = A.p->row_delete_begin(1, n);
        const auto said = f.editable ? A.p->row_delete(1, f) : f.reason + f.error;
        st.say(said.empty() ? "staged" : said);
        check(said.empty(), "S5 A stages the delete: " + said);
        B.refresh();
        check(B.row(added) != 0, "S5 B still sees the row while A's delete is staged");
        const auto c = A.p->edit_finish(1, true);
        check(c.rfind("Committed", 0) == 0, "S5 A commits the delete: " + c);
        Step sb("S5 B edits the deleted row from its grid");
        const auto b = B.edit(added, kField, "Gone");
        sb.say(b.empty() ? "staged" : b);
        check(b.find("someone deleted it") != std::string::npos, "S5 B's edit of a deleted row is refused: " + b);
        if (b.empty()) B.p->edit_finish(1, false);
    }
    // S6: A stages an edit and quits: the server rolls it back.
    {
        const auto before = R.value(K, kField);
        A.refresh();
        const auto said = A.edit(K, kField, "Quit Q");
        check(said.empty(), "S6 A stages an edit before quitting: " + said);
        Step st("S6 A quits with an edit staged");
        A.p->close_all();
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        const auto after = R.value(K, kField);
        st.say("reader reads '" + after + "'");
        check(after == before, "S6 the staged edit is rolled back when A disconnects ('" + before + "' kept)");
    }
    // S7: B changes an indexed field; the CLI SEEKs it after the server stops (main).
    {
        B.refresh();
        Step st("S7 B changes " + std::string(kCoded));
        const auto said = B.edit(K, kCoded, "M5C-IDX");
        const auto c = said.empty() ? B.p->edit_finish(1, true) : said;
        st.say(c + "; reader finds it by WHERE: " + std::to_string(R.count(std::string(kCoded) + " = 'M5C-IDX'")));
        check(c.rfind("Committed", 0) == 0, "S7 B commits the key-field edit: " + c);
    }
    // S8 (record-level writers): two raw connections each INSERT a row and
    // UPDATE a different existing row in open transactions, then both commit.
    // Each new row gets its own key at its commit (OI-043 option A); nothing
    // is lost; a third connection sees both. Then a DELETE clash keeps X's
    // other work (RL-1).
    if (g_row_locks) {
        xwp::client::Client X, Y;
        std::string e1, e2;
        const bool cx = X.connect("127.0.0.1", s.port, "cascade", {{"read_only", "0"}}, "two-client-x", e1) &&
                        X.auth("member.ai.wbclienta", token_of(s.token_a), e1);
        const bool cy = Y.connect("127.0.0.1", s.port, "cascade", {{"read_only", "0"}}, "two-client-y", e2) &&
                        Y.auth("member.ai.wbclientb", token_of(s.token_b), e2);
        check(cx && cy, "S8 two raw writers connect: " + e1 + e2);
        if (cx && cy) {
            const auto keys = R.c.query(std::string("SELECT ") + kKey + " FROM " + kTable + " ORDER BY " + kKey, 4);
            auto key_at = [&](std::size_t i) {
                return keys.ok() && keys.rows.size() > i
                    ? trim(keys.rows[i][0].text.empty() ? std::to_string(keys.rows[i][0].i) : keys.rows[i][0].text)
                    : std::string();
            };
            const std::string k3 = key_at(2), k4 = key_at(3);
            const auto before = R.count();
            const auto old3 = R.value(k3, kField), old4 = R.value(k4, kField);
            auto ok = [](const xwp::client::Result& r) { return r.ok() ? std::string() : r.message(); };
            Step st("S8 X and Y each insert a row and update another row, in open transactions");
            std::string said;
            said += ok(X.txn(xwp::Txn::AutocommitOff));
            said += ok(Y.txn(xwp::Txn::AutocommitOff));
            said += ok(X.query(std::string("INSERT INTO ") + kTable + " (" + kCoded + ", Customer_Name) VALUES ('RL-X', 'Row lock X')"));
            said += ok(Y.query(std::string("INSERT INTO ") + kTable + " (" + kCoded + ", Customer_Name) VALUES ('RL-Y', 'Row lock Y')"));
            said += ok(X.query(std::string("UPDATE ") + kTable + " SET " + kField + " = 'X three' WHERE " + kKey + " = " + k3));
            said += ok(Y.query(std::string("UPDATE ") + kTable + " SET " + kField + " = 'Y four' WHERE " + kKey + " = " + k4));
            const auto mid = R.count();
            const auto cxr = X.txn(xwp::Txn::Commit);
            const auto cyr = Y.txn(xwp::Txn::Commit);
            st.say((said.empty() ? std::string("staged") : said) + "; reader during: " + std::to_string(mid) +
                   " rows; X commit " + (cxr.ok() ? "ok" : cxr.message()) + ", Y commit " + (cyr.ok() ? "ok" : cyr.message()));
            check(said.empty(), "S8 both writers stage beside each other: " + said);
            check(mid == before, "S8 no dirty read: the reader counts " + std::to_string(before) + " while both are open");
            check(cxr.ok() && cyr.ok(), "S8 both commit: " + cxr.message() + " / " + cyr.message());
            check(R.count() == before + 2, "S8 the reader counts both new rows (" + std::to_string(R.count()) + ")");
            check(R.count(std::string(kCoded) + " = 'RL-X'") == 1 && R.count(std::string(kCoded) + " = 'RL-Y'") == 1,
                  "S8 each new row once");
            const auto kx = R.c.query(std::string("SELECT ") + kKey + " FROM " + kTable + " WHERE " + kCoded + " = 'RL-X'");
            const auto ky = R.c.query(std::string("SELECT ") + kKey + " FROM " + kTable + " WHERE " + kCoded + " = 'RL-Y'");
            const std::string skx = kx.ok() && !kx.rows.empty() ? trim(kx.rows[0][0].text.empty() ? std::to_string(kx.rows[0][0].i) : kx.rows[0][0].text) : "?";
            const std::string sky = ky.ok() && !ky.rows.empty() ? trim(ky.rows[0][0].text.empty() ? std::to_string(ky.rows[0][0].i) : ky.rows[0][0].text) : "?";
            std::cout << "STEP S8 new keys: X " << skx << ", Y " << sky << "\n";
            check(skx != "?" && sky != "?" && skx != sky, "S8 the two new rows got different keys");
            check(R.value(k3, kField) == "X three" && R.value(k4, kField) == "Y four",
                  "S8 both updates landed (no lost update)");

            // S9: X stages a DELETE of the Y row and an UPDATE of k3; Y's
            // UPDATE of the row X is deleting is refused (HYT00) and Y's other
            // staged edit survives; then X rolls back, so nothing X did lands.
            Step s9("S9 X stages a delete + an update; Y clashes on the deleted row");
            std::string s9said;
            s9said += ok(X.txn(xwp::Txn::AutocommitOff));
            s9said += ok(Y.txn(xwp::Txn::AutocommitOff));
            s9said += ok(X.query(std::string("DELETE FROM ") + kTable + " WHERE " + kKey + " = " + sky));
            s9said += ok(Y.query(std::string("UPDATE ") + kTable + " SET " + kField + " = 'Y keeps' WHERE " + kKey + " = " + k4));
            const auto clash = Y.query(std::string("UPDATE ") + kTable + " SET " + kField + " = 'Y clash' WHERE " + kKey + " = " + sky);
            const std::string holders = staged_row_members(s);   // DQ-0198
            const auto xr = X.txn(xwp::Txn::Rollback);
            const auto yr = Y.txn(xwp::Txn::Commit);
            s9.say((s9said.empty() ? std::string("staged") : s9said) + "; Y's clash: " + clash.message() +
                   "; X rollback " + (xr.ok() ? "ok" : xr.message()) + ", Y commit " + (yr.ok() ? "ok" : yr.message()));
            check(s9said.empty(), "S9 X and Y stage: " + s9said);
            check(!clash.ok() && clash.message().find("HYT00") != std::string::npos,
                  "S9 Y's edit of the row X is deleting is refused with HYT00: " + clash.message());
            check(holders == "member.ai.wbclienta, member.ai.wbclientb",
                  "S9 each staged row's lock names the member who staged it (" + holders + ")");
            check(yr.ok() && R.value(k4, kField) == "Y keeps", "S9 Y's other edit survived and committed");
            check(R.count(std::string(kCoded) + " = 'RL-Y'") == 1, "S9 X's rolled-back delete did not land");
            // Put the rows back as they were.
            (void)X.txn(xwp::Txn::AutocommitOn);
            (void)X.query(std::string("UPDATE ") + kTable + " SET " + kField + " = '" + old3 + "' WHERE " + kKey + " = " + k3);
            (void)X.query(std::string("UPDATE ") + kTable + " SET " + kField + " = '" + old4 + "' WHERE " + kKey + " = " + k4);
            (void)X.query(std::string("DELETE FROM ") + kTable + " WHERE " + kCoded + " IN ('RL-X', 'RL-Y')");
            check(R.count() == before, "S9 the extra rows are deleted again");

            // S10 (lock escalation, owner 2026-12-21 PT): the server runs with
            // DOTTALK_ROW_LOCK_ESCALATE=3. S10a: X's 3-row UPDATE takes the
            // table instead of 3 row locks (no row-lock files left), Y's edit
            // of another row is refused (40001, ruling D2, the table-level rule)
            // while the reader still reads;
            // after X commits, Y writes. S10b: Y holds one staged row, so X's
            // 3-row UPDATE cannot escalate: it goes on with row locks and
            // both commit (SQL Server's rule: a blocked escalation keeps the
            // row locks).
            const std::string k1 = key_at(0), k2 = key_at(1);
            const auto o1 = R.value(k1, kField), o2 = R.value(k2, kField);
            const std::string three = std::string(" WHERE ") + kKey + " IN (" + k1 + ", " + k2 + ", " + k3 + ")";
            auto row_lock_files = [&]() {
                std::size_t n = 0;
                std::error_code ec;
                const std::string prefix = std::string(kTable) + ".dbf.lock.";
                for (const auto& e : fs::directory_iterator(s.dbf, ec)) {
                    std::string f = e.path().filename().string();
                    for (auto& c : f) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                    std::string up = prefix;
                    for (auto& c : up) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                    if (f.rfind(up, 0) == 0 && f.size() > up.size() &&
                        std::isdigit(static_cast<unsigned char>(f[up.size()]))) ++n;
                }
                return n;
            };
            Step s10("S10a X updates 3 rows (escalates); Y edits another row");
            std::string s10said;
            s10said += ok(X.txn(xwp::Txn::AutocommitOff));
            s10said += ok(Y.txn(xwp::Txn::AutocommitOff));
            s10said += ok(X.query(std::string("UPDATE ") + kTable + " SET " + kField + " = 'X esc'" + three));
            const auto files_escalated = row_lock_files();
            const auto blocked = Y.query(std::string("UPDATE ") + kTable + " SET " + kField + " = 'Y four' WHERE " + kKey + " = " + k4);
            const auto during = R.count();
            const auto x10 = X.txn(xwp::Txn::Commit);
            const auto y10 = Y.query(std::string("UPDATE ") + kTable + " SET " + kField + " = 'Y after' WHERE " + kKey + " = " + k4);
            const auto y10c = Y.txn(xwp::Txn::Commit);
            s10.say((s10said.empty() ? std::string("staged") : s10said) + "; row-lock files while escalated: " +
                    std::to_string(files_escalated) + "; Y: " + blocked.message() + "; X commit " +
                    (x10.ok() ? "ok" : x10.message()) + "; Y after " + (y10.ok() && y10c.ok() ? "ok" : y10.message() + y10c.message()));
            check(s10said.empty(), "S10a X stages a 3-row UPDATE: " + s10said);
            check(files_escalated == 0, "S10a the escalated UPDATE left no row-lock files (" + std::to_string(files_escalated) + ")");
            // The table-level refusal of ruling D2, as for LOCK TABLE or the
            // WM-6 intent: Y cannot enlist, 40001, Y's transaction rolled back.
            check(!blocked.ok() && blocked.message().find("40001") != std::string::npos,
                  "S10a Y's edit of another row is refused (40001, ruling D2) while X holds the table: " + blocked.message());
            (void)Y.txn(xwp::Txn::AutocommitOff);
            check(during == before, "S10a the reader still reads while X holds the table (" + std::to_string(during) + ")");
            check(x10.ok() && R.value(k1, kField) == "X esc" && R.value(k3, kField) == "X esc",
                  "S10a X's escalated UPDATE commits: " + x10.message());
            check(y10.ok() && y10c.ok() && R.value(k4, kField) == "Y after", "S10a Y writes after X commits");

            Step s10b("S10b Y holds a row; X's 3-row UPDATE cannot escalate");
            std::string s10bsaid;
            s10bsaid += ok(Y.txn(xwp::Txn::AutocommitOff));
            s10bsaid += ok(X.txn(xwp::Txn::AutocommitOff));
            s10bsaid += ok(Y.query(std::string("UPDATE ") + kTable + " SET " + kField + " = 'Y holds' WHERE " + kKey + " = " + k4));
            s10bsaid += ok(X.query(std::string("UPDATE ") + kTable + " SET " + kField + " = 'X rows'" + three));
            const auto files_rows = row_lock_files();
            const auto xb = X.txn(xwp::Txn::Commit);
            const auto yb = Y.txn(xwp::Txn::Commit);
            s10b.say((s10bsaid.empty() ? std::string("staged") : s10bsaid) + "; row-lock files: " +
                     std::to_string(files_rows) + "; X commit " + (xb.ok() ? "ok" : xb.message()) +
                     ", Y commit " + (yb.ok() ? "ok" : yb.message()));
            check(s10bsaid.empty(), "S10b both stage (X falls back to row locks): " + s10bsaid);
            check(files_rows == 4, "S10b X holds 3 row locks and Y 1 (" + std::to_string(files_rows) + " files)");
            check(xb.ok() && yb.ok() && R.value(k2, kField) == "X rows" && R.value(k4, kField) == "Y holds",
                  "S10b both commit: " + xb.message() + " / " + yb.message());
            check(row_lock_files() == 0, "S10 no row-lock files are left");
            (void)X.txn(xwp::Txn::AutocommitOn);
            (void)X.query(std::string("UPDATE ") + kTable + " SET " + kField + " = '" + o1 + "' WHERE " + kKey + " = " + k1);
            (void)X.query(std::string("UPDATE ") + kTable + " SET " + kField + " = '" + o2 + "' WHERE " + kKey + " = " + k2);
            (void)X.query(std::string("UPDATE ") + kTable + " SET " + kField + " = '" + old3 + "' WHERE " + kKey + " = " + k3);
            (void)X.query(std::string("UPDATE ") + kTable + " SET " + kField + " = '" + old4 + "' WHERE " + kKey + " = " + k4);
        }
        X.bye();
        Y.bye();
    }
    {   // S11: a view (a report) over the server runs again at every read.
        Step st("S11 B's report follows B's commit");
        B.refresh();
        const auto before = R.value(K, kField);
        auto v = B.p->view("v_One", std::string("SELECT t.") + kKey + ", t." + kField + " FROM " + kTable +
                           " t WHERE t." + kKey + " = " + K, kTable, 2);
        const auto shown = [&]() -> std::string {
            const auto rows = v ? v->page(100) : std::vector<dottalk::TupleRow>{};
            // Named as the field, so the table's caption and format apply.
            return rows.size() == 1 && rows[0].values.size() == 2 && rows[0].columns[1].name == kField
                       ? trim(rows[0].values[1]) : "?";
        };
        const auto first = shown();
        std::string said = B.edit(K, kField, "Live L");
        const auto staged = shown();
        said += B.p->edit_finish(1, true);
        const auto after = shown();
        st.say("'" + first + "', staged '" + staged + "', committed '" + after + "'; " + said);
        check(first == before, "S11 the report shows the committed value");
        check(after == "Live L", "S11 and the new one after Commit, with no rebuild: " + said);
        check(v && v->status(1).find("LIVE  [v_One]  row 1 / 1") != std::string::npos,
              "S11 the status bar says it is live: " + (v ? v->status(1) : ""));
        B.refresh();
        (void)B.edit(K, kField, before);
        (void)B.p->edit_finish(1, true);
        check(R.value(K, kField) == before, "S11 and put back");
    }
    B.p->close_all();
    R.c.bye();
}

// Run a CLI script over the copy; returns what it printed.
std::string run_cli(const Scratch& s, const std::string& name, const std::string& body) {
    const fs::path script = s.db / (name + ".dts");
    {
        std::ofstream out(script);
        out << "SET PATH DBF " << s.dbf.string() << "\nSET PATH INDEXES " << s.dbf.string()
            << "\nSET PATH LMDB " << s.lmdb.string() << "\n" << body;
    }
    const fs::path log = s.db / (name + ".log");
    const std::string cmd = "cd " +
#ifdef _WIN32
        std::string("/d ") +
#endif
        q(s.db) + " && " + q(g_cli) + " --script " + q(script) + " > " + q(log) + " 2>&1";
    (void)std::system(cmd.c_str());
    std::ifstream in(log);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}
std::string between(const std::string& out, const std::string& a, const std::string& b) {
    const auto i = out.find(a), j = out.find(b);
    return i == std::string::npos || j == std::string::npos || j < i ? std::string() : out.substr(i + a.size(), j - i - a.size());
}

// C2 (record-level writers R3, DQ-0163): the CLI meets a server transaction
// that holds a staged row. A CLI REPLACE of that row is refused (after the
// write wait); a REPLACE of another row goes in; LOCK TABLE (FLOCK) is refused
// while the writer is open and LOCK WHO names the server member; once the writer commits, the CLI writes the row.
void cli_clash(const Scratch& s) {
    Reader R;
    std::string err;
    check(R.c.connect("127.0.0.1", s.port, "cascade", {{"blank_as_null", "1"}}, "clash-reader", err) &&
          R.c.auth("member.ai.wbclientb", token_of(s.token_b), err), "C2 reader connects: " + err);
    const auto keys = R.c.query(std::string("SELECT ") + kKey + " FROM " + kTable + " ORDER BY " + kKey, 3);
    auto key_at = [&](std::size_t i) {
        return keys.ok() && keys.rows.size() > i
            ? trim(keys.rows[i][0].text.empty() ? std::to_string(keys.rows[i][0].i) : keys.rows[i][0].text)
            : std::string();
    };
    const std::string k2 = key_at(1), k3 = key_at(2);
    if (k3.empty()) { check(false, "C2 reader finds rows 2 and 3"); return; }
    const auto o2 = R.value(k2, kField), o3 = R.value(k3, kField);
    xwp::client::Client X;
    std::string e;
    check(X.connect("127.0.0.1", s.port, "cascade", {{"read_only", "0"}}, "clash-x", e) &&
          X.auth("member.ai.wbclienta", token_of(s.token_a), e), "C2 a writer connects: " + e);
    Step st("C2 the CLI meets a server transaction holding row " + k2);
    std::string said;
    auto ok = [](const xwp::client::Result& r) { return r.ok() ? std::string() : r.message(); };
    said += ok(X.txn(xwp::Txn::AutocommitOff));
    said += ok(X.query(std::string("UPDATE ") + kTable + " SET " + kField + " = 'X holds' WHERE " + kKey + " = " + k2));
    const std::string body = std::string("SET REPROCESS TO 200\nUSE ") + kTable + "\n"
        "? \"MARK_A\"\nLOCATE FOR " + kKey + " = " + k2 + "\nREPLACE " + kField + " WITH \"CLI two\"\n"
        "? \"MARK_B\"\nLOCATE FOR " + kKey + " = " + k3 + "\nREPLACE " + kField + " WITH \"CLI three\"\n"
        "? \"MARK_C\"\nLOCK TABLE\nLOCK WHO " + k2 + "\n? \"MARK_D\"\nUNLOCK\nCLOSE ALL\n";
    const std::string out = run_cli(s, "clash_open", body);
    const std::string a = between(out, "MARK_A", "MARK_B"), b = between(out, "MARK_B", "MARK_C"),
                      c = between(out, "MARK_C", "MARK_D");
    const auto v2 = R.value(k2, kField), v3 = R.value(k3, kField);
    const auto xr = X.txn(xwp::Txn::Commit);
    const std::string after = run_cli(s, "clash_after", std::string("USE ") + kTable + "\n? \"MARK_A\"\nLOCATE FOR " +
        kKey + " = " + k2 + "\nREPLACE " + kField + " WITH \"CLI after\"\n? \"MARK_B\"\nCLOSE ALL\n");
    const auto w2 = R.value(k2, kField);
    auto one_line = [](std::string t) { for (auto& ch : t) if (ch == '\n' || ch == '\r') ch = ' '; return trim(t); };
    st.say((said.empty() ? std::string("staged") : said) + "; CLI same row: [" + one_line(a) + "]; other row: [" +
           one_line(b) + "]; LOCK TABLE / WHO: [" + one_line(c) + "]; rows now '" + v2 + "', '" + v3 + "'; X commit " +
           (xr.ok() ? "ok" : xr.message()) + "; CLI after: [" + one_line(between(after, "MARK_A", "MARK_B")) + "] -> '" + w2 + "'");
    check(said.empty(), "C2 X stages: " + said);
    check(v2 == o2, "C2 the CLI's REPLACE of the staged row did not land ('" + v2 + "')");
    check(a.find("lock") != std::string::npos || a.find("Lock") != std::string::npos,
          "C2 the CLI says the row is locked: " + one_line(a));
    check(v3 == "CLI three", "C2 the CLI writes another row beside the server transaction ('" + v3 + "')");
    check(c.find("lock") != std::string::npos && c.find("refused") + c.find("locked") + c.find("exists") != 3 * std::string::npos,
          "C2 LOCK TABLE is refused while a server writer is open: " + one_line(c));
    check(xr.ok(), "C2 X commits after the CLI: " + xr.message());
    check(w2 == "CLI after", "C2 after X commits, the CLI writes the row ('" + w2 + "')");
    (void)X.txn(xwp::Txn::AutocommitOn);
    (void)X.query(std::string("UPDATE ") + kTable + " SET " + kField + " = '" + o2 + "' WHERE " + kKey + " = " + k2);
    (void)X.query(std::string("UPDATE ") + kTable + " SET " + kField + " = '" + o3 + "' WHERE " + kKey + " = " + k3);
    X.bye();
    R.c.bye();
}

// Start the server again over the same copy (the identity store is made once
// per process, so this reuses the config and tokens start() wrote).
bool relaunch(const Scratch& s, const std::string& exe, sqldtest::Server& server, const std::string& tag) {
    check(server.start(exe, s.cfg, s.root / ("listener_" + tag + ".out")), "server process started (" + tag + ")");
    const bool up = sqldtest::listening(s.port);
    check(up, "server listens again (" + tag + ")");
    return up;
}

// Journal slot files (<dbf>.tbj2 .. .tbj64, and their .lock) in the copy.
std::vector<std::string> slot_files(const Scratch& s) {
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(s.dbf, ec)) {
        const std::string n = e.path().filename().string();
        const auto at = n.rfind(".tbj");
        if (at == std::string::npos) continue;
        std::size_t i = at + 4;
        if (i < n.size() && n[i] >= '0' && n[i] <= '9') out.push_back(n);
    }
    return out;
}

// C1 (record-level writers R3, DQ-0163): a writer's connection dies in the
// middle of its commit (decided, one record applied: crash point apply-1, the
// one the ODBC regression uses) while another writer holds a staged edit in
// its own journal slot. Proves: the other writer cannot commit over the
// unfinished journal; after a restart the crashed commit is replayed whole
// (never half), the dead writer's locks are reclaimed, and no slot is left.
// Needs a server built with -DDOTTALK_SQLD_TEST_HOOKS=ON (--crash-sqld).
void crash_scenario(const Scratch& s, const std::string& hooked, const std::string& exe) {
    sqldtest::Server server;
    set_env("X64BASE_ODBC_TEST_CRASH_AT", "apply-1");
    const bool up = relaunch(s, hooked, server, "crash");
    set_env("X64BASE_ODBC_TEST_CRASH_AT", "");
    if (!up) { server.stop(); return; }
    auto ok = [](const xwp::client::Result& r) { return r.ok() ? std::string() : r.message(); };
    auto key_text = [](const xwp::client::Result& r, std::size_t i) {
        return r.ok() && r.rows.size() > i
            ? trim(r.rows[i][0].text.empty() ? std::to_string(r.rows[i][0].i) : r.rows[i][0].text)
            : std::string();
    };
    std::string k5, k6, k7, o5, o6, o7, ycommit;
    {
        Reader R;
        std::string err;
        check(R.c.connect("127.0.0.1", s.port, "cascade", {{"blank_as_null", "1"}}, "crash-reader", err) &&
              R.c.auth("member.ai.wbclientb", token_of(s.token_b), err), "C1 reader connects: " + err);
        const auto keys = R.c.query(std::string("SELECT ") + kKey + " FROM " + kTable + " ORDER BY " + kKey, 6);
        k5 = key_text(keys, 3); k6 = key_text(keys, 4); k7 = key_text(keys, 5);
        check(!k5.empty() && !k6.empty() && !k7.empty(), "C1 reader finds rows 4 to 6");
        if (k7.empty()) { server.stop(); return; }
        o5 = R.value(k5, kField); o6 = R.value(k6, kField); o7 = R.value(k7, kField);

        xwp::client::Client X, Y;
        std::string e1, e2;
        const bool cx = X.connect("127.0.0.1", s.port, "cascade", {{"read_only", "0"}}, "crash-x", e1) &&
                        X.auth("member.ai.wbclienta", token_of(s.token_a), e1);
        const bool cy = Y.connect("127.0.0.1", s.port, "cascade", {{"read_only", "0"}}, "crash-y", e2) &&
                        Y.auth("member.ai.wbclientb", token_of(s.token_b), e2);
        check(cx && cy, "C1 two raw writers connect: " + e1 + e2);
        Step st("C1 X dies in the middle of its commit while Y holds a staged edit");
        std::string said;
        said += ok(X.txn(xwp::Txn::AutocommitOff));
        said += ok(Y.txn(xwp::Txn::AutocommitOff));
        said += ok(X.query(std::string("UPDATE ") + kTable + " SET " + kField + " = 'X crash' WHERE " + kKey +
                           " = " + k5 + " OR " + kKey + " = " + k6));
        said += ok(Y.query(std::string("UPDATE ") + kTable + " SET " + kField + " = 'Y after' WHERE " + kKey + " = " + k7));
        const auto slots_open = slot_files(s);
        const auto xr = X.txn(xwp::Txn::Commit);
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        const auto during = R.value(k5, kField) + " / " + R.value(k6, kField);
        const auto yr = Y.txn(xwp::Txn::Commit);
        ycommit = yr.ok() ? "ok" : yr.message();
        st.say((said.empty() ? std::string("staged") : said) + "; slot files while both open: " +
               std::to_string(slots_open.size()) + "; X commit: " + (xr.ok() ? "ok" : xr.message()) +
               "; reader after the crash: " + during + "; Y commit: " + ycommit);
        check(said.empty(), "C1 X and Y stage beside each other: " + said);
        check(!slots_open.empty(), "C1 the second writer has its own journal slot (.tbj<n>)");
        check(!xr.ok(), "C1 X's connection dies at the crash point (no answer to its commit)");
        check(!yr.ok() || (R.value(k5, kField) == "X crash" && R.value(k6, kField) == "X crash"),
              "C1 Y does not commit over X's unfinished journal (refused, or X's rows were recovered first)");
        check(yr.ok() || ycommit.find("next statement on the table replays it") != std::string::npos,
              "C1 the refusal says what to do next: " + ycommit);
        (void)Y.txn(xwp::Txn::Rollback);
        // DQ-0197: the SAME connection carries on. Its next statement on the
        // table replays X's commit first; no reconnect, no server restart.
        const auto live_read = Y.query(std::string("SELECT ") + kField + " FROM " + kTable + " WHERE " + kKey + " = " + k6);
        const auto live_write = Y.query(std::string("UPDATE ") + kTable + " SET " + kField + " = 'Y live' WHERE " + kKey + " = " + k7);
        const auto live5 = R.value(k5, kField), live6 = R.value(k6, kField);
        const auto live_left = slot_files(s);
        Step sl("C1 Y's next statements on the same connection");
        sl.say("read " + (live_read.ok() ? std::string("ok") : live_read.message()) + "; write " +
               (live_write.ok() ? std::string("ok") : live_write.message()) + "; rows now '" + live5 + "', '" + live6 +
               "'; slot files left: " + std::to_string(live_left.size()));
        check(live_read.ok() && live5 == "X crash" && live6 == "X crash",
              "C1 the live connection replays X's commit whole ('" + live5 + "', '" + live6 + "')");
        Y.bye();
        R.c.bye();
    }
    server.stop();

    // Restart with a normal server: the first read-write open replays X.
    if (!relaunch(s, exe, server, "after-crash")) { server.stop(); return; }
    {
        xwp::client::Client W;
        std::string e;
        check(W.connect("127.0.0.1", s.port, "cascade", {{"read_only", "0"}}, "after-crash-w", e) &&
              W.auth("member.ai.wbclienta", token_of(s.token_a), e), "C1 a writer connects after the restart: " + e);
        Reader R;
        std::string err;
        check(R.c.connect("127.0.0.1", s.port, "cascade", {{"blank_as_null", "1"}}, "after-crash-reader", err) &&
              R.c.auth("member.ai.wbclientb", token_of(s.token_b), err), "C1 reader connects after the restart: " + err);
        Step st("C1 after the restart");
        const auto first = W.query(std::string("SELECT COUNT(*) FROM ") + kTable);
        const auto v5 = R.value(k5, kField), v6 = R.value(k6, kField), v7 = R.value(k7, kField);
        const auto refused = W.query(std::string("UPDATE ") + kTable + " SET " + kField + " = '" + o5 + "' WHERE " + kKey + " = " + k5);
        const auto left = slot_files(s);
        st.say("first read-write read " + std::string(first.ok() ? "ok" : first.message()) + "; rows now '" + v5 +
               "', '" + v6 + "', '" + v7 + "'; next write " + (refused.ok() ? "ok" : refused.message()) +
               "; slot files left: " + std::to_string(left.size()));
        check(first.ok(), "C1 the first read-write read after the restart works: " + first.message());
        check(v5 == "X crash" && v6 == "X crash", "C1 X's decided commit is replayed whole, never half ('" + v5 + "', '" + v6 + "')");
        check(ycommit == "ok" ? v7 == "Y after" : v7 == o7, "C1 Y's row matches its commit answer ('" + v7 + "')");
        check(left.empty(), "C1 no journal slot is left after recovery (" + (left.empty() ? std::string() : left[0]) + ")");
        // Recovery writes rows without index maintenance and marks the LMDB
        // index (WM-14, the ODBC regression's lmdb.crash probes): the next
        // write is refused until BUILDLMDB. Same rule as one writer.
        check(!refused.ok() && refused.message().find("BUILDLMDB") != std::string::npos,
              "C1 the next write asks for BUILDLMDB (recovered rows skip index upkeep, WM-14): " + refused.message());
        W.bye();
        R.c.bye();
    }
    server.stop();
    {
        const fs::path script = s.db / "crash_rebuild.dts";
        {
            std::ofstream out(script);
            out << "SET PATH DBF " << s.dbf.string() << "\nSET PATH INDEXES " << s.dbf.string()
                << "\nSET PATH LMDB " << s.lmdb.string() << "\nUSE " << kTable << "\nBUILDLMDB YES QUIET\nCLOSE ALL\n";
        }
        const std::string cmd = "cd " +
#ifdef _WIN32
            std::string("/d ") +
#endif
            q(s.db) + " && " + q(fs::absolute(g_cli)) + " --script " + q(script) + " > " + q(s.db / "crash_rebuild.log") + " 2>&1";
        (void)std::system(cmd.c_str());
    }
    if (!relaunch(s, exe, server, "after-rebuild")) { server.stop(); return; }
    {
        xwp::client::Client W;
        std::string e;
        check(W.connect("127.0.0.1", s.port, "cascade", {{"read_only", "0"}}, "after-rebuild-w", e) &&
              W.auth("member.ai.wbclienta", token_of(s.token_a), e), "C1 a writer connects after BUILDLMDB: " + e);
        Step st("C1 after BUILDLMDB in the CLI");
        std::string said;
        for (const auto& [k, o] : {std::pair{k5, o5}, std::pair{k6, o6}, std::pair{k7, o7}}) {
            const auto r = W.query(std::string("UPDATE ") + kTable + " SET " + kField + " = '" + o + "' WHERE " + kKey + " = " + k);
            if (!r.ok()) said += r.message();
        }
        st.say(said.empty() ? "rows put back" : said);
        check(said.empty(), "C1 the dead writer's row locks are reclaimed: the rows are written again: " + said);
        W.bye();
    }
    server.stop();
}

// After the server: SEEK through the CDX tag + LMDB, in the CLI.
void seek_check(const Scratch& s, const fs::path& cli) {
    const fs::path script = s.db / "seek_check.dts";
    {
        std::ofstream out(script);
        out << "SET PATH DBF " << s.dbf.string() << "\nSET PATH INDEXES " << s.dbf.string()
            << "\nSET PATH LMDB " << s.lmdb.string() << "\nUSE " << kTable << "\nSET ORDER TO TAG CUSTOMER_C\n"
            << "? \"MARK_NEW\"\nSEEK \"M5C-IDX\"\n? \"MARK_DELETED\"\nSEEK \"M5C-NEW\"\n? \"MARK_END\"\nCLOSE ALL\n";
    }
    const fs::path log = s.db / "seek_check.log";
    const std::string cmd = "cd " +
#ifdef _WIN32
        std::string("/d ") +
#endif
        q(s.db) + " && " + q(cli) + " --script " + q(script) + " > " + q(log) + " 2>&1";
    (void)std::system(cmd.c_str());
    std::ifstream in(log);
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string out = ss.str();
    // What SEEK printed between the markers ("Found at N." / "Not found."); the
    // CLI has no IIF(), so the markers carry the order.
    auto between = [&](const std::string& a, const std::string& b) {
        const auto i = out.find(a), j = out.find(b);
        return i == std::string::npos || j == std::string::npos || j < i ? std::string() : out.substr(i, j - i);
    };
    const std::string fresh = between("MARK_NEW", "MARK_DELETED"), gone = between("MARK_DELETED", "MARK_END");
    const bool found_new = fresh.find("Found at") != std::string::npos;
    const bool found_gone = gone.find("Found at") != std::string::npos;
    std::cout << "STEP S7 CLI SEEK through tag CUSTOMER_C after the server's writes: "
              << (found_new ? "new code found" : "new code NOT found") << ", "
              << (found_gone ? "deleted row's code still found" : "deleted row's code not found") << "\n";
    check(found_new, "S7 SEEK finds the code the server wrote (index kept current; see " + log.string() + ")");
    check(!found_gone && gone.find("Not found") != std::string::npos,
          "S7 SEEK does not find the row the server deleted");
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cout << "usage: uidef_two_client_test <x64base_sqld> <dottalkpp> [--source <bundle>] [--keep] [--serve <seconds>] [--row-locks [--crash-sqld <hooked x64base_sqld>]]\n";
        return 2;
    }
    xwp::net::Startup wsa;
    const std::string exe = argv[1];
    const fs::path cli = fs::absolute(argv[2]);
    g_cli = cli;
    fs::path source;
#ifdef DOTTALK_SOURCE_ROOT
    source = fs::path(DOTTALK_SOURCE_ROOT) / "dottalkpp" / "data" / "systems" / "cascade_erp";
#endif
    bool keep = false;
    int serve = 0;
    std::string crash_exe;   // --crash-sqld: a server built with DOTTALK_SQLD_TEST_HOOKS (R3)
    for (int i = 3; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--source" && i + 1 < argc) source = argv[++i];
        else if (a == "--keep") keep = true;
        else if (a == "--serve" && i + 1 < argc) serve = std::atoi(argv[++i]);
        else if (a == "--row-locks") g_row_locks = true;
        else if (a == "--crash-sqld" && i + 1 < argc) crash_exe = argv[++i];
    }
    if (g_row_locks) {
        // The server is a child process: it inherits this.
#ifdef _WIN32
        _putenv_s("DOTTALK_ROW_WRITE_LOCKS", "1");
#else
        setenv("DOTTALK_ROW_WRITE_LOCKS", "1", 1);
#endif
        // S10 escalates at 3 rows; every other scenario stages 1 or 2 rows
        // per table, so it keeps its row locks.
        set_env("DOTTALK_ROW_LOCK_ESCALATE", "3");
        std::cout << "MODE record-level writers (DOTTALK_ROW_WRITE_LOCKS=1, DOTTALK_ROW_LOCK_ESCALATE=3)\n";
    } else {
        // Record-level writers are the default since R4: the table-level
        // scenarios ask for the table-level rule explicitly.
#ifdef _WIN32
        _putenv_s("DOTTALK_ROW_WRITE_LOCKS", "0");
#else
        setenv("DOTTALK_ROW_WRITE_LOCKS", "0", 1);
#endif
        std::cout << "MODE table-level writers (DOTTALK_ROW_WRITE_LOCKS=0)\n";
    }
    if (source.empty() || !fs::is_directory(source / "dbf")) {
        std::cout << "FAIL no bundle with a dbf/ folder at '" << source.string() << "'\n";
        return 1;
    }
    if (!fs::exists(cli)) {
        std::cout << "FAIL no dottalkpp at '" << cli.string() << "'\n";
        return 1;
    }

    Scratch s;
    std::error_code ec;
    // --serve skips the scenarios: the identity store is made once per process,
    // so one run serves one copy (measured: a second bootstrap is refused).
    if (serve == 0 && (check(make_copy(source, cli, s, "test"), "LMDB indexes built in the copy"), g_fail == 0)) {
        sqldtest::Server server;
        if (start(s, exe, server)) {
            scenarios(s);
            if (g_row_locks) cli_clash(s);
        }
        server.stop();
        seek_check(s, cli);
        if (!crash_exe.empty() && g_row_locks) crash_scenario(s, crash_exe, exe);
    }
    if (!s.root.empty()) {
        if (keep) std::cout << "kept " << s.root.string() << "\n";
        else fs::remove_all(s.root, ec);
    }

    if (serve > 0) {
        // A fresh copy for the person to try two apps on by hand.
        Scratch h;
        sqldtest::Server server;
        if (make_copy(source, cli, h, "serve") && start(h, exe, server)) {
            const std::string where = "127.0.0.1:" + std::to_string(h.port) + "/cascade";
            std::cout << "serving for " << serve << " s\n"
                      << "UIDEF_SERVER=" << where << "\n"
                      << "MEMBER_A=member.ai.wbclienta\nTOKEN_FILE_A=" << h.token_a.string() << "\n"
                      << "MEMBER_B=member.ai.wbclientb\nTOKEN_FILE_B=" << h.token_b.string() << "\n"
                      << "SERVER_LOG=" << (h.root / "sqld.log").string() << "\n"
                      << "STOP_FILE=" << (h.root / "stop").string() << "\n"
                      << std::flush;
            for (int i = 0; i < serve * 10 && !fs::exists(h.root / "stop"); ++i)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        server.stop();
        if (keep) std::cout << "kept " << h.root.string() << "\n";
        else fs::remove_all(h.root, ec);
    }
    std::cout << (g_fail ? "FAIL" : "PASS") << " two clients over one server (" << g_pass << " passed, " << g_fail
              << " failed, " << g_findings << " finding(s))\n";
    return g_fail ? 1 : 0;
}
