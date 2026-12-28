// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: proof that the Metadata page's server source matches DESCRIBE DATABASE over the same folder (metadata viewer M5b, DQ-0095)
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: candidate
//
// uidef_metadata_server_test <x64base_sqld> [--source <bundle>] [--keep] [--serve <seconds>]
//
// 1. Copies a database bundle (default: the Cascade x64 copy,
//    dottalkpp/data/systems/cascade_erp: dbf/, indexes/, meta/) into a scratch
//    folder, so nothing in the tree is opened by the server.
// 2. Builds a throwaway identity catalog there (the owner's first-run console
//    login admits member.ai.wbmeta with data.sql.read and a token), writes a
//    scratch sqld.json on a free loopback port and starts the server read-only.
// 3. Reads the model through inspect_metadata_server (META 1, 3, 4, 6, 7 and a
//    row count per table), and the same bundle in-process through DESCRIBE
//    DATABASE AS JSON (cli::describedb), then compares table by table: fields
//    (name, type, length, decimals), primary key, stored captions, index tags
//    (name, field, unique), relations (parent, column pairs) and row counts.
//    Any difference is a FAIL line.
// 4. --serve N keeps the server up N seconds (or until STOP_FILE appears) after the check and prints the
//    UIDEF_SERVER* settings, so the Workbench (and a second client) can be
//    pointed at it (M5b screens, M5c two-client test). --keep leaves the
//    scratch folder. Exit 0 = PASS.
#include "workbench_metadata_server.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <string>

#include <nlohmann/json.hpp>

#include "cli/describe_database.hpp"
#include "common/path_state.hpp"
#include "identity/identity_admin.hpp"
#include "identity/identity_bootstrap.hpp"
#include "../../src/tools/sqld_test_server.hpp"

namespace fs = std::filesystem;
namespace wb = dottalk::workbench;

namespace {
int g_fail = 0, g_pass = 0;
void check(bool ok, const std::string& what) {
    if (ok) { ++g_pass; return; }
    ++g_fail;
    std::cout << "FAIL " << what << "\n";
}
std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
std::string text(const nlohmann::ordered_json& j) {
    if (j.is_string()) return j.get<std::string>();
    if (j.is_null()) return {};
    if (j.is_boolean()) return j.get<bool>() ? "T" : "F";
    return j.dump();
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cout << "usage: uidef_metadata_server_test <x64base_sqld> [--source <bundle>] [--keep] [--serve <seconds>]\n";
        return 2;
    }
    xwp::net::Startup wsa;   // for the whole run (sqld_smoke: a scoped Startup broke later connects on Windows)
    const std::string exe = argv[1];
    fs::path source;
#ifdef DOTTALK_SOURCE_ROOT
    source = fs::path(DOTTALK_SOURCE_ROOT) / "dottalkpp" / "data" / "systems" / "cascade_erp";
#endif
    bool keep = false;
    int serve = 0;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--source" && i + 1 < argc) source = argv[++i];
        else if (a == "--keep") keep = true;
        else if (a == "--serve" && i + 1 < argc) serve = std::atoi(argv[++i]);
    }
    if (source.empty() || !fs::is_directory(source / "dbf")) {
        std::cout << "FAIL no bundle with a dbf/ folder at '" << source.string() << "'\n";
        return 1;
    }

    std::random_device rd;
    const fs::path root = fs::temp_directory_path() / ("wbmeta_server_" + std::to_string(rd()) + std::to_string(rd()));
    std::error_code ec;
    fs::create_directories(root / "data", ec);
    fs::create_directories(root / "db", ec);
    for (const char* sub : {"dbf", "indexes", "meta", "schemas", "display"})
        if (fs::is_directory(source / sub)) fs::copy(source / sub, root / "db" / sub, fs::copy_options::recursive, ec);
    check(!ec, "copy the bundle into the scratch folder: " + ec.message());

    // Identity, as sqld_smoke builds it: the owner's first-run console login
    // admits one AI member with data.sql.read and gives it a token.
    using namespace dottalk::identity;
    dottalk::paths::set_slot(dottalk::paths::Slot::DATA, root / "data");
    std::string init_err;
    check(init_identity_store(init_err), "create the scratch member list: " + init_err);
    std::string token;
    check(login("member.derald", "", LoginChannel::Console).ok, "owner first-run login");
    check(admit_member("member.ai.wbmeta", MemberKind::AI, RoleId{5}).ok, "admit member.ai.wbmeta");
    check(issue_token("member.ai.wbmeta", token).ok && !token.empty(), "token for member.ai.wbmeta");
    check(grant_permission_to("member.ai.wbmeta", "data.sql.read", 24).ok, "grant data.sql.read");
    logout();
    const fs::path token_file = root / "wbmeta.token";
    { std::ofstream out(token_file, std::ios::binary); out << token << "\n"; }

    const std::uint16_t port = sqldtest::free_port();
    const fs::path cfg = root / "sqld.json";
    {
        std::ofstream out(cfg);
        auto js = [](const fs::path& p) { return "\"" + p.generic_string() + "\""; };
        out << "{\n  // scratch config written by uidef_metadata_server_test\n"
            << "  \"listen\": { \"host\": \"127.0.0.1\", \"port\": " << port << " },\n"
            << "  \"limits\": { \"max_connections\": 8, \"idle_timeout_s\": 600, \"statement_timeout_s\": 30 },\n"
            << "  \"databases\": { \"cascade\": " << js(root / "db" / "dbf") << " },\n"
            << "  \"access\": \"read_only\",\n"
            << "  \"data_root\": " << js(root / "data") << ",\n"
            << "  \"log\": " << js(root / "sqld.log") << "\n}\n";
    }
    sqldtest::Server server;
    check(server.start(exe, cfg, root / "listener.out"), "server process started");
    const bool up = sqldtest::listening(port);
    check(up, "server listens on 127.0.0.1:" + std::to_string(port));

    if (up) {
        wb::ServerSpec spec;
        std::string err;
        check(wb::parse_server_spec("127.0.0.1:" + std::to_string(port) + "/cascade", spec, err), "parse the server spec: " + err);
        spec.member = "member.ai.wbmeta";
        spec.token_file = token_file.string();
        const auto m = wb::inspect_metadata_server(spec);
        check(m.ok(), "model over the server: " + m.error);

        nlohmann::ordered_json doc;
        check(cli::describedb::describe_database((root / "db").string(), doc, err), "DESCRIBE DATABASE over the copy: " + err);

        std::size_t tables = 0, fields = 0, tags = 0, rels = 0, captions = 0;
        if (m.ok() && doc.contains("tables")) {
            std::map<std::string, const wb::MetaTable*> by;
            for (const auto& t : m.tables) by[upper(t.name)] = &t;
            check(m.families.size() == 1 && by.size() == doc["tables"].size(),
                  "server lists " + std::to_string(by.size()) + " tables, DESCRIBE DATABASE " +
                      std::to_string(doc["tables"].size()));
            for (const auto& t : doc["tables"]) {
                const std::string name = t["name"].get<std::string>();
                const auto it = by.find(upper(name));
                if (it == by.end()) { check(false, name + ": not listed by the server"); continue; }
                const wb::MetaTable& s = *it->second;
                ++tables;
                // Fields.
                const auto& fs_ = t["fields"];
                check(fs_.size() == s.fields.size(), name + ": " + std::to_string(fs_.size()) + " fields here, " +
                                                         std::to_string(s.fields.size()) + " over the server");
                for (std::size_t k = 0; k < fs_.size() && k < s.fields.size(); ++k) {
                    const auto& a = fs_[k];
                    const auto& b = s.fields[k];
                    const std::string want = text(a["name"]) + " " + text(a["type"]) + "(" + text(a["length"]) + "," + text(a["decimals"]) + ")";
                    const std::string got = b.name + " " + b.type + "(" + b.width + "," + b.decimals + ")";
                    check(want == got, name + " field " + std::to_string(k + 1) + ": " + want + " here, " + got + " over the server");
                    if (a["caption"]["prov"] == "stored") {
                        ++captions;
                        check(text(a["caption"]["value"]) == b.caption, name + "." + b.name + " stored caption '" +
                                                                         text(a["caption"]["value"]) + "' vs '" + b.caption + "'");
                    }
                    ++fields;
                }
                // Primary key.
                std::string pk;
                for (const auto& p : t["primary_key"]) pk += (pk.empty() ? "" : ",") + text(p);
                check(pk == s.primary_key, name + ": primary key '" + pk + "' here, '" + s.primary_key + "' over the server");
                // Index tags.
                std::set<std::string> ta, tb;
                for (const auto& c : t["indexes"])
                    for (const auto& g : c["tags"])
                        ta.insert(text(g["name"]) + " on " + text(g["field"]) + (g["unique"].get<bool>() ? " unique" : ""));
                for (const auto& g : s.tags) tb.insert(g.name + " on " + g.on + (g.unique == "T" ? " unique" : ""));
                check(ta == tb, name + ": " + std::to_string(ta.size()) + " tags here, " + std::to_string(tb.size()) +
                                    " over the server, or they differ");
                tags += tb.size();
                // Relations (column pairs, parent as DESCRIBE wrote it vs resolved).
                std::multiset<std::string> ra, rb;
                for (const auto& r : t["relations"]["items"]) {
                    std::string pairs;
                    for (const auto& p : r["on"]) pairs += text(p["child"]) + "=" + text(p["parent"]) + ";";
                    ra.insert(pairs);
                }
                for (const auto& d : s.declared) {
                    std::string pairs;
                    for (const auto& [cc, pc] : d.on) pairs += cc + "=" + pc + ";";
                    rb.insert(pairs);
                    check(d.missing.empty(), name + ": relation to '" + d.parent + "' did not resolve to a listed table");
                }
                check(ra == rb, name + ": " + std::to_string(ra.size()) + " relations here, " + std::to_string(rb.size()) +
                                    " over the server, or their columns differ");
                rels += rb.size();
                // Rows.
                check(text(t["records"]) == s.rows, name + ": " + text(t["records"]) + " records here, " + s.rows + " over the server");
            }
        }
        std::cout << "server_model tables=" << tables << " fields=" << fields << " stored_captions=" << captions
                  << " tags=" << tags << " relations=" << rels << " diagnostics=" << m.diagnostics.size() << "\n";
        if (serve > 0) {
            std::cout << "serving for " << serve << " s\n"
                      << "UIDEF_SERVER=127.0.0.1:" << port << "/cascade\n"
                      << "UIDEF_SERVER_MEMBER=member.ai.wbmeta\n"
                      << "UIDEF_SERVER_TOKEN_FILE=" << token_file.string() << "\n"
                      << "DATA_ROOT=" << (root / "data").string() << "\n"
                      << "STOP_FILE=" << (root / "stop").string() << "\n"
                      << std::flush;
            // Until the seconds run out or a caller creates STOP_FILE (verify_workbench.py).
            for (int i = 0; i < serve * 10 && !fs::exists(root / "stop"); ++i)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
    server.stop();
    if (keep) std::cout << "kept " << root.string() << "\n";
    else fs::remove_all(root, ec);
    std::cout << (g_fail ? "FAIL" : "PASS") << " workbench metadata over the server (" << g_pass << " passed, " << g_fail << " failed)\n";
    return g_fail ? 1 : 0;
}
