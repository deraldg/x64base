// @dottalk.file v1
// subsystem: identity
// layer: header
// owns: dottalk::identity::tables: which permission a protected table asks for, and who may set it
// project: project.x64base.runtime
// lane: AIF-045
// owner: member.derald
// status: candidate

#pragma once
// include/identity/table_protection.hpp
// USER TABLE PROTECT puts a permission's name, as a number, into a table's header; xbase asks here
// whether whoever is signed in holds it (xbase/table_protect.hpp).
//
// The number is a digest of the member list's own number and the permission's key. So a table
// answers to the list it was protected with, and to no other: with somebody's own new list, where
// they are the owner, they are nobody to it. The list gets its number with the first table it
// protects, in the headers of its own tables (SYS*), which from then on only USER commands change.
//
// The owner may protect a table with any permission. Who gives an app's roles (<app>.roles) may
// with that app's permissions. Changing or taking off a protection needs that right over both the
// permissions it has now. Whoever may change a table may read it too.

#include "identity/identity_admin.hpp"

#include <string>

namespace dottalk::identity::tables {

// read_key "" = anybody may read it.
AdminResult protect(const std::string& dbf, const std::string& change_key, const std::string& read_key);
AdminResult open(const std::string& dbf);                 // take the protection off
// One line for a program: open | change <permission> [read <permission>, or whoever may change it] | list | unknown, and for
// a protected table "you may change|read|nothing" at the end.
std::string show(const std::string& dbf);

void signed_in_changed() noexcept;                        // login, logout, USER AS, a saved or reread list

} // namespace dottalk::identity::tables
