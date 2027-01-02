// @dottalk.file v1
// subsystem: identity
// layer: helper
// owns: USER PERM ADD and USER ROLE: an application's own permissions and roles
// project: project.x64base.runtime
// lane: AIF-045, AIF-105
// owner: member.derald
// status: candidate

// src/identity/app_roles.cpp -- see app_roles.hpp.

#include "identity/app_roles.hpp"
#include "identity/audit_event.hpp"
#include "identity/identity_bootstrap.hpp"

#include <algorithm>

namespace dottalk::identity::app {
namespace {

// Letters, digits and _ between the dots, as the seeded keys have them.
bool plain(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.'; })
        && s.front() != '.' && s.back() != '.' && s.find("..") == std::string::npos;
}

std::string between(const std::string& key, const std::string& head) {
    if (!plain(key) || key.rfind(head, 0) != 0) return {};
    const auto dot = key.find('.', head.size());
    return dot == std::string::npos ? std::string() : key.substr(head.size(), dot - head.size());
}

std::string admin_permission(const std::string& app) { return app + ".roles"; }

bool exists(const InMemoryIdentityStore& s, const std::string& app) {
    return !app.empty() && find_permission_by_key(s, admin_permission(app)) != nullptr;
}

// Another program may have changed the catalog since this one read it, and a save writes all of it.
AdminResult fresh() {
    if (!identity_store_writable()) return AdminResult::fail("store is read-only (degraded startup)");
    std::string err;
    if (identity_store_origin() == StoreOrigin::Dbf && !reload_identity_store(err)) return AdminResult::fail("could not read the catalog again: " + err);
    identity_refresh_clock();
    return AdminResult::good("");
}

AdminResult kept(const std::string& what) {
    std::string err;
    if (!persist_identity_store(err)) return AdminResult::fail(what + ", but not persisted: " + err);
    return AdminResult::good(what);
}

bool holds(const InMemoryIdentityStore& s, TeamMemberId m, RoleId r) {
    return std::any_of(s.member_roles.begin(), s.member_roles.end(), [&](const MemberRole& x) { return x.member == m && x.role == r && !x.org_scope && !x.work_scope; });
}

bool may(const InMemoryIdentityStore& s, TeamMemberId m, const std::string& perm) {
    const Permission* p = find_permission_by_key(s, perm);
    return p && authorize(s, m, *p, Scope{}, RuntimeContext{}).allowed();
}

bool owner() { return session_authenticated() && is_owner_member(principal_key()); }

struct Pair { const Role* role; const TeamMember* member; };

AdminResult find(const InMemoryIdentityStore& s, const std::string& role_key, const std::string& member_key, Pair& out) {
    out.role = find_role_by_key(s, role_key);
    if (!out.role) return AdminResult::fail("unknown role '" + role_key + "'");
    out.member = find_member_by_key(s, member_key);
    if (!out.member) return AdminResult::fail("unknown member '" + member_key + "'");
    return AdminResult::good("");
}

bool live(const InMemoryIdentityStore& s, const AuthorizationGrant& g) {
    return g.status == GrantStatus::Granted && (g.expires_at == 0 || g.expires_at > s.now);
}

void add_grant(InMemoryIdentityStore& s, TeamMemberId by, TeamMemberId to, const std::string& role_key, const char* sort, std::uint64_t hours) {
    AuthorizationGrant g;
    g.id = next_authorization_id();
    g.requested_by = by;
    g.granted_to = to;
    g.resource_scope = sort;
    g.action_scope = role_key;
    g.status = GrantStatus::Granted;
    g.granted_at = identity_now();
    g.expires_at = g.granted_at + hours * 3600ULL;
    s.grants.push_back(std::move(g));
}

} // namespace

std::string of_permission(const std::string& key) { return between(key, ""); }
std::string of_role(const std::string& key) { return between(key, "role."); }
std::string of_member(const std::string& key) { return between(key, "member."); }

AdminResult require_admin(const std::string& app) {
    const InMemoryIdentityStore& s = identity_store();
    if (!exists(s, app)) return AdminResult::fail(app.empty() ? "that name belongs to no app (role.<app>.<name>)" : "there is no app '" + app + "'; an owner starts one with USER PERM ADD " + admin_permission(app));
    if (!session_authenticated()) return AdminResult::refuse("log in first (USER LOGIN)");
    if (owner()) return AdminResult::good("");
    const TeamMember* m = find_member_by_key(s, principal_key());
    if (m && may(s, m->id, admin_permission(app))) return AdminResult::good("");
    return AdminResult::refuse("requires an owner, or a member with " + admin_permission(app));
}

static AdminResult add_permission_now(const std::string& key, RiskClass risk) {
    if (auto r = require_owner_principal(); !r.ok) return r;
    if (auto r = fresh(); !r.ok) return r;
    InMemoryIdentityStore& s = mutable_identity_store();
    const std::string app = of_permission(key);
    if (app.empty() || key.size() > 48 || key.size() - app.size() - 1 > 24 || app.size() > 24)
        return AdminResult::fail("a permission is <app>.<name>: small letters, digits and _, at most 24 each");
    if (const Permission* p = find_permission_by_key(s, key))
        return p->risk == risk ? AdminResult::unchanged("'" + key + "' already present, unchanged") : AdminResult::fail("'" + key + "' already exists with another risk; refused, nothing changed");
    if (!exists(s, app)) {
        for (const auto& p : s.permissions)
            if (p.resource_class == app || of_permission(p.key) == app) return AdminResult::fail("'" + app + "' is a name of x64base itself, not of an app");
        if (key != admin_permission(app)) return AdminResult::fail("the first permission of an app is " + admin_permission(app));
    }
    std::uint64_t most = 0;
    for (const auto& p : s.permissions) most = std::max(most, p.id.value());
    s.permissions.push_back({PermissionId{most + 1}, key, app, key.substr(app.size() + 1), risk, false, EntityStatus::Active});
    return kept("added permission '" + key + "'");
}

static AdminResult add_role_now(const std::string& key, const std::string& name) {
    const std::string app = of_role(key);
    if (auto r = fresh(); !r.ok) return r;
    if (auto r = require_admin(app); !r.ok) return r;
    InMemoryIdentityStore& s = mutable_identity_store();
    if (key.size() > 48 || name.size() > 48) return AdminResult::fail("a role's key and name have at most 48 letters");
    if (find_role_by_key(s, key)) return AdminResult::unchanged("role '" + key + "' already present, unchanged");
    std::uint64_t most = 0;
    for (const auto& r : s.roles) most = std::max(most, r.id.value());
    s.roles.push_back({RoleId{most + 1}, key, name.empty() ? key : name, app, "", EntityStatus::Active});
    return kept("added role '" + key + "'");
}

static AdminResult allow_now(const std::string& role_key, const std::string& perm_key, bool on) {
    const std::string app = of_role(role_key);
    if (auto r = fresh(); !r.ok) return r;
    if (auto r = require_admin(app); !r.ok) return r;
    InMemoryIdentityStore& s = mutable_identity_store();
    const Role* role = find_role_by_key(s, role_key);
    if (!role) return AdminResult::fail("unknown role '" + role_key + "'");
    const Permission* p = find_permission_by_key(s, perm_key);
    if (!p) return AdminResult::fail("unknown permission '" + perm_key + "'");
    if (of_permission(perm_key) != app) return AdminResult::fail("'" + perm_key + "' is not a permission of '" + app + "'");
    const RoleId rid = role->id;
    const PermissionId pid = p->id;
    const auto same = [&](const RolePermission& x) { return x.role == rid && x.permission == pid; };
    const bool had = std::any_of(s.role_permissions.begin(), s.role_permissions.end(), same);
    if (had == on) return AdminResult::unchanged("'" + role_key + "' " + (on ? "already has '" : "does not have '") + perm_key + "'");
    if (on && !owner()) {
        const TeamMember* me = find_member_by_key(s, principal_key());
        const bool has = me && (holds(s, me->id, rid) || std::any_of(s.grants.begin(), s.grants.end(), [&](const AuthorizationGrant& g) {
            const Role* r = g.granted_to == me->id ? s.role_of_grant(g) : nullptr;      // for a time, or lent
            return r && r->id == rid;
        }));
        if (has) return AdminResult::refuse("'" + principal_key() + "' has that role, and nobody gives more to themselves");
    }
    if (on) s.role_permissions.push_back({rid, pid});
    else s.role_permissions.erase(std::remove_if(s.role_permissions.begin(), s.role_permissions.end(), same), s.role_permissions.end());
    return kept("'" + role_key + "' " + (on ? "may now '" : "may no longer '") + perm_key + "'");
}

static AdminResult give_now(const std::string& role_key, const std::string& member_key, std::uint64_t hours) {
    if (auto r = fresh(); !r.ok) return r;
    if (auto r = require_admin(of_role(role_key)); !r.ok) return r;
    InMemoryIdentityStore& s = mutable_identity_store();
    Pair at{};
    if (auto r = find(s, role_key, member_key, at); !r.ok) return r;
    if (!owner() && member_key == principal_key()) return AdminResult::refuse("nobody gives a role to themselves");
    const TeamMember* by = find_member_by_key(s, principal_key());
    if (holds(s, at.member->id, at.role->id)) return AdminResult::unchanged("'" + member_key + "' already has '" + role_key + "'");
    if (hours) add_grant(s, by->id, at.member->id, role_key, "ROLE", hours);
    else s.member_roles.push_back({at.member->id, at.role->id, std::nullopt, std::nullopt});
    return kept("gave '" + role_key + "' to '" + member_key + "'" + (hours ? " for " + std::to_string(hours) + "h" : ""));
}

static AdminResult lend_now(const std::string& role_key, const std::string& member_key, std::uint64_t hours, const std::string& lender_key) {
    if (auto r = fresh(); !r.ok) return r;
    InMemoryIdentityStore& s = mutable_identity_store();
    const std::string app = of_role(role_key);
    if (!exists(s, app)) return AdminResult::fail("'" + role_key + "' is not a role of an app");
    if (!session_authenticated()) return AdminResult::refuse("log in first (USER LOGIN)");
    Pair at{};
    if (auto r = find(s, role_key, member_key, at); !r.ok) return r;
    // An owner who acts as somebody lends what that member has.
    const std::string self = owner() ? acting_member_key() : principal_key();
    const std::string lender = lender_key.empty() ? self : lender_key;
    if (lender != self) {
        if (auto r = require_admin(app); !r.ok) return r;
        if (member_key == self) return AdminResult::refuse("nobody gives a role to themselves");
    }
    const TeamMember* by = find_member_by_key(s, lender);
    if (!by || !holds(s, by->id, at.role->id)) return AdminResult::refuse("'" + lender + "' does not have '" + role_key + "' to lend. A role that is lent or for a time cannot be lent on");
    if (of_member(member_key) != app) return AdminResult::fail("'" + member_key + "' is not one of the people of '" + app + "'");
    if (lender == member_key) return AdminResult::fail("nobody lends a role to themselves");
    if (hours == 0 || hours > kLongestLoan) return AdminResult::fail("say for how long: HOURS 1 to " + std::to_string(kLongestLoan));
    add_grant(s, by->id, at.member->id, role_key, kLentRole, hours);
    if (lender != self) s.grants.back().reason = "by " + self;
    return kept("'" + lender + "' lends '" + role_key + "' to '" + member_key + "' for " + std::to_string(hours) + "h");
}

static AdminResult take_now(const std::string& role_key, const std::string& member_key, bool lent) {
    if (auto r = fresh(); !r.ok) return r;
    InMemoryIdentityStore& s = mutable_identity_store();
    Pair at{};
    if (auto r = find(s, role_key, member_key, at); !r.ok) return r;
    const AdminResult admin = require_admin(of_role(role_key));
    const TeamMember* by = find_member_by_key(s, owner() ? acting_member_key() : principal_key());
    if (!admin.ok && !(lent && session_authenticated() && exists(s, of_role(role_key)))) return admin;
    bool found = false;
    for (auto& g : s.grants) {
        if (!(g.granted_to == at.member->id) || g.action_scope != role_key || g.status != GrantStatus::Granted) continue;
        if ((g.resource_scope == kLentRole) != lent || (!lent && g.resource_scope != kTimedRole)) continue;
        if (!admin.ok && !(by && g.requested_by == by->id)) continue;       // who lent it can end it
        g.status = GrantStatus::Revoked;
        found = true;
    }
    if (!lent) {
        const auto was = s.member_roles.size();
        const TeamMemberId mid = at.member->id;
        const RoleId rid = at.role->id;
        s.member_roles.erase(std::remove_if(s.member_roles.begin(), s.member_roles.end(), [&](const MemberRole& x) { return x.member == mid && x.role == rid; }), s.member_roles.end());
        found = found || s.member_roles.size() != was;
    }
    if (!found) return AdminResult::fail("'" + member_key + "' does not have '" + role_key + "'" + (lent ? " lent by you" : ""));
    return kept("took '" + role_key + "' from '" + member_key + "'");
}

AdminResult may_admit(const std::string& member_key, MemberKind kind, RoleId role) {
    if (auto r = require_owner_principal(); r.ok) return r;
    const InMemoryIdentityStore& s = identity_store();
    const std::string app = of_member(member_key);
    if (auto r = require_admin(app); !r.ok) return AdminResult::refuse("requires an authenticated owner (USER LOGIN first)");
    const Role* r = find_role_by_id(s, role);
    if (kind != MemberKind::Human || !r || of_role(r->key) != app) return AdminResult::refuse("only people, with a role of '" + app + "'");
    return AdminResult::good("");
}

AdminResult may_invite(const std::string& member_key) {
    if (auto r = require_owner_principal(); r.ok) return r;
    const InMemoryIdentityStore& s = identity_store();
    const AdminResult no = AdminResult::refuse("requires an authenticated owner (USER LOGIN first)");
    const std::string app = of_member(member_key);
    const TeamMember* m = find_member_by_key(s, member_key);
    if (!m || !require_admin(app).ok) return no;
    // A setup code ends the old password, so whoever gives one could log in as that member.
    // Therefore never for somebody who can do more than the app's ordinary people.
    if (may(s, m->id, admin_permission(app))) return AdminResult::refuse("'" + member_key + "' gives roles too; only an owner can give them a setup code");
    for (const auto& x : s.member_roles) {
        if (!(x.member == m->id)) continue;
        const Role* r = find_role_by_id(s, x.role);
        if (!r || of_role(r->key) != app) return no;
    }
    for (const auto& x : s.overrides) if (x.member == m->id) return no;
    for (const auto& g : s.grants) if (g.granted_to == m->id && live(s, g) && of_role(g.action_scope) != app) return no;
    return AdminResult::good("");
}

// The public functions: each does its work above, and the event log is told.
AdminResult add_permission(const std::string& key, RiskClass risk) { return audit::told("ROLE", key, "add permission", add_permission_now(key, risk)); }
AdminResult add_role(const std::string& key, const std::string& name) { return audit::told("ROLE", key, "add role", add_role_now(key, name)); }
AdminResult allow(const std::string& role, const std::string& perm, bool on) {
    return audit::told("ROLE", role, (on ? "allow " : "disallow ") + perm, allow_now(role, perm, on));
}
AdminResult give(const std::string& role, const std::string& member, std::uint64_t hours) {
    return audit::told("ROLE", member, "give " + role, give_now(role, member, hours));
}
AdminResult lend(const std::string& role, const std::string& member, std::uint64_t hours, const std::string& lender) {
    return audit::told("ROLE", member, "lend " + role, lend_now(role, member, hours, lender));
}
AdminResult take(const std::string& role, const std::string& member, bool lent) {
    return audit::told("ROLE", member, "take " + role, take_now(role, member, lent));
}

std::vector<std::string> show(const std::string& app) {
    identity_refresh_clock();
    const InMemoryIdentityStore& s = identity_store();
    std::vector<std::string> out;
    for (const auto& x : s.role_permissions) {
        const Role* r = find_role_by_id(s, x.role);
        const auto p = s.find_permission(x.permission);
        if (r && p && of_role(r->key) == app) out.push_back("may " + r->key + " " + p->key);
    }
    const auto active = [&](TeamMemberId id) -> const TeamMember* {
        const TeamMember* m = find_member_by_id(s, id.value());
        return m && m->status == EntityStatus::Active ? m : nullptr;
    };
    for (const auto& x : s.member_roles) {
        const Role* r = find_role_by_id(s, x.role);
        const TeamMember* m = active(x.member);
        if (r && m && of_role(r->key) == app && !x.org_scope && !x.work_scope) out.push_back("has " + m->key + " " + r->key);
    }
    for (const auto& g : s.grants) {
        const Role* r = s.role_of_grant(g);
        const TeamMember* m = active(g.granted_to);
        if (!r || !m || of_role(r->key) != app) continue;
        const TeamMember* by = active(g.requested_by);
        const bool lent = g.resource_scope == kLentRole;
        if (lent && !by) continue;
        out.push_back((lent ? "lent " : "has ") + m->key + " " + r->key + (lent ? " by " + by->key : "") + " until " + std::to_string(g.expires_at));
    }
    return out;
}

} // namespace dottalk::identity::app
