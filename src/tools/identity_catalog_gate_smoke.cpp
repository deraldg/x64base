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
//   G14 the event log: one row for a sign-in, a refusal and a sign-out; none for a secret, and none needed to sign in
//   G11 USER PREF: a member saves their own preferences only, apart from the identity tables
//   G9  remote SETUP: redeem_invite sets the password in one step, once, and it survives a reload
// Build BY NAME (build.ps1 does not build it); registered with ctest when BUILD_TESTING.

#include "identity/identity_admin.hpp"
#include "identity/audit_event.hpp"
#include "identity/table_protection.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase_locks.hpp"
#include "identity/app_roles.hpp"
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

    // G12: an app's own permissions and roles, and how far those who give them reach.
    {
        const std::string chief = "member.shop.chief", ann = "member.shop.ann", bob = "member.shop.bob";
        const auto sign_in = [&](const std::string& who, const std::string& pw) { logout(); return login(who, pw, LoginChannel::Console).ok; };
        const auto may = [&](const std::string& who, const std::string& perm) {
            identity_refresh_clock();
            const InMemoryIdentityStore& s = identity_store();
            return authorize(s, find_member_by_key(s, who)->id, *find_permission_by_key(s, perm), Scope{}, RuntimeContext{}).allowed();
        };
        const auto shows = [&](const std::string& start) {
            for (const auto& line : app::show("shop")) if (line.rfind(start, 0) == 0) return true;
            return false;
        };
        const auto role = [](const char* key) { return find_role_by_key(identity_store(), key)->id; };
        check(!app::add_permission("shop.roles", RiskClass::High).ok, "G12 a permission was added while logged out");
        check(sign_in(owner, ""), "G12 owner login failed");
        check(!app::add_permission("shop.sell", RiskClass::Low).ok, "G12 an app began without <app>.roles");
        check(!app::add_permission("host.roles", RiskClass::Low).ok && !app::add_permission("git.roles", RiskClass::Low).ok, "G12 an app took a name of x64base");
        check(app::add_permission("shop.roles", RiskClass::High).ok && app::add_permission("shop.sell", RiskClass::Medium).ok, "G12 the owner could not add permissions");
        check(!app::add_role("role.maintainer", "").ok && !app::add_role("role.other.x", "").ok, "G12 a role outside an app was added");
        check(app::add_role("role.shop.person", "Person").ok && app::add_role("role.shop.seller", "Seller").ok && app::add_role("role.shop.chief", "Chief").ok, "G12 add_role failed");
        check(app::allow("role.shop.chief", "shop.roles", true).ok && app::allow("role.shop.seller", "shop.sell", true).ok, "G12 allow failed");
        check(!app::allow("role.shop.seller", "git.push", true).ok && !app::allow("role.maintainer", "shop.sell", true).ok, "G12 a binding crossed the app's edge");
        check(admit_member(chief, MemberKind::Human, role("role.shop.person")).ok && app::give("role.shop.chief", chief, 0).ok, "G12 the owner could not admit the chief");
        check(set_password(chief, "chief-pw-1").ok, "G12 chief password");

        check(sign_in(chief, "chief-pw-1"), "G12 chief login failed");
        check(admit_member(ann, MemberKind::Human, role("role.shop.person")).ok && admit_member(bob, MemberKind::Human, role("role.shop.person")).ok, "G12 the chief could not admit people");
        check(!admit_member("member.other", MemberKind::Human, role("role.shop.person")).ok, "G12 the chief admitted somebody outside the app");
        check(!admit_member("member.shop.x", MemberKind::Human, role("role.maintainer")).ok, "G12 the chief admitted a maintainer");
        check(!admit_member("member.shop.bot", MemberKind::AI, role("role.shop.person")).ok, "G12 the chief admitted an agent");
        check(!app::add_permission("shop.more", RiskClass::Low).ok, "G12 the chief added a permission");
        check(!app::give("role.maintainer", ann, 0).ok && !app::give("role.shop.seller", chief, 0).ok, "G12 the chief reached outside, or gave to themselves");
        check(app::lend("role.shop.chief", ann, 1, "").ok && sign_in(owner, "") && set_password(ann, "ann-pw-000").ok && sign_in(ann, "ann-pw-000")
              && !app::allow("role.shop.chief", "shop.sell", true).ok && sign_in(chief, "chief-pw-1") && app::take("role.shop.chief", ann, true).ok, "G12 somebody gave more to a role lent to them");
        check(!app::allow("role.shop.chief", "shop.sell", true).ok, "G12 the chief gave more to a role of their own");
        check(app::give("role.shop.seller", ann, 0).ok && may(ann, "shop.sell") && !may(bob, "shop.sell"), "G12 giving a role");
        check(!grant_permission_to(ann, "git.push", 0).ok && !remove_member(bob).ok && !set_password(ann, "x").ok, "G12 the chief did what only an owner may");
        std::string code;
        check(!issue_invite("member.g7.nobody", 1, code).ok && !issue_invite(owner, 1, code).ok && !issue_invite(chief, 1, code).ok, "G12 the chief got a code for somebody they may not");
        check(issue_invite(ann, 1, code).ok && redeem_invite(ann, code, "ann-pw-123").ok, "G12 the chief's code did not work");
        check(issue_invite(bob, 1, code).ok && redeem_invite(bob, code, "bob-pw-123").ok, "G12 the chief's second code did not work");

        check(sign_in(ann, "ann-pw-123"), "G12 ann login failed");
        check(!app::give("role.shop.seller", bob, 0).ok && !app::take("role.shop.seller", ann, false).ok, "G12 somebody without shop.roles gave or took a role");
        check(!app::lend("role.shop.chief", bob, 5, "").ok && !app::lend("role.shop.seller", bob, 0, "").ok && !app::lend("role.shop.seller", bob, app::kLongestLoan + 1, "").ok, "G12 a loan that is not theirs, or without end");
        check(!app::lend("role.shop.seller", owner, 5, "").ok, "G12 a role was lent out of the app");
        check(app::lend("role.shop.seller", bob, 5, "").ok && may(bob, "shop.sell") && shows("lent " + bob + " role.shop.seller by " + ann), "G12 lending a role");
        check(sign_in(bob, "bob-pw-123") && !app::lend("role.shop.seller", chief, 5, "").ok, "G12 a lent role was lent on");
        {   // it ends by itself
            mutable_identity_store().now = identity_now() + 6 * 3600;
            const InMemoryIdentityStore& s = identity_store();
            check(!authorize(s, find_member_by_key(s, bob)->id, *find_permission_by_key(s, "shop.sell"), Scope{}, RuntimeContext{}).allowed(), "G12 a loan outlived its end");
        }
        check(sign_in(chief, "chief-pw-1") && app::take("role.shop.seller", ann, false).ok && !may(ann, "shop.sell") && !may(bob, "shop.sell"), "G12 the lender lost the role and the loan stayed");
        check(!app::lend("role.shop.chief", ann, 5, owner).ok && !app::lend("role.shop.chief", ann, 5, bob).ok, "G12 a role was lent for somebody who does not have it");
        check(app::give("role.shop.seller", ann, 0).ok && !app::lend("role.shop.seller", chief, 5, ann).ok && app::lend("role.shop.seller", bob, 5, ann).ok && may(bob, "shop.sell"), "G12 lending for somebody who is away");
        check(app::take("role.shop.seller", bob, true).ok && !may(bob, "shop.sell") && may(ann, "shop.sell") && app::take("role.shop.seller", ann, false).ok, "G12 ending a loan");
        check(app::give("role.shop.seller", ann, 2).ok && may(ann, "shop.sell") && shows("has " + ann + " role.shop.seller until"), "G12 a role for a time");
        check(!shows("has " + owner) && app::show("none").empty(), "G12 show told of others");

        check(sign_in(owner, ""), "G12 owner login failed again");
        for (auto& m : mutable_identity_store().members) if (m.key == bob) m.status = EntityStatus::Suspended;
        check(!verify_member_credential(bob, "bob-pw-123", LoginChannel::Console).ok, "G12 a suspended member could log in");
        const std::size_t users = identity_store().users.size();
        check(remove_member(bob).ok && identity_store().users.size() == users - 1, "G12 USER DELETE left the account behind");
        logout();
    }

    // G13: a protected table asks for a permission of the list it was protected with.
    {
        namespace tp = dottalk::identity::tables;
        using dottalk::identity::identity_list_number;
        const std::string table = (root / "TILL.dbf").string(), plain = (root / "PLAIN.dbf").string();
        const std::vector<xbase::dbf_create::FieldSpec> one{{"WHAT", 'C', 10, 0}};
        std::string err;
        for (const auto& p : {table, plain}) check(xbase::dbf_create::create_dbf(p, one, xbase::dbf_create::Flavor::X64, err), "G13 create: " + err);
        const auto add = [&](const std::string& p) {
            xbase::DbArea a;
            try { a.open(p); } catch (const std::exception&) { return false; }
            return a.appendBlank() && a.set(1, "row") && a.writeCurrent();
        };
        const auto reads = [&](const std::string& p) { xbase::DbArea a; try { a.open(p); return true; } catch (const std::exception&) { return false; } };
        const auto sign_in = [&](const std::string& who, const std::string& pw) { logout(); return login(who, pw, LoginChannel::Console).ok; };
        const std::string chief = "member.shop.chief", ann = "member.shop.ann";

        logout();
        check(add(table) && identity_list_number() == 0, "G13 an open table is not as it was");
        check(!tp::protect(table, "shop.sell", "").ok, "G13 nobody protected a table");
        check(sign_in(owner, ""), "G13 owner login");
        check(!tp::protect(table, "shop.sell", "").ok && tp::show(table) == "open", "G13 protected while the owner has no password");
        check(set_password(owner, "owner-pw-1").ok, "G13 owner password");
        check(!tp::protect(table, "shop.nothing", "").ok, "G13 an unknown permission");
        check(tp::protect(table, "shop.sell", "").ok && identity_list_number() != 0 && add(table), "G13 protecting, as the owner");
        {   // the list's own tables: USER commands still save them, nobody else writes them
            check(!add(sysuser.string()) && reads(sysuser.string()), "G13 the owner wrote SYSUSER with a table command");
            check(save_catalog().ok && !add(sysuser.string()) && list_number_in(default_identity_dir()) == identity_list_number(), "G13 a save lost the list's number");
            check(!tp::open(sysuser.string()).ok, "G13 SYSUSER was opened");
            InMemoryIdentityStore back;
            check(load_identity_tables(default_identity_dir(), back, err), "G13 reload: " + err);
        }
        check(app::give("role.shop.seller", ann, 0).ok, "G13 a role for ann");
        check(sign_in(ann, "ann-pw-123") && add(table) && add(plain), "G13 ann has shop.sell and cannot sell");
        check(!tp::protect(plain, "shop.sell", "").ok && !tp::open(table).ok, "G13 ann set a protection");
        logout();
        check(!add(table) && reads(table) && add(plain), "G13 signed out");
        {   // signed in and out while the table is open
            xbase::DbArea a;
            a.open(table);
            check(a.isReadOnly() && !a.appendBlank() && !a.deleteCurrent() && !a.writeCurrent(), "G13 a write by nobody");
            check(login(ann, "ann-pw-123", LoginChannel::Console).ok && !a.isReadOnly() && a.deleteCurrent() && a.recallCurrent(), "G13 signing in beside an open table");
            logout();
            check(!a.deleteCurrent(), "G13 signing out beside an open table");
        }
        {   // protected by another area, as another program does it, while this one has the table open
            const std::string shared = (root / "SHARED.dbf").string();
            check(xbase::dbf_create::create_dbf(shared, one, xbase::dbf_create::Flavor::X64, err) && add(shared) && add(shared), "G13 create SHARED: " + err);
            xbase::DbArea a, b;
            a.open(shared);
            b.open(shared);
            check(a.gotoRec(1) && a.readCurrent() && a.set(1, "before") && a.writeCurrent(), "G13 an open table is written");
            check(sign_in(owner, "owner-pw-1") && tp::protect(shared, "shop.sell", "").ok, "G13 protecting a table that is open");
            logout();
            const std::string was = slurp(shared);
            check(!a.protectRule().on && !a.appendBlank() && a.protectRule().on, "G13 a row added to a table protected while open");
            const xbase::locks::Owner me = xbase::locks::current_owner();
            for (int n = 0; n < 10; ++n) {          // each way in by itself, from the old rule
                b.setProtectRule({});
                b.gotoRec(1);
                b.readCurrent();
                std::string why;
                const bool done = n == 0 ? b.set(1, "after") && b.writeCurrent() : n == 1 ? b.deleteCurrent() : n == 2 ? b.recallCurrent() : n == 3 ? b.replaceFieldStored(1, "after", &why)
                    : n == 4 ? b.bulkAppendBegin(0) : n == 5 ? xbase::locks::try_lock_table(b, me, &why) : n == 6 ? xbase::locks::try_lock_record(b, 1, me, &why)
                    : n == 7 ? xbase::locks::try_lock_table_commit_fence(b, me, &why) : n == 8 ? xbase::locks::try_lock_table_intent(b, me, &why) : b.setPrimaryKeyDurable({1}, &why);
                check(!done, "G13 a table protected while open was written, way " + std::to_string(n));
            }
            check(slurp(shared) == was && !fs::exists(shared + ".lock"), "G13 a table protected while open changed, or stayed locked");
            check(sign_in(ann, "ann-pw-123") && a.gotoRec(1) && a.readCurrent() && a.set(1, "ann") && a.writeCurrent(), "G13 ann writes the table that was open");
            check(sign_in(owner, "owner-pw-1") && tp::open(shared).ok, "G13 taking the protection off an open table");
            logout();
            check(a.writeCurrent() && !a.protectRule().on, "G13 an open table that is free again is not written");
        }
        check(!xbase::protect::may_replace(table, err) && !xbase::protect::may_replace(root / "TILL.dtx", err) && !xbase::protect::may_replace(root / "TILL.dbf.tbj", err)
              && xbase::protect::may_replace(root / "TILL.txt", err) && !xbase::protect::may_remove_folder(root, err), "G13 replacing its files");
        check(!xbase::dbf_create::create_dbf(table, one, xbase::dbf_create::Flavor::X64, err), "G13 a new table over it");

        check(sign_in(chief, "chief-pw-1") && !add(table), "G13 the chief may not sell");
        check(tp::protect(table, "shop.sell", "shop.roles").ok && !tp::protect(plain, "database.read", "").ok, "G13 who gives the app's roles protects with its permissions only");
        check(reads(table) && !add(table), "G13 reading by the chief");
        logout();
        check(!reads(table) && tp::show(table).find("nothing") != std::string::npos, "G13 reading was open");
        check(sign_in(ann, "ann-pw-123") && xbase::dbf_create::create_dbf(table, one, xbase::dbf_create::Flavor::X64, err), "G13 ann makes it anew: " + err);
        logout();
        check(!reads(table), "G13 a new table in its place lost the protection");

        {   // another list, where the same names have the same roles
            const fs::path other = root / "other", home = fs::path(default_identity_dir());
            fs::create_directories(other / "metadata" / "identity", ec);
            for (const auto& e : fs::directory_iterator(home)) if (e.path().extension() == ".dbf") fs::copy_file(e.path(), other / "metadata" / "identity" / e.path().filename(), ec);
            const std::string dir = (other / "metadata" / "identity").string();
            InMemoryIdentityStore back;
            check(load_identity_tables(dir, back, err), "G13 a whole copy of the list: " + err);
            fs::remove(fs::path(dir) / "SYSROLE.dbf", ec);
            InMemoryIdentityStore s = back;
            check(save_identity_tables(s, (root / "mine").string(), err) && list_number_in((root / "mine").string()) == 0, "G13 a new list got the number");
            fs::copy_file(root / "mine" / "SYSROLE.dbf", fs::path(dir) / "SYSROLE.dbf", ec);
            check(!load_identity_tables(dir, back, err), "G13 a list put together of two was taken");

            check(sign_in(owner, "owner-pw-1"), "G13 owner login 2");
            dottalk::paths::set_slot(dottalk::paths::Slot::DATA, other);
            const std::string kept = slurp(fs::path(dir) / "SYSUSER.dbf");
            check(!save_catalog().ok && !reload_identity_store(err) && slurp(fs::path(dir) / "SYSUSER.dbf") == kept, "G13 the owner of one list wrote or took another");
            dottalk::paths::set_slot(dottalk::paths::Slot::DATA, root / "data");
        }
        {   // who reads and who changes, and whose the protection is when it names two apps
            using xbase::protect::of_file;
            const auto may = [&] { return std::string(reads(table) ? "r" : "-") + (add(table) ? "w" : "-"); };
            const auto stays = [&](const std::string& what) {
                const auto was = of_file(table);
                check(!tp::open(table).ok && !tp::protect(table, "shop.sell", "").ok && !tp::protect(table, "shop.roles", "shop.roles").ok, "G13 the chief changed a protection: " + what);
                const auto is = of_file(table);
                check(is.on && is.change == was.change && is.read == was.read, "G13 a refusal changed the protection: " + what);
            };
            check(sign_in(owner, "owner-pw-1") && tp::protect(table, "shop.sell", "").ok, "G13 change only");
            check(may() == "rw", "G13 the owner, change only");
            check(sign_in(ann, "ann-pw-123") && may() == "rw", "G13 ann has change, change only");
            check(sign_in(chief, "chief-pw-1") && may() == "r-", "G13 the chief has neither, change only");
            const auto set = tp::protect(table, "shop.sell", "shop.roles");
            check(set.ok && set.message.find("reading it takes shop.roles, or shop.sell") != std::string::npos, "G13 what protecting says: " + set.message);
            check(tp::show(table) == "change shop.sell read shop.roles, or whoever may change it; you may read it", "G13 what showing says: " + tp::show(table));
            check(may() == "r-", "G13 the chief has read");
            check(sign_in(ann, "ann-pw-123") && may() == "rw", "G13 ann has change, and so reads");
            check(sign_in(owner, "owner-pw-1") && may() == "rw", "G13 the owner has both");
            check(tp::protect(table, "shop.roles", "shop.roles").ok && sign_in(ann, "ann-pw-123") && may() == "--", "G13 ann has neither");

            check(sign_in(owner, "owner-pw-1") && app::add_permission("bay.roles", RiskClass::High).ok && app::add_permission("bay.look", RiskClass::Low).ok, "G13 a second app");
            check(tp::protect(table, "shop.sell", "bay.look").ok && sign_in(chief, "chief-pw-1"), "G13 reading is the other app's");
            stays("reading is the other app's");
            check(sign_in(owner, "owner-pw-1") && tp::protect(table, "bay.look", "shop.sell").ok && sign_in(chief, "chief-pw-1"), "G13 changing is the other app's");
            stays("changing is the other app's");
            check(sign_in(owner, "owner-pw-1") && tp::protect(table, "shop.sell", "shop.roles").ok && sign_in(chief, "chief-pw-1")
                  && tp::protect(table, "shop.sell", "").ok && tp::open(table).ok, "G13 both are the chief's app");
            check(sign_in(owner, "owner-pw-1") && tp::protect(table, "shop.sell", "bay.look").ok, "G13 the owner again");
        }
        check(tp::open(table).ok && tp::show(table) == "open", "G13 taking the protection off");
        logout();
        check(add(table), "G13 it stayed protected");
    }

    // G14: the event log. What each program logs is tested by tools/checks/audit_log_arms.py.
    {
        const fs::path audit_dir = root / "data" / "metadata" / "audit", log = audit_dir / "SYSEVENT.dbf";
        const auto rows = [&] { xbase::DbArea a; a.open(log.string()); return a.recCount64(); };
        const auto before = rows();
        check(login("member.shop.ann", "ann-pw-123", LoginChannel::Console).ok && rows() == before + 1, "G14 a sign-in is not one row");
        check(!set_password("member.shop.chief", "taken-over").ok && rows() == before + 2, "G14 a refusal is not one row");
        logout();
        check(rows() == before + 3, "G14 a sign-out is not one row");
        check(!login("member.shop.ann", "wrong-pw-9", LoginChannel::Console).ok && rows() == before + 4, "G14 a wrong password is not one row");
        const std::string bytes = slurp(log);
        for (const char* secret : {"ann-pw-123", "chief-pw-1", "owner-pw-1", "wrong-pw-9", "taken-over"})
            check(bytes.find(secret) == std::string::npos, "G14 a password is in the log");
        (void)audit::take_problem();
        fs::rename(audit_dir, root / "audit_kept", ec);
        { std::ofstream in_the_way(audit_dir); }
        check(login("member.shop.ann", "ann-pw-123", LoginChannel::Console).ok && !audit::take_problem().empty() && audit::take_problem().empty(), "G14 no log: refused, or not told once");
        logout();
        (void)audit::take_problem();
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
