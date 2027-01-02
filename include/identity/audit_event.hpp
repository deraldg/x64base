// @dottalk.file v1
// subsystem: identity
// layer: header
// owns: the event log's interface: what happened, to whom, and did it work
// project: project.x64base.runtime
// lane: AIF-045
// owner: member.derald
// status: candidate

#pragma once
// include/identity/audit_event.hpp
// The event log of an installation: <DATA>/metadata/audit/SYSEVENT.dbf, one row for each sign-in,
// refusal and change of rights (docs/maintenance/X64_AUDIT_LOG_V1.md, step 2).
//
// The functions of identity_admin, app_roles and table_protection write it themselves, so every
// program that signs somebody in through them is logged. A log that cannot be written stops
// nothing: the reason waits in take_problem() for the program to show.
//
// Never pass a password, token or setup code.

#include <string>

namespace dottalk::identity {
struct AdminResult;
}

namespace dottalk::identity::audit {

struct Event {
    std::string kind;       // SIGN_IN, SIGN_OUT, REFUSED, PASSWORD, ROLE or PROTECT
    std::string result;     // OK, FAILED or REFUSED
    std::string target;     // what it was done to: a member, a role, a table, a permission
    std::string note;
    std::string member;     // who; empty = whoever is signed in
    std::string acts_as;    // empty = whoever is acted for now
};

bool record(const Event& e) noexcept;

// Logs how an administration function ended and hands the result on. A result that changed
// nothing (AdminResult::same) is not logged.
AdminResult told(const char* kind, const std::string& target, const std::string& what, AdminResult r,
                 const std::string& member = {});

// Where the connection being served came from. Empty: this computer's own prompt.
void set_address(const std::string& address);

// Why the last row could not be written, once. Empty when all is well.
std::string take_problem();

} // namespace dottalk::identity::audit
