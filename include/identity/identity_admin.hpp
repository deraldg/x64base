// @dottalk.file v1
// subsystem: identity
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: AIF-045
// owner: member.derald
// status: supported

#pragma once
// include/identity/identity_admin.hpp
// Runtime administration of the identity / RBAC catalog (AIF-045 2c).
//
// The mutation surface behind USER ADD / REQUEST / APPROVE / DENY / REVOKE. Each op mutates
// the process store and persists it (persist_identity_store). All ops refuse when the store
// booted read-only (degraded startup).
//
// Acceptance model (owner decision 2026-07-22): approving an agent's request MINTS a scoped
// ALLOW override (eligibility) AND a time-boxed authorization grant (this-action approval),
// default 24h. So an approved agent's authorize() flips to ALLOW and expires back to DENY.

#include "identity/identity_dbf_store.hpp"    // MemberPref
#include "identity/identity_entities.hpp"
#include "identity/identity_repository.hpp"   // Decision, authorize, RuntimeContext, Scope

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace dottalk::identity {

inline constexpr std::uint64_t kDefaultGrantHours = 24;

struct AdminResult {
    bool        ok = false;
    std::string message;
    bool        credential_refused = false;   // redeem_invite: the setup code itself was wrong (AIF-179 login limit)
    bool        refused = false;     // for want of a right, not a mistake: the event log tells them apart
    bool        same = false;        // ok, and nothing had to change
    static AdminResult fail(std::string m) { return {false, std::move(m)}; }
    static AdminResult good(std::string m) { return {true,  std::move(m)}; }
    static AdminResult refuse(std::string m) { AdminResult r = fail(std::move(m)); r.refused = true; return r; }
    static AdminResult unchanged(std::string m) { AdminResult r = good(std::move(m)); r.same = true; return r; }
};

// Admit a new member (persisted). Fails if the key already exists or the store is read-only.
AdminResult admit_member(const std::string& key, MemberKind kind, RoleId default_role);

// An agent asks for a permission: creates a Requested grant (persisted). out_id = grant id.
AdminResult request_permission(const std::string& member_key, const std::string& perm_key,
                               const std::string& reason, AuthorizationId& out_id);

// Owner approves: mints a scoped ALLOW override + a Granted authorization expiring in `hours`.
AdminResult approve_grant(AuthorizationId id, std::uint64_t hours);
AdminResult deny_grant(AuthorizationId id);
AdminResult revoke_grant(AuthorizationId id);   // Revoked + drops the minted override

// Direct owner actions (no request/approve ceremony; deterministic, scriptable):
// grant mints the scoped ALLOW override + a time-boxed Granted authorization; ungrant
// revokes the member's granted authorizations for the permission and drops the override.
AdminResult grant_permission_to(const std::string& member_key, const std::string& perm_key,
                                std::uint64_t hours);
AdminResult ungrant_permission_from(const std::string& member_key, const std::string& perm_key);

// Remove a member and its role bindings / overrides / grants (persisted). Refuses to
// delete an owner-class member.
AdminResult remove_member(const std::string& member_key);

// --- Orgs (partner lane) -------------------------------------------------------
// A member's org is WHO IT ANSWERS TO, and it is the only axis on which two reviewers
// can be shown to be independent. Owner-gated and persisted, like every mutation here.
//
// add_org admits one outside party (OrgUnitType::Partner). bind_member_org creates or
// re-points the member's MEMBERSHIP assignment (org_unit set, work unset). backfill_orgs
// applies the standard roster idempotently -- the path an ALREADY-EXISTING catalog needs,
// since boot_identity_store only seeds when the tables are absent.
//
// AIF-200 S3: the typed form places a HOUSE unit (Department, Class, ...) under a
// parent. The two-argument form is unchanged: a Partner with no parent. Re-adding a key
// whose stored type, parent and name all match is a no-op success ("already present"),
// so a generated roster script can be run twice; any difference is refused, never
// overwritten.
AdminResult add_org(const std::string& org_key, const std::string& name);
AdminResult add_org(const std::string& org_key, const std::string& name,
                    OrgUnitType type, const std::string& parent_key);
// AIF-200 S3: retire, never delete. Sets STATUS Retired and VTHRU on the org (TREE: and
// every descendant). Refused when a member, role binding or override still references any
// org in that set, when the org is a standard-roster org (org.house and the partners), and,
// without TREE, when it still has an active child. Retiring an already-retired set is a
// no-op success.
AdminResult retire_org(const std::string& org_key, bool tree);
AdminResult bind_member_org(const std::string& member_key, const std::string& org_key);
AdminResult backfill_orgs();
// AIF-192: owner-gated, persisted. Adds seed permissions an existing catalog lacks
// (e.g. talk.local) with their seed role bindings; existing permissions untouched.
AdminResult backfill_permissions();

// Owner mints/rotates an opaque login token for an AI/service member (its service-User
// credential home is created if absent). The plaintext token is returned in out_token and
// shown only once; a re-issue invalidates the old one. This is how agents authenticate --
// no memorized password, and "lost token" = owner reissues.
AdminResult issue_token(const std::string& member_key, std::string& out_token);

// AIF-191 (owner 2026-12-10): the owner invites a member to set their OWN password. A
// one-time setup code (10 characters, shown once, in out_code) is stored hashed in place
// of the member's credential, expiring after `hours` (default 72). It replaces any earlier
// password or invite. The first console login with the code authenticates the member with
// session_must_set_password() true; the CLI then has them choose a password, and setting
// it burns the code. Refused over a socket and once expired. The owner never chooses or
// sees the member's password.
AdminResult issue_invite(const std::string& member_key, std::uint64_t hours, std::string& out_code);
inline constexpr std::uint64_t kDefaultInviteHours = 72;
bool session_must_set_password();

// Remote redemption of a setup code (AIF-191, owner ruling 2026-12-11: testers redeem from
// home over the tailnet). One call checks the code and stores the member's own password,
// atomically: there is no half-authenticated session to strand, which is why login() still
// refuses a code over a socket. It does NOT log anyone in. The new password must be
// kMinRemotePasswordLen+ characters with no whitespace, because the socket AUTH line is
// whitespace-delimited and a password that cannot cross it could never be used remotely.
// A wrong code, an unknown member and "no code pending" all read the same.
AdminResult redeem_invite(const std::string& member_key, const std::string& code,
                          const std::string& new_password);
inline constexpr std::size_t kMinRemotePasswordLen = 8;

// --- Session authentication (2d) -----------------------------------------------
// A session has a PRINCIPAL (the authenticated identity, set by login) and an ACTING
// member (the effective identity used for every permission check). Boot default is the
// low-privilege member.public, UNAUTHENTICATED -- owner powers require USER LOGIN. The
// owner may sudo to another identity via act_as (USER AS); the acting member can only
// become owner-class by authenticating, which closes the escalation hole.
const std::string& principal_key();       // authenticated identity (member.public until login)
bool               session_authenticated();

// Verify <secret> against the member's stored salted credential (SYSUSER.CRED). A member
// whose account has no credential set yet logs in on first use (bootstrap) -- set one with
// set_password. A non-owner with no credential is refused. Every member admitted since
// 2026-12-10 has a user account: humans hold a password (USER PASSWD), agents a token (USER TOKEN).
//
// AIF-179 (OI-049): the credential-less bootstrap branch is first-run LOCAL trust only. It is
// refused over a socket (a remote AUTH must always present a real credential) and refused when
// the store booted degraded, because the read-only seed's owner has no credential even though
// the real catalog on disk does -- bootstrap there would hand the owner to anyone.
enum class LoginChannel { Console, Socket };
AdminResult login(const std::string& member_key, const std::string& secret,
                  LoginChannel channel = LoginChannel::Console);

// The credential check alone, with NO session side effects (ruling S-c, 2026-12-12,
// docs/contracts/X64BASE_SQLD_SERVER_V1.md 4.2). login() calls it, so there is one
// implementation of the check; x64base_sqld workers call it before they log in, and a
// threaded server later can call it without touching process state. On failure,
// `reason` is for a server log only: the wire answer is always one opaque refusal.
enum class CredentialKind { Password, SetupCode, Bootstrap };
struct CredentialCheck {
    bool           ok = false;
    CredentialKind kind = CredentialKind::Password;
    std::string    member_key;
    std::string    reason;      // log-only on failure; never shown to a remote client
};
CredentialCheck verify_member_credential(const std::string& member_key, const std::string& secret,
                                         LoginChannel channel);
AdminResult logout();

// --- Member preferences (SYSPREF) ------------------------------------------------
// The logged-in member's own saved preferences. Always the PRINCIPAL, never the acting member:
// USER AS lends the owner another member's permissions, not their settings. The caller checks
// that the name and value mean something; an empty value clears.
AdminResult preferences(std::vector<MemberPref>& out);
AdminResult set_preference(const std::string& name, const std::string& value);

// The bootstrap rule above as a pure predicate, so it can be tested without booting a store.
bool bootstrap_login_permitted(bool store_degraded, LoginChannel channel);

// --- Catalog persistence verbs (AIF-179, OI-049) ---------------------------------
// The owner gate every identity writer applies: ok only for an authenticated owner principal.
AdminResult require_owner_principal();

// USER SAVE: write the active store to its DBF home. Owner-only; refused when the store booted
// read-only (degraded), so a seed can never overwrite a catalog boot could not read. There is
// deliberately no path argument: the catalog carries credential hashes (SYSUSER.CRED) and has
// exactly one home.
AdminResult save_catalog();

// Store a salted local-hash credential for a member (persisted). Allowed for the
// authenticated owner, the member itself, or -- on a fresh system -- for the owner from the
// console. NOTE: the hash is local obfuscation-grade (non-cryptographic), not for hostile
// networks; upgradeable to real crypto later.
AdminResult set_password(const std::string& member_key, const std::string& secret);

// Owner sudo: act as another member for testing. Requires an authenticated owner principal.
AdminResult act_as(const std::string& member_key);

// --- Enforcement bridge (2c-4) -------------------------------------------------
// The acting member is who the engine treats as the current actor for permission checks.
const std::string& acting_member_key();
void               set_acting_member(const std::string& key);   // internal/test setter (ungated)

// Owner-class = a member whose default role is MAINTAINER (the ask-for-permission
// exemption). The console operator defaults to the owner, so existing behavior is
// unchanged until an action runs AS a non-owner agent.
bool is_owner_member(const std::string& member_key);

// Resolve the acting member's numeric id + kind for authorship / provenance. Returns true when a
// concrete member is acting; false for anon/unknown (id_out=0, kind_out=0). Single source of truth
// for "who is posting", shared by the interactive CLI and the socket server so the two surfaces
// cannot drift apart. (AIF-075: interactive BBS attribution.)
bool current_member(std::uint64_t& id_out, int& kind_out);

// The enforcement decision an engine action should consult before acting: resolves
// `perm_key` for the acting member with the live clock and host-shell policy, with
// the owner exempt. This is the single entry that turns 'the resolver says DENY'
// into 'the action is refused'. A DENY is written in the event log.
Decision agent_permitted(const std::string& perm_key);
// The same answer for somebody who only asks: nothing is refused, so nothing is logged.
Decision agent_decision(const std::string& perm_key);

} // namespace dottalk::identity
