// @dottalk.file v1
// subsystem: bbs
// layer: engine-core
// owns: the conch lease table: who may write a shared git repository now, for how long, and who waits
// project: project.x64base.runtime
// lane: AIF-195
// owner: member.derald
// status: experimental

// conch_lease.cpp -- the conch as a lease lock held by the BBS daemon (AIF-195, slice C1).
// Design + owner rulings C-a..C-o: docs/maintenance/X64BASE_CONCH_LEASE_LOCK_SCOPING_V1.md.
// "The conch": William Golding, Lord of the Flies (1954).
//
// In memory, the ConchBoard is the authority; every change is written through to four x64 tables
// in the BBS store directory (SYSCONKEY, SYSCONCH, SYSCONQ, SYSCONLOG) and reloaded on daemon
// start, so a restart neither forgets a live lease nor yanks it from its holder (C-h).
// Table idioms (RowW/RowR, create_dbf X64, fenced append) mirror src/bbs/bbs_store.cpp.
#include "bbs/conch_lease.hpp"
#include "bbs/bbs_schema.hpp"
#include "bbs/bbs_store.hpp"

#include "xbase.hpp"
#include "cli/append_fence.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase/field_name_policy.hpp"
#include "xbase/fields.hpp"

#include <algorithm>
#include <functional>
#include <cctype>
#include <ctime>
#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

namespace dottalk::bbs::conch {
namespace {

// The keys every store starts with (ruling C-b): registered names, never raw paths.
struct SeedKey { const char* key; const char* repo; const char* descr; };
inline const SeedKey kSeedKeys[] = {
    { "git:ccode",           "D:/code/ccode",          "development repository (shared tree + its .git)" },
    { "git:x64base-staging", "C:/x64base",             "staging repository" },
    { "git:x64base-site",    "D:/dev/x64base-site",    "x64base.com site repository" },
    { "git:dottalkpp-lean",  "D:/dev/dottalkpp-lean",  "dottalkpp.com site repository" },
    // Not a repository: the development data tree that check scripts run engine
    // specs and suites in (tools/checks/pr/CheckWait.ps1, 2026-12-21 PT). Two
    // checks running specs there at once trample each other's fixtures.
    { "data:ccode",          "D:/code/ccode/dottalkpp/data", "development data tree (check scripts' spec and suite runs)" },
    // Not a repository: the development build folder. Check scripts hold it
    // around cmake (Invoke-CheckBuild in tools/checks/pr/CheckWait.ps1, DQ-0226,
    // owner rulings 2026-12-21 PT), so two checks queue for it instead of one
    // failing LNK1104 on a file the other is still writing. Never held together
    // with data:ccode: a check builds, releases, then takes the data tree.
    { "build:ccode",         "D:/code/ccode/build",    "development build folder (check scripts' cmake builds)" },
};

std::string upper(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
std::string s_u64(std::uint64_t v) { return std::to_string(v); }

// Free text that goes on one protocol line and into a C column: printable ASCII only, trimmed,
// capped. A lone "." can never come out of here because callers prefix it.
std::string clean(const std::string& in, std::size_t cap = kMaxText) {
    std::string out;
    for (char c : in) {
        const unsigned char u = static_cast<unsigned char>(c);
        out.push_back((u >= 0x20 && u < 0x7f) ? c : ' ');
    }
    const auto b = out.find_first_not_of(' ');
    if (b == std::string::npos) return {};
    out = out.substr(b, out.find_last_not_of(' ') - b + 1);
    if (out.size() > cap) out.resize(cap);
    return out;
}

// A token (key, session): letters, digits and . _ - : / only, at most 64 chars.
bool good_token(const std::string& t) {
    if (t.empty() || t.size() > 64) return false;
    for (char c : t) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (!(std::isalnum(u) || c == '.' || c == '_' || c == '-' || c == ':' || c == '/')) return false;
    }
    return true;
}

bool parse_u64(const std::string& t, std::uint64_t& v) {
    if (t.empty() || t.size() > 19) return false;
    for (char c : t) if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    v = std::strtoull(t.c_str(), nullptr, 10);
    return true;
}

// ---- table helpers -------------------------------------------------------------------------
std::string tpath(const std::string& dir, const char* t) { return (fs::path(dir) / (std::string(t) + ".dbf")).string(); }

struct RowW {
    xbase::DbArea& a; std::string& err; bool ok = true;
    void set(const char* col, const std::string& v) {
        if (!ok) return;
        const int i = fields::findFieldCI(a, col);
        if (i < 0) { ok = false; err = std::string("conch: missing column ") + col; return; }
        a.set(i + 1, v);
    }
};
struct RowR {
    const xbase::DbArea& a;
    std::string str(const char* col) const { const int i = fields::findFieldCI(a, col); return i >= 0 ? clean(a.get(i + 1), 4096) : std::string(); }
    std::uint64_t u64(const char* col) const { const std::string v = str(col); return v.empty() ? 0ULL : std::strtoull(v.c_str(), nullptr, 10); }
};

bool create_table(const std::string& dir, const schema::Table& t, std::string& err) {
    std::vector<xbase::dbf_create::FieldSpec> f = t.fields;
    std::vector<std::string> names; for (const auto& x : f) names.push_back(x.name);
    const auto plans = xbase::field_name_policy::plan_x64_unique_fallback(names);
    for (std::size_t k = 0; k < f.size() && k < plans.size(); ++k) f[k].descriptor_name = plans[k].descriptor_name;
    return xbase::dbf_create::create_dbf(tpath(dir, t.name), f, xbase::dbf_create::Flavor::X64, err);
}

bool open_table(const std::string& dir, const char* name, xbase::DbArea& a, std::string& err) {
    try { a.open(tpath(dir, name)); return true; }
    catch (const std::exception& e) { err = std::string("conch: cannot open ") + name + ": " + e.what(); return false; }
}

// LOG over SYSCONLOG: shared by the daemon (handle) and the read-only client view (read_view).
void log_lines(const std::string& dir, const std::vector<std::string>& tok,
               const std::function<bool(const std::string&)>& is_key, std::vector<std::string>& out) {
    std::string key, mem, ev;
    std::uint64_t last = 20;
    bool all = false;
    for (std::size_t i = 1; i < tok.size(); ++i) {
        const std::string w = upper(tok[i]);
        if (w == "ALL") { all = true; continue; }
        if (w == "LAST" && i + 1 < tok.size() && parse_u64(tok[i + 1], last)) { ++i; continue; }
        if (w == "MEMBER" && i + 1 < tok.size() && good_token(tok[i + 1])) { mem = tok[++i]; continue; }
        if (w == "EVENT" && i + 1 < tok.size() && good_token(tok[i + 1])) { ev = upper(tok[++i]); continue; }
        if (key.empty() && is_key(tok[i])) { key = tok[i]; continue; }
        out.push_back("ERR CONCH LOG [<key>] [LAST <n>] [MEMBER <member>] [EVENT <event>] [ALL]");
        return;
    }
    last = std::clamp<std::uint64_t>(last, 1, 200);
    std::deque<std::string> rows;
    std::uint64_t matched = 0;
    xbase::DbArea a; std::string err;
    if (!open_table(dir, "SYSCONLOG", a, err)) { out.push_back("ERR " + clean(err, 400)); return; }
    const std::uint64_t n = a.recCount64();
    for (std::uint64_t i = 1; i <= n; ++i) {
        if (!a.gotoRec64(i)) continue; RowR r{a};
        const std::string rk = r.str("CKEY"), rm = r.str("MEMBER"), re = upper(r.str("EVENT"));
        if (!key.empty() && rk != key) continue;
        if (!mem.empty() && rm != mem) continue;
        if (!ev.empty() && re != ev) continue;
        if (ev.empty() && !all && re == "RENEW") continue;
        ++matched;
        std::string d = r.str("DETAIL");
        rows.push_back("id=" + s_u64(r.u64("ID")) + " ts=" + s_u64(r.u64("TS")) + " key=" + rk + " event=" + re +
                       " member=" + rm + " lease=" + s_u64(r.u64("LEASENO")) + " session=" +
                       (r.str("SESSION").empty() ? std::string("-") : r.str("SESSION")) + (d.empty() ? "" : " detail=" + d));
        if (rows.size() > last) rows.pop_front();
    }
    a.close();
    out.push_back("OK LOG " + s_u64(rows.size()) + " event(s) of " + s_u64(matched) + " matching");
    out.insert(out.end(), rows.begin(), rows.end());
}


// Find the record matching pred, or 0.
template <class Pred>
std::uint64_t find_rec(xbase::DbArea& a, Pred pred) {
    const std::uint64_t n = a.recCount64();
    for (std::uint64_t i = 1; i <= n; ++i) { if (!a.gotoRec64(i)) continue; if (pred(RowR{a})) return i; }
    return 0;
}

// Update the matching row in place, or append one, under the table fence; fill() sets the columns.
template <class Pred, class Fill>
bool upsert(const std::string& dir, const char* table, Pred pred, Fill fill, std::string& err) {
    xbase::DbArea a;
    if (!open_table(dir, table, a, err)) return false;
    bool ok = true;
    {
        cli::fence::TableFence fence(a);
        if (!fence.ready) { err = std::string("conch: ") + table + " busy: " + fence.error; ok = false; }
        else {
            const std::uint64_t rn = find_rec(a, pred);
            if (rn) ok = a.gotoRec64(rn);
            else    ok = cli::fence::append_fenced(a, &err) != 0;
            if (ok) { RowW w{a, err}; fill(w); ok = w.ok && a.writeCurrent(); }
            if (!ok && err.empty()) err = std::string("conch: write to ") + table + " failed";
        }
    }
    a.close();
    return ok;
}

std::string fmt_queued(const KeyState& k, const Waiter& w, std::size_t pos, std::uint64_t now) {
    std::string s = "OK QUEUED " + k.key + " ticket=" + s_u64(w.ticket) + " position=" + s_u64(pos);
    if (k.lease.lease_no) s += " holder=" + k.lease.holder + " expires_in=" + s_u64(k.lease.expires > now ? k.lease.expires - now : 0);
    else                  s += " holder=none";
    s += " wait_every=" + s_u64(kKeepAlive);
    return s;
}

} // namespace

std::string required_perm(const std::string& op) {
    if (op == "STATUS" || op == "QUEUE" || op == "LOG") return "bbs.read";
    if (op == "TAKE" || op == "RENEW" || op == "RELEASE" || op == "WAIT" || op == "LEAVE" || op == "NOTE") return "conch.take";
    if (op == "BREAK") return "conch.break";
    return {};
}

ConchBoard::ConchBoard(std::string dir, Clock clock) : dir_(std::move(dir)), clock_(std::move(clock)) {}

std::uint64_t ConchBoard::now() const {
    return clock_ ? clock_() : static_cast<std::uint64_t>(std::time(nullptr));
}

// ---- persistence -------------------------------------------------------------------------------
void ConchBoard::save_lease(const KeyState& k) {
    if (dir_.empty()) return;
    std::string err;
    const bool ok = upsert(dir_, "SYSCONCH",
        [&](const RowR& r) { return r.str("CKEY") == k.key; },
        [&](RowW& w) {
            w.set("CKEY", k.key);            w.set("LEASENO", s_u64(k.lease.lease_no));
            w.set("HOLDER", k.lease.holder); w.set("SESSION", k.lease.session);
            w.set("REASON", k.lease.reason); w.set("GRANTED", s_u64(k.lease.granted));
            w.set("EXPIRES", s_u64(k.lease.expires)); w.set("TTL", s_u64(k.lease.ttl));
            w.set("NEXTLEASE", s_u64(k.next_lease));
        }, err);
    if (!ok && persist_err_.empty()) persist_err_ = err;
}

void ConchBoard::save_waiter(const KeyState& k, const Waiter& wt, int state) {
    if (dir_.empty()) return;
    std::string err;
    const bool ok = upsert(dir_, "SYSCONQ",
        [&](const RowR& r) { return r.str("CKEY") == k.key && r.u64("TICKET") == wt.ticket; },
        [&](RowW& w) {
            w.set("CKEY", k.key); w.set("TICKET", s_u64(wt.ticket)); w.set("MEMBER", wt.member);
            w.set("SESSION", wt.session); w.set("TTL", s_u64(wt.ttl)); w.set("REASON", wt.reason);
            w.set("QUEUED", s_u64(wt.queued)); w.set("LASTWAIT", s_u64(wt.last_wait));
            w.set("OFFERED", s_u64(wt.offered)); w.set("STATE", std::to_string(state));
        }, err);
    if (!ok && persist_err_.empty()) persist_err_ = err;
}

void ConchBoard::log(const KeyState& k, const char* event, const std::string& member, const std::string& session,
                     std::uint64_t lease_no, const std::string& detail) {
    if (dir_.empty()) return;
    std::string err;
    const std::uint64_t id = next_log_id_++;
    const std::uint64_t ts = now();
    const bool ok = upsert(dir_, "SYSCONLOG",
        [](const RowR&) { return false; },                 // always append
        [&](RowW& w) {
            w.set("ID", s_u64(id)); w.set("TS", s_u64(ts)); w.set("CKEY", k.key); w.set("EVENT", event);
            w.set("MEMBER", member); w.set("SESSION", session); w.set("LEASENO", s_u64(lease_no));
            w.set("DETAIL", clean(detail));
        }, err);
    if (!ok && persist_err_.empty()) persist_err_ = err;
}

void ConchBoard::load() {
    if (loaded_) return;
    loaded_ = true;
    for (const auto& s : kSeedKeys) {
        KeyState k; k.key = s.key; k.repo_path = s.repo; k.descr = s.descr;
        keys_[k.key] = k;
    }
    if (dir_.empty()) return;

    std::string err;
    std::error_code ec;
    fs::create_directories(dir_, ec);
    for (const auto& t : schema::conch_tables())
        if (!fs::exists(tpath(dir_, t.name)) && !create_table(dir_, t, err)) { load_err_ = err; return; }

    // Keys: read registered rows, then top up the seed keys a store lacks (append-only, like boards).
    { xbase::DbArea a;
      if (!open_table(dir_, "SYSCONKEY", a, err)) { load_err_ = err; return; }
      std::map<std::string, KeyState> found;
      const std::uint64_t n = a.recCount64();
      for (std::uint64_t i = 1; i <= n; ++i) {
          if (!a.gotoRec64(i)) continue; RowR r{a};
          KeyState k; k.key = r.str("CKEY"); k.parent = r.str("PARENTKEY");
          k.repo_path = r.str("REPOPATH"); k.descr = r.str("DESCR");
          if (good_token(k.key) && upper(r.str("ACTIVE")) != "F") found[k.key] = k;
      }
      a.close();
      for (const auto& s : kSeedKeys) {
          if (found.count(s.key)) continue;
          const KeyState& k = keys_[s.key];
          if (!upsert(dir_, "SYSCONKEY", [](const RowR&) { return false; },
                      [&](RowW& w) { w.set("CKEY", k.key); w.set("PARENTKEY", ""); w.set("REPOPATH", k.repo_path);
                                     w.set("DESCR", k.descr); w.set("ACTIVE", "T"); }, err)) { load_err_ = err; return; }
          found[s.key] = k;
      }
      keys_ = found; }

    // Current leases.
    { xbase::DbArea a;
      if (!open_table(dir_, "SYSCONCH", a, err)) { load_err_ = err; return; }
      const std::uint64_t n = a.recCount64();
      for (std::uint64_t i = 1; i <= n; ++i) {
          if (!a.gotoRec64(i)) continue; RowR r{a};
          auto it = keys_.find(r.str("CKEY")); if (it == keys_.end()) continue;
          KeyState& k = it->second;
          k.next_lease = std::max<std::uint64_t>(1, r.u64("NEXTLEASE"));
          if (r.str("HOLDER").empty() || r.u64("LEASENO") == 0) continue;
          k.lease.lease_no = r.u64("LEASENO"); k.lease.holder = r.str("HOLDER"); k.lease.session = r.str("SESSION");
          k.lease.reason = r.str("REASON"); k.lease.granted = r.u64("GRANTED"); k.lease.expires = r.u64("EXPIRES");
          k.lease.ttl = r.u64("TTL");
          k.next_lease = std::max(k.next_lease, k.lease.lease_no + 1);
      }
      a.close(); }

    // Waiters still waiting, in ticket order; tickets never reused.
    { xbase::DbArea a;
      if (!open_table(dir_, "SYSCONQ", a, err)) { load_err_ = err; return; }
      std::map<std::string, std::vector<Waiter>> waiting;
      const std::uint64_t n = a.recCount64();
      for (std::uint64_t i = 1; i <= n; ++i) {
          if (!a.gotoRec64(i)) continue; RowR r{a};
          auto it = keys_.find(r.str("CKEY")); if (it == keys_.end()) continue;
          Waiter w; w.ticket = r.u64("TICKET"); w.member = r.str("MEMBER"); w.session = r.str("SESSION");
          w.ttl = r.u64("TTL"); w.reason = r.str("REASON"); w.queued = r.u64("QUEUED");
          w.last_wait = r.u64("LASTWAIT"); w.offered = r.u64("OFFERED");
          it->second.next_ticket = std::max(it->second.next_ticket, w.ticket + 1);
          if (r.u64("STATE") == 0) waiting[it->first].push_back(w);
      }
      a.close();
      for (auto& [key, v] : waiting) {
          std::sort(v.begin(), v.end(), [](const Waiter& x, const Waiter& y) { return x.ticket < y.ticket; });
          keys_[key].queue.assign(v.begin(), v.end());
      } }

    // Next audit id.
    { xbase::DbArea a;
      if (!open_table(dir_, "SYSCONLOG", a, err)) { load_err_ = err; return; }
      const std::uint64_t n = a.recCount64();
      for (std::uint64_t i = 1; i <= n; ++i) { if (!a.gotoRec64(i)) continue; RowR r{a}; next_log_id_ = std::max(next_log_id_, r.u64("ID") + 1); }
      a.close(); }
}

// ---- time passes ---------------------------------------------------------------------------------
void ConchBoard::tick_key(KeyState& k, std::uint64_t t) {
    if (k.lease.lease_no && k.lease.expires <= t) {                      // rule 3: expiry frees it
        k.ended[k.lease.lease_no] = "EXPIRE";
        log(k, "EXPIRE", k.lease.holder, k.lease.session, k.lease.lease_no, "lease ran out (no RENEW)");
        k.lease = Lease{};
        save_lease(k);
    }
    // rule 4/5: a waiter that stopped WAITing, or missed its pickup window, loses its place.
    for (bool again = true; again; ) {
        again = false;
        for (auto it = k.queue.begin(); it != k.queue.end(); ++it) {
            std::uint64_t deadline = it->last_wait + kKeepAlive;
            if (it->offered) deadline = std::max(deadline, it->offered + kPickup);
            if (t <= deadline) continue;
            log(k, "SKIP", it->member, it->session, 0,
                std::string(it->offered ? "missed the pickup window" : "stopped WAITing") + ", ticket " + s_u64(it->ticket));
            save_waiter(k, *it, 2);
            k.queue.erase(it);
            again = true;
            break;
        }
        if (!k.lease.lease_no && !k.queue.empty() && k.queue.front().offered == 0) {
            k.queue.front().offered = t;                              // the hold shelf: front of the line may pick it up
            save_waiter(k, k.queue.front(), 0);
        }
    }
    while (k.ended.size() > 64) k.ended.erase(k.ended.begin());
}

void ConchBoard::tick(std::uint64_t t) { for (auto& [key, k] : keys_) tick_key(k, t); }

std::vector<std::string> ConchBoard::grant(KeyState& k, const std::string& member, const std::string& session,
                                           std::uint64_t ttl, const std::string& reason, std::uint64_t t) {
    k.lease.lease_no = k.next_lease++;
    k.lease.holder = member; k.lease.session = session; k.lease.reason = reason;
    k.lease.granted = t; k.lease.ttl = ttl; k.lease.expires = t + ttl;
    save_lease(k);
    log(k, "GRANT", member, session, k.lease.lease_no, reason);
    return { "OK GRANTED " + k.key + " lease=" + s_u64(k.lease.lease_no) + " expires_in=" + s_u64(ttl) +
             " renew_every=" + s_u64(std::max<std::uint64_t>(1, ttl / 3)) };
}

// ---- the command handler ---------------------------------------------------------------------------
std::vector<std::string> ConchBoard::handle(const std::string& member_in, const std::string& rest) {
    load();
    persist_err_.clear();
    std::vector<std::string> out;
    auto done = [&]() -> std::vector<std::string> {
        if (!persist_err_.empty()) out.push_back("WARN persist: " + clean(persist_err_, 400));
        return out;
    };
    if (!load_err_.empty()) { out.push_back("ERR conch store unavailable: " + clean(load_err_, 400)); return out; }

    const std::string member = clean(member_in, 64);
    std::string head = rest, reason;
    if (auto p = rest.find("::"); p != std::string::npos) { head = rest.substr(0, p); reason = clean(rest.substr(p + 2)); }
    std::istringstream iss(head);
    std::vector<std::string> tok; for (std::string t; iss >> t; ) tok.push_back(t);
    if (tok.empty()) { out.push_back("ERR CONCH TAKE|RENEW|RELEASE|WAIT|LEAVE|STATUS|QUEUE|BREAK|LOG|NOTE"); return out; }
    const std::string op = upper(tok[0]);
    if (required_perm(op).empty()) { out.push_back("ERR CONCH: unknown verb " + clean(tok[0], 32)); return out; }
    if (member.empty()) { out.push_back("ERR CONCH needs an authenticated member"); return out; }

    const std::uint64_t t = now();
    tick(t);

    if (op == "STATUS") {
        std::vector<const KeyState*> sel;
        if (tok.size() > 1) {
            auto it = keys_.find(tok[1]);
            if (it == keys_.end()) { out.push_back("ERR CONCH: unknown key " + clean(tok[1], 64)); return done(); }
            sel.push_back(&it->second);
        } else for (const auto& [key, k] : keys_) sel.push_back(&k);
        out.push_back("OK STATUS " + s_u64(sel.size()) + " key(s)");
        for (const KeyState* k : sel) {
            if (k->lease.lease_no)
                out.push_back(k->key + " HELD holder=" + k->lease.holder + " session=" + k->lease.session +
                              " lease=" + s_u64(k->lease.lease_no) + " expires_in=" + s_u64(k->lease.expires - t) +
                              " queue=" + s_u64(k->queue.size()) + (k->lease.reason.empty() ? "" : " reason=" + k->lease.reason));
            else
                out.push_back(k->key + " FREE queue=" + s_u64(k->queue.size()));
        }
        return done();
    }

    // LOG [<key>] [LAST <n>] [MEMBER <m>] [EVENT <e>] [ALL]: the audit history (C4), oldest
    // first, the newest <n> rows (default 20, at most 200) that match. RENEW rows (one every TTL/3
    // per lease) are left out unless ALL or EVENT RENEW asks for them. Read from SYSCONLOG, which
    // every event is written through to, so it survives restarts.
    if (op == "LOG") {
        if (dir_.empty()) { out.push_back("OK LOG 0 event(s) (memory-only store, no history kept)"); return done(); }
        log_lines(dir_, tok, [&](const std::string& key) { return keys_.count(key) > 0; }, out);
        return done();
    }

    if (tok.size() < 2) { out.push_back("ERR CONCH " + op + " needs a key"); return done(); }
    auto kit = keys_.find(tok[1]);
    if (kit == keys_.end()) { out.push_back("ERR CONCH: unknown key " + clean(tok[1], 64) + " (CONCH STATUS lists them)"); return done(); }
    KeyState& k = kit->second;

    // NOTE <key> FALLBACK :: <detail>: a landing that ran on the local rule only because the
    // daemon could not grant the conch (ruling C-j), reported once the daemon is back. Only the
    // FALLBACK kind is accepted, so a client cannot write lookalike GRANT/BREAK rows.
    if (op == "NOTE") {
        if (tok.size() != 3 || upper(tok[2]) != "FALLBACK" || reason.empty()) {
            out.push_back("ERR CONCH NOTE <key> FALLBACK :: <detail>");
            return done();
        }
        log(k, "FALLBACK", member, "-", 0, reason);
        out.push_back("OK NOTED " + k.key + " FALLBACK");
        return done();
    }

    if (op == "QUEUE") {
        out.push_back("OK QUEUE " + k.key + " " + s_u64(k.queue.size()) + " waiting");
        std::size_t pos = 0;
        for (const auto& w : k.queue)
            out.push_back("position=" + s_u64(++pos) + " ticket=" + s_u64(w.ticket) + " member=" + w.member +
                          " session=" + w.session + " waited=" + s_u64(t - std::min(t, w.queued)) +
                          (w.offered ? " offered=yes" : " offered=no"));
        return done();
    }

    if (op == "TAKE") {
        std::uint64_t ttl = kDefaultTtl;
        std::string session = "default";
        for (std::size_t i = 2; i < tok.size(); ++i) {
            const std::string w = upper(tok[i]);
            if (w == "TTL" && i + 1 < tok.size() && parse_u64(tok[i + 1], ttl)) { ++i; continue; }
            if (w == "AS" && i + 1 < tok.size() && good_token(tok[i + 1])) { session = tok[++i]; continue; }
            out.push_back("ERR CONCH TAKE <key> [TTL <seconds>] [AS <session>] [:: reason]");
            return done();
        }
        ttl = std::clamp(ttl, kMinTtl, kMaxTtl);
        // Same session already holds it: the same lease, not a nested count (C-e).
        if (k.lease.lease_no && k.lease.holder == member && k.lease.session == session) {
            out.push_back("OK GRANTED " + k.key + " lease=" + s_u64(k.lease.lease_no) + " expires_in=" +
                          s_u64(k.lease.expires - t) + " renew_every=" + s_u64(std::max<std::uint64_t>(1, k.lease.ttl / 3)) + " (already yours)");
            return done();
        }
        auto mine = std::find_if(k.queue.begin(), k.queue.end(),
                                 [&](const Waiter& w) { return w.member == member && w.session == session; });
        if (!k.lease.lease_no && (k.queue.empty() || mine == k.queue.begin())) {
            if (mine != k.queue.end()) { save_waiter(k, *mine, 1); k.queue.erase(mine); }
            auto g = grant(k, member, session, ttl, reason, t);
            out.insert(out.end(), g.begin(), g.end());
            tick_key(k, t);
            return done();
        }
        if (mine != k.queue.end()) {
            mine->last_wait = t; save_waiter(k, *mine, 0);
            out.push_back(fmt_queued(k, *mine, static_cast<std::size_t>(mine - k.queue.begin()) + 1, t));
            return done();
        }
        if (k.queue.size() >= kMaxWaiters) { out.push_back("ERR CONCH: queue for " + k.key + " is full"); return done(); }
        Waiter w; w.ticket = k.next_ticket++; w.member = member; w.session = session; w.reason = reason;
        w.ttl = ttl; w.queued = t; w.last_wait = t;
        k.queue.push_back(w);
        save_waiter(k, w, 0);
        log(k, "QUEUE", member, session, 0, "ticket " + s_u64(w.ticket) + (reason.empty() ? "" : ": " + reason));
        tick_key(k, t);
        out.push_back(fmt_queued(k, k.queue.back(), k.queue.size(), t));
        return done();
    }

    std::uint64_t num = 0;
    const bool has_num = tok.size() > 2 && parse_u64(tok[2], num);

    if (op == "WAIT" || op == "LEAVE") {
        if (!has_num) { out.push_back("ERR CONCH " + op + " <key> <ticket>"); return done(); }
        auto it = std::find_if(k.queue.begin(), k.queue.end(), [&](const Waiter& w) { return w.ticket == num; });
        if (it == k.queue.end()) { out.push_back("ERR NO TICKET " + k.key + " " + s_u64(num) + " (skipped or left; TAKE again)"); return done(); }
        if (it->member != member) { out.push_back("ERR NOT YOUR TICKET " + k.key + " " + s_u64(num)); return done(); }
        if (op == "LEAVE") {
            log(k, "LEAVE", member, it->session, 0, "ticket " + s_u64(num));
            save_waiter(k, *it, 3);
            k.queue.erase(it);
            tick_key(k, t);
            out.push_back("OK LEFT " + k.key + " ticket=" + s_u64(num));
            return done();
        }
        it->last_wait = t;
        if (!k.lease.lease_no && it == k.queue.begin()) {
            Waiter w = *it;
            save_waiter(k, w, 1);
            k.queue.pop_front();
            auto g = grant(k, w.member, w.session, w.ttl, w.reason, t);
            out.insert(out.end(), g.begin(), g.end());
            tick_key(k, t);
            return done();
        }
        save_waiter(k, *it, 0);
        out.push_back(fmt_queued(k, *it, static_cast<std::size_t>(it - k.queue.begin()) + 1, t));
        return done();
    }

    if (op == "RENEW" || op == "RELEASE") {
        if (!has_num) { out.push_back("ERR CONCH " + op + " <key> <lease>"); return done(); }
        if (!(k.lease.lease_no == num && k.lease.holder == member)) {
            auto e = k.ended.find(num);
            if (e != k.ended.end() && e->second == "BREAK")   out.push_back("ERR BROKEN " + k.key + " lease=" + s_u64(num) + " (the owner took it back)");
            else if (e != k.ended.end() && e->second == "EXPIRE") out.push_back("ERR EXPIRED " + k.key + " lease=" + s_u64(num) + " (TAKE again)");
            else if (e != k.ended.end())                       out.push_back("ERR RELEASED " + k.key + " lease=" + s_u64(num));
            else                                               out.push_back("ERR NOT HOLDER " + k.key + " lease=" + s_u64(num));
            return done();
        }
        if (op == "RENEW") {
            k.lease.expires = t + k.lease.ttl;
            save_lease(k);
            log(k, "RENEW", member, k.lease.session, num, "");
            out.push_back("OK RENEWED " + k.key + " lease=" + s_u64(num) + " expires_in=" + s_u64(k.lease.ttl));
            return done();
        }
        k.ended[num] = "RELEASE";
        log(k, "RELEASE", member, k.lease.session, num, reason);
        k.lease = Lease{};
        save_lease(k);
        tick_key(k, t);
        out.push_back("OK RELEASED " + k.key + " lease=" + s_u64(num) + " next=" + (k.queue.empty() ? std::string("none") : k.queue.front().member));
        return done();
    }

    // BREAK (owner only: the server checks conch.break and is_owner_member before dispatch).
    if (!k.lease.lease_no) { out.push_back("ERR NOT HELD " + k.key); return done(); }
    if (reason.empty())    { out.push_back("ERR CONCH BREAK <key> :: <reason> (a reason is required)"); return done(); }
    const std::uint64_t was_no = k.lease.lease_no;
    const std::string was = k.lease.holder;
    k.ended[was_no] = "BREAK";
    log(k, "BREAK", member, k.lease.session, was_no, "was " + was + ": " + reason);
    k.lease = Lease{};
    save_lease(k);
    tick_key(k, t);
    out.push_back("OK BROKEN " + k.key + " was=" + was + " lease=" + s_u64(was_no));
    return done();
}

ConchBoard& daemon_board() {
    static ConchBoard board(default_bbs_dir());
    return board;
}


// ---- read-only view (a client that shares the store; ruling C-g: never writes) ----------------
std::vector<std::string> read_view(const std::string& dir, const std::string& rest, std::uint64_t t) {
    std::vector<std::string> out;
    std::istringstream iss(rest.substr(0, rest.find("::")));
    std::vector<std::string> tok; for (std::string w; iss >> w; ) tok.push_back(w);
    const std::string op = tok.empty() ? std::string("STATUS") : upper(tok[0]);
    if (op != "STATUS" && op != "QUEUE" && op != "LOG") {
        out.push_back("ERR CONCH " + clean(op, 32) + " needs the daemon (read-only view: STATUS, QUEUE, LOG)");
        return out;
    }
    if (dir.empty() || !fs::exists(tpath(dir, "SYSCONKEY"))) {
        out.push_back("ERR no conch tables in " + clean(dir, 300) + " yet (the daemon creates them on first CONCH)");
        return out;
    }
    std::string err;
    std::map<std::string, std::uint64_t> keys;   // registered key -> queue length
    { xbase::DbArea a;
      if (!open_table(dir, "SYSCONKEY", a, err)) { out.push_back("ERR " + clean(err, 400)); return out; }
      const std::uint64_t n = a.recCount64();
      for (std::uint64_t i = 1; i <= n; ++i) {
          if (!a.gotoRec64(i)) continue; RowR r{a};
          if (good_token(r.str("CKEY")) && upper(r.str("ACTIVE")) != "F") keys[r.str("CKEY")] = 0;
      }
      a.close(); }
    auto is_key = [&](const std::string& k) { return keys.count(k) > 0; };
    if (op == "LOG") { log_lines(dir, tok, is_key, out); return out; }

    std::vector<std::string> waiting;   // QUEUE rows, ticket order
    { xbase::DbArea a;
      if (!open_table(dir, "SYSCONQ", a, err)) { out.push_back("ERR " + clean(err, 400)); return out; }
      std::vector<std::pair<std::uint64_t, std::string>> w;
      const std::uint64_t n = a.recCount64();
      for (std::uint64_t i = 1; i <= n; ++i) {
          if (!a.gotoRec64(i)) continue; RowR r{a};
          if (r.u64("STATE") != 0 || !keys.count(r.str("CKEY"))) continue;
          ++keys[r.str("CKEY")];
          if (op == "QUEUE" && tok.size() > 1 && r.str("CKEY") == tok[1])
              w.emplace_back(r.u64("TICKET"), "ticket=" + s_u64(r.u64("TICKET")) + " member=" + r.str("MEMBER") +
                             " session=" + r.str("SESSION") + " waited=" + s_u64(t - std::min(t, r.u64("QUEUED"))));
      }
      a.close();
      std::sort(w.begin(), w.end());
      std::size_t pos = 0;
      for (auto& [num, s] : w) waiting.push_back("position=" + s_u64(++pos) + " " + s);
    }
    if (op == "QUEUE") {
        if (tok.size() < 2 || !keys.count(tok[1])) { out.push_back("ERR CONCH QUEUE <key> (CONCH STATUS lists them)"); return out; }
        out.push_back("OK QUEUE " + tok[1] + " " + s_u64(waiting.size()) + " waiting");
        out.insert(out.end(), waiting.begin(), waiting.end());
        return out;
    }
    if (tok.size() > 1 && !keys.count(tok[1])) { out.push_back("ERR CONCH: unknown key " + clean(tok[1], 64)); return out; }
    std::map<std::string, std::string> held;
    { xbase::DbArea a;
      if (!open_table(dir, "SYSCONCH", a, err)) { out.push_back("ERR " + clean(err, 400)); return out; }
      const std::uint64_t n = a.recCount64();
      for (std::uint64_t i = 1; i <= n; ++i) {
          if (!a.gotoRec64(i)) continue; RowR r{a};
          const std::string k = r.str("CKEY");
          if (!keys.count(k) || r.str("HOLDER").empty() || r.u64("LEASENO") == 0) continue;
          const std::uint64_t exp = r.u64("EXPIRES");
          if (exp <= t) { held[k] = "FREE queue=" + s_u64(keys[k]) + " (lease " + s_u64(r.u64("LEASENO")) + " of " +
                                    r.str("HOLDER") + " ran out; the daemon records it on its next call)"; continue; }
          held[k] = "HELD holder=" + r.str("HOLDER") + " session=" + r.str("SESSION") + " lease=" + s_u64(r.u64("LEASENO")) +
                    " expires_in=" + s_u64(exp - t) + " queue=" + s_u64(keys[k]) +
                    (r.str("REASON").empty() ? "" : " reason=" + r.str("REASON"));
      }
      a.close(); }
    std::vector<std::string> sel;
    if (tok.size() > 1) sel.push_back(tok[1]); else for (const auto& [k, q] : keys) sel.push_back(k);
    out.push_back("OK STATUS " + s_u64(sel.size()) + " key(s)");
    for (const auto& k : sel) out.push_back(k + " " + (held.count(k) ? held[k] : "FREE queue=" + s_u64(keys[k])));
    return out;
}

} // namespace dottalk::bbs::conch
