// @dottalk.file v1
// subsystem: identity
// layer: header
// owns: dottalk::identity::app: an application's own permissions and roles, and who may give them
// project: project.x64base.runtime
// lane: AIF-045, AIF-105
// owner: member.derald
// status: candidate

#pragma once
// include/identity/app_roles.hpp
// An application keeps its people in the identity catalog instead of a member list of its own.
//
// An app is a name: its permissions are <app>.<x>, its roles role.<app>.<x>, its people
// member.<app>.<x>. It exists once the owner has added the permission <app>.roles. Whoever holds
// that permission gives the app's roles. They reach nothing outside those three names, give
// nothing to themselves, and cannot set the password of somebody else who gives roles. An owner
// may do all of it.
//
// A role for a time, and a role that somebody lends, are grants (SYSGRANT) whose ACTSCOPE names
// the role and whose RESSCOPE is ROLE or ROLE LENT. No table changes. A program from before this
// does not know them and answers DENY.

#include "identity/identity_admin.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace dottalk::identity::app {

inline constexpr std::uint64_t kLongestLoan = 93 * 24;     // hours

// The app that a key of each sort belongs to, or "" when it belongs to none.
std::string of_permission(const std::string& key);
std::string of_role(const std::string& key);
std::string of_member(const std::string& key);

// May the logged-in member (not the acting one) give this app's roles?
AdminResult require_admin(const std::string& app);

AdminResult add_permission(const std::string& key, RiskClass risk);              // owner only
AdminResult add_role(const std::string& key, const std::string& name);
AdminResult allow(const std::string& role_key, const std::string& perm_key, bool on);
AdminResult give(const std::string& role_key, const std::string& member_key, std::uint64_t hours);   // 0 = for good
// lender "" = the logged-in member. Who gives the app's roles may lend for somebody who is away.
AdminResult lend(const std::string& role_key, const std::string& member_key, std::uint64_t hours, const std::string& lender);
AdminResult take(const std::string& role_key, const std::string& member_key, bool lent);

// For admit_member() and issue_invite(): may the logged-in member do that for an app's person?
AdminResult may_admit(const std::string& member_key, MemberKind kind, RoleId role);
AdminResult may_invite(const std::string& member_key);

// What an app asks once per step, a line each. Only what counts at this moment.
//   may  <role> <permission>
//   has  <member> <role> [until <epoch>]
//   lent <member> <role> by <member> until <epoch>
std::vector<std::string> show(const std::string& app);

} // namespace dottalk::identity::app
