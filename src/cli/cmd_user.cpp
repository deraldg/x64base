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
//   USER PASSWD <member.key> [secret] | TOKEN <member.key> [SHOW]
//   USER INVITE <member.key> [HOURS n] [MAIL <address>] [HOST <bbs-host>]   owner: one-time setup code;
//                        the person sets their own password. MAIL sends it through SMTP (start via
//                        dottalk_with_smtp.py). HOST marks a remote member: the mail gives the
//                        Tailscale + BBS REMOTE SETUP steps against that host instead of USER LOGIN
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
#include "identity/identity_admin.hpp"
#include "bbs/bbs_client.hpp"       // AIF-191: kDefaultBbsPort for the remote invite steps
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

std::string upcase(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

const char* kind_name(MemberKind k) {
    switch (k) { case MemberKind::Human: return "HUMAN"; case MemberKind::AI: return "AI";
                 case MemberKind::Service: return "SERVICE"; default: return "EXTERNAL"; }
}

void user_usage() {
    std::cout << "Usage:\n"
              << "  USER LIST | ROLES | PERMS | WHOAMI\n"
              << "  USER PERMS BACKFILL   (owner) add seed permissions this catalog lacks\n"
              << "  USER CAN <permission.key> [FOR <member.key>]\n"
              << "                      reads grant expiry first: a lapsed grant answers DENY\n"
              << "  USER STORE          show boot origin (SEED/DBF/DEGRADED), writability, counts\n"
              << "  USER ORGS           list orgs and which member answers to which\n"
              << "  USER ORG ADD <org.key> [TYPE <type>] [PARENT <org.key>] [name]\n"
              << "  USER ORG BIND <member.key> TO <org.key> | RETIRE <org.key> [TREE] | BACKFILL\n"
              << "  USER ADD <key> [HUMAN|AI|SERVICE] [role.key]   admit a member (persisted)\n"
              << "  USER REQUEST <permission.key> FOR <member.key> [reason]   ask for limited permission\n"
              << "  USER REQUESTS | GRANTS                         list pending / all authorizations\n"
              << "  USER APPROVE <id> [HOURS n] | DENY <id> | REVOKE <id>   owner grant decisions\n"
              << "  USER GRANT <perm> TO <member> [HOURS n] | UNGRANT <perm> FROM <member>   direct owner grant\n"
              << "  USER DELETE <member.key>   remove a member (+ its roles/overrides/grants)\n"
              << "  USER LOGIN <member.key> [secret] | LOGOUT | PASSWD <member.key> [secret]\n"
              << "                      omit the secret at a console: it is asked with echo off\n"
              << "  USER TOKEN <member.key> [SHOW]   owner rotates a token into its token file (SHOW prints it)\n"
              << "  USER INVITE <member.key> [HOURS n] [MAIL <address>] [HOST <bbs-host>]   owner: one-time setup\n"
              << "                      code (default 72h); at the member's first USER LOGIN with it they choose\n"
              << "                      their own password. HOST: a remote member redeems it with BBS REMOTE SETUP\n"
              << "  USER PREF [LIST | SET <name> <value> | CLEAR <name> | APPLY]   your own saved\n"
              << "                      preferences (LANGUAGE, COLOR); a console login applies them\n"
              << "  USER AS [member.key]   owner sudo to a member (empty = back to principal)\n"
              << "  USER ENFORCE <permission.key>   enforcement decision for the acting member\n"
              << "  USER SAVE           owner: write the identity catalog to its DBF home\n"
              << "  USER LOAD [dir]     read the identity catalog back from DBF (report only)\n"
              << "  USER VERIFY         owner: APH-5 round-trip proof in a private temp dir\n"
              << "Examples:\n"
              << "  USER CAN git.push FOR member.derald\n"
              << "  USER CAN source.mutate FOR member.ai.claude.cowork\n";
}

// --- 2b-ii: DBF persistence surface (round-trip proof; boot path unchanged) ---

void print_counts(const char* label, const InMemoryIdentityStore& s) {
    std::cout << "  " << label
              << ": users="        << s.users.size()
              << " members="       << s.members.size()
              << " roles="         << s.roles.size()
              << " perms="         << s.permissions.size()
              << " role_perms="    << s.role_permissions.size()
              << " member_roles="  << s.member_roles.size()
              << " overrides="     << s.overrides.size()
              << " assignments="   << s.assignments.size()
              << " grants="        << s.grants.size() << "\n";
}

// AIF-179 (OI-049): SAVE was the one identity writer with no owner gate and no read-only
// check -- it called save_identity_tables() directly, to any path the caller named. It now
// goes through save_catalog(): authenticated owner only, refused when the store booted
// degraded, and only to the catalog's one home (the tables carry credential hashes).
void user_save(const std::string& extra) {
    if (!extra.empty()) {
        std::cout << "USER SAVE: refused: takes no path (the catalog has one home: "
                  << default_identity_dir() << ")\n";
        return;
    }
    const AdminResult r = save_catalog();
    if (!r.ok) { std::cout << "USER SAVE: refused: " << r.message << "\n"; return; }
    std::cout << "USER SAVE: " << r.message << "\n";
    print_counts("saved", identity_store());
}

void user_load(const std::string& dir) {
    InMemoryIdentityStore loaded;
    std::string err;
    if (load_identity_tables(dir, loaded, err)) {
        std::cout << "USER LOAD: read identity catalog from " << dir << "\n";
        print_counts("loaded", loaded);
    } else {
        std::cout << "USER LOAD: FAILED: " << err << "\n";
    }
}

void user_store() {
    std::cout << "Identity store\n"
              << "  origin   : " << store_origin_name(identity_store_origin()) << "\n"
              << "  writable : " << (identity_store_read_only() ? "no (degraded read-only)" : "yes") << "\n"
              << "  home     : " << default_identity_dir() << "\n";
    print_counts("active", identity_store());
}

// --- 2c: runtime administration (admit agents, grant lifecycle) ---------------

const char* grant_status_name(GrantStatus g) {
    switch (g) {
        case GrantStatus::Requested: return "requested";
        case GrantStatus::Granted:   return "granted";
        case GrantStatus::Denied:    return "denied";
        case GrantStatus::Expired:   return "expired";
        case GrantStatus::Revoked:   return "revoked";
    }
    return "?";
}

void user_add(std::istringstream& iss) {
    std::string key, tok;
    if (!(iss >> key)) { std::cout << "USER ADD <member.key> [HUMAN|AI|SERVICE] [role.key]\n"; return; }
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
    if (!r) { std::cout << "USER ADD: unknown role '" << role_key << "'\n"; return; }
    std::cout << "USER ADD: " << admit_member(key, kind, r->id).message << "\n";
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
        std::cout << "No orgs. This catalog predates the org roster -- run USER ORG BACKFILL\n"
                  << "(owner-gated) to apply the standard roster without disturbing existing rows.\n";
        return;
    }
    std::cout << "Orgs:\n";
    for (const auto& o : s.org_units) {
        std::string parent_key;
        if (o.parent)
            for (const auto& p : s.org_units) if (p.id == *o.parent) parent_key = p.key;
        std::cout << "  " << o.key << "  (" << o.name << ")  type=" << org_type_name(o.type)
                  << "  id=" << o.id.value();
        if (o.parent) std::cout << "  parent=" << (parent_key.empty() ? "?" : parent_key);
        if (o.status == EntityStatus::Retired) std::cout << "  status=RETIRED";
        else if (o.status == EntityStatus::Suspended) std::cout << "  status=SUSPENDED";
        std::cout << "\n";
    }

    std::cout << "Memberships (org_unit on the work-unset assignment):\n";
    bool any = false;
    for (const auto& m : s.members) {
        const OrgUnit* home = nullptr;
        for (const auto& a : s.assignments) {
            if (a.member != m.id || a.work.has_value() || !a.org_unit.has_value()) continue;
            for (const auto& o : s.org_units) if (o.id == *a.org_unit) home = &o;
        }
        std::cout << "  " << m.key << " -> " << (home ? home->key : "(unbound)") << "\n";
        if (home) any = true;
    }
    if (!any)
        std::cout << "  none bound; independence checks fail closed until members are bound.\n";
}

void user_org(std::istringstream& iss) {
    std::string sub;
    if (!(iss >> sub)) {
        std::cout << "  USER ORG ADD <org.key> [TYPE <type>] [PARENT <org.key>] [display name]\n"
                  << "  USER ORG BIND <member.key> TO <org.key>\n"
                  << "  USER ORG RETIRE <org.key> [TREE]\n"
                  << "  USER ORG BACKFILL\n";
        return;
    }
    const std::string u = upcase(sub);

    if (u == "ADD") {
        std::string key; iss >> key;
        if (key.empty()) {
            std::cout << "USER ORG ADD <org.key> [TYPE <type>] [PARENT <org.key>] [display name]\n"; return;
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
                    std::cout << "USER ORG ADD: TYPE needs one of ORGANIZATION DIVISION DEPARTMENT "
                                 "TEAM COMMITTEE CLASS LAB PARTNER\n";
                    return;
                }
                typed = true;
                continue;
            }
            if (name.empty() && uw == "PARENT") {
                if (!(iss >> parent)) { std::cout << "USER ORG ADD: PARENT needs an org key\n"; return; }
                continue;
            }
            if (!name.empty()) name += " ";
            name += w;
        }
        const AdminResult r = (typed || !parent.empty()) ? add_org(key, name, type, parent)
                                                          : add_org(key, name);
        std::cout << "USER ORG ADD: " << r.message << "\n";
        return;
    }
    if (u == "BIND") {
        std::string member, kw, org;
        iss >> member;
        if (iss >> kw) { if (upcase(kw) == "TO") iss >> org; else org = kw; }
        if (member.empty() || org.empty()) {
            std::cout << "USER ORG BIND <member.key> TO <org.key>\n"; return;
        }
        std::cout << "USER ORG BIND: " << bind_member_org(member, org).message << "\n";
        return;
    }
    if (u == "RETIRE") {
        std::string key, kw;
        iss >> key;
        if (key.empty()) { std::cout << "USER ORG RETIRE <org.key> [TREE]\n"; return; }
        bool tree = false;
        if (iss >> kw) {
            if (upcase(kw) != "TREE") { std::cout << "USER ORG RETIRE <org.key> [TREE]\n"; return; }
            tree = true;
        }
        std::cout << "USER ORG RETIRE: " << retire_org(key, tree).message << "\n";
        return;
    }
    if (u == "BACKFILL") {
        std::cout << "USER ORG BACKFILL: " << backfill_orgs().message << "\n";
        return;
    }
    std::cout << "USER ORG: unknown subcommand '" << sub << "'\n";
}

void user_request(std::istringstream& iss) {
    std::string perm, kw, member;
    iss >> perm;
    if (iss >> kw) { if (upcase(kw) == "FOR") iss >> member; }
    std::string reason, w;
    while (iss >> w) { if (!reason.empty()) reason += " "; reason += w; }
    if (perm.empty() || member.empty()) {
        std::cout << "USER REQUEST <permission.key> FOR <member.key> [reason]\n"; return;
    }
    AuthorizationId id;
    std::cout << "USER REQUEST: " << request_permission(member, perm, reason, id).message << "\n";
}

void user_grants(const InMemoryIdentityStore& s, bool pending_only) {
    std::cout << (pending_only ? "Pending requests:\n" : "Grants:\n");
    int n = 0;
    for (const auto& g : s.grants) {
        if (pending_only && g.status != GrantStatus::Requested) continue;
        const TeamMember* m = nullptr;
        for (const auto& x : s.members) if (x.id == g.granted_to) { m = &x; break; }
        std::cout << "  #" << g.id.value() << "  " << (m ? m->key : "?")
                  << "  " << g.action_scope << "  [" << grant_status_name(g.status) << "]";
        if (g.expires_at) std::cout << "  expires@" << g.expires_at;
        if (!g.reason.empty()) std::cout << "  \"" << g.reason << "\"";
        std::cout << "\n";
        ++n;
    }
    if (n == 0) std::cout << "  (none)\n";
}

void user_approve(std::istringstream& iss) {
    std::string idtok, kw;
    if (!(iss >> idtok)) { std::cout << "USER APPROVE <grant.id> [HOURS n]\n"; return; }
    std::uint64_t hours = kDefaultGrantHours;
    if (iss >> kw && upcase(kw) == "HOURS") { std::string h; if (iss >> h) hours = std::strtoull(h.c_str(), nullptr, 10); }
    AuthorizationId id{std::strtoull(idtok.c_str(), nullptr, 10)};
    std::cout << "USER APPROVE: " << approve_grant(id, hours).message << "\n";
}

void user_grant_op(std::istringstream& iss, bool deny) {
    std::string idtok;
    if (!(iss >> idtok)) { std::cout << "USER " << (deny ? "DENY" : "REVOKE") << " <grant.id>\n"; return; }
    AuthorizationId id{std::strtoull(idtok.c_str(), nullptr, 10)};
    AdminResult res = deny ? deny_grant(id) : revoke_grant(id);
    std::cout << "USER " << (deny ? "DENY" : "REVOKE") << ": " << res.message << "\n";
}

void user_grant_direct(std::istringstream& iss) {
    std::string perm, kw, member, hkw;
    iss >> perm;
    if (iss >> kw && upcase(kw) == "TO") iss >> member;
    std::uint64_t hours = kDefaultGrantHours;
    if (iss >> hkw && upcase(hkw) == "HOURS") { std::string h; if (iss >> h) hours = std::strtoull(h.c_str(), nullptr, 10); }
    if (perm.empty() || member.empty()) { std::cout << "USER GRANT <permission.key> TO <member.key> [HOURS n]\n"; return; }
    std::cout << "USER GRANT: " << grant_permission_to(member, perm, hours).message << "\n";
}

void user_ungrant(std::istringstream& iss) {
    std::string perm, kw, member;
    iss >> perm;
    if (iss >> kw && upcase(kw) == "FROM") iss >> member;
    if (perm.empty() || member.empty()) { std::cout << "USER UNGRANT <permission.key> FROM <member.key>\n"; return; }
    std::cout << "USER UNGRANT: " << ungrant_permission_from(member, perm).message << "\n";
}

void user_delete(std::istringstream& iss) {
    std::string key;
    if (!(iss >> key)) { std::cout << "USER DELETE <member.key>\n"; return; }
    std::cout << "USER DELETE: " << remove_member(key).message << "\n";
}

// --- 2c-4 enforcement surface ---

void user_whoami(const InMemoryIdentityStore& s) {
    const std::string who = acting_member_key();
    const TeamMember* m = find_member_by_key(s, who);
    const Role* r = (m && m->default_role) ? find_role_by_id(s, *m->default_role) : nullptr;
    std::cout << "WHOAMI: acting as " << who;
    if (m) std::cout << "  [" << kind_name(m->kind) << "]  role=" << (r ? r->name : "(none)");
    else   std::cout << "  (unknown member)";
    std::cout << (is_owner_member(who) ? "  OWNER" : "  (must ask for limited permission)") << "\n";
    std::cout << "  principal : " << principal_key()
              << (session_authenticated() ? "  (authenticated)" : "  (unauthenticated)");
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
bool read_secret_no_echo(const char* prompt, std::string& out) {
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

void warn_inline_secret(const char* verb) {
    if (!can_prompt_for_secret()) return;   // scripts and agent logins: no noise
    std::cout << "  note: that secret is now in this console's scrollback. Next time type\n"
                 "        USER " << verb << " <member.key> and enter it at the no-echo prompt.\n";
}

void user_login(std::istringstream& iss) {
    std::string member;
    iss >> member;
    std::string secret = rest_of_line_trimmed(iss);
    if (member.empty()) { std::cout << "USER LOGIN <member.key> [secret]\n"; return; }
    if (!secret.empty()) {
        warn_inline_secret("LOGIN");
    } else if (can_prompt_for_secret()) {
        if (!read_secret_no_echo("Password: ", secret)) {
            std::cout << "USER LOGIN: cancelled (could not read a secret with echo off)\n";
            return;
        }
    }
    const AdminResult r = login(member, secret);
    std::cout << "USER LOGIN: " << r.message << "\n";
    if (r.ok) cli::user_prefs::restore_session();   // the previous member's, if one was logged in
    if (r.ok && session_must_set_password()) {
        // AIF-191: a setup code was used. The member chooses a password now, or is logged
        // straight back out; the code stays valid until a password replaces it.
        std::string pw, again;
        if (!can_prompt_for_secret() ||
            !read_secret_no_echo("Choose your password: ", pw) ||
            !read_secret_no_echo("Type it again:        ", again)) {
            logout();
            std::cout << "USER LOGIN: logged out -- a password must be chosen at the console; the setup code still works\n";
            return;
        }
        if (pw.empty() || pw != again) {
            logout();
            std::cout << "USER LOGIN: logged out -- the two entries " << (pw.empty() ? "were empty" : "differ")
                      << "; run USER LOGIN " << member << " with the setup code again\n";
            return;
        }
        const AdminResult p = set_password(member, pw);
        std::cout << "USER PASSWD: " << p.message << (p.ok ? " (the setup code no longer works)" : "") << "\n";
        if (!p.ok) logout();
        else if (!cli::run_profile::fixed_settings()) cli::user_prefs::apply_saved();
        return;
    }
    // Only at a console: a script's output must not depend on who runs it. A test or a server
    // (DOTTALK_RUN_PROFILE) keeps its own settings even at a console.
    if (r.ok && can_prompt_for_secret() && !cli::run_profile::fixed_settings())
        cli::user_prefs::apply_saved();
    if (!r.ok && secret.empty() && !can_prompt_for_secret()) {
        std::cout << "  (no secret given, and this is a script or a non-console run, so there\n"
                     "   was nobody to prompt; log in at the interactive prompt instead)\n";
    }
}

void user_passwd(std::istringstream& iss) {
    std::string member;
    iss >> member;
    std::string secret = rest_of_line_trimmed(iss);
    if (member.empty()) { std::cout << "USER PASSWD <member.key> [secret]\n"; return; }
    if (!secret.empty()) {
        warn_inline_secret("PASSWD");
    } else if (can_prompt_for_secret()) {
        std::string again;
        if (!read_secret_no_echo("New secret: ", secret) ||
            !read_secret_no_echo("Repeat it:  ", again)) {
            std::cout << "USER PASSWD: cancelled (could not read a secret with echo off)\n";
            return;
        }
        if (secret != again) {
            std::cout << "USER PASSWD: cancelled (the two entries differ; nothing changed)\n";
            return;
        }
        if (secret.empty()) {
            std::cout << "USER PASSWD: cancelled (empty secret; nothing changed)\n";
            return;
        }
    } else {
        std::cout << "USER PASSWD <member.key> [secret]   (no secret given and no console to "
                     "prompt on)\n";
        return;
    }
    std::cout << "USER PASSWD: " << set_password(member, secret).message << "\n";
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
// release, then BBS REMOTE SETUP against `host`. Plain ASCII; the host comes from the owner's
// HOST keyword so no machine or tailnet name is baked into the source.
void write_remote_invite_steps(std::ostream& out, const std::string& member, const std::string& host) {
    out << "Connecting to the DotTalk++ BBS\n\n"
        << "The BBS runs on the owner's computer. You reach it over Tailscale, a private\n"
        << "network that only you and the machines shared with you can see. Nothing is\n"
        << "opened to the public internet.\n\n"
        << "Step 1 -- Install Tailscale\n"
        << "  Go to https://tailscale.com/download, install Tailscale for Windows, start it\n"
        << "  and sign in with an account of your own, using the address this mail was sent to.\n\n"
        << "Step 2 -- Accept the shared machine\n"
        << "  Tailscale will email you that a machine was shared with you. Accept it. It is\n"
        << "  the only machine of the owner's you can see, and only the BBS is reachable on it.\n"
        << "  Check it from PowerShell:\n"
        << "      Test-NetConnection " << host << " -Port " << dottalk::bbs::kDefaultBbsPort << "\n"
        << "  \"TcpTestSucceeded : True\" means you are connected. If the name does not\n"
        << "  resolve, use the 100.x.y.z address the Tailscale app shows for that machine.\n\n"
        << "Step 3 -- Install DotTalk++\n"
        << "  Download the newest beta's ...-windows-x64.zip and its .sha256 from\n"
        << "  https://github.com/deraldg/x64base/releases . Check it in PowerShell with\n"
        << "  Get-FileHash and compare with the .sha256 file, unzip it to a folder such as\n"
        << "  C:\\DotTalkpp, and run dottalkpp.exe.\n\n"
        << "Step 4 -- Set your password (once)\n"
        << "  At the dottalkpp prompt type:\n"
        << "      BBS REMOTE SETUP " << host << " " << member << "\n"
        << "  Type the setup code above (case and the dash do not matter), then choose your\n"
        << "  own password: at least 8 characters, no spaces. Nothing you type is shown.\n\n"
        << "Step 5 -- Use the BBS\n"
        << "  Next time sign in with:  BBS REMOTE LOGIN " << host << " " << member << "\n"
        << "      BBS REMOTE BOARDS                     list the boards\n"
        << "      BBS REMOTE READ <board> LAST 20       read the latest posts\n"
        << "      BBS REMOTE POST <board> SUBJECT <subject> BODY <text>\n"
        << "  BBS REMOTE on its own lists every command. Keep each post to one line.\n\n"
        << "Reporting bugs\n"
        << "  Post on the BBS, or open an issue at https://github.com/deraldg/x64base/issues .\n"
        << "  Say what you typed, what you expected, what happened, and the version shown when\n"
        << "  dottalkpp starts. Never post your password.\n\n";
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
        out << "You are invited to the x64base / DotTalk++ beta as " << member << ".\n\n"
            << "Your one-time setup code: " << code << "\n"
            << "It works once and expires in " << hours << " hours.\n\n";
        if (!host.empty()) {
            write_remote_invite_steps(out, member, host);
        } else {
            out << "To sign in for the first time:\n"
                << "  1. Start DotTalk++ (datarun.ps1) on the machine the owner set up for you.\n"
                << "  2. Type:  USER LOGIN " << member << "\n"
                << "  3. At the Password prompt, type the setup code (case and the dash do not matter).\n"
                << "  4. Choose your own password and type it again. Nobody else knows it.\n\n";
        }
        out << "If the code expires or does not work, ask the owner to send a new invite.\n";
    }
    std::istringstream cmd("SEND FROM " + body.string() + " TO " + to + " SUBJECT x64base beta invite for " + member);
    std::ostringstream captured;
    std::streambuf* old = std::cout.rdbuf(captured.rdbuf());
    try { cmd_SMTP(area, cmd); } catch (...) { std::cout.rdbuf(old); fs::remove(body, ec); throw; }
    std::cout.rdbuf(old);
    fs::remove(body, ec);
    std::cout << captured.str();
    return captured.str().find("SMTP: OK") != std::string::npos;
}

void user_invite(xbase::DbArea& area, std::istringstream& iss) {
    const char* usage = "USER INVITE <member.key> [HOURS n] [MAIL <address>] [HOST <bbs-host>]\n";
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
    std::cout << "USER INVITE: " << r.message << "\n";
    if (!r.ok) return;
    if (hours == 0) hours = kDefaultInviteHours;
    if (!mail_to.empty()) {
        if (mail_setup_code(area, member, mail_to, code, hours, host)) {
            std::cout << "USER INVITE: setup code emailed to " << mail_to << " (not shown here)\n";
            return;
        }
        std::cout << "USER INVITE: the email was NOT sent (see the SMTP line above); give the code by hand:\n";
    }
    std::cout << "  setup code: " << code << "   (shown only once; give it to the member)\n";
    if (!host.empty())
        std::cout << "  they run:   BBS REMOTE SETUP " << host << " " << member
                  << "   on their own machine, then type the code, then choose a password\n";
    else
        std::cout << "  they run:   USER LOGIN " << member << "   then type the code, then choose a password\n";
}

void user_token(std::istringstream& iss) {
    namespace fs = std::filesystem;
    std::string member, mode;
    iss >> member >> mode;
    if (member.empty()) { std::cout << "USER TOKEN <member.key> [SHOW]\n"; return; }
    const bool show = (upcase(mode) == "SHOW");
    if (!mode.empty() && !show) { std::cout << "USER TOKEN <member.key> [SHOW]\n"; return; }

    if (show) {
        std::string tok;
        AdminResult res = issue_token(member, tok);
        std::cout << "USER TOKEN: " << res.message << "\n";
        if (res.ok) std::cout << "  (store it now; it is shown only once)\n";
        if (res.ok) std::cout << "  token: " << tok << "   (login: USER LOGIN " << member << " " << tok << ")\n";
        return;
    }

    // Refuse a non-owner before touching the token directory at all.
    if (auto gate = require_owner_principal(); !gate.ok) {
        std::cout << "USER TOKEN: " << gate.message << "\n";
        return;
    }

    std::error_code ec;
    const fs::path dir = bbs_token_dir();
    fs::create_directories(dir, ec);
    const fs::path dest = dir / (member + ".token");
    const fs::path tmp  = dir / (member + ".token.tmp");
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) {
        std::cout << "USER TOKEN: refused: cannot write " << tmp.string()
                  << " (nothing rotated; the old token still works)\n";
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
        std::cout << "USER TOKEN: " << res.message << "\n";
        return;
    }
    out << tok;
    out.close();
    const bool wrote = static_cast<bool>(out);
    if (wrote) fs::rename(tmp, dest, ec);
    if (!wrote || ec) {
        fs::remove(tmp, ec);
        std::cout << "USER TOKEN: " << res.message << "\n"
                  << "  FAILED to save it to " << dest.string() << ". The member's old token no\n"
                     "  longer works; run USER TOKEN " << member << " again.\n";
        return;
    }
    std::cout << "USER TOKEN: " << res.message << "\n"
              << "  saved to " << dest.string() << " (" << tok.size()
              << " chars, no newline; not printed -- USER TOKEN <member> SHOW prints it)\n";
}

void user_as(std::istringstream& iss) {
    std::string key;
    iss >> key;                       // empty => back to the authenticated principal
    std::cout << "USER AS: " << act_as(key).message << "\n";
}

void user_enforce(std::istringstream& iss) {
    std::string perm;
    iss >> perm;
    if (perm.empty()) { std::cout << "USER ENFORCE <permission.key>\n"; return; }
    Decision d = agent_permitted(perm);
    std::cout << "ENFORCE " << perm << " as " << acting_member_key() << " : "
              << (d.allowed() ? "ALLOW" : "DENY") << "  (" << d.reason << ")\n";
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
        std::cout << "USER VERIFY: refused: takes no path (it round-trips through a private temp dir)\n";
        return;
    }
    if (const AdminResult g = require_owner_principal(); !g.ok) {
        std::cout << "USER VERIFY: refused: " << g.message << "\n";
        return;
    }
    VerifyScratch scratch;
    const std::string dir = scratch.dir.string();
    const InMemoryIdentityStore& seed = identity_store();

    std::string err;
    if (!save_identity_tables(seed, dir, err)) {
        std::cout << "USER VERIFY: save FAILED: " << err << "\n";
        return;
    }
    InMemoryIdentityStore back;
    if (!load_identity_tables(dir, back, err)) {
        std::cout << "USER VERIFY: reload FAILED: " << err << "\n";
        return;
    }

    bool ok = true;

    // (1) structural: every vector count matches.
    auto eq = [&](const char* what, std::size_t a, std::size_t b) {
        if (a != b) { ok = false; std::cout << "  MISMATCH " << what << ": " << a << " != " << b << "\n"; }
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
            ok = false; std::cout << "  MISMATCH user " << u.key << " id/key/profile not preserved\n";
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
            else { ok = false; std::cout << "  MISMATCH decision " << m.key << " / " << pk
                                         << ": seed=" << ds.allowed() << " back=" << db.allowed() << "\n"; }
        }
    }

    std::cout << "USER VERIFY: " << (ok ? "PASS" : "FAIL")
              << "  (private temp dir, removed; decisions " << agree << "/" << decisions << " agree)\n";
}

void list_members(const InMemoryIdentityStore& s) {
    std::cout << "Members (" << s.members.size() << "):\n";
    for (const auto& m : s.members) {
        const Role* r = m.default_role ? find_role_by_id(s, *m.default_role) : nullptr;
        std::string home = "-";
        if (m.user_id) if (const User* u = find_user_by_id(s, *m.user_id)) home = u->profile_home_key;
        std::cout << "  " << m.key
                  << "   [" << kind_name(m.kind) << "]"
                  << "   role=" << (r ? r->name : "(none)")
                  << "   profile=" << home << "\n";
    }
}

void list_roles(const InMemoryIdentityStore& s) {
    std::cout << "Roles (" << s.roles.size() << "):\n";
    for (const auto& r : s.roles) std::cout << "  " << r.name << "   (" << r.key << ")  " << r.description << "\n";
}

void list_perms(const InMemoryIdentityStore& s) {
    std::cout << "Permissions (" << s.permissions.size() << "):\n";
    for (const auto& p : s.permissions)
        std::cout << "  " << p.key << (p.requires_approval ? "   [requires approval]" : "") << "\n";
}

void user_can(const InMemoryIdentityStore& s, const std::string& perm_key, const std::string& member_key) {
    // Refresh the grant-expiry clock first, as agent_permitted() does. Without it an
    // expired grant read ALLOW here while BANG refused the same member (2026-12-07).
    identity_refresh_clock();
    const Permission* perm = find_permission_by_key(s, perm_key);
    if (!perm) { std::cout << "USER CAN: unknown permission '" << perm_key << "'\n"; return; }

    const std::string mkey = member_key.empty() ? "member.derald" : member_key;
    const TeamMember* m = find_member_by_key(s, mkey);
    if (!m) { std::cout << "USER CAN: unknown member '" << mkey << "'\n"; return; }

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
    std::cout << "USER CAN " << perm_key << " FOR " << mkey << " : "
              << (d.allowed() ? "ALLOW" : "DENY") << "  (" << d.reason << ")\n";
}

} // namespace

void cmd_USER(xbase::DbArea& area, std::istringstream& iss)
{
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
            std::cout << "USER PERMS BACKFILL: " << backfill_permissions().message << "\n";
            return;
        }
        list_perms(s);
        return;
    }
    if (u == "WHOAMI") { user_whoami(s); return; }
    if (u == "LOGIN")   { user_login(iss); return; }
    if (u == "PREF")    { cli::user_prefs::command(iss); return; }
    if (u == "LOGOUT")  { cli::user_prefs::restore_session(); std::cout << "USER LOGOUT: " << logout().message << "\n"; return; }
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
    if (u == "STORE")    { user_store(); return; }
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
