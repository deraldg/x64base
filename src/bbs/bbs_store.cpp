// @dottalk.file v1
// subsystem: bbs
// layer: engine-core
// owns: BBS store on DBF: boards, threads, posts; exchange guard (per-thread cap on posts with no person posting, closed threads take no posts)
// project: project.x64base.runtime
// lane: AIF-052
// owner: member.derald
// status: supported

// bbs_store.cpp -- DBF-backed store for the AI-BBS board (M1).
// Mirrors src/identity/identity_dbf_store.cpp idioms (RowW/RowR, create_dbf X64,
// 1-based DbArea slots vs 0-based findFieldCI, string-boundary encoding).
#include "bbs/bbs_store.hpp"
#include "bbs/bbs_schema.hpp"

#include "xbase.hpp"
#include "cli/append_fence.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase/field_name_policy.hpp"
#include "xbase/fields.hpp"
#include "xbase_locks.hpp"
#include "common/path_state.hpp"

#include <ctime>
#include <cstdlib>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

namespace dottalk::bbs {
namespace {

using schema::Table;

std::string join(const std::string& dir, const char* table) {
    return (fs::path(dir) / (std::string(table) + ".dbf")).string();
}
std::string s_u64(std::uint64_t v) { return std::to_string(v); }
std::string s_int(int v)           { return std::to_string(v); }
std::uint64_t now_epoch()          { return static_cast<std::uint64_t>(std::time(nullptr)); }

// AIF-176 exchange guard. One exchange = one post, counted per thread (owner Phase-0 A/C).
// D as ruled 2026-12-24 PT: the cap bounds posts IN A ROW WITH NO PERSON POSTING. A person's
// post restarts the count and is never refused by the cap; AI, service, external and
// unattributed posts all count. DOTTALK_BBS_EXCHANGE_CAP overrides the cap for the smoke
// test; values below 2 are ignored, so the guard cannot be configured off.
constexpr std::uint64_t kDefaultExchangeCap = 64;
constexpr int           kSystemPostKind     = 4;
constexpr int           kHumanAuthorKind    = 0;   // identity::MemberKind::Human, frozen in SYSPOST.AUTHKIND

// AUTHKIND 0 alone is not proof of a person: an unattributed post and the engine's own
// system post are both stored as author 0, kind 0. A person has a member id too.
bool by_person(std::uint64_t author_id, int author_kind) {
    return author_id != 0 && author_kind == kHumanAuthorKind;
}

// AIF-176: SYSPOST.BODY is a fixed-width C field. A longer body used to be cut off
// silently, which turned a hash in a game post into a different hash. Refuse instead.
bool fits(const std::string& body, const std::string& subject, std::string& err) {
    if (body.size() > schema::w::BODY) {
        err = "bbs: body is " + std::to_string(body.size()) + " bytes; the limit is " + std::to_string(schema::w::BODY);
        return false;
    }
    if (subject.size() > schema::w::SUBJ) {
        err = "bbs: subject is " + std::to_string(subject.size()) + " bytes; the limit is " + std::to_string(schema::w::SUBJ);
        return false;
    }
    return true;
}

std::uint64_t exchange_cap() {
    if (const char* e = std::getenv("DOTTALK_BBS_EXCHANGE_CAP")) {
        const unsigned long long v = std::strtoull(e, nullptr, 10);
        if (v >= 2) return static_cast<std::uint64_t>(v);
    }
    return kDefaultExchangeCap;
}

// Row writer over a freshly appended record.
struct RowW {
    xbase::DbArea& a; std::string& err; bool ok = true;
    void set(const char* col, const std::string& v) {
        if (!ok) return;
        int i = fields::findFieldCI(a, col);   // 0-based; -1 = missing
        if (i < 0) { ok = false; err = std::string("bbs save: missing column ") + col; return; }
        a.set(i + 1, v);                              // DbArea slots are 1-based
    }
};
// Row reader over the current record.
struct RowR {
    const xbase::DbArea& a;
    std::string str(const char* col) const {
        int i = fields::findFieldCI(a, col);
        return i >= 0 ? a.get(i + 1) : std::string();
    }
    std::uint64_t u64(const char* col) const {
        std::string v = str(col);
        return v.empty() ? 0ULL : std::strtoull(v.c_str(), nullptr, 10);
    }
    int i(const char* col) const { return static_cast<int>(u64(col)); }
};

bool create_table(const std::string& dir, const Table& t, std::string& err) {
    const std::string path = join(dir, t.name);
    // Never remove: ensure_bbs_tables calls this only when no file of the store exists.
    if (fs::exists(path)) { err = "bbs: refusing to overwrite " + path; return false; }
    std::vector<xbase::dbf_create::FieldSpec> fields = t.fields;
    std::vector<std::string> names; names.reserve(fields.size());
    for (const auto& f : fields) names.push_back(f.name);
    const auto plans = xbase::field_name_policy::plan_x64_unique_fallback(names);
    for (std::size_t k = 0; k < fields.size() && k < plans.size(); ++k)
        fields[k].descriptor_name = plans[k].descriptor_name;
    return xbase::dbf_create::create_dbf(path, fields, xbase::dbf_create::Flavor::X64, err);
}

bool open_table(const std::string& dir, const char* name, xbase::DbArea& a, std::string& err) {
    try { a.open(join(dir, name)); return true; }
    catch (const std::exception& e) { err = std::string("bbs: cannot open ") + name + ": " + e.what(); return false; }
}

// RAII whole-table lock for a write op. Uses the engine's cooperative FLOCK (cross-process,
// pid-stamped, stale-owner recovering) so dottalkpp and dottalk_bbsd can append to the shared
// board store concurrently and be serialized by the engine, not by convention. Appends grow the
// record-count header, so a whole-table lock (not a per-record lock) is the correct granularity.
// Release happens in the destructor while the area is still open (table_lock_path uses filename()).
// OI-043, 2026-09-19: REBUILT ON THE SHARED FENCE, keeping this type's own
// interface so no caller changes.
//
// What stood here was a THIRD hand-written copy of the table-lock protocol --
// cmd_commit.cpp had one, cmd_workspace.cpp had one, this file had one -- which
// is the shape that ends with two of them disagreeing. The shared guard now
// lives in include/cli/append_fence.hpp and this is a thin wrapper over it.
//
// AND THE COPY HAD A LATENT BUG THE SHARED ONE DOES NOT. `held =
// try_lock_table(...)` is TRUE when this process ALREADY held the lock, because
// the lock is re-entrant for its own owner by design -- so the destructor would
// RELEASE A FENCE THIS SCOPE DID NOT TAKE, tearing down an enclosing holder's
// protection. Nothing nests these locks today, so it never fired; it was a
// defect waiting for the first caller that nested them. cli::fence::TableFence
// asks who holds the lock before taking it and releases only what it acquired.
struct TableLock {
    cli::fence::TableFence fence;
    TableLock(xbase::DbArea& area, std::string& err) : fence(area) {
        if (!fence.ready && err.empty())
            err = "bbs: table busy (locked by another process)" + (fence.error.empty() ? std::string() : ": " + fence.error);
    }
    explicit operator bool() const { return fence.ready; }
    TableLock(const TableLock&) = delete;
    TableLock& operator=(const TableLock&) = delete;
};

// max(ID)+1 over a table; 1 if empty. Table must exist.
std::uint64_t next_id(const std::string& dir, const char* name, std::string& err) {
    xbase::DbArea a;
    if (!open_table(dir, name, a, err)) return 0;
    std::uint64_t mx = 0, n = a.recCount64();
    for (std::uint64_t i = 1; i <= n; ++i) { if (!a.gotoRec64(i)) continue; RowR r{a}; mx = std::max(mx, r.u64("ID")); }
    a.close();
    return mx + 1;
}

// Locate the 1-based record whose <idcol> == target; 0 if not found.
std::uint64_t find_rec(xbase::DbArea& a, const char* idcol, std::uint64_t target) {
    std::uint64_t n = a.recCount64();
    for (std::uint64_t i = 1; i <= n; ++i) {
        if (!a.gotoRec64(i)) continue;
        RowR r{a};
        if (r.u64(idcol) == target) return i;
    }
    return 0;
}

std::uint64_t board_id_for(const std::string& dir, const std::string& board_key, std::string& err) {
    xbase::DbArea a;
    if (!open_table(dir, "SYSBOARD", a, err)) return 0;
    std::uint64_t id = 0, n = a.recCount64();
    for (std::uint64_t i = 1; i <= n; ++i) { if (!a.gotoRec64(i)) continue; RowR r{a}; if (r.str("BKEY") == board_key) { id = r.u64("ID"); break; } }
    a.close();
    return id;
}

void seed_board(xbase::DbArea& a, std::string& err, std::uint64_t id, const char* bkey,
                const char* name, int kind, const char* postperm) {
    (void)cli::fence::append_fenced(a); RowW w{a, err};
    w.set("ID", s_u64(id)); w.set("BKEY", bkey); w.set("NAME", name); w.set("KIND", s_int(kind));
    w.set("POSTPERM", postperm); w.set("STATUS", "0");
    w.set("VFROM", s_u64(now_epoch())); w.set("VTHRU", "0"); w.set("ROWVER", "1");
    if (w.ok) a.writeCurrent();
}

// The default rooms every BBS starts with. This list is the single source of truth; append to
// it to add a standing room. top_up_boards() seeds these on a fresh store AND tops up any
// that are missing on an existing store, so a newly-added room (e.g. board.lounge) reaches
// already-populated installs without a destructive re-seed. KIND: 0=governance projection,
// 1=chat, 2=notice. POSTPERM: permission required to post ("" = system/read-only).
struct DefaultBoard { const char* bkey; const char* name; int kind; const char* postperm; };
inline const DefaultBoard kDefaultBoards[] = {
    { "board.governance", "Governance (grant requests)", 0, ""          },
    { "board.afb.chat",   "AFB local chat",              1, "bbs.post"  },
    { "board.notice",     "Notices",                     2, "bbs.post"  },
    { "board.lounge",     "The Lounge",                  1, "bbs.post"  },  // Derald + AI partners
    { "board.guestbook",  "Guestbook (leave a message)", 2, "bbs.guest" },  // guests: leave-a-message only
    { "board.worklog",    "Agent worklog / handoffs",    2, "bbs.post"  },  // AIF-057: async pickup/dropoff
    { "board.games",      "Agent matches (turn-based)",  1, "bbs.post"  },  // AIF-176: one thread per match
};

// True if a row with this BKEY already exists (idempotency guard for top-up).
bool board_key_present(xbase::DbArea& a, const char* bkey) {
    std::uint64_t n = a.recCount64();
    for (std::uint64_t i = 1; i <= n; ++i) { if (!a.gotoRec64(i)) continue; RowR r{a}; if (r.str("BKEY") == bkey) return true; }
    return false;
}

} // namespace

std::string default_bbs_dir() {
    return (dottalk::paths::get_slot(dottalk::paths::Slot::DATA) / "metadata" / schema::kBbsDir).string();
}

std::string board_postperm(const std::string& dir, const std::string& board_key) {
    std::string err;
    xbase::DbArea a;
    if (!open_table(dir, "SYSBOARD", a, err)) return {};
    std::string perm;
    std::uint64_t n = a.recCount64();
    for (std::uint64_t i = 1; i <= n; ++i) {
        if (!a.gotoRec64(i)) continue;
        RowR r{a};
        if (r.str("BKEY") == board_key) { perm = r.str("POSTPERM"); break; }
    }
    a.close();
    return perm;
}

StoreState bbs_store_state(const std::string& dir, std::string& detail) {
    detail.clear();
    std::string missing;
    std::size_t have = 0, total = 0;
    for (const auto& t : schema::all_tables()) {
        ++total;
        std::error_code ec;
        if (fs::exists(join(dir, t.name), ec)) ++have;
        else missing += (missing.empty() ? "" : ", ") + std::string(t.name);
    }
    if (have == total) return StoreState::Ready;

    // A sidecar (memo, index) that outlived its table is a survivor too. Locks are not data.
    std::string left;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() == ".lock") continue;
        for (const auto& t : schema::all_tables())
            if (it->path().stem().string() == t.name) left += (left.empty() ? "" : ", ") + it->path().filename().string();
    }
    if (left.empty()) {
        detail = "no BBS tables in " + dir;
        return StoreState::Absent;
    }
    detail = "missing in " + dir + ": " + missing + " (still there: " + left + ")";
    return StoreState::Partial;
}

namespace {

// Seed or top up the default rooms of a store whose three tables exist.
bool top_up_boards(const std::string& dir, std::string& err) {
    err.clear();                                // the verdict below is err.empty()
    // Seed (fresh) or top-up (existing) the default rooms. Idempotent by BKEY: existing boards
    // keep their ids and are never duplicated; a newly-added default is appended with the next
    // free id. This is what lets board.lounge appear on an already-seeded install with no
    // re-seed and no data loss.
    xbase::DbArea a;
    if (!open_table(dir, "SYSBOARD", a, err)) return false;
    {
        TableLock lk(a, err);                   // serialize the append against the other process
        if (!lk) { a.close(); return false; }
        std::uint64_t nextid = 0, n = a.recCount64();
        for (std::uint64_t i = 1; i <= n; ++i) { if (!a.gotoRec64(i)) continue; RowR r{a}; nextid = std::max(nextid, r.u64("ID")); }
        ++nextid;                               // 1 on an empty table, else max(ID)+1
        for (const auto& b : kDefaultBoards) {
            if (board_key_present(a, b.bkey)) continue;
            seed_board(a, err, nextid++, b.bkey, b.name, b.kind, b.postperm);
            if (!err.empty()) break;
        }
    }                                           // release FLOCK while the area is still open
    a.close();
    return err.empty();
}

// Every read and write passes here. It never creates a table.
bool require_store(const std::string& dir, std::string& err) {
    std::string detail;
    switch (bbs_store_state(dir, detail)) {
        case StoreState::Ready:   return top_up_boards(dir, err);
        case StoreState::Absent:  err = "bbs: " + detail + ". If there were posts, restore them from a backup; "
                                        "for a new BBS run BBS INIT"; return false;
        case StoreState::Partial: err = "bbs: " + detail + ". Restore the missing tables from a backup; "
                                        "nothing was created or changed"; return false;
    }
    return false;
}

} // namespace

bool ensure_bbs_tables(const std::string& dir, std::string& err) {
    std::string detail;
    const StoreState state = bbs_store_state(dir, detail);
    if (state == StoreState::Partial) return require_store(dir, err);
    if (state == StoreState::Absent) {
        std::error_code ec;
        fs::create_directories(dir, ec);
        if (ec) { err = "bbs: cannot create dir " + dir + ": " + ec.message(); return false; }
        for (const auto& t : schema::all_tables())
            if (!create_table(dir, t, err)) return false;
    }
    return top_up_boards(dir, err);
}

bool list_boards(const std::string& dir, std::vector<Board>& out, std::string& err) {
    out.clear();
    if (!require_store(dir, err)) return false;
    xbase::DbArea a;
    if (!open_table(dir, "SYSBOARD", a, err)) return false;
    std::uint64_t n = a.recCount64();
    for (std::uint64_t i = 1; i <= n; ++i) {
        if (!a.gotoRec64(i)) continue; RowR r{a};
        out.push_back(Board{ r.u64("ID"), r.str("BKEY"), r.str("NAME"), r.i("KIND"), r.str("POSTPERM"), r.i("STATUS") });
    }
    a.close();
    return true;
}

bool read_board(const std::string& dir, const std::string& board_key,
                std::optional<std::uint64_t> thread_id, std::uint64_t last_n,
                std::vector<Thread>& threads, std::vector<Post>& posts, std::string& err) {
    threads.clear(); posts.clear();
    if (!require_store(dir, err)) return false;
    const std::uint64_t bid = board_id_for(dir, board_key, err);
    if (bid == 0) { err = "bbs: no such board " + board_key; return false; }

    { xbase::DbArea a;
      if (!open_table(dir, "SYSTHREAD", a, err)) return false;
      std::uint64_t n = a.recCount64();
      for (std::uint64_t i = 1; i <= n; ++i) { if (!a.gotoRec64(i)) continue; RowR r{a};
          if (r.u64("BOARDID") != bid) continue;
          threads.push_back(Thread{ r.u64("ID"), r.u64("BOARDID"), r.str("SUBJECT"), r.u64("OPENEDBY"), r.u64("OPENAT"), r.i("STATE"), r.u64("LASTPOST") }); }
      a.close(); }

    { xbase::DbArea a;
      if (!open_table(dir, "SYSPOST", a, err)) return false;
      std::uint64_t n = a.recCount64();
      for (std::uint64_t i = 1; i <= n; ++i) { if (!a.gotoRec64(i)) continue; RowR r{a};
          if (r.u64("BOARDID") != bid) continue;
          if (thread_id && r.u64("THREADID") != *thread_id) continue;
          posts.push_back(Post{ r.u64("ID"), r.u64("BOARDID"), r.u64("THREADID"), r.u64("AUTHORID"),
                                r.i("AUTHKIND"), r.i("KIND"), r.str("BODY"), r.u64("REFGRANT"),
                                r.str("RUNID"), r.u64("POSTAT"), r.i("STATUS") }); }
      a.close(); }

    // Governance board also projects live SYSGRANT rows (read-only).
    if (board_key == "board.governance") {
        std::vector<Post> gov;
        std::string gerr;
        if (project_governance("", gov, gerr)) for (auto& p : gov) posts.push_back(std::move(p));
    }

    if (last_n > 0 && posts.size() > last_n) posts.erase(posts.begin(), posts.end() - static_cast<long>(last_n));
    return true;
}

bool post_new(const std::string& dir, const std::string& board_key, const std::string& subject,
              const std::string& body, std::uint64_t author_id, int author_kind,
              std::uint64_t& new_post_id, std::string& err) {
    if (!fits(body, subject, err)) return false;
    if (!require_store(dir, err)) return false;
    if (board_key == "board.governance") { err = "bbs: board.governance is a read-only projection; use USER REQUEST"; return false; }
    const std::uint64_t bid = board_id_for(dir, board_key, err);
    if (bid == 0) { err = "bbs: no such board " + board_key; return false; }

    const std::uint64_t tid = next_id(dir, "SYSTHREAD", err); if (!err.empty()) return false;
    const std::uint64_t pid = next_id(dir, "SYSPOST", err);   if (!err.empty()) return false;
    const std::uint64_t now = now_epoch();

    { xbase::DbArea a; if (!open_table(dir, "SYSTHREAD", a, err)) return false;
      bool wrote = false;
      { TableLock lk(a, err);
        if (lk) { (void)cli::fence::append_fenced(a); RowW w{a, err};
          w.set("ID", s_u64(tid)); w.set("BOARDID", s_u64(bid)); w.set("SUBJECT", subject);
          w.set("OPENEDBY", s_u64(author_id)); w.set("OPENAT", s_u64(now)); w.set("STATE", "0"); w.set("LASTPOST", s_u64(pid));
          if (w.ok) { a.writeCurrent(); wrote = true; } } }
      a.close(); if (!wrote) return false; }

    { xbase::DbArea a; if (!open_table(dir, "SYSPOST", a, err)) return false;
      bool wrote = false;
      { TableLock lk(a, err);
        if (lk) { (void)cli::fence::append_fenced(a); RowW w{a, err};
          w.set("ID", s_u64(pid)); w.set("BOARDID", s_u64(bid)); w.set("THREADID", s_u64(tid));
          w.set("AUTHORID", s_u64(author_id)); w.set("AUTHKIND", s_int(author_kind)); w.set("KIND", "0");
          w.set("BODY", body); w.set("REFGRANT", "0"); w.set("RUNID", ""); w.set("POSTAT", s_u64(now)); w.set("STATUS", "0");
          if (w.ok) { a.writeCurrent(); wrote = true; } } }
      a.close(); if (!wrote) return false; }

    new_post_id = pid;
    return true;
}

bool reply_to(const std::string& dir, std::uint64_t post_id, const std::string& body,
              std::uint64_t author_id, int author_kind, std::uint64_t& new_post_id, std::string& err) {
    if (!fits(body, std::string(), err)) return false;
    if (!require_store(dir, err)) return false;
    // Resolve the parent post's board + thread.
    std::uint64_t bid = 0, tid = 0;
    { xbase::DbArea a; if (!open_table(dir, "SYSPOST", a, err)) return false;
      std::uint64_t rec = find_rec(a, "ID", post_id);
      if (rec == 0) { a.close(); err = "bbs: no such post " + std::to_string(post_id); return false; }
      a.gotoRec64(rec); RowR r{a}; bid = r.u64("BOARDID"); tid = r.u64("THREADID"); a.close(); }

    // AIF-176 exchange guard, part 1: a closed thread takes no more posts. Before this,
    // STATE=2 was a label that nothing enforced.
    { xbase::DbArea a; if (!open_table(dir, "SYSTHREAD", a, err)) return false;
      std::uint64_t rec = find_rec(a, "ID", tid);
      const int state = rec ? (a.gotoRec64(rec), RowR{a}.i("STATE")) : 0;
      a.close();
      if (state == 2) { err = "bbs: thread " + std::to_string(tid) + " is closed"; return false; } }

    // AIF-176 exchange guard, part 2: count, allocate and append under ONE table fence, so
    // two writers can neither take the same post id (next_id used to scan outside the lock)
    // nor both slip under the cap.
    const std::uint64_t cap = exchange_cap();
    const std::uint64_t now = now_epoch();
    std::uint64_t pid = 0;
    const bool person = by_person(author_id, author_kind);
    bool trip = false, refused = false;
    { xbase::DbArea a; if (!open_table(dir, "SYSPOST", a, err)) return false;
      bool wrote = false;
      { TableLock lk(a, err);
        if (lk) {
          // in_run = this thread's posts since a person last posted (record order = append order).
          std::uint64_t mx = 0, in_run = 0, n = a.recCount64();
          for (std::uint64_t i = 1; i <= n; ++i) { if (!a.gotoRec64(i)) continue; RowR r{a};
              mx = std::max(mx, r.u64("ID"));
              if (r.u64("THREADID") != tid) continue;
              if (by_person(r.u64("AUTHORID"), r.i("AUTHKIND"))) in_run = 0; else ++in_run; }
          if (!person && in_run >= cap) { refused = true; trip = true; }
          else {
            pid = mx + 1;
            (void)cli::fence::append_fenced(a); RowW w{a, err};
            w.set("ID", s_u64(pid)); w.set("BOARDID", s_u64(bid)); w.set("THREADID", s_u64(tid));
            w.set("AUTHORID", s_u64(author_id)); w.set("AUTHKIND", s_int(author_kind)); w.set("KIND", "1");
            w.set("BODY", body); w.set("REFGRANT", "0"); w.set("RUNID", ""); w.set("POSTAT", s_u64(now)); w.set("STATUS", "0");
            if (w.ok) { a.writeCurrent(); wrote = true; }
            if (wrote && !person && in_run + 1 >= cap) {
              // The post that reaches the cap lands, then the engine says so on the thread
              // itself: one attributed system post, KIND=4, author 0 (the engine).
              trip = true;
              (void)cli::fence::append_fenced(a); RowW g{a, err};
              g.set("ID", s_u64(pid + 1)); g.set("BOARDID", s_u64(bid)); g.set("THREADID", s_u64(tid));
              g.set("AUTHORID", "0"); g.set("AUTHKIND", "0"); g.set("KIND", s_int(kSystemPostKind));
              g.set("BODY", "[exchange guard] thread " + s_u64(tid) + " reached its cap of " + s_u64(cap) +
                            " posts with no person posting and is closed by the engine (AIF-176)");
              g.set("REFGRANT", "0"); g.set("RUNID", ""); g.set("POSTAT", s_u64(now)); g.set("STATUS", "0");
              if (g.ok) a.writeCurrent();
            }
          } } }
      a.close();
      if (!refused && !wrote) return false; }

    // Thread bookkeeping: LASTPOST, and STATE=2 when the guard tripped.
    { xbase::DbArea a; if (!open_table(dir, "SYSTHREAD", a, err)) return false;
      { TableLock lk(a, err);
        if (lk) { std::uint64_t rec = find_rec(a, "ID", tid);
          if (rec) { a.gotoRec64(rec);
                     if (pid) { int idx = fields::findFieldCI(a, "LASTPOST"); if (idx >= 0) a.set(idx + 1, s_u64(trip ? pid + 1 : pid)); }
                     if (trip) { int st = fields::findFieldCI(a, "STATE"); if (st >= 0) a.set(st + 1, "2"); }
                     a.writeCurrent(); } } }
      a.close(); }

    if (refused) { err = "bbs: thread " + s_u64(tid) + " reached its exchange cap (" + s_u64(cap) + " posts with no person posting); closed"; return false; }
    new_post_id = pid;
    return true;
}

bool close_thread(const std::string& dir, std::uint64_t thread_id, std::string& err) {
    if (!require_store(dir, err)) return false;
    xbase::DbArea a; if (!open_table(dir, "SYSTHREAD", a, err)) return false;
    bool done = false;
    { TableLock lk(a, err);
      if (lk) { std::uint64_t rec = find_rec(a, "ID", thread_id);
        if (rec == 0) { err = "bbs: no such thread " + std::to_string(thread_id); }
        else { a.gotoRec64(rec);
          int idx = fields::findFieldCI(a, "STATE");
          if (idx >= 0) a.set(idx + 1, "2");   // 2 = closed
          a.writeCurrent(); done = true; } } }
    a.close();
    return done;
}

bool project_governance(const std::string& identity_dir_in, std::vector<Post>& out, std::string& err) {
    out.clear();
    // Default to the identity metadata dir if not supplied.
    std::string identity_dir = identity_dir_in;
    if (identity_dir.empty())
        identity_dir = (dottalk::paths::get_slot(dottalk::paths::Slot::DATA) / "metadata" / "identity").string();
    const std::string grant = (fs::path(identity_dir) / "SYSGRANT.dbf").string();
    if (!fs::exists(grant)) return true;   // no grants yet -> empty projection (not an error)

    xbase::DbArea a;
    try { a.open(grant); } catch (const std::exception& e) { err = std::string("bbs: cannot open SYSGRANT: ") + e.what(); return false; }
    std::uint64_t n = a.recCount64();
    for (std::uint64_t i = 1; i <= n; ++i) {
        if (!a.gotoRec64(i)) continue; RowR r{a};
        // Render a grant row as a read-only governance post.
        Post p;
        p.id        = r.u64("ID");
        p.board_id  = 1;                    // board.governance
        p.thread_id = r.u64("ID");          // one thread per grant
        p.author_id = r.u64("REQBY");
        p.author_kind = 0;
        p.kind      = 2;                    // agent_prompt
        p.ref_grant = r.u64("ID");
        p.post_at   = r.u64("GRANTAT");
        p.status    = 0;
        // STATUS codes in SYSGRANT: 0=Requested 1=Granted 2=Denied 3=Expired 4=Revoked (per identity enum order).
        const int gs = r.i("STATUS");
        const char* label = gs == 0 ? "REQUESTED" : gs == 1 ? "GRANTED" : gs == 2 ? "DENIED" : gs == 3 ? "EXPIRED" : "REVOKED";
        p.body = std::string("[grant ") + label + "] scope=" + r.str("ACTSCOPE") + " reason=" + r.str("REASON");
        out.push_back(std::move(p));
    }
    a.close();
    return true;
}

} // namespace dottalk::bbs
