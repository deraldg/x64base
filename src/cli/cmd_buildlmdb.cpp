// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_buildlmdb.cpp
//
// BUILDLMDB for CDX containers -> LMDB backing store
// One LMDB env per table container; multiple tags as named DBs inside (MDB_MAXDBS=1024).
//
// Public/Backend policy:
// - Public CDX container resolves under INDEXES.
// - LMDB backend env resolves under LMDB.
// - Example:
//     data\indexes\students.cdx
//   -> data\lmdb\students.cdx.d
//
// Workflow policy:
// - BUILDLMDB is shell-safe: no nested std::cin prompt reads.
// - If an existing LMDB env would be destructively rebuilt, caller must supply
//   YES / Y / AUTO / NOPROMPT / QUIET / SILENT explicitly.
// - CLEAN / FORCE DISCARDS the superseded environment first and proceeds without
//   the destructive prompt path. The environment is derived from the .cdx
//   container and the table, both of which this command reads, so nothing is
//   lost. Pass ARCHIVE (or KEEP) to retain it under backups/ instead.
//   Changed 2026-07-27, AIF-065: archiving was the silent default.

// @dottalk.usage v1
// owner: DOT|BUILDLMDB
// command: BUILDLMDB
// category: index
// status: supported
// noargs: mutate
// effect: rebuild
// mutates: lmdb-index-backend filesystem order-state
// usage-access: BUILDLMDB USAGE
// summary:
//   Build or rebuild the LMDB backing store for a CDX container using one LMDB
//   environment per table container and named databases for tags.
//
// usage:
//   BUILDLMDB USAGE
//   BUILDLMDB
//   BUILDLMDB YES
//   BUILDLMDB AUTO
//   BUILDLMDB NOPROMPT
//   BUILDLMDB CLEAN YES
//   BUILDLMDB CLEAN ARCHIVE YES
//   BUILDLMDB FORCE YES
//   BUILDLMDB QUIET
//   BUILDLMDB SILENT
//   BUILDLMDB TINY
//   BUILDLMDB SMALL
//   BUILDLMDB MEDIUM
//   BUILDLMDB LARGE
//   BUILDLMDB XL
//   BUILDLMDB HUGE
//   BUILDLMDB MAPSIZE <size> YES
//   BUILDLMDB CLEAN MAPSIZE <size> YES
//   BUILDLMDB CLEAN ARCHIVE YES
//   BUILDLMDB ROWWISE YES
//
// notes:
//   BUILDLMDB requires an open table except for usage/help requests.
//   The public CDX container resolves under INDEXES and the LMDB backend environment resolves under LMDB.
//   For an existing environment with data, YES, Y, AUTO, NOPROMPT, QUIET or
//   SILENT confirms the rebuild. CLEAN and FORCE also bypass confirmation.
//   ARCHIVE and KEEP only take effect with CLEAN or FORCE.
//   CLEAN and FORCE DISCARD the superseded environment before rebuild. It is a
//     DERIVED artifact, regenerated here from the .cdx container and the table;
//     the container is ~3 KB against a multi-hundred-megabyte environment, so
//     retaining the environment protects nothing the sources do not.
//   ARCHIVE (or KEEP) opts in to retaining it under backups/ instead. This was
//     the silent default until 2026-07-27 (AIF-065) and is how a 73 GB LMDB tree
//     accumulated one rebuild at a time.
//   ARCHIVE IS NOT A SAFETY FEATURE. BUILDLMDB reads the container and writes
//     the environment (see risk block); it never modifies the declaration, so a
//     size change puts nothing irrecoverable at risk. ARCHIVE exists only for a
//     deliberate before/after comparison of index CONTENT. The commands that DO
//     restructure the container -- CDX CREATE and CDX ADDTAG -- archive nothing
//     today, which is where a ~3 KB snapshot would actually earn its place.
//     Archive the thing that CHANGES, at the command that changes it; size is
//     not a reason to keep a copy, irrecoverability is.
//   BUILDLMDB releases active index/order state before destructive rebuild.
//   An index open with no order (USE NOINDEX, SET ORDER TO 0) is released too,
//     and the index is opened for upkeep after the rebuild, so later
//     writes in the session reach the rebuilt one.
//   After a full rebuild the current table layout is recorded, so an index that
//     was refused because the layout changed opens again.
//   BUILDLMDB rebuilds tag databases from current table data.
//   KEY FORMAT 3 (AIF-186, 2026-12-09). Every key ends in the record number,
//     now big-endian, so equal keys walk in record order; the .meta is stamped
//     KEY_FORMAT=3 (4 for a table with a T field) and LMDB_HOST (le64/be64). A container with a built tag in an
//     older key format, or another host's byte order, is refused at open with
//     "run BUILDLMDB"; this command is the upgrade.
//   DELETED-ROWS STAMP (DQ-0213 step 4c, 2026-12-21). Once every tag is built,
//     the .meta also gets DELETED_ROWS_KEYED=1: deleted rows are keyed (ruling
//     D1), so SET OPTIMIZE ON may narrow with SET DELETED OFF. An index built
//     before 2026-12-17 lacks the stamp until this command rebuilds it.
//   BULK BUILDER (2026-12-15). By default every tag is built from ONE block-read
//     pass over the table, each tag's keys sorted in memory and written with
//     MDB_APPEND (see "THE BULK BUILDER" below). ROWWISE, DOTTALK_BULK=0 or
//     DOTTALK_BUILDLMDB_BULK=0 selects the row-by-row builder, which stays as
//     the reference the bulk builder is checked against (spec BUILDLMDB_BULK).
//     Without MAPSIZE the map is sized from the entry count; a full map is
//     doubled and the tag written again, said aloud. DOTTALK_BUILDLMDB_MEM_MIB
//     caps the sort memory (default 2048).
//   HONEST REPORT (2026-12-15). The last line is "done OK=N of M tags rebuilt."
//     only when every tag built; otherwise "INCOMPLETE: OK=N of M tags; not
//     built: ...". The needs-rebuild mark is set before the first write and
//     cleared only after a complete build, so a partial build refuses to open.
//   UNBUILDABLE TAGS (2026-12-09). A tag naming no field, or whose key exceeds
//     LMDB's limit, is named as unbuildable and its named database removed; the
//     container is still stamped, and SET ORDER to that tag refuses ("not built
//     in the LMDB environment"). A failure that a retry could fix (full map,
//     failed commit) still holds the stamp back.
//
// risk:
//   reads_table_records: yes
//   reads_cdx_container: yes
//   writes_lmdb_environment: yes
//   drops_or_recreates_lmdb_databases: yes
//   discards_existing_environment: CLEAN or FORCE (default)
//   archives_existing_environment: ARCHIVE or KEEP (opt-in)
//   clears_order_state: before rebuild
//   requires_confirmation_for_existing_environment: yes
//   mutates_table_data: no
//
// related:
//   CDX
//   LMDB
//   SET ORDER
//   INDEX
//   REINDEX
//

#include "xbase.hpp"
#include "textio.hpp"
#include "xbase_field_getters.hpp"   // AIF-157: the ONE field resolver
#include "cli/command_output.hpp"
#include "cli/path_resolver.hpp"
#include "cli/order_state.hpp"
#include "cdx/cdx.hpp"
#include "xindex/cdx_backend.hpp"
#include "xindex/index_manager.hpp"
#include "xindex/attach.hpp"
#include "xindex/null_key.hpp"   // AIF-169 P4: NULL in a key
#include "xindex/lmdb_key.hpp"   // numeric keys in numeric order
#include "cli/index_upkeep.hpp"   // reopen the index after the rebuild
#include "cdx/cdx_meta.hpp"       // WM-14: clear the needs-rebuild mark
#include "cli/bulk_rows.hpp"      // cli::bulk::enabled: the DOTTALK_BULK switch
#include "cli/bulk_source.hpp"    // cli::bulk::RowSource: the one block reader
#include <iostream>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <cstdlib>
#include <vector>
#include <ctime>
#include <cstdio>
#include <lmdb.h>

constexpr std::uint64_t LMDB_DEFAULT_MAPSIZE =
    128ULL * 1024ULL * 1024ULL; // 128 MiB

namespace fs = std::filesystem;

namespace {

using dottalk::helpdata::MessageId;

static std::string up_copy(std::string s) {
    for (auto& c : s) c = (char)std::toupper((unsigned char)c);
    return s;
}

static const char* lmdb_err(int rc) {
    return mdb_strerror(rc);
}

static std::string format_mapsize_bytes(std::uint64_t bytes)
{
    std::ostringstream o;
    const double mib = static_cast<double>(bytes) / (1024.0 * 1024.0);
    o << cli::cmdout::message_text(bytes == 1 ? MessageId::AppendMemoByte : MessageId::AppendMemoBytes,
                                   {{"count", std::to_string(bytes)}})
      << " (" << std::fixed << std::setprecision((mib < 10.0) ? 1 : 0)
      << mib << " MiB)";
    return o.str();
}

static bool preset_mapsize(const std::string& raw, std::uint64_t& out_bytes)
{
    const std::string u = up_copy(textio::trim(raw));

    if (u == "TINY")   { out_bytes =  32ULL * 1024ULL * 1024ULL; return true; }
    if (u == "SMALL")  { out_bytes =  64ULL * 1024ULL * 1024ULL; return true; }
    if (u == "MEDIUM") { out_bytes = 128ULL * 1024ULL * 1024ULL; return true; }
    if (u == "LARGE")  { out_bytes = 256ULL * 1024ULL * 1024ULL; return true; }
    if (u == "XL")     { out_bytes = 512ULL * 1024ULL * 1024ULL; return true; }
    if (u == "HUGE")   { out_bytes =   1ULL * 1024ULL * 1024ULL * 1024ULL; return true; }

    return false;
}

static bool parse_mapsize_spec(const std::string& raw, std::uint64_t& out_bytes)
{
    std::string s = up_copy(textio::trim(raw));
    if (s.empty()) return false;

    char suffix = '\0';
    const char last = s.back();
    if (last == 'K' || last == 'M' || last == 'G') {
        suffix = last;
        s.pop_back();
        s = textio::trim(s);
    }

    if (s.empty()) return false;

    for (char c : s) {
        if (!std::isdigit((unsigned char)c)) return false;
    }

    std::uint64_t n = 0;
    try {
        n = static_cast<std::uint64_t>(std::stoull(s));
    } catch (...) {
        return false;
    }

    switch (suffix) {
    case 'K': out_bytes = n * 1024ULL; break;
    case 'M': out_bytes = n * 1024ULL * 1024ULL; break;
    case 'G': out_bytes = n * 1024ULL * 1024ULL * 1024ULL; break;
    default:  out_bytes = n; break;
    }

    // Keep a reasonable floor.
    if (out_bytes < (8ULL * 1024ULL * 1024ULL)) return false;

    return true;
}

static void print_buildlmdb_usage()
{
    cli::cmdout::print_message(MessageId::BuildLmdbUsageText);
}

static fs::path default_cdx_container_path(xbase::DbArea& area)
{
    std::string stem;
    if (area.isOpen()) {
        stem = area.dbfBasename();
        if (stem.empty()) stem = area.logicalName();
        if (stem.empty()) {
            fs::path n(area.name());
            stem = n.stem().string();
        }
    }
    if (stem.empty()) stem = "table";

    fs::path p = dottalk::paths::resolve_index(stem);
    if (!p.has_extension()) p.replace_extension(".cdx");
    return p;
}

// New architecture:
// Public container (INDEXES) -> backend env (LMDB slot)
static fs::path lmdb_env_dir_for_container(const fs::path& cdx_path)
{
    return dottalk::paths::resolve_lmdb_env_for_cdx(cdx_path);
}

static bool ensure_dir(const fs::path& p)
{
    std::error_code ec;
    if (fs::exists(p, ec)) return fs::is_directory(p, ec);
    return fs::create_directories(p, ec);
}

static std::string timestamp_ymdhms()
{
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32]{};
    std::snprintf(buf, sizeof(buf),
                  "%04d%02d%02d_%02d%02d%02d",
                  tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                  tm.tm_hour, tm.tm_min, tm.tm_sec);
    return std::string(buf);
}

// DISCARD the superseded environment. This is the DEFAULT for CLEAN/FORCE.
//
// AIF-065, decided by member.derald 2026-07-27:
//   "we don't need to back up the .mdb lmdb files, instead we back up the cdx
//    container. The containers are small and by design we can rebuild the lmdb
//    files, so why back them up in the first place."
//
// MEASURED, same day:
//     SYSCMD   .cdx      776 bytes      data.mdb  1,073,741,824 bytes
//     ALL 93 .cdx containers  0.1 MB    ALL LMDB  73 GB
// Roughly 730,000 to 1. The declaration layer -- every container, every tag,
// the entire statement of what the indexes ARE -- fits in a tenth of a
// megabyte. Everything else is regenerated from it plus the DBF by this very
// command:
//
//     DBF (data) + .cdx (declares tags)  --BUILDLMDB-->  LMDB env (derived)
//        SOURCE        SOURCE                            REGENERABLE
//
// Retaining a superseded environment therefore protects nothing the sources do
// not already protect, while consuming storage proportional to the DERIVED
// size. 25 such archives existed when this changed, holding no information
// recoverable only from them.
//
// Archiving remains available via the explicit ARCHIVE keyword, because a
// deliberate before/after comparison is a legitimate thing to want. It is now
// opt-in rather than the silent default that let a 73 GB tree accumulate.
static bool discard_envdir(const fs::path& envdir, bool quiet)
{
    std::error_code ec;
    if (!fs::exists(envdir, ec)) return true;

    fs::remove_all(envdir, ec);
    if (ec) {
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB CLEAN",
            MessageId::BuildLmdbDiscardFailed,
            {{"detail", ec.message()}});
        return false;
    }
    if (!quiet) {
        cli::cmdout::print_prefixed_message("BUILDLMDB CLEAN", MessageId::BuildLmdbDiscarded);
    }
    return true;
}

// Move envdir to backups folder next to it. OPT-IN via the ARCHIVE keyword.
//
// Note this is a RENAME, not a copy, so it does not spike disk usage -- it
// ACCUMULATES it. That distinction matters: the disk-filling incident that
// opened this lane was a copy-based backup script, not this function. This one
// grew a 73 GB tree quietly, one rebuild at a time.
static bool archive_envdir_to_backups(const fs::path& envdir, bool quiet)
{
    std::error_code ec;
    if (!fs::exists(envdir, ec)) return true;
    if (!fs::is_directory(envdir, ec)) {
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB CLEAN",
            MessageId::BuildLmdbEnvPathNotDirectory,
            {{"path", envdir.string()}});
        return false;
    }

    fs::path backups = envdir.parent_path() / "backups";
    if (!ensure_dir(backups)) {
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB CLEAN",
            MessageId::BuildLmdbUnableCreateBackupsDir,
            {{"path", backups.string()}});
        return false;
    }

    fs::path dst = backups / (envdir.filename().string() + "_" + timestamp_ymdhms());
    fs::rename(envdir, dst, ec);
    if (ec) {
        // fallback copy+remove
        ec.clear();
        fs::copy(envdir, dst, fs::copy_options::recursive, ec);
        if (ec) {
            cli::cmdout::print_prefixed_message(
                "BUILDLMDB CLEAN",
                MessageId::BuildLmdbCopyFailed,
                {{"detail", ec.message()}});
            return false;
        }
        ec.clear();
        fs::remove_all(envdir, ec);
        if (ec) {
            cli::cmdout::print_prefixed_message(
                "BUILDLMDB CLEAN",
                MessageId::BuildLmdbRemoveAllFailed,
                {{"detail", ec.message()}});
            return false;
        }
    }

    if (!quiet) {
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB CLEAN",
            MessageId::BuildLmdbArchivedEnvdir,
            {{"path", dst.string()}});
    }
    return true;
}

// Returns true if the directory looks like it contains an active LMDB env
static bool looks_like_existing_lmdb_env(const fs::path& envdir)
{
    std::error_code ec;
    if (!fs::exists(envdir, ec) || !fs::is_directory(envdir, ec)) {
        return false;
    }

    // Strong indicators
    const fs::path data_mdb = envdir / "data.mdb";
    const fs::path lock_mdb = envdir / "lock.mdb";
    if (fs::exists(data_mdb, ec) || fs::exists(lock_mdb, ec)) {
        return true;
    }

    // Fallback: non-empty directory
    return !fs::is_empty(envdir, ec);
}

// Read ASCII-ish keys from main DB (fallback tag list)
static std::vector<std::string> lmdb_read_main_keys(MDB_env* env, size_t max_keys = 2048)
{
    std::vector<std::string> out;
    if (!env) return out;

    MDB_txn* txn = nullptr;
    int rc = mdb_txn_begin(env, nullptr, MDB_RDONLY, &txn);
    if (rc != MDB_SUCCESS || !txn) return out;

    MDB_dbi main_dbi = 0;
    rc = mdb_dbi_open(txn, nullptr, 0, &main_dbi);
    if (rc != MDB_SUCCESS) {
        mdb_txn_abort(txn);
        return out;
    }

    MDB_cursor* cur = nullptr;
    rc = mdb_cursor_open(txn, main_dbi, &cur);
    if (rc != MDB_SUCCESS || !cur) {
        mdb_txn_abort(txn);
        return out;
    }

    MDB_val k{}, v{};
    rc = mdb_cursor_get(cur, &k, &v, MDB_FIRST);
    while (rc == MDB_SUCCESS) {
        if (k.mv_data && k.mv_size > 0 && k.mv_size <= 64) {
            const unsigned char* b = static_cast<const unsigned char*>(k.mv_data);
            bool ok = true;
            for (size_t i = 0; i < k.mv_size; ++i) {
                unsigned char c = b[i];
                if (c < 0x20 || c > 0x7E) { ok = false; break; }
            }
            if (ok) {
                std::string s(reinterpret_cast<const char*>(k.mv_data), k.mv_size);
                s = textio::trim(s);
                s = up_copy(s);
                if (!s.empty()) {
                    bool tok_ok = true;
                    for (char c : s) {
                        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) {
                            tok_ok = false;
                            break;
                        }
                    }
                    if (tok_ok) out.push_back(s);
                }
            }
        }
        if (out.size() >= max_keys) break;
        rc = mdb_cursor_get(cur, &k, &v, MDB_NEXT);
    }

    mdb_cursor_close(cur);
    mdb_txn_abort(txn);
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

// The record number as an LMDB key suffix and value: big-endian since
// KEY_FORMAT 3, so equal keys order by record number (xindex/lmdb_key.hpp).
static void pack_recno8(std::uint64_t recno, unsigned char out[8])
{
    xindex::lmdbkey::encode_recno(recno, out);
}

// Build one tag from a field name (uppercase, fixed-length + recno suffix)
// A tag BUILDLMDB can never fill in LMDB (AIF-186, found by the KEY_FORMAT 3
// upgrade sweep on 2026-12-09): its name resolves to no field of the table (an
// expression tag, or a tag over a field since renamed), or its key is longer
// than LMDB allows. Retrying cannot help, unlike a full map or a failed commit.
enum class TagBuild { Built, Unbuildable, Failed };

// Remove an unbuildable tag's named database entirely. Whatever bytes it holds
// were written by some earlier builder in some earlier key format; left in
// place they would be read as the current format once the container is
// stamped, and decode to the wrong records. Gone, the tag refuses at SET ORDER
// instead of answering.
static bool drop_tag_dbi(MDB_env* env, const std::string& tag_name_uc)
{
    MDB_txn* txn = nullptr;
    if (mdb_txn_begin(env, nullptr, 0, &txn) != MDB_SUCCESS) return false;
    MDB_dbi dbi = 0;
    int rc = mdb_dbi_open(txn, tag_name_uc.c_str(), 0, &dbi);
    if (rc == MDB_INCOMPATIBLE) rc = mdb_dbi_open(txn, tag_name_uc.c_str(), MDB_DUPSORT | MDB_DUPFIXED, &dbi);
    if (rc == MDB_NOTFOUND) { mdb_txn_abort(txn); return true; }
    if (rc != MDB_SUCCESS || mdb_drop(txn, dbi, 1) != MDB_SUCCESS) { mdb_txn_abort(txn); return false; }
    return mdb_txn_commit(txn) == MDB_SUCCESS;
}

static TagBuild build_tag_lmdb_from_field(xbase::DbArea& area,
                                          MDB_env* env,
                                          const std::string& tag_name_uc,
                                          std::string* why_unbuildable)
{
    if (!area.isOpen()) return TagBuild::Failed;

    // AIF-157 -- ONE RESOLVER. This loop is the one AIF-078 named and knowingly
    // left behind on 2026-08-29: "BUILDLMDB's hand-rolled textio::ieq(Fs[i].name,
    // tag) does none of that", flagged there as "a separate change with its own
    // proof". This is that change.
    //
    // ieq compares the STORED name byte for byte with no trim, no NUL handling
    // and no x64 descriptor-token alias, so it disagreed with ADDTAG -- which
    // AIF-078 moved onto the standard resolver -- about what a tag names. A tag
    // ADDTAG accepted could therefore be one BUILDLMDB silently declined to fill,
    // and the miss returned false with NOT ONE WORD PRINTED while the run still
    // reported "done OK=N tags rebuilt" on the strength of a different tag.
    const auto& Fs = area.fields();
    const int idx0 = xfg::resolve_field_index_std(area, tag_name_uc);
    if (idx0 < 0) {
        if (why_unbuildable) *why_unbuildable = cli::cmdout::message_text(MessageId::BuildLmdbUnknownField);
        return TagBuild::Unbuildable;
    }
    const int fld = idx0 + 1;

    const auto& fdef = Fs[(size_t)(fld - 1)];
    const int keylen = (int)fdef.length;

    MDB_txn* txn = nullptr;
    int rc0 = mdb_txn_begin(env, nullptr, 0, &txn);
    if (rc0 != MDB_SUCCESS) {
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB",
            MessageId::BuildLmdbLmdbStepTagFailed,
            {{"step", "mdb_txn_begin"},
             {"tag", tag_name_uc},
             {"code", std::to_string(rc0)},
             {"detail", lmdb_err(rc0)}});
        return TagBuild::Failed;
    }

    MDB_dbi dbi = 0;
    int rc = mdb_dbi_open(txn, tag_name_uc.c_str(), MDB_CREATE, &dbi);
    if (rc != MDB_SUCCESS) {
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB",
            MessageId::BuildLmdbLmdbStepTagFailed,
            {{"step", "dbi_open"},
             {"tag", tag_name_uc},
             {"code", std::to_string(rc)},
             {"detail", lmdb_err(rc)}});
        mdb_txn_abort(txn);
        return TagBuild::Failed;
    }

    // Clear existing contents
    rc = mdb_drop(txn, dbi, 0);
    if (rc != MDB_SUCCESS) {
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB",
            MessageId::BuildLmdbLmdbStepTagFailed,
            {{"step", "drop/clear"},
             {"tag", tag_name_uc},
             {"code", std::to_string(rc)},
             {"detail", lmdb_err(rc)}});
        mdb_txn_abort(txn);
        return TagBuild::Failed;
    }

    // RECNO64: iterate the full 64-bit record count and position via gotoRec64,
    // so the LMDB index is not capped at 2^31 rows during the build.
    const std::uint64_t total = area.recCount64();
    std::string k;
    k.reserve((size_t)keylen);
    std::string keybuf;
    unsigned char recbuf[8]{};

    // AIF-169 P4: a tag over a nullable field puts the NULL class byte ahead of
    // every key (xindex/null_key.hpp). The same rule IndexManager's seam keys
    // and CdxBackend::rebuild follow, so all three write the same bytes.
    const bool carries_class = xindex::nullkey::field_keys_carry_class(area, fld);

    for (std::uint64_t rn = 1; rn <= total; ++rn) {
        if (!area.gotoRec64(rn) || !area.readCurrent()) continue;
        // Ruling D1 (2026-12-17 PT): deleted records are keyed like live ones;
        // SET DELETED filters them at read time (CNX REBUILD and REINDEX CDX
        // already kept them).

        // The key bytes come from xindex/lmdb_key.hpp, the one builder every
        // LMDB key producer shares: a numeric field keys in numeric order.
        xindex::Key stored;
        if (xindex::nullkey::cell_is_null(area, fld)) {
            stored = xindex::nullkey::null_key(xindex::lmdbkey::base_key_length(
                fdef.type, (size_t)(keylen > 0 ? keylen : 0)));
        } else {
            k = area.get(fld);
            stored = xindex::nullkey::value_key(
                xindex::lmdbkey::base_key(fdef.type, (size_t)(keylen > 0 ? keylen : 0), k),
                carries_class);
        }

        pack_recno8((uint64_t)rn, recbuf);
        keybuf.assign(stored.begin(), stored.end());
        keybuf.append(reinterpret_cast<const char*>(recbuf), 8);

        MDB_val mkey{ keybuf.size(), (void*)keybuf.data() };
        MDB_val mval{ 8, recbuf };

        rc = mdb_put(txn, dbi, &mkey, &mval, 0);
        if (rc != MDB_SUCCESS) {
            cli::cmdout::print_prefixed_message(
                "BUILDLMDB",
                MessageId::BuildLmdbPutFailed,
                {{"tag", tag_name_uc},
                 {"recno", std::to_string(rn)},
                 {"code", std::to_string(rc)},
                 {"detail", lmdb_err(rc)}});
            mdb_txn_abort(txn);
            if (rc == MDB_BAD_VALSIZE) {
                if (why_unbuildable) *why_unbuildable = cli::cmdout::message_text(MessageId::BuildLmdbKeyTooLong);
                return TagBuild::Unbuildable;
            }
            return TagBuild::Failed;
        }
    }

    rc = mdb_txn_commit(txn);
    if (rc != MDB_SUCCESS) {
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB",
            MessageId::BuildLmdbLmdbStepTagFailed,
            {{"step", "txn_commit"},
             {"tag", tag_name_uc},
             {"code", std::to_string(rc)},
             {"detail", lmdb_err(rc)}});
        return TagBuild::Failed;
    }

    return TagBuild::Built;
}

// ===========================================================================
// THE BULK BUILDER (2026-12-15, owner card "Go: full speed round").
//
// WHY. Measured on TPC-H-derived SF1 (Grimwood, 2026-12-14): lineitem's three
// tags took 379 s, and the row-by-row builder above spent most of it READING.
// It visits the table once PER TAG, and each visit positions and decodes one
// record at a time (gotoRec64 already ends in readCurrent, and the loop calls
// readCurrent again, so every row is read and decoded twice per tag). One
// plain record-by-record pass over lineitem costs 89 s; three tags, three
// passes. The writes then go into LMDB in table order, which for any key that
// is not the table's own order is random order: pages split half-full (91 to
// 116 bytes per entry measured, against 62 for a key already in order).
//
// WHAT THIS DOES INSTEAD, in four steps a student can follow:
//   1. RESOLVE every tag first (same resolver, same "unbuildable" wording).
//   2. READ the table ONCE for all tags, in big blocks (one OS read for many
//      records), building each tag's key bytes exactly as the row-by-row
//      builder does, into a flat array of fixed-width (key || recno) entries.
//   3. SORT each tag's entries, one thread per tag. A key that is already in
//      order (a primary key in a sorted feed) is detected and not sorted.
//   4. WRITE each tag in sorted order with MDB_APPEND: LMDB then fills every
//      page and never searches for the insertion point.
// The bytes stored are the same bytes: the spec BUILDLMDB_BULK dumps every
// DBI built both ways and compares them.
//
// SAFETY NOTES.
//   * The environment is opened MDB_NOSYNC and synced ONCE at the end. A crash
//     mid-build can leave it unusable, which is why the container's
//     needs-rebuild mark is set BEFORE the first write and cleared only after
//     every tag is built: the index refuses to open until a build succeeds.
//   * Sorting needs memory: about (key + 16) bytes per entry. Tags are grouped
//     into as few table passes as fit under a cap (2 GiB, or
//     DOTTALK_BUILDLMDB_MEM_MIB); a single tag bigger than the cap is built
//     row by row, and the run says so.
//   * A full map is not a failure here: the map is doubled (said aloud) and
//     the tag is written again.
// ===========================================================================

constexpr std::uint64_t kCommitEvery        = 1000000;              // entries per write txn
constexpr int           kMaxMapDoublings    = 16;
constexpr std::uint64_t kDefaultSortCapMiB  = 2048;

// One tag's work for the bulk builder.
struct BulkTag {
    std::string name;              // upper case, as the container names it
    int fld = 0;                   // 1-based field number
    char type = 'C';
    std::size_t field_len = 0;
    std::size_t base_len = 0;      // key bytes before the NULL class byte
    bool carries_class = false;    // AIF-169 P4: nullable field, class byte first
    std::size_t entry_len = 0;     // stored key + 8-byte recno suffix
    bool irregular = false;        // a key came out another length: row by row
    std::uint64_t count = 0;
    std::vector<unsigned char> entries;    // fixed-width (key || recno), record order
    std::vector<std::uint64_t> order;      // sorted positions; empty = already in order
};

static std::uint64_t sort_cap_bytes()
{
    std::uint64_t mib = kDefaultSortCapMiB;
    if (const char* e = std::getenv("DOTTALK_BUILDLMDB_MEM_MIB"); e && *e) {
        try { mib = static_cast<std::uint64_t>(std::stoull(e)); } catch (...) {}
        if (mib == 0) mib = 1;
    }
    return mib * 1024ull * 1024ull;
}

// Bytes the sort needs for one tag: the entries plus one 8-byte position each.
static std::uint64_t sort_bytes(const BulkTag& t, std::uint64_t rows)
{
    return rows * (static_cast<std::uint64_t>(t.entry_len) + 8ull);
}

// Step 2 for one record: build each tag's key exactly as the row-by-row
// builder does (cell_is_null -> null_key, else value_key(base_key(get()))),
// then append (key || recno).
static void add_row_keys(xbase::DbArea& area, std::uint64_t rn, std::vector<BulkTag*>& tags)
{
    unsigned char recbuf[8]{};
    xindex::lmdbkey::encode_recno(rn, recbuf);
    for (BulkTag* t : tags) {
        if (t->irregular) continue;
        xindex::Key stored;
        if (area.fieldIsNullable(t->fld) && area.fieldIsNullFromBuffer(t->fld)) {
            stored = xindex::nullkey::null_key(t->base_len);
        } else {
            stored = xindex::nullkey::value_key(
                xindex::lmdbkey::base_key(t->type, t->field_len, area.decodeFieldFromBuffer(t->fld)),
                t->carries_class);
        }
        if (stored.size() + 8 != t->entry_len) { t->irregular = true; continue; }
        t->entries.insert(t->entries.end(), stored.begin(), stored.end());
        t->entries.insert(t->entries.end(), recbuf, recbuf + 8);
        ++t->count;
    }
}

// Step 3. Entries end in the record number, so no two are equal and the order
// is total: the same order LMDB keeps.
static void sort_tag(BulkTag& t)
{
    const std::size_t L = t.entry_len;
    const unsigned char* b = t.entries.data();
    bool in_order = true;
    for (std::uint64_t i = 1; i < t.count; ++i) {
        if (std::memcmp(b + (i - 1) * L, b + i * L, L) > 0) { in_order = false; break; }
    }
    if (in_order) return;
    t.order.resize(static_cast<std::size_t>(t.count));
    for (std::uint64_t i = 0; i < t.count; ++i) t.order[static_cast<std::size_t>(i)] = i;
    std::sort(t.order.begin(), t.order.end(), [b, L](std::uint64_t x, std::uint64_t y) {
        return std::memcmp(b + x * L, b + y * L, L) < 0;
    });
}

// The record number an entry ends in (big-endian, KEY_FORMAT 3).
static std::uint64_t decode_recno_suffix(const unsigned char* recno8)
{
    std::uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v = (v << 8) | recno8[i];
    return v;
}

// Step 4, one attempt: clear the tag's DBI and write its entries in sorted
// order with MDB_APPEND, committing every kCommitEvery entries. Returns the
// LMDB code; on a put failure, *bad_recno names the record.
static int write_sorted_once(MDB_env* env, const BulkTag& t, std::uint64_t* bad_recno, std::string* step)
{
    MDB_txn* txn = nullptr;
    int rc = mdb_txn_begin(env, nullptr, 0, &txn);
    if (rc != MDB_SUCCESS) { *step = "mdb_txn_begin"; return rc; }
    MDB_dbi dbi = 0;
    rc = mdb_dbi_open(txn, t.name.c_str(), MDB_CREATE, &dbi);
    if (rc != MDB_SUCCESS) { mdb_txn_abort(txn); *step = "dbi_open"; return rc; }
    rc = mdb_drop(txn, dbi, 0);
    if (rc != MDB_SUCCESS) { mdb_txn_abort(txn); *step = "drop/clear"; return rc; }

    const std::size_t L = t.entry_len;
    std::uint64_t in_txn = 0;
    for (std::uint64_t i = 0; i < t.count; ++i) {
        const std::uint64_t pos = t.order.empty() ? i : t.order[static_cast<std::size_t>(i)];
        unsigned char* e = const_cast<unsigned char*>(t.entries.data() + pos * L);
        MDB_val mkey{ L, e };
        MDB_val mval{ 8, e + (L - 8) };   // the value is the record number, as before
        rc = mdb_put(txn, dbi, &mkey, &mval, MDB_APPEND);
        if (rc != MDB_SUCCESS) {
            mdb_txn_abort(txn);
            *step = "put";
            *bad_recno = decode_recno_suffix(e + (L - 8));
            return rc;
        }
        if (++in_txn == kCommitEvery) {
            rc = mdb_txn_commit(txn);
            if (rc != MDB_SUCCESS) { *step = "txn_commit"; return rc; }
            rc = mdb_txn_begin(env, nullptr, 0, &txn);
            if (rc != MDB_SUCCESS) { *step = "mdb_txn_begin"; return rc; }
            in_txn = 0;
        }
    }
    rc = mdb_txn_commit(txn);
    if (rc != MDB_SUCCESS) { *step = "txn_commit"; return rc; }
    return MDB_SUCCESS;
}

// Step 4 with the full-map rule: double the map and write the tag again.
static TagBuild write_sorted_tag(MDB_env* env, const BulkTag& t, std::uint64_t& mapsize,
                                 std::string* why_unbuildable)
{
    for (int doublings = 0;; ++doublings) {
        std::uint64_t bad_recno = 0;
        std::string step;
        const int rc = write_sorted_once(env, t, &bad_recno, &step);
        if (rc == MDB_SUCCESS) return TagBuild::Built;
        if (rc == MDB_BAD_VALSIZE) {
            if (why_unbuildable) *why_unbuildable = cli::cmdout::message_text(MessageId::BuildLmdbKeyTooLong);
            return TagBuild::Unbuildable;
        }
        if (rc == MDB_MAP_FULL && doublings < kMaxMapDoublings) {
            const std::uint64_t grown = mapsize * 2;
            const int src = mdb_env_set_mapsize(env, grown);
            if (src == MDB_SUCCESS) {
                mapsize = grown;
                cli::cmdout::print_prefixed_message(
                    "BUILDLMDB", MessageId::BuildLmdbMapGrownLine,
                    {{"tag", t.name}, {"value", format_mapsize_bytes(mapsize)}});
                continue;
            }
        }
        if (step == "put") {
            cli::cmdout::print_prefixed_message(
                "BUILDLMDB", MessageId::BuildLmdbPutFailed,
                {{"tag", t.name}, {"recno", std::to_string(bad_recno)},
                 {"code", std::to_string(rc)}, {"detail", lmdb_err(rc)}});
        } else {
            cli::cmdout::print_prefixed_message(
                "BUILDLMDB", MessageId::BuildLmdbLmdbStepTagFailed,
                {{"step", step}, {"tag", t.name}, {"code", std::to_string(rc)}, {"detail", lmdb_err(rc)}});
        }
        return TagBuild::Failed;
    }
}

// What one environment build did, for the caller's report.
struct EnvBuildOutcome {
    bool env_ok = false;                 // the environment opened and tags were tried
    int tried = 0;
    int unbuildable = 0;
    std::vector<std::string> built;
    std::vector<std::string> failed;     // retryable: these hold back the stamp and the mark
    std::uint64_t mapsize = 0;           // the map size the build ended with
};

// Record one tag's result exactly as the row-by-row loop always has.
static void record_tag_result(MDB_env* env, const std::string& tag_uc, TagBuild r,
                              const std::string& why, EnvBuildOutcome& out)
{
    if (r == TagBuild::Built) {
        out.built.push_back(tag_uc);
    } else if (r == TagBuild::Unbuildable) {
        // Named, never silent (AIF-157). The tag's LMDB data goes, so it
        // cannot be read in an older key format after the stamp.
        const bool removed = drop_tag_dbi(env, tag_uc);
        if (removed) ++out.unbuildable;
        else out.failed.push_back(tag_uc);
        cli::cmdout::print_prefixed_message("BUILDLMDB", MessageId::BuildLmdbUnbuildable,
            {{"tag", tag_uc}, {"why", why},
             {"outcome", cli::cmdout::message_text(removed ? MessageId::BuildLmdbTagRemoved
                                                         : MessageId::BuildLmdbTagRetained)}});
    } else {
        out.failed.push_back(tag_uc);
    }
}

// The bulk builder over every tag of the container (steps 1-4 above).
// `mark` is called once, before the first write.
template <class Mark>
static void build_tags_bulk(xbase::DbArea& area, MDB_env* env, const std::vector<std::string>& tag_names,
                            std::uint64_t& mapsize, bool mapsize_explicit, bool quiet,
                            Mark&& mark, EnvBuildOutcome& out)
{
    const std::uint64_t rows = area.recCount64();
    const auto& Fs = area.fields();

    // Step 1: resolve. Results are recorded in container order at the end.
    std::vector<BulkTag> tags(tag_names.size());
    std::vector<TagBuild> result(tag_names.size(), TagBuild::Failed);
    std::vector<std::string> why(tag_names.size());
    std::vector<bool> rowwise(tag_names.size(), false);
    for (std::size_t i = 0; i < tag_names.size(); ++i) {
        BulkTag& t = tags[i];
        t.name = tag_names[i];
        const int idx0 = xfg::resolve_field_index_std(area, t.name);
        if (idx0 < 0) {
            result[i] = TagBuild::Unbuildable;
            why[i] = cli::cmdout::message_text(MessageId::BuildLmdbUnknownField);
            continue;
        }
        t.fld = idx0 + 1;
        const auto& fdef = Fs[static_cast<std::size_t>(idx0)];
        t.type = fdef.type;
        t.field_len = static_cast<std::size_t>(fdef.length > 0 ? fdef.length : 0);
        t.base_len = xindex::lmdbkey::base_key_length(t.type, t.field_len);
        t.carries_class = xindex::nullkey::field_keys_carry_class(area, t.fld);
        t.entry_len = t.base_len + (t.carries_class ? 1u : 0u) + 8u;
    }

    // Group the resolvable tags into table passes that fit the sort cap.
    const std::uint64_t cap = sort_cap_bytes();
    std::vector<std::vector<std::size_t>> passes;
    std::uint64_t in_pass = 0;
    std::uint64_t entries_total = 0;
    for (std::size_t i = 0; i < tags.size(); ++i) {
        if (tags[i].fld == 0) continue;
        const std::uint64_t need = sort_bytes(tags[i], rows);
        if (need > cap) {
            rowwise[i] = true;
            cli::cmdout::print_prefixed_message(
                "BUILDLMDB", MessageId::BuildLmdbRowwiseFallbackLine,
                {{"tag", tags[i].name},
                 {"need", std::to_string(need / (1024ull * 1024ull) + 1)},
                 {"cap", std::to_string(cap / (1024ull * 1024ull))}});
            continue;
        }
        if (passes.empty() || in_pass + need > cap) { passes.emplace_back(); in_pass = 0; }
        passes.back().push_back(i);
        in_pass += need;
        entries_total += rows;
    }
    if (!quiet) {
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB", MessageId::BuildLmdbBuilderBulkLine,
            {{"passes", std::to_string(passes.size())}, {"rows", std::to_string(rows)}});
    }

    // No MAPSIZE given: size the map from what is about to be written, with
    // room left for the rows the live index will add later. A sorted append
    // fills pages, so about (entry + 18) bytes per entry: the 8-byte value,
    // LMDB's 8-byte node header and 2-byte slot. Measured 2026-12-14 on SF1:
    // 61.9 bytes per entry for a 28-byte numeric entry written in order.
    if (!mapsize_explicit) {
        std::uint64_t need = 4ull * 1024ull * 1024ull;
        for (std::size_t i = 0; i < tags.size(); ++i) {
            if (tags[i].fld == 0) continue;
            need += rows * (static_cast<std::uint64_t>(tags[i].entry_len) + 18ull);
        }
        need += need / 10;                     // branch pages and page slack
        const std::uint64_t want = need + need / 2;   // headroom for the live index
        if (want > mapsize && mdb_env_set_mapsize(env, want) == MDB_SUCCESS) {
            mapsize = want;
            if (!quiet) {
                cli::cmdout::print_prefixed_message(
                    "BUILDLMDB", MessageId::BuildLmdbMapsizeRaisedLine,
                    {{"value", format_mapsize_bytes(mapsize)}, {"entries", std::to_string(entries_total)}});
            }
        }
    }

    bool marked = false;
    auto mark_once = [&]() { if (!marked) { marked = true; mark(); } };

    for (const auto& pass : passes) {
        // Step 2: one read of the table for every tag in this pass.
        std::vector<BulkTag*> live;
        for (std::size_t i : pass) {
            tags[i].entries.reserve(static_cast<std::size_t>(rows * tags[i].entry_len));
            live.push_back(&tags[i]);
        }
        // The shared block reader (cli/bulk_source.hpp). The area is left
        // RAW on each row: add_row_keys reads values with
        // decodeFieldFromBuffer / fieldIsNullFromBuffer only. A record that
        // cannot be read is skipped, as the row-by-row builder skips it.
        {
            cli::bulk::RowSource src(area, "DOTTALK_BUILDLMDB_BULK");
            src.skip_unreadable(true);
            while (src.next()) {
                // D1: deleted rows are keyed too (see the row-by-row builder).
                add_row_keys(area, src.recno(), live);
            }
        }

        // Step 3: sort, one thread per tag.
        std::vector<std::thread> workers;
        for (BulkTag* t : live) {
            if (t->irregular) continue;
            workers.emplace_back([t]() { sort_tag(*t); });
        }
        for (auto& w : workers) w.join();

        // Step 4: write, one tag at a time (LMDB has one writer).
        for (std::size_t i : pass) {
            BulkTag& t = tags[i];
            if (t.irregular) { rowwise[i] = true; continue; }
            mark_once();
            result[i] = write_sorted_tag(env, t, mapsize, &why[i]);
            std::vector<unsigned char>().swap(t.entries);
            std::vector<std::uint64_t>().swap(t.order);
        }
    }

    // A tag over the sort cap, or whose keys did not come out one length,
    // goes through the row-by-row builder: slower, never wrong.
    for (std::size_t i = 0; i < tags.size(); ++i) {
        if (!rowwise[i]) continue;
        mark_once();
        result[i] = build_tag_lmdb_from_field(area, env, tags[i].name, &why[i]);
    }

    for (std::size_t i = 0; i < tags.size(); ++i)
        record_tag_result(env, tags[i].name, result[i], why[i], out);
}

static EnvBuildOutcome build_lmdb_env_for_cdx(xbase::DbArea& area,
                                              const fs::path& cdx_container,
                                              std::uint64_t mapsize_bytes,
                                              bool mapsize_explicit,
                                              bool bulk,
                                              bool quiet)
{
    EnvBuildOutcome out;

    const fs::path envdir = lmdb_env_dir_for_container(cdx_container);
    if (!ensure_dir(envdir)) {
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB",
            MessageId::BuildLmdbUnableCreateEnvDir,
            {{"path", envdir.string()}});
        return out;
    }

    MDB_env* env = nullptr;
    int rc = mdb_env_create(&env);
    if (rc != MDB_SUCCESS || !env) {
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB",
            MessageId::BuildLmdbLmdbStepFailed,
            {{"step", "mdb_env_create"},
             {"code", std::to_string(rc)},
             {"detail", lmdb_err(rc)}});
        return out;
    }

    rc = mdb_env_set_maxdbs(env, 1024);
    if (rc != MDB_SUCCESS) {
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB",
            MessageId::BuildLmdbLmdbStepFailed,
            {{"step", "mdb_env_set_maxdbs"},
             {"code", std::to_string(rc)},
             {"detail", lmdb_err(rc)}});
        mdb_env_close(env);
        return out;
    }

    rc = mdb_env_set_mapsize(env, mapsize_bytes);
    if (rc != MDB_SUCCESS) {
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB",
            MessageId::BuildLmdbLmdbStepFailed,
            {{"step", "mdb_env_set_mapsize"},
             {"code", std::to_string(rc)},
             {"detail", lmdb_err(rc)}});
        mdb_env_close(env);
        return out;
    }

    // The bulk builder syncs once at the end instead of at every commit (see
    // the SAFETY NOTES above); the row-by-row builder keeps LMDB's defaults.
    rc = mdb_env_open(env, envdir.string().c_str(), bulk ? MDB_NOSYNC : 0, 0664);
    if (rc != MDB_SUCCESS) {
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB",
            MessageId::BuildLmdbLmdbStepFailed,
            {{"step", "mdb_env_open"},
             {"code", std::to_string(rc)},
             {"detail", lmdb_err(rc)}});
        mdb_env_close(env);
        return out;
    }

    // Tag discovery
    std::vector<cdxfile::TagInfo> tags;
    std::error_code ec;
    if (fs::exists(cdx_container, ec) && fs::is_regular_file(cdx_container, ec)) {
        cdxfile::CDXHandle* h = nullptr;
        if (cdxfile::open(cdx_container.string(), h)) {
            (void)cdxfile::read_tagdir(h, tags);
            cdxfile::close(h);
        }
    }

    if (tags.empty()) {
        const std::string active = up_copy(orderstate::activeTag(area));
        if (!active.empty()) {
            tags.push_back(cdxfile::TagInfo{1, active, 0, 0});
        } else {
            const auto keys = lmdb_read_main_keys(env);
            for (const auto& k : keys) {
                tags.push_back(cdxfile::TagInfo{1, k, 0, 0});
            }
        }
    }

    std::vector<std::string> names;
    for (const auto& t : tags) {
        const std::string tag_uc = up_copy(t.name);
        if (!tag_uc.empty()) names.push_back(tag_uc);
    }
    out.tried = static_cast<int>(names.size());

    // WM-14 + this round: the needs-rebuild mark goes ON before the first
    // write, and the caller takes it OFF only when every tag is built. Until
    // then the index refuses to open ("run BUILDLMDB") instead of answering
    // from a half-written environment.
    auto mark = [&]() {
        std::string merr;
        if (!xindex::cdxmeta::set_needs_rebuild(area, cdx_container.string(), true, &merr)) {
            cli::cmdout::print_prefixed_message(
                "BUILDLMDB", MessageId::BuildLmdbMarkSetFailedLine, {{"detail", merr}});
        }
    };

    if (bulk) {
        build_tags_bulk(area, env, names, mapsize_bytes, mapsize_explicit, quiet, mark, out);
    } else {
        bool marked = false;
        for (const auto& tag_uc : names) {
            std::string why;
            if (xfg::resolve_field_index_std(area, tag_uc) >= 0 && !marked) { mark(); marked = true; }
            const TagBuild r = build_tag_lmdb_from_field(area, env, tag_uc, &why);
            record_tag_result(env, tag_uc, r, why, out);
        }
    }

    if (bulk) (void)mdb_env_sync(env, 1);   // the one sync (MDB_NOSYNC above)
    mdb_env_close(env);
    out.env_ok = true;
    out.mapsize = mapsize_bytes;
    return out;
}

} // anonymous namespace

// Command entrypoint
void cmd_BUILDLMDB(xbase::DbArea& area, std::istringstream& args)
{
    std::string opt;
    bool do_clean = false;
    bool do_force = false;
    bool auto_confirm = false;
    // AIF-065: the superseded environment is DERIVED and is discarded by
    // default. ARCHIVE opts back in to retaining it under backups/.
    bool do_archive = false;
    bool quiet = false;
    bool show_help = false;
    bool rowwise = false;          // 2026-12-15: the row-by-row reference builder
    bool mapsize_explicit = false;
    std::uint64_t chosen_mapsize = LMDB_DEFAULT_MAPSIZE;
    std::vector<std::string> unknown_args;
    std::vector<std::string> tokens;

    while (args >> opt) {
        tokens.push_back(up_copy(textio::trim(opt)));
    }

    for (size_t i = 0; i < tokens.size(); ++i) {
        const std::string& t = tokens[i];

        if (t == "USAGE" || t == "HELP" || t == "?" || t == "/?") {
            show_help = true;
        } else if (t == "CLEAN") {
            do_clean = true;
        } else if (t == "FORCE") {
            do_clean = true;
            do_force = true;
        } else if (t == "ARCHIVE" || t == "KEEP") {
            // Opt in to retaining the superseded environment. Was the silent
            // default until AIF-065; see discard_envdir() for why it is not.
            do_archive = true;
        } else if (t == "AUTO" || t == "NOPROMPT" || t == "YES" || t == "Y") {
            auto_confirm = true;
        } else if (t == "ROWWISE") {
            rowwise = true;
        } else if (t == "QUIET" || t == "SILENT") {
            auto_confirm = true;
            quiet = true;
        } else if (t == "MAPSIZE" || t == "SIZE") {
            if (i + 1 >= tokens.size()) {
                cli::cmdout::print_prefixed_message(
                    "BUILDLMDB",
                    MessageId::BuildLmdbMapsizeRequiresValue,
                    {{"keyword", t}});
                return;
            }
            std::uint64_t parsed = 0;
            if (!parse_mapsize_spec(tokens[++i], parsed)) {
                cli::cmdout::print_prefixed_message(
                    "BUILDLMDB",
                    MessageId::BuildLmdbInvalidMapsize,
                    {{"value", tokens[i]}});
                return;
            }
            chosen_mapsize = parsed;
            mapsize_explicit = true;
        } else {
            std::uint64_t preset = 0;
            if (preset_mapsize(t, preset)) {
                chosen_mapsize = preset;
                mapsize_explicit = true;
            } else if (!t.empty()) {
                unknown_args.push_back(t);
            }
        }
    }

    // The bulk builder is the default; ROWWISE, DOTTALK_BULK=0 (the one switch,
    // bulk-write ruling B-f) or its alias DOTTALK_BUILDLMDB_BULK=0 selects the
    // row-by-row builder it is checked against.
    const bool bulk = !rowwise && cli::bulk::enabled("DOTTALK_BUILDLMDB_BULK");

    if (show_help) {
        print_buildlmdb_usage();
        return;
    }

    if (!unknown_args.empty()) {
        std::ostringstream oss;
        for (size_t i = 0; i < unknown_args.size(); ++i) {
            if (i) oss << ", ";
            oss << unknown_args[i];
        }
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB",
            MessageId::BuildLmdbUnknownOptions,
            {{"options", oss.str()}});
        print_buildlmdb_usage();
        return;
    }

    if (!area.isOpen()) {
        cli::cmdout::print_prefixed_message("BUILDLMDB", MessageId::BuildLmdbNoTableOpen);
        return;
    }

    fs::path cdx_container;
    if (orderstate::hasOrder(area) && orderstate::isCdx(area)) {
        cdx_container = fs::path(orderstate::orderName(area));
    } else {
        cdx_container = default_cdx_container_path(area);
    }

    const fs::path envdir = lmdb_env_dir_for_container(cdx_container);

    if (!quiet) {
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB",
            MessageId::BuildLmdbTargetContainerLine,
            {{"path", cdx_container.string()}});
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB",
            MessageId::BuildLmdbEnvLine,
            {{"path", envdir.string()}});
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB",
            MessageId::BuildLmdbMapsizeInfoLine,
            {{"value", format_mapsize_bytes(chosen_mapsize)}});
    }

    // Safety check: shell-safe confirmation model.
    // Never do a nested std::cin prompt here; require explicit YES/AUTO/NOPROMPT.
    if (!do_clean && !do_force && looks_like_existing_lmdb_env(envdir) && !auto_confirm) {
        cli::cmdout::print_message(
            MessageId::BuildLmdbDestructiveWarningText,
            {{"path", envdir.string()}});
        return;
    }

    if (!do_clean && !do_force && looks_like_existing_lmdb_env(envdir) && auto_confirm && !quiet) {
        cli::cmdout::print_prefixed_message("BUILDLMDB", MessageId::BuildLmdbAutoConfirmed);
    }

// --- CRITICAL: release active backend before destructive rebuild ---
    // The index can be open with NO order: USE, USE NOINDEX and SET ORDER TO 0
    // keep it open for upkeep (cli/index_upkeep.hpp). Testing hasOrder() alone
    // left that one open (DQ-0096): Windows refused the delete below, and Linux
    // deleted the file while later writes kept going into the deleted copy.
    const auto* open_index = xindex::manager_if_attached(area);
    const bool index_was_open = open_index && open_index->hasBackend();
    if (orderstate::hasOrder(area) || index_was_open) {
        if (!quiet) {
            cli::cmdout::print_prefixed_message("BUILDLMDB", MessageId::BuildLmdbReleasingActiveIndex);
        }

        xindex::ensure_manager(area).close();
        orderstate::clearOrder(area);
    }

    // An index that was open is reopened for upkeep on every way out, and one
    // that was not is opened once every tag is built, so writes later in the
    // session reach it. No order is set: the walk stays
    // physical, as it was after a rebuild before this.
    struct ReopenForUpkeep {
        xbase::DbArea& area;
        bool           wanted;
        ~ReopenForUpkeep()
        {
            if (!wanted) return;
            try {
                cli::index_upkeep::report(cli::index_upkeep::attach_for_upkeep(area));
            } catch (...) {
            }
        }
    } reopen_for_upkeep{area, index_was_open};

// CLEAN/FORCE: clear the superseded environment first.
//
// DISCARD by default; ARCHIVE only when explicitly asked (AIF-065). The env is
// regenerated from the .cdx container and the DBF by the build immediately
// below, so retaining it stores a derived artifact at ~730,000x the size of the
// declaration it derives from.

    if (do_clean || do_force) {
        const bool ok = do_archive ? archive_envdir_to_backups(envdir, quiet)
                                   : discard_envdir(envdir, quiet);
        if (!ok) {
            if (do_archive)
                cli::cmdout::print_prefixed_message("BUILDLMDB", MessageId::BuildLmdbArchiveFailedAborting);
            return;
        }
    }

    if (!bulk && !quiet) {
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB", MessageId::BuildLmdbBuilderRowwiseLine,
            {{"why", rowwise ? "ROWWISE" : cli::cmdout::message_text(MessageId::BuildLmdbBulkDisabled)}});
    }

    const EnvBuildOutcome r =
        build_lmdb_env_for_cdx(area, cdx_container, chosen_mapsize, mapsize_explicit, bulk, quiet);

    // HONEST REPORTING (2026-12-15). "done OK=N" used to count only the tags
    // that built: a tag that failed (a full map, measured on TPC-H SF1) was
    // simply not counted, the line still said done, and the needs-rebuild mark
    // was cleared anyway. Now the line says N of M, a failure is a failure, and
    // the mark (set before the first write) is cleared only when every tag is
    // built. An UNBUILDABLE tag (no such field, key too long) is named and its
    // data removed, so it holds nothing stale and does not hold the stamp back
    // -- unchanged from the 2026-12-09 rule.
    if (r.env_ok && (!r.built.empty() || !r.failed.empty())) {
        const bool all_built = r.failed.empty() && !r.built.empty() &&
                               static_cast<int>(r.built.size()) + r.unbuildable == r.tried;
        if (all_built) {
            // An index refused or missing until now is current again: open it
            // too, so writes later in the session reach it.
            reopen_for_upkeep.wanted = true;
            // WM-14 (AIF-177): the index now matches the table again, so the
            // needs-rebuild mark is cleared, and the container is stamped with
            // the current key format (numeric keys in numeric order, lmdb_key.hpp).
            std::string merr;
            // The table's layout may have changed since the container was made
            // (FIELDMGR APPEND). Every tag now holds keys of the current rows,
            // so record the current layout, or openCdx refuses the index for
            // good. Before the mark is cleared: a crash in between leaves it on.
            if (!xindex::cdxmeta::set_table_identity(area, cdx_container.string(), &merr) && !quiet) {
                cli::cmdout::print_prefixed_message("BUILDLMDB", MessageId::BuildLmdbLayoutFailed,
                    {{"detail", merr}});
            }
            if (!xindex::cdxmeta::set_needs_rebuild(area, cdx_container.string(), false, &merr) && !quiet) {
                cli::cmdout::print_prefixed_message("BUILDLMDB", MessageId::BuildLmdbClearMarkFailed,
                    {{"detail", merr}});
            }
            if (!xindex::cdxmeta::set_key_format(area, cdx_container.string(), xindex::cdxmeta::key_format_for(area), &merr) &&
                !quiet) {
                cli::cmdout::print_prefixed_message("BUILDLMDB", MessageId::BuildLmdbKeyFormatFailed,
                    {{"detail", merr}});
            }
            // Step 4c: both builders key deleted rows (ruling D1), so the env
            // now holds every row; narrowing may use it under SET DELETED OFF.
            if (!xindex::cdxmeta::set_deleted_rows_keyed(area, cdx_container.string(), true, &merr) &&
                !quiet) {
                cli::cmdout::print_prefixed_message("BUILDLMDB", MessageId::BuildLmdbDeletedKeysFailed,
                    {{"detail", merr}});
            }
        }
        if (!quiet || !all_built) {
            for (size_t i = 0; i < r.built.size(); ++i) {
                cli::cmdout::print_message(
                    MessageId::BuildLmdbTagOkLine,
                    {{"index", std::to_string(i + 1)},
                     {"tag", r.built[i]}});
            }
        }
        if (all_built) {
            if (!quiet) {
                cli::cmdout::print_prefixed_message(
                    "BUILDLMDB",
                    MessageId::BuildLmdbDoneOfTotal,
                    {{"count", std::to_string(r.built.size())},
                     {"total", std::to_string(r.tried)}});
            }
        } else {
            std::string failed;
            for (size_t i = 0; i < r.failed.size(); ++i) failed += (i ? ", " : "") + r.failed[i];
            cli::cmdout::print_prefixed_message(
                "BUILDLMDB",
                MessageId::BuildLmdbIncompleteLine,
                {{"count", std::to_string(r.built.size())},
                 {"total", std::to_string(r.tried)},
                 {"tags", failed.empty() ? cli::cmdout::message_text(MessageId::AboutNone) : failed}});
        }
        if (!quiet) {
            cli::cmdout::print_message(
                MessageId::BuildLmdbCdxContainerLine,
                {{"path", cdx_container.string()}});
            cli::cmdout::print_message(
                MessageId::BuildLmdbLmdbEnvironmentLine,
                {{"path", envdir.string()}});
            cli::cmdout::print_message(
                MessageId::BuildLmdbMapsizeReportLine,
                {{"value", format_mapsize_bytes(r.mapsize)}});
        }
        return;
    }

    cli::cmdout::print_prefixed_message("BUILDLMDB", MessageId::BuildLmdbFailedToBuildEnv);
}
