// @dottalk.file v1
// subsystem: identity
// layer: helper
// owns: identity admin: members, grants (incl. data.sql.read/write), verify_member_credential
// project: project.x64base.runtime
// lane: AIF-045
// owner: member.derald
// status: supported

// src/identity/identity_admin.cpp
// Runtime administration of the identity / RBAC catalog (AIF-045 2c).
// Compiled into dottalkpp via the src glob.

#include "identity/identity_admin.hpp"
#include "identity/app_roles.hpp"
#include "identity/audit_event.hpp"
#include "xbase_locks.hpp"   // AIF-144 stage 1: push the acting member to the lock layer
#include "identity/identity_bootstrap.hpp"
#include "identity/table_protection.hpp"
#include "identity/identity_dbf_store.hpp"   // AIF-179: default_identity_dir for USER SAVE
#include "security/token_crypto.hpp"     // M3: Argon2id + CSPRNG (libsodium)

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <optional>
#include <random>
#include <cctype>
#include <string>
#include <vector>

namespace dottalk::identity {

namespace {

// Forward declarations; definitions live in the session-auth section below.
std::string service_user_key(const std::string& member_key);
UserId add_member_user(InMemoryIdentityStore& s, const std::string& member_key, AuthKind kind);
std::string make_credential(const std::string& secret);
std::string gen_token();

AuthorizationGrant* find_grant(InMemoryIdentityStore& s, AuthorizationId id) {
    for (auto& g : s.grants) if (g.id == id) return &g;
    return nullptr;
}

// The permission a grant's action_scope names ("*" grants cover everything, no single perm).
const Permission* perm_of_scope(const InMemoryIdentityStore& s, const std::string& scope) {
    return find_permission_by_key(s, scope);
}

bool has_allow_override(const InMemoryIdentityStore& s, TeamMemberId m, PermissionId p) {
    for (const auto& ov : s.overrides)
        if (ov.member == m && ov.permission == p && ov.effect == OverrideEffect::Allow) return true;
    return false;
}

// Owner-only admin gate (2d): mutating identity administration requires an authenticated
// owner principal. Returns an ok result when permitted.
AdminResult require_owner() {
    if (!(session_authenticated() && is_owner_member(principal_key())))
        return AdminResult::refuse("requires an authenticated owner (USER LOGIN first)");
    return AdminResult::good("");
}

} // namespace

static AdminResult admit_member_now(const std::string& key, MemberKind kind, RoleId default_role) {
    if (auto r = app::may_admit(key, kind, default_role); !r.ok) return r;
    if (!identity_store_writable()) return AdminResult::fail("store is read-only (degraded startup)");
    InMemoryIdentityStore& s = mutable_identity_store();
    if (find_member_by_key(s, key)) return AdminResult::fail("member '" + key + "' already exists");

    TeamMember m;
    m.id = next_member_id();
    m.key = key;
    m.kind = kind;
    m.default_role = default_role;
    m.stamp.valid_from = identity_now();

    // Every admitted member gets a User row: its credential home. AI / service
    // members hold a token; a human holds a password set with USER PASSWD.
    // Until 2026-12-10 humans got none, so USER PASSWD on a human admitted
    // here failed ("has no user account to hold a credential") and the member
    // could never log in (AIF-191, measured on member.nateg / member.nates).
    m.user_id = add_member_user(s, key, kind == MemberKind::Human ? AuthKind::Password : AuthKind::Token);

    s.members.push_back(m);
    s.member_roles.push_back(MemberRole{m.id, default_role, std::nullopt, std::nullopt});

    std::string err;
    if (!persist_identity_store(err)) return AdminResult::fail("admitted but not persisted: " + err);
    return AdminResult::good("admitted member '" + key + "' (id " + std::to_string(m.id.value()) + ")");
}

// --- Orgs (partner lane) -------------------------------------------------------

AdminResult add_org(const std::string& org_key, const std::string& name) {
    // ADD without TYPE admits an outside party; the house is seeded.
    return add_org(org_key, name, OrgUnitType::Partner, "");
}

static AdminResult add_org_now(const std::string& org_key, const std::string& name,
                               OrgUnitType type, const std::string& parent_key) {
    if (auto r = require_owner(); !r.ok) return r;
    if (!identity_store_writable()) return AdminResult::fail("store is read-only (degraded startup)");
    InMemoryIdentityStore& s = mutable_identity_store();
    if (org_key.size() > 64) return AdminResult::fail("org key longer than 64 characters (SYSORG.OKEY)");

    std::optional<OrgUnitId> parent;
    if (!parent_key.empty()) {
        if (parent_key == org_key) return AdminResult::fail("an org cannot be its own parent");
        const OrgUnit* p = find_org_by_key(s, parent_key);
        if (!p) return AdminResult::fail("unknown parent org '" + parent_key + "'");
        parent = p->id;
    }
    const std::string shown = name.empty() ? org_key : name.substr(0, 48);   // SYSORG.NAME C(48)

    if (const OrgUnit* e = find_org_by_key(s, org_key)) {
        if (e->status == EntityStatus::Retired)
            return AdminResult::fail("org '" + org_key + "' is retired; refused, nothing changed");
        if (e->type == type && e->parent == parent && e->name == shown)
            return AdminResult::unchanged("org '" + org_key + "' already present, unchanged (id " +
                                     std::to_string(e->id.value()) + ")");
        return AdminResult::fail("org '" + org_key + "' already exists with a different type, parent "
                                 "or name; refused, nothing changed");
    }

    std::uint64_t mx = 0;
    for (const auto& o : s.org_units) mx = std::max(mx, o.id.value());

    OrgUnit o;
    o.id     = OrgUnitId{mx + 1};
    o.key    = org_key;
    o.name   = shown;
    o.parent = parent;
    o.type   = type;
    o.status = EntityStatus::Active;
    o.stamp.valid_from = identity_now();
    s.org_units.push_back(o);

    std::string err;
    if (!persist_identity_store(err)) return AdminResult::fail("added but not persisted: " + err);
    return AdminResult::good("added org '" + org_key + "' (id " + std::to_string(o.id.value()) + ")");
}

static AdminResult retire_org_now(const std::string& org_key, bool tree) {
    if (auto r = require_owner(); !r.ok) return r;
    if (!identity_store_writable()) return AdminResult::fail("store is read-only (degraded startup)");
    InMemoryIdentityStore& s = mutable_identity_store();
    const OrgUnit* root = find_org_by_key(s, org_key);
    if (!root) return AdminResult::fail("unknown org '" + org_key + "'");
    // The standard roster carries real parties and every membership; it is not retirable here.
    if (org_key == "org.house" || root->type == OrgUnitType::Partner)
        return AdminResult::fail("org '" + org_key + "' is a standard-roster or partner org; not retired");

    // Collect the set: the root, plus every descendant when TREE.
    std::vector<OrgUnitId> set{root->id};
    if (tree) {
        for (std::size_t i = 0; i < set.size(); ++i)
            for (const auto& o : s.org_units)
                if (o.parent && *o.parent == set[i]) set.push_back(o.id);
    } else {
        for (const auto& o : s.org_units)
            if (o.parent && *o.parent == root->id && o.status != EntityStatus::Retired)
                return AdminResult::fail("org '" + org_key + "' has active child '" + o.key +
                                         "'; retire it first or add TREE");
    }
    auto in_set = [&](const std::optional<OrgUnitId>& id) {
        if (!id) return false;
        for (const auto& x : set) if (x == *id) return true;
        return false;
    };
    for (const auto& a : s.assignments)
        if (a.status == EntityStatus::Active && in_set(a.org_unit))
            return AdminResult::fail("an active assignment still points into '" + org_key + "'; not retired");
    for (const auto& mr : s.member_roles)
        if (in_set(mr.org_scope))
            return AdminResult::fail("a role binding is still scoped to '" + org_key + "'; not retired");
    for (const auto& ov : s.overrides)
        if (in_set(ov.org_scope))
            return AdminResult::fail("an override is still scoped to '" + org_key + "'; not retired");

    const std::uint64_t now = identity_now();
    int changed = 0;
    for (auto& o : s.org_units) {
        if (!in_set(o.id) || o.status == EntityStatus::Retired) continue;
        o.status = EntityStatus::Retired;
        o.stamp.valid_through = now;
        o.stamp.row_version += 1;
        ++changed;
    }
    if (changed == 0)
        return AdminResult::unchanged("org '" + org_key + "' already retired (" + std::to_string(set.size()) +
                                 " row(s)); nothing to do");
    std::string err;
    if (!persist_identity_store(err))
        return AdminResult::fail("retired " + std::to_string(changed) + " row(s) but not persisted: " + err);
    return AdminResult::good("retired " + std::to_string(changed) + " org row(s) under '" + org_key + "'");
}

static AdminResult bind_member_org_now(const std::string& member_key, const std::string& org_key) {
    if (auto r = require_owner(); !r.ok) return r;
    if (!identity_store_writable()) return AdminResult::fail("store is read-only (degraded startup)");
    InMemoryIdentityStore& s = mutable_identity_store();

    const TeamMember* m = find_member_by_key(s, member_key);
    if (!m) return AdminResult::fail("unknown member '" + member_key + "'");
    const OrgUnit* o = find_org_by_key(s, org_key);
    if (!o) return AdminResult::fail("unknown org '" + org_key + "'");

    // Re-point the existing membership row (work unset) if there is one, else append.
    for (auto& a : s.assignments) {
        if (a.member == m->id && !a.work.has_value()) {
            a.org_unit = o->id;
            a.stamp.row_version += 1;
            std::string e;
            if (!persist_identity_store(e)) return AdminResult::fail("rebound but not persisted: " + e);
            return AdminResult::good("rebound '" + member_key + "' to '" + org_key + "'");
        }
    }

    std::uint64_t mx = 0;
    for (const auto& a : s.assignments) mx = std::max(mx, a.id.value());

    TeamAssignment a;
    a.id       = AssignmentId{mx + 1};
    a.member   = m->id;
    a.org_unit = o->id;
    a.assignment_kind = "";   // membership row carries no standing; standing is per-matter
    a.status   = EntityStatus::Active;
    a.stamp.valid_from = identity_now();
    s.assignments.push_back(a);

    std::string err;
    if (!persist_identity_store(err)) return AdminResult::fail("bound but not persisted: " + err);
    return AdminResult::good("bound '" + member_key + "' to '" + org_key + "'");
}

static AdminResult backfill_orgs_now() {
    if (auto r = require_owner(); !r.ok) return r;
    if (!identity_store_writable()) return AdminResult::fail("store is read-only (degraded startup)");

    const int added = apply_standard_orgs(mutable_identity_store());
    if (added == 0) return AdminResult::unchanged("standard org roster already present; nothing to do");

    std::string err;
    if (!persist_identity_store(err))
        return AdminResult::fail("backfilled " + std::to_string(added) + " row(s) but not persisted: " + err);
    return AdminResult::good("backfilled " + std::to_string(added) + " row(s) (orgs + memberships)");
}

static AdminResult backfill_permissions_now() {
    if (auto r = require_owner(); !r.ok) return r;
    if (!identity_store_writable()) return AdminResult::fail("store is read-only (degraded startup)");

    const int added = apply_seed_permissions(mutable_identity_store());
    if (added == 0) return AdminResult::unchanged("every seed permission already present; nothing to do");

    std::string err;
    if (!persist_identity_store(err))
        return AdminResult::fail("backfilled " + std::to_string(added) + " row(s) but not persisted: " + err);
    return AdminResult::good("backfilled " + std::to_string(added) + " row(s) (permissions + role bindings)");
}

static AdminResult request_permission_now(const std::string& member_key, const std::string& perm_key,
                               const std::string& reason, AuthorizationId& out_id) {
    out_id = AuthorizationId{};
    // A request may be filed by the authenticated owner (on behalf) or the member itself.
    if (!(session_authenticated() && (is_owner_member(principal_key()) || principal_key() == member_key)))
        return AdminResult::refuse("USER REQUEST requires authentication as the owner or the member");
    if (!identity_store_writable()) return AdminResult::fail("store is read-only (degraded startup)");
    InMemoryIdentityStore& s = mutable_identity_store();

    const TeamMember* m = find_member_by_key(s, member_key);
    if (!m) return AdminResult::fail("unknown member '" + member_key + "'");
    const Permission* p = find_permission_by_key(s, perm_key);
    if (!p) return AdminResult::fail("unknown permission '" + perm_key + "'");

    AuthorizationGrant g;
    g.id = next_authorization_id();
    g.requested_by = m->id;
    g.granted_to   = m->id;
    g.action_scope = perm_key;
    g.risk = p->risk;
    g.status = GrantStatus::Requested;
    g.reason = reason;
    s.grants.push_back(g);
    out_id = g.id;

    std::string err;
    if (!persist_identity_store(err)) return AdminResult::fail("requested but not persisted: " + err);
    return AdminResult::good("request " + std::to_string(g.id.value()) + ": " + member_key +
                             " asks for " + perm_key);
}

static AdminResult approve_grant_now(AuthorizationId id, std::uint64_t hours) {
    if (auto r = require_owner(); !r.ok) return r;
    if (!identity_store_writable()) return AdminResult::fail("store is read-only (degraded startup)");
    InMemoryIdentityStore& s = mutable_identity_store();

    AuthorizationGrant* g = find_grant(s, id);
    if (!g) return AdminResult::fail("no grant #" + std::to_string(id.value()));
    if (g->status != GrantStatus::Requested)
        return AdminResult::fail("grant #" + std::to_string(id.value()) + " is not pending");

    const std::uint64_t now = identity_now();
    g->status     = GrantStatus::Granted;
    g->granted_at = now;
    g->expires_at = hours ? now + hours * 3600ULL : 0;   // 0 = no expiry

    // Mint the eligibility override for the named permission (skip "*" wildcard grants).
    if (const Permission* p = perm_of_scope(s, g->action_scope)) {
        if (!has_allow_override(s, g->granted_to, p->id))
            s.overrides.push_back(MemberPermissionOverride{
                g->granted_to, p->id, OverrideEffect::Allow, std::nullopt, std::nullopt});
    }

    std::string err;
    if (!persist_identity_store(err)) return AdminResult::fail("approved but not persisted: " + err);
    std::string until = g->expires_at ? (" until +" + std::to_string(hours) + "h") : " (no expiry)";
    return AdminResult::good("approved grant #" + std::to_string(id.value()) + until);
}

static AdminResult deny_grant_now(AuthorizationId id) {
    if (auto r = require_owner(); !r.ok) return r;
    if (!identity_store_writable()) return AdminResult::fail("store is read-only (degraded startup)");
    InMemoryIdentityStore& s = mutable_identity_store();
    AuthorizationGrant* g = find_grant(s, id);
    if (!g) return AdminResult::fail("no grant #" + std::to_string(id.value()));
    g->status = GrantStatus::Denied;
    std::string err;
    if (!persist_identity_store(err)) return AdminResult::fail("denied but not persisted: " + err);
    return AdminResult::good("denied grant #" + std::to_string(id.value()));
}

static AdminResult revoke_grant_now(AuthorizationId id) {
    if (auto r = require_owner(); !r.ok) return r;
    if (!identity_store_writable()) return AdminResult::fail("store is read-only (degraded startup)");
    InMemoryIdentityStore& s = mutable_identity_store();
    AuthorizationGrant* g = find_grant(s, id);
    if (!g) return AdminResult::fail("no grant #" + std::to_string(id.value()));

    g->status = GrantStatus::Revoked;
    // Drop the minted eligibility override so the capability is fully withdrawn.
    if (const Permission* p = perm_of_scope(s, g->action_scope)) {
        const TeamMemberId who = g->granted_to;
        const PermissionId pid = p->id;
        s.overrides.erase(std::remove_if(s.overrides.begin(), s.overrides.end(),
            [&](const MemberPermissionOverride& ov) {
                return ov.member == who && ov.permission == pid && ov.effect == OverrideEffect::Allow;
            }), s.overrides.end());
    }

    std::string err;
    if (!persist_identity_store(err)) return AdminResult::fail("revoked but not persisted: " + err);
    return AdminResult::good("revoked grant #" + std::to_string(id.value()));
}

static AdminResult grant_permission_to_now(const std::string& member_key, const std::string& perm_key,
                                std::uint64_t hours) {
    if (auto r = require_owner(); !r.ok) return r;
    if (!identity_store_writable()) return AdminResult::fail("store is read-only (degraded startup)");
    InMemoryIdentityStore& s = mutable_identity_store();
    const TeamMember* m = find_member_by_key(s, member_key);
    if (!m) return AdminResult::fail("unknown member '" + member_key + "'");
    const Permission* p = find_permission_by_key(s, perm_key);
    if (!p) return AdminResult::fail("unknown permission '" + perm_key + "'");

    const std::uint64_t now = identity_now();
    if (!has_allow_override(s, m->id, p->id))
        s.overrides.push_back(MemberPermissionOverride{
            m->id, p->id, OverrideEffect::Allow, std::nullopt, std::nullopt});

    AuthorizationGrant g;
    g.id = next_authorization_id();
    g.requested_by = m->id;
    g.granted_to   = m->id;
    g.action_scope = perm_key;
    g.risk = p->risk;
    g.status = GrantStatus::Granted;
    g.granted_at = now;
    g.expires_at = hours ? now + hours * 3600ULL : 0;
    g.reason = "direct owner grant";
    s.grants.push_back(g);

    std::string err;
    if (!persist_identity_store(err)) return AdminResult::fail("granted but not persisted: " + err);
    std::string until = g.expires_at ? (" (+" + std::to_string(hours) + "h)") : " (no expiry)";
    return AdminResult::good("granted " + perm_key + " to " + member_key + until);
}

static AdminResult ungrant_permission_from_now(const std::string& member_key, const std::string& perm_key) {
    if (auto r = require_owner(); !r.ok) return r;
    if (!identity_store_writable()) return AdminResult::fail("store is read-only (degraded startup)");
    InMemoryIdentityStore& s = mutable_identity_store();
    const TeamMember* m = find_member_by_key(s, member_key);
    if (!m) return AdminResult::fail("unknown member '" + member_key + "'");
    const Permission* p = find_permission_by_key(s, perm_key);
    if (!p) return AdminResult::fail("unknown permission '" + perm_key + "'");

    const TeamMemberId who = m->id;
    const PermissionId pid = p->id;
    s.overrides.erase(std::remove_if(s.overrides.begin(), s.overrides.end(),
        [&](const MemberPermissionOverride& ov) {
            return ov.member == who && ov.permission == pid && ov.effect == OverrideEffect::Allow;
        }), s.overrides.end());
    for (auto& g : s.grants)
        if (g.granted_to == who && g.action_scope == perm_key && g.status == GrantStatus::Granted)
            g.status = GrantStatus::Revoked;

    std::string err;
    if (!persist_identity_store(err)) return AdminResult::fail("ungranted but not persisted: " + err);
    return AdminResult::good("ungranted " + perm_key + " from " + member_key);
}

static AdminResult issue_token_now(const std::string& member_key, std::string& out_token) {
    out_token.clear();
    if (auto r = require_owner(); !r.ok) return r;
    if (!identity_store_writable()) return AdminResult::fail("store is read-only (degraded startup)");
    InMemoryIdentityStore& s = mutable_identity_store();
    const TeamMember* m = find_member_by_key(s, member_key);
    if (!m) return AdminResult::fail("unknown member '" + member_key + "'");

    // Ensure a credential-home User exists (older AI members admitted before service users).
    UserId uid;
    if (m->user_id) {
        uid = *m->user_id;
    } else {
        User su;
        su.id = next_user_id();
        su.key = service_user_key(member_key);
        su.login_name = member_key;
        su.display_name = member_key;
        su.auth_kind = AuthKind::Token;
        su.status = EntityStatus::Active;
        su.stamp.valid_from = identity_now();
        uid = su.id;
        s.users.push_back(su);
        for (auto& mm : s.members) if (mm.id == m->id) mm.user_id = uid;
    }

    const std::string token = gen_token();
    for (auto& uu : s.users) if (uu.id == uid) uu.credential_ref = make_credential(token);

    std::string err;
    if (!persist_identity_store(err)) return AdminResult::fail("issued but not persisted: " + err);
    out_token = token;
    return AdminResult::good("issued token for '" + member_key + "' (any earlier token for it no longer works)");
}

static AdminResult remove_member_now(const std::string& member_key) {
    if (auto r = require_owner(); !r.ok) return r;
    if (!identity_store_writable()) return AdminResult::fail("store is read-only (degraded startup)");
    if (is_owner_member(member_key)) return AdminResult::fail("refusing to remove owner-class member '" + member_key + "'");
    InMemoryIdentityStore& s = mutable_identity_store();
    const TeamMember* m = find_member_by_key(s, member_key);
    if (!m) return AdminResult::fail("unknown member '" + member_key + "'");
    const TeamMemberId who = m->id;

    // First, while refusing is still clean: the id may be given to the next member admitted.
    std::string pref_err;
    if (!clear_member_prefs(identity_store_dir(), who, identity_now(), pref_err))
        return AdminResult::fail("not removed: the member's saved preferences could not be cleared: " + pref_err);

    s.member_roles.erase(std::remove_if(s.member_roles.begin(), s.member_roles.end(),
        [&](const MemberRole& mr) { return mr.member == who; }), s.member_roles.end());
    s.overrides.erase(std::remove_if(s.overrides.begin(), s.overrides.end(),
        [&](const MemberPermissionOverride& ov) { return ov.member == who; }), s.overrides.end());
    s.grants.erase(std::remove_if(s.grants.begin(), s.grants.end(),
        [&](const AuthorizationGrant& g) { return g.granted_to == who || g.requested_by == who; }), s.grants.end());
    // The next member admitted may get this id, and must not get this one's org or password.
    s.assignments.erase(std::remove_if(s.assignments.begin(), s.assignments.end(),
        [&](const TeamAssignment& a) { return a.member == who; }), s.assignments.end());
    if (m->user_id) {
        const UserId uid = *m->user_id;
        s.users.erase(std::remove_if(s.users.begin(), s.users.end(),
            [&](const User& u) { return u.id == uid; }), s.users.end());
    }
    s.members.erase(std::remove_if(s.members.begin(), s.members.end(),
        [&](const TeamMember& x) { return x.id == who; }), s.members.end());

    std::string err;
    if (!persist_identity_store(err)) return AdminResult::fail("removed but not persisted: " + err);
    return AdminResult::good("removed member '" + member_key + "'");
}

// --- Session authentication (2d) -----------------------------------------------

namespace {

constexpr const char* kAnon = "member.public";   // low-privilege boot identity

std::string g_principal    = kAnon;
std::string g_acting       = kAnon;
bool        g_authenticated = false;
bool        g_must_set_pw   = false;   // AIF-191: logged in with a setup code, no password yet

// A pending invite is stored as INVITE:<expiry epoch>:<Argon2id of the code>.
constexpr const char* kInvitePrefix = "INVITE:";

bool is_invite_credential(const std::string& cred) { return cred.rfind(kInvitePrefix, 0) == 0; }

// Codes are typed by people: case, spaces and dashes do not matter.
std::string normalize_code(const std::string& in) {
    std::string out;
    for (char c : in) {
        if (c == '-' || c == ' ' || c == '\t') continue;
        out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    }
    return out;
}

// Non-cryptographic salted local hash (FNV-1a-64). Honest obfuscation-grade only.
std::string fnv_hex(const std::string& salt, const std::string& secret) {
    std::uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : salt)   { h ^= c; h *= 1099511628211ULL; }
    for (unsigned char c : secret) { h ^= c; h *= 1099511628211ULL; }
    char buf[17];
    std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(h));
    return std::string(buf);
}

// Gold standard (M3): Argon2id credential hashing via libsodium (dottalk::security).
std::string make_credential(const std::string& secret) {
    return dottalk::security::make_credential(secret);   // "$argon2id$..." PHC string
}

bool verify_credential(const std::string& stored, const std::string& secret) {
    if (dottalk::security::is_argon2_credential(stored))     // new Argon2id format
        return dottalk::security::verify_credential(stored, secret);
    // legacy FNV fallback (transitional -- re-run USER PASSWD / USER TOKEN to upgrade)
    const auto pos = stored.find('$');
    if (pos == std::string::npos) return false;
    return fnv_hex(stored.substr(0, pos), secret) == stored.substr(pos + 1);
}

// A 256-bit opaque token (OS CSPRNG, base64url) for owner-issued agent credentials.
std::string gen_token() {
    return dottalk::security::gen_token();
}

// Derive a service-user key from a member key: member.ai.foo -> user.ai.foo.
std::string service_user_key(const std::string& member_key) {
    if (member_key.rfind("member.", 0) == 0) return "user." + member_key.substr(7);
    return "user." + member_key;
}

// Create the User row (credential home) for a member and return its id.
UserId add_member_user(InMemoryIdentityStore& s, const std::string& member_key, AuthKind kind) {
    User u;
    u.id = next_user_id();
    u.key = service_user_key(member_key);
    u.login_name = member_key;
    u.display_name = member_key;
    u.auth_kind = kind;
    u.status = EntityStatus::Active;
    u.stamp.valid_from = identity_now();
    s.users.push_back(u);
    return u.id;
}

// The User account (credential home) behind a member, or nullptr when it has none.
const User* user_of_member(const InMemoryIdentityStore& s, const std::string& member_key) {
    const TeamMember* m = find_member_by_key(s, member_key);
    if (!m || !m->user_id) return nullptr;
    return find_user_by_id(s, *m->user_id);
}

bool any_credential_set(const InMemoryIdentityStore& s) {
    for (const auto& u : s.users) if (!u.credential_ref.empty()) return true;
    return false;
}

} // namespace

const std::string& principal_key()   { return g_principal; }
bool session_authenticated()         { return g_authenticated; }
bool session_must_set_password()      { return g_authenticated && g_must_set_pw; }

const std::string& acting_member_key() { return g_acting; }

// AIF-144 stage 1. ONE WRITER FOR g_acting, and it pushes the value to the
// lock layer so a held lock records WHO took it.
//
// Before this there were SIX direct assignments to g_acting -- here, two in
// login(), one in logout(), and two in act_as(). Six writers of one variable is
// the shape this house keeps finding; routing them through one place is the
// point of the identity lane, not a side effect of it.
//
// The push is one-way and the dependency points one way with it: identity knows
// about xbase, xbase knows nothing about identity. `xbase::locks` stores the
// string and never resolves it.
static void assign_acting(const std::string& key) {
    g_acting = key.empty() ? std::string(kAnon) : key;
    xbase::locks::set_current_member(g_acting);
    tables::signed_in_changed();
}

void set_acting_member(const std::string& key) { assign_acting(key); }

// Single source of truth for authorship attribution (AIF-075). The socket server and the
// interactive CLI both resolve the posting author through this, so a post can never be written
// with a fabricated author-zero while a real member is acting.
bool current_member(std::uint64_t& id_out, int& kind_out) {
    const InMemoryIdentityStore& s = identity_store();
    const TeamMember* m = find_member_by_key(s, acting_member_key());
    if (!m) { id_out = 0; kind_out = 0; return false; }
    id_out   = m->id.value();
    kind_out = static_cast<int>(m->kind);
    return true;
}

bool bootstrap_login_permitted(bool store_degraded, LoginChannel channel) {
    return channel == LoginChannel::Console && !store_degraded;
}

CredentialCheck verify_member_credential(const std::string& member_key, const std::string& secret,
                                         LoginChannel channel) {
    CredentialCheck r;
    r.member_key = member_key;
    auto refuse = [&](std::string why) { r.ok = false; r.reason = std::move(why); return r; };
    const InMemoryIdentityStore& s = identity_store();
    const TeamMember* m = find_member_by_key(s, member_key);
    if (!m) return refuse("unknown member '" + member_key + "'");
    if (!m->user_id) return refuse("'" + member_key + "' has no login account (AI/service) — owner may USER AS it");
    const User* u = find_user_by_id(s, *m->user_id);
    if (!u) return refuse("no user account for '" + member_key + "'");
    if (m->status != EntityStatus::Active || u->status != EntityStatus::Active)
        return refuse("'" + member_key + "' is not active");

    if (is_invite_credential(u->credential_ref)) {
        const std::string& c = u->credential_ref;
        const std::size_t colon = c.find(':', std::char_traits<char>::length(kInvitePrefix));
        if (colon == std::string::npos) return refuse("'" + member_key + "' has a damaged setup code; ask the owner for a new USER INVITE");
        const std::uint64_t expires = std::strtoull(c.substr(7, colon - 7).c_str(), nullptr, 10);
        if (channel == LoginChannel::Socket)
            return refuse("a setup code works only at the console, where the new password can be asked for");
        if (identity_now() > expires)
            return refuse("the setup code for '" + member_key + "' has expired; ask the owner for a new USER INVITE");
        if (!verify_credential(c.substr(colon + 1), normalize_code(secret)))
            return refuse("authentication failed for '" + member_key + "'");
        r.ok = true; r.kind = CredentialKind::SetupCode; return r;
    }
    if (u->credential_ref.empty()) {
        // Bootstrap (credential-less) login is owner-only (first-run local trust). A
        // non-owner -- including an AI service account -- needs an owner-issued credential.
        if (!is_owner_member(member_key))
            return refuse("'" + member_key + "' has no credential set — the owner must set one "
                          "(USER PASSWD for humans, USER TOKEN for agents)");
        // AIF-179 (OI-049): first-run trust is local and needs a store that booted readable.
        if (!bootstrap_login_permitted(identity_store_origin() == StoreOrigin::DegradedSeed, channel))
            return refuse("'" + member_key + "' has no credential set and bootstrap login is refused "
                          "here (socket, or degraded startup); set a credential from a healthy console");
        r.ok = true; r.kind = CredentialKind::Bootstrap; return r;
    }
    if (!verify_credential(u->credential_ref, secret))
        return refuse("authentication failed for '" + member_key + "'");
    r.ok = true; r.kind = CredentialKind::Password; return r;
}

static AdminResult login_now(const std::string& member_key, const std::string& secret, LoginChannel channel) {
    // One check (ruling S-c): verify_member_credential decides; login only sets the session.
    const CredentialCheck chk = verify_member_credential(member_key, secret, channel);
    if (!chk.ok) return AdminResult::fail(chk.reason);
    g_principal = member_key; assign_acting(member_key); g_authenticated = true;
    switch (chk.kind) {
        case CredentialKind::SetupCode:
            g_must_set_pw = true;
            return AdminResult::good("setup code accepted for " + member_key + " -- choose your own password now");
        case CredentialKind::Bootstrap:
            return AdminResult::good("logged in as " + member_key + " (bootstrap: no password set — run USER PASSWD to secure)");
        case CredentialKind::Password:
            break;
    }
    return AdminResult::good("logged in as " + member_key);
}

static AdminResult logout_now() {
    g_principal = kAnon; assign_acting(kAnon); g_authenticated = false; g_must_set_pw = false;
    return AdminResult::good("logged out (now " + std::string(kAnon) + ")");
}

static AdminResult set_password_now(const std::string& member_key, const std::string& secret) {
    if (!identity_store_writable()) return AdminResult::fail("store is read-only (degraded startup)");
    InMemoryIdentityStore& s = mutable_identity_store();
    // Authorization: authenticated owner, authenticated self, or fresh-system bootstrap
    // (no credential anywhere yet + setting an owner-class account from the console).
    const bool by_owner = g_authenticated && is_owner_member(g_principal);
    const bool by_self  = g_authenticated && g_principal == member_key;
    const bool bootstrap = !any_credential_set(s) && is_owner_member(member_key);
    if (!(by_owner || by_self || bootstrap))
        return AdminResult::refuse("not authorized to set the credential for '" + member_key + "'");

    const User* u = user_of_member(s, member_key);
    if (!u && by_owner) {
        // Repair a human admitted before every member got a User row (2026-12-10).
        for (auto& mm : s.members) {
            if (mm.key == member_key && mm.kind == MemberKind::Human) {
                mm.user_id = add_member_user(s, member_key, AuthKind::Password);
                break;
            }
        }
        u = user_of_member(s, member_key);
    }
    if (!u) return AdminResult::fail("'" + member_key + "' has no user account to hold a credential");

    for (auto& uu : s.users) if (uu.id == u->id) { uu.credential_ref = make_credential(secret); break; }
    std::string err;
    if (!persist_identity_store(err)) return AdminResult::fail("set but not persisted: " + err);
    if (by_self) g_must_set_pw = false;   // a setup code is burned by the password replacing it
    return AdminResult::good("password set for '" + member_key + "'");
}

static AdminResult issue_invite_now(const std::string& member_key, std::uint64_t hours, std::string& out_code) {
    out_code.clear();
    if (auto r = app::may_invite(member_key); !r.ok) return r;
    if (!identity_store_writable()) return AdminResult::fail("store is read-only (degraded startup)");
    if (is_owner_member(member_key)) return AdminResult::fail("an owner-class account is not invited; it sets its own password");
    InMemoryIdentityStore& s = mutable_identity_store();
    TeamMember* m = nullptr;
    for (auto& mm : s.members) if (mm.key == member_key) { m = &mm; break; }
    if (!m) return AdminResult::fail("unknown member '" + member_key + "'");
    if (m->kind != MemberKind::Human)
        return AdminResult::fail("'" + member_key + "' is not a person; agents get USER TOKEN");
    if (!m->user_id) m->user_id = add_member_user(s, member_key, AuthKind::Password);
    if (hours == 0) hours = kDefaultInviteHours;

    // 10 characters from a 32-symbol alphabet without look-alikes (no 0/O, 1/I): 50 bits
    // from the CSPRNG, uniform because 256 is a multiple of 32.
    static const char kAlpha32[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    static_assert(sizeof kAlpha32 - 1 == 32, "setup-code alphabet must have 32 symbols");
    const std::vector<std::uint8_t> bytes = dottalk::security::secure_random_bytes(10);
    if (bytes.size() < 10) return AdminResult::fail("could not draw a setup code; try again");
    std::string code;
    for (std::uint8_t b : bytes) code.push_back(kAlpha32[b % 32]);
    const std::uint64_t expires = identity_now() + hours * 3600ULL;
    const std::string cred = std::string(kInvitePrefix) + std::to_string(expires) + ":" + make_credential(code);
    for (auto& uu : s.users) if (uu.id == *m->user_id) { uu.credential_ref = cred; break; }
    std::string err;
    if (!persist_identity_store(err)) return AdminResult::fail("issued but not persisted: " + err);
    out_code = code.substr(0, 5) + "-" + code.substr(5);
    return AdminResult::good("setup code issued for '" + member_key + "', valid " + std::to_string(hours) +
                             "h; any earlier password or code for it no longer works");
}

static AdminResult redeem_invite_now(const std::string& member_key, const std::string& code,
                          const std::string& new_password) {
    static const AdminResult kRefused = [] {
        AdminResult r = AdminResult::fail("setup refused: unknown member, wrong code, or no setup code pending");
        r.credential_refused = true;
        return r;
    }();
    if (!identity_store_writable()) return AdminResult::fail("store is read-only (degraded startup)");
    if (new_password.size() < kMinRemotePasswordLen)
        return AdminResult::fail("choose a password of at least " + std::to_string(kMinRemotePasswordLen) + " characters");
    for (unsigned char ch : new_password)
        if (std::isspace(ch) || std::iscntrl(ch))
            return AdminResult::fail("a password used over the network cannot contain spaces or control characters");

    InMemoryIdentityStore& s = mutable_identity_store();
    const User* u = user_of_member(s, member_key);
    if (!u || !is_invite_credential(u->credential_ref)) return kRefused;
    const std::string& c = u->credential_ref;
    const std::size_t colon = c.find(':', std::char_traits<char>::length(kInvitePrefix));
    if (colon == std::string::npos) return kRefused;
    const std::uint64_t expires = std::strtoull(c.substr(7, colon - 7).c_str(), nullptr, 10);
    if (!verify_credential(c.substr(colon + 1), normalize_code(code))) return kRefused;
    // Expiry is reported only to someone who holds the right code: it leaks nothing.
    if (identity_now() > expires)
        return AdminResult::fail("the setup code for '" + member_key + "' has expired; ask the owner for a new USER INVITE");

    const UserId uid = u->id;
    for (auto& uu : s.users) if (uu.id == uid) { uu.credential_ref = make_credential(new_password); break; }
    std::string err;
    if (!persist_identity_store(err)) return AdminResult::fail("password set but not persisted: " + err);
    return AdminResult::good("password set for '" + member_key + "'; the setup code no longer works");
}

static AdminResult act_as_now(const std::string& member_key) {
    if (member_key.empty() || member_key == g_principal) { assign_acting(g_principal); return AdminResult::good("acting as " + g_acting); }
    if (!(g_authenticated && is_owner_member(g_principal)))
        return AdminResult::refuse("USER AS requires an authenticated owner (login first)");
    if (!find_member_by_key(identity_store(), member_key))
        return AdminResult::fail("unknown member '" + member_key + "'");
    assign_acting(member_key);
    return AdminResult::good("acting as " + member_key + " (owner sudo; principal " + g_principal + ")");
}

namespace {

// The logged-in member's id, or why there is none to keep preferences for.
AdminResult preference_member(TeamMemberId& id) {
    if (!g_authenticated) return AdminResult::fail("log in first (USER LOGIN); preferences belong to a member");
    const TeamMember* m = find_member_by_key(identity_store(), g_principal);
    if (!m) return AdminResult::fail("unknown member '" + g_principal + "'");
    id = m->id;
    return AdminResult::good(g_principal);
}

} // namespace

AdminResult preferences(std::vector<MemberPref>& out) {
    out.clear();
    TeamMemberId id;
    if (auto r = preference_member(id); !r.ok) return r;
    std::string err;
    if (!load_member_prefs(identity_store_dir(), id, out, err)) return AdminResult::fail(err);
    return AdminResult::good(g_principal);
}

AdminResult set_preference(const std::string& name, const std::string& value) {
    TeamMemberId id;
    if (auto r = preference_member(id); !r.ok) return r;
    // Ids in the starter list are not this installation's members: nothing may be saved for them.
    if (!identity_store_writable() || identity_store_origin() != StoreOrigin::Dbf)
        return AdminResult::fail("there is no saved member list to keep preferences with");
    std::string err;
    if (!store_member_pref(identity_store_dir(), id, name, value, identity_now(), err))
        return AdminResult::fail("not saved: " + err);
    return AdminResult::good("saved for " + g_principal);
}

AdminResult require_owner_principal() { return require_owner(); }

static AdminResult save_catalog_now() {
    if (auto r = require_owner(); !r.ok) return r;
    if (!identity_store_writable())
        return AdminResult::fail("store is read-only (degraded startup); refusing to overwrite the catalog on disk");
    std::string err;
    if (!persist_identity_store(err)) return AdminResult::fail(err);
    return AdminResult::good("wrote identity catalog to " + identity_store_dir());
}

bool is_owner_member(const std::string& member_key) {
    const InMemoryIdentityStore& s = identity_store();
    const TeamMember* m = find_member_by_key(s, member_key);
    if (!m || !m->default_role) return false;
    const Role* r = find_role_by_id(s, *m->default_role);
    return r && r->key == "role.maintainer";
}

Decision agent_decision(const std::string& perm_key) {
    identity_refresh_clock();
    const InMemoryIdentityStore& s = identity_store();
    const std::string who = acting_member_key();

    // Owner-class is the ask-for-permission exemption (doctrine: "owner exempt").
    if (is_owner_member(who))
        return Decision{Outcome::Allow, DenyStage::None, "owner exemption (" + who + ")"};

    const Permission* p = find_permission_by_key(s, perm_key);
    if (!p) return Decision{Outcome::Deny, DenyStage::Eligibility, "unknown permission '" + perm_key + "'"};
    const TeamMember* m = find_member_by_key(s, who);
    if (!m) return Decision{Outcome::Deny, DenyStage::Eligibility, "unknown acting member '" + who + "'"};

    RuntimeContext rt;
    rt.session_capable = true;
    if (p->resource_class == "host") {
        const char* v = std::getenv("DOTTALK_ALLOW_HOST_COMMANDS");
        rt.security_policy_allows = v && *v && std::string(v) != "0";
    } else {
        rt.security_policy_allows = true;
    }
    return authorize(s, m->id, *p, Scope{}, rt);
}

Decision agent_permitted(const std::string& perm_key) {
    const Decision d = agent_decision(perm_key);
    if (!d.allowed()) audit::record({"REFUSED", "REFUSED", perm_key, d.reason, {}, {}});
    return d;
}

// --- The public functions: each does its work above, and the event log is told -----------------

AdminResult admit_member(const std::string& key, MemberKind kind, RoleId default_role) {
    return audit::told("ROLE", key, "add member", admit_member_now(key, kind, default_role));
}
AdminResult remove_member(const std::string& key) { return audit::told("ROLE", key, "remove member", remove_member_now(key)); }

AdminResult add_org(const std::string& org, const std::string& name, OrgUnitType type, const std::string& parent) {
    return audit::told("ROLE", org, "add org", add_org_now(org, name, type, parent));
}
AdminResult retire_org(const std::string& org, bool tree) { return audit::told("ROLE", org, "retire org", retire_org_now(org, tree)); }
AdminResult bind_member_org(const std::string& key, const std::string& org) {
    return audit::told("ROLE", key, "bind to " + org, bind_member_org_now(key, org));
}
AdminResult backfill_orgs() { return audit::told("ROLE", "", "backfill orgs", backfill_orgs_now()); }
AdminResult backfill_permissions() { return audit::told("ROLE", "", "backfill permissions", backfill_permissions_now()); }

AdminResult request_permission(const std::string& key, const std::string& perm, const std::string& reason, AuthorizationId& out) {
    return audit::told("ROLE", key, "request " + perm, request_permission_now(key, perm, reason, out));
}
static std::string grant_member(AuthorizationId id) {
    const AuthorizationGrant* g = find_grant(mutable_identity_store(), id);
    const TeamMember* m = g ? find_member_by_id(identity_store(), g->granted_to.value()) : nullptr;
    return m ? m->key : std::string();
}
static std::string grant_named(const char* what, AuthorizationId id) {
    const AuthorizationGrant* g = find_grant(mutable_identity_store(), id);
    return std::string(what) + " grant " + std::to_string(id.value()) + (g ? " " + g->action_scope : "");
}
static AdminResult told_grant(const char* what, AuthorizationId id, AdminResult r) {
    if (r.ok) audit::record({"ROLE", "OK", grant_member(id), grant_named(what, id) + ": " + r.message, {}, {}});
    else audit::told("ROLE", grant_member(id), grant_named(what, id), r);
    return r;
}
AdminResult approve_grant(AuthorizationId id, std::uint64_t hours) { return told_grant("approve", id, approve_grant_now(id, hours)); }
AdminResult deny_grant(AuthorizationId id) { return told_grant("deny", id, deny_grant_now(id)); }
AdminResult revoke_grant(AuthorizationId id) { return told_grant("revoke", id, revoke_grant_now(id)); }
AdminResult grant_permission_to(const std::string& key, const std::string& perm, std::uint64_t hours) {
    return audit::told("ROLE", key, "grant " + perm, grant_permission_to_now(key, perm, hours));
}
AdminResult ungrant_permission_from(const std::string& key, const std::string& perm) {
    return audit::told("ROLE", key, "ungrant " + perm, ungrant_permission_from_now(key, perm));
}
AdminResult save_catalog() { return audit::told("ROLE", "", "save the member list", save_catalog_now()); }

AdminResult issue_token(const std::string& key, std::string& out) { return audit::told("PASSWORD", key, "token", issue_token_now(key, out)); }
AdminResult set_password(const std::string& key, const std::string& secret) {
    return audit::told("PASSWORD", key, "password", set_password_now(key, secret));
}
AdminResult issue_invite(const std::string& key, std::uint64_t hours, std::string& out) {
    return audit::told("PASSWORD", key, "setup code", issue_invite_now(key, hours, out));
}
AdminResult redeem_invite(const std::string& key, const std::string& code, const std::string& secret) {
    return audit::told("PASSWORD", key, "redeem a setup code", redeem_invite_now(key, code, secret), key);
}

AdminResult login(const std::string& key, const std::string& secret, LoginChannel channel) {
    return audit::told("SIGN_IN", "", "sign-in", login_now(key, secret, channel), key);
}
AdminResult logout() {
    const std::string who = g_authenticated ? g_principal : std::string();
    AdminResult r = logout_now();
    return who.empty() ? r : audit::told("SIGN_OUT", "", "", r, who);
}
AdminResult act_as(const std::string& key) {
    const std::string was = g_acting;
    AdminResult r = act_as_now(key);
    if (r.ok && g_acting == was) return r;
    if (r.ok && g_acting == g_principal) {
        audit::record({"SIGN_OUT", "OK", "", r.message, g_authenticated ? g_principal : "", was});
        return r;
    }
    return audit::told("SIGN_IN", key, "act as " + key, r);
}

} // namespace dottalk::identity
