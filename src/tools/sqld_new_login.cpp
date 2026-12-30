// @dottalk.file v1
// subsystem: sqld
// layer: tool
// owns: a new identity catalog with one login that may only read, and a second login that may change practice copies, for a SQL server on a computer of its own
// project: project.x64base.odbc
// lane: AIF-215
// owner: member.derald
// status: experimental
// invoked_by: tools/sqld/public_page/setup.sh
//
//   sqld_new_login <data folder> <member.key> <token file>
//   sqld_new_login --add-writer <data folder> <member.key> <token file>
//
// For a computer that has no CLI and must never hold the house's logins. The first form
// refuses a data folder that has a catalog already, so it cannot change one. The second adds
// a new member who may also write, to a catalog the first form made: it logs in as the
// starter list's owner, who has no password there, so a list whose owner has one refuses
// it, and it refuses a member who is in the list. What may be written is up to sqld.json:
// only a database whose access is read_write. The grants do not expire. The token goes to the file and nowhere else; make its folder private first.
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

#include "common/path_state.hpp"
#include "identity/identity_admin.hpp"
#include "identity/identity_bootstrap.hpp"

namespace fs = std::filesystem;

namespace {
void need(const dottalk::identity::AdminResult& r) { if (!r.ok) throw std::runtime_error(r.message); }
}

int main(int argc, char** argv) {
    using namespace dottalk::identity;
    const bool add = argc > 1 && std::string(argv[1]) == "--add-writer";
    if (add) { --argc; ++argv; }
    if (argc != 4) {
        std::cerr << "usage: sqld_new_login [--add-writer] <data folder> <member.key> <token file>\n";
        return 2;
    }
    try {
        const fs::path data = fs::absolute(argv[1]), file = argv[3];
        const std::string member = argv[2];
        const bool there = fs::exists(data / "metadata" / "identity");
        if (add && !there) throw std::runtime_error("there is no member list in " + data.string());
        if (!add && there) throw std::runtime_error("there is a member list already in " + data.string());
        if (fs::exists(file)) throw std::runtime_error("there is a file already at " + file.string());
        fs::create_directories(data);
        dottalk::paths::set_slot(dottalk::paths::Slot::DATA, data);
        std::string error, token;
        if (!add && !init_identity_store(error)) throw std::runtime_error(error);
        need(login("member.derald", "", LoginChannel::Console));   // the starter list's owner; over the network this is refused
        need(admit_member(member, MemberKind::AI, RoleId{5}));
        need(grant_permission_to(member, "data.sql.read", 0));     // 0: does not expire
        if (add) need(grant_permission_to(member, "data.sql.write", 0));
        need(issue_token(member, token));
        std::ofstream out(file, std::ios::binary);
        out << token;
        out.close();
        if (!out || token.empty()) throw std::runtime_error("cannot write " + file.string());
        logout();
        std::cout << (add ? "Added to the member list in " : "New member list in ") << data.string() << ": " << member << (add ? " may read and write" : " may read") << ". Token in " << file.string() << "\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "sqld_new_login: " << e.what() << "\n";
        return 1;
    }
}
