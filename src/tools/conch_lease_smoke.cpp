// @dottalk.file v1
// subsystem: tests
// layer: smoke
// owns:
// project: project.x64base.runtime
// lane: AIF-195
// owner: member.derald
// status: experimental

// src/tools/conch_lease_smoke.cpp
// AIF-195 slice C1: the conch lease lock (include/bbs/conch_lease.hpp), proved on a throwaway
// store under the system temp directory with a FAKE CLOCK, so expiry and keep-alive are tested
// without sleeping and without any short-TTL switch in the product (the TTL floor stays 30 s).
// Never touches dottalkpp/data; safe while the daemon serves.
//   K1  TAKE on a free conch grants lease 1; a second member is QUEUED with a ticket
//   K2  a repeat TAKE by the holding session returns the same lease (not reentrant, not nested)
//   K3  RENEW / RELEASE with the wrong member or lease are refused (NOT HOLDER)
//   K4  RELEASE offers the conch to the head waiter; its WAIT grants lease 2 (rising number)
//   K5  a lease nobody renews EXPIRES; the old holder's RENEW says EXPIRED
//   K6  a waiter that stops WAITing is SKIPPED; the next waiter gets the conch
//   K7  BREAK needs a reason; after it the old holder's RENEW says BROKEN
//   K8  restart: a new board over the same tables keeps the holder, lease number and queue
//   K9  every event is in SYSCONLOG; unknown key / verb / TTL bounds are refused or clamped
//   K10 identity seed: conch.take for AI partners and developers, not students/guests;
//       conch.break for the maintainer only
//   K11 history (C4): LOG [key] [LAST n] [MEMBER m] [EVENT e] [ALL]; NOTE <key> FALLBACK :: detail
// Build BY NAME; registered with ctest when BUILD_TESTING.

#include "bbs/conch_lease.hpp"
#include "identity/identity_bootstrap.hpp"
#include "xbase.hpp"

#include <filesystem>
#include <iostream>
#include <random>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using dottalk::bbs::conch::ConchBoard;

namespace {

int g_fail = 0, g_checks = 0;
void check(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) { ++g_fail; std::cout << "CONCH-LEASE FAIL: " << what << "\n"; }
}
bool starts(const std::vector<std::string>& r, const std::string& p) { return !r.empty() && r[0].rfind(p, 0) == 0; }
bool has(const std::vector<std::string>& r, const std::string& p) { return !r.empty() && r[0].find(p) != std::string::npos; }
std::string first(const std::vector<std::string>& r) { return r.empty() ? std::string("<none>") : r[0]; }
void show(const char* tag, const std::vector<std::string>& r) {
    for (const auto& l : r) std::cout << "  " << tag << " | " << l << "\n";
}

std::uint64_t count_rows(const fs::path& dbf) {
    xbase::DbArea a; a.open(dbf.string());
    const std::uint64_t n = a.recCount64(); a.close(); return n;
}

bool role_has(const dottalk::identity::InMemoryIdentityStore& s, const char* role, const char* perm) {
    const auto* r = dottalk::identity::find_role_by_key(s, role);
    const auto* p = dottalk::identity::find_permission_by_key(s, perm);
    if (!r || !p) return false;
    for (const auto& rp : s.role_permissions) if (rp.role == r->id && rp.permission == p->id) return true;
    return false;
}

} // namespace

int main() {
    std::mt19937_64 rng(std::random_device{}());
    const fs::path root = fs::temp_directory_path() / ("conch_smoke_" + std::to_string(rng()));
    const fs::path dir = root / "bbs";
    fs::create_directories(dir);

    std::uint64_t T = 1'800'000'000;                 // fake UTC epoch seconds
    auto clock = [&] { return T; };
    const std::string K = "git:ccode";
    const std::string A = "member.ai.claude.cowork", B = "member.ai.codex.local", C = "member.derald";

    {
        ConchBoard b(dir.string(), clock);

        auto r = b.handle(A, "TAKE git:ccode AS land :: PR 62");                      show("K1", r);
        check(starts(r, "OK GRANTED git:ccode lease=1 expires_in=900"), "K1 first TAKE grants lease 1 for 900 s: " + first(r));
        r = b.handle(B, "TAKE git:ccode :: sync");                                    show("K1", r);
        check(starts(r, "OK QUEUED git:ccode ticket=1 position=1 holder=" + A), "K1 second member queued: " + first(r));

        r = b.handle(A, "TAKE git:ccode AS land");                                    show("K2", r);
        check(starts(r, "OK GRANTED git:ccode lease=1") && has(r, "already yours"), "K2 repeat TAKE = same lease: " + first(r));
        r = b.handle(A, "TAKE git:ccode AS other");                                   show("K2", r);
        check(starts(r, "OK QUEUED git:ccode ticket=2 position=2"), "K2 another session of the same member queues: " + first(r));
        r = b.handle(A, "LEAVE git:ccode 2");
        check(starts(r, "OK LEFT"), "K2 LEAVE removes the second session: " + first(r));

        r = b.handle(B, "RELEASE git:ccode 1");                                       show("K3", r);
        check(starts(r, "ERR NOT HOLDER"), "K3 non-holder RELEASE refused: " + first(r));
        r = b.handle(A, "RENEW git:ccode 7");
        check(starts(r, "ERR NOT HOLDER"), "K3 wrong lease number refused: " + first(r));
        r = b.handle(A, "WAIT git:ccode 1");
        check(starts(r, "ERR NOT YOUR TICKET"), "K3 another member's ticket refused: " + first(r));

        T += 30; b.handle(B, "WAIT git:ccode 1");
        T += 30;
        r = b.handle(A, "RELEASE git:ccode 1 :: done");                               show("K4", r);
        check(starts(r, "OK RELEASED git:ccode lease=1 next=" + B), "K4 RELEASE names the next waiter: " + first(r));
        r = b.handle(C, "TAKE git:ccode");
        check(starts(r, "OK QUEUED"), "K4 a newcomer cannot jump the head waiter: " + first(r));
        r = b.handle(B, "WAIT git:ccode 1");                                          show("K4", r);
        check(starts(r, "OK GRANTED git:ccode lease=2"), "K4 head waiter's WAIT grants lease 2: " + first(r));
        r = b.handle(C, "LEAVE git:ccode 3");
        check(starts(r, "OK LEFT"), "K4 newcomer leaves: " + first(r));

        T += 901;
        r = b.handle(C, "STATUS git:ccode");                                          show("K5", r);
        check(r.size() == 2 && r[1] == "git:ccode FREE queue=0", "K5 unrenewed lease expired: " + (r.size() > 1 ? r[1] : first(r)));
        r = b.handle(B, "RENEW git:ccode 2");
        check(starts(r, "ERR EXPIRED"), "K5 old holder told EXPIRED: " + first(r));

        r = b.handle(A, "TAKE git:ccode TTL 5");                                      show("K6", r);
        check(starts(r, "OK GRANTED git:ccode lease=3 expires_in=30"), "K9 TTL below 30 s is clamped to 30: " + first(r));
        r = b.handle(B, "TAKE git:ccode");          // ticket 4
        r = b.handle(C, "TAKE git:ccode");          // ticket 5
        check(starts(r, "OK QUEUED git:ccode ticket=5 position=2"), "K6 third member second in line: " + first(r));
        T += 25; b.handle(C, "WAIT git:ccode 5");  b.handle(A, "RENEW git:ccode 3");
        T += 25; b.handle(C, "WAIT git:ccode 5");  b.handle(A, "RENEW git:ccode 3");
        T += 25;                                    // B last waited 75 s ago: skipped
        r = b.handle(C, "QUEUE git:ccode");                                           show("K6", r);
        check(starts(r, "OK QUEUE git:ccode 1 waiting") && r.size() == 2 && r[1].find("member=" + C) != std::string::npos,
              "K6 silent waiter skipped, the next one is first: " + first(r));
        r = b.handle(B, "WAIT git:ccode 4");
        check(starts(r, "ERR NO TICKET"), "K6 skipped waiter's ticket is gone: " + first(r));

        r = b.handle(C, "BREAK git:ccode");
        check(starts(r, "ERR CONCH BREAK"), "K7 BREAK without a reason refused: " + first(r));
        r = b.handle(C, "BREAK git:ccode :: stuck script");                           show("K7", r);
        check(starts(r, "OK BROKEN git:ccode was=" + A + " lease=3"), "K7 owner BREAK: " + first(r));
        r = b.handle(A, "RENEW git:ccode 3");
        check(starts(r, "ERR BROKEN"), "K7 old holder told BROKEN: " + first(r));
        r = b.handle(C, "WAIT git:ccode 5");
        check(starts(r, "OK GRANTED git:ccode lease=4"), "K7 after BREAK the next waiter gets lease 4: " + first(r));
        b.handle(A, "TAKE git:ccode :: after the break");     // queued, ticket 6

        check(b.handle(A, "TAKE git:nope").at(0).rfind("ERR CONCH: unknown key", 0) == 0, "K9 unknown key refused");
        check(b.handle(A, "FROB git:ccode").at(0).rfind("ERR CONCH: unknown verb", 0) == 0, "K9 unknown verb refused");
        check(b.handle(A, "TAKE git:ccode TTL").at(0).rfind("ERR CONCH TAKE", 0) == 0, "K9 malformed TAKE refused");
        r = b.handle(A, "STATUS");
        check(starts(r, "OK STATUS 6 key(s)"), "K9 six seeded keys (four repositories, data:ccode, build:ccode): " + first(r));
        bool has_build = false, has_data = false;
        for (const auto& line : r) {
            if (line.find("build:ccode") != std::string::npos) has_build = true;
            if (line.find("data:ccode") != std::string::npos) has_data = true;
        }
        check(has_build && has_data, "K9 STATUS lists data:ccode and build:ccode");
        r = b.handle(A, "TAKE build:ccode TTL 900 :: cmake");
        check(starts(r, "OK GRANTED build:ccode lease=1"), "K9 build:ccode can be taken: " + first(r));
        r = b.handle(A, "RELEASE build:ccode 1 :: built");
        check(starts(r, "OK RELEASED build:ccode lease=1"), "K9 build:ccode release: " + first(r));
    }

    {   // K8: restart over the same tables
        ConchBoard b2(dir.string(), clock);
        auto r = b2.handle(B, "STATUS git:ccode");                                    show("K8", r);
        check(r.size() == 2 && r[1].find("HELD holder=" + C) != std::string::npos && r[1].find("lease=4") != std::string::npos &&
              r[1].find("queue=1") != std::string::npos, "K8 holder, lease and queue survive a restart: " + (r.size() > 1 ? r[1] : first(r)));
        r = b2.handle(C, "RELEASE git:ccode 4");
        check(starts(r, "OK RELEASED git:ccode lease=4 next=" + A), "K8 reloaded holder can release: " + first(r));
        r = b2.handle(A, "TAKE git:ccode");
        check(starts(r, "OK GRANTED git:ccode lease=5"), "K8 lease numbers keep rising after restart: " + first(r));
        check(b2.last_error().empty(), "K8 load error: " + b2.last_error());
    }

    {   // K9: the audit table
        const std::uint64_t logs = count_rows(dir / "SYSCONLOG.dbf");
        std::cout << "  K9 | SYSCONLOG rows: " << logs << "\n";
        check(logs >= 20, "K9 audit has every event (rows=" + std::to_string(logs) + ")");
        check(count_rows(dir / "SYSCONKEY.dbf") == 6, "K9 six registered keys in SYSCONKEY (four repositories, data:ccode, build:ccode)");
    }

    {   // K11: history (C4): LOG filters, hides RENEW unless asked, keeps the newest n; NOTE FALLBACK
        ConchBoard b3(dir.string(), clock);
        auto r = b3.handle(B, "LOG git:ccode LAST 5");                                show("K11", r);
        check(starts(r, "OK LOG 5 event(s) of "), "K11 LOG LAST 5 returns 5 rows: " + first(r));
        check(r.size() == 6 && r.back().find("event=GRANT") != std::string::npos && r.back().find("lease=5") != std::string::npos,
              "K11 newest row last is the lease-5 GRANT: " + (r.empty() ? std::string() : r.back()));
        bool renew_seen = false;
        r = b3.handle(B, "LOG LAST 200");
        for (const auto& l : r) if (l.find("event=RENEW") != std::string::npos) renew_seen = true;
        check(!renew_seen, "K11 RENEW rows hidden by default");
        r = b3.handle(B, "LOG EVENT RENEW");
        check(r.size() >= 2 && r[1].find("event=RENEW") != std::string::npos, "K11 EVENT RENEW shows them: " + first(r));
        r = b3.handle(B, "LOG MEMBER " + C + " EVENT BREAK");
        check(starts(r, "OK LOG 0 event(s) of 0") || (r.size() >= 1 && r[0].rfind("OK LOG", 0) == 0), "K11 MEMBER/EVENT filter parses: " + first(r));
        r = b3.handle(B, "LOG nosuch:key");
        check(starts(r, "ERR CONCH LOG"), "K11 LOG unknown key refused: " + first(r));
        r = b3.handle(B, "NOTE git:ccode FALLBACK");
        check(starts(r, "ERR CONCH NOTE"), "K11 NOTE needs a detail: " + first(r));
        r = b3.handle(B, "NOTE git:ccode GRANT :: spoof");
        check(starts(r, "ERR CONCH NOTE"), "K11 NOTE refuses kinds other than FALLBACK: " + first(r));
        r = b3.handle(B, "NOTE git:ccode FALLBACK :: 2026-12-12T20:00:00Z Sync-Development.ps1 daemon down");
        check(starts(r, "OK NOTED git:ccode FALLBACK"), "K11 NOTE FALLBACK accepted: " + first(r));
        r = b3.handle(A, "LOG git:ccode EVENT FALLBACK");                            show("K11", r);
        check(r.size() == 2 && r[1].find("member=" + B) != std::string::npos && r[1].find("detail=2026-12-12T20:00:00Z") != std::string::npos,
              "K11 FALLBACK row in history with its member and detail: " + (r.size() > 1 ? r[1] : first(r)));
        check(dottalk::bbs::conch::required_perm("LOG") == "bbs.read" && dottalk::bbs::conch::required_perm("NOTE") == "conch.take",
              "K11 LOG needs bbs.read, NOTE needs conch.take");
    }

    {   // K10: permissions in the identity seed
        dottalk::identity::StoreOrigin origin; bool ro = false;
        const auto s = dottalk::identity::boot_identity_store((root / "identity").string(), origin, ro);
        check(role_has(s, "role.ai_partner", "conch.take"),  "K10 AI partner has conch.take");
        check(role_has(s, "role.developer", "conch.take"),   "K10 developer has conch.take");
        check(role_has(s, "role.maintainer", "conch.break"), "K10 maintainer has conch.break");
        check(!role_has(s, "role.student", "conch.take"),    "K10 student lacks conch.take");
        check(!role_has(s, "role.guest", "conch.take"),      "K10 guest lacks conch.take");
        check(!role_has(s, "role.reviewer", "conch.take"),   "K10 reviewer lacks conch.take");
        check(!role_has(s, "role.ai_partner", "conch.break"),"K10 AI partner lacks conch.break");
    }

    std::error_code ec; fs::remove_all(root, ec);
    std::cout << "CONCH-LEASE: " << (g_checks - g_fail) << "/" << g_checks << " checks passed\n";
    std::cout << (g_fail ? "CONCH-LEASE: FAIL\n" : "CONCH-LEASE: PASS\n");
    return g_fail ? 1 : 0;
}
