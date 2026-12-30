// @dottalk.file v1
// subsystem: sqld
// layer: test
// owns: a scratch x64base_sqld for a test in another language (its own identity catalog, port, tokens and, with --write, tables)
// project: project.x64base.jdbc
// lane: AIF-196
// owner: member.derald
// status: experimental
// invoked_by: tools/jdbc/compare/jdbc_compare.py (REGRESSION RUN JDBC_COMPARE); the JDBC driver's write tests; gui/web/test/live.test.js
//
//   sqld_test_host [--write] <x64base_sqld> <scratch folder> <name>=<table folder> [...]
//   sqld_test_host --self-test <x64base_sqld>
//
// Creates <scratch folder>/data with a new identity catalog, starts the server on
// a free loopback port, writes the token files and then <scratch folder>/port, and
// waits. It stops the server and exits when its standard input closes, so a parent
// that dies leaves no server behind. The house identity catalog, sqld.json and port
// 8766 are never opened. A token is good for this scratch catalog only.
//
//   token          member.ai.sqldtest: data.sql.read, and data.sql.write with --write
//   token.reader   member.ai.sqldreader, with --write only: data.sql.read, so a write is 42501
//   token.writer   member.ai.sqldwriter, with a :write database only: data.sql.read and data.sql.write
//   token.limited  member.ai.sqldlimited: data.sql.read, held by member_limits to 2 seconds and 128 MB
//
// Without --write the folders are served as they are, read-only. With --write the
// server never sees them: each is copied to <scratch folder>/db/<name>/dbf and the copy
// is served read_write. A folder named "dbf" brings its "meta" sibling along, where a
// bundle such as cascade_erp keeps its foreign keys. Index files outside the
// folder are not copied: a write would need their LMDB environments too.
//
// <name>:write=<folder>, without --write, serves that folder itself read_write: the caller
// made it for the test, and may put another one in its place while no connection is open.
//
// With --write, a line "reset" on standard input puts every copy back as it was and
// answers "reset ok" or "reset failed: <why>" on standard output. Close every
// connection first: the server opens the files per connection.
#include <cctype>
#include <chrono>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "common/path_state.hpp"
#include "identity/identity_admin.hpp"
#include "identity/identity_bootstrap.hpp"
#include "sqld_test_server.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "xwp/xwp_client.hpp"

namespace fs = std::filesystem;

namespace {
constexpr const char* kMember = "member.ai.sqldtest";
constexpr const char* kReader = "member.ai.sqldreader";
constexpr const char* kWriter = "member.ai.sqldwriter";
constexpr const char* kLimited = "member.ai.sqldlimited";

std::string js(const fs::path& p) { return "\"" + fs::absolute(p).generic_string() + "\""; }

bool inside(const fs::path& child, const fs::path& parent) {
    const auto c = fs::weakly_canonical(child), p = fs::weakly_canonical(parent);
    for (auto at = c;; at = at.parent_path()) {
        if (at == p) return true;
        if (at == at.parent_path()) return false;
    }
}

class Host {
public:
    ~Host() { stop(); }
    std::uint16_t port = 0;
    std::map<std::string, fs::path> served;   // database name -> the folder the server opens

    void start(const std::string& exe, const fs::path& scratch, const std::vector<std::string>& databases, bool write) {
        root_ = fs::absolute(scratch);
        if (fs::exists(root_ / "data")) throw std::runtime_error("the scratch folder already holds a catalog: " + root_.string());
        for (const auto& a : databases) {
            const auto eq = a.find('=');
            if (eq == std::string::npos || eq == 0) throw std::runtime_error("not <name>=<folder>: " + a);
            std::string name = a.substr(0, eq);
            constexpr std::string_view kInPlace = ":write";
            if (!write && name.size() > kInPlace.size() && name.ends_with(kInPlace)) {
                name.resize(name.size() - kInPlace.size());
                in_place_.insert(name);
            }
            for (const unsigned char c : name) if (!std::isalnum(c) && c != '_') throw std::runtime_error("database name: " + name);
            const fs::path folder = fs::absolute(a.substr(eq + 1));
            if (!fs::is_directory(folder)) throw std::runtime_error("no such folder: " + folder.string());
            if (write && (inside(root_, folder) || inside(folder, root_)))
                throw std::runtime_error("keep the scratch folder and the tables apart: " + folder.string());
            if (!served.emplace(name, write ? root_ / "db" / name / "dbf" : folder).second)
                throw std::runtime_error("database named twice: " + name);
            if (write) copy_database(folder, root_ / "kept" / name);
        }
        fs::create_directories(root_ / "data");
        if (write) restore();
        make_catalog(write);

        port = sqldtest::free_port();
        const fs::path config = root_ / "sqld.json";
        {
            std::ofstream out(config);
            out << "{\n  \"listen\": { \"host\": \"127.0.0.1\", \"port\": " << port << " },\n"
                << "  \"limits\": { \"max_connections\": 16, \"idle_timeout_s\": 600, \"statement_timeout_s\": 120 },\n"
                << "  \"member_limits\": { \"" << kLimited << "\": { \"statement_timeout_s\": 2, \"memory_mb\": 128 } },\n  \"databases\": {";
            const char* comma = " ";
            for (const auto& [name, folder] : served) {
                out << comma << "\"" << name << "\": { \"path\": " << js(folder);
                if (in_place_.count(name)) out << ", \"access\": \"read_write\"";
                if (write) out << ", \"access\": \"read_write\", \"lmdb\": " << js(root_ / "db" / name / "lmdb");
                out << " }";
                comma = ", ";
            }
            out << " },\n  \"access\": \"read_only\",\n"
                << "  \"data_root\": " << js(root_ / "data") << ",\n  \"log\": " << js(root_ / "sqld.log") << "\n}\n";
            if (!out) throw std::runtime_error("cannot write " + config.string());
        }
        if (!server_.start(exe, config, root_ / "listener.out")) throw std::runtime_error("the server did not start");
        up_ = true;
        if (!sqldtest::listening(port)) throw std::runtime_error("the server does not listen; see " + (root_ / "sqld.log").string());
        std::ofstream(root_ / "port.partial") << port;
        fs::rename(root_ / "port.partial", root_ / "port");   // last, so a port on disk means ready
    }

    void stop() { if (up_) { up_ = false; server_.stop(); } }

    // Every writable copy as it was at the start. Windows refuses to remove a file the
    // last connection's process still holds, so a refusal is tried again for 10 seconds.
    void restore() {
        for (int i = 0;; ++i) {
            try {
                fs::remove_all(root_ / "db");
                for (const auto& kept : fs::directory_iterator(root_ / "kept")) {
                    fs::create_directories(root_ / "db" / kept.path().filename() / "lmdb");
                    fs::copy(kept.path(), root_ / "db" / kept.path().filename(),
                             fs::copy_options::recursive | fs::copy_options::overwrite_existing);
                }
                return;
            } catch (const fs::filesystem_error&) {
                if (i == 100) throw;
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        }
    }

private:
    fs::path root_;
    sqldtest::Server server_;
    bool up_ = false;
    std::set<std::string> in_place_;   // <name>:write

    static void copy_database(const fs::path& folder, const fs::path& to) {
        fs::create_directories(to);
        fs::copy(folder, to / "dbf", fs::copy_options::recursive);
        const fs::path meta = folder.parent_path() / "meta";
        if (folder.filename() == "dbf" && fs::is_directory(meta)) fs::copy(meta, to / "meta", fs::copy_options::recursive);
    }

    void make_catalog(bool write) {
        using namespace dottalk::identity;
        dottalk::paths::set_slot(dottalk::paths::Slot::DATA, root_ / "data");
        std::string init_err;
        if (!init_identity_store(init_err)) throw std::runtime_error("scratch member list: " + init_err);
        if (!login("member.derald", "", LoginChannel::Console).ok) throw std::runtime_error("scratch owner login");
        const auto member = [&](const char* key, const char* file, bool writes) {
            std::string token;
            if (!admit_member(key, MemberKind::AI, RoleId{5}).ok) throw std::runtime_error("scratch member");
            if (!issue_token(key, token).ok || token.empty()) throw std::runtime_error("scratch token");
            for (const char* permission : {"data.sql.read", "data.sql.write"}) {
                if (!writes && std::string(permission) == "data.sql.write") continue;
                if (const auto g = grant_permission_to(key, permission, 24); !g.ok) throw std::runtime_error("grant: " + g.message);
            }
            std::ofstream(root_ / file, std::ios::binary) << token;
        };
        member(kMember, "token", write);
        if (write) member(kReader, "token.reader", false);
        if (!in_place_.empty()) member(kWriter, "token.writer", true);
        member(kLimited, "token.limited", false);
        logout();
    }
};

// ---- self test: the promises above, checked through a real connection ---------
int g_failed = 0, g_checks = 0;
void check(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) ++g_failed;
    std::cout << (ok ? "PASS " : "FAIL ") << what << "\n";
}

std::map<std::string, std::string> contents(const fs::path& dir) {
    std::map<std::string, std::string> out;
    for (const auto& e : fs::recursive_directory_iterator(dir)) {
        if (!e.is_regular_file()) continue;
        std::ifstream f(e.path(), std::ios::binary);
        out[fs::relative(e.path(), dir).generic_string()] = std::string(std::istreambuf_iterator<char>(f), {});
    }
    return out;
}

std::string read_token(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}

int self_test(const std::string& exe) {
    std::random_device rd;
    const fs::path top = fs::temp_directory_path() / ("sqld_test_host_" + std::to_string(rd()) + std::to_string(rd()));
    const fs::path tables = top / "bundle" / "dbf";
    fs::create_directories(tables);
    fs::create_directories(top / "bundle" / "meta");
    std::ofstream(top / "bundle" / "meta" / "part.ddl.json") << "{}\n";
    {
        const std::string path = (tables / "part.dbf").string();
        std::string err;
        if (!xbase::dbf_create::create_dbf(path, {{"NAME", 'C', 12, 0}, {"ID", 'N', 6, 0}}, xbase::dbf_create::Flavor::X64, err))
            throw std::runtime_error("create: " + err);
        xbase::DbArea a;
        a.open(path);
        for (const char* row : {"bolt", "nut"})
            if (!a.appendBlank() || !a.set(1, row) || !a.set(2, std::to_string(a.recno())) || !a.writeCurrent()) throw std::runtime_error("write a row");
        if (!a.setFieldPrimaryDurable(2, true, &err)) throw std::runtime_error("primary: " + err);
        a.close();
    }
    const auto before = contents(top / "bundle");
    const std::string db = "parts=" + tables.string();
    using xwp::client::Client;
    const auto connect = [](Client& c, const Host& h, const fs::path& token, const char* member, const char* read_only) {
        std::string err;
        const bool ok = c.connect("127.0.0.1", h.port, "parts", {{"read_only", read_only}}, "test host", err) && c.auth(member, read_token(token), err);
        if (!ok) std::cout << "  " << err << "\n";
        return ok;
    };
    const auto rows = [](Client& c) { return c.query("SELECT ID FROM part").rows.size(); };
    {
        Host h;
        h.start(exe, top / "w", {db}, true);
        check(fs::exists(top / "w" / "db" / "parts" / "meta" / "part.ddl.json"), "a bundle's meta folder is copied beside dbf");
        {
            Client c;
            check(connect(c, h, top / "w" / "token", kMember, "0"), "the writer connects with read_only=0");
            const auto ins = c.query("INSERT INTO part (NAME) VALUES ('washer')");
            check(ins.ok() && ins.affected == 1 && ins.rows.size() == 1 && ins.rows[0].size() == 1 && ins.rows[0][0].i == 3,
                  "INSERT writes one row and answers its key " + ins.message());
            check(c.txn(xwp::Txn::AutocommitOff).ok() && c.query("DELETE FROM part WHERE ID = 1").in_transaction, "a transaction opens");
            Client other;
            check(connect(other, h, top / "w" / "token", kMember, "1") && rows(other) == 3, "another connection still sees three rows");
            check(c.txn(xwp::Txn::Rollback).ok() && rows(c) == 3, "ROLLBACK keeps the row");
            const auto refused = other.query("DELETE FROM part WHERE ID = 1");
            check(refused.error && refused.error->state == "25006", "a read-only connection is refused, 25006");
            Client reader;
            check(connect(reader, h, top / "w" / "token.reader", kReader, "0"), "the reader connects");
            const auto denied = reader.query("DELETE FROM part WHERE ID = 1");
            check(denied.error && denied.error->state == "42501", "a member without data.sql.write is refused, 42501");
            c.bye(); other.bye(); reader.bye();
        }
        h.restore();
        Client again;
        check(connect(again, h, top / "w" / "token", kMember, "0") && rows(again) == 2, "reset puts the two rows back");
        const auto ins = again.query("INSERT INTO part (NAME) VALUES ('gear')");
        check(ins.ok() && ins.rows.size() == 1 && ins.rows[0][0].i == 3, "after a reset the next key is 3 again " + ins.message());
        again.bye();
    }
    check(contents(top / "bundle") == before, "the source tables are byte for byte as they were");
    // One catalog per process, so the read-only mode is left to REGRESSION RUN JDBC_COMPARE.
    const auto refuses = [&](const fs::path& scratch, const std::string& what) {
        try { Host h; h.start(exe, scratch, {db}, true); check(false, what); }
        catch (const std::exception&) { check(true, what); }
    };
    refuses(tables / "scratch", "a scratch folder inside the tables is refused");
    refuses(top / "bundle", "a scratch folder around the tables is refused");
    check(contents(top / "bundle") == before, "and the refusals wrote nothing");
    std::cout << "sqld_test_host self-test: " << (g_checks - g_failed) << "/" << g_checks << (g_failed ? " FAIL" : " PASS") << "\n";
    std::error_code ec;
    if (!g_failed) fs::remove_all(top, ec); else std::cout << "kept " << top.string() << "\n";
    return g_failed ? 1 : 0;
}

int run(std::vector<std::string> args) {
    xwp::net::Startup wsa;   // for the whole run; see sqld_smoke.cpp
    if (args.size() == 2 && args[0] == "--self-test") return self_test(args[1]);
    const bool write = !args.empty() && args[0] == "--write";
    if (write) args.erase(args.begin());
    if (args.size() < 3) throw std::runtime_error("usage: sqld_test_host [--write] <x64base_sqld> <scratch folder> <name>[:write]=<table folder> [...]");
    Host host;
    host.start(args[0], args[1], {args.begin() + 2, args.end()}, write);
    std::cout << "ready 127.0.0.1:" << host.port << " " << kMember << (write ? " read_write" : "") << std::endl;

    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line != "reset") continue;
        try {
            if (!write) throw std::runtime_error("the server is read-only");
            host.restore();
            std::cout << "reset ok" << std::endl;
        } catch (const std::exception& e) { std::cout << "reset failed: " << e.what() << std::endl; }
    }
    host.stop();
    std::cout << "stopped" << std::endl;
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    try { return run({argv + 1, argv + argc}); }
    catch (const std::exception& e) { std::cerr << "sqld_test_host: " << e.what() << "\n"; return 2; }
}
