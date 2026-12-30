// @dottalk.file v1
// subsystem: cli
// layer: implementation
// owns: the key indexes behind multi-field keys (DQ-0149 K2) and the KEYS command
// project: project.x64base.runtime
// lane: composite-keys
// owner: member.derald
// status: experimental

// key_index.cpp -- see include/cli/key_index.hpp for the contract.

#include "cli/key_index.hpp"
#include "cli/autoinc_catalog.hpp"
#include "cli/foreign_keys.hpp"
#include "cli/field_store_validation.hpp"
#include "cli/rule_catalog.hpp"
#include "cli/unique_registry.hpp"
#include "cli/row_key_plan.hpp"
#include "common/path_resolver.hpp"
#include "xindex/lmdb_key.hpp"

// The key index lives in LMDB where the build has it. A build with the index
// layer but no LMDB (DOTTALK_INDEX_MODE=LEGACY, the nolmdb ODBC driver) or no
// index layer at all reads the table instead (DQ-0149 K4).
#if DOTTALK_HAS_XINDEX && DOTTALK_WITH_INDEX
#define KEYIDX_LMDB 1
#include "xindex/lmdb_backend.hpp"
#include "xindex/lmdb_map_growth.hpp"
#include <lmdb.h>
#else
#define KEYIDX_LMDB 0
#endif

#include <algorithm>
#include <cstdlib>
#include <cctype>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <sstream>

namespace fs = std::filesystem;
namespace rules = dottalk::constraints::rules;

namespace dottalk::keys {

namespace {

// Every program that checks keys on a write also numbers a classic table's
// rows; this file is the one they all link.
const bool g_autoinc_reader = install_autoinc_counter();


std::string up(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(std::string s)
{
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return {};
    return s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
}

// 1-based field numbers of the key's parts, or empty when a part is missing.
std::vector<int> part_fields(const xbase::DbArea& A, const KeyDef& k)
{
    std::vector<int> out;
    const auto& f = A.fields();
    for (const auto& name : k.fields) {
        int at = 0;
        for (std::size_t i = 0; i < f.size(); ++i) {
            if (up(f[i].name) == name) { at = static_cast<int>(i) + 1; break; }
        }
        if (!at) return {};
        out.push_back(at);
    }
    return out;
}

// One part's bytes: the LMDB base key for its type, except that character
// text keeps its case. A key compares exactly, as SQL does; folding case is
// a calculated field's job (UPPER(EMAIL) as a stored generated field), not
// the key's. Every part is fixed-length for its field, so the parts laid end
// to end cannot run into each other.
void append_part_text(const xbase::DbArea& A, int f1, const std::string& raw, std::vector<std::uint8_t>& out)
{
    const auto& fd = A.fields()[static_cast<std::size_t>(f1 - 1)];
    const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(fd.type)));
    if (t == 'C' || t == 'V') {
        std::string s = raw;
        const std::size_t len = static_cast<std::size_t>(fd.length);
        if (s.size() > len) s.resize(len);
        if (s.size() < len) s.append(len - s.size(), ' ');
        out.insert(out.end(), s.begin(), s.end());
        return;
    }
    const auto b = xindex::lmdbkey::base_key(t, static_cast<std::size_t>(fd.length), raw);
    out.insert(out.end(), b.begin(), b.end());
}

// One part of a row as a write would leave it: false = NULL.
bool part_text(const xbase::DbArea& A, int f1, const RowValues& row, std::string& out)
{
    if (row.nulls.count(f1)) return false;
    const auto it = row.values.find(f1);
    if (it != row.values.end()) { out = it->second; return true; }
    if (!row.from_current) { out.clear(); return true; }
    if (A.fieldIsNullable(f1) && A.fieldIsNull(f1)) return false;
    out = A.get(f1);
    return true;
}

std::uint64_t file_size_or_zero(const fs::path& p)
{
    std::error_code ec;
    const auto n = fs::file_size(p, ec);
    return ec ? 0 : static_cast<std::uint64_t>(n);
}

// What the index was built from: the table's record count, size and change
// time. Any write changes at least one of them.
std::string fingerprint(const xbase::DbArea& A)
{
    const fs::path p(A.filename());
    std::error_code ec;
    const auto t = fs::last_write_time(p, ec);
    std::ostringstream o;
    o << "rows=" << A.recCount64() << " bytes=" << file_size_or_zero(p)
      << " time=" << (ec ? 0 : static_cast<long long>(t.time_since_epoch().count()));
    return o.str();
}

std::string stamp_line(const KeyDef& k, const xbase::DbArea& A)
{
    std::string parts;
    for (const auto& f : k.fields) parts += (parts.empty() ? "" : ",") + f;
    return "key=" + k.name + " parts=" + parts + " " + fingerprint(A);
}

#if KEYIDX_LMDB
// How many entries the index file holds. False when there is no file, or an
// empty one: opening it to write would make a new, empty index in its place.
bool stored_entries(const fs::path& dir, std::uint64_t& n)
{
    if (file_size_or_zero(dir / "data.mdb") == 0) return false;
    MDB_env* env = nullptr;
    if (mdb_env_create(&env) != MDB_SUCCESS || !env) return false;
    MDB_stat st{};
    const bool ok = mdb_env_open(env, dir.string().c_str(), MDB_RDONLY | MDB_NOTLS, 0664) == MDB_SUCCESS &&
                    mdb_env_stat(env, &st) == MDB_SUCCESS;
    mdb_env_close(env);
    n = static_cast<std::uint64_t>(st.ms_entries);
    return ok;
}

bool write_stamp(const fs::path& dir, const KeyDef& k, const xbase::DbArea& A, std::uint64_t entries)
{
    std::ofstream st(dir / "stamp.txt", std::ios::trunc);
    st << stamp_line(k, A) << "\nentries=" << entries << "\n";
    st.close();
    return static_cast<bool>(st);
}

// The stamp speaks for the index only while the index is there and holds what
// the stamp says. A cleaner that took data.mdb and left stamp.txt made every
// key look free (2026-12-27). A stamp from before the second line counts when
// the index holds every row of the table; otherwise it is built once more.
bool stamp_matches(const fs::path& dir, const KeyDef& k, const xbase::DbArea& A)
{
    std::ifstream in(dir / "stamp.txt");
    std::string line, second;
    if (!in || !std::getline(in, line)) return false;
    if (trim(line) != stamp_line(k, A)) return false;
    std::getline(in, second);
    second = trim(second);
    if (second.empty()) second = "entries=" + std::to_string(A.recCount64());
    std::uint64_t held = 0;
    return stored_entries(dir, held) && second == "entries=" + std::to_string(held);
}
#endif

void group_duplicates(std::map<std::vector<std::uint8_t>, std::vector<std::uint64_t>>& seen,
                      const std::map<std::vector<std::uint8_t>, std::string>& text,
                      KeyReport& rep)
{
    for (auto& [bytes, recs] : seen) {
        if (recs.size() < 2) continue;
        std::sort(recs.begin(), recs.end());
        DuplicateGroup g;
        auto it = text.find(bytes);
        g.value = it == text.end() ? std::string() : it->second;
        g.recnos = recs;
        rep.duplicates.push_back(std::move(g));
    }
}

// Read every row (deleted ones included) and group by key in memory.
[[maybe_unused]] bool scan_table(xbase::DbArea& A, const KeyDef& k, KeyReport& rep, std::string& err)
{
    if (part_fields(A, k).empty()) { err = "key " + k.name + " names a field the table does not have"; return false; }
    std::map<std::vector<std::uint8_t>, std::vector<std::uint64_t>> seen;
    std::map<std::vector<std::uint8_t>, std::string> text;
    const std::uint64_t n = A.recCount64();
    for (std::uint64_t r = 1; r <= n; ++r) {
        if (!A.gotoRec64(r) || !A.readCurrent()) continue;
        std::vector<std::uint8_t> key;
        if (!record_key(A, k, key)) { ++rep.null_rows; continue; }
        ++rep.rows;
        auto& v = seen[key];
        if (v.empty()) text[key] = record_key_text(A, k);
        v.push_back(r);
    }
    group_duplicates(seen, text, rep);
    rep.source = "table scan";
    return true;
}

} // namespace

std::vector<KeyDef> table_keys(const xbase::DbArea& A, bool include_single_pk)
{
    std::vector<KeyDef> out;
    if (!A.isOpen()) return out;
    const auto pk = A.primaryKeyFields();
    if (pk.size() >= 2 || (include_single_pk && pk.size() == 1)) {
        KeyDef k;
        k.table = rules::table_name_for_area(A);
        k.name = "PK_" + k.table;
        k.kind = "PRIMARY";
        k.nulls_distinct = false;
        for (int f1 : pk) k.fields.push_back(up(A.fields()[static_cast<std::size_t>(f1 - 1)].name));
        out.push_back(std::move(k));
    }
    for (auto& k : keys_for_area(A)) out.push_back(std::move(k));
    return out;
}

bool record_key(const xbase::DbArea& A, const KeyDef& k, std::vector<std::uint8_t>& out)
{
    return row_key(A, k, RowValues{}, out);
}

bool row_key(const xbase::DbArea& A, const KeyDef& k, const RowValues& row,
             std::vector<std::uint8_t>& out)
{
    out.clear();
    const auto parts = part_fields(A, k);
    if (parts.empty()) return false;
    for (int f1 : parts) {
        std::string text;
        if (!part_text(A, f1, row, text)) return false;   // NULL part
        append_part_text(A, f1, text, out);
    }
    return true;
}

std::string row_key_text(const xbase::DbArea& A, const KeyDef& k, const RowValues& row)
{
    std::string out;
    for (int f1 : part_fields(A, k)) {
        std::string text;
        if (!part_text(A, f1, row, text)) text = ".NULL.";
        text = trim(text);
        if (text.empty()) text = "(blank)";  // a blank part is a value; name it
        out += (out.empty() ? "" : ", ") + text;
    }
    return out;
}

std::string record_key_text(const xbase::DbArea& A, const KeyDef& k)
{
    std::string s;
    for (int f1 : part_fields(A, k)) s += (s.empty() ? "" : ", ") + trim(A.get(f1));
    return s;
}

fs::path index_root_for_dbf(const fs::path& dbf_path)
{
    return dottalk::paths::resolve_lmdb_root() / (dbf_path.stem().string() + ".kix");
}

fs::path index_dir(const xbase::DbArea& A, const KeyDef& k)
{
    return index_root_for_dbf(fs::path(A.filename())) / k.name;
}

#if KEYIDX_LMDB
namespace {

// Every row of a key index in ONE write transaction (DQ-0149 K4, 2026-12-23 PT).
// LmdbBackend::upsert commits a transaction per call, which made the first
// check on a 1M-row table take 154 s (cloud Linux). The env is LmdbBackend's
// own layout: the unnamed database, MDB_DUPSORT | MDB_DUPFIXED, the record
// number as lmdbkey::encode_recno's 8 bytes. The map is sized for the rows
// first, and grows (OI-076) if that was not enough.
bool bulk_put(const fs::path& dir, const std::map<std::vector<std::uint8_t>, std::vector<std::uint64_t>>& rows,
              std::string& err)
{
    MDB_env* env = nullptr;
    if (mdb_env_create(&env) != MDB_SUCCESS || !env) { err = "cannot create an LMDB env for " + dir.string(); return false; }
    struct EnvGuard { MDB_env* e; ~EnvGuard() { if (e) mdb_env_close(e); } } guard{env};
    (void)mdb_env_set_mapsize(env, 0);
    (void)mdb_env_set_maxdbs(env, 128);
    if (mdb_env_open(env, dir.string().c_str(), MDB_NOTLS, 0664) != MDB_SUCCESS) {
        err = "cannot open the key index at " + dir.string();
        return false;
    }
    std::uint64_t want = 1024ull * 1024ull;
    for (const auto& [key, recs] : rows) want += (key.size() + xindex::lmdbkey::kRecnoLen + 32u) * 2u * recs.size();
    MDB_envinfo info{};
    if (mdb_env_info(env, &info) == MDB_SUCCESS && static_cast<std::uint64_t>(info.me_mapsize) < want)
        (void)mdb_env_set_mapsize(env, static_cast<size_t>(want));
    for (int attempt = 0; attempt < 8; ++attempt) {
        MDB_txn* txn = nullptr;
        if (xindex::lmdb_begin_txn(env, 0, &txn) != MDB_SUCCESS || !txn) { err = "cannot begin a write on " + dir.string(); return false; }
        MDB_dbi dbi = 0;
        int rc = mdb_dbi_open(txn, nullptr, MDB_CREATE | MDB_DUPSORT | MDB_DUPFIXED, &dbi);
        unsigned char rb[xindex::lmdbkey::kRecnoLen];
        for (auto it = rows.begin(); rc == MDB_SUCCESS && it != rows.end(); ++it) {
            for (const auto r : it->second) {
                xindex::lmdbkey::encode_recno(r, rb);
                MDB_val k{it->first.size(), const_cast<std::uint8_t*>(it->first.data())};
                MDB_val v{sizeof rb, rb};
                rc = mdb_put(txn, dbi, &k, &v, 0);
                if (rc != MDB_SUCCESS) break;
            }
        }
        if (rc == MDB_SUCCESS) rc = mdb_txn_commit(txn);
        else mdb_txn_abort(txn);
        if (rc == MDB_SUCCESS) return true;
        if (rc != MDB_MAP_FULL || !xindex::lmdb_grow_map(env, "key index build", dir.string())) {
            err = std::string("key index build failed: ") + mdb_strerror(rc);
            return false;
        }
    }
    err = "key index build failed: the map kept filling";
    return false;
}

} // namespace
#endif

bool build_index(xbase::DbArea& A, const KeyDef& k, KeyReport& rep, std::string& err)
{
    rep = KeyReport{};
    rep.key = k;
#if KEYIDX_LMDB
    if (part_fields(A, k).empty()) { err = "key " + k.name + " names a field the table does not have"; return false; }
    const fs::path dir = index_dir(A, k);
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) { err = "cannot create " + dir.string() + ": " + ec.message(); return false; }
    fs::remove(dir / "stamp.txt", ec);

    const std::uint64_t keep = A.recno64();
    std::map<std::vector<std::uint8_t>, std::vector<std::uint64_t>> seen;
    std::map<std::vector<std::uint8_t>, std::string> text;
    try {
        {
            // The backend empties the env (and owns its layout); the rows go
            // in below in one write transaction (bulk_put).
            xindex::LmdbBackend be;
            if (!be.open(dir.string())) { err = "cannot open the key index at " + dir.string(); return false; }
            be.rebuild();
            be.close();
        }
        const std::uint64_t n = A.recCount64();
        for (std::uint64_t r = 1; r <= n; ++r) {
            if (!A.gotoRec64(r) || !A.readCurrent()) continue;
            std::vector<std::uint8_t> key;
            if (!record_key(A, k, key)) { ++rep.null_rows; continue; }
            ++rep.rows;
            auto& v = seen[key];
            if (v.empty()) text[key] = record_key_text(A, k);
            v.push_back(r);
        }
        if (!bulk_put(dir, seen, err)) {
            if (keep) { A.gotoRec64(keep); A.readCurrent(); }
            return false;
        }
    } catch (const std::exception& e) {
        err = std::string("key index build failed: ") + e.what();
        if (keep) { A.gotoRec64(keep); A.readCurrent(); }
        return false;
    }
    if (keep) { A.gotoRec64(keep); A.readCurrent(); }
    group_duplicates(seen, text, rep);
    if (!write_stamp(dir, k, A, rep.rows)) { err = "cannot write " + (dir / "stamp.txt").string(); return false; }
    rep.source = "key index";
    rep.rebuilt = true;
    return true;
#else
    (void)A;
    err = "no LMDB in this build; KEYS CHECK reads the table instead";
    return false;
#endif
}

bool check_key(xbase::DbArea& A, const KeyDef& k, KeyReport& rep, std::string& err)
{
    rep = KeyReport{};
    rep.key = k;
#if KEYIDX_LMDB
    const fs::path dir = index_dir(A, k);
    if (!stamp_matches(dir, k, A)) {
        // Missing or stale (the table changed since the build): rebuild; the
        // build's own pass reports the duplicates.
        return build_index(A, k, rep, err);
    }
    const std::uint64_t keep = A.recno64();
    try {
        xindex::LmdbBackend be;
        if (!be.open(dir.string())) { err = "cannot open the key index at " + dir.string(); return false; }
        const std::vector<std::uint8_t> low(1, 0x00);   // MDB_SET_RANGE refuses an empty key
        const std::vector<std::uint8_t> high(1024, 0xFF);
        auto cur = be.scan(low, high);
        xindex::Key key, prev;
        xindex::RecNo rec = 0;
        std::vector<std::uint64_t> group;
        auto flush = [&]() {
            if (group.size() >= 2) {
                DuplicateGroup g;
                g.recnos = group;
                std::sort(g.recnos.begin(), g.recnos.end());
                if (A.gotoRec64(g.recnos.front()) && A.readCurrent()) g.value = record_key_text(A, k);
                rep.duplicates.push_back(std::move(g));
            }
            group.clear();
        };
        for (bool ok = cur && cur->first(key, rec); ok; ok = cur->next(key, rec)) {
            ++rep.rows;
            if (!group.empty() && key != prev) flush();
            group.push_back(rec);
            prev = key;
        }
        flush();
        cur.reset();
        be.close();
    } catch (const std::exception& e) {
        err = std::string("key index read failed: ") + e.what();
        if (keep) { A.gotoRec64(keep); A.readCurrent(); }
        return false;
    }
    if (keep) { A.gotoRec64(keep); A.readCurrent(); }
    // Rows left out for a NULL part are not in the index; count them so the
    // report adds up to the table.
    {
        const std::uint64_t n = A.recCount64();
        rep.null_rows = n >= rep.rows ? n - rep.rows : 0;
    }
    rep.source = "key index";
    return true;
#else
    const std::uint64_t keep = A.recno64();
    const bool ok = scan_table(A, k, rep, err);
    if (keep) { A.gotoRec64(keep); A.readCurrent(); }
    return ok;
#endif
}

// ---------------------------------------------------------------------------
// K3: refusing a write that would repeat a key.

bool key_check_enabled()
{
    const char* v = std::getenv("DOTTALK_KEY_CHECK");
    return !(v && std::string(v) == "0");
}

std::vector<KeyDef> write_keys(xbase::DbArea& A)
{
    std::vector<KeyDef> out = table_keys(A);
    if (!A.isOpen()) return out;
    const std::string prim = up(unique_reg::primary_field(A));
    std::string single_pk;
    {
        const auto pk = A.primaryKeyFields();
        if (pk.size() == 1) single_pk = up(A.fields()[static_cast<std::size_t>(pk[0] - 1)].name);
    }
    for (const auto& f : unique_reg::list_unique_fields(A)) {
        const std::string F = up(f);
        if (F == prim || F == single_pk) continue;   // the AIF-156 gate owns it
        bool dup = false;
        for (const auto& k : out) if (k.fields.size() == 1 && k.fields[0] == F) dup = true;
        if (dup) continue;
        KeyDef k;
        k.table = rules::table_name_for_area(A);
        k.name = "F_" + F;
        k.kind = "UNIQUE";
        k.fields = {F};
        k.origin = "SET UNIQUE FIELD";
        out.push_back(std::move(k));
    }
    return out;
}

std::string KeyRefusal::message() const
{
    if (!reason.empty()) return reason;
    std::string m = "23000: the write would repeat " + key_label + " = " + value;
    if (other_recno) m += ", already held by record " + std::to_string(other_recno);
    else m += ", repeated within this write";
    return m + "; nothing was written";
}

namespace {

std::string key_label(const KeyDef& k)
{
    if (k.origin == "SET UNIQUE FIELD") return "unique field " + k.fields[0];
    std::string kind = k.kind == "PRIMARY" ? "primary key " : "unique key ";
    return kind + k.name + " (" + join_fields(k) + ")";
}

bool touches(const xbase::DbArea& A, const KeyDef& k, const RowValues& row)
{
    for (int f1 : part_fields(A, k))
        if (row.values.count(f1) || row.nulls.count(f1)) return true;
    return false;
}

void restore_cursor(xbase::DbArea& A, std::uint64_t keep)
{
    if (keep && keep <= A.recCount64()) { A.gotoRec64(keep); A.readCurrent(); }
}

#if !KEYIDX_LMDB
// A build without LMDB has no key index on disk. Reading the whole table on
// every write would make each write cost a table scan, so the holders of each
// key are kept in memory per table and key, with the table's fingerprint
// (rows, bytes, write time) when they were read. A write that passes the check
// moves its keys in the copy and stamps it again (index_after_write); any
// other change to the table changes the fingerprint and the next write reads
// the table again. One copy per process, shared by its connections.
struct ScanCacheEntry {
    std::string stamp;
    std::map<std::vector<std::uint8_t>, std::vector<std::uint64_t>> holders;
};
std::map<std::string, ScanCacheEntry>& scan_cache()
{
    static std::map<std::string, ScanCacheEntry> c;
    return c;
}
std::mutex& scan_cache_mutex()
{
    static std::mutex m;
    return m;
}
std::string scan_cache_id(const xbase::DbArea& A, const KeyDef& k)
{
    return index_dir(A, k).string();
}
#endif

// Who holds `key` now, from the index (fresh, or rebuilt first) or a scan.
struct Holders {
    bool fresh_index = false;   // the index matched its stamp (or was rebuilt)
    bool scanned = false;       // no-LMDB build: the holders are scan_cache()[cache_id]
    std::string cache_id;
};

bool prepare_holders(xbase::DbArea& A, const KeyDef& k, Holders& h, std::string& err)
{
#if KEYIDX_LMDB
    const fs::path dir = index_dir(A, k);
    if (!stamp_matches(dir, k, A)) {
        KeyReport rep;
        if (!build_index(A, k, rep, err)) return false;
    }
    h.fresh_index = true;
    return true;
#else
    (void)err;
    // No LMDB: the holders come from a read of the table, kept for the next
    // write while the table's fingerprint is unchanged (scan_cache above).
    // holders_of reads the kept copy in place, so a write costs a lookup.
    const std::string id = scan_cache_id(A, k);
    const std::string stamp = stamp_line(k, A);
    h.cache_id = id;
    h.scanned = true;
    h.fresh_index = true;
    {
        std::lock_guard<std::mutex> lock(scan_cache_mutex());
        auto it = scan_cache().find(id);
        if (it != scan_cache().end() && it->second.stamp == stamp) return true;
    }
    std::map<std::vector<std::uint8_t>, std::vector<std::uint64_t>> held;
    const std::uint64_t keep = A.recno64();
    const std::uint64_t n = A.recCount64();
    for (std::uint64_t r = 1; r <= n; ++r) {
        if (!A.gotoRec64(r) || !A.readCurrent()) continue;
        std::vector<std::uint8_t> key;
        if (row_key(A, k, RowValues{}, key)) held[key].push_back(r);
    }
    if (keep) { A.gotoRec64(keep); A.readCurrent(); }
    std::lock_guard<std::mutex> lock(scan_cache_mutex());
    scan_cache()[id] = ScanCacheEntry{stamp, std::move(held)};
    return true;
#endif
}

bool holders_of(xbase::DbArea& A, const KeyDef& k, Holders& h, const std::vector<std::uint8_t>& key,
                std::vector<std::uint64_t>& recs, std::string& err)
{
    recs.clear();
#if !KEYIDX_LMDB
    if (h.scanned) {
        std::lock_guard<std::mutex> lock(scan_cache_mutex());
        auto c = scan_cache().find(h.cache_id);
        if (c == scan_cache().end()) return true;
        auto it = c->second.holders.find(key);
        if (it != c->second.holders.end()) recs = it->second;
        return true;
    }
#endif
#if KEYIDX_LMDB
    try {
        xindex::LmdbBackend be;
        const fs::path dir = index_dir(A, k);
        if (!be.open(dir.string())) { err = "cannot open the key index at " + dir.string(); return false; }
        auto cur = be.seek(key);
        xindex::Key got;
        xindex::RecNo rec = 0;
        for (bool ok = cur && cur->first(got, rec); ok && got == key; ok = cur->next(got, rec))
            recs.push_back(rec);
        cur.reset();
        be.close();
    } catch (const std::exception& e) {
        err = std::string("key index read failed: ") + e.what();
        return false;
    }
    return true;
#else
    (void)A; (void)k; (void)err;
    return true;
#endif
}

} // namespace

RowValues user_row(const xbase::DbArea& A, const std::vector<std::pair<int, std::string>>& writes)
{
    RowValues row;
    for (const auto& [f1, v] : writes) {
        std::string stored = v;
        std::string err;
        if (!dottalk::fieldstore::validate_and_normalize(A, f1, stored, err, nullptr)) stored = v;
        row.values[f1] = stored;
    }
    return row;
}

void mark_minted(xbase::DbArea& A, RowValues& row)
{
    const std::vector<std::string> names = dottalk::rowkeys::minted_field_names(A);
    const auto& fs_ = A.fields();
    for (const auto& n : names) {
        const std::string N = up(n);
        for (std::size_t i = 0; i < fs_.size(); ++i) {
            const int f1 = static_cast<int>(i + 1);
            if (up(fs_[i].name) == N && !row.values.count(f1) && !row.nulls.count(f1))
                row.unknown.insert(f1);
        }
    }
}

namespace {

bool check_repeats(xbase::DbArea& A, const std::vector<RowWrite>& writes,
                  std::vector<KeyChange>& changes, KeyRefusal& refusal, std::string& err)
{
    changes.clear();
    err.clear();
    if (!key_check_enabled() || !A.isOpen() || writes.empty()) return true;
    const auto keys = write_keys(A);
    if (keys.empty()) return true;

    const std::uint64_t keep = A.recno64();
    std::set<std::uint64_t> rewritten;
    for (const auto& w : writes) if (w.recno) rewritten.insert(w.recno);

    for (const auto& k : keys) {
        if (part_fields(A, k).empty()) continue;   // a stale declaration names a missing field

        // The rows this key cares about: new rows, and existing rows whose
        // key parts the write changes.
        struct Item { std::uint64_t recno; std::optional<std::vector<std::uint8_t>> before, after; std::string text; };
        std::vector<Item> items;
        bool skipped_unknown = false;   // then the index cannot follow this write
        for (const auto& w : writes) {
            if (w.recno && !touches(A, k, w.row)) continue;
            bool unknown = false;
            for (int f1 : part_fields(A, k)) if (w.row.unknown.count(f1)) unknown = true;
            if (unknown) { skipped_unknown = true; continue; }   // a part is minted by the write itself
            Item it;
            it.recno = w.recno ? w.recno : w.new_recno;
            if (w.recno) {
                if (!A.gotoRec64(w.recno) || !A.readCurrent()) {
                    err = "record " + std::to_string(w.recno) + " could not be read for the key check";
                    restore_cursor(A, keep);
                    return false;
                }
                std::vector<std::uint8_t> b;
                if (row_key(A, k, RowValues{}, b)) it.before = b;
            }
            std::vector<std::uint8_t> a;
            if (row_key(A, k, w.row, a)) { it.after = a; it.text = row_key_text(A, k, w.row); }
            // A primary key is set once: a stored row may not change it (K-c).
            // A new row gets its parts in one write (TABLE ON, APPEND,
            // REPLACE, COMMIT), the way REQUIRED fields are filled (AIF-184).
            if (k.kind == "PRIMARY" && w.recno && it.before && it.before != it.after) {
                refusal.key_label = key_label(k);
                refusal.value = it.text;
                refusal.other_recno = 0;
                refusal.reason = "23000: record " + std::to_string(w.recno) + " would change " +
                                 key_label(k) + "; a primary key is never edited, nothing was written";
                restore_cursor(A, keep);
                return false;
            }
            if (it.before == it.after && w.recno) continue;   // unchanged key
            items.push_back(std::move(it));
        }

        bool probed = false;
        Holders h;
        // Whether the index is current, for the re-stamp after the write.
#if KEYIDX_LMDB
        const bool was_fresh = stamp_matches(index_dir(A, k), k, A);
#else
        bool was_fresh = false;
        {
            std::lock_guard<std::mutex> lock(scan_cache_mutex());
            auto c = scan_cache().find(scan_cache_id(A, k));
            was_fresh = c != scan_cache().end() && c->second.stamp == stamp_line(k, A);
        }
#endif
        std::map<std::vector<std::uint8_t>, std::uint64_t> in_write;
        for (const auto& it : items) {
            if (!it.after) continue;
            auto [pos, fresh] = in_write.emplace(*it.after, it.recno);
            if (!fresh) {
                refusal.key_label = key_label(k);
                refusal.value = it.text;
                refusal.other_recno = pos->second;
                restore_cursor(A, keep);
                return false;
            }
            if (!probed) {
                if (!prepare_holders(A, k, h, err)) { restore_cursor(A, keep); return false; }
                probed = true;
            }
            std::vector<std::uint64_t> recs;
            if (!holders_of(A, k, h, *it.after, recs, err)) { restore_cursor(A, keep); return false; }
            for (const auto r : recs) {
                if (r == it.recno || rewritten.count(r)) continue;
                refusal.key_label = key_label(k);
                refusal.value = it.text;
                refusal.other_recno = r;
                restore_cursor(A, keep);
                return false;
            }
        }
        const bool fresh_after_check = probed ? h.fresh_index : was_fresh;
        if (!fresh_after_check) continue;   // stale: the next check rebuilds
        if (skipped_unknown) continue;      // a minted part: left stale, rebuilt next time
        KeyChange stamp_only;
        stamp_only.key = k;
        changes.push_back(stamp_only);
        for (const auto& it : items) {
            KeyChange c;
            c.key = k;
            c.recno = it.recno;
            c.before = it.before;
            c.after = it.after;
            if (!c.recno && !c.after) continue;   // a new row left out of the key
            changes.push_back(std::move(c));
        }
    }
    restore_cursor(A, keep);
    return true;
}

} // namespace

bool has_write_checks(xbase::DbArea& A)
{
    return (key_check_enabled() && !write_keys(A).empty()) || dottalk::fkeys::governs(A) ||
           dottalk::rowkeys::has_counter(A);
}

bool check_writes(xbase::DbArea& A, const std::vector<RowWrite>& writes,
                  std::vector<KeyChange>& changes, KeyRefusal& refusal, std::string& err,
                  bool with_foreign_keys)
{
    // The numbers the table gives these new rows must fit in their field.
    const bool adds = std::any_of(writes.begin(), writes.end(), [](const RowWrite& w) { return w.recno == 0; });
    if (adds) A.refreshAutoInc();   // a classic table's field may have been declared since this open
    if (adds && dottalk::rowkeys::has_counter(A)) {
        for (int f1 = 1; f1 <= static_cast<int>(A.fields().size()); ++f1) {
            std::uint64_t rows = 0;
            for (const auto& w : writes) {
                if (w.recno != 0) continue;
                const auto v = w.row.values.find(f1);
                if (v == w.row.values.end() || v->second.find_first_not_of(' ') == std::string::npos) ++rows;
            }
            std::string why;
            const std::uint64_t keep = A.recno64();
            const bool fit = dottalk::rowkeys::numbers_fit(A, f1, rows, why);
            if (!fit) {
                restore_cursor(A, keep);
                refusal = KeyRefusal{};
                refusal.reason = why;
                return false;
            }
        }
    }
    if (!check_repeats(A, writes, changes, refusal, err)) return false;
    if (!with_foreign_keys || writes.empty() || !dottalk::fkeys::governs(A)) return true;
    dottalk::fkeys::TableChange t;
    t.A = &A;
    for (const auto& w : writes) {
        dottalk::fkeys::RowChange r;
        r.recno = w.recno;
        r.row = w.row;
        r.insert = w.recno == 0;
        t.rows.push_back(std::move(r));
    }
    dottalk::fkeys::HoldsPtr holds;
    std::string why;
    if (dottalk::fkeys::check({t}, holds, why) != dottalk::fkeys::Verdict::Ok) {
        changes.clear();
        refusal = KeyRefusal{};
        refusal.reason = why;
        return false;
    }
    if (holds) {
        KeyChange c;
        c.foreign_key_locks = std::move(holds);
        changes.push_back(std::move(c));
    }
    return true;
}

void index_after_write(xbase::DbArea& A, const std::vector<KeyChange>& changes)
{
#if KEYIDX_LMDB
    // Group by key: apply the moves, then one stamp.
    std::map<std::string, std::vector<const KeyChange*>> by;
    std::map<std::string, KeyDef> defs;
    for (const auto& c : changes) {
        if (c.key.name.empty()) continue;   // the foreign key locks
        by[c.key.name].push_back(&c);
        defs[c.key.name] = c.key;
    }
    for (auto& [name, list] : by) {
        const KeyDef& k = defs[name];
        const fs::path dir = index_dir(A, k);
        std::error_code ec;
        bool ok = true;
        std::uint64_t held = 0;
        try {
            xindex::LmdbBackend be;
            if (!be.open(dir.string())) ok = false;
            for (const KeyChange* c : list) {
                if (!ok) break;
                if (!c->recno) continue;   // the stamp-only entry, or a new row with no number
                if (c->before) be.erase(*c->before, c->recno);
                if (c->after) be.upsert(*c->after, c->recno);
            }
            held = be.entries();
            be.close();
        } catch (...) {
            ok = false;
        }
        if (!ok || !write_stamp(dir, k, A, held)) fs::remove(dir / "stamp.txt", ec);
    }
#else
    // The in-memory copy follows the write the same way the index does.
    std::map<std::string, std::vector<const KeyChange*>> by;
    std::map<std::string, KeyDef> defs;
    for (const auto& c : changes) {
        if (c.key.name.empty()) continue;   // the foreign key locks
        by[c.key.name].push_back(&c);
        defs[c.key.name] = c.key;
    }
    std::lock_guard<std::mutex> lock(scan_cache_mutex());
    for (auto& [name, list] : by) {
        const KeyDef& k = defs[name];
        auto it = scan_cache().find(scan_cache_id(A, k));
        if (it == scan_cache().end()) continue;
        auto& held = it->second.holders;
        for (const KeyChange* c : list) {
            if (!c->recno) continue;
            if (c->before) {
                auto h = held.find(*c->before);
                if (h != held.end()) {
                    auto& v = h->second;
                    v.erase(std::remove(v.begin(), v.end(), c->recno), v.end());
                    if (v.empty()) held.erase(h);
                }
            }
            if (c->after) held[*c->after].push_back(c->recno);
        }
        it->second.stamp = stamp_line(k, A);
    }
#endif
}

} // namespace dottalk::keys
