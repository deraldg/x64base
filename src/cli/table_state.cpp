// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "cli/table_state.hpp"
#include "cli/table_row_locks.hpp"

#include <algorithm>   // std::max, for next_insert_key
#include <array>
#include <atomic>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstring>
#include <stdexcept>
#include <iostream>
#include <map>
#include <mutex>
#include <set>
#include <iomanip>   // for std::setw, std::hex
#include <sstream>

#include "xbase.hpp"
#include "cli/append_fence.hpp"
#include "cli/row_key_plan.hpp"  // WM-11: the keys a new row is given
#include "xbase/durable.hpp"   // AIF-161: durable_sync before the log dies
#include "common/path_state.hpp"  // AIF-160: the SYS slot, and what it exempts
#include "cli/group_log.hpp"      // AIF-160: the P marker asks the group log
#include "xbase_locks.hpp"        // AIF-178 M1: the journal's owner lock

#include <filesystem>
#include <optional>      // WM-3d: a created store's owner
#include <string_view>
#include <thread>
#include <unordered_set>
#include <vector>

#ifdef _WIN32
  #include <io.h>
  #include <windows.h>
#else
  #include <unistd.h>
#endif

namespace dottalk::table {

// Durable sync of the WAL file: flush the C stdio buffer to the OS, then force
// the OS to flush to stable storage (FlushFileBuffers on Windows / fsync).
static bool wal_durable_sync(std::FILE* fp) {
    if (!fp) return false;
    if (std::fflush(fp) != 0) return false;
#ifdef _WIN32
    const int fd = _fileno(fp);
    if (fd < 0) return false;
    const intptr_t h = _get_osfhandle(fd);
    if (h == -1) return false;
    return FlushFileBuffers(reinterpret_cast<HANDLE>(h)) != 0;
#else
    return ::fsync(::fileno(fp)) == 0;
#endif
}

static long long wal_offset(std::FILE* fp) {
#ifdef _WIN32
    return _ftelli64(fp);
#else
    return static_cast<long long>(ftello(fp));
#endif
}

static bool wal_cut(std::FILE* fp, long long offset) {
#ifdef _WIN32
    return _chsize_s(_fileno(fp), offset) == 0 && _fseeki64(fp, offset, SEEK_SET) == 0;
#else
    return ftruncate(fileno(fp), static_cast<off_t>(offset)) == 0 && fseeko(fp, static_cast<off_t>(offset), SEEK_SET) == 0;
#endif
}

// Adds records to the log, all of them or nothing: a part of one that stays
// would make the next one unreadable.
static bool wal_append(BufferJournalInfo& j, const std::string& recs, bool durable) {
    if (!j.fp || j.torn) return false;
    const long long at = std::fflush(j.fp) == 0 ? wal_offset(j.fp) : -1;
    if (at < 0) { j.torn = true; return false; }
    if (std::fwrite(recs.data(), 1, recs.size(), j.fp) == recs.size() &&
        (durable ? wal_durable_sync(j.fp) : std::fflush(j.fp) == 0)) return true;
    (void)std::fflush(j.fp);
    j.torn = !wal_cut(j.fp, at);
    return false;
}

// Takes a log away that has nothing more to say. On Windows a program reading it
// stops that for a moment, so it is tried again; a log that stays is emptied.
static void remove_log(const std::string& path) {
    std::error_code ec;
    for (int i = 0; i < 50; ++i) {
        std::filesystem::remove(path, ec);
        if (!ec) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    std::filesystem::resize_file(path, 0, ec);
}

// One whole number, greater than zero, and nothing else. A stream reads "2x" as
// 2, "-3" as a very large number, and one that is too large as the largest.
static bool whole_number(std::string_view text, std::uint64_t& out) {
    const auto [stop, bad] = std::from_chars(text.data(), text.data() + text.size(), out);
    return bad == std::errc{} && stop == text.data() + text.size() && out != 0;
}

// The numbers after a record's tag, or false when one of them is not one.
static bool whole_numbers(const std::string& line, std::vector<std::uint64_t>& out) {
    std::istringstream is(line);
    std::string text;
    is >> text;   // the tag
    std::uint64_t n = 0;
    for (out.clear(); is >> text; out.push_back(n)) if (!whole_number(text, n)) return false;
    return true;
}

// The lines of a log. False when it cannot be read to its end: what is missing
// may be its marker, so it must not be taken for a log that decided nothing.
static bool read_log(const std::string& path, std::vector<std::string>& lines, std::string& unfinished) {
    std::FILE* fp = std::fopen(path.c_str(), "rb");
    if (!fp) return false;
    std::string cur;
    int ch;
    while ((ch = std::fgetc(fp)) != EOF) {
        if (ch == '\n') { lines.push_back(cur); cur.clear(); }
        else if (ch != '\r') cur.push_back(static_cast<char>(ch));
    }
    const bool good = std::ferror(fp) == 0;
    std::fclose(fp);
    unfinished = std::move(cur);
    return good;
}

// Hex-encode arbitrary stored bytes so they survive the line-based .tbj format.
static void wal_append_hex(std::string& out, const std::string& raw) {
    static const char* const H = "0123456789ABCDEF";
    for (unsigned char c : raw) {
        out.push_back(H[(c >> 4) & 0xF]);
        out.push_back(H[c & 0xF]);
    }
}

// Decode a hex string (as written by wal_append_hex) back to raw bytes.
static bool wal_hex_decode(const std::string& hex, std::string& out) {
    if (hex.size() % 2 != 0) return false;
    auto nyb = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };
    out.clear();
    out.reserve(hex.size() / 2);
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        const int hi = nyb(hex[i]);
        const int lo = nyb(hex[i + 1]);
        if (hi < 0 || lo < 0) return false;
        out.push_back(static_cast<char>((hi << 4) | lo));
    }
    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// Static Data
// ─────────────────────────────────────────────────────────────────────────────

// WM-3d (AIF-177): one store per SQL connection. See TableStateStore in the
// header. The default store is the one every CLI path has always used.
class TableStateStore {
public:
    TableStateStore() = default;   // the default store: the process owner
    explicit TableStateStore(const xbase::locks::Owner& owner) : owner_(owner) {}

    std::array<AreaState, xbase::MAX_AREA> areas{};

    const xbase::locks::Owner& owner() const {
        // Read through, never copied, for the default store: the process
        // owner's member can be set after start-up.
        return owner_ ? *owner_ : xbase::locks::current_owner();
    }
    bool is_default() const noexcept { return !owner_; }

private:
    std::optional<xbase::locks::Owner> owner_;
};

static TableStateStore& default_table_state_store() {
    static TableStateStore* store = new TableStateStore();   // never destroyed: used at exit
    return *store;
}

static thread_local TableStateStore* t_table_state_store = nullptr;

static TableStateStore& current_table_state_store() {
    return t_table_state_store ? *t_table_state_store : default_table_state_store();
}

static std::array<AreaState, xbase::MAX_AREA>& state_store() {
    return current_table_state_store().areas;
}

void TableStateStoreDeleter::operator()(TableStateStore* store) const noexcept {
    if (!store) return;
    // A connection that goes away releases what it holds: open logs close and
    // their owner locks are returned, exactly as clear_journal_state does.
    TableStateStore* prior = t_table_state_store;
    t_table_state_store = store;
    for (int i = 0; i < xbase::MAX_AREA; ++i) {
        try { clear_journal_state(i); } catch (...) {}
    }
    t_table_state_store = prior;
    delete store;
}

TableStateStorePtr create_table_state_store(const xbase::locks::Owner& owner) {
    return TableStateStorePtr(new TableStateStore(owner));
}

const xbase::locks::Owner& store_lock_owner() {
    return current_table_state_store().owner();
}

void set_current_table_state_store(TableStateStore* store) noexcept {
    t_table_state_store = store;
}

TableStateStoreScope::TableStateStoreScope(TableStateStore* store) noexcept
    : prior_(t_table_state_store) {
    if (store) t_table_state_store = store;
}

TableStateStoreScope::~TableStateStoreScope() { t_table_state_store = prior_; }

// ─────────────────────────────────────────────────────────────────────────────
// Helpers
// ─────────────────────────────────────────────────────────────────────────────

static inline bool any_stale_bits(const AreaState& s) {
    for (int i = 0; i < kWords; ++i) {
        if (s.stale_bits[i] != 0) return true;
    }
    return false;
}

// ─────────────────────────────────────────────────────────────────────────────
// State Access
// ─────────────────────────────────────────────────────────────────────────────

bool get_state(int area0, AreaState& out) {
    if (!in_range(area0)) return false;
    out = state_store()[area0];
    return true;
}

bool is_enabled(int area0) {
    return in_range(area0) && state_store()[area0].enabled;
}

bool is_dirty(int area0) {
    return in_range(area0) && state_store()[area0].dirty;
}

bool is_stale(int area0) {
    if (!in_range(area0)) return false;
    const auto& s = state_store()[area0];
    return s.stale_any || any_stale_bits(s);
}

// ─────────────────────────────────────────────────────────────────────────────
// Setters
// ─────────────────────────────────────────────────────────────────────────────

void set_enabled(int area0, bool enabled) {
    if (!in_range(area0)) return;
    auto& s = state_store()[area0];
    s.enabled = enabled;
    if (enabled) {
        s.tb.clear();
        settle_row_locks(area0);
    }
}

void set_dirty(int area0, bool dirty) {
    if (!in_range(area0)) return;
    state_store()[area0].dirty = dirty;
}

void set_stale(int area0, bool stale) {
    if (!in_range(area0)) return;
    auto& s = state_store()[area0];
    if (stale) {
        s.stale_any = true;
    } else {
        s.stale_any = false;
        std::memset(s.stale_bits, 0, sizeof(s.stale_bits));
    }
}

void mark_stale_field(int area0, int field1) {
    if (!in_range(area0)) return;
    if (field1 <= 0 || field1 > kMaxFields) return;

    auto& s = state_store()[area0];
    const int idx0 = field1 - 1;
    const int word = idx0 / 64;
    const int bit  = idx0 % 64;
    s.stale_bits[word] |= (std::uint64_t{1} << bit);
}

void clear_stale_fields(int area0) {
    if (!in_range(area0)) return;
    std::memset(state_store()[area0].stale_bits, 0, sizeof(state_store()[area0].stale_bits));
}

bool get_stale_fields(int area0, std::vector<int>& out_field1) {
    out_field1.clear();
    if (!in_range(area0)) return false;

    const auto& s = state_store()[area0];
    for (int field1 = 1; field1 <= kMaxFields; ++field1) {
        const int idx0 = field1 - 1;
        const int word = idx0 / 64;
        const int bit  = idx0 % 64;
        if (s.stale_bits[word] & (std::uint64_t{1} << bit)) {
            out_field1.push_back(field1);
        }
    }
    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// Global Operations
// ─────────────────────────────────────────────────────────────────────────────

void set_enabled_all(bool enabled) {
    for (int i = 0; i < xbase::MAX_AREA; ++i) set_enabled(i, enabled);
}

void clear_dirty_all() {
    for (int i = 0; i < xbase::MAX_AREA; ++i) {
        state_store()[i].dirty = false;
        state_store()[i].tb.clear();
        settle_row_locks(i);
    }
}

void clear_stale_all() {
    for (int i = 0; i < xbase::MAX_AREA; ++i) {
        state_store()[i].stale_any = false;
        std::memset(state_store()[i].stale_bits, 0, sizeof(state_store()[i].stale_bits));
    }
}

int count_enabled() {
    int n = 0;
    for (int i = 0; i < xbase::MAX_AREA; ++i)
        if (state_store()[i].enabled) ++n;
    return n;
}

int count_dirty() {
    int n = 0;
    for (int i = 0; i < xbase::MAX_AREA; ++i)
        if (state_store()[i].dirty) ++n;
    return n;
}

int count_stale() {
    int n = 0;
    for (int i = 0; i < xbase::MAX_AREA; ++i)
        if (is_stale(i)) ++n;
    return n;
}

void reset_all() {
    for (auto& state : state_store()) {
        state = AreaState{};
    }
}


// ─────────────────────────────────────────────────────────────────────────────
// Persistent Buffer / Journal Stubs
// ─────────────────────────────────────────────────────────────────────────────

BufferPersistenceMode persistence_mode(int area0) {
    if (!in_range(area0)) return BufferPersistenceMode::RamOnly;
    return state_store()[area0].journal.mode;
}

bool is_persistent_enabled(int area0) {
    return persistence_mode(area0) == BufferPersistenceMode::RamJournal;
}

void set_persistence_mode(int area0, BufferPersistenceMode mode) {
    if (!in_range(area0)) return;
    auto& j = state_store()[area0].journal;
    j.mode = mode;
    j.open = (mode == BufferPersistenceMode::RamJournal);

    // Stub only. Future implementation should create/open the append-only
    // journal here if RAM+JOURNAL mode is selected.
}

std::string journal_path(int area0) {
    if (!in_range(area0)) return {};
    return state_store()[area0].journal.path;
}

void set_journal_path(int area0, const std::string& path) {
    if (!in_range(area0)) return;
    state_store()[area0].journal.path = path;
}

static constexpr const char* kUnfinishedMember = "journal.unfinished";   // journal_note_unfinished

// AIF-178 M1. Give back the journal's owner lock, if this area holds it.
// Called where the transaction ENDS -- the log was removed, or it is being
// abandoned to recovery -- never while the log is still this area's to write.
static void release_journal_lock(BufferJournalInfo& j) {
    if (j.owns_log && !j.lock_path.empty()) {
        std::string ignored;
        if (!xbase::locks::unlock_path(j.lock_path, store_lock_owner(), &ignored) && j.decided &&
            !xbase::locks::set_path_lock_member(j.lock_path, store_lock_owner(), kUnfinishedMember))
            j.mute_lock = j.lock_path;
    }
    j.owns_log = false;
    j.lock_path.clear();
}

static thread_local std::set<int> t_committing;   // work areas whose COMMIT runs now

static AreaFileResolver g_area_file_resolver = nullptr;   // AIF-178 M1

void set_area_file_resolver(AreaFileResolver resolver) {
    g_area_file_resolver = resolver;
}

void clear_journal_state(int area0) {
    if (!in_range(area0)) return;
    auto& j = state_store()[area0].journal;
    if (j.fp) { std::fclose(j.fp); j.fp = nullptr; }
    release_journal_lock(j);
    j.open_refused = false;
    j.path.clear();
    j.open = false;
    j.change_count = 0;
    j.prepared = false;
    j.decided = false;
    j.commit_marked = false;
    j.unfinished = false;
    j.torn = false;
    j.chunks_done = 0;

    // Deliberately do not force mode back to RamOnly. Mode is a user/session
    // setting; COMMIT/ROLLBACK should close or clear journal state without
    // silently changing the selected buffering mode.
}

static std::string default_journal_path_for_area(int area0) {
    std::ostringstream oss;
    oss << "area" << area0 << ".tbj";
    return oss.str();
}

// ---------------------------------------------------------------------------
// ENGINE STATE IS WRITTEN DIRECTLY, AND THAT IS ENFORCED RATHER THAN ASSUMED.
//
// The SYS slot holds engine-owned tables that cannot be rebuilt from anything --
// the multi-area commit group log first among them. Two things must be true of
// every table under it, and BOTH are structural rather than conventional:
//
//   1. IT IS NEVER TABLE-BUFFERED. A buffered write goes through the WAL, so a
//      SYS table could acquire a `.tbj`.
//   2. IT IS NEVER RECOVERED. Which is the reason for (1): recovering a `P`
//      span requires asking the group log whether its group committed, and if
//      the group log itself could carry a journal, recovering it would require
//      asking the file being recovered. That is not a deadlock -- it is a table
//      opening itself -- and it has to be made IMPOSSIBLE rather than avoided.
//
// `writeCurrent()` is the direct path and does not re-enter TABLE BUFFER, which
// is why there is no bootstrap problem today. THAT IS A PROPERTY OF THE CURRENT
// CODE, NOT A GUARANTEE. A convention that is only documented is one refactor
// away from being untrue, and this tree has a folder of findings about exactly
// that gap. So the rule is a predicate, and the predicate is called.
//
// IT IS A RULE ABOUT LOCATION, NOT A REGISTRY OF PATHS. A list of exempt files
// has to be populated by somebody at startup, and a guard that depends on
// registration is off whenever registration is missed -- "a gate that does not
// read a file can still depend on it". Being UNDER SYS is intrinsic: a table
// cannot be moved there by accident and cannot forget to register.
bool is_engine_state_file(const std::string& file_path) {
    namespace fs = std::filesystem;
    if (file_path.empty()) return false;

    fs::path sys_root;
    try { sys_root = dottalk::paths::get_slot(dottalk::paths::Slot::SYS); }
    catch (...) { return false; }
    if (sys_root.empty()) return false;

    std::error_code ec;
    fs::path file = fs::weakly_canonical(fs::path(file_path), ec);
    if (ec) { ec.clear(); file = fs::path(file_path).lexically_normal(); }
    fs::path root = fs::weakly_canonical(sys_root, ec);
    if (ec) { ec.clear(); root = sys_root.lexically_normal(); }

    // COMPONENT-WISE, never a string prefix: "<data>/system" must not match
    // "<data>/sys". And case-folded, because these are Windows paths and a
    // case-only difference is not a different directory.
    auto parts = [](const fs::path& p) {
        std::vector<std::string> out;
        for (const auto& c : p) {
            std::string t = c.string();
            if (t.empty()) continue;
            for (auto& ch : t) ch = static_cast<char>(
                std::tolower(static_cast<unsigned char>(ch)));
            out.push_back(t);
        }
        return out;
    };

    const std::vector<std::string> f = parts(file);
    const std::vector<std::string> r = parts(root);
    if (r.empty() || f.size() < r.size()) return false;
    for (std::size_t i = 0; i < r.size(); ++i) {
        if (f[i] != r[i]) return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// THE JOURNAL FORMAT VERSION, AND THE READER THAT NEVER LOOKED AT IT
//
// journal_note_buffer_on has written a "TBJ1 <table>" header since this WAL
// shipped, and until 2026-09-11 NOTHING EVER READ IT. recover_table_buffer_
// journal scanned for a line starting with 'C', replayed 'I'/'U'/'D', and
// skipped every other line without comment -- its own closing note said so:
// "TBJ1 header, C, R lines: ignored." There was no default branch, so an
// unrecognised record was not an error and not a refusal. It was silence.
//
// THE HALF THAT WAS NEVER AT RISK is the one both format designs wrote down:
// "TBJ2 still accepts TBJ1". Nothing here could ever have REJECTED a TBJ1 log,
// because nothing here read a version.
//
// THE HALF THAT IS AT RISK is the reverse, and it splits in two:
//
//   The PREPARE marker would be safe BY ACCIDENT. A prepared-but-undecided
//   span carries 'P' and no 'C'; an old reader finds no 'C', calls it
//   uncommitted and discards. That is presumed abort -- the right answer,
//   reached for the wrong reason, and only while no future marker is spelled
//   with a leading 'C'.
//
//   The MEMO record would NOT be. A committed TBJ2 log carries 'M' memo
//   payloads, 'U' record writes and a 'C'. An old reader honours the 'C',
//   replays every 'U', and drops every 'M' -- so the recovered rows reference
//   memo object ids the memo store was never told to write. The table opens
//   clean and the damage is one field deep. Worse than a refusal and worse
//   than a discard.
//
// SO THIS GATE SHIPS BEFORE THE BUMP, NOT WITH IT. A version bump is only a
// compatibility rule if something enforces it, and adding the check after TBJ2
// exists means the fleet already holds binaries that half-replay in silence.
// This build still WRITES TBJ1 -- kJournalVersionWritten is unmoved -- because
// a header claiming a version whose records do not exist would strand older
// builds for nothing.
//
// REFUSE AND PRESERVE, never refuse and delete. A log this build cannot read
// may be a committed transaction a NEWER build can still replay; removing it
// converts "unreadable here" into "gone". The cost is a repeated warning until
// someone acts, which is the correct direction for a durability instrument.
//
// 2026-09-11, THE READ SIDE MOVES TO 2 AND THE WRITE SIDE DOES NOT.
//
// TBJ2 adds one record, `P <group-key> <n>`: this transaction is one member of
// a group, and whether it committed is recorded in the group log rather than in
// this file. Accepting it is safe NOW and was not safe an hour ago, and the
// difference is the unknown-record refusal below: a TBJ2 log carrying AIF-061's
// 'M' payloads, which this build does not know, refuses instead of replaying
// the records around them. Version acceptance without that refusal is a promise
// a reader cannot keep.
//
// THE WRITER STAYS AT 1 because nothing produces a P marker yet. A header
// claiming a version whose records this build never emits would strand older
// builds for nothing, and the fleet gains the ability to READ before anything
// starts writing -- the same ordering that put the version gate before the
// bump, one step further along.
//
// 2026-09-11, LATER: THE WRITER STILL DEFAULTS TO 1, AND NOW PROMOTES.
//
// journal_begin_prepare writes a P record and promotes THAT LOG's header to 2
// in place. The default is unchanged because the reason above is unchanged: a
// single-table commit emits no TBJ2 record, so stamping it TBJ2 would stand an
// older build off a log it could have replayed perfectly. The version a log
// declares now tracks WHAT IT CONTAINS rather than which build wrote it, which
// is what a compatibility rule is for -- and it means the downgrade cost is
// paid by exactly the logs that earn it.
constexpr int kJournalVersionWritten = 1;   // default: what a plain commit writes
constexpr int kJournalVersionGrouped = 2;   // promoted to, per log, by a P record
// 2026-11-29, AIF-169 P3b: TBJ3 adds ONE TOKEN, not a record. Inside an I or U
// record a field may read `<field>:~` -- staged as SQL NULL -- where TBJ1/2
// only ever had `<field>:<hex>`. `~` is not a hex digit, so it cannot be
// mistaken for a value. A log is promoted to 3 in place by the first NULL it
// journals, exactly as a P record promotes to 2, so logs with no NULL stay
// TBJ1 and every older build keeps replaying them. An older build refuses a
// TBJ3 log by its header and KEEPS it -- it never sees the token at all, which
// matters: TBJ2 readers decode pairs with wal_hex_decode and would skip a `~`
// pair silently, replaying the row with the NULL missing.
constexpr int kJournalVersionNull    = 3;   // promoted to, per log, by a NULL token
// 2026-12-17 PT, CHUNKED COMMIT phase 1: TBJ4 adds ONE RECORD, written only
// after the C marker: `K <chunk> <last-recno>` -- the chunk is applied and
// durable, so every U/D record for a recno <= last-recno is already in the
// table. A log is promoted to 4 in place by its first K record, so a commit
// that never chunks stays TBJ1 (or 3) and older builds keep replaying it. An
// older build refuses a TBJ4 log by its header and KEEPS it, which is right:
// a full replay would also be correct (redo is idempotent), but this build is
// the one that knows the K record is harmless.
constexpr int kJournalVersionChunked = 4;   // promoted to, per log, by a K record
// 2026-12-31, INSERTS ARE REDONE ONCE: TBJ5 adds TWO RECORDS.
//
//   B <base-rows>     written just before C or P by a commit with new rows. The
//                     table fence is held from here through the apply, so the
//                     transaction's rows, in buffer-key order, are base+1,
//                     base+2, ... and nobody else's row is among them.
//   L <key> <recno>   a new row that is already in the table. It counts only
//                     when a B record follows it, and that B starts at the first
//                     insert no L names. Recovery writes L and B itself when it
//                     must append behind somebody else's rows, so that a second
//                     crash finds its place again; a retried COMMIT writes them
//                     for the rows its first attempt applied.
//
// WHY. An insert appends (OI-043), so its redo was the one record that was NOT
// idempotent: a program killed after its first append left rows in the table
// that the next USE appended all over again. Measured 2026-12-31 on four new
// rows: 16 of the 18 places a COMMIT could be killed gave a wrong table.
//
// An older build refuses the log by its header and KEEPS it, which is right: it
// is a build that would write the rows twice.
constexpr int kJournalVersionInsertBase = 5;   // promoted to, per log, by a B record
// 2026-12-31, A ROW THAT CHANGED SINCE IS NOT WRITTEN OVER: TBJ6 adds TWO RECORDS.
//
//   V <recno> <hash>...   written before C or P, with the row locked: what the
//                         row held before this COMMIT, one hash for each piece
//                         a write can be cut into (row_pieces). Recovery writes
//                         the row only when every piece still holds that, or
//                         already holds what the transaction puts there.
//   W <recno>...          written when a COMMIT stopped short with the program
//                         alive, after the table was synced: of the changes to
//                         existing rows logged before it, only these still wait.
//
// WHY. A program killed between its C marker and the end of its apply gives its
// locks back, and another program can change a row the log still names before
// anyone opens the table again. The replay put the old value back over it.
// Found by Codex (board.worklog #2764), reproduced 2026-12-31 with two programs.
constexpr int kJournalVersionRowCheck = 6;   // promoted to, per log, by a V or W record
constexpr int kJournalVersionMaxRead = 6;

// The NULL token. Kept as one definition: writer and reader must agree.
constexpr char kWalNullToken = '~';

// "TBJ<digits>", followed by a space or end of line. Returns 0 when the line is
// not a header this family wrote -- deliberately strict, because the whole
// point is to stop guessing at bytes whose meaning is unknown.
static int journal_header_version(const std::string& line) {
    if (line.rfind("TBJ", 0) != 0) return 0;
    std::size_t i = 3;
    if (i >= line.size() || line[i] < '0' || line[i] > '9') return 0;
    int v = 0;
    while (i < line.size() && line[i] >= '0' && line[i] <= '9') {
        v = v * 10 + (line[i] - '0');
        if (v > 9999) return 0;          // a runaway number, not a version
        ++i;
    }
    if (i < line.size() && line[i] != ' ') return 0;
    return v;
}

// ---------------------------------------------------------------------------
// THE RECORD TAG, AND THE SILENCE UNDER THE VERSION GATE
//
// The gate above compares ONE NUMBER. It stops a log whose header names a
// version this build cannot read, and that is the whole of what it can do. It
// says nothing about a record this build does not understand inside a version
// it DOES read -- which is exactly what every future format bump produces for
// every build older than it.
//
// AND THE REPLAY LOOP DID NOT MERELY IGNORE SUCH A RECORD. It matched on ONE
// BYTE: `ln[0] == 'I' || ln[0] == 'U'`, with no check that the byte was the
// whole tag. A future record spelled `UPDATE_META ...` or `INDEX ...` is
// therefore not dropped -- it is READ AS A WRITE. istringstream takes the token
// as the tag, the next integer as a recno, and any `<n>:<hex>` pair that
// follows as a field to set. That is worse than the silence the note above
// describes, and it was one byte away from the `C` test three lines below it,
// which had spelled the delimiter rule by hand since it shipped.
//
// A tag is a TOKEN, delimited by a space or end of line. 'C' and 'CX' are
// different records, and a reader matching one character cannot tell them
// apart.
static std::string journal_record_tag(const std::string& line) {
    const auto end = line.find(' ');
    return (end == std::string::npos) ? line : line.substr(0, end);
}

// EVERY RECORD A LOG OF THIS VERSION CAN CONTAIN, and nothing else.
//
//   TBJ1   I  insert redo     U  update redo     D  delete redo
//          C  commit marker   R  rollback marker
//   TBJ2   + P  prepare marker
//   TBJ4   + K  chunk done
//   TBJ5   + B  where the new rows start      L  a new row already in the table
//   TBJ6   + V  what a row held before the COMMIT      W  the rows still waiting
//   TBJ3   no new record; I/U may carry the `<field>:~` NULL token (checked
//          by journal_line_has_null_token, below)
//
// THE SET IS VERSION-SCOPED, not global. A TBJ1 log carrying a P record is
// malformed -- the header says a format in which that record does not exist --
// and treating it as known because a LATER version defines it would accept a
// file whose own header says it cannot contain one. The version is the reader's
// only statement about what the bytes mean; spending it and then ignoring it is
// how the gate above came to be needed in the first place.
//
// The header is deliberately NOT in this set. It is line one, already read and
// accepted by the version gate, and admitting "TBJ1" as a record would let a
// second header appear mid-log without complaint.
static bool journal_record_is_known(const std::string& tag, int version) {
    if (tag == "I" || tag == "U" || tag == "D" || tag == "C" || tag == "R") return true;
    if (version >= 2 && tag == "P") return true;
    if (version >= kJournalVersionChunked && tag == "K") return true;
    if (version >= kJournalVersionInsertBase && (tag == "B" || tag == "L")) return true;
    if (version >= kJournalVersionRowCheck && (tag == "V" || tag == "W")) return true;
    return false;
}

// True when an I/U line carries a `<field>:~` pair. A NULL token in a log whose
// header says TBJ1 or TBJ2 is the same shape as a P record in TBJ1: the header
// says a format in which the token does not exist, so the log is refused.
static bool journal_line_has_null_token(const std::string& line) {
    std::istringstream is(line);
    std::string token;
    is >> token;                                   // the tag
    while (is >> token) {
        const auto colon = token.find(':');
        if (colon != std::string::npos && colon + 2 == token.size() &&
            token[colon + 1] == kWalNullToken) {
            return true;
        }
    }
    return false;
}

// Promote the header on disk to at least `wanted`, in place. Never demotes.
// "TBJ" is three bytes and the version that follows is one digit, so offset 3
// is the digit exactly; the static_asserts at the call sites' constants hold
// that. The caller's next fsync makes the promotion durable together with the
// record that required it.
static bool journal_promote_header(BufferJournalInfo& j, int wanted) {
    static_assert(kJournalVersionNull >= 1 && kJournalVersionNull <= 9,
                  "in-place header promotion assumes a single-digit version");
    static_assert(kJournalVersionChunked >= 1 && kJournalVersionChunked <= 9,
                  "in-place header promotion assumes a single-digit version");
    static_assert(kJournalVersionInsertBase >= 1 && kJournalVersionInsertBase <= 9,
                  "in-place header promotion assumes a single-digit version");
    static_assert(kJournalVersionRowCheck >= 1 && kJournalVersionRowCheck <= 9,
                  "in-place header promotion assumes a single-digit version");
    if (j.header_version >= wanted) return true;
    if (std::fseek(j.fp, 3, SEEK_SET) != 0) return false;
    if (std::fputc('0' + wanted, j.fp) == EOF) return false;
    if (std::fseek(j.fp, 0, SEEK_END) != 0) return false;
    j.header_version = wanted;
    return true;
}

// ONE SPELLING OF THE REFUSAL. Every branch that declines to replay says the
// same thing about what it did with the file, because every one of them did the
// same thing with it: kept it. Four hand-written copies of that paragraph would
// be four chances for one of them to start saying something else.
static void journal_refuse(const std::string& path, const std::string& why) {
    std::cout << "RECOVER: REFUSED -- " << path << "\n"
              << why
              << "  THE LOG IS KEPT, NOT DISCARDED, and NOTHING was replayed -- not even\n"
                 "  the records this build does understand. A log this build cannot\n"
                 "  resolve may still be a committed transaction that another build can;\n"
                 "  deleting it would turn 'unreadable here' into 'gone'. This table is\n"
                 "  open and usable; the journal is not applied.\n";
}

// A tag from a log we are refusing has not been validated by anything, so it
// reaches the console as bytes of unknown provenance. Bound it and strip what
// a terminal would interpret.
static std::string journal_tag_for_display(const std::string& tag) {
    std::string out;
    for (std::size_t i = 0; i < tag.size() && i < 16; ++i) {
        const unsigned char c = static_cast<unsigned char>(tag[i]);
        out.push_back((c >= 0x20 && c < 0x7F) ? static_cast<char>(c) : '?');
    }
    if (tag.size() > 16) out += "...";
    return out;
}

// (Re)open a fresh append-only redo log for a new transaction on this area.
// The log is a sidecar of the DBF (`<dbf>.tbj`) so recovery-on-open can find it.
// ---- AIF-178 M1: WHOSE LOG IS THIS? -----------------------------------------

// One file, two spellings? Component-wise and case-folded on Windows, the same
// comparison is_engine_state_file makes, so "D:\x\T.dbf.tbj" and
// "d:/x/t.DBF.tbj" are one log.
static bool same_file_path(const std::string& a, const std::string& b) {
    namespace fs = std::filesystem;
    if (a.empty() || b.empty()) return false;
    if (a == b) return true;
    auto norm = [](const std::string& s) {
        std::error_code ec;
        fs::path p = fs::weakly_canonical(fs::path(s), ec);
        if (ec) p = fs::absolute(fs::path(s), ec).lexically_normal();
        std::string out = p.lexically_normal().generic_string();
#ifdef _WIN32
        for (auto& ch : out) ch = static_cast<char>(
            std::tolower(static_cast<unsigned char>(ch)));
#endif
        return out;
    };
    return norm(a) == norm(b);
}

// Which area IN THIS PROCESS has this log open for writing, other than
// `except_area0`? -1 for none. A log a decided area has CLOSED (fp null) is
// not "open": it belongs to recovery, which is the point of closing it.
static int area_writing_log(const std::string& log_path, int except_area0) {
    auto& store = state_store();
    for (int i = 0; i < static_cast<int>(store.size()); ++i) {
        if (i == except_area0) continue;
        const auto& j = store[i].journal;
        if (j.fp && same_file_path(j.path, log_path)) return i;
    }
    return -1;
}

// Does the log on disk carry a C or P record -- that is, is it a committed (or
// prepared) transaction that must be recovered rather than overwritten?
static bool log_carries_marker(const std::string& log_path, bool* unreadable = nullptr) {
    std::error_code ec;
    if (!std::filesystem::exists(log_path, ec) && !ec) return false;
    std::vector<std::string> lines;
    std::string rest;
    if (!read_log(log_path, lines, rest)) {
        if (unreadable) *unreadable = true;
        return true;   // it may
    }
    lines.push_back(std::move(rest));
    return std::any_of(lines.begin(), lines.end(), [](const std::string& ln) {
        const std::string tag = journal_record_tag(ln);
        return tag == "C" || tag == "P";
    });
}

static std::string describe_lock_holder(const std::string& lock_path) {
    xbase::locks::LockHolder h;
    if (!xbase::locks::path_lock_holder(lock_path, &h)) return "owner unknown";
    std::string out = h.owner_id.empty() ? std::string("owner unreadable") : h.owner_id;
    if (h.has_member) out += ", member " + h.member;
    return out;
}

// Record-level writers: while slot 1 is tried for a writer that may use
// another slot, a refusal that only means "slot 1 is someone else's" is not
// news and is not printed.
static thread_local bool t_quiet_slot_refusal = false;

static bool journal_refuse_open(BufferJournalInfo& j, const std::string& log_path,
                                const std::string& why, JournalOpenCause cause,
                                JournalOpenRefusal* refusal) {
    if (refusal) *refusal = {cause, why};
    if (!(t_quiet_slot_refusal && cause == JournalOpenCause::ForeignOwner))
    std::cout << "TABLE BUFFER: journal NOT opened -- " << log_path << "\n"
              << why
              << "  Buffered changes are still held in memory, but COMMIT will refuse\n"
                 "  until this is resolved, because a commit with no write-ahead log\n"
                 "  is exactly what TABLE BUFFER PERSISTENT promises not to do.\n";
    if (j.fp) { std::fclose(j.fp); j.fp = nullptr; }
    j.open = false;
    j.open_refused = true;
    return false;
}

static bool journal_open_impl(int area0, const std::string& table_name,
                              JournalOpenRefusal* refusal, const std::string& forced_path);

// ---- Record-level writers: one journal per writer (2026-12-19 PT) -----------
//
// "<dbf>.tbj" is single-owner (AIF-178 M1): its lock says whose transaction
// it holds. Several writers on one table therefore need several logs. Slot 1
// is the old name, so a lone writer -- and every build before this one --
// sees exactly what it always did. Slot n >= 2 is "<dbf>.tbj<n>", lock
// "<dbf>.tbj<n>.lock". Recovery and inspection read every slot.
std::string journal_slot_path(const std::string& dbf_path, int slot) {
    return slot <= 1 ? dbf_path + ".tbj" : dbf_path + ".tbj" + std::to_string(slot);
}

// "2" .. "64", or 0.
static int journal_slot_number(const std::string& tail) {
    if (tail.empty() || tail.size() > 3 || tail.find_first_not_of("0123456789") != std::string::npos) return 0;
    const int n = std::atoi(tail.c_str());
    return n < 2 || n > kMaxJournalSlots ? 0 : n;
}

std::vector<std::string> journal_extra_slots(const std::string& dbf_path, bool* listed) {
    namespace fs = std::filesystem;
    std::vector<std::pair<int, std::string>> found;
    const fs::path db(dbf_path);
    const std::string prefix = db.filename().string() + ".tbj";
    std::error_code ec;
    fs::directory_iterator it(db.has_parent_path() ? db.parent_path() : fs::current_path(), ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (name.size() <= prefix.size() || name.compare(0, prefix.size(), prefix) != 0) continue;
        if (const int n = journal_slot_number(name.substr(prefix.size())); n != 0)
            found.emplace_back(n, journal_slot_path(dbf_path, n));
    }
    if (listed) *listed = !ec || ec == std::errc::no_such_file_or_directory;   // no folder, no logs
    std::sort(found.begin(), found.end());
    std::vector<std::string> out;
    for (auto& f : found) out.push_back(std::move(f.second));
    return out;
}

bool journal_note_buffer_on(int area0, const std::string& table_name, JournalOpenRefusal* refusal,
                            bool allow_slot) {
    if (!allow_slot || table_name.empty())
        return journal_open_impl(area0, table_name, refusal, std::string{});
    JournalOpenRefusal local;
    JournalOpenRefusal* r = refusal ? refusal : &local;
    {
        t_quiet_slot_refusal = true;
        const bool ok = journal_open_impl(area0, table_name, r, std::string{});
        t_quiet_slot_refusal = false;
        if (ok || r->cause != JournalOpenCause::ForeignOwner) return ok;
    }
    for (int slot = 2; slot <= kMaxJournalSlots; ++slot) {
        t_quiet_slot_refusal = slot < kMaxJournalSlots;
        const bool ok = journal_open_impl(area0, table_name, r, journal_slot_path(table_name, slot));
        t_quiet_slot_refusal = false;
        if (ok || r->cause != JournalOpenCause::ForeignOwner) return ok;
    }
    return false;
}

static bool journal_open_impl(int area0, const std::string& table_name,
                              JournalOpenRefusal* refusal, const std::string& forced_path) {
    if (refusal) *refusal = {};
    if (!is_persistent_enabled(area0)) return true;

    auto& j = state_store()[area0].journal;

    // WHICH LOG. A named table wins. Otherwise the log this area already has,
    // then the table the shell says is open here (AIF-178 M1, the lazy reopen
    // after a COMMIT), and only then the old cwd-relative fallback.
    std::string want;
    std::string header_name = table_name;
    if (!forced_path.empty()) {
        want = forced_path;
    } else if (!table_name.empty()) {
        want = table_name + ".tbj";
    } else if (!j.path.empty()) {
        want = j.path;
    } else if (g_area_file_resolver && current_table_state_store().is_default()) {
        const std::string file = g_area_file_resolver(area0);
        if (!file.empty()) { want = file + ".tbj"; header_name = file; }
    }
    if (want.empty()) want = default_journal_path_for_area(area0);
    if (header_name.empty()) header_name = want;

    // A DIFFERENT LOG THAN THE ONE THIS AREA HOLDS. Close and release the old
    // one; it is left on disk for recovery to judge, as it always was.
    if (!j.path.empty() && !same_file_path(j.path, want)) {
        if (j.fp) { std::fclose(j.fp); j.fp = nullptr; }
        release_journal_lock(j);
    }
    const bool held_here = j.owns_log && same_file_path(j.path, want);

    // (1) ANOTHER AREA OF THIS SESSION is journaling into this file. Both
    // areas share this process's owner token, so the lock below would let the
    // second one in and its "wb" would truncate the first one's transaction.
    const int other = area_writing_log(want, area0);
    if (other >= 0) {
        return journal_refuse_open(j, want,
            "  Work area " + std::to_string(other) + " of this session already has an open\n"
            "  transaction journaled in it. Commit or roll that one back first.\n",
            JournalOpenCause::SameProcessArea, refusal);
    }

    // (2) ANOTHER SESSION owns it. Atomic create, re-entrant for this process,
    // and a lock whose recorded process is provably dead is reclaimed.
    const std::string lock = want + ".lock";
    std::string lock_err;
    xbase::locks::PathLockFailure lock_failure;
    if (!held_here &&
        !xbase::locks::try_lock_path(lock, store_lock_owner(), &lock_err, &lock_failure)) {
        if (lock_failure == xbase::locks::PathLockFailure::Io)
            return journal_refuse_open(j, want,
                "  Journal owner lock I/O failure: " + lock_err + ".\n",
                JournalOpenCause::Io, refusal);
        return journal_refuse_open(j, want,
            "  Another session owns this journal (" + describe_lock_holder(lock) + ").\n"
            "  Its transaction is still open; this one cannot share the log.\n",
            JournalOpenCause::ForeignOwner, refusal);
    }

    // (3) A COMMITTED LOG IS WAITING TO BE RECOVERED. This closes the bound
    // AIF-161 named in cmd_commit.cpp: a log KEPT because the table sync
    // failed was truncated by the next transaction's "wb". Flush our own
    // handle first so the check reads what this area wrote.
    if (j.fp) std::fflush(j.fp);
    if (bool unreadable = false; log_carries_marker(want, &unreadable)) {
        const bool keep_lock = held_here;
        if (!keep_lock) {
            std::string ignored;
            (void)xbase::locks::unlock_path(lock, store_lock_owner(), &ignored);
        }
        if (unreadable)
            return journal_refuse_open(j, want, "  It is there and cannot be read, so it may hold a COMMITTED transaction.\n",
                JournalOpenCause::Io, refusal);
        return journal_refuse_open(j, want,
            "  It holds a COMMITTED transaction that has not been recovered yet (a\n"
            "  commit or prepare marker is on disk). Starting a new transaction would\n"
            "  truncate it. Close the table and USE it again to replay the log.\n",
            JournalOpenCause::UnrecoveredCommit, refusal);
    }

    if (j.fp) { std::fclose(j.fp); j.fp = nullptr; }
    j.path = want;
    j.fp = std::fopen(j.path.c_str(), "wb");   // truncate: one log per transaction
    if (!j.fp) {
        if (refusal) *refusal = {JournalOpenCause::Io, "Cannot open journal for writing: " + want};
        j.open = false;
        if (!held_here) {
            std::string ignored;
            (void)xbase::locks::unlock_path(lock, store_lock_owner(), &ignored);
        }
        return false;
    }
    j.owns_log = true;
    j.lock_path = lock;
    j.open_refused = false;

    // The version we write is kJournalVersionWritten and NOT a literal. It was a
    // literal "TBJ1 " until 2026-09-11, three hundred lines from the reader that
    // was supposed to agree with it and never looked -- which is the same
    // two-declarations-of-one-fact shape the version-coherence gate exists to
    // stop one layer up, in a file that gate does not scan.
    const std::string hdr =
        "TBJ" + std::to_string(kJournalVersionWritten) + " "
        + header_name + "\n";
    if (std::fwrite(hdr.data(), 1, hdr.size(), j.fp) != hdr.size()) {
        if (refusal) *refusal = {JournalOpenCause::Io, "Cannot write journal header: " + want};
        std::fclose(j.fp); j.fp = nullptr; j.open = false;
        return false;
    }
    j.change_count = 0;
    static std::atomic<std::uint64_t> opened{0};
    j.log_id = ++opened;
    j.header_version = kJournalVersionWritten;
    // A FRESH LOG IS A FRESH TRANSACTION. Both bits belong to the log this
    // call just truncated, not to the area, so leaving either set would carry a
    // previous group's claim onto a journal that no longer contains its P
    // record -- and `decided` in particular would make the new log permanently
    // undeletable.
    j.prepared = false;
    j.decided  = false;
    j.commit_marked = false;
    j.unfinished = false;
    j.torn = false;
    j.chunks_done = 0;
    j.landed.clear();
    j.open = true;
    return true;
}

// Append one redo record (INSERT, UPDATE, or DELETE) for the change just
// buffered. The number of an insert is its buffer key, not a recno; the B record
// written at commit is what makes its redo idempotent (TBJ5).
bool journal_note_change(int area0, const ChangeEntry& entry) {
    if (!is_persistent_enabled(area0)) return true;

    auto& j = state_store()[area0].journal;
    // AIF-178 M1: a refused open stays refused for the rest of this
    // transaction. Retrying here would journal only the changes after the
    // retry, and a C marker over that tail replays a partial transaction.
    if (j.open_refused) return false;
    if (!j.fp) {
        // Buffer-on was not seen (or the handle was lost) -- open lazily.
        if (!journal_note_buffer_on(area0, std::string{})) return false;
    }

    // Full-fidelity retained-edit record. Each buffered write is one line, so the
    // multiple-retained-edits-per-field capability is preserved in the log:
    //   I <recno> <priority> <H|S> <field>:<hex> [<field>:<hex> ...]
    //   U <recno> <priority> <H|S> <field>:<hex> [<field>:<hex> ...]
    //   D <recno> <priority>
    // <priority> is the buffer's per-write priority; the H/S flag says whether the
    // edit is kept as history (H) or folded last-write-wins (S), so replay/audit
    // can reconstruct the retained edits, not just the final value.
    const char mode = is_history_enabled(area0) ? 'H' : 'S';
    std::string line;
    if (entry.dirty_flags & CHANGE_DELETE) {
        line = "D " + std::to_string(entry.recno)
             + " " + std::to_string(entry.priority) + "\n";
    } else {
        const char tag = (entry.dirty_flags & CHANGE_INSERT) ? 'I' : 'U';
        line = std::string(1, tag) + " " + std::to_string(entry.recno)
             + " " + std::to_string(entry.priority)
             + " " + std::string(1, mode);
        bool carries_null = false;
        for (const auto& kv : entry.new_values) {
            line += ' ';
            line += std::to_string(kv.first);
            line += ':';
            if (entry.is_null(kv.first)) {
                line += kWalNullToken;             // AIF-169 P3b: staged NULL
                carries_null = true;
            } else {
                wal_append_hex(line, kv.second);
            }
        }
        line += '\n';
        // The header must say TBJ3 before the first token reaches the file, so
        // no fsync can ever make a NULL token durable under a TBJ1/2 header.
        if (carries_null && !journal_promote_header(j, kJournalVersionNull)) return false;
    }
    if (j.torn) return false;
    if (std::fwrite(line.data(), 1, line.size(), j.fp) != line.size()) { j.torn = true; return false; }
    ++j.change_count;
    // Durability is deferred to journal_begin_commit's single fsync.
    return true;
}

// WM-4b statement savepoint on the redo log (see the header).
JournalMark journal_mark(int area0) {
    JournalMark mark;
    if (!is_persistent_enabled(area0)) { mark.valid = true; return mark; }
    auto& j = state_store()[area0].journal;
    if (j.open_refused || !j.fp || j.prepared) return mark;
    if (std::fflush(j.fp) != 0) return mark;
#ifdef _WIN32
    const long long at = _ftelli64(j.fp);
#else
    const long long at = static_cast<long long>(ftello(j.fp));
#endif
    if (at < 0) return mark;
    mark.valid = true;
    mark.journaling = true;
    mark.offset = at;
    mark.change_count = j.change_count;
    mark.log_id = j.log_id;
    return mark;
}

bool journal_truncate_to(int area0, const JournalMark& mark) {
    if (!mark.valid) return false;
    if (!mark.journaling) return true;
    if (!is_persistent_enabled(area0)) return false;
    auto& j = state_store()[area0].journal;
    if (!j.fp || j.prepared || j.decided || j.commit_marked) return false;
    if (j.log_id != mark.log_id) return false;   // the offset is in another log
    (void)std::fflush(j.fp);   // what cannot be written is cut off here
    if (!wal_cut(j.fp, mark.offset)) return false;
    j.torn = false;
    j.change_count = mark.change_count;
    return true;
}

bool journal_note_insert_base(int area0, std::uint64_t base_rows) {
    if (!is_persistent_enabled(area0)) return true;
    auto& j = state_store()[area0].journal;
    if (j.open_refused) return false;
    if (!j.fp) return true;       // nothing was logged, as journal_begin_commit
    if (j.prepared) return false;
    if (!journal_promote_header(j, kJournalVersionInsertBase)) return false;
    std::string recs;
    for (const auto& [key, recno] : j.landed)
        recs += "L " + std::to_string(key) + " " + std::to_string(recno) + "\n";
    recs += "B " + std::to_string(base_rows) + "\n";
    return wal_append(j, recs, false);
}

// The pieces a write of this row can be cut into, as [from, to) in the record:
// at a disk sector of the file, or at a stream buffer.
static std::vector<std::pair<std::size_t, std::size_t>> row_pieces(const xbase::DbArea& area,
                                                                   std::uint64_t recno) {
    const std::size_t n = area.recordBytes().size();
    const std::uint64_t start = area.dataStart64() + (recno - 1) * area.recLength64();
    std::vector<std::pair<std::size_t, std::size_t>> out;
    for (std::size_t from = 0; from < n;) {
        const std::size_t sector = from + static_cast<std::size_t>(512 - (start + from) % 512);
        const std::size_t to = std::min({sector, (from / 4096 + 1) * 4096, n});
        out.emplace_back(from, to);
        from = to;
    }
    return out;
}

// FNV-1a: the same in every build, which std::hash is not.
static std::string piece_hash(std::string_view bytes) {
    std::uint64_t h = 1469598103934665603ULL;
    for (const unsigned char c : bytes) { h ^= c; h *= 1099511628211ULL; }
    std::string out(16, '0');
    for (int i = 15; i >= 0; --i, h >>= 4) out[static_cast<std::size_t>(i)] = "0123456789abcdef"[h & 15];
    return out;
}

bool journal_note_rows_before(xbase::DbArea& area, int area0, std::uint64_t* unread) {
    if (unread) *unread = 0;
    if (!is_persistent_enabled(area0)) return true;
    auto& j = state_store()[area0].journal;
    if (j.open_refused) return false;
    if (!j.fp) return true;       // nothing was logged, as journal_begin_commit
    if (j.prepared) return false;
    const auto& tb = get_tb_const(area0);
    std::string recs;
    for (auto it = tb.changes.begin(); it != tb.changes.end(); it = tb.changes.upper_bound(it->first)) {
        if (holds_new_row(area0, it->first)) continue;
        if (!area.gotoRec64Raw(it->first)) {
            if (unread) *unread = it->first;
            return false;       // no V record: recovery could not tell who wrote the row last
        }
        recs += "V " + std::to_string(it->first);
        for (const auto& [from, to] : row_pieces(area, it->first))
            recs += " " + piece_hash(area.recordBytes().substr(from, to - from));
        recs += "\n";
    }
    if (recs.empty()) return true;
    if (!journal_promote_header(j, kJournalVersionRowCheck)) return false;
    return wal_append(j, recs, false);
}

bool journal_note_waiting(int area0) {
    if (!in_range(area0) || !is_persistent_enabled(area0)) return true;
    auto& j = state_store()[area0].journal;
    if (!j.fp || (!j.commit_marked && !j.prepared)) return true;
    if (!journal_promote_header(j, kJournalVersionRowCheck)) return false;
    const auto& tb = get_tb_const(area0);
    std::string rec = "W";
    for (auto it = tb.changes.begin(); it != tb.changes.end(); it = tb.changes.upper_bound(it->first))
        rec += " " + std::to_string(it->first);
    rec += "\n";
    return wal_append(j, rec, true);
}

// A COMMIT that stopped after its decision, with its log still open here.
//
// The rows it wrote have left the buffer, and their locks go with the command,
// but the log would still write them again. So the log's owner lock says so, and
// the lock layer then gives other programs no new lock on the table, and other
// work areas here neither, until this COMMIT is finished or the program ends.
// If the lock's file cannot say it, the rows' locks stay (journal_rows_uncovered).
// Call it while they are still held.
void journal_note_unfinished(int area0, bool unfinished) {
    if (!in_range(area0)) return;
    auto& j = state_store()[area0].journal;
    if (!j.fp || !j.owns_log || (!j.commit_marked && !j.prepared) || j.unfinished == unfinished) return;
    j.unfinished = unfinished;
    const bool said = xbase::locks::set_path_lock_member(j.lock_path, store_lock_owner(),
                                                         unfinished ? kUnfinishedMember : "journal");
    if (unfinished && !said) j.mute_lock = j.lock_path;
    else if (!unfinished) j.mute_lock.clear();
}

bool journal_rows_uncovered(int area0) {
    if (!in_range(area0)) return false;
    auto& lock = state_store()[area0].journal.mute_lock;
    if (lock.empty()) return false;
    xbase::locks::LockHolder holder;
    const auto me = store_lock_owner();
    if (!xbase::locks::path_lock_holder(lock, &holder) || (!holder.owner_id.empty() && holder.owner_id != me.id) ||
        xbase::locks::set_path_lock_member(lock, me, kUnfinishedMember)) lock.clear();
    return !lock.empty();
}

// The COMMIT is done with its log and nothing of it waits here, but the log must
// be replayed: recovery gets it now, not when this program ends.
void journal_leave_to_recovery(int area0) {
    if (journal_note_decided(area0)) (void)journal_note_rollback(area0);   // closes it, and keeps it
}

CommittingScope::CommittingScope(const std::vector<int>& slots) {
    for (const int slot : slots) if (t_committing.insert(slot).second) added_.push_back(slot);
}
CommittingScope::~CommittingScope() { for (const int slot : added_) t_committing.erase(slot); }

void journal_note_landed(int area0, std::uint64_t key, std::uint64_t recno) {
    if (!in_range(area0) || !is_persistent_enabled(area0)) return;
    auto& j = state_store()[area0].journal;
    if (j.fp && key != 0 && recno != 0) j.landed.emplace_back(key, recno);
}

// Write-ahead: durably commit the redo log BEFORE the DBF apply. Appends the
// COMMIT marker and fsyncs. False -> caller must abort the commit.
bool journal_begin_commit(int area0) {
    if (!is_persistent_enabled(area0)) return true;

    auto& j = state_store()[area0].journal;
    // AIF-178 M1: the log was refused to this transaction. Saying "nothing was
    // logged" below would let COMMIT apply with no write-ahead at all.
    if (j.open_refused) return false;
    if (!j.fp) return true;   // nothing was logged (e.g. empty transaction)


    // C AND P ARE ALTERNATIVES, AND THIS IS THE OTHER HALF OF THAT RULE.
    // journal_begin_prepare refuses a second P and says why -- "a second C
    // marker is harmless" -- which is true of a log with no P and false of
    // this one. The reader does not count markers, it refuses the PAIR: a C
    // written here over a durable P produces a log that is refused and KEPT,
    // so the committed transaction never replays and the refusal prints on
    // every USE of this table forever. That is the same terminal shape the
    // guard above exists to prevent, reached from the other side.
    //
    // REACHABLE FROM THE RETRY, not from any protocol writing both. A member
    // whose apply failed after its group decided is left dirty with its
    // journal open, and COMMIT is the obvious next thing to type. Refused
    // HERE rather than at the call sites, for the reason journal_note_rollback
    // states about the deletion: a check here is impossible to get wrong,
    // including for the caller nobody has written yet.
    if (j.prepared) return false;
    const std::string marker = "C " + std::to_string(j.change_count) + "\n";
    if (!wal_append(j, marker, true)) return false;
    // SET LAST, AFTER THE FSYNC, for the reason `prepared` is.
    j.commit_marked = true;
    return true;
}

// Write-ahead for ONE MEMBER OF A GROUP (AIF-160). Appends `P <group-key>
// <members>` where journal_begin_commit appends `C <count>`, and fsyncs once.
// False -> the caller must abort the WHOLE group, not just this member.
//
// THE TWO MARKERS ARE ALTERNATIVES AND THE READER REFUSES BOTH TOGETHER
// (see the prepare-marker scan in recover_table_buffer_journal). C says this
// transaction decided itself; P says the group log decided it. A journal
// carrying both names two authorities for one question, so this function is
// never called on an area that will also be given a C.
//
// WHAT THIS DOES NOT DO, AND IT IS THE POINT: it does not make anything true.
// A P span is durable and undecided. It becomes a commit only when
// dottalk::group::decide_committed lands one row, and until then every reader
// discards it by presumed abort. That is why this can be called N times with no
// atomicity risk -- N durable prepares are still N nothings.
//
// THE HEADER IS PROMOTED IN PLACE, TBJ1 -> TBJ2, RATHER THAN WRITTEN AS TBJ2 AT
// BUFFER-ON. journal_note_buffer_on runs before anyone knows whether this
// transaction will join a group, so writing TBJ2 there would stamp the new
// version on EVERY log, including the single-table commits that are almost all
// of them -- and an older build refuses a TBJ2 header outright, keeping the log
// forever. Promoting here costs one byte and one seek, and confines the
// downgrade cost to the logs that genuinely carry a record an older build
// cannot honour. A single-table commit keeps writing TBJ1 and keeps recovering
// on a build that predates this lane.
//
// The promotion rides the SAME fsync as the P record, so no state exists in
// which a TBJ2 header is durable and its P record is not.
bool journal_begin_prepare(int area0, const std::string& group_key, int members) {
    if (!is_persistent_enabled(area0)) return true;

    auto& j = state_store()[area0].journal;
    if (j.open_refused) return false;   // AIF-178 M1, as journal_begin_commit
    if (!j.fp) return true;   // nothing was logged (e.g. empty transaction)

    // A KEY IS A TOKEN, and the reader recovers it with `is >> prepare_key`.
    // A key carrying a space would be read back as its own prefix -- a
    // DIFFERENT, probably absent, group -- and presumed abort would then
    // silently discard a committed transaction. Refuse rather than encode:
    // this is the one field in the record whose corruption is undetectable.
    if (group_key.empty() ||
        group_key.find_first_of(" \t\r\n") != std::string::npos) {
        return false;
    }
    if (members < 1) return false;

    // ONE P RECORD PER LOG, AND A SECOND CALL IS REFUSED RATHER THAN OBEYED.
    // Two P records name two groups for one journal. The reader refuses such a
    // log -- correctly, since choosing between group keys is guessing -- and
    // PRESERVES it, so the result of obeying a second call is a journal that
    // can never replay and never goes away. A second C marker is harmless; a
    // second P is terminal, which is why this guard exists here and not on
    // journal_begin_commit.
    if (j.prepared) return false;

    // Promote the header. "TBJ" is three bytes and the version that follows is
    // a single digit here, so offset 3 is the digit exactly. Asserted against
    // kJournalVersionWritten rather than assumed, because a future two-digit
    // written version makes this seek wrong and silent.
    static_assert(kJournalVersionWritten >= 1 && kJournalVersionWritten <= 9,
                  "in-place header promotion assumes a single-digit version");
    static_assert(kJournalVersionGrouped >= 1 && kJournalVersionGrouped <= 9,
                  "in-place header promotion assumes a single-digit version");
    // NEVER A DEMOTION (AIF-169 P3b). A log already promoted to TBJ3 by a
    // NULL token stays TBJ3; writing a bare '2' here would declare a format in
    // which its own NULL tokens do not exist.
    if (!journal_promote_header(j, kJournalVersionGrouped)) return false;

    const std::string marker =
        "P " + group_key + " " + std::to_string(members) + "\n";
    if (!wal_append(j, marker, true)) return false;

    // SET LAST, AFTER THE FSYNC. `prepared` means a P record is on the platter,
    // not that one was attempted: a failure above leaves the bit clear so the
    // abort path can still discard this journal.
    j.prepared = true;
    return true;
}

// True when the log for this area already carries a durable P record -- that
// is, when this transaction is a member of a group and journal_begin_commit
// will REFUSE to write a C over it. Read-only, and safe on an area with no
// journal at all.
//
// THE REFUSAL IS THE GUARANTEE; THIS IS THE COURTESY. A caller that skips
// this still cannot produce a C-and-P log, it just reports the refusal in
// worse words. Same division as RecordLockGuard: the explicit call where it
// reads best, the structural check as the backstop.
bool journal_is_prepared(int area0) {
    if (!in_range(area0)) return false;
    return state_store()[area0].journal.prepared;
}

// See the contract on BufferJournalInfo::decided.
bool journal_note_decided(int area0) {
    if (!in_range(area0)) return false;
    auto& j = state_store()[area0].journal;
    // A durable P, or -- for a one-member group committed one-phase -- a
    // durable C. Either way recovery replays this log, so teardown must not
    // delete it.
    if (!j.prepared && !j.commit_marked) return false;   // nothing to own
    j.decided = true;
    return true;
}

// CHUNKED COMMIT phase 1 (see the header). THE ORDER IS THE GUARANTEE: the
// caller has already synced the rows, the memo store and the index for this
// chunk, so a durable K never claims a row the platter does not hold. A crash
// before this fsync leaves the chunk unclaimed and recovery redoes it, which
// is harmless because update/delete redo is idempotent.
bool journal_note_chunk_done(int area0, std::uint64_t last_recno) {
    if (!in_range(area0) || !is_persistent_enabled(area0)) return false;
    auto& j = state_store()[area0].journal;
    if (!j.fp || j.open_refused || j.prepared || !j.commit_marked) return false;
    if (last_recno == 0) return false;
    if (!journal_promote_header(j, kJournalVersionChunked)) return false;
    const std::string rec = "K " + std::to_string(j.chunks_done + 1) + " "
                          + std::to_string(last_recno) + "\n";
    if (!wal_append(j, rec, true)) return false;
    ++j.chunks_done;   // after the fsync, as `prepared` and `commit_marked`
    return true;
}

std::uint64_t journal_chunks_done(int area0) {
    if (!in_range(area0)) return 0;
    return state_store()[area0].journal.chunks_done;
}

// Finalize a successful commit: the redo is now applied to the DBF, so close and
// delete the log. A crash before this leaves a committed log that recovery
// replays; a crash after leaves the DBF as the source of truth.
bool journal_note_commit(int area0) {
    if (!is_persistent_enabled(area0)) return true;

    auto& j = state_store()[area0].journal;
    if (j.fp) { std::fclose(j.fp); j.fp = nullptr; }
    // AIF-178 M1: only the area that OWNS the log deletes it. A refused open
    // leaves j.path naming another session's live log.
    if (j.owns_log && !j.path.empty()) remove_log(j.path);
    clear_journal_state(area0);
    return true;
}

// Discard an uncommitted transaction: no COMMIT marker was written, so recovery
// would discard the log anyway; delete it now.
//
// UNLESS THE GROUP ALREADY SAID YES. See BufferJournalInfo::decided. Once a
// decision row names this journal's group as committed, the transaction is no
// longer uncommitted and this function's premise -- "recovery would discard the
// log anyway" -- is false in the most expensive possible way: recovery would
// REPLAY it, and this would delete the only copy of the redo first.
//
// REFUSED HERE RATHER THAN AT THE CALL SITES, and that placement is the whole
// design. Every teardown path in the tree calls this: release_sql_transaction
// walks its members, commit_group's abort walks its prepares, cmd_ROLLBACK's
// body reaches it, and each of them is correct to. A parameter would have made
// the deletion conditional on all of them agreeing forever. A check here makes
// it impossible, including for the caller nobody has written yet.
bool journal_note_rollback(int area0) {
    if (!is_persistent_enabled(area0)) return true;

    auto& j = state_store()[area0].journal;
    if (j.decided) {
        // REFUSING TO DELETE IS NOT REFUSING TO CLOSE, and the first cut of
        // this guard conflated them. The LOG has to survive -- it is the only
        // copy of a committed transaction's redo. The HANDLE must not: this
        // process still holds the FILE* that journal_note_buffer_on opened, and
        // on Windows that makes the file undeletable by anyone, INCLUDING the
        // recovery that is about to replay it. Measured 2026-09-12 by
        // REGRESSION GRPFAIL: the replay succeeded, the row was completed, and
        // then std::remove failed, leaving a replayed journal on disk to be
        // replayed again at the next USE -- and an ERASE that reported
        // "being used by another process".
        //
        // THIS IS THE SAME LEAK THE TREE ALREADY FIXED ONCE. AIF-156:
        // enlist_sql_transaction opened the journal and nothing paired with it,
        // so an empty transaction leaked the FILE* for the life of the process
        // and orphaned a header-only .tbj. Same shape, opposite cause -- there
        // no one closed it, here the close was skipped on purpose.
        //
        // `path` and `decided` are DELIBERATELY LEFT SET. The journal now
        // belongs to recovery, and the state that says so is the honest record
        // of that until the area is reused.
        if (j.fp) { std::fclose(j.fp); j.fp = nullptr; }
        j.open = false;
        // AIF-178 M1: and the owner lock goes with the handle, so a recovery
        // in another session is not told this log is still being written.
        release_journal_lock(j);
        return false;   // committed elsewhere; not ours to reverse
    }
    if (j.fp) {
        std::fputs("R\n", j.fp);   // best-effort marker; file is removed next
        std::fclose(j.fp);
        j.fp = nullptr;
    }
    // AIF-178 M1: as journal_note_commit -- never remove a log this area does
    // not own. A refused open leaves j.path naming another session's log, and
    // every teardown path in the tree reaches this function.
    if (j.owns_log && !j.path.empty()) remove_log(j.path);
    clear_journal_state(area0);
    return true;
}

// WM-7c (AIF-177): see table_state.hpp. Mirrors the first half of
// recover_table_buffer_journal below and stops before anything it would write.
static JournalOnOpen inspect_journal_at(const std::string& dbf_path, const std::string& path);

JournalOnOpen inspect_table_buffer_journal(const std::string& dbf_path) {
    if (is_engine_state_file(dbf_path)) return JournalOnOpen::None;
    // Every slot; the worst answer wins (NeedsRecovery > InProgress > None).
    JournalOnOpen worst = inspect_journal_at(dbf_path, dbf_path + ".tbj");
    bool listed = true;
    const auto further = journal_extra_slots(dbf_path, &listed);
    if (!listed) return JournalOnOpen::NeedsRecovery;   // nobody can say that there is none
    for (const auto& slot : further) {
        if (worst == JournalOnOpen::NeedsRecovery) break;
        const JournalOnOpen one = inspect_journal_at(dbf_path, slot);
        if (one == JournalOnOpen::NeedsRecovery ||
            (one == JournalOnOpen::InProgress && worst == JournalOnOpen::None)) worst = one;
    }
    return worst;
}

bool other_journal_needs_recovery(const std::string& dbf_path, const std::string& except_log) {
    if (is_engine_state_file(dbf_path)) return false;
    std::vector<std::string> logs{dbf_path + ".tbj"};
    bool listed = true;
    for (auto& s : journal_extra_slots(dbf_path, &listed)) logs.push_back(std::move(s));
    if (!listed) return true;
    for (const auto& log : logs) {
        if (!except_log.empty() && same_file_path(log, except_log)) continue;
        if (inspect_journal_at(dbf_path, log) == JournalOnOpen::NeedsRecovery) return true;
    }
    return false;
}

static JournalOnOpen read_journal_verdict(const std::string& dbf_path, const std::string& path);

static JournalOnOpen inspect_journal_at(const std::string& dbf_path, const std::string& path) {
    {
        std::error_code ec;
        if (!std::filesystem::exists(path, ec) && !ec) return JournalOnOpen::None;
    }
    if (area_writing_log(path, -1) >= 0) return JournalOnOpen::InProgress;
    const std::string lock = path + ".lock";
    const xbase::locks::Owner probe = xbase::locks::new_owner("journal.inspect");
    if (!xbase::locks::try_lock_path(lock, probe)) return JournalOnOpen::InProgress;
    struct LockReturn {
        std::string p; const xbase::locks::Owner& o;
        ~LockReturn() { std::string ignored; (void)xbase::locks::unlock_path(p, o, &ignored); }
    } lock_return{lock, probe};
    return read_journal_verdict(dbf_path, path);
}

// The caller knows that no live program is writing it.
static JournalOnOpen read_journal_verdict(const std::string& dbf_path, const std::string& path) {
    std::vector<std::string> lines;
    std::string rest;
    if (!read_log(path, lines, rest)) {
        std::error_code ec;
        return std::filesystem::exists(path, ec) || ec ? JournalOnOpen::NeedsRecovery : JournalOnOpen::None;
    }
    if (!rest.empty()) lines.push_back(std::move(rest));
    if (lines.empty()) return JournalOnOpen::None;

    bool has_commit = false;
    std::size_t prepares = 0;
    std::string prepare_line;
    for (const auto& ln : lines) {
        if (ln.empty()) continue;
        const std::string tag = journal_record_tag(ln);
        if (tag == "C") has_commit = true;
        else if (tag == "P") { ++prepares; if (prepare_line.empty()) prepare_line = ln; }
    }
    if (!has_commit && prepares == 0) return JournalOnOpen::None;   // never decided
    if (!has_commit && prepares == 1) {
        std::istringstream is(prepare_line);
        std::string tag, key;
        is >> tag >> key;
        // Presumed abort, as recovery reads it: no decision row, nothing applied.
        if (is && !key.empty() && dottalk::group::decision_of(key, dbf_path) == dottalk::group::Decision::NotFound)
            return JournalOnOpen::None;
    }
    // Committed (C, or a decided P) -- or a shape recovery refuses (both
    // markers, several P, a malformed P): either way the DBF cannot be trusted.
    return JournalOnOpen::NeedsRecovery;
}

static bool recover_journal_at(xbase::DbArea& area, const std::string& path, RecoverStats& stats, bool& judged);

// ---- NO WRITES BESIDE AN INTERRUPTED COMMIT (owner, 2027-01-01 PT) ----------
//
// The bytes of a row cannot say whether the killed COMMIT never wrote it, or
// wrote it and somebody put the old value back (Codex, board.worklog #3447).
// So nobody gets to write first: until USE has replayed the log, the lock layer
// refuses every new lock for a write, and asks here whether that is the case.
namespace {

// A log USE has judged and this build can never replay (a newer build's, or a
// damaged one): known to this program, by size and time, it refuses nobody here
// any more. The table is open and usable, as USE says. A log USE did not judge, because its writer was alive, or could not
// finish, because a row was held or a write failed, is never one of them.
struct LogStamp {
    std::uintmax_t size = 0;
    std::filesystem::file_time_type time{};
    bool operator==(const LogStamp& o) const { return size == o.size && time == o.time; }
};
std::mutex g_known_logs_mutex;
std::map<std::string, LogStamp> g_known_logs;

bool stamp_of(const std::string& path, LogStamp& out) {
    std::error_code ec;
    out.size = std::filesystem::file_size(path, ec);
    if (!ec) out.time = std::filesystem::last_write_time(path, ec);
    return !ec;
}

thread_local bool t_recovering = false;   // recovery takes write locks of its own
constexpr const char* kRecoveringMember = "journal.recover";

// The first question about each log is whether this program writes it itself: a
// SQL UPDATE asks that several times, and each look at a file costs on Windows.
bool refused_by_a_log(const std::string& dbf_path, const std::vector<std::string>& further, std::string& why) {
    std::vector<std::string> logs{dbf_path + ".tbj"};
    for (const auto& tail : further)
        if (const int n = journal_slot_number(tail); n != 0) logs.push_back(journal_slot_path(dbf_path, n));
    for (const auto& log : logs) {
        if (const int writer = area_writing_log(log, -1); writer >= 0) {
            if (!state_store()[writer].journal.unfinished || t_committing.count(writer)) continue;
            why = "the COMMIT in work area " + std::to_string(writer) + " is unfinished: finish it there with COMMIT or ROLLBACK";
            return true;
        }
        LogStamp now;
        if (!stamp_of(log, now)) {
            std::error_code ec;
            if (!std::filesystem::exists(log, ec) && !ec) continue;
            why = "table locked (a COMMIT's log cannot be read)";
            return true;
        }
        {
            const std::lock_guard<std::mutex> guard(g_known_logs_mutex);
            const auto known = g_known_logs.find(log);
            if (known != g_known_logs.end() && known->second == now) continue;
        }
        const std::string lock = log + ".lock";
        xbase::locks::LockHolder holder;
        if (xbase::locks::path_lock_holder(lock, &holder) && !xbase::locks::sidecar_owner_provably_dead(lock)) {
            if (holder.member == kUnfinishedMember) {
                why = "another program has an unfinished COMMIT on this table: finish it there with COMMIT or ROLLBACK, "
                      "or close that program and open the table again with USE";
                return true;
            }
            if (holder.owner_id.empty()) {   // it can be read in a moment, or nobody can tell whose it is
                why = "table locked (the owner of a COMMIT's log cannot be read)";
                return true;
            }
            if (holder.member != kRecoveringMember) continue;   // its writer is alive and holds its rows
            // "locked": the caller waits a moment and asks again.
            why = "table locked (an interrupted COMMIT is being recovered)";
            return true;
        }
        if (read_journal_verdict(dbf_path, log) != JournalOnOpen::NeedsRecovery) continue;
        why = "a COMMIT on this table was interrupted and has to be finished first: open the table again with USE";
        return true;
    }
    return false;
}

bool interrupted_commit_probe(const std::string& dbf_path, const std::vector<std::string>& further, std::string& why) {
    return !t_recovering && refused_by_a_log(dbf_path, further, why) && !is_engine_state_file(dbf_path);
}

const bool g_probe_installed = [] {
    xbase::locks::set_interrupted_commit_probe(&interrupted_commit_probe);
    return true;
}();

struct RecoveringScope {
    const bool prior = t_recovering;
    RecoveringScope() { t_recovering = true; }
    ~RecoveringScope() { t_recovering = prior; }
};

} // namespace

// Crash recovery: replay a committed <dbf>.tbj on open, else discard it.
bool recover_table_buffer_journal(xbase::DbArea& area, RecoverStats* out) {
    RecoverStats local;
    RecoverStats& stats = out ? *out : local;
    stats = RecoverStats{};
    if (!area.isOpen()) return false;

    // SYS IS NEVER RECOVERED -- see is_engine_state_file above. This returns
    // BEFORE the log is even looked for, so a stray .tbj under SYS is neither
    // replayed nor deleted: an engine-state table that somehow acquired a
    // journal is a bug to be found, not a file to be quietly consumed.
    if (is_engine_state_file(area.filename())) return false;

    // Record-level writers: slot 1 first, then any "<dbf>.tbj<n>" a crashed
    // writer left. Counts add up; a kept log in any slot is a kept log.
    const RecoveringScope recovering;
    std::vector<std::pair<std::string, bool>> logs{{area.filename() + ".tbj", false}};   // path, judged
    bool any = recover_journal_at(area, logs.front().first, stats, logs.front().second);
    bool listed = true;
    const auto further = journal_extra_slots(area.filename(), &listed);
    if (!listed) {
        std::cout << "RECOVER: the folder of " << area.filename() << " cannot be listed, so a log of a second"
                     " writer may be left there. USE the table again.\n";
        stats.log_kept = true;
    }
    for (const auto& slot : further) {
        logs.emplace_back(slot, false);
        RecoverStats one;
        if (recover_journal_at(area, slot, one, logs.back().second)) any = true;
        stats.applied += one.applied;
        stats.skipped += one.skipped;
        stats.chunk_skipped += one.chunk_skipped;
        stats.conflicts += one.conflicts;
        stats.unusable += one.unusable;
        stats.again += one.again;
        if (!one.set_aside.empty()) stats.set_aside = one.set_aside;
        if (one.chunk_done_recno > stats.chunk_done_recno) stats.chunk_done_recno = one.chunk_done_recno;
        stats.log_kept = stats.log_kept || one.log_kept;
    }
    for (const auto& [log, judged] : logs) {
        LogStamp now;
        const bool left = judged && stamp_of(log, now);
        const std::lock_guard<std::mutex> guard(g_known_logs_mutex);
        if (left) g_known_logs[log] = now;
        else g_known_logs.erase(log);
    }
    return any;
}

// One `<field>:<hex>` or `<field>:~` pair of an I or U record. False when it is neither.
static bool journal_pair(const std::string& pair, int& field, std::string& value, bool& null) {
    const auto colon = pair.find(':');
    if (colon == std::string::npos) return false;
    field = 0;
    const char* const end = pair.data() + colon;
    const auto [stop, bad] = std::from_chars(pair.data(), end, field);
    if (bad != std::errc{} || stop != end || field <= 0) return false;   // "1x" is not field 1
    const std::string payload = pair.substr(colon + 1);
    value.clear();
    null = payload.size() == 1 && payload[0] == kWalNullToken;
    return null || wal_hex_decode(payload, value);
}

// Put a whole row's values into the record buffer, or say that one of them
// cannot be: a field this table does not have, a NULL where none is allowed, a
// BLOB id that is no number. A row is written whole or not at all (Codex,
// board.worklog #3447: the failure was not looked at, and the log was deleted).
static bool stage_redo_fields(xbase::DbArea& area, const std::map<int, std::pair<std::string, bool>>& fields) {
    for (const auto& [f, v] : fields)
        if (!apply_staged_field(area, f, v.first, v.second)) return false;
    return true;
}

// The <field>:<value> pairs of one record. False when one cannot be read.
static bool redo_values(std::istringstream& is, std::map<int, std::pair<std::string, bool>>& out) {
    bool good = true;
    for (std::string pair; is >> pair;) {
        int field = 0;
        std::string value;
        bool null = false;
        if (journal_pair(pair, field, value, null)) out[field] = {value, null};
        else good = false;
    }
    return good;
}

// ---- TBJ5: REDO OF NEW ROWS, ONCE --------------------------------------------

// One new row of the transaction: every I/U/D record of its key folded, newest
// write last, as COMMIT folds them.
struct RedoInsert {
    std::map<int, std::pair<std::string, bool>> fields;   // field -> value, is NULL
    bool          deleted = false;
    bool          bad     = false; // a value in the log cannot be read
    int           records = 0;     // redo records folded in, for RecoverStats
    std::uint64_t recno   = 0;     // where it is, once known
    std::string   image;           // the row COMMIT writes, minted fields blank
};

// The redo of the new rows a log with a B record carries.
//
// THE FENCE IS THE ARGUMENT. COMMIT held the table from the B record until its
// last row, so what it wrote is one unbroken run starting at base+1, in
// buffer-key order. How long the run is, is the only question. It ends at the
// last row that is what COMMIT would have written in that place, or at the
// blank or torn row it was killed on. Rows behind that are other people's,
// added since. The rows still missing are appended behind everything, never
// over anybody's row (OI-043).
//
// Limits, known:
//   - A program that added a row between the crash and this recovery and left it
//     completely blank, or with exactly our values, right where our next row
//     would be, has that row taken for ours. Nothing in the file tells them apart.
//   - An AFTER trigger that adds rows to the SAME table breaks the run; the rows
//     behind the first of those are not recognised and are written again.
class InsertRedo {
public:
    InsertRedo(xbase::DbArea& area, const std::string& log) : area_(area), log_(log) {
        const auto names = dottalk::rowkeys::minted_field_names(area);
        std::size_t off = 1;
        int f1 = 0;
        for (const auto& f : area.fields()) {
            ++f1;
            std::string name = f.name;
            for (auto& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            if (std::find(names.begin(), names.end(), name) != names.end())
                minted_.push_back({f1, off, static_cast<std::size_t>(f.length)});
            off += static_cast<std::size_t>(f.length);
        }
    }

    // The rows that could not be placed are counted as skipped, which keeps the
    // log; the next USE goes on from where this one stopped.
    // One row with a value that cannot be used leaves all of them out: where the
    // run ends is found by comparing every row of it.
    void run(std::map<std::uint64_t, RedoInsert>& rows, std::uint64_t base, RecoverStats& stats) {
        const bool staged = area_.stageBlankRow();
        for (const auto& [key, row] : rows) {
            if (!row.bad && (!staged || (area_.stageBlankRow() && stage_redo_fields(area_, row.fields)))) continue;
            stats.unusable += static_cast<int>(rows.size());
            return;
        }
        std::vector<RedoInsert*> todo;
        for (auto& [key, row] : rows) if (row.recno == 0) todo.push_back(&row);
        const auto count = [&](const RedoInsert& row, bool ok) {
            (ok ? stats.applied : stats.skipped) += row.records;
            if (!ok) ++stats.again;
        };

        // One fence for all of it: nobody may append between the count and the rows.
        cli::fence::TableFence fence(area_, /*required=*/true, /*beside_waiting_rows=*/true);
        if (!fence.ready || !area_.settleAppendedRows(base) || !build_images(rows)) {
            for (const auto& [key, row] : rows) count(row, false);
            return;
        }

        // Rows an earlier attempt placed. Only a row the power cut emptied needs work.
        for (auto& [key, row] : rows) {
            if (row.recno == 0) continue;
            const bool there = row.recno <= area_.recCount64();
            count(row, there && (classify(row, row.recno) != RowIs::Unfinished || finish(row, row.recno)));
        }

        // How far did the run get?
        std::vector<RowIs> is;
        std::size_t done = 0;
        for (std::size_t i = 0; i < todo.size() && base + i + 1 <= area_.recCount64(); ++i) {
            is.push_back(classify(*todo[i], base + i + 1));
            if (is.back() == RowIs::Ours) done = i + 1;
        }
        while (done < is.size() && is[done] == RowIs::Unfinished) ++done;
        for (std::size_t i = 0; i < done; ++i) {
            todo[i]->recno = base + i + 1;
            // Other, inside the run: our row, changed by somebody since. It stays as it is.
            bool ok = is[i] != RowIs::Unfinished || finish(*todo[i], todo[i]->recno);
            if (ok && is[i] == RowIs::Ours && todo[i]->deleted)
                ok = area_.gotoRec64(todo[i]->recno) && area_.readCurrent() &&
                     (area_.isDeleted() || area_.deleteCurrent());
            count(*todo[i], ok);
        }
        if (done == todo.size()) return;

        // The rest goes behind the last row. When that is not where the log says,
        // the log has to say so first, or a crash in here would lose the place.
        const std::uint64_t end = area_.recCount64();
        if (end != base + done && !note_new_base(rows, end)) {
            for (std::size_t i = done; i < todo.size(); ++i) count(*todo[i], false);
            return;
        }
        bool ok = true;   // stop at the first failure: the run must stay unbroken
        for (std::size_t i = done; i < todo.size(); ++i) {
            ok = ok && cli::fence::append_fenced(area_, nullptr, /*caller_holds_fence=*/true) != 0 &&
                 finish(*todo[i], area_.recno64());
            count(*todo[i], ok);
        }
    }

private:
    enum class RowIs { Ours, Unfinished, Other };
    struct Minted { int field1; std::size_t offset, length; };

    xbase::DbArea&      area_;
    std::string         log_;
    std::vector<Minted> minted_;   // the fields COMMIT numbers when they are blank
    std::string         blank_;

    static bool left_blank(const RedoInsert& row, int f1) {
        const auto at = row.fields.find(f1);
        return at == row.fields.end() || at->second.first.find_first_not_of(' ') == std::string::npos;
    }

    bool stage(const RedoInsert& row) {
        if (!area_.stageBlankRow()) return false;
        return stage_redo_fields(area_, row.fields);
    }

    bool build_images(std::map<std::uint64_t, RedoInsert>& rows) {
        if (!area_.stageBlankRow()) return false;
        blank_ = std::string(area_.recordBytes());
        for (auto& [key, row] : rows) {
            if (!stage(row)) return false;
            area_.stagedToBytes();
            row.image = std::string(area_.recordBytes());
        }
        return true;
    }

    // Is the row at `recno` the one COMMIT wrote from `row`? The delete flag and
    // the numbers COMMIT minted are not in the log, so they are not compared.
    //
    // Unfinished: blank (killed between the append and its fields), or torn: the
    // start of our row, then blanks or the zero bytes a power cut leaves. A
    // write is cut at a disk sector or a stream buffer, so a row that merely
    // starts like ours, and ends anywhere else, is somebody else's.
    RowIs classify(const RedoInsert& row, std::uint64_t recno) {
        if (!area_.gotoRec64(recno) || !area_.readCurrentRaw()) return RowIs::Other;
        const std::string have(area_.recordBytes());
        const std::size_t n = have.size();
        if (n != row.image.size() || n != blank_.size()) return RowIs::Other;

        std::string want = row.image;
        want[0] = have[0];
        bool numbered = false;
        for (const auto& m : minted_) {
            if (!left_blank(row, m.field1) || m.offset + m.length > n) continue;
            numbered = true;
            want.replace(m.offset, m.length, have, m.offset, m.length);
        }
        const bool is_blank = have.compare(1, n - 1, blank_, 1, n - 1) == 0;
        if (is_blank) return numbered || row.image.compare(1, n - 1, blank_, 1, n - 1) != 0
                          ? RowIs::Unfinished : RowIs::Ours;
        if (have == want) return RowIs::Ours;
        if (have.find_first_not_of('\0') == std::string::npos) return RowIs::Unfinished;

        const std::size_t same = static_cast<std::size_t>(
            std::mismatch(have.begin(), have.end(), want.begin()).first - have.begin());
        std::size_t zeros = n, blanks = n;   // where the unwritten rest starts
        while (zeros > 0 && have[zeros - 1] == '\0') --zeros;
        while (blanks > 0 && have[blanks - 1] == blank_[blanks - 1]) --blanks;
        const std::uint64_t start = area_.dataStart64() + (recno - 1) * area_.recLength64();
        for (const std::size_t rest : {zeros, blanks}) {
            if (rest > same) continue;       // differs before the cut as well
            for (std::size_t cut = std::max<std::size_t>(rest, 1); cut <= same; ++cut)
                if ((start + cut) % 512 == 0 || cut % 4096 == 0) return RowIs::Unfinished;
        }
        return RowIs::Other;
    }

    // Write `row` whole at `recno`, numbering what COMMIT would have numbered.
    bool finish(const RedoInsert& row, std::uint64_t recno) {
        // Blank first: the planner numbers only a field it finds blank, and a
        // torn row may hold half a number.
        if (!area_.gotoRec64(recno) || !area_.stageBlankRow() || !area_.writeCurrent()) return false;
        // WM-11 (AIF-177): the keys the live commit mints for a new row.
        const auto keys = dottalk::rowkeys::plan_new_row_keys(area_, false);
        if (!area_.gotoRec64(recno) || !stage(row)) return false;
        for (const auto& [f1, value] : keys)
            if (left_blank(row, f1)) (void)apply_staged_field(area_, f1, value, false);
        return area_.writeCurrent() && (!row.deleted || area_.deleteCurrent());
    }

    // The rows placed so far, on the platter; then the log's L records and new B.
    bool note_new_base(const std::map<std::uint64_t, RedoInsert>& rows, std::uint64_t base) {
        std::string ignored;
        if (!xbase::durable_sync(area_.filename(), &ignored)) return false;
        std::string recs;
        for (const auto& [key, row] : rows)
            if (row.recno != 0) recs += "L " + std::to_string(key) + " " + std::to_string(row.recno) + "\n";
        recs += "B " + std::to_string(base) + "\n";
        std::FILE* fp = std::fopen(log_.c_str(), "ab");
        if (!fp) return false;
        const bool ok = std::fwrite(recs.data(), 1, recs.size(), fp) == recs.size() && wal_durable_sync(fp);
        std::fclose(fp);
        return ok;
    }
};

// ---- TBJ6: REDO OF CHANGES TO EXISTING ROWS, ONLY WHERE NOTHING ELSE WROTE ----

// Every U/D record of one row folded, newest write last, as COMMIT folds them.
// One write for each row: a replay that writes it field by field and is killed
// would leave a row that is neither the old one nor the new one.
struct RedoUpdate {
    std::map<int, std::pair<std::string, bool>> fields;   // field -> value, is NULL
    bool                     deleted = false;
    bool                     bad = false;                 // a value in the log cannot be read
    int                      records = 0;
    std::vector<std::string> before;                      // the V record's hashes
};

enum class RedoOutcome { Applied, NotPlaced, ChangedSince, Unusable };

// The row is locked by the caller.
static RedoOutcome redo_checked(xbase::DbArea& area, std::uint64_t recno, const RedoUpdate& row) {
    if (recno > area.recCount64() || !area.gotoRec64(recno) || !area.readCurrent()) return RedoOutcome::NotPlaced;
    const std::string have(area.recordBytes());
    if (row.bad || !stage_redo_fields(area, row.fields)) return RedoOutcome::Unusable;
    area.stagedToBytes();
    std::string want(area.recordBytes());
    want[0] = have[0];
    // COMMIT writes the fields first and the delete flag after, so a row with
    // fields is ours whatever its flag says.
    if (row.deleted && row.fields.empty()) want[0] = '*';

    const auto pieces = row_pieces(area, recno);
    bool untouched = pieces.size() == row.before.size(), landed = true;
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        const auto [from, to] = pieces[i];
        const bool ours = have.compare(from, to - from, want, from, to - from) == 0;
        const bool old = i < row.before.size() && pieces.size() == row.before.size() &&
                         piece_hash(std::string_view(have).substr(from, to - from)) == row.before[i];
        landed = landed && ours;
        untouched = untouched && (old || ours);
    }
    if (!landed && !untouched) return RedoOutcome::ChangedSince;
    const bool flag = row.deleted && !area.isDeleted();
    if (!landed && !row.fields.empty() && !area.writeCurrent()) return RedoOutcome::NotPlaced;
    return !flag || area.deleteCurrent() ? RedoOutcome::Applied : RedoOutcome::NotPlaced;
}

static void redo_updates(xbase::DbArea& area, const std::map<std::uint64_t, RedoUpdate>& rows,
                         RecoverStats& stats, std::vector<std::uint64_t>& changed,
                         std::vector<std::uint64_t>& unusable, std::vector<std::uint64_t>& waiting) {
    // The whole table where it can be had; beside another program's work, row by
    // row. A row somebody holds is not placed: the log stays for the next USE.
    cli::fence::TableFence fence(area, /*required=*/rows.size() > 1);
    const bool whole = rows.size() > 1 && fence.ready;
    for (const auto& [recno, row] : rows) {
        RedoOutcome r = RedoOutcome::NotPlaced;
        const bool had = !whole && xbase::locks::holds_record_lock(area, recno);
        bool mine = whole || xbase::locks::try_lock_record(area, recno);
        // Another program may be asking for it this moment, to be refused.
        for (int i = 0; !mine && i < 5; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            mine = xbase::locks::try_lock_record(area, recno);
        }
        if (mine) {
            r = redo_checked(area, recno, row);
            if (!whole && !had) xbase::locks::unlock_record(area, recno);
        }
        if (r == RedoOutcome::NotPlaced) {
            waiting.push_back(recno);
            if (!mine || recno <= area.recCount64()) ++stats.again;
        }
        if (r == RedoOutcome::ChangedSince) changed.push_back(recno);
        else if (r == RedoOutcome::Unusable) unusable.push_back(recno);
        else (r == RedoOutcome::Applied ? stats.applied : stats.skipped) += row.records;
    }
}

// Leave out the U/D records recovery must not use: what was logged after the
// last marker was never committed, what a K covers is in the table, and so is
// what a W does not name. Each speaks for the records before it only.
static void drop_settled_records(std::vector<std::string>& lines, RecoverStats& stats) {
    std::unordered_set<std::uint64_t> new_keys;
    std::map<std::uint64_t, std::vector<std::size_t>> open;   // recno -> its records so far
    std::size_t marker = 0;
    for (std::size_t i = 1; i < lines.size(); ++i) {
        const std::string tag = journal_record_tag(lines[i]);
        if (tag == "C" || tag == "P") marker = i;
        if (tag == "I") {
            std::istringstream is(lines[i].substr(1));
            std::uint64_t key = 0;
            if (is >> key) new_keys.insert(key);
        }
    }
    const auto settle = [&](std::map<std::uint64_t, std::vector<std::size_t>>::iterator at) {
        for (const auto i : at->second) { lines[i].clear(); ++stats.chunk_skipped; }
        return open.erase(at);
    };
    for (std::size_t i = 1; i < lines.size(); ++i) {
        const std::string tag = journal_record_tag(lines[i]);
        if (tag.size() != 1 || std::string_view("IUDKW").find(tag[0]) == std::string_view::npos) continue;
        std::istringstream is(lines[i].substr(1));
        std::uint64_t n = 0;
        if (tag == "I" || tag == "U" || tag == "D") {
            if (i > marker) lines[i].clear();
            else if (tag != "I" && is >> n && !new_keys.count(n)) open[n].push_back(i);
        } else if (tag == "K") {
            std::vector<std::uint64_t> mark;   // <chunk> <last-recno>, looked at before
            if (!whole_numbers(lines[i], mark) || mark.size() != 2) continue;
            for (auto at = open.begin(); at != open.end() && at->first <= mark[1];) at = settle(at);
        } else {
            std::vector<std::uint64_t> named;
            if (!whole_numbers(lines[i], named) || named.empty()) continue;   // damaged: it may have named others
            const std::unordered_set<std::uint64_t> waiting(named.begin(), named.end());
            for (auto at = open.begin(); at != open.end();)
                at = waiting.count(at->first) ? std::next(at) : settle(at);
        }
    }
}

// A log with rows that were not written, because something else has changed them,
// goes to a name of its own: nothing replays it, and nothing in it is lost.
static std::string set_log_aside(const std::string& path, bool copy = false) {
    std::error_code ec;
    for (int n = 1; n < 1000; ++n) {
        const std::string to = path + ".conflict" + (n == 1 ? std::string() : std::to_string(n));
        if (std::filesystem::exists(to, ec) || ec) continue;
        if (copy) std::filesystem::copy_file(path, to, ec);
        else std::filesystem::rename(path, to, ec);
        return ec ? std::string() : to;
    }
    return {};
}

// `judged`: a log left behind is not worth another USE (see LogStamp).
static bool recover_journal_at(xbase::DbArea& area, const std::string& path, RecoverStats& stats, bool& judged) {
    judged = false;
    {
        std::error_code ec;
        if (!std::filesystem::exists(path, ec) && !ec) return false;   // the common case
    }

    // ---- AIF-178 M1: IS THIS LOG SOMEBODY'S LIVE TRANSACTION? -------------
    //
    // Recovery used to act on any log it found: discard one with no marker,
    // replay one with a marker. Neither is safe when the writer is alive --
    // the first deletes an open transaction's log, the second replays rows the
    // writer is still applying.
    //
    // In this process: an area whose journal handle is open on this file.
    {
        const int writer = area_writing_log(path, -1);
        if (writer >= 0) {
            std::cout << "RECOVER: " << path << " is the open journal of work area "
                      << writer << " in this session; not replayed, not removed.\n";
            stats.log_kept = true;
            return false;
        }
    }
    // In another process: the owner lock. Taking it is the test -- absent is
    // created, ours is re-entrant, a provably dead owner is reclaimed. Anything
    // else is a live (or unreadable, presumed live) session.
    const std::string lock = path + ".lock";
    {
        std::string lock_err;
        xbase::locks::Owner recovering = store_lock_owner();
        recovering.member = kRecoveringMember;   // a writer asking meanwhile waits
        if (!xbase::locks::try_lock_path(lock, recovering, &lock_err)) {
            std::cout << "RECOVER: " << path << " belongs to a live session ("
                      << describe_lock_holder(lock) << "); not replayed, not removed.\n"
                         "  It is recovered at the next USE after that session ends.\n";
            stats.log_kept = true;
            return false;
        }
    }
    // Recovery owns no transaction, so it gives the lock back however it
    // leaves -- replayed, kept, or refused.
    struct LockReturn {
        std::string p;
        ~LockReturn() {
            std::string ignored;
            (void)xbase::locks::unlock_path(p, store_lock_owner(), &ignored);
        }
    } lock_return{lock};

    std::vector<std::string> lines;
    std::string rest;
    if (!read_log(path, lines, rest)) {
        std::cout << "RECOVER: " << path << " cannot be read; not replayed, not removed.\n";
        stats.log_kept = true;
        return false;
    }
    if (!rest.empty()) {
        // THE LAST RECORD HAS NO END: its writer died there. Half a K, L or B
        // has a wrong number, and half a W leaves out rows that still wait. Every
        // record is used only after it was made durable whole, so this one may
        // go. The header and the markers C and P are looked at below as ever.
        const std::string tag = journal_record_tag(rest);
        if (lines.empty() || tag == "C" || tag == "P") lines.push_back(std::move(rest));
        else {
            // Cut off, so that a record added later does not complete it.
            std::error_code ec;
            const auto size = std::filesystem::file_size(path, ec);
            if (!ec) std::filesystem::resize_file(path, size - rest.size(), ec);
            if (ec) {
                std::cout << "RECOVER: " << path << " ends in half a record that cannot be cut off ("
                          << ec.message() << "); not replayed, not removed.\n";
                stats.log_kept = true;
                return false;
            }
        }
    }

    // AN EMPTY LOG IS NOT A VERSION PROBLEM. fopen(path, "wb") creates the file
    // and the header is written immediately after, so a zero-byte .tbj is a
    // transaction that died in that gap -- nothing was logged, nothing can be
    // replayed. Discard it exactly as before. Routing it through the refusal
    // below would leave an empty file warning on every USE forever, which is a
    // regression this gate would otherwise introduce and this branch removes.
    if (lines.empty()) {
        remove_log(path);
        return false;
    }

    // THE VERSION GATE. See the note above kJournalVersionWritten.
    const int version = journal_header_version(lines.front());
    if (version <= 0 || version > kJournalVersionMaxRead) {
        std::string why;
        if (version <= 0) {
            why = "  its first line is not a TBJ journal header, so this build cannot tell\n"
                  "  what the rest of the file means.\n";
        } else {
            why = "  it is TBJ" + std::to_string(version) + " and this build reads TBJ"
                + std::to_string(kJournalVersionMaxRead) + " and older.\n";
        }
        judged = true;
        journal_refuse(path, why);
        return false;
    }

    // ---- THE TERMINAL MARKERS: what this log CLAIMS about itself ----------
    //
    // Two records make that claim, and they are ALTERNATIVES, not a pair:
    //
    //   C <count>             this transaction committed on its own. The claim
    //                         is in this file and nothing else is consulted.
    //   P <group-key> <n>     this transaction is one member of a group, and
    //                         whether it committed is recorded ELSEWHERE -- in
    //                         the group log, the single durable write that
    //                         decides all n members at once.
    //
    // The delimiter rule used to be spelled out here by hand -- ln[0] == 'C'
    // and (size == 1 or ln[1] == ' ') -- which was correct, and was the ONLY
    // place in this reader that knew a tag is a token. journal_record_tag holds
    // it once now, and this scan reads both markers with it.
    bool        has_commit = false;
    std::size_t prepare_count = 0;
    std::string prepare_line;
    for (const auto& ln : lines) {
        if (ln.empty()) continue;
        const std::string tag = journal_record_tag(ln);
        if (tag == "C") {
            has_commit = true;
        } else if (tag == "P") {
            ++prepare_count;
            if (prepare_line.empty()) prepare_line = ln;
        }
    }

    // NEITHER MARKER MEANS THE TRANSACTION NEVER REACHED A DECISION POINT.
    // Discard exactly as before: nothing claims this log is worth anything, the
    // DBF was never touched, and there is nothing to replay.
    //
    // THIS IS ALSO THE ONLY BRANCH A TORN LOG CAN REACH, and everything below
    // depends on that. The markers are the fsync points -- journal_begin_commit
    // syncs after C, and a PREPARE must sync before the group decision it is
    // published for -- so a log that carries either one is COMPLETE up to it. A
    // log carrying neither was never synced and may end mid-record, which is
    // why no record below is inspected until we are past this line.
    if (!has_commit && prepare_count == 0) {
        remove_log(path);               // uncommitted -> discard; DBF untouched
        return false;
    }

    // ---- THE WHOLE LOG IS READ BEFORE THE FIRST WRITE ---------------------
    //
    // Discovering an unreadable record halfway through a replay would leave the
    // table HALF APPLIED and the log then refused -- strictly worse than either
    // outcome alone, and unrecoverable by repeating, because the next USE sees
    // the same refusal over a table that has already moved. Count first, read
    // verdicts second.
    //
    // THE RECORD THAT IS NOT SAFE BY ACCIDENT is why this is worth a pass. A
    // TBJ2 PREPARE marker degrades correctly against a build that predates it:
    // no 'C', so no replay. AIF-061's memo record does not. A committed TBJ2
    // log carries 'M' payloads, 'U' writes and a 'C', and a reader that honours
    // the 'C', replays the 'U's and drops the 'M's produces rows pointing at
    // memo objects the memo store was never told to write. The table opens
    // clean and the damage is one field deep. THIS build is that reader for
    // 'M' -- it reads TBJ2 and does not know the record -- and this pass is the
    // whole of why accepting TBJ2 is safe for it.
    //
    // IT RUNS BEFORE THE GROUP LOG IS ASKED, deliberately. A log we cannot read
    // is one whose P record we cannot trust either, and an unreadable log must
    // never be DISCARDED on the strength of a key parsed out of it.
    {
        bool        unknown_found = false;
        std::string unknown_tag;
        for (std::size_t i = 1; i < lines.size(); ++i) {
            if (lines[i].empty()) continue;    // a blank line is not a record
            const std::string tag = journal_record_tag(lines[i]);
            if (!journal_record_is_known(tag, version)) {
                unknown_found = true;
                unknown_tag   = tag;
                break;
            }
            if (version < kJournalVersionNull && (tag == "I" || tag == "U") &&
                journal_line_has_null_token(lines[i])) {
                judged = true;
                journal_refuse(path,
                    "  it is TBJ" + std::to_string(version) + " but carries a NULL token"
                    " (<field>:~),\n"
                    "  which exists only from TBJ3. The header and the body disagree.\n");
                return false;
            }
        }
        if (unknown_found) {
            judged = true;
            journal_refuse(path,
                "  it is TBJ" + std::to_string(version) + ", which this build reads, but"
                " it carries a record\n"
                "  this build does not know: '" + journal_tag_for_display(unknown_tag)
                + "'.\n");
            return false;
        }
    }

    // ---- THE PREPARE MARKER, AND THE THREE SHAPES THAT ARE NOT ONE --------
    //
    // Everything here refuses rather than picks. A log that contradicts itself
    // is not a log with a most-likely reading; it is a file whose producer this
    // build cannot identify, and every wrong pick in this function silently
    // discards or silently duplicates a committed transaction.
    std::string prepare_key;
    if (prepare_count > 0) {
        if (has_commit) {
            judged = true;
            journal_refuse(path,
                "  it carries BOTH a C commit marker and a P prepare marker. Those are\n"
                "  alternatives -- C says this transaction decided itself, P says a group\n"
                "  log decided it -- and no protocol in this tree writes both.\n");
            return false;
        }
        if (prepare_count > 1) {
            judged = true;
            journal_refuse(path,
                "  it carries " + std::to_string(prepare_count) + " P prepare markers."
                " A journal belongs to at most one\n"
                "  group, and choosing among several group keys is guessing.\n");
            return false;
        }

        std::istringstream is(prepare_line);
        std::string tag;
        std::string members;
        std::uint64_t n = 0;
        is >> tag >> prepare_key >> members;
        if (!is || prepare_key.empty() || !whole_number(members, n)) {
            judged = true;
            journal_refuse(path,
                "  its P prepare marker is malformed. The record is"
                " 'P <group-key> <members>',\n"
                "  and without a key there is no question this build can ask the group"
                " log.\n");
            return false;
        }
    }

    // ---- WHO DECIDED, AND WHERE THE ANSWER LIVES --------------------------
    //
    // PRESUMED ABORT. There is no abort row in the group log: absence already
    // means "did not commit", and writing one would add a durable write to the
    // path that is ALREADY FAILING in order to record what the missing row says
    // better.
    //
    // THAT IS CORRECT ONLY WHILE NOTHING REMOVES ROWS, and nothing does yet.
    // The moment retirement ships, an absent key stops meaning "never decided"
    // and starts meaning "never decided, OR decided and since forgotten" -- and
    // this branch would silently discard a committed transaction. The design
    // answers that with a watermark: absent and OLDER than the watermark
    // refuses instead of discarding. RETIREMENT MUST NOT SHIP BEFORE THE
    // WATERMARK, and this comment is the whole of what enforces that today.
    //
    // NO RECURSION. is_committed opens the group catalog with a bare DbArea,
    // and recovery is driven from cmd_use, not from DbArea::open -- so nothing
    // re-enters this function. The SYS skip at the top of it is the second
    // guard, and it holds even if the first ever stops being true.
    bool committed = has_commit;
    if (!committed) {
        const auto decision = dottalk::group::decision_of(prepare_key, area.filename());
        if (decision == dottalk::group::Decision::Unknown) {
            std::cout << "RECOVER: " << path << " belongs to a group COMMIT, and the list of decided groups"
                         " (GROUPS.dbf) cannot be read; not replayed, not removed.\n";
            stats.log_kept = true;
            return false;
        }
        committed = decision == dottalk::group::Decision::Committed;
    }

    if (!committed) {
        remove_log(path);               // presumed abort -> discard
        return false;
    }

    // Which row is a record for? Everything up to the last marker was made durable
    // whole, so a number that is none is damage, and no row is a safe guess.
    {
        std::size_t marker = 0;
        for (std::size_t i = 1; i < lines.size(); ++i)
            if (const std::string tag = journal_record_tag(lines[i]); tag == "C" || tag == "P") marker = i;
        for (std::size_t i = 1; i < marker; ++i) {
            const std::string tag = journal_record_tag(lines[i]);
            if (tag != "I" && tag != "U" && tag != "D") continue;
            std::istringstream is(lines[i]);
            std::string t, recno;
            std::uint64_t n = 0;
            is >> t >> recno;
            if (whole_number(recno, n)) continue;
            judged = true;
            journal_refuse(path, "  its " + tag + " record number " + std::to_string(i) + " names no row.\n");
            return false;
        }
    }

    // Replay I/U/D redo records in append order. Append order == priority order, so
    // the last write per field wins == highest priority (matches COMMIT's fold).
    //
    // ONE INSERT KEY, ONE ROW (AIF-169 P3b, 2026-11-29). A transaction journals
    // one redo line per buffered WRITE, not per row: SQLSEL INSERT stages each
    // column separately, so a three-column INSERT is three `I` lines carrying
    // the same buffer key. Appending once per `I` line recovered it as three
    // rows. Found by reading, while adding the NULL token to these lines. The
    // first `I` for a key appends; every later record for that key -- `I`, `U`
    // or `D` -- addresses the row it appended, because the key is not an
    // address (OI-043) and the row it names exists only here.
    // CHUNKED COMMIT phase 1 (TBJ4): RESUME AFTER THE LAST GOOD CHUNK. Each
    // `K <chunk> <last-recno>` was written only after its chunk was applied
    // and made durable, so the U/D records it covers are already in the table.
    // Skipping them is what "resume" means; replaying them would also be
    // correct (redo is idempotent), only slower. The SHAPES THAT ARE NOT
    // CHUNKED COMMITS refuse rather than guess: a K outside a C-marked log, a
    // K in a log that also carries inserts (phase 1 never chunks inserts, and
    // an insert redo appends, so it is not idempotent), or a malformed K.
    std::uint64_t chunk_done_recno = 0;
    {
        std::size_t k_count = 0;
        bool        has_insert_rec = false;
        for (std::size_t i = 1; i < lines.size(); ++i) {
            const std::string tag = journal_record_tag(lines[i]);
            if (tag == "I") has_insert_rec = true;
            if (tag != "K") continue;
            std::vector<std::uint64_t> mark;
            if (!whole_numbers(lines[i], mark) || mark.size() != 2) {
                judged = true;
                journal_refuse(path, "  its K chunk-done record is malformed. The record is"
                                     " 'K <chunk> <last-recno>'.\n");
                return false;
            }
            ++k_count;
            if (mark[1] > chunk_done_recno) chunk_done_recno = mark[1];
        }
        if (k_count > 0 && (!has_commit || prepare_count > 0 || has_insert_rec)) {
            judged = true;
            journal_refuse(path, "  it carries K chunk-done records outside a single-table"
                                 " update/delete commit\n"
                                 "  (no C marker, a P marker, or insert records). No protocol"
                                 " in this tree writes that.\n");
            return false;
        }
        if (k_count > 0) {
            std::cout << "RECOVER: resuming a chunked COMMIT after chunk " << k_count
                      << " (rows up to recno " << chunk_done_recno
                      << " were already applied) -- " << path << "\n";
        }
    }
    stats.chunk_done_recno = chunk_done_recno;
    drop_settled_records(lines, stats);

    // TBJ5: THE NEW ROWS FIRST, ALL AT ONCE, when the log says where they start.
    // A log without a B record comes from an older build and is replayed below
    // as it always was.
    std::map<std::uint64_t, RedoInsert> new_rows;
    {
        bool          has_base = false;
        std::uint64_t base = 0;
        std::map<std::uint64_t, std::uint64_t> placed, noted;   // placed: before the last B
        for (std::size_t i = 1; i < lines.size(); ++i) {
            const std::string tag = journal_record_tag(lines[i]);
            if (tag != "B" && tag != "L") continue;
            std::vector<std::uint64_t> n;
            const bool empty_table = lines[i] == "B 0";
            if (empty_table) n = {0};
            if (!empty_table && (!whole_numbers(lines[i], n) || n.size() != (tag == "L" ? 2u : 1u))) {
                judged = true;
                journal_refuse(path, "  its " + tag + " record is malformed. The records are 'B <base-rows>' and"
                                     " 'L <key> <recno>'.\n");
                return false;
            }
            if (tag == "L") { noted[n[0]] = n[1]; continue; }
            has_base = true;
            base = n[0];
            placed = noted;
        }
        if (has_base) {
            for (const auto& ln : lines) {
                const std::string tag = journal_record_tag(ln);
                if (tag != "I" && tag != "U" && tag != "D") continue;
                std::istringstream is(ln);
                std::string t, prio, mode;
                std::uint64_t key = 0;
                is >> t >> key;
                if (key == 0 || (tag != "I" && new_rows.find(key) == new_rows.end())) continue;
                RedoInsert& row = new_rows[key];
                ++row.records;
                if (tag == "D") { row.deleted = true; continue; }
                is >> prio >> mode;
                if (!redo_values(is, row.fields)) row.bad = true;
            }
            for (const auto& [key, recno] : placed)
                if (const auto at = new_rows.find(key); at != new_rows.end()) at->second.recno = recno;
            if (!new_rows.empty()) InsertRedo(area, path).run(new_rows, base, stats);
        }
    }

    // TBJ6: the changes to existing rows whose V record says what was there.
    std::map<std::uint64_t, RedoUpdate> checked;
    for (const auto& ln : lines) {
        if (journal_record_tag(ln) != "V") continue;
        std::istringstream is(ln.substr(1));
        std::uint64_t recno = 0;
        std::string hash;
        std::vector<std::string> before;
        if (!(is >> hash) || !whole_number(hash, recno)) recno = 0;
        while (is >> hash) before.push_back(hash);
        if (recno == 0 || before.empty()) {
            judged = true;
            journal_refuse(path, "  its V record is malformed. The record is 'V <recno> <hash>...'.\n");
            return false;
        }
        checked[recno].before = std::move(before);   // a COMMIT given twice: the last one counts
    }
    if (!checked.empty()) {
        for (const auto& ln : lines) {
            const std::string tag = journal_record_tag(ln);
            if (tag != "U" && tag != "D") continue;
            std::istringstream is(ln);
            std::string t, prio, mode;
            std::uint64_t recno = 0;
            is >> t >> recno >> prio;
            const auto at = checked.find(recno);
            if (at == checked.end() || new_rows.count(recno)) continue;
            ++at->second.records;
            if (tag == "D") { at->second.deleted = true; continue; }
            is >> mode;
            if (!redo_values(is, at->second.fields)) at->second.bad = true;
        }
        for (auto at = checked.begin(); at != checked.end();)
            at = at->second.records == 0 ? checked.erase(at) : std::next(at);
    }

    std::vector<std::uint64_t> changed, unusable, waiting;
    // The rows replayed below, record by record: one with a value that cannot be
    // used is left out with all its records, so that no half of it is written.
    for (const auto& ln : lines) {
        const std::string tag = journal_record_tag(ln);
        if (tag != "I" && tag != "U") continue;
        std::istringstream is(ln);
        std::string t, prio, mode;
        std::uint64_t recno = 0;
        is >> t >> recno >> prio >> mode;
        if (recno == 0 || new_rows.count(recno) || checked.count(recno)) continue;
        std::map<int, std::pair<std::string, bool>> values;
        bool good = redo_values(is, values);
        if (good && !values.empty()) good = area.stageBlankRow() && stage_redo_fields(area, values);
        if (!good && std::find(unusable.begin(), unusable.end(), recno) == unusable.end()) unusable.push_back(recno);
    }
    stats.unusable += static_cast<int>(unusable.size());

    std::map<std::uint64_t, std::uint64_t> inserted_row;   // buffer key -> recno
    std::vector<std::pair<int, std::string>> minted_keys;   // WM-11, per "I" record
    for (const auto& ln : lines) {
        if (ln.empty()) continue;
        const std::string rec_tag = journal_record_tag(ln);
        if (rec_tag == "I" || rec_tag == "U") {
            std::istringstream is(ln);
            std::string tag, prio, mode;
            std::uint64_t recno = 0;
            is >> tag >> recno >> prio >> mode;  // "I|U" <recno> <priority> <H|S>
            if (recno == 0) { ++stats.skipped; continue; }
            if (new_rows.find(recno) != new_rows.end()) continue;   // TBJ5: done above
            if (checked.count(recno)) continue;             // TBJ6: done below
            const auto mapped = inserted_row.find(recno);
            const bool first_insert = (tag == "I" && mapped == inserted_row.end());
            if (std::find(unusable.begin(), unusable.end(), recno) != unusable.end()) continue;
            std::map<int, std::pair<std::string, bool>> values;
            (void)redo_values(is, values);      // looked at above
            // AN INSERT ALWAYS APPENDS (owner ruling 2026-09-19, OI-043 option
            // A). The number in the log is the BUFFER KEY the transaction used
            // to order its changes, not an address. What stood here was
            // `recno == area.recCount64() + 1`, the same bounds-not-staleness
            // shape as cmd_commit.cpp, written independently in a second file
            // -- and worse here, because a replay runs when the operator has
            // already lost something. Measured 2026-09-19: a stale-but-in-range
            // key overwrote a live record, and a stale-and-out-of-range one was
            // dropped by the bare `continue` below while the log was deleted
            // anyway.
            if (first_insert) {
                // OI-043: recovery grows a table other engines may hold.
                //
                // ONE FENCE PER APPEND, NOT ONE FENCE PER REPLAY -- and that is
                // a measured choice, not an oversight. The obvious objection is
                // that a second process can append BETWEEN two of these, so the
                // rows one log carries need not land contiguously. True, and
                // harmless: under rule (A) the recno is minted INSIDE the fence
                // at append time, so a gap in the replayed run is an artifact
                // of interleaving, not a lost record. Nothing downstream reads
                // a journal's recnos as addresses any more -- that was exactly
                // the bug the comment above this one records fixing.
                //
                // The question that DID need measuring is what happens when the
                // table is held for the whole replay. Measured 2026-09-19 by
                // dottalkpp/data/scripts/recovery_under_foreign_lock.ps1: a
                // two-record journal was planted beside a LIVE foreign lock.
                // USE opened the table, applied NOTHING, left the count at the
                // seeds, and KEPT THE LOG -- OI-044's keep-the-log path firing
                // against a genuine refusal rather than against a corrupt file.
                // The lock was released; the log was still present; the next
                // USE replayed both records in order and removed the log.
                //
                // A CONTENDED RECOVERY IS A DEFERRAL, NOT A PARTIAL WRITE.
                // Per-append fencing is therefore sufficient for correctness. A
                // whole-loop fence would buy contiguity and nothing else, and
                // contiguity is not a property this engine promises. If someone
                // proposes one again, the burden is to name a reader that
                // requires a journal's rows to be adjacent -- there is none.
                if (!cli::fence::append_fenced(area) || !area.readCurrent()) { ++stats.skipped; ++stats.again; continue; }
                inserted_row[recno] = area.recno64();
                // WM-11 (AIF-177): the keys the live commit mints for a new
                // row (table_commit_core.cpp, apply). Planned now, while the
                // row is blank; set after the journalled fields, and only
                // where those left the field blank.
                minted_keys = dottalk::rowkeys::plan_new_row_keys(area, false);
            } else if (mapped != inserted_row.end()) {
                if (!area.gotoRec64(mapped->second) || !area.readCurrent()) { ++stats.skipped; ++stats.again; continue; }
            } else {
                if (recno > area.recCount64()) { ++stats.skipped; continue; }
                if (!area.gotoRec64(recno) || !area.readCurrent()) { ++stats.skipped; ++stats.again; continue; }
            }

            bool wrote = !values.empty();
            if (wrote && !stage_redo_fields(area, values)) { ++stats.skipped; continue; }
            for (const auto& [f1, minted] : minted_keys) {
                std::string now;
                try { now = area.get(f1); } catch (...) { continue; }
                if (now.find_first_not_of(' ') == std::string::npos &&
                    apply_staged_field(area, f1, minted, false))
                    wrote = true;
            }
            minted_keys.clear();
            // A blank new row (APPEND under TABLE ON) names no field and is a row.
            if (wrote || first_insert) {
                if (area.writeCurrent()) ++stats.applied; else { ++stats.skipped; ++stats.again; }
            } else {
                // Nothing decoded. A redo record that set no field is not a
                // record that landed, and counting it as applied is how a
                // replay comes to report a success it did not have.
                ++stats.skipped;
            }
        } else if (rec_tag == "D") {
            std::istringstream is(ln);
            std::string tag;
            std::uint64_t recno = 0;
            is >> tag >> recno;                  // "D" <recno>
            if (new_rows.find(recno) != new_rows.end()) continue;   // TBJ5: done above
            if (checked.count(recno)) continue;             // TBJ6: done below
            if (std::find(unusable.begin(), unusable.end(), recno) != unusable.end()) continue;
            const auto mapped = inserted_row.find(recno);
            if (mapped != inserted_row.end()) recno = mapped->second;
            if (recno == 0 || recno > area.recCount64()) { ++stats.skipped; continue; }
            if (area.gotoRec64(recno) && area.readCurrent() && area.deleteCurrent()) ++stats.applied;
            else { ++stats.skipped; ++stats.again; }
        }
        // Header, C, P, R lines: ignored HERE, and only here. Every one of
        // them was read above -- the header by the version gate, C and P by
        // the marker scan, and ALL of them by the known-record pass -- which
        // is what makes skipping them now safe rather than merely quiet. The
        // difference from the reader this replaced is that "not a redo record"
        // is established before this loop instead of assumed inside it.
    }

    const int skipped_unchecked = stats.skipped;
    if (!checked.empty()) {
        const std::size_t before = unusable.size();
        redo_updates(area, checked, stats, changed, unusable, waiting);
        stats.unusable += static_cast<int>(unusable.size() - before);
    }
    stats.conflicts = static_cast<int>(changed.size());
    const auto name_rows = [](const std::vector<std::uint64_t>& rows) {
        for (std::size_t i = 0; i < rows.size() && i < 10; ++i) std::cout << " " << rows[i];
        std::cout << (rows.size() > 10 ? " ...\n" : "\n");
    };
    if (!changed.empty()) {
        std::cout << "RECOVER: " << changed.size() << " row(s) of an interrupted COMMIT were changed by something"
                     " else since, and keep that change: record";
        name_rows(changed);
    }
    if (stats.unusable > 0) {
        std::cout << "RECOVER: " << stats.unusable << " row(s) of an interrupted COMMIT were NOT WRITTEN: the log"
                     " has a value that is damaged or that this table cannot take";
        if (unusable.empty()) std::cout << " (new rows)\n";
        else { std::cout << ": record"; name_rows(unusable); }
    }

    // THE REPLAYED ROWS ARE IN THE PAGE CACHE, NOT ON THE PLATTER.
    //
    // writeCurrent() ends in io().flush(), which reaches the OS and no further.
    // Removing the log here used to leave a second power cut with neither the
    // rows nor the log -- and this is the CRASH PATH, so a machine that already
    // failed once is exactly where that matters. Idempotent replay is the
    // property that makes recovery safe, and deleting the log before the replay
    // is durable throws it away at the moment it is most needed.
    //
    // THIS COMMENT USED TO DEFER THE FIX because std::fstream does not expose
    // the OS handle portably. True at AIF-023 (2026-07-19); not binding since
    // 2026-08-31, because xbase::durable_sync opens a SECOND HANDLE BY PATH and
    // never asks the fstream for anything. AIF-161 is about how that sentence
    // survived eleven days after it stopped mattering.
    //
    // ON FAILURE, KEEP THE LOG: replay is idempotent, so the cost is one repeat
    // at the next USE. Reported loudly, because a table that will not sync is a
    // fact the operator needs, and std::cout matches the shipped durable_sync
    // warnings in cmd_workspace.cpp.
    {
        std::string sync_err;
        if (!xbase::durable_sync(area.filename(), &sync_err)) {
            std::cout << "RECOVER: warning -- journal replayed but the table was"
                         " not synced to durable media (" << sync_err << "); the"
                         " journal is KEPT and replays again at the next USE\n";
            stats.log_kept = true;
            return true;   // replayed; log deliberately retained
        }
    }

    // OI-044: A SKIPPED RECORD IS A COMMITTED ROW THAT DID NOT LAND, AND THE
    // LOG IS THE ONLY EVIDENCE IT EVER EXISTED.
    //
    // What stood here was `remove_log(path); return true;` with no
    // count of anything. A replay that skipped every record it carried deleted
    // its log and reported success, indistinguishably from one that applied
    // every record -- measured 2026-09-19, one committed row gone in silence.
    //
    // The durable_sync branch immediately above already keeps the log for a
    // LESSER failure and says so in the same breath. This is that rule applied
    // to the larger one. The note over the remove -- "idempotent replay is the
    // property that makes recovery safe" -- is true only while the table has
    // not changed, which is exactly the case a skip reports.
    //
    // KEPT WHILE ANOTHER USE CAN STILL PLACE IT (stats.again). A record for a row
    // this table does not have never will be: replaying that log at every USE
    // only wrote its other records again, over what anybody changed since
    // (Codex, board.worklog #3656). Such a log is set aside instead, below.
    if (stats.again > 0) {
        // What did land, or never will, must not be written again at the next
        // USE over what anybody changes from now on: only these rows wait.
        if (!waiting.empty() && skipped_unchecked == 0) {
            const bool saved = (stats.conflicts == 0 && stats.unusable == 0) ||
                               !(stats.set_aside = set_log_aside(path, /*copy=*/true)).empty();
            std::error_code ec;
            const auto size = std::filesystem::file_size(path, ec);
            bool noted = false;
            if (std::FILE* out = saved && !ec ? std::fopen(path.c_str(), "ab") : nullptr) {
                std::string rec = "W";
                for (const auto rn : waiting) rec += " " + std::to_string(rn);
                rec += "\n";
                noted = std::fwrite(rec.data(), 1, rec.size(), out) == rec.size() && wal_durable_sync(out);
                noted = std::fclose(out) == 0 && noted;
                if (!noted) std::filesystem::resize_file(path, size, ec);   // no half of it
            }
            if (!noted) ++stats.again;   // what landed would be written again
        }
        std::cout << "RECOVER: " << stats.applied << " redo record(s) applied, "
                  << stats.skipped << " NOT PLACED -- " << path << "\n"
                     "  A skipped record is a COMMITTED row that did not land.\n"
                     "  THE LOG IS KEPT so the rows are not lost with it. A replay\n"
                     "  could not read or write a row, or somebody holds it. Until a later\n"
                     "  USE has placed it, nobody can write to this table.\n";
        stats.log_kept = true;
        return true;
    }

    if (stats.skipped > 0)
        std::cout << "RECOVER: " << stats.applied << " redo record(s) applied, " << stats.skipped
                  << " NOT PLACED: this table has no such row.\n";
    if (stats.conflicts > 0 || stats.unusable > 0 || stats.skipped > 0) {
        stats.set_aside = set_log_aside(path);
        if (stats.set_aside.empty()) {
            std::cout << "  The log could not be renamed and is kept: " << path << "\n";
            stats.log_kept = true;
        } else {
            std::cout << "  What the COMMIT would have written is kept in " << stats.set_aside << "\n";
        }
        return true;
    }

    remove_log(path);
    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// History Mode Control
// ─────────────────────────────────────────────────────────────────────────────

bool is_history_enabled(int area0) {
    return in_range(area0) && state_store()[area0].tb.history_enabled;
}

void set_history_enabled(int area0, bool value) {
    if (!in_range(area0)) return;
    auto& tb = state_store()[area0].tb;
    tb.history_enabled = value;
    tb.history_for_savepoints = false;   // asked for: it no longer ends with the savepoints
}

// ─────────────────────────────────────────────────────────────────────────────
// Table Buffer Access
// ─────────────────────────────────────────────────────────────────────────────

RowLocks& row_locks(int area0) { return state_store()[area0].row_locks; }

TableBuffer& get_tb(int area0) {
    if (!in_range(area0)) throw std::out_of_range("Invalid area index");
    return state_store()[area0].tb;
}

const TableBuffer& get_tb_const(int area0) {
    if (!in_range(area0)) throw std::out_of_range("Invalid area index");
    return state_store()[area0].tb;
}

// The staged-insert buffer key. See the header for why this is a function and
// not two copies of four lines.
//
// OUT-OF-RANGE RETURNS rec_count + 1 RATHER THAN THROWING. A caller with no
// buffer has no staged inserts to skip past, so the physical answer IS the
// right answer, and the alternative would put a throw in the path of a verb
// that is about to decide it is not buffering at all.
std::uint64_t next_insert_key(int area0, std::uint64_t rec_count) {
    std::uint64_t key = rec_count + 1;
    if (!in_range(area0)) return key;
    const auto& changes = state_store()[area0].tb.changes;
    for (auto it = changes.rbegin(); it != changes.rend(); ++it) {
        if (it->second.dirty_flags & CHANGE_INSERT) {
            // first + 1, NOT ++key: the keys already staged need not be
            // contiguous with each other or with the file, and stepping by one
            // per entry would collide the moment they are not. The map is in
            // key order, so the last one is the highest.
            return std::max(key, it->first + 1);
        }
    }
    return key;
}

bool stage_new_row(int area0, std::uint64_t key,
                   const std::vector<std::pair<int, std::string>>& writes,
                   std::string& err) {
    if (!in_range(area0)) { err = "invalid area"; return false; }
    for (const auto& w : writes) {
        if (w.first < 1 || (w.first - 1) / 64 >= kWords) {
            err = "field index out of range";
            return false;
        }
    }
    auto& tb = get_tb(area0);
    const auto stage = [&](int field1, const std::string& value) {
        std::uint64_t bits[kWords]{};
        if (field1 > 0) bits[(field1 - 1) / 64] |= std::uint64_t{1} << ((field1 - 1) % 64);
        const auto priority = tb.add_change(key, CHANGE_INSERT, bits, field1, value);
        if (priority == 0) { err = TableBuffer::full_message(); return false; }
        // Write-ahead redo: the exact edit with the priority add_change gave it.
        if (is_persistent_enabled(area0)) {
            ChangeEntry je;
            je.recno = key;
            je.dirty_flags = CHANGE_INSERT;
            je.priority = priority;
            if (field1 > 0) je.new_values[field1] = value;
            if (!journal_note_change(area0, je)) {
                err = "write-ahead journal refused a change";
                return false;
            }
        }
        if (field1 > 0) mark_stale_field(area0, field1);
        return true;
    };
    // A row with no fields still has to exist.
    if (writes.empty() && !stage(0, std::string{})) return false;
    for (const auto& w : writes)
        if (!stage(w.first, w.second)) return false;
    if (writes.empty()) set_stale(area0, true);
    if (!is_dirty(area0)) set_dirty(area0, true);
    return true;
}

bool holds_new_row(int area0, std::uint64_t key) {
    if (!in_range(area0) || key == 0) return false;
    const auto range = get_tb_const(area0).changes.equal_range(key);
    return std::any_of(range.first, range.second, [](const auto& e) {
        return (e.second.dirty_flags & CHANGE_INSERT) != 0;
    });
}

bool goto_new_row(xbase::DbArea& area, int area0, std::uint64_t key) {
    if (!holds_new_row(area0, key)) return false;
    area.forgetNewRow();
    if (!area.gotoNewRow(key)) return false;
    ChangeEntry row;
    if (get_tb_const(area0).fold_record(key, row))
        for (const auto& [field1, value] : row.new_values)
            (void)area.setNewRowField(field1, value, row.is_null(field1));
    return true;
}

bool may_stage_current(const xbase::DbArea& area, int area0, std::string* err) {
    const std::uint64_t recno = area.recno64();
    const bool staged = holds_new_row(area0, recno);
    if (area.onNewRow() == staged) return true;
    if (err) {
        *err = staged
            ? "record " + std::to_string(recno) + " was added to the file after a waiting"
              " new row took the same number; COMMIT or ROLLBACK first"
            : std::string("no current record");
    }
    return false;
}

struct WaitingValuesShown::Saved {
    xbase::DbArea&             area;
    xbase::DbArea::RecordImage image;
};

WaitingValuesShown::WaitingValuesShown(xbase::DbArea& area, int area0) {
    ChangeEntry row;
    if (!is_enabled(area0) || area.onNewRow() ||
        !get_tb_const(area0).fold_record(area.recno64(), row)) return;
    saved_ = std::make_unique<Saved>(Saved{area, area.recordImage()});
    for (const auto& [field1, value] : row.new_values)
        (void)apply_staged_field(area, field1, value, row.is_null(field1));
    area.stagedToBytes();
}

WaitingValuesShown::~WaitingValuesShown() {
    if (saved_) saved_->area.restoreRecordImage(std::move(saved_->image));
}

void note_new_row_field(xbase::DbArea& area, int field1, const std::string& stored,
                        bool make_null) {
    if (area.onNewRow()) (void)area.setNewRowField(field1, stored, make_null);
}

void settle_new_row(xbase::DbArea& area, int area0) {
    if (area.newRowKey() != 0 && !holds_new_row(area0, area.newRowKey())) area.forgetNewRow();
}

// ─────────────────────────────────────────────────────────────────────────────
// TableBuffer Implementation
// ─────────────────────────────────────────────────────────────────────────────

// Stage one field into an entry: the value, or (make_null) "" plus membership
// of null_fields. A value write for the field ends any NULL staged before it.
static void stage_field(ChangeEntry& entry, int field1, const std::string& value,
                        bool make_null) {
    entry.new_values[field1] = make_null ? std::string{} : value;
    if (make_null) entry.null_fields.insert(field1);
    else           entry.null_fields.erase(field1);
}

bool apply_staged_field(xbase::DbArea& area, int field1,
                        const std::string& value, bool make_null) {
    bool nullable = false;
    try { nullable = area.fieldIsNullable(field1); } catch (...) { nullable = false; }
    if (make_null) {
        if (!nullable) return false;
        return area.setFieldNull(field1, true);
    }
    if (nullable) area.setFieldNull(field1, false);
    return area.set(field1, value);
}

std::uint64_t TableBuffer::add_change(std::uint64_t recno, std::uint64_t flags,
                                      const std::uint64_t* source_field_bits,
                                      int field1, const std::string& new_value,
                                      bool make_null, bool capacity_prechecked) {
    // CAPACITY COUNTS RECORDS, NOT WRITES (WM-4a, AIF-177). A write to a record
    // the buffer already holds consumes no capacity, in either mode: in
    // snapshot mode it merges into that record's entry, and in history mode it
    // appends a further entry for the same record. Counting entries instead
    // meant history mode refused the 10001st REPLACE of ONE record. The
    // distinct-record count is only taken when the entry count is already at
    // the limit, so the common path stays O(log n).
    // capacity_prechecked: the caller proved the whole batch fits (see the
    // header); re-counting records here per call made a large batch O(n^2).
    const bool known_record = changes.find(recno) != changes.end();
    if (!capacity_prechecked && !known_record && changes.size() >= kMaxChanges) {
        // Refused: the caller reports it (see full_message()). This used to
        // print a warning here and return 0, and three callers ignored the 0,
        // so REPLACE printed success for a change it had dropped: a
        // 100,000-row REPLACE loop under TABLE ON committed 10,000 rows
        // (measured on Grimwood 2026-12-17 PT).
        if (record_count() >= kMaxChanges) return 0;
    }

    // THE WRITE SEQUENCE DOES NOT WRAP (WM-4a, AIF-177). It used to run 1..255
    // and start again at 1, so the 256th write to a record ranked BELOW the
    // first and COMMIT's highest-wins fold kept a stale value: 300 REPLACEs
    // under TABLE BUFFER HISTORY ON committed 255 (measured, OW13). A 64-bit
    // count reaches its end after 1.8e19 writes. 0 stays reserved for "unset".
    auto next_prio = [&]() -> std::uint64_t {
        if (next_priority == 0) next_priority = 1;
        return next_priority++;
    };

    // Non-history mode: keep exactly ONE merged snapshot per recno.
    if (!history_enabled) {
        auto range = changes.equal_range(recno);

        if (range.first == range.second) {
            ChangeEntry entry;
            entry.recno       = recno;
            entry.dirty_flags = flags;
            entry.priority    = 1;

            if (source_field_bits) {
                std::memcpy(entry.field_bits, source_field_bits, sizeof(entry.field_bits));
            }

            if (field1 > 0) {
                stage_field(entry, field1, new_value, make_null);
            }

            changes.emplace(recno, std::move(entry));
            return 1;   // non-history entries always carry priority 1
        }

        // Several entries wait here when history was just turned off: merge them
        // oldest to newest first, and only then put this write on top. (Until
        // 2026-12-29 the older values were merged over the new one, and won.)
        auto only = range.first;
        if (std::next(range.first) != range.second) {
            ChangeEntry merged;
            (void)fold_record(recno, merged);
            only->second = std::move(merged);
            changes.erase(std::next(only), range.second);
        }

        only->second.dirty_flags |= flags;
        if (source_field_bits) {
            for (int i = 0; i < kWords; ++i) only->second.field_bits[i] |= source_field_bits[i];
        }
        if (field1 > 0) stage_field(only->second, field1, new_value, make_null);
        only->second.priority = 1;
        return 1;
    }

    // History mode: append an entry per write; reads pick highest priority per field.
    ChangeEntry entry;
    entry.recno       = recno;
    entry.dirty_flags = flags;
    entry.priority    = next_prio();

    if (source_field_bits) {
        std::memcpy(entry.field_bits, source_field_bits, sizeof(entry.field_bits));
    }

    if (field1 > 0) {
        stage_field(entry, field1, new_value, make_null);
    }

    const std::uint64_t assigned = entry.priority;   // capture before the move
    changes.emplace(recno, std::move(entry));
    return assigned;                        // history: the per-write priority
}

std::size_t TableBuffer::record_count() const {
    std::size_t records = 0;
    for (auto it = changes.begin(); it != changes.end(); it = changes.upper_bound(it->first)) {
        ++records;
    }
    return records;
}

bool TableBuffer::fold_record(std::uint64_t recno, ChangeEntry& out) const {
    const auto range = changes.equal_range(recno);
    if (range.first == range.second) return false;
    std::vector<const ChangeEntry*> entries;
    for (auto it = range.first; it != range.second; ++it) entries.push_back(&it->second);
    std::stable_sort(entries.begin(), entries.end(),
                     [](const ChangeEntry* a, const ChangeEntry* b) {
                         return a->priority < b->priority;
                     });
    out = ChangeEntry{};
    out.recno = recno;
    for (const ChangeEntry* e : entries) {
        out.dirty_flags |= e->dirty_flags;
        out.priority = std::max(out.priority, e->priority);
        for (int i = 0; i < kWords; ++i) out.field_bits[i] |= e->field_bits[i];
        for (const auto& kv : e->new_values) {
            out.new_values[kv.first] = kv.second;
            if (e->is_null(kv.first)) out.null_fields.insert(kv.first);
            else                      out.null_fields.erase(kv.first);
        }
    }
    return true;
}

std::size_t TableBuffer::drop_from(std::uint64_t mark) {
    std::size_t dropped = 0;
    for (auto it = changes.begin(); it != changes.end(); ) {
        if (it->second.priority >= mark) { it = changes.erase(it); ++dropped; }
        else ++it;
    }
    return dropped;
}


void test_add_change(int area0, std::uint64_t recno, std::uint64_t flags,
                     int field1, const std::string& new_value) {
    if (!in_range(area0)) {
        std::cout << "Invalid area index.\n";
        return;
    }

    auto& tb = get_tb(area0);

    std::uint64_t* field_ptr = nullptr;
    std::uint64_t temp_bits[kWords]{};

    if (field1 > 0 && field1 <= kMaxFields) {
        const int idx0 = field1 - 1;
        const int word = idx0 / 64;
        const int bit  = idx0 % 64;
        temp_bits[word] = (std::uint64_t{1} << bit);
        field_ptr = temp_bits;
    }

    std::cout << "test_add_change: area=" << area0
              << " recno=" << recno
              << " field=" << field1
              << " value=\"" << new_value << "\"\n";

    tb.add_change(recno, flags, field_ptr, field1, new_value);

    std::cout << " → Change added (history " << (tb.history_enabled ? "ON" : "OFF") << ")\n";
}

} // namespace dottalk::table
