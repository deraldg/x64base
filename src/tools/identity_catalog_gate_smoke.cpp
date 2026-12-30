// @dottalk.file v1
// subsystem: tests
// layer: smoke
// owns: identity catalog gate smoke incl. credential verification and data.sql grants
// project: project.x64base.runtime
// lane: AIF-179
// owner: member.derald
// status: experimental

// src/tools/identity_catalog_gate_smoke.cpp
// AIF-179 (OI-049): the identity catalog write gate, plus the APH-5 round-trip that the
// IDENTITY_PERSIST dotscript used to prove as member.public.
//
// Runs entirely on a throwaway DATA root under the system temp directory, so it never
// touches dottalkpp/data/metadata/identity and is safe while the daemon serves. Proves:
//   G1  bootstrap login is refused over a socket and in degraded startup (pure predicate)
//   G2  an unauthenticated save_catalog() is refused and leaves SYSUSER.dbf untouched
//   G3  bootstrap login over the socket channel is refused even on a fresh seed
//   G4  first-run console bootstrap still works, and the owner can then save
//   G5  APH-5: a seeded catalog saved to DBF reloads with identical row counts
//   G6  an unreadable catalog boots DegradedSeed + read-only and is left byte-identical
//   G7  a human admitted by the owner can be given a password and log in (AIF-191)
//   G8  USER INVITE: a one-time setup code lets the member choose their own password (AIF-191)
//   G11 USER PREF: a member saves their own preferences only, apart from the identity tables
//   G9  remote SETUP: redeem_invite sets the password in one step, once, and it survives a reload
// Build BY NAME (build.ps1 does not build it); registered with ctest when BUILD_TESTING.

#include "identity/identity_admin.hpp"
#include "identity/identity_bootstrap.hpp"
#include "identity/identity_dbf_store.hpp"
#include "common/path_state.hpp"

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using namespace dottalk::identity;

namespace {

int g_fail = 0;
int g_checks = 0;
void check(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) { ++g_fail; std::cout << "IDENTITY-CATALOG-GATE FAIL: " << what << "\n"; }
}

std::string slurp(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

bool counts_equal(const InMemoryIdentityStore& a, const InMemoryIdentityStore& b) {
    return a.users.size() == b.users.size() && a.members.size() == b.members.size() &&
           a.roles.size() == b.roles.size() && a.permissions.size() == b.permissions.size() &&
           a.role_permissions.size() == b.role_permissions.size() &&
           a.member_roles.size() == b.member_roles.size() &&
           a.overrides.size() == b.overrides.size() &&
           a.assignments.size() == b.assignments.size() && a.grants.size() == b.grants.size();
}

}  // namespace

int main() {
    std::random_device rd;
    const fs::path root = fs::temp_directory_path() /
        ("identity_catalog_gate_smoke_" + std::to_string(rd()) + std::to_string(rd()));
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root / "data", ec);

    // DATA must be set before the first identity_store() touch: the store caches its home.
    dottalk::paths::set_slot(dottalk::paths::Slot::DATA, root / "data");
    const std::string owner = "member.derald";

    // G1: the predicate.
    check(bootstrap_login_permitted(false, LoginChannel::Console),  "G1 console + healthy store must permit bootstrap");
    check(!bootstrap_login_permitted(true, LoginChannel::Console),  "G1 console + degraded store must refuse bootstrap");
    check(!bootstrap_login_permitted(false, LoginChannel::Socket),  "G1 socket + healthy store must refuse bootstrap");
    check(!bootstrap_login_permitted(true, LoginChannel::Socket),   "G1 socket + degraded store must refuse bootstrap");

    // Boot the process store on the throwaway root: absent -> starter list, nothing written.
    (void)identity_store();
    check(identity_store_origin() == StoreOrigin::Seed, "boot on an empty DATA root did not seed");
    const fs::path sysuser = fs::path(default_identity_dir()) / "SYSUSER.dbf";
    check(!fs::exists(sysuser, ec), "G0 booting without a catalog wrote " + sysuser.string());
    {   // G0: a change cannot turn the starter list into the catalog; only init does, and once.
        check(login(owner, "", LoginChannel::Console).ok, "G0 owner first-run login failed");
        const AdminResult early = save_catalog();
        check(!early.ok && early.message.find("BBS INIT") != std::string::npos, "G0 save without init: " + early.message);
        check(!fs::exists(sysuser, ec), "G0 a refused save wrote the catalog");
        logout();
        const fs::path left = fs::path(default_identity_dir()) / "SYSROLE.dbf";
        fs::create_directories(left.parent_path(), ec);
        { std::ofstream out(left, std::ios::binary); out << "left over"; }
        std::string err;
        check(!init_identity_store(err) && slurp(left) == "left over", "G0 init over a partial catalog was accepted");
        fs::remove(left, ec);
        check(init_identity_store(err), "G0 init on an empty root failed: " + err);
        check(fs::exists(sysuser, ec), "G0 init did not write " + sysuser.string());
        check(!init_identity_store(err), "G0 a second init was accepted");
    }
    check(is_owner_member(owner), owner + " is not owner-class in the seed");

    // G2: unauthenticated SAVE is refused and writes nothing.
    logout();
    const std::string before = slurp(sysuser);
    const auto mtime_before = fs::last_write_time(sysuser, ec);
    const AdminResult anon = save_catalog();
    check(!anon.ok, "G2 unauthenticated save_catalog() was accepted");
    check(anon.message.find("authenticated owner") != std::string::npos,
          "G2 refusal does not name the owner gate: " + anon.message);
    check(slurp(sysuser) == before && fs::last_write_time(sysuser, ec) == mtime_before,
          "G2 SYSUSER.dbf changed after a refused save");
    check(!require_owner_principal().ok, "G2 require_owner_principal() passed while logged out");

    // G3: socket bootstrap refused, even on a fresh (healthy) seed with no credential set.
    const AdminResult sock = login(owner, "anything", LoginChannel::Socket);
    check(!sock.ok, "G3 credential-less socket login as the owner was accepted");
    check(!session_authenticated(), "G3 a refused socket login left the session authenticated");

    // G4: first-run console bootstrap is preserved; the owner can then save.
    const AdminResult con = login(owner, "", LoginChannel::Console);
    check(con.ok, "G4 first-run console bootstrap login was refused: " + con.message);
    const AdminResult own = save_catalog();
    check(own.ok, "G4 authenticated owner save_catalog() was refused: " + own.message);

    // G7: a human admitted with USER ADD can hold a password and log in (AIF-191,
    // 2026-12-10: humans used to get no User row, so USER PASSWD always failed).
    const AdminResult add = admit_member("member.g7.human", MemberKind::Human, RoleId{5});
    check(add.ok, "G7 owner could not admit a human: " + add.message);
    const AdminResult pw = set_password("member.g7.human", "g7-secret");
    check(pw.ok, "G7 USER PASSWD on an admitted human failed: " + pw.message);
    logout();
    const AdminResult hl = login("member.g7.human", "g7-secret", LoginChannel::Console);
    check(hl.ok && session_authenticated(), "G7 the admitted human could not log in: " + hl.message);
    logout();
    check(!login("member.g7.human", "wrong", LoginChannel::Console).ok, "G7 a wrong password was accepted");

    // G8: USER INVITE -- the member sets their own password with a one-time setup code.
    check(login(owner, "", LoginChannel::Console).ok, "G8 owner re-login failed");
    std::string code;
    const AdminResult inv = issue_invite("member.g7.human", 0, code);
    check(inv.ok && code.size() == 11 && code[5] == '-', "G8 USER INVITE failed or code malformed: " + inv.message);
    std::string agent_code;
    check(!issue_invite("member.ai.claude.cowork", 0, agent_code).ok, "G8 an agent was given a setup code");
    check(save_catalog().ok, "G8 catalog with a pending invite did not save (CRED width?)");
    logout();
    check(!login("member.g7.human", "g7-secret", LoginChannel::Console).ok, "G8 the old password survived the invite");
    check(!login("member.g7.human", code, LoginChannel::Socket).ok, "G8 a setup code was accepted over a socket");
    std::string lower = code; for (auto& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const AdminResult cl = login("member.g7.human", lower, LoginChannel::Console);
    check(cl.ok && session_must_set_password(), "G8 setup-code login failed or did not demand a password: " + cl.message);
    check(set_password("member.g7.human", "own-choice-1").ok, "G8 the member could not set their own password");
    check(!session_must_set_password(), "G8 the session still demands a password after one was set");
    logout();
    check(!login("member.g7.human", code, LoginChannel::Console).ok, "G8 a setup code worked twice");
    check(login("member.g7.human", "own-choice-1", LoginChannel::Console).ok, "G8 the member's own password did not log in");
    logout();

    // G9: remote SETUP -- redeem_invite checks the code and stores the password in one call,
    // logs nobody in, and the password then works over the socket (AIF-191, 2026-12-11).
    check(login(owner, "", LoginChannel::Console).ok, "G9 owner re-login failed");
    std::string code9;
    check(issue_invite("member.g7.human", 0, code9).ok, "G9 USER INVITE failed");
    logout();
    check(!redeem_invite("member.g7.human", "WRONG-CODE0", "remote-pw-9").ok, "G9 a wrong code was redeemed");
    check(!redeem_invite("member.nobody", code9, "remote-pw-9").ok, "G9 an unknown member was redeemed");
    check(!redeem_invite("member.g7.human", code9, "short").ok, "G9 a short password was accepted");
    check(!redeem_invite("member.g7.human", code9, "has a space").ok, "G9 a password with spaces was accepted");
    const AdminResult red9 = redeem_invite("member.g7.human", code9, "remote-pw-9");
    check(red9.ok, "G9 redeem_invite with the right code failed: " + red9.message);
    check(!session_authenticated(), "G9 redeem_invite logged someone in");
    check(!redeem_invite("member.g7.human", code9, "remote-pw-10").ok, "G9 a setup code was redeemed twice");
    check(login("member.g7.human", "remote-pw-9", LoginChannel::Socket).ok, "G9 the redeemed password did not work over the socket");
    logout();
    {
        std::string rerr;
        check(reload_identity_store(rerr), "G9 reload_identity_store failed: " + rerr);
        check(login("member.g7.human", "remote-pw-9", LoginChannel::Socket).ok, "G9 the password did not survive a reload from DBF");
        logout();
    }

    // G10 (AIF-196 J1, ruling S-c): verify_member_credential is the check alone. It
    // answers for a member without touching the session, and login() reaches the same
    // verdicts through it. data.sql.read (S-d) is seeded: the owner holds it, a member
    // admitted as a student does not until the owner grants it.
    {
        logout();
        const CredentialCheck good = verify_member_credential("member.g7.human", "remote-pw-9", LoginChannel::Socket);
        check(good.ok && good.kind == CredentialKind::Password, "G10 the right password was not verified: " + good.reason);
        check(!session_authenticated(), "G10 verify_member_credential authenticated the session");
        const CredentialCheck bad = verify_member_credential("member.g7.human", "wrong", LoginChannel::Socket);
        check(!bad.ok && !bad.reason.empty(), "G10 a wrong password was verified, or refused with no log reason");
        check(!verify_member_credential("member.nobody", "x", LoginChannel::Socket).ok, "G10 an unknown member was verified");
        check(!session_authenticated(), "G10 a refused check left the session authenticated");

        check(login("member.g7.human", "remote-pw-9", LoginChannel::Socket).ok, "G10 member login failed");
        check(!agent_permitted("data.sql.read").allowed(), "G10 a student holds data.sql.read without a grant");
        check(!agent_permitted("data.sql.write").allowed(), "G10 a student holds data.sql.write");
        logout();
        check(login(owner, "", LoginChannel::Console).ok, "G10 owner re-login failed");
        check(agent_permitted("data.sql.read").allowed(), "G10 the owner does not hold data.sql.read");
        logout();
    }

    // G11: saved preferences (SYSPREF).
    {
        const auto value_of = [](const char* name) {
            std::vector<MemberPref> all;
            check(preferences(all).ok, "G11 preferences could not be read");
            for (const auto& p : all) if (p.name == name) return p.value;
            return std::string();
        };
        const fs::path syspref = fs::path(default_identity_dir()) / "SYSPREF.dbf";
        const std::string users_before = slurp(sysuser);

        logout();
        check(!set_preference("LANGUAGE", "it").ok, "G11 a preference was saved with nobody logged in");
        check(!fs::exists(syspref, ec), "G11 a refused save created SYSPREF");

        check(login("member.g7.human", "remote-pw-9", LoginChannel::Console).ok, "G11 member login failed");
        const AdminResult first = set_preference("LANGUAGE", "it");
        check(first.ok, "G11 save failed: " + first.message);
        check(set_preference("COLOR", "GREEN").ok && value_of("COLOR") == "GREEN", "G11 the second preference was lost");
        const auto size_two = fs::file_size(syspref, ec);
        check(set_preference("LANGUAGE", "es").ok && value_of("LANGUAGE") == "es", "G11 a changed value did not read back");
        check(set_preference("COLOR", "").ok && value_of("COLOR").empty(), "G11 a cleared preference is still there");
        check(set_preference("COLOR", "AMBER").ok, "G11 a cleared preference could not be set again");
        check(fs::file_size(syspref, ec) == size_two, "G11 changing or clearing a preference added a row");
        check(!set_preference("LANGUAGE", std::string(65, 'x')).ok && value_of("LANGUAGE") == "es", "G11 a too-long value was saved");
        logout();
        check(slurp(sysuser) == users_before, "G11 saving a preference rewrote SYSUSER");

        // The owner does not see the member's, and acting as the member does not reach them.
        check(login(owner, "", LoginChannel::Console).ok, "G11 owner login failed");
        check(value_of("LANGUAGE").empty(), "G11 the owner got the member's preference");
        check(act_as("member.g7.human").ok && value_of("LANGUAGE").empty(), "G11 USER AS reached the member's preferences");
        act_as("");
        check(save_catalog().ok, "G11 USER SAVE failed");
        logout();
        check(login("member.g7.human", "remote-pw-9", LoginChannel::Console).ok, "G11 member re-login failed");
        check(value_of("LANGUAGE") == "es", "G11 a catalog save lost the preference");
        logout();

        // A deleted member's id is given out again; the preferences must not come with it.
        check(login(owner, "", LoginChannel::Console).ok, "G11 owner re-login failed");
        const TeamMember* gone = find_member_by_key(identity_store(), "member.g7.human");
        const TeamMemberId old_id = gone ? gone->id : TeamMemberId{};
        check(remove_member("member.g7.human").ok, "G11 USER DELETE failed");
        std::vector<MemberPref> left; std::string err;
        check(load_member_prefs(default_identity_dir(), old_id, left, err) && left.empty(), "G11 USER DELETE left preferences behind");
        logout();
    }

    // G5: APH-5 round-trip through the library, no session involved.
    {
        const fs::path dir = root / "roundtrip";
        StoreOrigin origin{}; bool ro = true;
        const InMemoryIdentityStore seeded = boot_identity_store(dir.string(), origin, ro);
        check(origin == StoreOrigin::Seed && !ro, "G5 fresh dir did not boot as a starter list");
        InMemoryIdentityStore back; std::string err;
        check(save_identity_tables(seeded, dir.string(), err), "G5 save failed: " + err);
        check(load_identity_tables(dir.string(), back, err), "G5 reload failed: " + err);
        check(counts_equal(seeded, back), "G5 reloaded row counts differ from the seed");
    }

    // G6: an unreadable catalog boots degraded and is left byte-identical.
    {
        const fs::path dir = root / "degraded";
        fs::create_directories(dir, ec);
        const std::string junk = "not a dbf";
        { std::ofstream out(dir / "SYSUSER.dbf", std::ios::binary); out << junk; }
        StoreOrigin origin{}; bool ro = false;
        (void)boot_identity_store(dir.string(), origin, ro);
        check(origin == StoreOrigin::DegradedSeed && ro, "G6 unreadable catalog did not boot DegradedSeed read-only");
        check(slurp(dir / "SYSUSER.dbf") == junk, "G6 boot modified the unreadable catalog");
    }

    fs::remove_all(root, ec);
    if (g_fail == 0) {
        std::cout << "IDENTITY-CATALOG-GATE: PASS (" << g_checks << " checks, 0 failures)\n";
        return 0;
    }
    std::cout << "IDENTITY-CATALOG-GATE: FAIL (" << g_fail << " of " << g_checks << " checks)\n";
    return 1;
}
