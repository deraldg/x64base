// @dottalk.file v1
// subsystem: identity
// layer: helper
// owns: writing the event log SYSEVENT: sign-ins, refusals, changes of rights
// project: project.x64base.runtime
// lane: AIF-045
// owner: member.derald
// status: candidate

// src/identity/audit_event.cpp -- see audit_event.hpp.

#include "identity/audit_event.hpp"
#include "identity/identity_admin.hpp"
#include "identity/identity_bootstrap.hpp"

#include "cli/append_fence.hpp"
#include "security/token_crypto.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase/field_name_policy.hpp"
#include "xbase/fields.hpp"
#include "xbase/table_protect.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <pwd.h>
#include <unistd.h>
#endif

namespace dottalk::identity::audit {
namespace {

namespace fs = std::filesystem;
using xbase::dbf_create::FieldSpec;

// As in dottalkpp/data/schemas/audit/SYSEVENT.schema.json; arm E15 of audit_log_arms.py compares them.
const std::vector<FieldSpec>& layout() {
    static const std::vector<FieldSpec> f = {
        {"EVENT_ID", 'N', 18, 0, ""}, {"AT_UTC", 'C', 24, 0, ""},   {"KIND", 'C', 16, 0, ""},    {"RESULT", 'C', 8, 0, ""},
        {"MEMBER", 'C', 64, 0, ""},   {"ACTS_AS", 'C', 64, 0, ""},  {"OS_USER", 'C', 64, 0, ""}, {"HOST", 'C', 64, 0, ""},
        {"ADDRESS", 'C', 45, 0, ""},  {"PROGRAM", 'C', 24, 0, ""},  {"SESSION_ID", 'C', 36, 0, ""},
        {"TARGET", 'C', 128, 0, ""},  {"NOTE", 'C', 200, 0, ""}};
    return f;
}

std::mutex  g_mutex;
std::string g_address;
std::string g_problem;

std::string utc_now() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000;
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char day[24], out[40];
    std::strftime(day, sizeof day, "%Y-%m-%dT%H:%M:%S", &tm);
    std::snprintf(out, sizeof out, "%s.%03lldZ", day, ms);
    return out;
}

// What stays the same for one run of one program.
struct Here { std::string os_user, host, program, session; };

const Here& here() {
    static const Here h = [] {
        Here x;
#ifdef _WIN32
        char buf[256];
        DWORD n = sizeof buf;
        if (::GetUserNameA(buf, &n) && n > 1) x.os_user.assign(buf, n - 1);
        n = sizeof buf;
        if (::GetComputerNameA(buf, &n)) x.host.assign(buf, n);
        wchar_t exe[MAX_PATH];
        const DWORD len = ::GetModuleFileNameW(nullptr, exe, MAX_PATH);
        if (len > 0 && len < MAX_PATH) x.program = fs::path(exe).stem().string();
#else
        if (const passwd* p = ::getpwuid(::geteuid())) x.os_user = p->pw_name;
        else x.os_user = std::to_string(::geteuid());
        char name[256] = {};
        if (::gethostname(name, sizeof name - 1) == 0) x.host = name;
        std::error_code ec;
        x.program = fs::read_symlink("/proc/self/exe", ec).filename().string();
#endif
        if (x.os_user.empty()) x.os_user = "unknown";
        if (x.host.empty()) x.host = "unknown";
        if (x.program.empty()) x.program = "x64base";
        char hex[3];
        for (const std::uint8_t b : dottalk::security::secure_random_bytes(16)) {
            std::snprintf(hex, sizeof hex, "%02x", b);
            x.session += hex;
        }
        return x;
    }();
    return h;
}

// Cut to the field, never inside a UTF-8 letter; a control character cannot fake a second line.
std::string fit(std::string s, std::size_t n) {
    if (s.size() > n) {
        while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
        s.resize(n);
    }
    for (char& c : s) if (static_cast<unsigned char>(c) < 32 || c == 127) c = '?';
    return s;
}

void make_table(const fs::path& path) {
    // One program makes it; another that arrives meanwhile waits for it.
    const fs::path making = path.parent_path() / "SYSEVENT.making";
    std::error_code ec;
    bool mine = false;
    for (int i = 0; i < 40 && !(mine = fs::create_directory(making, ec)); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        if (fs::exists(path)) return;
    }
    struct Done { const fs::path& p; ~Done() { std::error_code e; fs::remove(p, e); } } done{making};
    if (fs::exists(path)) return;
    std::vector<FieldSpec> fields = layout();
    std::vector<std::string> names;
    for (const auto& f : fields) names.push_back(f.name);
    const auto plans = xbase::field_name_policy::plan_x64_unique_fallback(names);
    for (std::size_t i = 0; i < fields.size() && i < plans.size(); ++i) fields[i].descriptor_name = plans[i].descriptor_name;
    std::string err;
    const fs::path part = making.string() + ".dbf";
    if (!xbase::dbf_create::create_dbf(part.string(), "SYSEVENT", fields, xbase::dbf_create::Flavor::X64, err)) throw std::runtime_error(err);
    fs::rename(part, path);
}

void append(const Event& e) {
    const fs::path path = fs::path(identity_store_dir()).parent_path() / "audit" / "SYSEVENT.dbf";    // beside the member list
    fs::create_directories(path.parent_path());
    if (!fs::exists(path)) make_table(path);

    xbase::protect::Trusted trusted;
    xbase::DbArea gate;
    gate.open(path.string());
    std::string busy;
    for (int i = 0; i < 40; ++i) {
        cli::fence::TableFence fence(gate);
        if (!fence.ready) {
            busy = fence.error;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }
        // Opened again under the lock: a row added before that is not in the first open's count.
        xbase::DbArea a;
        a.open(path.string());
        const auto column = [&](const char* name) {
            const int at = fields::findFieldCI(a, name);
            if (at < 0) throw std::runtime_error(std::string("SYSEVENT has no field ") + name);
            return at + 1;
        };
        for (const auto& f : layout()) (void)column(f.name.c_str());    // before a row is added
        std::uint64_t id = 1;
        if (const std::uint64_t n = a.recCount64(); n > 0) {
            if (!a.gotoRec64(n)) throw std::runtime_error("the last row cannot be read");
            id = std::strtoull(a.get(column("EVENT_ID")).c_str(), nullptr, 10) + 1;
        }
        std::string err;
        if (!cli::fence::append_fenced(a, &err)) throw std::runtime_error(err);
        const Here& h = here();
        const std::string values[] = {std::to_string(id), utc_now(), e.kind, e.result, e.member, e.acts_as, h.os_user, h.host,
                                      g_address, h.program, h.session, e.target, e.note};
        std::size_t i_value = 0;
        for (const auto& f : layout()) a.set(column(f.name.c_str()), fit(values[i_value++], f.len));
        if (!a.writeCurrent()) throw std::runtime_error("the row could not be written");
        a.close();
        return;
    }
    throw std::runtime_error("SYSEVENT could not be locked for a new row (" + busy + ")");
}

} // namespace

bool record(const Event& given) noexcept {
    try {
        std::lock_guard<std::mutex> lock(g_mutex);
        try {
            Event e = given;
            if (e.member.empty() && session_authenticated()) {
                e.member = principal_key();
                if (e.acts_as.empty() && acting_member_key() != e.member) e.acts_as = acting_member_key();
            }
            append(e);
            return true;
        } catch (const std::exception& x) {
            g_problem = x.what();
        }
    } catch (...) {
    }
    return false;
}

AdminResult told(const char* kind, const std::string& target, const std::string& what, AdminResult r, const std::string& member) {
    if (r.same) return r;
    if (r.ok) record({kind, "OK", target, r.message, member, {}});
    else if (r.refused) record({"REFUSED", "REFUSED", target, what + ": " + r.message, member, {}});
    else record({kind, "FAILED", target, what + ": " + r.message, member, {}});
    return r;
}

void set_address(const std::string& address) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_address = address;
}

std::string take_problem() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return std::exchange(g_problem, {});
}

} // namespace dottalk::identity::audit
