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
//
// notes:
//   BUILDLMDB requires an open table except for usage/help requests.
//   The public CDX container resolves under INDEXES and the LMDB backend environment resolves under LMDB.
//   If an existing LMDB environment would be destructively rebuilt, explicit YES, AUTO, NOPROMPT, QUIET, or SILENT is required.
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
//   BUILDLMDB rebuilds tag databases from current table data.
//   KEY FORMAT 3 (AIF-186, 2026-12-09). Every key ends in the record number,
//     now big-endian, so equal keys walk in record order; the .meta is stamped
//     KEY_FORMAT=3 and LMDB_HOST (le64/be64). A container with a built tag in an
//     older key format, or another host's byte order, is refused at open with
//     "run BUILDLMDB"; this command is the upgrade.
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
#include "cdx/cdx_meta.hpp"       // WM-14: clear the needs-rebuild mark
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
    o << bytes << " bytes"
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
            MessageId::BuildLmdbRemoveAllFailed,
            {{"detail", ec.message()}});
        return false;
    }
    if (!quiet) {
        cli::cmdout::print_line(
            "BUILDLMDB CLEAN: discarded superseded environment (regenerable from "
            "the .cdx container; use ARCHIVE to retain it)");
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
        if (why_unbuildable) *why_unbuildable = "not a field of this table";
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
        if (area.isDeleted()) continue;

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
                if (why_unbuildable) *why_unbuildable = "its key is longer than LMDB allows";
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

static bool build_lmdb_env_for_cdx(xbase::DbArea& area,
                                   const fs::path& cdx_container,
                                   std::uint64_t mapsize_bytes,
                                   std::vector<std::string>* out_tags_built,
                                   bool* out_all_built = nullptr)
{
    if (out_tags_built) out_tags_built->clear();
    if (out_all_built) *out_all_built = false;

    const fs::path envdir = lmdb_env_dir_for_container(cdx_container);
    if (!ensure_dir(envdir)) {
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB",
            MessageId::BuildLmdbUnableCreateEnvDir,
            {{"path", envdir.string()}});
        return false;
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
        return false;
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
        return false;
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
        return false;
    }

    rc = mdb_env_open(env, envdir.string().c_str(), 0, 0664);
    if (rc != MDB_SUCCESS) {
        cli::cmdout::print_prefixed_message(
            "BUILDLMDB",
            MessageId::BuildLmdbLmdbStepFailed,
            {{"step", "mdb_env_open"},
             {"code", std::to_string(rc)},
             {"detail", lmdb_err(rc)}});
        mdb_env_close(env);
        return false;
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

    int ok = 0;
    int tried = 0;
    int unbuildable = 0;
    for (const auto& t : tags) {
        const std::string tag_uc = up_copy(t.name);
        if (tag_uc.empty()) continue;
        ++tried;
        std::string why;
        const TagBuild r = build_tag_lmdb_from_field(area, env, tag_uc, &why);
        if (r == TagBuild::Built) {
            ++ok;
            if (out_tags_built) out_tags_built->push_back(tag_uc);
        } else if (r == TagBuild::Unbuildable) {
            // Named, never silent (AIF-157). The tag's LMDB data goes, so it
            // cannot be read in an older key format after the stamp below.
            if (drop_tag_dbi(env, tag_uc)) {
                ++unbuildable;
                std::cout << "BUILDLMDB: tag " << tag_uc << " cannot be built in LMDB (" << why
                          << "); its LMDB data was removed, so SET ORDER to it is refused.\n";
            } else {
                std::cout << "BUILDLMDB: tag " << tag_uc << " cannot be built in LMDB (" << why
                          << ") and its old LMDB data could not be removed.\n";
            }
        }
    }

    mdb_env_close(env);
    // Every tag rebuilt in the current key format: the caller may stamp the
    // container (cdx_meta.hpp KEY_FORMAT). A tag that failed keeps whatever
    // bytes it had, so a partial build does not stamp.
    // An unbuildable tag whose data was removed holds nothing in an older
    // format, so it does not hold the stamp back.
    if (out_all_built) *out_all_built = (ok > 0 && ok + unbuildable == tried);
    return ok > 0;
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

    (void)mapsize_explicit; // available if you later want to report preset/default distinction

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
    if (orderstate::hasOrder(area)) {
        if (!quiet) {
            cli::cmdout::print_prefixed_message("BUILDLMDB", MessageId::BuildLmdbReleasingActiveIndex);
        }

        xindex::ensure_manager(area).close();
        orderstate::clearOrder(area);
    }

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
            cli::cmdout::print_prefixed_message("BUILDLMDB", MessageId::BuildLmdbArchiveFailedAborting);
            return;
        }
    }

    std::vector<std::string> built;
    bool all_built = false;
    if (build_lmdb_env_for_cdx(area, cdx_container, chosen_mapsize, &built, &all_built)) {
        // WM-14 (AIF-177): the index now matches the table again, so the
        // needs-rebuild mark a crash recovery left (cdx_meta.hpp) is cleared.
        // When every tag was rebuilt, the container is also stamped with the
        // current key format (numeric keys in numeric order, lmdb_key.hpp).
        {
            std::string merr;
            if (!xindex::cdxmeta::set_needs_rebuild(area, cdx_container.string(), false, &merr) && !quiet) {
                std::cout << "BUILDLMDB: could not clear the needs-rebuild mark: " << merr << "\n";
            }
            if (all_built &&
                !xindex::cdxmeta::set_key_format(area, cdx_container.string(), xindex::lmdbkey::kKeyFormat, &merr) &&
                !quiet) {
                std::cout << "BUILDLMDB: could not record the key format: " << merr << "\n";
            }
        }
        if (!quiet) {
            for (size_t i = 0; i < built.size(); ++i) {
                cli::cmdout::print_message(
                    MessageId::BuildLmdbTagOkLine,
                    {{"index", std::to_string(i + 1)},
                     {"tag", built[i]}});
            }
            cli::cmdout::print_prefixed_message(
                "BUILDLMDB",
                MessageId::BuildLmdbDoneTagsRebuilt,
                {{"count", std::to_string(built.size())}});
            cli::cmdout::print_message(
                MessageId::BuildLmdbCdxContainerLine,
                {{"path", cdx_container.string()}});
            cli::cmdout::print_message(
                MessageId::BuildLmdbLmdbEnvironmentLine,
                {{"path", envdir.string()}});
            cli::cmdout::print_message(
                MessageId::BuildLmdbMapsizeReportLine,
                {{"value", format_mapsize_bytes(chosen_mapsize)}});
        }
        return;
    }

    cli::cmdout::print_prefixed_message("BUILDLMDB", MessageId::BuildLmdbFailedToBuildEnv);
}
