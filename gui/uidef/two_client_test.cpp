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
// uidef_two_client_test <x64base_sqld> <dottalkpp> [--source <bundle>] [--keep] [--serve <seconds>]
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
// 4. Scenarios S1..S7 print "STEP <name> <ms> ms: <what happened>". Checks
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
    (void)identity_store();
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
    // The first customer by key is the row both apps work on.
    const auto first = R.c.query(std::string("SELECT ") + kKey + " FROM " + kTable + " ORDER BY " + kKey, 1);
    check(first.ok() && !first.rows.empty(), "reader finds the first customer");
    if (!first.ok() || first.rows.empty()) return;
    const std::string K = trim(first.rows[0][0].text.empty() ? std::to_string(first.rows[0][0].i) : first.rows[0][0].text);
    const std::string original = R.value(K, kField);
    std::cout << "row " << kKey << " = " << K << ", " << kField << " = '" << original << "'\n";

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
        } else {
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
                check(b == "Nothing is staged.", "S2c Commit edits then has nothing to commit: " + b);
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
    B.p->close_all();
    R.c.bye();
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
        std::cout << "usage: uidef_two_client_test <x64base_sqld> <dottalkpp> [--source <bundle>] [--keep] [--serve <seconds>]\n";
        return 2;
    }
    xwp::net::Startup wsa;
    const std::string exe = argv[1];
    const fs::path cli = fs::absolute(argv[2]);
    fs::path source;
#ifdef DOTTALK_SOURCE_ROOT
    source = fs::path(DOTTALK_SOURCE_ROOT) / "dottalkpp" / "data" / "systems" / "cascade_erp";
#endif
    bool keep = false;
    int serve = 0;
    for (int i = 3; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--source" && i + 1 < argc) source = argv[++i];
        else if (a == "--keep") keep = true;
        else if (a == "--serve" && i + 1 < argc) serve = std::atoi(argv[++i]);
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
        if (start(s, exe, server)) scenarios(s);
        server.stop();
        seek_check(s, cli);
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
