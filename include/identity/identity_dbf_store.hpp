// @dottalk.file v1
// subsystem: identity
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: AIF-045
// owner: member.derald
// status: supported

#pragma once
// include/identity/identity_dbf_store.hpp
// DBF / x64base persistence for the identity / RBAC catalog (AIF-045 2b-ii, APH-5).
//
// Serializes the nine InMemoryIdentityStore vectors to the nine SYS* identity
// tables (identity_schema.hpp) and reads them back, preserving the authoritative
// 64-bit IDs AND the portable string keys (Contract v1 Invariant 5). This is the
// self-hosting round-trip: x64base -> reload -> x64base with identity unchanged.
//
// This milestone (2b-ii M2/M3) provides explicit save/load/verify; it does NOT
// change the boot path -- the static seed in identity_bootstrap.cpp stays the
// authority until the round-trip is proven and boot-from-DBF is deliberately
// adopted (with degraded read-only fallback) in a follow-on.

#include "identity/identity_repository.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace dottalk::identity {

// Default on-disk home: <data>/metadata/identity  (system-catalog convention).
std::string default_identity_dir();

// The number a member list got when it protected its first table, 0 before (table_protection.hpp).
// It is in the header of every SYS table there; tables that disagree do not load as one list.
std::uint64_t list_number_in(const std::string& dir);
bool          put_list_number(const std::string& dir, std::uint64_t number, std::string& err);

// Create (overwriting) the nine SYS* tables under <dir> and populate them from
// the store's vectors. Returns false + err on any create/append failure.
bool save_identity_tables(const InMemoryIdentityStore& store,
                          const std::string& dir, std::string& err);

// Load the nine SYS* tables from <dir> into `out` (cleared first). Returns false
// + err if any table is missing or cannot be opened (the caller decides whether
// to fall back to the seed for degraded read-only startup).
bool load_identity_tables(const std::string& dir,
                          InMemoryIdentityStore& out, std::string& err);

// --- Member preferences (SYSPREF) ----------------------------------------------
// Stored beside the identity tables but never rewritten with them: see schema::syspref().
struct MemberPref { std::string name, value; };

// A member's preferences, in stored order; blank (cleared) ones are left out. No table = none.
bool load_member_prefs(const std::string& dir, TeamMemberId member,
                       std::vector<MemberPref>& out, std::string& err);

// Write one preference under the table lock, creating the table on first use. An empty value
// clears it. Only this member's row for this name is touched.
bool store_member_pref(const std::string& dir, TeamMemberId member, const std::string& name,
                       const std::string& value, std::uint64_t now, std::string& err);

// Blank every preference of a member. Member ids are reused after USER DELETE, so without this
// the next person admitted could inherit them.
bool clear_member_prefs(const std::string& dir, TeamMemberId member, std::uint64_t now,
                        std::string& err);

} // namespace dottalk::identity
