// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: DOT|USER
// command: USER
// category: diagnostics
// status: supported
// noargs: usage
// effect: mixed
// mutates: identity-catalog session-auth authorization-store member-preferences
// usage-access: USER USAGE
// summary:
//   Inspect and administer the identity, authentication, and RBAC model (AIF-045): members,
//   roles, permissions, authorization requests/grants, login state, owner-gated administration,
//   DBF persistence, and the APH-5 round-trip proof.
//
// usage:
//   USER USAGE
//   USER LIST
//   USER ROLES
//   USER PERMS
//   USER PERMS BACKFILL  owner: add seed permissions this catalog lacks (idempotent)
//   USER WHOAMI
//   USER CAN <permission.key> [FOR <member.key>]
//   USER STORE           report boot origin (SEED/DBF/DEGRADED), writability, active counts
//   USER STORE INIT      a new member list where there is none, as BBS INIT makes, without a BBS: for an
//                        app that keeps its people apart from the house (SET PATH DATA first)
//   USER ORGS            list orgs and each member's org (who it answers to)
//   USER ORG ADD <org.key> [display name]                  admit an outside party (PARTNER)
//   USER ORG ADD <org.key> TYPE <type> [PARENT <org.key>] [display name]
//                        add a house unit (ORGANIZATION|DIVISION|DEPARTMENT|TEAM|COMMITTEE|
//                        CLASS|LAB|PARTNER); same key + type + parent + name again = no-op
//   USER ORG RETIRE <org.key> [TREE]                       owner: retire (never delete) an org,
//                        or with TREE the org and everything under it
//   USER ORG BIND <member.key> TO <org.key>                bind/rebind a member's org
//   USER ORG BACKFILL                                      apply the standard roster (idempotent)
//   USER ADD <key> [HUMAN|AI|SERVICE] [role.key]           admit a member (persisted)
//   USER REQUEST <permission.key> FOR <member.key> [reason]  agent asks for limited permission
//   USER REQUESTS | GRANTS                                 list pending / all authorizations
//   USER APPROVE <id> [HOURS n] | DENY <id> | REVOKE <id>  owner grant decisions (2c)
//   USER GRANT <permission.key> TO <member.key> [HOURS n]
//   USER UNGRANT <permission.key> FROM <member.key>
//   USER DELETE <member.key>
//   USER LOGIN <member.key> [secret] | LOGOUT
//                        a secret may be FROM ENV <name>, here, in PASSWD and in REDEEM
//   USER PASSWD <member.key> [secret] | TOKEN <member.key> [SHOW]
//   USER INVITE <member.key> [HOURS n] [MAIL <address>] [HOST <bbs-host>]   owner: one-time setup code;
//                        the person sets their own password. MAIL sends it through SMTP (start via
//                        dottalk_with_smtp.py) in the sender’s session language.
//                        HOST marks a remote member: the mail gives the
//                        Tailscale + BBS REMOTE SETUP steps against that host instead of USER LOGIN
//   USER REDEEM <member.key> <setup code> <new password>   the same first password, for a program that
//                        cannot prompt (an app's sign-in form); logs nobody in
//   USER PERM ADD <app.name> [LOW|MEDIUM|HIGH|CRITICAL]    owner: a permission of an application. The first
//                        one of an app is <app>.roles: whoever holds it gives the app's roles
//   USER ROLE SHOW <app>                                   who has which role of an app, and what it may
//   USER ROLE ADD <role.app.name> [name]                   the rest: an owner, or a holder of <app>.roles,
//   USER ROLE ALLOW | DISALLOW <role> <permission>         only inside that app, and never for themselves
//   USER ROLE GIVE <role> TO <member> [HOURS n]
//   USER ROLE TAKE <role> FROM <member> [LENT]
//   USER ROLE LEND <role> TO <member> HOURS n [FOR <member>]   a role you have, for some time. FOR: of
//                        somebody who is away, by who gives the app's roles
//   USER TABLE SHOW <table>                                is it protected, and what may you do with it?
//   USER TABLE PROTECT <table> CHANGE <perm> [READ <perm>] changing (and reading) it takes a permission from now
//                        on; x64 tables. An owner, or a holder of <app>.roles with that app's permissions
//   USER TABLE OPEN <table>                                take the protection off
//   USER PREF [LIST]                    your own saved preferences and what is in use now
//   USER PREF SET <name> <value>        save one (LANGUAGE, COLOR) and use it now
//   USER PREF CLEAR <name>              forget one
//   USER PREF APPLY                     use the saved ones now
//   USER AS [member.key] | ENFORCE <permission.key>
//   USER SAVE            owner: write the identity catalog to its DBF home (data/metadata/identity)
//   USER LOAD [dir]      read the identity catalog back from DBF (report only)
//   USER VERIFY          owner: APH-5 round-trip in a private temp dir -> compare counts/keys/decisions
//
// examples:
//   USER CAN git.push FOR member.derald
//   USER CAN source.mutate FOR member.ai.claude.cowork
//   USER CAN host.shell
//
// notes:
//   Backed by the identity store bootstrapped from DBF or the standard role/permission catalog
//   and known profile homes (default/public/user/derald). Report modes are read-only. Mutating
//   modes are authorization/owner gated and persist to identity DBFs when the store is writable;
//   a degraded store remains read-only. CAN resolves eligibility -> deny-precedence ->
//   authorization -> session -> runtime security policy; host.* also consults the real
//   host-shell gate (DOTTALK_ALLOW_HOST_COMMANDS). CAN reads grant expiry first, as BANG
//   does: a grant past its HOURS window answers DENY (A14, 2026-12-07). This surface
//   changes identity metadata, not user application tables.
//   LOGIN and PASSWD typed at a console without a secret ask for it
//   at a no-echo prompt (OI-050); inside a DOTSCRIPT or a non-console run they never prompt.
//   PREF needs a login and touches only the logged-in member's own rows (SYSPREF). LOGIN at a
//   console applies them; LOGIN in a DOTSCRIPT or a non-console run does not, so a script's
//   output never depends on who runs it. SET LANGUAGE or COLOR typed later wins. LOGOUT puts
//   back what was in use before.
//
// risk:
//   mutates_table_data: no
//   mutates_identity_metadata: owner-gated where applicable
//   mutates_session_auth: LOGIN, LOGOUT, AS
//
// related:
//   SECURITY
//   BUILDVECTORS
//
// @dottalk.end

#include "xbase.hpp"
#include "identity/identity_bootstrap.hpp"
#include "identity/identity_dbf_store.hpp"
#include "identity/audit_event.hpp"
#include "identity/identity_admin.hpp"
#include "identity/app_roles.hpp"
#include "identity/table_protection.hpp"
#include "common/path_resolver.hpp"
#include "bbs/bbs_client.hpp"       // AIF-191: kDefaultBbsPort for the remote invite steps
#include "cli/command_output.hpp"
#include <initializer_list>
#include <iomanip>
#include <string_view>
#include <utility>
#include "shell_commands.hpp"   // dotscript_active (OI-050)
#include "user_prefs.hpp"
#include "cli/run_profile.hpp"

void cmd_SMTP(xbase::DbArea&, std::istringstream& S);   // src/cli/cmd_smtp.cpp (AIF-191 invite mail)

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
#else
  #include <termios.h>
  #include <unistd.h>
#endif

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <system_error>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace dottalk::identity;
using dottalk::helpdata::MessageId;
using cli::cmdout::message_text;

// Substitute once: member names, paths and identity-service details can contain
// braces. Never interpret an inserted value as part of the message template.
std::string user_text(MessageId id,
                      std::initializer_list<std::pair<std::string_view, std::string_view>> values) {
    const std::string pattern = message_text(id);
    std::string result;
    for (std::size_t i = 0; i < pattern.size();) {
        if (pattern[i] == '{') {
            const auto end = pattern.find('}', i + 1);
            if (end != std::string::npos) {
                const auto name = std::string_view(pattern).substr(i + 1, end - i - 1);
                bool found = false;
                for (const auto& [key, value] : values) {
                    if (key == name) {
                        result.append(value);
                        found = true;
                        break;
                    }
                }
                if (found) {
                    i = end + 1;
                    continue;
                }
            }
        }
        result += pattern[i++];
    }
    return result;
}

std::string upcase(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

const char* kind_name(MemberKind k) {
    switch (k) { case MemberKind::Human: return "HUMAN"; case MemberKind::AI: return "AI";
                 case MemberKind::Service: return "SERVICE"; default: return "EXTERNAL"; }
}

void user_usage() {
    std::cout << message_text(MessageId::UserUsage);
}

// --- 2b-ii: DBF persistence surface (round-trip proof; boot path unchanged) ---

void print_counts(const std::string& label, const InMemoryIdentityStore& s) {
    std::cout << user_text(MessageId::UserCounts,
        {{"label", label},
         {"users", std::to_string(s.users.size())},
         {"members", std::to_string(s.members.size())},
         {"roles", std::to_string(s.roles.size())},
         {"perms", std::to_string(s.permissions.size())},
         {"rolePerms", std::to_string(s.role_permissions.size())},
         {"memberRoles", std::to_string(s.member_roles.size())},
         {"overrides", std::to_string(s.overrides.size())},
         {"assignments", std::to_string(s.assignments.size())},
         {"grants", std::to_string(s.grants.size())}});
}

// AIF-179 (OI-049): SAVE was the one identity writer with no owner gate and no read-only
// check -- it called save_identity_tables() directly, to any path the caller named. It now
// goes through save_catalog(): authenticated owner only, refused when the store booted
// degraded, and only to the catalog's one home (the tables carry credential hashes).
void user_save(const std::string& extra) {
    if (!extra.empty()) {
        std::cout << user_text(MessageId::UserSavePath, {{"path", default_identity_dir()}});
        return;
    }
    const AdminResult r = save_catalog();
    if (!r.ok) { std::cout << user_text(MessageId::UserSaveRefused, {{"detail", r.message}}); return; }
    std::cout << user_text(MessageId::UserResult, {{"command", "SAVE"}, {"detail", r.message}});
    print_counts(message_text(MessageId::UserSaved), identity_store());
}

void user_load(const std::string& dir) {
    InMemoryIdentityStore loaded;
    std::string err;
    if (load_identity_tables(dir, loaded, err)) {
        std::cout << user_text(MessageId::UserLoadOk, {{"path", dir}});
        print_counts(message_text(MessageId::UserLoaded), loaded);
    } else {
        std::cout << user_text(MessageId::UserLoadFailed, {{"detail", err}});
    }
}

void user_store() {
    std::cout << user_text(MessageId::UserStore,
        {{"origin", store_origin_name(identity_store_origin())},
         {"writable", (identity_store_read_only() ? message_text(MessageId::UserReadOnly) : message_text(MessageId::UserWritable))},
         {"path", default_identity_dir()}});
    print_counts(message_text(MessageId::UserActive), identity_store());
}

// --- 2c: runtime administration (admit agents, grant lifecycle) ---------------

std::string grant_status_name(GrantStatus g) {
    switch (g) {
        case GrantStatus::Requested: return message_text(MessageId::UserRequested);
        case GrantStatus::Granted:   return message_text(MessageId::UserGranted);
        case GrantStatus::Denied:    return message_text(MessageId::UserDenied);
        case GrantStatus::Expired:   return message_text(MessageId::UserExpired);
        case GrantStatus::Revoked:   return message_text(MessageId::UserRevoked);
    }
    return "?";
}

void user_add(std::istringstream& iss) {
    std::string key, tok;
    if (!(iss >> key)) { std::cout << message_text(MessageId::UserAddUsage); return; }
    MemberKind kind = MemberKind::Human;
    std::string role_key;
    while (iss >> tok) {
        const std::string u = upcase(tok);
        if      (u == "HUMAN")    kind = MemberKind::Human;
        else if (u == "AI")       kind = MemberKind::AI;
        else if (u == "SERVICE")  kind = MemberKind::Service;
        else if (u == "EXTERNAL") kind = MemberKind::External;
        else role_key = tok;
    }
    if (role_key.empty()) role_key = (kind == MemberKind::AI) ? "role.ai_partner" : "role.student";
    const Role* r = find_role_by_key(identity_store(), role_key);
    if (!r) { std::cout << user_text(MessageId::UserUnknownRole, {{"role", role_key}}); return; }
    std::cout << user_text(MessageId::UserResult,
        {{"command", "ADD"},
         {"detail", admit_member(key, kind, r->id).message}});
}

// --- Orgs (partner lane) -------------------------------------------------------

const char* org_type_name(OrgUnitType t) {
    switch (t) {
        case OrgUnitType::Organization: return "ORGANIZATION";
        case OrgUnitType::Division:     return "DIVISION";
        case OrgUnitType::Department:   return "DEPARTMENT";
        case OrgUnitType::Team:         return "TEAM";
        case OrgUnitType::Committee:    return "COMMITTEE";
        case OrgUnitType::Class:        return "CLASS";
        case OrgUnitType::Lab:          return "LAB";
        case OrgUnitType::Partner:      return "PARTNER";
    }
    return "?";
}

bool parse_org_type(const std::string& u, OrgUnitType& out) {
    static const OrgUnitType all[] = {
        OrgUnitType::Organization, OrgUnitType::Division, OrgUnitType::Department, OrgUnitType::Team,
        OrgUnitType::Committee, OrgUnitType::Class, OrgUnitType::Lab, OrgUnitType::Partner };
    for (OrgUnitType t : all) if (u == org_type_name(t)) { out = t; return true; }
    return false;
}

void user_orgs() {
    const InMemoryIdentityStore& s = identity_store();
    if (s.org_units.empty()) {
        std::cout << message_text(MessageId::UserOrgsEmpty);
        return;
    }
    std::cout << message_text(MessageId::UserOrgsHeading);
    for (const auto& o : s.org_units) {
        std::string parent_key;
        if (o.parent)
            for (const auto& p : s.org_units) if (p.id == *o.parent) parent_key = p.key;
        std::cout << user_text(MessageId::UserOrgRow,
            {{"key", o.key},
             {"name", o.name},
             {"type", org_type_name(o.type)},
             {"id", std::to_string(o.id.value())}});
        if (o.parent) std::cout << user_text(MessageId::UserOrgParent,
            {{"parent", (parent_key.empty() ? "?" : parent_key)}});
        if (o.status == EntityStatus::Retired) std::cout << message_text(MessageId::UserOrgRetired);
        else if (o.status == EntityStatus::Suspended) std::cout << message_text(MessageId::UserOrgSuspended);
        std::cout << "\n";
    }

    std::cout << message_text(MessageId::UserMemberships);
    bool any = false;
    for (const auto& m : s.members) {
        const OrgUnit* home = nullptr;
        for (const auto& a : s.assignments) {
            if (a.member != m.id || a.work.has_value() || !a.org_unit.has_value()) continue;
            for (const auto& o : s.org_units) if (o.id == *a.org_unit) home = &o;
        }
        std::cout << "  " << m.key << " -> " << (home ? home->key : message_text(MessageId::UserUnbound)) << "\n";
        if (home) any = true;
    }
    if (!any)
        std::cout << message_text(MessageId::UserNoneBound);
}

void user_org(std::istringstream& iss) {
    std::string sub;
    if (!(iss >> sub)) {
        std::cout << message_text(MessageId::UserOrgUsage);
        return;
    }
    const std::string u = upcase(sub);

    if (u == "ADD") {
        std::string key; iss >> key;
        if (key.empty()) {
            std::cout << message_text(MessageId::UserOrgAddUsage); return;
        }
        // Options come first; the first word that is not TYPE/PARENT starts the name.
        bool typed = false;
        OrgUnitType type = OrgUnitType::Partner;
        std::string parent, name, w;
        while (iss >> w) {
            const std::string uw = upcase(w);
            if (name.empty() && uw == "TYPE") {
                std::string t;
                if (!(iss >> t) || !parse_org_type(upcase(t), type)) {
                    std::cout << message_text(MessageId::UserOrgType);
                    return;
                }
                typed = true;
                continue;
            }
            if (name.empty() && uw == "PARENT") {
                if (!(iss >> parent)) { std::cout << message_text(MessageId::UserOrgParentMissing); return; }
                continue;
            }
            if (!name.empty()) name += " ";
            name += w;
        }
        const AdminResult r = (typed || !parent.empty()) ? add_org(key, name, type, parent)
                                                          : add_org(key, name);
        std::cout << user_text(MessageId::UserResult, {{"command", "ORG ADD"}, {"detail", r.message}});
        return;
    }
    if (u == "BIND") {
        std::string member, kw, org;
        iss >> member;
        if (iss >> kw) { if (upcase(kw) == "TO") iss >> org; else org = kw; }
        if (member.empty() || org.empty()) {
            std::cout << message_text(MessageId::UserOrgBindUsage); return;
        }
        std::cout << user_text(MessageId::UserResult,
            {{"command", "ORG BIND"},
             {"detail", bind_member_org(member, org).message}});
        return;
    }
    if (u == "RETIRE") {
        std::string key, kw;
        iss >> key;
        if (key.empty()) { std::cout << message_text(MessageId::UserOrgRetireUsage); return; }
        bool tree = false;
        if (iss >> kw) {
            if (upcase(kw) != "TREE") { std::cout << message_text(MessageId::UserOrgRetireUsage); return; }
            tree = true;
        }
        std::cout << user_text(MessageId::UserResult,
            {{"command", "ORG RETIRE"},
             {"detail", retire_org(key, tree).message}});
        return;
    }
    if (u == "BACKFILL") {
        std::cout << user_text(MessageId::UserResult,
            {{"command", "ORG BACKFILL"},
             {"detail", backfill_orgs().message}});
        return;
    }
    std::cout << user_text(MessageId::UserOrgUnknown, {{"command", sub}});
}

void user_request(std::istringstream& iss) {
    std::string perm, kw, member;
    iss >> perm;
    if (iss >> kw) { if (upcase(kw) == "FOR") iss >> member; }
    std::string reason, w;
    while (iss >> w) { if (!reason.empty()) reason += " "; reason += w; }
    if (perm.empty() || member.empty()) {
        std::cout << message_text(MessageId::UserRequestUsage); return;
    }
    AuthorizationId id;
    std::cout << user_text(MessageId::UserResult,
        {{"command", "REQUEST"},
         {"detail", request_permission(member, perm, reason, id).message}});
}

void user_grants(const InMemoryIdentityStore& s, bool pending_only) {
    std::cout << (pending_only ? message_text(MessageId::UserPending) : message_text(MessageId::UserGrants));
    int n = 0;
    for (const auto& g : s.grants) {
        if (pending_only && g.status != GrantStatus::Requested) continue;
        const TeamMember* m = nullptr;
        for (const auto& x : s.members) if (x.id == g.granted_to) { m = &x; break; }
        std::cout << "  #" << g.id.value() << "  " << (m ? m->key : "?")
                  << "  " << g.action_scope << "  [" << grant_status_name(g.status) << "]";
        if (g.expires_at) std::cout << user_text(MessageId::UserExpires, {{"time", std::to_string(g.expires_at)}});
        if (!g.reason.empty()) std::cout << "  \"" << g.reason << "\"";
        std::cout << "\n";
        ++n;
    }
    if (n == 0) std::cout << message_text(MessageId::UserNone);
}

void user_approve(std::istringstream& iss) {
    std::string idtok, kw;
    if (!(iss >> idtok)) { std::cout << message_text(MessageId::UserApproveUsage); return; }
    std::uint64_t hours = kDefaultGrantHours;
    if (iss >> kw && upcase(kw) == "HOURS") { std::string h; if (iss >> h) hours = std::strtoull(h.c_str(), nullptr, 10); }
    AuthorizationId id{std::strtoull(idtok.c_str(), nullptr, 10)};
    std::cout << user_text(MessageId::UserResult,
        {{"command", "APPROVE"},
         {"detail", approve_grant(id, hours).message}});
}

void user_grant_op(std::istringstream& iss, bool deny) {
    std::string idtok;
    if (!(iss >> idtok)) { std::cout << user_text(MessageId::UserDecisionUsage,
        {{"command", (deny ? "DENY" : "REVOKE")}}); return; }
    AuthorizationId id{std::strtoull(idtok.c_str(), nullptr, 10)};
    AdminResult res = deny ? deny_grant(id) : revoke_grant(id);
    std::cout << user_text(MessageId::UserResult, {{"command", deny ? "DENY" : "REVOKE"}, {"detail", res.message}});
}

void user_grant_direct(std::istringstream& iss) {
    std::string perm, kw, member, hkw;
    iss >> perm;
    if (iss >> kw && upcase(kw) == "TO") iss >> member;
    std::uint64_t hours = kDefaultGrantHours;
    if (iss >> hkw && upcase(hkw) == "HOURS") { std::string h; if (iss >> h) hours = std::strtoull(h.c_str(), nullptr, 10); }
    if (perm.empty() || member.empty()) { std::cout << message_text(MessageId::UserGrantUsage); return; }
    std::cout << user_text(MessageId::UserResult,
        {{"command", "GRANT"},
         {"detail", grant_permission_to(member, perm, hours).message}});
}

void user_ungrant(std::istringstream& iss) {
    std::string perm, kw, member;
    iss >> perm;
    if (iss >> kw && upcase(kw) == "FROM") iss >> member;
    if (perm.empty() || member.empty()) { std::cout << message_text(MessageId::UserUngrantUsage); return; }
    std::cout << user_text(MessageId::UserResult,
        {{"command", "UNGRANT"},
         {"detail", ungrant_permission_from(member, perm).message}});
}

void user_delete(std::istringstream& iss) {
    std::string key;
    if (!(iss >> key)) { std::cout << message_text(MessageId::UserDeleteUsage); return; }
    std::cout << user_text(MessageId::UserResult, {{"command", "DELETE"}, {"detail", remove_member(key).message}});
}

// --- 2c-4 enforcement surface ---

void user_whoami(const InMemoryIdentityStore& s) {
    const std::string who = acting_member_key();
    const TeamMember* m = find_member_by_key(s, who);
    const Role* r = (m && m->default_role) ? find_role_by_id(s, *m->default_role) : nullptr;
    std::cout << user_text(MessageId::UserActing, {{"member", who}});
    if (m) std::cout << user_text(MessageId::UserMemberKind,
        {{"kind", kind_name(m->kind)},
         {"role", (r ? r->name : message_text(MessageId::UserNoRole))}});
    else   std::cout << message_text(MessageId::UserUnknownActor);
    std::cout << (is_owner_member(who) ? message_text(MessageId::UserOwner) : message_text(MessageId::UserLimited)) << "\n";
    std::cout << user_text(MessageId::UserPrincipal,
        {{"member", principal_key()},
         {"authentication", (session_authenticated() ? message_text(MessageId::UserAuthenticated) : message_text(MessageId::UserUnauthenticated))}});
    if (acting_member_key() != principal_key()) std::cout << "  [sudo]";
    std::cout << "\n";
}

// --- OI-050: the secret is typed at a no-echo prompt, not on the command line ---
//
// An inline secret lands on screen, in the console buffer, in shell history and in any
// transcript pasted afterwards; the shell's '&&' comment stripping also truncates a secret
// that contains '&&'. So a LOGIN or PASSWD without one prompts for it with echo off.
//
// ONLY A HUMAN AT A CONSOLE IS ASKED. A DOTSCRIPT line, a --script run (stdin is the file),
// a piped -CommandLines run and the GUI bridge (stdin is a pipe) have nobody to answer, and a
// prompt there would hang the run. They keep the pre-OI-050 behaviour (an empty secret, which
// is what first-run bootstrap needs) and say why they did not ask.
//
// THREE TESTS, AND THE TTY TEST ALONE IS WRONG TWICE (measured 2026-12-04):
//   1. --script (what datarun -CommandLines uses) does NOT touch fd 0. main.cpp swaps
//      std::cin's streambuf for the script file, so stdin still IS the console while the
//      "next line" std::cin would read is the next SCRIPT line. A tty-only check would
//      have prompted and then eaten that line as the password. So std::cin must still
//      hold the streambuf it had at static initialisation.
//   2. On Windows _isatty() is true for the NUL device, which is what a detached or
//      tool-launched run gets as stdin. GetConsoleMode() succeeds only on a real console.
//   3. A running DOTSCRIPT: stdin is the console, but the line came from a file.
// <iostream> above guarantees std::cin is constructed before this TU's statics.
std::streambuf* const g_startup_cin_buf = std::cin.rdbuf();

bool can_prompt_for_secret() {
    if (dotscript_active()) return false;
    if (std::cin.rdbuf() != g_startup_cin_buf) return false;
#ifdef _WIN32
    DWORD mode = 0;
    const HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    return h != INVALID_HANDLE_VALUE && h != nullptr && GetConsoleMode(h, &mode) != 0;
#else
    termios t{};
    return ::isatty(STDIN_FILENO) != 0 && ::tcgetattr(STDIN_FILENO, &t) == 0;
#endif
}

// Echo is turned off for the one read and restored on every exit path, including a throw.
// If echo cannot be turned off the read is REFUSED rather than done with echo on: a prompt
// that promises no echo and then echoes is worse than no prompt.
class EchoOff {
public:
    EchoOff() {
#ifdef _WIN32
        h_ = GetStdHandle(STD_INPUT_HANDLE);
        if (h_ != INVALID_HANDLE_VALUE && h_ != nullptr && GetConsoleMode(h_, &mode_)) {
            ok_ = SetConsoleMode(h_, mode_ & ~static_cast<DWORD>(ENABLE_ECHO_INPUT)) != 0;
        }
#else
        if (::tcgetattr(STDIN_FILENO, &saved_) == 0) {
            termios quiet = saved_;
            quiet.c_lflag &= ~static_cast<tcflag_t>(ECHO);
            ok_ = ::tcsetattr(STDIN_FILENO, TCSAFLUSH, &quiet) == 0;
        }
#endif
    }
    ~EchoOff() {
        if (!ok_) return;
#ifdef _WIN32
        SetConsoleMode(h_, mode_);
#else
        ::tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved_);
#endif
    }
    bool ok() const { return ok_; }
    EchoOff(const EchoOff&) = delete;
    EchoOff& operator=(const EchoOff&) = delete;
private:
    bool ok_ = false;
#ifdef _WIN32
    HANDLE h_ = nullptr;
    DWORD mode_ = 0;
#else
    termios saved_{};
#endif
};

// Reads one line with echo off. False when echo could not be disabled or input ended.
bool read_secret_no_echo(const std::string& prompt, std::string& out) {
    out.clear();
    bool got = false;
    {
        EchoOff quiet;
        if (!quiet.ok()) return false;
        std::cout << prompt << std::flush;
        got = static_cast<bool>(std::getline(std::cin, out));
    }
    std::cout << "\n";   // the user's Enter was not echoed either
    if (!got) { std::cin.clear(); out.clear(); return false; }
    if (!out.empty() && out.back() == '\r') out.pop_back();
    return true;
}

std::string rest_of_line_trimmed(std::istringstream& iss) {
    std::string rest;
    std::getline(iss, rest);
    // trim leading spaces from the remainder (the secret may contain spaces after the first)
    std::size_t b = rest.find_first_not_of(" \t");
    return (b == std::string::npos) ? std::string() : rest.substr(b);
}

// FROM ENV <name>: a program hands over a secret that no command line, script or log then holds.
// A name that is not set gives a secret that fits nothing, never an empty one.
std::string secret_of(const std::string& rest) {
    std::istringstream words(rest);
    std::string from, env, name, more;
    if (!(words >> from >> env >> name) || (words >> more) || upcase(from) != "FROM" || upcase(env) != "ENV") return rest;
    const char* v = std::getenv(name.c_str());
    return v && *v ? std::string(v) : rest;
}

void warn_inline_secret(const char* verb) {
    if (!can_prompt_for_secret()) return;   // scripts and agent logins: no noise
    std::cout << user_text(MessageId::UserInlineWarning, {{"verb", verb}});
}

void user_login(std::istringstream& iss) {
    std::string member;
    iss >> member;
    std::string secret = secret_of(rest_of_line_trimmed(iss));
    if (member.empty()) { std::cout << message_text(MessageId::UserLoginUsage); return; }
    if (!secret.empty()) {
        warn_inline_secret("LOGIN");
    } else if (can_prompt_for_secret()) {
        if (!read_secret_no_echo(message_text(MessageId::UserPasswordPrompt), secret)) {
            std::cout << message_text(MessageId::UserLoginCancelled);
            return;
        }
    }
    const AdminResult r = login(member, secret);
    std::cout << user_text(MessageId::UserResult, {{"command", "LOGIN"}, {"detail", r.message}});
    if (r.ok) cli::user_prefs::restore_session();   // the previous member's, if one was logged in
    if (r.ok && session_must_set_password()) {
        // AIF-191: a setup code was used. The member chooses a password now, or is logged
        // straight back out; the code stays valid until a password replaces it.
        std::string pw, again;
        if (!can_prompt_for_secret() ||
            !read_secret_no_echo(message_text(MessageId::UserChoosePassword), pw) ||
            !read_secret_no_echo(message_text(MessageId::UserRepeatPassword), again)) {
            logout();
            std::cout << message_text(MessageId::UserLoginConsole);
            return;
        }
        if (pw.empty() || pw != again) {
            logout();
            std::cout << (pw.empty() ? user_text(MessageId::UserLoginEmpty, {{"member", member}})
                                      : user_text(MessageId::UserLoginMismatch, {{"member", member}}));
            return;
        }
        const AdminResult p = set_password(member, pw);
        std::cout << (p.ok ? user_text(MessageId::UserPasswordSet, {{"detail", p.message}})
                           : user_text(MessageId::UserResult, {{"command", "PASSWD"}, {"detail", p.message}}));
        if (!p.ok) logout();
        else if (!cli::run_profile::fixed_settings()) cli::user_prefs::apply_saved();
        return;
    }
    // Only at a console: a script's output must not depend on who runs it. A test or a server
    // (DOTTALK_RUN_PROFILE) keeps its own settings even at a console.
    if (r.ok && can_prompt_for_secret() && !cli::run_profile::fixed_settings())
        cli::user_prefs::apply_saved();
    if (!r.ok && secret.empty() && !can_prompt_for_secret()) {
        std::cout << message_text(MessageId::UserNoConsole);
    }
}

void user_passwd(std::istringstream& iss) {
    std::string member;
    iss >> member;
    std::string secret = secret_of(rest_of_line_trimmed(iss));
    if (member.empty()) { std::cout << message_text(MessageId::UserPasswdUsage); return; }
    if (!secret.empty()) {
        warn_inline_secret("PASSWD");
    } else if (can_prompt_for_secret()) {
        std::string again;
        if (!read_secret_no_echo(message_text(MessageId::UserNewSecret), secret) ||
            !read_secret_no_echo(message_text(MessageId::UserRepeatSecret), again)) {
            std::cout << message_text(MessageId::UserPasswdCancelled);
            return;
        }
        if (secret != again) {
            std::cout << message_text(MessageId::UserPasswdMismatch);
            return;
        }
        if (secret.empty()) {
            std::cout << message_text(MessageId::UserPasswdEmpty);
            return;
        }
    } else {
        std::cout << message_text(MessageId::UserPasswdConsole);
        return;
    }
    std::cout << user_text(MessageId::UserResult,
        {{"command", "PASSWD"},
         {"detail", set_password(member, secret).message}});
}

// Where agent and service tokens live: the same rule as tools/bbs/bbs_match.py state_root(),
// so every reader of <state>/tokens/<member>.token finds what this writes.
std::filesystem::path bbs_token_dir() {
    namespace fs = std::filesystem;
    if (const char* s = std::getenv("X64BASE_BBS_STATE"); s && *s) return fs::path(s) / "tokens";
    if (const char* l = std::getenv("LOCALAPPDATA"); l && *l)
        return fs::path(l) / "x64base" / "bbs" / "tokens";
    const char* h = std::getenv("HOME");
    return fs::path(h ? h : ".") / ".local" / "share" / "x64base" / "bbs" / "tokens";
}

// USER TOKEN <member> [SHOW]
//
// A TOKEN IS WRITTEN, NOT PRINTED (2026-12-04). A printed token lands in scrollback and in
// any transcript pasted afterwards, and on 2026-12-04 two freshly rotated service tokens
// went into a project chat exactly that way, the same day they were rotated because of a
// paste. So the default writes <state>/tokens/<member>.token and prints only the path.
// SHOW keeps the old print for the rare hand-carry to another machine.
//
// The file is opened BEFORE the token is issued: issuing rotates the member's only
// credential, so a write that fails afterwards would leave a member nobody can log in as.
// Mail a setup code with the SMTP command (src/cli/cmd_smtp.cpp), which never sees the
// mail credentials (they come from tools/notify/dottalk_with_smtp.py). True on "SMTP: OK".
// The remote tester's steps (AIF-191, 2026-12-11): Tailscale, the shared machine, the beta
// release, then BBS REMOTE SETUP against `host`. The host comes from the owner's
// HOST keyword so no machine or tailnet name is baked into the source.
void write_remote_invite_steps(std::ostream& out, const std::string& member, const std::string& host) {
    out << message_text(MessageId::UserRemoteIntro);
    out << message_text(MessageId::UserRemoteInstall);
    out << user_text(MessageId::UserRemoteShare,
        {{"host", host},
         {"port", std::to_string(dottalk::bbs::kDefaultBbsPort)}});
    out << message_text(MessageId::UserRemoteDownload);
    out << user_text(MessageId::UserRemotePassword, {{"host", host}, {"member", member}});
    out << user_text(MessageId::UserRemoteCommands, {{"host", host}, {"member", member}});
    out << message_text(MessageId::UserRemoteBugs);
}

bool mail_setup_code(xbase::DbArea& area, const std::string& member, const std::string& to,
                     const std::string& code, std::uint64_t hours, const std::string& host) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path body = fs::temp_directory_path(ec) /
        ("dottalk_invite_" + std::to_string(std::random_device{}()) + ".txt");
    {
        std::ofstream out(body, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << user_text(MessageId::UserInviteBody,
            {{"member", member},
             {"code", code},
             {"hours", std::to_string(hours)}});
        if (!host.empty()) {
            write_remote_invite_steps(out, member, host);
        } else {
            out << user_text(MessageId::UserLocalSteps, {{"member", member}});
        }
        out << message_text(MessageId::UserInviteExpired);
    }
    std::istringstream cmd("SEND FROM " + body.string() + " TO " + to + " SUBJECT " + user_text(MessageId::UserInviteSubject,
        {{"member", member}}));
    std::ostringstream captured;
    std::streambuf* old = std::cout.rdbuf(captured.rdbuf());
    try { cmd_SMTP(area, cmd); } catch (...) { std::cout.rdbuf(old); fs::remove(body, ec); throw; }
    std::cout.rdbuf(old);
    fs::remove(body, ec);
    std::cout << captured.str();
    return captured.str().find("SMTP: OK") != std::string::npos;
}

void user_invite(xbase::DbArea& area, std::istringstream& iss) {
    const auto usage = message_text(MessageId::UserInviteUsage);
    std::string member, kw, mail_to, host;
    iss >> member;
    std::uint64_t hours = kDefaultInviteHours;
    while (iss >> kw) {
        std::string v;
        const std::string k = upcase(kw);
        if (k == "HOURS" && (iss >> v)) { hours = std::strtoull(v.c_str(), nullptr, 10); continue; }
        if (k == "MAIL" && (iss >> v)) { mail_to = v; continue; }
        if (k == "HOST" && (iss >> v)) { host = v; continue; }
        std::cout << usage; return;
    }
    if (member.empty()) { std::cout << usage; return; }
    std::string code;
    const AdminResult r = issue_invite(member, hours, code);
    std::cout << user_text(MessageId::UserResult, {{"command", "INVITE"}, {"detail", r.message}});
    if (!r.ok) return;
    if (hours == 0) hours = kDefaultInviteHours;
    if (!mail_to.empty()) {
        if (mail_setup_code(area, member, mail_to, code, hours, host)) {
            std::cout << user_text(MessageId::UserInviteSent, {{"address", mail_to}});
            return;
        }
        std::cout << message_text(MessageId::UserInviteFailed);
    }
    std::cout << user_text(MessageId::UserInviteCode, {{"code", code}});
    if (!host.empty())
        std::cout << user_text(MessageId::UserInviteRemote, {{"host", host}, {"member", member}});
    else
        std::cout << user_text(MessageId::UserInviteLocal, {{"member", member}});
}

void say(const char* command, const AdminResult& r) {
    std::cout << user_text(MessageId::UserResult, {{"command", command}, {"detail", (r.ok ? "" : "refused: ") + r.message}});
}

void user_redeem(std::istringstream& iss) {
    std::string member, code;
    iss >> member >> code;
    const std::string pw = secret_of(rest_of_line_trimmed(iss));
    if (pw.empty()) { say("REDEEM", AdminResult::fail("USER REDEEM <member.key> <setup code> <new password>")); return; }
    warn_inline_secret("REDEEM");
    say("REDEEM", redeem_invite(member, code, pw));
}

void user_perm_add(std::istringstream& iss) {
    std::string key, risk;
    iss >> key >> risk;
    const std::string u = upcase(risk);
    RiskClass r = RiskClass::Medium;
    if (u == "LOW") r = RiskClass::Low;
    else if (u == "HIGH") r = RiskClass::High;
    else if (u == "CRITICAL") r = RiskClass::Critical;
    else if (!u.empty() && u != "MEDIUM") key.clear();
    if (key.empty()) { say("PERM", AdminResult::fail("USER PERM ADD <app.name> [LOW|MEDIUM|HIGH|CRITICAL]")); return; }
    say("PERM", app::add_permission(key, r));
}

void user_role(std::istringstream& iss) {
    std::string verb, a, b, c, d;
    iss >> verb >> a;
    verb = upcase(verb);
    if (verb == "SHOW" && !a.empty()) { for (const auto& line : app::show(a)) std::cout << "  " << line << "\n"; return; }
    if (verb == "ADD" && !a.empty()) { say("ROLE", app::add_role(a, rest_of_line_trimmed(iss))); return; }
    iss >> b;
    if ((verb == "ALLOW" || verb == "DISALLOW") && !b.empty()) { say("ROLE", app::allow(a, b, verb == "ALLOW")); return; }
    iss >> c >> d;
    std::string number, more, lender;
    iss >> number >> more;
    if (verb == "LEND" && upcase(more) == "FOR" && (iss >> lender)) { more.clear(); iss >> more; }
    const std::string word = upcase(b), last = upcase(d);
    std::uint64_t hours = 0;
    const bool timed = last == "HOURS" && !number.empty() && number.size() < 7 && number.find_first_not_of("0123456789") == std::string::npos
                    && (hours = std::strtoull(number.c_str(), nullptr, 10)) > 0;
    if (more.empty() && !c.empty()) {
        if (verb == "GIVE" && word == "TO" && (timed || d.empty())) { say("ROLE", app::give(a, c, hours)); return; }
        if (verb == "LEND" && word == "TO" && timed) { say("ROLE", app::lend(a, c, hours, lender)); return; }
        if (verb == "TAKE" && word == "FROM" && (d.empty() || (last == "LENT" && number.empty()))) { say("ROLE", app::take(a, c, last == "LENT")); return; }
    }
    say("ROLE", AdminResult::fail("USER ROLE SHOW <app> | ADD <role> [name] | ALLOW <role> <permission> | DISALLOW <role> <permission> | "
                                  "GIVE <role> TO <member> [HOURS n] | LEND <role> TO <member> HOURS n [FOR <member>] | TAKE <role> FROM <member> [LENT]"));
}

void user_table(std::istringstream& iss) {
    std::string verb, name, on, change, read_word, read, more;
    iss >> verb >> std::quoted(name) >> on >> change >> read_word >> read >> more;
    verb = upcase(verb);
    const std::string path = name.empty() ? name : dottalk::paths::resolve_dbf(xbase::dbNameWithExt(name)).string();
    std::error_code ec;
    const bool plain = !name.empty() && on.empty();
    const bool full = verb == "PROTECT" && upcase(on) == "CHANGE" && !change.empty() && more.empty()
                   && (read_word.empty() || (upcase(read_word) == "READ" && !read.empty()));
    if (!full && !(plain && (verb == "SHOW" || verb == "OPEN")))
        say("TABLE", AdminResult::fail("USER TABLE SHOW <table> | PROTECT <table> CHANGE <permission> [READ <permission>] | OPEN <table>"));
    else if (!std::filesystem::exists(path, ec)) say("TABLE", AdminResult::fail("there is no table " + path));
    else if (verb == "SHOW") say("TABLE", AdminResult::good(name + ": " + tables::show(path)));
    else say("TABLE", verb == "OPEN" ? tables::open(path) : tables::protect(path, change, read));
}

void user_token(std::istringstream& iss) {
    namespace fs = std::filesystem;
    std::string member, mode;
    iss >> member >> mode;
    if (member.empty()) { std::cout << message_text(MessageId::UserTokenUsage); return; }
    const bool show = (upcase(mode) == "SHOW");
    if (!mode.empty() && !show) { std::cout << message_text(MessageId::UserTokenUsage); return; }

    if (show) {
        std::string tok;
        AdminResult res = issue_token(member, tok);
        std::cout << user_text(MessageId::UserResult, {{"command", "TOKEN"}, {"detail", res.message}});
        if (res.ok) std::cout << message_text(MessageId::UserTokenOnce);
        if (res.ok) std::cout << user_text(MessageId::UserTokenShow, {{"token", tok}, {"member", member}});
        return;
    }

    // Refuse a non-owner before touching the token directory at all.
    if (auto gate = require_owner_principal(); !gate.ok) {
        std::cout << user_text(MessageId::UserResult, {{"command", "TOKEN"}, {"detail", gate.message}});
        return;
    }

    std::error_code ec;
    const fs::path dir = bbs_token_dir();
    fs::create_directories(dir, ec);
    const fs::path dest = dir / (member + ".token");
    const fs::path tmp  = dir / (member + ".token.tmp");
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) {
        std::cout << user_text(MessageId::UserTokenWriteFailed, {{"path", tmp.string()}});
        return;
    }
#ifndef _WIN32
    fs::permissions(tmp, fs::perms::owner_read | fs::perms::owner_write,
                    fs::perm_options::replace, ec);
#endif

    std::string tok;
    AdminResult res = issue_token(member, tok);
    if (!res.ok) {
        out.close();
        fs::remove(tmp, ec);
        std::cout << user_text(MessageId::UserResult, {{"command", "TOKEN"}, {"detail", res.message}});
        return;
    }
    out << tok;
    out.close();
    const bool wrote = static_cast<bool>(out);
    if (wrote) fs::rename(tmp, dest, ec);
    if (!wrote || ec) {
        fs::remove(tmp, ec);
        std::cout << user_text(MessageId::UserResult, {{"command", "TOKEN"}, {"detail", res.message}});
        std::cout << user_text(MessageId::UserTokenSaveFailed, {{"path", dest.string()}, {"member", member}});
        return;
    }
    std::cout << user_text(MessageId::UserResult, {{"command", "TOKEN"}, {"detail", res.message}});
    std::cout << user_text(MessageId::UserTokenSaved,
        {{"path", dest.string()},
         {"count", std::to_string(tok.size())}});
}

void user_as(std::istringstream& iss) {
    std::string key;
    iss >> key;                       // empty => back to the authenticated principal
    std::cout << user_text(MessageId::UserResult, {{"command", "AS"}, {"detail", act_as(key).message}});
}

void user_enforce(std::istringstream& iss) {
    std::string perm;
    iss >> perm;
    if (perm.empty()) { std::cout << message_text(MessageId::UserEnforceUsage); return; }
    Decision d = agent_decision(perm);
    std::cout << user_text(MessageId::UserEnforce,
        {{"permission", perm},
         {"member", acting_member_key()},
         {"decision", (d.allowed() ? "ALLOW" : "DENY")},
         {"reason", d.reason}});
}

// APH-5 round-trip: save the active store, reload it, and confirm the reloaded store is
// structurally identical (row counts) and resolves every member x permission to
// the same decision.
//
// AIF-179 (OI-049): owner-only, and the scratch copy goes to a private directory under the
// system temp root that is removed afterwards -- the tables carry credential hashes, so a
// caller-chosen (or persistent) location is a copy of them left wherever someone asked.
struct VerifyScratch {
    std::filesystem::path dir;
    VerifyScratch() {
        std::random_device rd;
        dir = std::filesystem::temp_directory_path() /
              ("dottalk_identity_verify_" + std::to_string(rd()) + std::to_string(rd()));
    }
    ~VerifyScratch() { std::error_code ec; std::filesystem::remove_all(dir, ec); }
    VerifyScratch(const VerifyScratch&) = delete;
    VerifyScratch& operator=(const VerifyScratch&) = delete;
};

void user_verify(const std::string& extra) {
    if (!extra.empty()) {
        std::cout << message_text(MessageId::UserVerifyPath);
        return;
    }
    if (const AdminResult g = require_owner_principal(); !g.ok) {
        std::cout << user_text(MessageId::UserVerifyRefused, {{"detail", g.message}});
        return;
    }
    VerifyScratch scratch;
    const std::string dir = scratch.dir.string();
    const InMemoryIdentityStore& seed = identity_store();

    std::string err;
    if (!save_identity_tables(seed, dir, err)) {
        std::cout << user_text(MessageId::UserVerifySaveFailed, {{"detail", err}});
        return;
    }
    InMemoryIdentityStore back;
    if (!load_identity_tables(dir, back, err)) {
        std::cout << user_text(MessageId::UserVerifyLoadFailed, {{"detail", err}});
        return;
    }

    bool ok = true;

    // (1) structural: every vector count matches.
    auto eq = [&](const char* what, std::size_t a, std::size_t b) {
        if (a != b) { ok = false; std::cout << user_text(MessageId::UserCountMismatch,
            {{"kind", what},
             {"before", std::to_string(a)},
             {"after", std::to_string(b)}}); }
    };
    eq("users", seed.users.size(), back.users.size());
    eq("members", seed.members.size(), back.members.size());
    eq("roles", seed.roles.size(), back.roles.size());
    eq("permissions", seed.permissions.size(), back.permissions.size());
    eq("role_permissions", seed.role_permissions.size(), back.role_permissions.size());
    eq("member_roles", seed.member_roles.size(), back.member_roles.size());
    eq("overrides", seed.overrides.size(), back.overrides.size());
    eq("assignments", seed.assignments.size(), back.assignments.size());
    eq("grants", seed.grants.size(), back.grants.size());

    // (2) key/id fidelity: each seed user/member id+key survives.
    for (const auto& u : seed.users) {
        const User* b = nullptr;
        for (const auto& x : back.users) if (x.id == u.id) { b = &x; break; }
        if (!b || b->key != u.key || b->profile_home_key != u.profile_home_key) {
            ok = false; std::cout << user_text(MessageId::UserProfileMismatch, {{"member", u.key}});
        }
    }

    // (3) decision fidelity: same authorize() verdict on both stores, for every
    // member x a representative permission set (covers eligible/ineligible/grant).
    RuntimeContext rt; rt.session_capable = true; rt.security_policy_allows = true;
    const char* probe_perms[] = {"git.push", "git.commit", "source.mutate", "database.read", "host.shell"};
    int decisions = 0, agree = 0;
    for (const auto& m : seed.members) {
        for (const char* pk : probe_perms) {
            const Permission* ps = find_permission_by_key(seed, pk);
            const Permission* pb = find_permission_by_key(back, pk);
            if (!ps || !pb) continue;
            Decision ds = authorize(seed, m.id, *ps, Scope{}, rt);
            Decision db = authorize(back, m.id, *pb, Scope{}, rt);
            ++decisions;
            if (ds.allowed() == db.allowed()) ++agree;
            else { ok = false; std::cout << user_text(MessageId::UserDecisionMismatch,
                {{"member", m.key},
                 {"permission", pk},
                 {"seed", std::to_string(ds.allowed())},
                 {"back", std::to_string(db.allowed())}}); }
        }
    }

    std::cout << user_text(MessageId::UserVerifySummary,
        {{"result", (ok ? "PASS" : "FAIL")},
         {"agree", std::to_string(agree)},
         {"total", std::to_string(decisions)}});
}

void list_members(const InMemoryIdentityStore& s) {
    std::cout << user_text(MessageId::UserMembers, {{"count", std::to_string(s.members.size())}});
    for (const auto& m : s.members) {
        const Role* r = m.default_role ? find_role_by_id(s, *m.default_role) : nullptr;
        std::string home = "-";
        if (m.user_id) if (const User* u = find_user_by_id(s, *m.user_id)) home = u->profile_home_key;
        std::cout << user_text(MessageId::UserMemberRow,
            {{"member", m.key},
             {"kind", kind_name(m.kind)},
             {"role", (r ? r->name : message_text(MessageId::UserNoRole))},
             {"profile", home}});
    }
}

void list_roles(const InMemoryIdentityStore& s) {
    std::cout << user_text(MessageId::UserRoles, {{"count", std::to_string(s.roles.size())}});
    for (const auto& r : s.roles) std::cout << "  " << r.name << "   (" << r.key << ")  " << r.description << "\n";
}

void list_perms(const InMemoryIdentityStore& s) {
    std::cout << user_text(MessageId::UserPermissions, {{"count", std::to_string(s.permissions.size())}});
    for (const auto& p : s.permissions)
        std::cout << "  " << p.key << (p.requires_approval ? message_text(MessageId::UserApproval) : "") << "\n";
}

void user_can(const InMemoryIdentityStore& s, const std::string& perm_key, const std::string& member_key) {
    // Refresh the grant-expiry clock first, as agent_permitted() does. Without it an
    // expired grant read ALLOW here while BANG refused the same member (2026-12-07).
    identity_refresh_clock();
    const Permission* perm = find_permission_by_key(s, perm_key);
    if (!perm) { std::cout << user_text(MessageId::UserUnknownPermission, {{"permission", perm_key}}); return; }

    const std::string mkey = member_key.empty() ? "member.derald" : member_key;
    const TeamMember* m = find_member_by_key(s, mkey);
    if (!m) { std::cout << user_text(MessageId::UserUnknownMember, {{"member", mkey}}); return; }

    RuntimeContext rt;
    rt.session_capable = true;
    // For host.* the real host-shell gate is the independent last word.
    if (perm->resource_class == "host") {
        const char* v = std::getenv("DOTTALK_ALLOW_HOST_COMMANDS");
        rt.security_policy_allows = v && *v && std::string(v) != "0";
    } else {
        rt.security_policy_allows = true;
    }

    Decision d = authorize(s, m->id, *perm, Scope{}, rt);
    std::cout << user_text(MessageId::UserCan,
        {{"permission", perm_key},
         {"member", mkey},
         {"decision", (d.allowed() ? "ALLOW" : "DENY")},
         {"reason", d.reason}});
}

} // namespace

void cmd_USER(xbase::DbArea& area, std::istringstream& iss)
{
    // A log that cannot be written stops nothing, and is not kept quiet either.
    struct Tell {
        ~Tell() {
            if (const std::string why = audit::take_problem(); !why.empty())
                std::cout << user_text(MessageId::UserResult, {{"command", "LOG"}, {"detail", "the audit log could not be written: " + why}});
        }
    } tell;
    const InMemoryIdentityStore& s = identity_store();

    std::string sub;
    if (!(iss >> sub)) { user_usage(); return; }
    const std::string u = upcase(sub);

    if (u == "USAGE" || u == "HELP" || u == "?") { user_usage(); return; }
    if (u == "LIST")   { list_members(s); return; }
    if (u == "ROLES")  { list_roles(s);   return; }
    if (u == "PERMS")  {
        std::string perms_sub; iss >> perms_sub;
        if (upcase(perms_sub) == "BACKFILL") {   // AIF-192: seed permissions an old catalog lacks
            std::cout << user_text(MessageId::UserResult,
                {{"command", "PERMS BACKFILL"},
                 {"detail", backfill_permissions().message}});
            return;
        }
        list_perms(s);
        return;
    }
    if (u == "ROLE")   { user_role(iss); return; }
    if (u == "TABLE")  { user_table(iss); return; }
    if (u == "PERM") {
        std::string verb;
        if (iss >> verb && upcase(verb) != "ADD") verb.clear();
        if (!verb.empty()) { user_perm_add(iss); return; }
    }
    if (u == "REDEEM") { user_redeem(iss); return; }
    if (u == "WHOAMI") { user_whoami(s); return; }
    if (u == "LOGIN")   { user_login(iss); return; }
    if (u == "PREF")    { cli::user_prefs::command(iss); return; }
    if (u == "LOGOUT")  { cli::user_prefs::restore_session(); std::cout << user_text(MessageId::UserResult,
        {{"command", "LOGOUT"},
         {"detail", logout().message}}); return; }
    if (u == "PASSWD")  { user_passwd(iss); return; }
    if (u == "TOKEN")   { user_token(iss); return; }
    if (u == "INVITE")  { user_invite(area, iss); return; }
    if (u == "AS")      { user_as(iss); return; }
    if (u == "ENFORCE") { user_enforce(iss); return; }
    if (u == "CAN") {
        std::string perm_key, kw, member_key;
        iss >> perm_key;
        if (iss >> kw) { if (upcase(kw) == "FOR") iss >> member_key; }
        if (perm_key.empty()) { user_usage(); return; }
        user_can(s, perm_key, member_key);
        return;
    }
    if (u == "STORE") {
        std::string verb, err;
        if (!(iss >> verb)) { user_store(); return; }
        if (upcase(verb) != "INIT") { say("STORE", AdminResult::fail("USER STORE | USER STORE INIT")); return; }
        say("STORE", init_identity_store(err) ? AdminResult::good("new member list in " + default_identity_dir()) : AdminResult::fail(err));
        return;
    }
    if (u == "ORGS")     { user_orgs(); return; }
    if (u == "ORG")      { user_org(iss); return; }
    if (u == "ADD")      { user_add(iss); return; }
    if (u == "REQUEST")  { user_request(iss); return; }
    if (u == "REQUESTS") { user_grants(s, true);  return; }
    if (u == "GRANTS")   { user_grants(s, false); return; }
    if (u == "APPROVE")  { user_approve(iss); return; }
    if (u == "DENY")     { user_grant_op(iss, true);  return; }
    if (u == "REVOKE")   { user_grant_op(iss, false); return; }
    if (u == "GRANT")    { user_grant_direct(iss); return; }
    if (u == "UNGRANT")  { user_ungrant(iss); return; }
    if (u == "DELETE")   { user_delete(iss); return; }
    if (u == "SAVE")   { std::string extra; iss >> extra; user_save(extra); return; }
    if (u == "LOAD")   { std::string dir; iss >> dir; user_load(dir.empty() ? default_identity_dir() : dir); return; }
    if (u == "VERIFY") { std::string extra; iss >> extra; user_verify(extra); return; }
    user_usage();
}
