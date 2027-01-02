// @dottalk.file v1
// subsystem: identity
// layer: helper
// owns: USER TABLE: protecting a table with a permission, and the answer xbase asks for
// project: project.x64base.runtime
// lane: AIF-045
// owner: member.derald
// status: candidate

// src/identity/table_protection.cpp -- see table_protection.hpp.

#include "identity/table_protection.hpp"
#include "identity/app_roles.hpp"
#include "identity/audit_event.hpp"
#include "identity/identity_bootstrap.hpp"
#include "identity/identity_dbf_store.hpp"

#include "security/token_crypto.hpp"
#include "xbase.hpp"
#include "xbase_64.hpp"
#include "xbase_locks.hpp"

#include <chrono>
#include <cstdlib>
#include <map>
#include <mutex>

namespace dottalk::identity::tables {
namespace {

std::uint64_t number_of(std::uint64_t list, const std::string& key) {
    const std::string hex = dottalk::security::sha256_hex("x64base table " + std::to_string(list) + " " + key);
    const std::uint64_t n = std::strtoull(hex.substr(0, 16).c_str(), nullptr, 16);
    return n == 0 || n == xbase::protect::kMemberList ? 1 : n;
}

// The permission behind a header's number, or null: another list's, or one this list has lost.
const Permission* behind(std::uint64_t number) {
    const std::uint64_t list = identity_list_number();
    if (list == 0 || number == 0) return nullptr;
    for (const auto& p : identity_store().permissions) if (number_of(list, p.key) == number) return &p;
    return nullptr;
}

// A command asks once per row, so an answer is kept for a second. It is dropped at once when
// somebody else signs in; a role that runs out, or another program's change, is seen after that.
std::mutex g_mutex;
struct Answer { bool holds; std::chrono::steady_clock::time_point until; };
std::map<std::uint64_t, Answer> g_answers;

bool holds(std::uint64_t number) noexcept {
    try {
        if (!session_authenticated() || session_must_set_password() || identity_store_origin() != StoreOrigin::Dbf) return false;
        const auto now = std::chrono::steady_clock::now();
        std::lock_guard<std::mutex> lock(g_mutex);
        const auto it = g_answers.find(number);
        if (it != g_answers.end() && now < it->second.until) return it->second.holds;
        const Permission* p = behind(number);
        const bool yes = p && agent_decision(p->key).allowed();
        g_answers[number] = Answer{yes, now + std::chrono::seconds(1)};
        return yes;
    } catch (...) {
        return false;
    }
}

AdminResult may_use(const std::string& key) {
    if (!session_authenticated()) return AdminResult::refuse("log in first (USER LOGIN)");
    if (!find_permission_by_key(identity_store(), key)) return AdminResult::fail("there is no permission '" + key + "' (USER PERMS)");
    if (is_owner_member(principal_key())) return AdminResult::good("");
    return app::require_admin(app::of_permission(key));
}

// May whoever is signed in change the protection the table has now? It takes the right over both
// of its permissions: else who gives one app's roles could drop what another app asks for.
AdminResult may_reset(const std::string& dbf, const xbase::protect::Rule& r) {
    if (!r.on) return AdminResult::good("");
    if (r.read == xbase::protect::kMemberList) return AdminResult::fail("that table is part of the member list; its protection stays");
    const Permission* p = behind(r.change);
    if (!p) return AdminResult::fail(dbf + " was protected with another member list, or this one has lost the permission");
    if (auto may = may_use(p->key); !may.ok || r.read == 0) return may;
    const Permission* read = behind(r.read);
    if (read) return may_use(read->key);
    return is_owner_member(principal_key()) ? AdminResult::good("") : AdminResult::refuse("this member list has lost the permission that reading " + dbf + " takes; only the owner changes its protection");
}

AdminResult put(const std::string& dbf, const xbase::protect::Rule& rule, const std::string& done) {
    try {
        xbase::protect::Trusted trusted;
        xbase::DbArea a;
        a.open(dbf);
        if (a.versionByte() != xbase::DBF_VERSION_64) return AdminResult::fail("only an x64 table can be protected");
        xbase::locks::ExclusiveTableHold alone;
        std::string err;
        if (!alone.acquire(a, &err)) return AdminResult::fail("the table is in use: " + err);
        if (!xbase::protect::stamp(a.filename(), rule, err)) return AdminResult::fail(err);
        return AdminResult::good(done);
    } catch (const std::exception& e) {
        return AdminResult::fail(e.what());
    }
}

} // namespace

void signed_in_changed() noexcept {
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_answers.clear();
    }
    xbase::protect::install(&holds);
}

static AdminResult protect_now(const std::string& dbf, const std::string& change_key, const std::string& read_key) {
    if (auto r = may_use(change_key); !r.ok) return r;
    if (!read_key.empty()) { if (auto r = may_use(read_key); !r.ok) return r; }
    if (auto r = may_reset(dbf, xbase::protect::of_file(dbf)); !r.ok) return r;
    // An owner without a password is anybody who types the name.
    for (const auto& m : identity_store().members) {
        if (!is_owner_member(m.key)) continue;
        const User* u = m.user_id ? find_user_by_id(identity_store(), *m.user_id) : nullptr;
        if (!u || u->credential_ref.empty()) return AdminResult::fail("set a password for " + m.key + " first (USER PASSWD); without one anybody can sign in as the owner");
    }
    std::string err;
    if (!number_identity_list(err)) return AdminResult::fail(err);
    signed_in_changed();
    xbase::protect::Rule rule;
    rule.on = true;
    rule.change = number_of(identity_list_number(), change_key);
    rule.read = read_key.empty() ? 0 : number_of(identity_list_number(), read_key);
    return put(dbf, rule, "protected: changing it takes " + change_key + (read_key.empty() ? "; anybody may read it" : "; reading it takes " + read_key + ", or " + change_key));
}

static AdminResult open_now(const std::string& dbf) {
    const auto rule = xbase::protect::of_file(dbf);
    if (!rule.on) return AdminResult::unchanged("it was not protected");
    if (auto r = may_reset(dbf, rule); !r.ok) return r;
    return put(dbf, {}, "no longer protected: anybody may change it");
}

AdminResult protect(const std::string& dbf, const std::string& change, const std::string& read) {
    return audit::told("PROTECT", dbf, "protect", protect_now(dbf, change, read));
}
AdminResult open(const std::string& dbf) { return audit::told("PROTECT", dbf, "open", open_now(dbf)); }

std::string show(const std::string& dbf) {
    const auto rule = xbase::protect::of_file(dbf);
    if (!rule.on) return "open";
    if (rule.read == xbase::protect::kMemberList) return "list: part of the member list, only USER commands change it";
    const Permission* change = behind(rule.change);
    const Permission* read = behind(rule.read);
    std::string out = change ? "change " + change->key : "unknown: protected with another member list";
    if (change && rule.read) out += " read " + (read ? read->key : std::string("unknown")) + ", or whoever may change it";
    return out + "; you may " + (xbase::protect::may_change(rule) ? "change it" : xbase::protect::may_read(rule) ? "read it" : "do nothing with it");
}

} // namespace dottalk::identity::tables
