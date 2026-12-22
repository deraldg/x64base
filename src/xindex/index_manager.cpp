// @dottalk.file v1
// subsystem: xindex
// layer: helper
// owns: index manager: opens and maintains a table's indexes, structural CDX/CNX upkeep, CNX engine recorded in DTSCHEMA 4
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/xindex/index_manager.cpp
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <iostream>
#include <locale>
#include <sstream>
#include <string>

#include "xbase.hpp"
#include "xbase_field_getters.hpp"   // AIF-157: the ONE field resolver
#include "xbase/ramfs.hpp"
#include "cdx/cdx_meta.hpp"
#include "cdx/cdx.hpp"                 // DQ-0050: read_tagdir
#include "cli/path_resolver.hpp"
#include "xindex/index_manager.hpp"
#include "cnx/cnx_backend.hpp"
#include "xindex/cdx_native_backend.hpp"
#include "xindex/null_key.hpp"         // AIF-169 P4: NULL in a key
#include "xindex/lmdb_key.hpp"         // numeric keys in numeric order

namespace fs = std::filesystem;

namespace xindex {

static inline bool ends_with_icase_(std::string s, std::string suf) {
    if (s.size() < suf.size()) return false;
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char ch){ return static_cast<char>(std::tolower(ch)); });
    std::transform(suf.begin(), suf.end(), suf.begin(),
        [](unsigned char ch){ return static_cast<char>(std::tolower(ch)); });
    return s.compare(s.size() - suf.size(), suf.size(), suf) == 0;
}

static inline std::string read_all_text_(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

static inline std::string json_string_value_(const std::string& doc, const std::string& key) {
    const std::string needle = "\"" + key + "\"";
    auto pos = doc.find(needle);
    if (pos == std::string::npos) return {};
    pos = doc.find(':', pos + needle.size());
    if (pos == std::string::npos) return {};
    pos = doc.find('"', pos);
    if (pos == std::string::npos) return {};
    auto end = doc.find('"', pos + 1);
    if (end == std::string::npos) return {};
    return doc.substr(pos + 1, end - (pos + 1));
}

std::string IndexManager::to_upper_copy_ascii_(std::string s) {
    for (auto& ch : s) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return s;
}

IndexManager::IndexManager(xbase::DbArea& area) : area_(area) {}

IndexManager::~IndexManager() {
    close();
}

void IndexManager::close() noexcept {
    ++edits_;   // the order a cache saw is gone with this backend
    if (backend_) {
        backend_->close();
        backend_.reset();
    }
    container_path_.clear();
    tag_upper_.clear();
}

bool IndexManager::isCdx() const noexcept {
    return dynamic_cast<const CdxBackend*>(backend_.get()) != nullptr;
}

bool IndexManager::isCnx() const noexcept {
    return dynamic_cast<const CnxBackend*>(backend_.get()) != nullptr;
}

std::string IndexManager::activeTag() const {
    if (!backend_) return {};
    if (auto* tb = dynamic_cast<ITagBackend*>(backend_.get())) return tb->activeTag();
    return tag_upper_;
}

bool IndexManager::openCdx(const std::string& cdx_container_path,
                           const std::string& tag_upper,
                           std::string* err) {
    close();

    if (cdx_container_path.empty()) {
        if (err) *err = "openCdx: empty path";
        return false;
    }

    // In-memory tables (AIF-043 V4e): a .cdx under a mounted ramfs root uses the
    // native CDX-V64 backend (uint64, LMDB-free) served from RAM. Skip the
    // cdx_meta sidecar (not ramfs-routed) and the LMDB env gate entirely; the
    // native backend opens the .cdx container directly. Disk .cdx still routes to
    // the LMDB CdxBackend below.
    if (xbase::ramfs::is_virtual(cdx_container_path)) {
        auto b = std::make_unique<CdxNativeBackend>(area_, cdx_container_path, tag_upper);
        if (!b->open(cdx_container_path)) {
            if (err) *err = "openCdx(native): backend open failed: " + cdx_container_path;
            return false;
        }
        backend_ = std::move(b);
        container_path_ = cdx_container_path;
        if (!tag_upper.empty()) {
            if (!setTag(tag_upper, err)) return false;
        }
        return true;
    }

    const auto identity = cdxmeta::build_identity(area_);

    auto same_core_shape = [&](const cdxmeta::TableIdentity& a,
                               const cdxmeta::TableIdentity& b) -> bool {
        return a.kind        == b.kind &&
               a.version     == b.version &&
               a.rec_len     == b.rec_len &&
               a.field_count == b.field_count;
    };

    std::string meta_err;
    auto meta = cdxmeta::read_meta(cdx_container_path, &meta_err);

    if (meta.has_value()) {
        if (!cdxmeta::matches(identity, *meta)) {
            // ANY MISMATCH REFUSES. THERE IS NO REFRESH BRANCH, AND ITS REMOVAL
            // IS THE POINT OF THIS BLOCK.
            //
            // Until 2026-09-01 a mismatch whose CORE SHAPE still matched -- same
            // kind, version, reclen and field_count, differing only in
            // schema_hash -- did not refuse. It OVERWROTE THE SIDECAR with the
            // table's current identity and opened. That branch arrived inside a
            // bulk checkpoint commit (fecc3951e, 2026-07-14) with no design note
            // and nothing in the tree ever explained it.
            //
            // schema_hash is FNV-1a over NAME|TYPE|LENGTH|DECIMALS per field, so
            // the cases it silently blessed are exactly: a field RENAME, a
            // same-width TYPE change (C(8) -> D(8)), a DECIMALS change, and a
            // field REORDER. Reorder is the worst -- same names, same widths, new
            // positions -- and a tag re-pointed onto data at a different offset
            // ANSWERS rather than refuses. A stale index that answers is worse
            // than one that refuses, because nothing says the answer changed.
            //
            // NOT REACHABLE TODAY, and that is why it is safe to change now
            // rather than later: modifyName and deleteField are stubs and there
            // is no reorder verb, so nothing in the tree can produce this state.
            // FIELDMGR APPEND cannot -- it moves reclen AND field_count, so it
            // lands in the refusal above either way. This is a trap disarmed
            // before the verb that would spring it exists, which is the only
            // moment the change costs nothing to make and nothing to prove.
            //
            // THE COST, STATED: if hash_schema_ is ever changed, every existing
            // container refuses until rebuilt. That is loud, bounded and fixed by
            // BUILDLMDB. Gating the refresh on META_VERSION was considered and
            // rejected -- it cannot fire today (everything writes version 1), and
            // a switch that moves nothing is not an open.
            if (err) {
                const bool core_ok = same_core_shape(identity, meta->table);
                std::ostringstream oss;
                oss.imbue(std::locale::classic());
                oss << "openCdx: metadata mismatch"
                    << " [table kind=" << identity.kind
                    << ", version=" << static_cast<unsigned>(identity.version)
                    << ", reclen=" << identity.rec_len
                    << ", fields=" << identity.field_count
                    << ", hash=" << identity.schema_hash
                    << "]"
                    << " vs"
                    << " [cdx kind=" << meta->table.kind
                    << ", version=" << static_cast<unsigned>(meta->table.version)
                    << ", reclen=" << meta->table.rec_len
                    << ", fields=" << meta->table.field_count
                    << ", hash=" << meta->table.schema_hash
                    << "]";
                // Without this the refusal is unreadable: every printed number
                // agrees except a 64-bit hash, and a reader checks reclen, checks
                // fields, sees them match, and concludes the guard misfired.
                if (core_ok) {
                    oss << " -- the record shape is UNCHANGED and the FIELD LAYOUT"
                           " is not: a rename, a same-width type or decimals"
                           " change, or a reordering. The container is keyed on"
                           " the old layout and must be rebuilt.";
                }
                *err = oss.str();
            }
            return false;
        }
        // WM-14 (AIF-177, s7.3 rule 3): rows were written past this index
        // (a crash recovery replays rows with no index maintenance), so its
        // order and SEEK would answer from before them, with no message.
        // Refuse until BUILDLMDB rebuilds it; BUILDLMDB clears the mark.
        if (meta->needs_rebuild) {
            if (err) {
                *err = "openCdx: the LMDB index of " + area_.filename() +
                       " needs a rebuild: rows were recovered without index maintenance;"
                       " run BUILDLMDB";
            }
            return false;
        }
    } else {
        cdxmeta::MetaRecord fresh{};
        fresh.table = identity;
        // A brand-new container (no env file yet) holds no old keys, so it is
        // born at the current key format and stamped with this machine. One
        // whose env already exists keeps format 1 and is checked below.
        {
            const fs::path env_probe =
                dottalk::paths::resolve_lmdb_env_for_cdx(fs::path(cdx_container_path));
            std::error_code ec;
            if (!fs::exists(env_probe / "data.mdb", ec)) {
                fresh.key_format = cdxmeta::key_format_for(area_);
                fresh.lmdb_host  = lmdbkey::host_stamp();
                // Step 4c: every key this env will ever hold is written by
                // this binary, which keys deleted rows (ruling D1).
                fresh.deleted_rows_keyed = true;
            }
        }

        if (!cdxmeta::write_meta(cdx_container_path, fresh, &meta_err)) {
            if (err) *err = "openCdx: failed to write metadata: " + meta_err;
            return false;
        }
    }

    const fs::path container_path(cdx_container_path);
    const fs::path env_path = dottalk::paths::resolve_lmdb_env_for_cdx(container_path);

    if (!fs::exists(env_path) || !fs::is_directory(env_path)) {
        if (err) {
            *err = "openCdx: LMDB env missing: " + env_path.string();
        }
        return false;
    }

    // LMDB_HOST (AIF-186 ruling M-d). data.mdb is in the byte order and word
    // size of the machine that built it; a copy from another kind of machine is
    // refused here, by name, rather than failing inside LMDB or being misread.
    // Containers are platform-local: rebuild on the target, never convert.
    if (meta.has_value() && !meta->lmdb_host.empty() &&
        meta->lmdb_host != lmdbkey::host_stamp()) {
        if (err) {
            *err = "openCdx: the LMDB index of " + area_.filename() +
                   " was built on a different kind of machine (" + meta->lmdb_host +
                   ", this one is " + lmdbkey::host_stamp() +
                   "); LMDB files are specific to the CPU, so run BUILDLMDB to rebuild it here";
        }
        return false;
    }

    auto b = std::make_unique<CdxBackend>(area_, cdx_container_path);

    if (!b->open(env_path.string())) {
        if (err) {
            *err = "openCdx: backend open() failed"
                   " [container=" + container_path.string() +
                   ", env=" + env_path.string() + "]"
                   " -- if this index was copied from another machine, LMDB files"
                   " are specific to the CPU: run BUILDLMDB to rebuild it here";
        }
        return false;
    }

    // KEY FORMAT (owner 2026-12-06: keep the check, refuse until BUILDLMDB).
    // An env built before lmdb_key.hpp stored a numeric field's keys as text,
    // so its order is wrong (-3, 10, 100, 2.5, 30, 40, 5) with no error. Its
    // sidecar has no KEY_FORMAT (1). Refuse it when any numeric field has a
    // built, non-empty tag; an env of character and date tags is unchanged.
    //
    // KEY FORMAT 3 (AIF-186, owner "yes" 2026-12-09): the record number at the
    // end of EVERY key became big-endian, so equal keys come back in record
    // order. An env below 3 with ANY built tag has the old tie order (256 before
    // 1), so it is refused until BUILDLMDB rebuilds it, whatever the field type.
    {
        const std::uint32_t fmt = meta.has_value() ? meta->key_format : 1u;
        if (fmt < lmdbkey::kKeyFormat && b->anyNonEmptyTag()) {
            if (err) {
                *err = "openCdx: the LMDB index of " + area_.filename() +
                       " was built before key format " +
                       std::to_string(lmdbkey::kKeyFormat) +
                       " (records with equal keys in record order; this one is format " +
                       std::to_string(fmt) + "); run BUILDLMDB to rebuild it";
            }
            return false;
        }
        // (Format 1, numeric keys stored as text, is covered by the same test:
        // any env below 3 with a built tag is refused, numeric or not.)

        // KEY FORMAT 4 (DQ-0250 step 2, ruling MS-e): a T tag built before it
        // holds only the date, so rows of one day are out of order and SEEK
        // for a time misses them. Refuse the container only when it has such a
        // tag with entries. One whose T tags are all empty holds no old key:
        // it moves up to 4 here, before this binary writes the first new one.
        if (cdxmeta::key_format_for(area_) >= lmdbkey::kDatetimeKeyFormat &&
            fmt < lmdbkey::kDatetimeKeyFormat) {
            std::string old_tag;
            for (const std::string& tag : b->nonEmptyTags()) {
                const int idx0 = xfg::resolve_field_index_std(area_, tag);
                if (idx0 < 0) continue;
                const auto& fd = area_.fields()[static_cast<std::size_t>(idx0)];
                if (dtkey::is_datetime_type(fd.type)) { old_tag = fd.name; break; }
            }
            if (!old_tag.empty()) {
                if (err) {
                    *err = "openCdx: the LMDB index of " + area_.filename() +
                           " has a tag on datetime field " + old_tag +
                           " built before key format " +
                           std::to_string(lmdbkey::kDatetimeKeyFormat) +
                           " (it holds the date without the time); run BUILDLMDB to rebuild it";
                }
                return false;
            }
            std::string stamp_err;
            (void)cdxmeta::set_key_format(area_, cdx_container_path,
                                          lmdbkey::kDatetimeKeyFormat, &stamp_err);
        }
    }

    backend_ = std::move(b);
    container_path_ = cdx_container_path;

    if (!tag_upper.empty()) {
        if (!setTag(tag_upper, err)) return false;
    }
    return true;
}

bool IndexManager::openCnx(const std::string& cnx_path,
                           const std::string& tag_upper,
                           std::string* err) {
    if (cnx_path.empty()) {
        if (err) *err = "openCnx: empty path";
        return false;
    }

    if (backend_ && isCnx() && container_path_ == cnx_path) {
        if (!tag_upper.empty()) {
            if (!setTag(tag_upper, err)) return false;
        }
        return true;
    }

    close();

    auto b = std::make_unique<CnxBackend>(area_, cnx_path, tag_upper);

    if (!b->open(cnx_path)) {
        if (err) *err = "openCnx: backend open failed: " + cnx_path;
        return false;
    }

    // CAPACITY GATE (AIF-080 M1) -- the constraint that is actually real.
    //
    // CnxBackend::maxRecordNumber() is UINT32_MAX because RUN1 stores record
    // numbers in 4 bytes. A table whose record count exceeds that cannot be
    // addressed by a CNX index at all: the high bits would be silently
    // truncated and the index would point at the wrong records.
    //
    // recordNumberFitsBackend()/backendMaxRecordNumber() have existed in
    // index_manager.hpp since the recno64 work, carrying the comment "reject
    // ... rather than truncate", with ZERO call sites anywhere in the tree.
    // This is the first one. (AIF-079 D1: declared capability, no consumer.)
    //
    // Deliberately at the SEAM, not at a command surface. All four entry
    // points -- SET INDEX, SET CNX, SET ORDER and load_for_table's
    // auto-attach -- converge here, so one check covers what four scattered
    // checks would otherwise have to agree about (and today do not: SET CNX
    // has no flavor validation at all).
    //
    // This REFUSES rather than truncating, and refuses only above 2^32
    // records. No existing fixture is near that, so nothing that works today
    // stops working. It is a pure addition, not a widening: the format gates
    // in cmd_setindex.cpp and cmd_setorder.cpp are untouched by this change.
    backend_ = std::move(b);
    container_path_ = cnx_path;
    apply_engine_pin_();   // B-j: before setTag, so the attach latches the pin

    // recCount64(), NOT recCount(). recCount() returns int32_t (xbase.hpp:274,
    // whose own comment defers to recCount64() as "the authoritative value"),
    // so using it to detect a 32-bit overflow would truncate the very quantity
    // being checked and the gate would never fire.
    const std::uint64_t rec_count = area_.recCount64();

    if (!recordNumberFitsBackend(static_cast<RecNo>(rec_count))) {
        std::ostringstream oss;
        oss << "openCnx: table has " << rec_count
            << " records but this index format addresses at most "
            << backendMaxRecordNumber()
            << " (CNX stores record numbers in 32 bits); "
               "use a CDX container for this table";
        if (err) *err = oss.str();
        close();
        return false;
    }

    if (!tag_upper.empty()) {
        if (!setTag(tag_upper, err)) return false;
    }
    return true;
}

namespace {
bool same_container_path_(const std::string& a, const std::string& b)
{
    if (a == b) return true;
    namespace fs = std::filesystem;
    std::error_code ea, eb;
    const fs::path pa = fs::weakly_canonical(fs::path(a), ea);
    const fs::path pb = fs::weakly_canonical(fs::path(b), eb);
    if (ea || eb) return fs::path(a).lexically_normal() == fs::path(b).lexically_normal();
#ifdef _WIN32
    std::string sa = pa.generic_string(), sb = pb.generic_string();
    if (sa.size() != sb.size()) return false;
    for (std::size_t i = 0; i < sa.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(sa[i])) !=
            std::tolower(static_cast<unsigned char>(sb[i]))) return false;
    return true;
#else
    return pa == pb;
#endif
}
} // namespace

void IndexManager::pinCnxEngine(const std::string& cnx_path, bool bptree)
{
    pin_path_ = cnx_path;
    pin_engine_ = bptree ? 1 : 0;
    apply_engine_pin_();
}

void IndexManager::apply_engine_pin_()
{
    if (pin_engine_ < 0) return;
    auto* cnx = dynamic_cast<CnxBackend*>(backend_.get());
    if (!cnx) return;
    if (!same_container_path_(pin_path_, container_path_)) {
        pin_engine_ = -1;          // another container: the pin was not for it
        pin_path_.clear();
        return;
    }
    cnx->pinEngine(pin_engine_ == 1);
}

bool IndexManager::setTag(const std::string& tag_upper, std::string* err) {
    if (!backend_) {
        if (err) *err = "setTag: no active backend";
        return false;
    }
    auto* tb = dynamic_cast<ITagBackend*>(backend_.get());
    if (!tb) {
        if (err) *err = "setTag: backend not tag-capable";
        return false;
    }
    const auto up = to_upper_copy_ascii_(tag_upper);

    // Selecting a tag that does not exist is a clean failure, not an exception
    // and not a silent success.
    //
    // This used to call tb->setTag(up) and unconditionally return true, because
    // setTag returns void. Nothing validated the name against the container, so
    // any string was accepted -- and CdxBackend::setTag then created an LMDB
    // sub-database for it on demand. capture_delete_snapshot_for_current_record
    // enumerates FIELDS, so every mutated field silently became a tag DB.
    //
    // CdxBackend::setTag now throws for an unknown tag. Converting that to false
    // here matters: with_tag_switched_ calls this OUTSIDE its own try block, so
    // an escaping exception would unwind through apply_replace_snapshot and be
    // reported by replaceFieldStored as "index update failed" on every edit of
    // an untagged field. A clean false makes capture simply skip the field,
    // which is the correct outcome -- an untagged field has no index work.
    try {
        tb->setTag(up);
    } catch (const std::exception& ex) {
        if (err) *err = ex.what();
        return false;
    } catch (...) {
        if (err) *err = "setTag: unknown failure for tag " + up;
        return false;
    }

    tag_upper_ = up;
    return true;
}

void IndexManager::clearTag() noexcept {
    if (auto* c = dynamic_cast<CdxBackend*>(backend_.get())) c->clearTag();
    tag_upper_.clear();
}

std::unique_ptr<Cursor> IndexManager::seek(const Key& key) const {
    if (!backend_) return {};
    return backend_->seek(key);
}

std::unique_ptr<Cursor> IndexManager::scan(const Key& low, const Key& high) const {
    if (!backend_) return {};
    return backend_->scan(low, high);
}

bool IndexManager::lmdbSeekUserKey(const std::string& user_key,
                                   std::uint64_t& out_recno,
                                   std::string& out_err) const {
    out_recno = 0;
    out_err.clear();
    auto* cdx = dynamic_cast<const CdxBackend*>(backend_.get());
    if (!cdx) {
        out_err = "no CDX/LMDB backend active";
        return false;
    }
    return cdx->seekRecnoUserKey(user_key, out_recno, out_err);
}

// AIF-157 -- ONE RESOLVER. This used to compare to_upper_copy_ascii_(defs[i].name)
// against the uppercased tag: no trim, no NUL truncation, and no x64 descriptor
// token alias.
//
// WHY THAT WAS A KEY DEFECT AND NOT A TIDINESS COMPLAINT. ADDTAG resolves through
// xfg::resolve_field_index_std (cmd_cdx.cpp, AIF-078 2026-08-29) and REPLACE
// resolves through the same function and refuses on -1 (cmd_replace.cpp). So a
// tag DEFINED by the generated 10-byte descriptor alias and EDITED through
// REPLACE succeeded on both of those paths and resolved to 0 HERE. Zero is not an
// error anywhere: activeTagMatchesField opens with `if (field1 <= 0) return
// false;`, which reads as "the edited field is not this tag's field", so no
// maintenance was attempted, stale_ was therefore never set, the wasStale()
// false->true transition never fired, and NOTHING PRINTED. Strictly worse than
// the no-op backends IDXSTALE polices -- those at least go stale loudly.
//
// The exposure was specific to x64, the engine's own format: logical field names
// longer than 10 bytes are permitted only when versionByte() == 0x64
// (fields_mgr.cpp:826), which is the entire reason the alias exists.
//
// AIF-078 counted THREE declarations of what a field name is -- the standard
// resolver, BUILDLMDB's loop, and ADDTAG's nothing-at-all -- and moved ADDTAG
// onto the standard one. It fixed the DEFINITION path. This is the MAINTENANCE
// path, which was not among the three it counted.
//
// STILL OWED, and deliberately not done in this change: after this, an
// unresolvable tag means a GENUINELY DEAD TAG -- the container AIF-078 says
// BUILDLMDB can still write -- and returning 0 for it continues to read as "not
// indexed". Making that announce needs a once-per-tag latch, not a bare print:
// activeTagMatchesField is called per record from sqlsel_statement.cpp:1124, so
// an unlatched diagnostic would flood a join. Separate change, separate proof.
int IndexManager::activeTagFieldIndex1() const {
    const auto tag = activeTag();
    if (tag.empty()) return 0;

    try {
        const int idx0 = xfg::resolve_field_index_std(area_, tag);
        if (idx0 >= 0) return idx0 + 1;
    } catch (...) {
    }
    return 0;
}

bool IndexManager::activeTagMatchesField(int field1) const {
    if (field1 <= 0) return false;
    return activeTagFieldIndex1() == field1;
}

Key IndexManager::buildActiveTagBaseKeyFromString(const std::string& raw_value) const {
    Key out;
    const int fld = activeTagFieldIndex1();
    if (fld <= 0) return out;

    try {
        const auto defs = area_.fields();
        const auto& fdef = defs[static_cast<std::size_t>(fld - 1)];

        const bool is_char = (fdef.type == 'C' || fdef.type == 'c');
        const int keylen = static_cast<int>(fdef.length);

        // lmdb_key.hpp: the one key builder, shared with BUILDLMDB and
        // CdxBackend::rebuild (numeric fields key in numeric order). Only the
        // LMDB-backed CDX stores these bytes; CNX and the native CDX order by
        // the live value and probe with the field's text, so they keep it.
        const bool lmdb_keys = dynamic_cast<const CdxBackend*>(backend_.get()) != nullptr;
        const char key_type = lmdb_keys ? fdef.type : (is_char ? 'C' : 'X');
        // DQ-0250: a T field's text is longer than its 8 bytes on disk. Cut to
        // the field length it is the date alone, so an edit of the time looked
        // like no change and a CNX tag was never told. Keep the whole text.
        if (!lmdb_keys && dtkey::is_datetime_type(fdef.type)) {
            out.assign(raw_value.begin(), raw_value.end());
        } else if (keylen > 0 || lmdbkey::is_numeric_type(key_type)) {
            out = lmdbkey::base_key(key_type, static_cast<std::size_t>(keylen > 0 ? keylen : 0), raw_value);
        } else {
            std::string s = raw_value;
            if (is_char) {
                for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            }
            out.assign(s.begin(), s.end());
        }

        // AIF-169 P4: a tag over a nullable field carries the class byte, so a
        // VALUE key built here (a blank included) matches what rebuild and
        // BUILDLMDB store. See xindex/null_key.hpp.
        out = nullkey::value_key(out, nullkey::field_keys_carry_class(area_, fld));
    } catch (...) {
        out.clear();
    }

    return out;
}

Key IndexManager::buildActiveTagBaseKeyFromCurrentRecord() const {
    const int fld = activeTagFieldIndex1();
    if (fld <= 0) return {};
    try {
        // AIF-169 P4: a NULL cell has its own key, below every value. Without
        // this a blank -> NULL edit kept the same key, so the (tag, key) diff in
        // apply_replace_snapshot saw no change and the row never moved.
        if (nullkey::cell_is_null(area_, fld)) {
            const auto defs = area_.fields();
            const auto& fdef = defs[static_cast<std::size_t>(fld - 1)];
            const int keylen = static_cast<int>(fdef.length);
            const std::size_t len = static_cast<std::size_t>(keylen > 0 ? keylen : 0);
            const bool lmdb_keys = dynamic_cast<const CdxBackend*>(backend_.get()) != nullptr;
            return nullkey::null_key(lmdb_keys ? lmdbkey::base_key_length(fdef.type, len) : len);
        }
        return buildActiveTagBaseKeyFromString(area_.get(fld));
    } catch (...) {
        return {};
    }
}

namespace {

static bool index_trace_enabled_()
{
    const char* env = std::getenv("DOTTALK_INDEX_TRACE");
    if (!env) return true; // diagnostic drop-in: on by default
    std::string v(env);
    std::transform(v.begin(), v.end(), v.begin(),
        [](unsigned char ch){ return static_cast<char>(std::tolower(ch)); });
    return !(v == "0" || v == "off" || v == "false" || v == "no");
}

static std::string key_preview_(const Key& key)
{
    std::string s;
    s.reserve(key.size());
    for (auto b : key) {
        const unsigned char ch = static_cast<unsigned char>(b);
        if (ch >= 32 && ch <= 126) s.push_back(static_cast<char>(ch));
        else s.push_back('.');
    }
    return s;
}

static inline std::string field_name_upper_for_1based_(xbase::DbArea& area, int field1) {
    if (field1 <= 0) return {};
    try {
        const auto defs = area.fields();
        const std::size_t idx = static_cast<std::size_t>(field1 - 1);
        if (idx >= defs.size()) return {};
        std::string s = defs[idx].name;
        for (char& ch : s) {
            ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        }
        return s;
    } catch (...) {
        return {};
    }
}

template<typename Fn>
static bool with_tag_switched_(IndexManager& im,
                               const std::string& want_tag_upper,
                               Fn&& fn)
{
    if (!im.hasBackend()) {
        if (index_trace_enabled_()) {
            std::cout << "[INDEX TRACE] with_tag tag=" << want_tag_upper
                      << " fail=no-backend\n";
        }
        return false;
    }
    if (want_tag_upper.empty()) {
        if (index_trace_enabled_()) {
            std::cout << "[INDEX TRACE] with_tag fail=empty-tag\n";
        }
        return false;
    }

    std::string err;
    const std::string saved_tag = im.activeTag();

    if (!im.setTag(want_tag_upper, &err)) {
        if (index_trace_enabled_()) {
            std::cout << "[INDEX TRACE] setTag tag=" << want_tag_upper
                      << " fail=" << err
                      << " container=" << im.containerPath() << "\n";
        }
        return false;
    }

    bool ok = false;
    try {
        fn();
        ok = true;
    } catch (const std::exception& e) {
        ok = false;
        if (index_trace_enabled_()) {
            std::cout << "[INDEX TRACE] op tag=" << want_tag_upper
                      << " fail=" << e.what()
                      << " container=" << im.containerPath()
                      << " savedTag=" << saved_tag << "\n";
        }
    } catch (...) {
        ok = false;
        if (index_trace_enabled_()) {
            std::cout << "[INDEX TRACE] op tag=" << want_tag_upper
                      << " fail=unknown-exception"
                      << " container=" << im.containerPath()
                      << " savedTag=" << saved_tag << "\n";
        }
    }

    if (!saved_tag.empty() && saved_tag != want_tag_upper) {
        std::string restore_err;
        if (!im.setTag(saved_tag, &restore_err) && index_trace_enabled_()) {
            std::cout << "[INDEX TRACE] restoreTag tag=" << saved_tag
                      << " fail=" << restore_err
                      << " container=" << im.containerPath() << "\n";
        }
    } else if (saved_tag.empty()) {
        // Natural order (no tag) before the switch: put "no tag" back, or the
        // area is left on the last tag this write touched (STATUS tag=N).
        im.clearTag();
    }

    return ok;
}

} // anonymous namespace

IndexManager::DeleteSnapshot
IndexManager::capture_delete_snapshot_for_current_record() const
{
    DeleteSnapshot out;
    if (!backend_) return out;
    if (!area_.isOpen()) return out;

    try {
        // CDX/LMDB: one tag DB per field-backed tag. Capture all.
        //
        // DQ-0050 (2026-12-17 PT, owner "Fix it now"): walk the tags the container
        // DECLARES, not the field names. This loop used to try one tag per field,
        // named exactly like the field. A field longer than 10 bytes is tagged by its
        // descriptor token (ADDTAG resolves it; Cascade: CUSTOMER_C for
        // Customer_Code), so setTag refused every such name, the snapshot came back
        // empty for that tag, and REPLACE, buffered COMMIT, ODBC and x64base_sqld
        // writes left the LMDB keys where they were, with no message. Each tag
        // still finds its field through activeTagFieldIndex1 (the ONE resolver,
        // which accepts the token). When the tag directory cannot be read the old
        // field-name walk is kept, so nothing that worked before stops working.
        if (dynamic_cast<const CdxBackend*>(backend_.get()) != nullptr) {
            auto& self = const_cast<IndexManager&>(*this);
            std::vector<std::string> tags = cdx_tag_names_();
            if (tags.empty()) {
                for (const auto& def : area_.fields()) tags.push_back(to_upper_copy_ascii_(def.name));
            }

            for (const std::string& tag : tags) {
                if (tag.empty()) continue;

                with_tag_switched_(self, tag, [&]() {
                    Key key = self.buildActiveTagBaseKeyFromCurrentRecord();
                    if (!key.empty()) {
                        out.push_back(DeleteSnapshotEntry{tag, std::move(key)});
                    }
                });
            }
            return out;
        }

        // CNX: every tag in the container, not only the active order (WM-8a,
        // AIF-177, owner ruling OW7 "gold" 2026-12-04). CnxBackend::upsert and
        // erase work on whichever tag is selected, so switching to each tag in
        // turn maintains them all. Capturing only the active tag left every
        // other tag wrong after a direct REPLACE, and after a buffered COMMIT
        // with SET INDEXTXN ON, which then skipped the rebuild because the
        // index reported itself maintained. An ODBC connection usually has no
        // active order at all, so there it would have maintained nothing.
        if (dynamic_cast<const CnxBackend*>(backend_.get()) != nullptr) {
            auto& self = const_cast<IndexManager&>(*this);
            for (const std::string& name : listTags()) {
                const std::string tag = to_upper_copy_ascii_(name);
                if (tag.empty()) continue;

                with_tag_switched_(self, tag, [&]() {
                    Key key = self.buildActiveTagBaseKeyFromCurrentRecord();
                    if (!key.empty()) {
                        out.push_back(DeleteSnapshotEntry{tag, std::move(key)});
                    }
                });
            }
            return out;
        }

        // Any other single-active-tag backend: snapshot only the active tag.
        const std::string tag = activeTag();
        const Key key = buildActiveTagBaseKeyFromCurrentRecord();
        if (!tag.empty() && !key.empty()) {
            out.push_back(DeleteSnapshotEntry{tag, key});
        }
    } catch (...) {
        out.clear();
    }

    return out;
}

bool IndexManager::apply_delete_snapshot(const DeleteSnapshot& snap, RecNo rec)
{
    ++edits_;
    if (!backend_) return false;
    if (snap.empty()) return false;

    bool any = false;
    for (const auto& e : snap) {
        if (e.tag_upper.empty() || e.key.empty()) continue;

        const bool ok = with_tag_switched_(*this, e.tag_upper, [&]() {
            on_delete(e.key, rec);
        });

        if (ok) any = true;
    }
    return any;
}

// Emit only the tags whose key actually changed.
//
// The snapshots carry one entry per field-backed tag (see
// capture_delete_snapshot_for_current_record), so a single-field REPLACE on an
// N-tag table used to issue N deletes and N inserts -- 2N committed LMDB write
// transactions -- when at most one tag's key had moved. The old==new guard on
// on_replace() was never reachable from here, because this path calls
// on_delete()/on_append() directly rather than going through it.
//
// Diffing on the (tag, key) pair restores that guard for every caller of this
// function at once: REPLACE/CALCWRITE (via index_hooks), REPLACE_MULTI, and the
// buffered COMMIT apply all funnel here.
//
// Behavior deliberately given up: the old delete-all/insert-all was accidentally
// self-repairing, because on_append() is an upsert. A record whose index entry
// had gone missing got silently re-inserted by the next unrelated REPLACE. That
// no longer happens -- an unchanged tag is skipped, so a missing entry stays
// missing until REINDEX/REBUILD. This is a deliberate trade: paying 2N index
// writes on every record edit is an unacceptable price for an undocumented
// repair that also hid the failure it was repairing. The failure is now
// reported instead (see DbArea::replaceFieldStored).
//
// Return-value contract (load-bearing -- do not "simplify" to `any`):
// callers treat false as an index-maintenance failure and mark fields stale
// (see cmd_replace_multi.cpp). A record edit that touches no indexed field is a
// legitimate no-op, not a failure, and must report success. `any` alone cannot
// distinguish "nothing needed doing" from "everything failed", so success is
// tracked as "no attempted operation failed".
bool IndexManager::apply_replace_snapshot(const DeleteSnapshot& before,
                                          const DeleteSnapshot& after,
                                          RecNo rec)
{
    ++edits_;
    // No backend means there is no index to maintain, so the index is
    // vacuously consistent -- that is success, not failure.
    //
    // This must be true, not false. A manager is created by ensure_manager()
    // and stays in the registry for the life of the area; close() clears the
    // backend but leaves the manager attached. So an area that merely ran
    // LOCATE/FIND/SEEK once, or had SET ORDER TO issued, has an attached
    // manager with a null backend for the rest of the session. Returning false
    // there made every later REPLACE/CALCWRITE report "index update failed" on
    // a table with no index open.
    if (!backend_) return true;

    // wasStale() TRANSITION, not a bare read.
    //
    // A backend that cannot maintain incrementally does not fail: CnxBackend
    // and CdxNativeBackend upsert/erase are no-ops that set stale_ = true and
    // return normally (cnx_backend.cpp:521-533). So every loop below reports
    // ok, all_ok stays true, and the caller is told the index was maintained
    // when it was not. That silent path is the COMMON case for CNX/native CDX
    // -- the exceptional LMDB throw is the rare one.
    //
    // Reading wasStale() bare would be wrong: stale_ is also set when a load
    // FAILS (cnx_backend.cpp:396), so a table whose index never opened would
    // warn on every REPLACE forever. Only a false -> true transition ACROSS
    // this apply means "this operation left the index stale".
    const bool stale_before = backend_->wasStale();

    auto usable = [](const DeleteSnapshotEntry& e) {
        return !e.tag_upper.empty() && !e.key.empty();
    };

    auto same_entry = [](const DeleteSnapshotEntry& a,
                         const DeleteSnapshotEntry& b) {
        return a.tag_upper == b.tag_upper && a.key == b.key;
    };

    auto present_in = [&](const DeleteSnapshot& snap,
                          const DeleteSnapshotEntry& e) {
        for (const auto& other : snap) {
            if (usable(other) && same_entry(other, e)) return true;
        }
        return false;
    };

    bool all_ok = true;
    std::size_t emitted_del = 0;
    std::size_t emitted_ins = 0;
    std::size_t skipped = 0;
    std::string emitted_tags;   // trace only: which tags actually moved

    auto note_tag = [&emitted_tags](const std::string& tag, const char* op) {
        if (!emitted_tags.empty()) emitted_tags += ",";
        emitted_tags += op;
        emitted_tags += tag;
    };

    // Remove old keys that the after-image no longer carries.
    for (const auto& e : before) {
        if (!usable(e)) continue;
        if (present_in(after, e)) { ++skipped; continue; }  // unchanged tag

        ++emitted_del;
        const bool ok = with_tag_switched_(*this, e.tag_upper, [&]() {
            on_delete(e.key, rec);
        });

        if (index_trace_enabled_()) note_tag(e.tag_upper, ok ? "-" : "-FAIL:");
        if (!ok) all_ok = false;
    }

    // Insert new keys the before-image did not already carry.
    for (const auto& e : after) {
        if (!usable(e)) continue;
        if (present_in(before, e)) { ++skipped; continue; }  // already correct

        ++emitted_ins;
        const bool ok = with_tag_switched_(*this, e.tag_upper, [&]() {
            on_append(e.key, rec);
        });

        if (index_trace_enabled_()) note_tag(e.tag_upper, ok ? "+" : "+FAIL:");
        if (!ok) all_ok = false;
    }

    // Makes the diff measurable instead of inferred. Under the old delete-all/
    // insert-all this line would have read emitted_del=N emitted_ins=N skipped=0
    // for any N-tag table; the win is visible as skipped rising while emitted
    // stays at the number of tags whose key actually moved.
    // Did this apply leave the index stale? Only counts if the backend was NOT
    // already stale on entry -- see the note at stale_before.
    //
    // Reported through the SAME false return the exceptional path uses, so
    // replaceFieldStored sets err and REPLACE/CALCWRITE warn
    // "record written, but index update failed...; REINDEX/REBUILD needed."
    // That wording is accurate here rather than merely reused: the index was
    // not updated, and REINDEX/REBUILD is exactly the remedy for a backend
    // that only maintains by rebuilding.
    //
    // Note on volume: this fires on EVERY replace against a CNX or native-CDX
    // order, because every one of them genuinely leaves the index stale. That
    // is honest but repetitive. If it proves too noisy in practice the fix is
    // to throttle the MESSAGE (once per area per order), not to re-silence the
    // condition -- the silence is what this change exists to end.
    const bool left_stale = (!stale_before && backend_->wasStale());

    if (index_trace_enabled_()) {
        std::cout << "[INDEX TRACE] apply_replace rec=" << rec
                  << " before=" << before.size()
                  << " after=" << after.size()
                  << " emitted_del=" << emitted_del
                  << " emitted_ins=" << emitted_ins
                  << " skipped=" << skipped
                  << " ok=" << (all_ok ? "yes" : "no")
                  << " staleBefore=" << (stale_before ? "yes" : "no")
                  << " leftStale=" << (left_stale ? "yes" : "no")
                  << " tags=[" << emitted_tags << "]"
                  << "\n";
    }

    return all_ok && !left_stale;
}

bool IndexManager::apply_insert_snapshot(const DeleteSnapshot& snap,
                                         RecNo rec)
{
    ++edits_;
    if (!backend_) {
        if (index_trace_enabled_()) {
            std::cout << "[INDEX TRACE] apply_insert rec=" << rec
                      << " fail=no-backend\n";
        }
        return false;
    }
    if (snap.empty()) {
        if (index_trace_enabled_()) {
            std::cout << "[INDEX TRACE] apply_insert rec=" << rec
                      << " fail=empty-snapshot container=" << container_path_ << "\n";
        }
        return false;
    }

    bool any = false;

    if (index_trace_enabled_()) {
        std::cout << "[INDEX TRACE] apply_insert rec=" << rec
                  << " entries=" << snap.size()
                  << " container=" << container_path_
                  << " activeTag=" << activeTag() << "\n";
    }

    for (const auto& e : snap) {
        if (e.tag_upper.empty() || e.key.empty()) {
            if (index_trace_enabled_()) {
                std::cout << "[INDEX TRACE] insert skip tag=" << e.tag_upper
                          << " reason=empty-tag-or-key\n";
            }
            continue;
        }

        const bool ok = with_tag_switched_(*this, e.tag_upper, [&]() {
            on_append(e.key, rec);
        });

        if (index_trace_enabled_()) {
            std::cout << "[INDEX TRACE] insert tag=" << e.tag_upper
                      << " rec=" << rec
                      << " key_len=" << e.key.size()
                      << " key=\"" << key_preview_(e.key) << "\""
                      << " result=" << (ok ? "true" : "false")
                      << " activeTagNow=" << activeTag() << "\n";
        }

        if (ok) any = true;
    }

    if (index_trace_enabled_()) {
        std::cout << "[INDEX TRACE] apply_insert result="
                  << (any ? "true" : "false")
                  << " rec=" << rec << "\n";
    }

    return any;
}

// ---- Bulk write batching passthrough (CDX only) --------------------------
bool IndexManager::beginBulkWrite(std::string* err) {
    if (auto* cdx = dynamic_cast<CdxBackend*>(backend_.get())) {
        return cdx->beginBulk(err);
    }
    // NOTHING TO BEGIN IS SUCCESS, not failure.
    //
    // Corrected 2026-08-01. This used to return false with "bulk write not
    // supported by active backend", while commitBulkWrite() below returns TRUE
    // for the same backends ("nothing to commit for non-CDX backends") and
    // abortBulkWrite() is a no-op. Two of the three already treated absence of
    // transactions as a non-event; only begin treated it as an error.
    //
    // That asymmetry was invisible while the COMMIT gate read isCdx(), because
    // no non-CDX backend could reach here. When the gate became a capability
    // question (maintainsIncrementally) CNX qualified, reached this line, and
    // COMMIT died with "failed during index finalization" -- runtime-proven
    // 2026-08-01 by regression CNXBUF under DOTTALK_INDEX_TXN=1.
    //
    // Bulk write is a batching OPTIMISATION, not a correctness requirement: a
    // backend without transactions simply applies each mutation as it comes,
    // which is what CnxBackend::upsert/erase already do. Refusing to start a
    // transaction that was never needed denies maintenance to a backend that
    // can perform it.
    //
    // OPEN INDEX API follow-up, deliberately NOT done here: these three
    // functions dynamic_cast on the concrete type, which is the same shape the
    // capability work exists to remove. They should become virtuals on
    // IIndexBackend with no-op-success defaults, so a backend declares its own
    // batching support instead of being recognised by RTTI. Left as a separate
    // change because one in-flight design change at a time is enough.
    (void)err;
    return true;
}

bool IndexManager::commitBulkWrite(std::string* err) {
    if (auto* cdx = dynamic_cast<CdxBackend*>(backend_.get())) {
        return cdx->commitBulk(err);
    }
    return true; // nothing to commit for non-CDX backends
}

void IndexManager::abortBulkWrite() noexcept {
    if (auto* cdx = dynamic_cast<CdxBackend*>(backend_.get())) {
        cdx->abortBulk();
    }
}

bool IndexManager::replace_active_field_value(int field1,
                                              const std::string& old_value,
                                              const std::string& new_value,
                                              RecNo rec) {
    if (!backend_) return false;

    const std::string target_tag = field_name_upper_for_1based_(area_, field1);
    if (target_tag.empty()) return false;

    return with_tag_switched_(*this, target_tag, [&]() {
        const Key old_key = buildActiveTagBaseKeyFromString(old_value);
        const Key new_key = buildActiveTagBaseKeyFromString(new_value);
        on_replace(old_key, new_key, rec);
    });
}

bool IndexManager::append_active_field_value(int field1,
                                             const std::string& value,
                                             RecNo rec) {
    if (!backend_) return false;

    const std::string target_tag = field_name_upper_for_1based_(area_, field1);
    if (target_tag.empty()) return false;

    return with_tag_switched_(*this, target_tag, [&]() {
        const Key key = buildActiveTagBaseKeyFromString(value);
        on_append(key, rec);
    });
}

bool IndexManager::delete_active_field_value(int field1,
                                             const std::string& value,
                                             RecNo rec) {
    if (!backend_) return false;

    const std::string target_tag = field_name_upper_for_1based_(area_, field1);
    if (target_tag.empty()) return false;

    return with_tag_switched_(*this, target_tag, [&]() {
        const Key key = buildActiveTagBaseKeyFromString(value);
        on_delete(key, rec);
    });
}

std::optional<IndexManager::ActiveState> IndexManager::active() const {
    if (!backend_) return std::nullopt;
    ActiveState st;
    st.spec_.cdx = container_path_;
    st.spec_.tag = activeTag();
    return st;
}

bool IndexManager::set_active(const std::string& tagName) {
    std::string err;
    if (!backend_) {
        if (!load_for_table(area_.filename())) {
            return false;
        }
    }
    return setTag(tagName, &err);
}

std::vector<std::string> IndexManager::cdx_tag_names_() const {
    if (container_path_.empty()) return {};
    std::error_code ec;
    const fs::path p(container_path_);
    const auto size = fs::file_size(p, ec);
    if (ec) return {};
    const auto stamp = fs::last_write_time(p, ec);
    if (ec) return {};
    const std::int64_t stamp_n = static_cast<std::int64_t>(stamp.time_since_epoch().count());
    if (tagdir_path_ == container_path_ && tagdir_stamp_ == stamp_n && tagdir_size_ == size) {
        return tagdir_names_;
    }
    std::vector<std::string> names;
    cdxfile::CDXHandle* h = nullptr;
    if (cdxfile::open(container_path_, h) && h) {
        std::vector<cdxfile::TagInfo> tags;
        if (cdxfile::read_tagdir(h, tags)) {
            for (const auto& t : tags) {
                auto up = to_upper_copy_ascii_(t.name);
                if (!up.empty() && std::find(names.begin(), names.end(), up) == names.end())
                    names.push_back(std::move(up));
            }
        }
        cdxfile::close(h);
    }
    tagdir_path_ = container_path_;
    tagdir_stamp_ = stamp_n;
    tagdir_size_ = size;
    tagdir_names_ = names;
    return names;
}

std::vector<std::string> IndexManager::listTags() const {
    if (!backend_) return {};
    if (auto* cnx = dynamic_cast<const CnxBackend*>(backend_.get())) {
        return cnx->listTags();
    }
    if (dynamic_cast<const CdxBackend*>(backend_.get()) != nullptr && !container_path_.empty()) {
        // DQ-0050: the declared tags first (a tag may be a field's descriptor token).
        if (auto declared = cdx_tag_names_(); !declared.empty()) return declared;
        std::vector<std::string> out;
        try {
            const auto defs = area_.fields();
            out.reserve(defs.size());
            for (const auto& def : defs) {
                auto tag = to_upper_copy_ascii_(def.name);
                if (!tag.empty()) {
                    out.push_back(std::move(tag));
                }
            }
        } catch (...) {
            out.clear();
        }
        if (!out.empty()) return out;
    }
    std::vector<std::string> out;
    const auto t = activeTag();
    if (!t.empty()) out.push_back(t);
    return out;
}

static inline fs::path candidate_in_dir_(const fs::path& dir,
                                         const std::string& stem_upper,
                                         const std::string& ext_lower) {
    fs::path p = dir / stem_upper;
    p += ext_lower;
    return p;
}

bool IndexManager::load_for_table(const std::string& path_or_dbf) {
    std::string err;

    if (path_or_dbf.empty()) return false;

    fs::path p(path_or_dbf);
    const auto ext = to_upper_copy_ascii_(p.extension().string());

    if (ext == ".CDX") {
        return openCdx(p.string(), {}, &err);
    }
    if (ext == ".CNX") {
        return openCnx(p.string(), {}, &err);
    }

    if (ext == ".DBF" || ext.empty()) {
        fs::path dbf = p;
        if (ext.empty()) {
            dbf = fs::path(area_.dbfDir()) / p;
            dbf += ".dbf";
        }

        const auto stem_upper = to_upper_copy_ascii_(dbf.stem().string());

        std::vector<fs::path> cand_cdx;
        std::vector<fs::path> cand_cnx;

        if (!dbf.parent_path().empty()) {
            cand_cdx.push_back(candidate_in_dir_(dbf.parent_path(), stem_upper, ".cdx"));
            cand_cdx.push_back(candidate_in_dir_(dbf.parent_path() / "indexes", stem_upper, ".cdx"));
            cand_cnx.push_back(candidate_in_dir_(dbf.parent_path(), stem_upper, ".cnx"));
            cand_cnx.push_back(candidate_in_dir_(dbf.parent_path() / "indexes", stem_upper, ".cnx"));
        }
        cand_cdx.push_back(candidate_in_dir_(fs::path("indexes"), stem_upper, ".cdx"));
        cand_cnx.push_back(candidate_in_dir_(fs::path("indexes"), stem_upper, ".cnx"));

        if (!area_.dbfDir().empty()) {
            const auto base_upper = to_upper_copy_ascii_(area_.dbfBasename());
            cand_cdx.push_back(candidate_in_dir_(fs::path(area_.dbfDir()), base_upper, ".cdx"));
            cand_cdx.push_back(candidate_in_dir_(fs::path(area_.dbfDir()) / "indexes", base_upper, ".cdx"));
            cand_cnx.push_back(candidate_in_dir_(fs::path(area_.dbfDir()), base_upper, ".cnx"));
            cand_cnx.push_back(candidate_in_dir_(fs::path(area_.dbfDir()) / "indexes", base_upper, ".cnx"));
        }

        for (const auto& c : cand_cdx) {
            if (fs::exists(c)) return openCdx(c.string(), {}, &err);
        }
        for (const auto& c : cand_cnx) {
            if (fs::exists(c)) return openCnx(c.string(), {}, &err);
        }

        if (!cand_cdx.empty()) return openCdx(cand_cdx.front().string(), {}, &err);
        return false;
    }

    return openCdx(p.string(), {}, &err);
}

bool IndexManager::load_json(const std::string& inx_path) {
    std::string err;
    if (inx_path.empty()) return false;

    fs::path p(inx_path);
    const auto doc = read_all_text_(p);
    if (doc.empty()) {
        return false;
    }

    std::string cdx = json_string_value_(doc, "cdx");
    std::string tag = json_string_value_(doc, "tag");

    if (cdx.empty()) {
        cdx = (p.parent_path() / p.stem()).string() + ".cdx";
    }
    if (tag.empty()) {
        tag = p.stem().string();
    }

    if (ends_with_icase_(cdx, ".cnx")) {
        return openCnx(cdx, to_upper_copy_ascii_(tag), &err);
    }

    return openCdx(cdx, to_upper_copy_ascii_(tag), &err);
}

} // namespace xindex
