// @dottalk.file v1
// subsystem: sqld
// layer: test
// owns: a scratch read-only x64base_sqld for a test in another language (its own identity catalog, port and token)
// project: project.x64base.jdbc
// lane: AIF-196
// owner: member.derald
// status: experimental
// invoked_by: tools/jdbc/compare/jdbc_compare.py (REGRESSION RUN JDBC_COMPARE)
//
//   sqld_test_host <x64base_sqld> <scratch folder> <name>=<table folder> [...]
//
// Creates <scratch folder>/data with a new identity catalog and one member that
// holds data.sql.read, starts the server on a free loopback port, writes
// <scratch folder>/token and then <scratch folder>/port, and waits. It stops the
// server and exits when its standard input closes, so a parent that dies leaves
// no server behind. The house identity catalog, sqld.json and port 8766 are
// never opened. The token is good for this scratch catalog only.
#include <cctype>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include "common/path_state.hpp"
#include "identity/identity_admin.hpp"
#include "identity/identity_bootstrap.hpp"
#include "sqld_test_server.hpp"

namespace fs = std::filesystem;

namespace {
constexpr const char* kMember = "member.ai.sqldtest";

int fail(const std::string& what) { std::cerr << "sqld_test_host: " << what << "\n"; return 2; }
std::string js(const fs::path& p) { return "\"" + fs::absolute(p).generic_string() + "\""; }

int run(int argc, char** argv) {
    if (argc < 4) return fail("usage: sqld_test_host <x64base_sqld> <scratch folder> <name>=<table folder> [...]");
    xwp::net::Startup wsa;   // for the whole run; see sqld_smoke.cpp
    const fs::path root = fs::absolute(argv[2]);
    if (fs::exists(root / "data")) return fail("the scratch folder already holds a catalog: " + root.string());
    fs::create_directories(root / "data");

    std::string databases;
    for (int i = 3; i < argc; ++i) {
        const std::string a = argv[i];
        const auto eq = a.find('=');
        if (eq == std::string::npos || eq == 0) return fail("not <name>=<folder>: " + a);
        const std::string name = a.substr(0, eq);
        for (const unsigned char c : name) if (!std::isalnum(c) && c != '_') return fail("database name: " + name);
        const fs::path folder = a.substr(eq + 1);
        if (!fs::is_directory(folder)) return fail("no such folder: " + folder.string());
        databases += (databases.empty() ? "" : ", ") + ("\"" + name + "\": ") + js(folder);
    }

    using namespace dottalk::identity;
    dottalk::paths::set_slot(dottalk::paths::Slot::DATA, root / "data");
    (void)identity_store();
    std::string token;
    if (!login("member.derald", "", LoginChannel::Console).ok) return fail("scratch owner login");
    if (!admit_member(kMember, MemberKind::AI, RoleId{5}).ok) return fail("scratch member");
    if (!issue_token(kMember, token).ok || token.empty()) return fail("scratch token");
    if (const auto g = grant_permission_to(kMember, "data.sql.read", 24); !g.ok) return fail("grant: " + g.message);
    logout();

    const std::uint16_t port = sqldtest::free_port();
    const fs::path config = root / "sqld.json";
    {
        std::ofstream out(config);
        out << "{\n  \"listen\": { \"host\": \"127.0.0.1\", \"port\": " << port << " },\n"
            << "  \"limits\": { \"max_connections\": 8, \"idle_timeout_s\": 600, \"statement_timeout_s\": 120 },\n"
            << "  \"databases\": { " << databases << " },\n  \"access\": \"read_only\",\n"
            << "  \"data_root\": " << js(root / "data") << ",\n  \"log\": " << js(root / "sqld.log") << "\n}\n";
        if (!out) return fail("cannot write " + config.string());
    }
    sqldtest::Server server;
    if (!server.start(argv[1], config, root / "listener.out")) return fail("the server did not start");
    if (!sqldtest::listening(port)) { server.stop(); return fail("the server does not listen; see " + (root / "sqld.log").string()); }
    std::ofstream(root / "token", std::ios::binary) << token;
    std::ofstream(root / "port.partial") << port;
    fs::rename(root / "port.partial", root / "port");   // last, so a port on disk means ready
    std::cout << "ready 127.0.0.1:" << port << " " << kMember << std::endl;

    std::string line;
    while (std::getline(std::cin, line)) {}
    server.stop();
    std::cout << "stopped" << std::endl;
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    try { return run(argc, argv); }
    catch (const std::exception& e) { return fail(e.what()); }
}
