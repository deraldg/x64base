// @dottalk.file v1
// subsystem: identity
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: AIF-045
// owner: member.derald
// status: supported

// src/identity/identity_bootstrap.cpp
// Seeds the process-wide identity store (AIF-045 2b-i). Compiled into dottalkpp via the src glob.
// Interim in-memory seed: the standard role/permission catalog + members/users reflecting the
// known profile homes. DBF-backed durability + live profile scan are 2b-ii / fast-follow.

#include "identity/table_protection.hpp"
#include "security/token_crypto.hpp"
#include "identity/identity_bootstrap.hpp"
#include "identity/audit_event.hpp"
#include "identity/identity_dbf_store.hpp"
#include "identity/identity_schema.hpp"

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace dottalk::identity {

// The standard org roster. Idempotent by key; see the header for the contract.
//
// Granularity is ONE ORG PER VENDOR, which is what makes the independence check
// useful: member.ai.claude.cowork and member.ai.codex.local land in different orgs
// and therefore read as independent of each other. Folding every outside agent into
// a single org.external would collapse independence to house-vs-everyone and no AI
// partner could ever review another's work.
//
// member.guest is deliberately UNBOUND. A guest answers to nobody we can name, so its
// ORGUNIT stays 0 -- and the independence predicate fails closed on 0, so a guest can
// never be counted independent of anyone. That is the intended reading, not an omission.
int apply_standard_orgs(InMemoryIdentityStore& s) {
    struct OrgSeed  { const char* key; const char* name; OrgUnitType type; };
    struct BindSeed { const char* member; const char* org; };

    static const OrgSeed kOrgs[] = {
        {"org.house",     "The House",              OrgUnitType::Organization},
        {"org.anthropic", "Anthropic",              OrgUnitType::Partner},
        {"org.openai",    "OpenAI",                 OrgUnitType::Partner},
        {"org.xai",       "xAI",                    OrgUnitType::Partner},
        {"org.microsoft", "Microsoft",              OrgUnitType::Partner},   // 2026-12-06 hosted Copilot
    };
    static const BindSeed kBinds[] = {
        {"member.derald",           "org.house"},
        {"member.public",           "org.house"},
        {"member.ai.claude.cowork", "org.anthropic"},
        {"member.ai.codex.local",   "org.openai"},
        {"member.ai.grok.xai",      "org.xai"},
        // 2026-12-06: hosted (web-only) partners, one org per vendor, and the house-run
        // agents and services. A member absent from a catalog is skipped, never created.
        {"member.ai.copilot.microsoft", "org.microsoft"},
        {"member.ai.chatgpt.openai",    "org.openai"},
        {"member.ai.regression",        "org.house"},
        {"member.svc.contract_audit",   "org.house"},
        {"member.svc.tracker_check",    "org.house"},
    };

    int added = 0;
    const std::uint64_t now = identity_now();

    std::uint64_t max_org = 0;
    for (const auto& o : s.org_units) max_org = std::max(max_org, o.id.value());

    int sort = 0;
    for (const auto& seed : kOrgs) {
        ++sort;
        if (find_org_by_key(s, seed.key)) continue;    // keep the existing row and its id
        OrgUnit o;
        o.id         = OrgUnitId{++max_org};
        o.key        = seed.key;
        o.type       = seed.type;
        o.name       = seed.name;
        o.status     = EntityStatus::Active;
        o.sort_order = sort;
        o.stamp.valid_from = now;
        s.org_units.push_back(std::move(o));
        ++added;
    }

    std::uint64_t max_assign = 0;
    for (const auto& a : s.assignments) max_assign = std::max(max_assign, a.id.value());

    for (const auto& b : kBinds) {
        const TeamMember* m = find_member_by_key(s, b.member);
        const OrgUnit*    o = find_org_by_key(s, b.org);
        if (!m || !o) continue;                        // absent member is not an error here

        // Already bound to some org on a membership row? Leave it alone -- a backfill
        // does not get to re-home a member the owner placed by hand.
        bool bound = false;
        for (const auto& a : s.assignments)
            if (a.member == m->id && !a.work.has_value() && a.org_unit.has_value()) { bound = true; break; }
        if (bound) continue;

        TeamAssignment a;
        a.id       = AssignmentId{++max_assign};
        a.member   = m->id;
        a.org_unit = o->id;
        a.assignment_kind = "";      // membership row: no standing. Standing is per-matter.
        a.status   = EntityStatus::Active;
        a.stamp.valid_from = now;
        s.assignments.push_back(std::move(a));
        ++added;
    }

    return added;
}

namespace {

InMemoryIdentityStore build_seed() {
    InMemoryIdentityStore s;

    // --- Roles (Contract §3.3) ---
    const RoleId MAINTAINER{1}, DEVELOPER{2}, REVIEWER{3}, TEACHER{4}, STUDENT{5},
                 AI_PARTNER{6}, PUB_OP{7}, GUEST{8};
    s.roles = {
        {MAINTAINER, "role.maintainer", "MAINTAINER", "core",     "Full authority (owner-class)", EntityStatus::Active},
        {DEVELOPER,  "role.developer",  "DEVELOPER",  "core",     "Build + propose + local mutate", EntityStatus::Active},
        {REVIEWER,   "role.reviewer",   "REVIEWER",   "core",     "Read + review",                 EntityStatus::Active},
        {TEACHER,    "role.teacher",    "TEACHER",    "campus",   "Lesson author + DB mutate",     EntityStatus::Active},
        {STUDENT,    "role.student",    "STUDENT",    "campus",   "Read-mostly learner",           EntityStatus::Active},
        {AI_PARTNER, "role.ai_partner", "AI_DEVELOPMENT_PARTNER", "ai", "Read + propose; no direct mutate", EntityStatus::Active},
        {PUB_OP,     "role.pub_op",     "PUBLICATION_OPERATOR",   "publication", "Promote/commit/push/publish", EntityStatus::Active},
        {GUEST,      "role.guest",      "GUEST",      "ai",       "Leave a message on the guestbook; nothing else", EntityStatus::Active},
    };

    // --- Permission catalog (Contract §3.4) ---  key, resource, action, risk, requires_approval
    auto P = [&](std::uint64_t id, const char* key, const char* res, const char* act,
                 RiskClass risk, bool approval) {
        s.permissions.push_back({PermissionId{id}, key, res, act, risk, approval, EntityStatus::Active});
        return PermissionId{id};
    };
    const PermissionId src_read   = P(1,  "source.read",         "source",   "read",    RiskClass::Low,      false);
    const PermissionId src_prop   = P(2,  "source.propose",      "source",   "propose", RiskClass::Low,      false);
    const PermissionId src_mut    = P(3,  "source.mutate",       "source",   "mutate",  RiskClass::High,     true);
    const PermissionId db_read    = P(4,  "database.read",       "database", "read",    RiskClass::Low,      false);
    const PermissionId db_mut     = P(5,  "database.mutate",     "database", "mutate",  RiskClass::Medium,   false);
    const PermissionId promote    = P(6,  "staging.promote",     "staging",  "promote", RiskClass::High,     true);
    const PermissionId git_commit = P(7,  "git.commit",          "git",      "commit",  RiskClass::High,     true);
    const PermissionId git_push   = P(8,  "git.push",            "git",      "push",    RiskClass::High,     true);
    const PermissionId publish    = P(9,  "website.publish",     "website",  "publish", RiskClass::High,     true);
    const PermissionId branch     = P(10, "branch.change",       "branch",   "change",  RiskClass::High,     true);
    const PermissionId user_mgr   = P(11, "user.manage",         "user",     "manage",  RiskClass::High,     true);
    const PermissionId role_asn   = P(12, "role.assign",         "role",     "assign",  RiskClass::Critical, true);
    const PermissionId auth_grant = P(13, "authorization.grant", "authorization", "grant", RiskClass::Critical, true);
    const PermissionId host_shell = P(14, "host.shell",          "host",     "shell",   RiskClass::Critical, true);
    // --- AI-BBS lane (M2/M4) ---
    const PermissionId host_egress = P(15, "host.network.egress", "host",     "egress",  RiskClass::Critical, true);
    const PermissionId bbs_read    = P(16, "bbs.read",            "bbs",      "read",    RiskClass::Low,      false);
    const PermissionId bbs_post    = P(17, "bbs.post",            "bbs",      "post",    RiskClass::Low,      false);
    const PermissionId chat_invoke = P(18, "chat.invoke",         "chat",     "invoke",  RiskClass::Medium,   false);
    // Guestbook-only "leave a message" capability (board.guestbook POSTPERM). Distinct from
    // bbs.post so a guest cannot post to any other board. Guests get ONLY this.
    const PermissionId bbs_guest   = P(19, "bbs.guest",           "bbs",      "guest",   RiskClass::Low,      false);
    // --- AIF-120: launching the product's own windowed GUI -------------------
    // Resource class "app", NOT "host". That is the whole point and it is load
    // bearing: agent_permitted() consults DOTTALK_ALLOW_HOST_COMMANDS only when
    // resource_class == "host" (identity_admin.cpp:463). Opening a first-party
    // window that ships in the same bin directory is not host shell execution,
    // and requiring the shell door for it would make a user enable arbitrary
    // command execution to see their own GUI -- a far wider grant than the act.
    //
    // Medium, no approval: it starts a process, so it is not Low; it mutates no
    // data, opens no socket and runs no user-supplied string, so it is not
    // Critical the way host.shell is.
    const PermissionId app_gui     = P(20, "app.gui",             "app",      "launch",  RiskClass::Medium,   false);
    // --- AIF-192: TALK, the house AI talk mode at the dot prompt -------------
    // Owner ruling 2026-12-11: a permission of its own, held by every HUMAN role
    // (member.public boots as STUDENT, so a fresh install can TALK), not by
    // guests and not by AI partners. Low, no approval: it talks to the local
    // model server on 127.0.0.1 only, refuses cloud models, and never runs what
    // the model says. Resource class "talk", NOT "host", so the shell door
    // (DOTTALK_ALLOW_HOST_COMMANDS) is not consulted. Daemon CHAT keeps
    // chat.invoke. An existing catalog gets this row from USER PERMS BACKFILL.
    const PermissionId talk_local  = P(21, "talk.local",          "talk",     "local",   RiskClass::Low,      false);
    // --- AIF-195: the conch, a lease lock on a shared git repository, held by the BBS daemon ---
    // conch.take: take / renew / release / wait for the conch. A COORDINATION right, not a write
    // right: it grants no git access of its own, it only says whose turn it is. Low, no approval.
    // Held by roles whose members land git work (maintainer, developer, publication operator) and
    // by AI partners, which run the landing scripts; NOT by students, reviewers or guests, so a
    // beta tester reaching the daemon over the tailnet cannot take it (ruling C-i).
    // conch.break: take the conch back from its holder. Owner only (ruling C-l); the server also
    // requires is_owner_member. An existing catalog gets both rows from USER PERMS BACKFILL.
    const PermissionId conch_take  = P(22, "conch.take",          "conch",    "take",    RiskClass::Low,      false);
    const PermissionId conch_break = P(23, "conch.break",         "conch",    "break",   RiskClass::High,     true);
    // --- AIF-196: x64base_sqld, the SQL server (ruling S-d, docs/contracts/X64BASE_SQLD_SERVER_V1.md 5) ---
    // data.sql.read: connect, catalog and SELECT on any database the server serves. Checked at
    // AUTH; a member without it gets the same opaque refusal as a wrong token. Resource class
    // "data", NOT "host", so the shell door is not consulted. Medium, no approval: it reads
    // across a socket. data.sql.write: DML and transaction control over the server (phase J5).
    // High, approval required. Both held by the owner's role only; other members get them by
    // USER GRANT, one member at a time. An existing catalog gets both rows from USER PERMS BACKFILL.
    const PermissionId sql_read    = P(24, "data.sql.read",       "data",     "sql.read",  RiskClass::Medium, false);
    const PermissionId sql_write   = P(25, "data.sql.write",      "data",     "sql.write", RiskClass::High,   true);

    auto grant_role = [&](RoleId r, std::initializer_list<PermissionId> perms) {
        for (PermissionId p : perms) s.role_permissions.push_back({r, p});
    };
    grant_role(MAINTAINER, {src_read, src_prop, src_mut, db_read, db_mut, promote, git_commit,
                            git_push, publish, branch, user_mgr, role_asn, auth_grant, host_shell,
                            host_egress, bbs_read, bbs_post, chat_invoke, app_gui, talk_local,
                            conch_take, conch_break, sql_read, sql_write});
    grant_role(DEVELOPER, {src_read, src_prop, src_mut, db_read, db_mut, git_commit, bbs_read, app_gui, talk_local, conch_take});
    grant_role(REVIEWER,  {src_read, db_read, bbs_read, app_gui, talk_local});
    grant_role(TEACHER,   {src_read, db_read, db_mut, bbs_read, app_gui, talk_local});
    grant_role(STUDENT,   {src_read, db_read, bbs_read, app_gui, talk_local});
    // AI partners: propose + board + chat; NOT source.mutate, NOT host.network.egress,
    // and NOT app.gui -- an agent should not be opening windows on someone's desktop.
    grant_role(AI_PARTNER,{src_read, src_prop, db_read, bbs_read, bbs_post, chat_invoke, conch_take});
    grant_role(PUB_OP,    {promote, git_commit, git_push, publish, bbs_read, talk_local, conch_take});
    // AIF-075: BBS READ is public. Every seeded role (incl. the guest "leave a message" role and
    // the default member.public/STUDENT identity) may read; only posting stays permission-scoped.
    grant_role(GUEST,     {bbs_guest, bbs_read});

    // --- Users seeded from the known profile homes (Contract §5) ---
    auto U = [&](std::uint64_t id, const char* key, const char* login, const char* disp,
                 const char* home, AuthKind ak) {
        User u; u.id = UserId{id}; u.key = key; u.login_name = login; u.display_name = disp;
        u.profile_home_key = home; u.auth_kind = ak; s.users.push_back(u);
        return UserId{id};
    };
    const UserId U_DERALD  = U(1, "user.derald",  "derald",  "Derald Grimwood", "derald",  AuthKind::LocalTrusted);
    const UserId U_PUBLIC  = U(2, "user.public",  "public",  "Public",          "public",  AuthKind::HumanAsserted);
    const UserId U_DEFAULT = U(3, "user.default", "default", "Default",          "default", AuthKind::LocalTrusted);
    const UserId U_USER    = U(4, "user.user",    "user",    "User",            "user",    AuthKind::LocalTrusted);
    // Service accounts for the seed AI members (token credential home; no password).
    const UserId U_AI_CLAUDE = U(5, "user.ai.claude.cowork", "claude", "Claude (Cowork)", "", AuthKind::Token);
    const UserId U_AI_CODEX  = U(6, "user.ai.codex.local",   "codex",  "Codex (local)",   "", AuthKind::Token);
    const UserId U_AI_GROK   = U(7, "user.ai.grok.xai",      "grok",   "Grok (xAI)",      "", AuthKind::Token);
    const UserId U_GUEST     = U(8, "user.guest",            "guest",  "Guest",           "", AuthKind::Token);
    // Hosted (web-only) partners, 2026-12-06: they cannot reach the daemon; replies are relayed.
    const UserId U_AI_COPILOT = U(9,  "user.ai.copilot.microsoft", "copilot", "Copilot (Microsoft)",  "", AuthKind::Token);
    const UserId U_AI_CHATGPT = U(10, "user.ai.chatgpt.openai",    "chatgpt", "ChatGPT (OpenAI web)", "", AuthKind::Token);

    // --- Members (Contract §3.2) -- humans bind a USERS row; AI members do not ---
    auto M = [&](std::uint64_t id, const char* key, MemberKind kind, UserId uid, RoleId def_role) {
        TeamMember m; m.id = TeamMemberId{id}; m.key = key; m.kind = kind; m.default_role = def_role;
        if (uid.valid()) m.user_id = uid;
        s.members.push_back(m);
        s.member_roles.push_back({TeamMemberId{id}, def_role, std::nullopt, std::nullopt});
        return TeamMemberId{id};
    };
    const TeamMemberId M_DERALD = M(1, "member.derald",           MemberKind::Human, U_DERALD,   MAINTAINER);
    (void)                        M(2, "member.ai.claude.cowork", MemberKind::AI,    U_AI_CLAUDE, AI_PARTNER);
    (void)                        M(3, "member.ai.codex.local",   MemberKind::AI,    U_AI_CODEX,  AI_PARTNER);
    (void)                        M(4, "member.public",           MemberKind::Human, U_PUBLIC,   STUDENT);
    (void)                        M(5, "member.ai.grok.xai",      MemberKind::AI,    U_AI_GROK,   AI_PARTNER);   // AIF-054
    (void)                        M(6, "member.guest",            MemberKind::External, U_GUEST,  GUEST);        // AIF-055 leave-a-message
    (void)                        M(7, "member.ai.copilot.microsoft", MemberKind::AI, U_AI_COPILOT, AI_PARTNER); // hosted, 2026-12-06
    (void)                        M(8, "member.ai.chatgpt.openai",    MemberKind::AI, U_AI_CHATGPT, AI_PARTNER); // hosted, 2026-12-06
    (void)U_DEFAULT; (void)U_USER;

    // --- Owner standing authorization: derald (MAINTAINER) is the ask-for-permission exemption. ---
    AuthorizationGrant owner;
    owner.id = AuthorizationId{1};
    owner.granted_to = M_DERALD;
    owner.requested_by = M_DERALD;
    owner.status = GrantStatus::Granted;
    owner.action_scope = "*";                 // covers every requires-approval permission
    owner.reason = "owner standing authorization (sole ask-for-permission exemption)";
    s.grants = {owner};

    // Orgs + membership assignments, from the same roster USER ORG BACKFILL applies.
    apply_standard_orgs(s);

    return s;
}

} // namespace

// AIF-192. Seed permissions an EXISTING catalog lacks, applied idempotently BY
// KEY, the permission twin of apply_standard_orgs. boot_identity_store only
// seeds when SYSUSER.dbf is absent, so a permission added to build_seed() after
// a catalog was written never reaches it; USER PERMS BACKFILL calls this.
//   - A permission whose key exists is left alone, its role bindings too: the
//     owner may have narrowed it on purpose, and a backfill does not undo that.
//   - A missing permission is appended (keeping its seed id when free) together
//     with the seed's role bindings FOR THAT PERMISSION ONLY, matched by role key.
//     A role the catalog does not have is skipped, not created.
// Returns rows added (permissions + bindings).
int apply_seed_permissions(InMemoryIdentityStore& s) {
    const InMemoryIdentityStore seed = build_seed();
    int added = 0;

    std::uint64_t max_perm = 0;
    for (const auto& p : s.permissions) max_perm = std::max(max_perm, p.id.value());

    std::vector<std::pair<PermissionId, PermissionId>> fresh;   // seed id -> catalog id
    for (const auto& sp : seed.permissions) {
        if (find_permission_by_key(s, sp.key)) continue;
        Permission p = sp;
        bool id_taken = false;
        for (const auto& q : s.permissions) if (q.id == sp.id) { id_taken = true; break; }
        if (id_taken) p.id = PermissionId{++max_perm};
        else          max_perm = std::max(max_perm, sp.id.value());
        fresh.emplace_back(sp.id, p.id);
        s.permissions.push_back(std::move(p));
        ++added;
    }

    for (const auto& rp : seed.role_permissions) {
        for (const auto& f : fresh) {
            if (!(rp.permission == f.first)) continue;
            const Role* seed_role = find_role_by_id(seed, rp.role);
            const Role* role = seed_role ? find_role_by_key(s, seed_role->key) : nullptr;
            if (!role) continue;
            s.role_permissions.push_back({role->id, f.second});
            ++added;
        }
    }
    return added;
}

// Load-or-seed boot (2b-iii). Explicit dir so all three paths are testable.
InMemoryIdentityStore boot_identity_store(const std::string& dir,
                                          StoreOrigin& origin, bool& read_only) {
    namespace fs = std::filesystem;
    read_only = false;

    // "Present" = the anchor table exists; a partial/corrupt set still counts as present
    // so we never overwrite a catalog we failed to read.
    const bool present = fs::exists(fs::path(dir) / "SYSUSER.dbf");

    if (present) {
        InMemoryIdentityStore loaded;
        std::string err;
        if (load_identity_tables(dir, loaded, err)) {
            origin = StoreOrigin::Dbf;              // authoritative, writable
            return loaded;
        }
        origin = StoreOrigin::DegradedSeed;         // unreadable -> read-only seed, DBF untouched
        read_only = true;
        return build_seed();
    }

    // Absent -> the starter list, in memory only. Nothing is written: a lost catalog must stay
    // visible as lost. init_identity_store() creates a new one on request.
    origin = StoreOrigin::Seed;
    return build_seed();
}

bool identity_catalog_ready(const std::string& dir, bool& absent, std::string& detail) {
    namespace fs = std::filesystem;
    absent = true;
    for (const auto& t : schema::all_tables()) {
        std::error_code ec;
        if (fs::exists(fs::path(dir) / (std::string(t.name) + ".dbf"), ec)) absent = false;
    }
    if (absent) { detail = "no member list in " + dir; return false; }
    InMemoryIdentityStore loaded;
    std::string err;
    if (load_identity_tables(dir, loaded, err)) return true;
    detail = "the member list in " + dir + " cannot be used (" + err + ")";
    return false;
}

namespace {
struct BootedStore {
    InMemoryIdentityStore store;
    StoreOrigin           origin = StoreOrigin::Seed;
    bool                  read_only = false;
    std::string           dir;            // where it was loaded from
    std::uint64_t         number = 0;     // identity_list_number()
};
BootedStore& booted() {
    static BootedStore b = [] {
        BootedStore x;
        x.dir = default_identity_dir();
        x.store = boot_identity_store(x.dir, x.origin, x.read_only);
        if (x.origin == StoreOrigin::Dbf) x.number = list_number_in(x.dir);
        return x;
    }();
    return b;
}
} // namespace

const InMemoryIdentityStore& identity_store() { return booted().store; }
InMemoryIdentityStore&       mutable_identity_store() { return booted().store; }
StoreOrigin identity_store_origin()            { return booted().origin; }
bool        identity_store_read_only()          { return booted().read_only; }
bool        identity_store_writable()           { return !booted().read_only; }

const char* store_origin_name(StoreOrigin o) {
    switch (o) {
        case StoreOrigin::Seed:         return "STARTER LIST (not saved; BBS INIT creates it)";
        case StoreOrigin::Dbf:          return "DBF (authoritative)";
        case StoreOrigin::DegradedSeed: return "DEGRADED (read-only seed)";
    }
    return "UNKNOWN";
}

bool init_identity_store(std::string& err) {
    BootedStore& b = booted();
    const std::string dir = default_identity_dir();
    bool absent = false;
    std::string detail;
    if (identity_catalog_ready(dir, absent, detail)) { err = "there is already a member list in " + dir; return false; }
    if (!absent) { err = detail + ". Restore it from a backup; nothing was changed"; return false; }
    if (b.origin != StoreOrigin::Seed) { err = detail + ", but this program loaded one when it started. Restore it from a backup"; return false; }
    // A fresh starter list: b.store may hold a change that persist_identity_store refused.
    InMemoryIdentityStore seed = build_seed();
    if (!save_identity_tables(seed, dir, err)) return false;
    b.store = std::move(seed);
    b.origin = StoreOrigin::Dbf;
    b.dir = dir;
    audit::record({"ROLE", "OK", "", "new member list in " + dir, {}, {}});
    return true;
}

bool persist_identity_store(std::string& err) {
    if (booted().read_only) { err = "identity store is read-only (degraded startup)"; return false; }
    if (booted().origin == StoreOrigin::Seed) {
        err = "there was no member list in " + default_identity_dir() + " when this program started. "
              "If there should be one, restore it from a backup; for a new installation run BBS INIT";
        return false;
    }
    if (!identity_store_at_home(err)) return false;
    if (!save_identity_tables(booted().store, booted().dir, err)) return false;
    booted().number = list_number_in(booted().dir);
    tables::signed_in_changed();
    return true;
}

const std::string& identity_store_dir() { return booted().dir; }

bool identity_store_at_home(std::string& err) {
    std::error_code ec;
    const std::string now = default_identity_dir();
    if (now == booted().dir || std::filesystem::equivalent(now, booted().dir, ec)) return true;
    err = "this program uses the member list in " + booted().dir + ", and SET PATH DATA now names another folder. "
          "Set it back first; nothing was changed";
    return false;
}

std::uint64_t identity_list_number() { return booted().number; }

bool number_identity_list(std::string& err) {
    BootedStore& b = booted();
    if (b.origin != StoreOrigin::Dbf) { err = "there is no saved member list here (USER STORE INIT)"; return false; }
    if (!identity_store_at_home(err)) return false;
    if (b.number == 0) b.number = list_number_in(b.dir);      // another program may have been first
    if (b.number != 0) return true;
    std::uint64_t n = 0;
    for (const std::uint8_t byte : dottalk::security::secure_random_bytes(8)) n = (n << 8) | byte;
    if (!put_list_number(b.dir, n == 0 ? 1 : n, err)) return false;
    b.number = list_number_in(b.dir);
    return b.number != 0;
}

bool reload_identity_store(std::string& err) {
    BootedStore& b = booted();
    if (b.read_only) { err = "identity store is read-only (degraded startup); not reloaded"; return false; }
    InMemoryIdentityStore fresh;
    if (b.origin == StoreOrigin::Seed) b.dir = default_identity_dir();
    if (!identity_store_at_home(err) || !load_identity_tables(b.dir, fresh, err)) return false;
    b.store = std::move(fresh);
    b.origin = StoreOrigin::Dbf;
    b.number = list_number_in(b.dir);
    tables::signed_in_changed();
    return true;
}

TeamMemberId next_member_id() {
    std::uint64_t mx = 0;
    for (const auto& m : booted().store.members) mx = std::max(mx, m.id.value());
    return TeamMemberId{mx + 1};
}

AuthorizationId next_authorization_id() {
    std::uint64_t mx = 0;
    for (const auto& g : booted().store.grants) mx = std::max(mx, g.id.value());
    return AuthorizationId{mx + 1};
}

UserId next_user_id() {
    std::uint64_t mx = 0;
    for (const auto& u : booted().store.users) mx = std::max(mx, u.id.value());
    return UserId{mx + 1};
}

std::uint64_t identity_now() {
    return static_cast<std::uint64_t>(std::time(nullptr));
}

void identity_refresh_clock() {
    booted().store.now = identity_now();
}

} // namespace dottalk::identity
