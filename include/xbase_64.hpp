// @dottalk.file v1
// subsystem: include
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// xbase_64.hpp
// x64 dialect expansion layer.
//
// Metadata authority phase:
// - xbase.hpp remains neutral and stores only resolved runtime truth.
// - xbase_vfp.hpp remains the classic/VFP descriptor bridge.
// - xbase_64.hpp owns x64 extension structures, x64 vector metadata,
//   fallback descriptor policy, and name resolution.
// - 10-byte DBF/VFP descriptor names remain compatibility fallback tokens.
// - Optional X64M metadata blocks may carry authoritative table/field names.
// - Missing metadata falls back to descriptor tokens; invalid x64 structural
//   headers still fail rather than pretending to be x32.

#pragma once

#include "xbase_vfp.hpp"
#include "dottalk/build_vectors.hpp"   // AIF-044 x64 name-policy vectors

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace xbase {

// -----------------------------------------------------------------------------
// X64 VERSION BYTE
// -----------------------------------------------------------------------------
constexpr uint8_t DBF_VERSION_64 = 0x64;

// -----------------------------------------------------------------------------
// X64 LARGE HEADER EXTENSION (64 bytes)
// -----------------------------------------------------------------------------
//
// autoq_next WAS RESERVED AND UNWIRED UNTIL 2026-12-25 PT. It is now LIVE for
// one question only: the next number of the table's one-field PRIMARY key
// (AUTOINC plan, x64 step; DBF64_FLAG_AUTOQ_LIVE below). The three parts this
// note asked for land together: the consumer is row_key_plan.cpp
// (identity_next), the increment happens under the append lock or commit
// fence that every minting path already holds, and the store-back is
// DbArea::storeAutoQNext64 (dbf_file.cpp), patched at its own offsetof. The
// sentinel hazard is closed by the flag: without it the slot means nothing
// (the 1 written at create and the 0 of the in-memory reset are both ignored),
// and with it the stored value is always >= 1. PACK and ZAP copy the header
// block, so the counter survives them; PACK also raises it to the highest key
// it saw. WORKSPACE NEW's WS_ID ladder below is unchanged.
//
// What follows is the note as it stood before the slot was wired.
// autoq_next IS RESERVED AND DELIBERATELY UNWIRED.
// Steward ruling R119, 2026-08-24 (AIF-078 lane). This is a decision, not an
// oversight, and it is written here so the next reader does not have to
// rediscover it.
//
// MEASURED POPULATION -- the whole of it, `grep -rn autoq src include`:
//   dbf_create.cpp   writes the constant 1, once, at create
//   this file        hydrates it at open -> DbArea::setAutoQNext64
//   xbase.hpp        setter and getter, plus the _autoq_next64 member
//   dbarea.cpp       resets the member to 0
//   cmd_workspace.cpp  three comments, and nothing else
// autoQNext64() has ZERO callers. The value travels from disk into memory
// and dies there.
//
// WHY IT STAYS THAT WAY. The question this slot would answer -- "what is the
// next id" -- is already answered. WORKSPACE NEW allocates max(WS_ID)+1 under
// a FLOCK (cmd_workspace.cpp), which self-heals after a hand-edited row. Make
// the header authoritative too and one question has two ladders, which is the
// defect, not the feature. VFP autoincrement fields keep their own counter, in
// the field descriptor (src/xbase/vfp_autoinc.cpp, 2026-12-30).
//
// TO MAKE IT LIVE, IF THAT DAY COMES. All three, in one lane, under a claimed
// AIF number -- piecemeal is the only combination that silently reissues
// identities:
//   1. A CONSUMER. Something must read autoQNext64() and use the value. There
//      is no such caller today, so the store-back alone would write a number
//      nobody asks for.
//   2. AN INCREMENT under the same lock the consumer allocates under, so two
//      writers cannot draw the same value.
//   3. A STORE-BACK. The idiom already exists: the append path in
//      dbf_file.cpp patches record_count in place at
//      sizeof(VfpHeader) + offsetof(LargeHeaderExtension, record_count)
//      rather than rewriting the 32-byte header, precisely so dialect tail
//      bytes are not clobbered. autoq_next takes the same shape at its own
//      offsetof. This is the EASY third; do not let it be the first.
// HAZARD FOR WHOEVER WIRES IT: the on-disk floor is 1 (create) but the
// in-memory reset is 0 (dbarea.cpp). A store-back that ships the reset value
// writes a 0 the format never means. Reconcile the two sentinels BEFORE
// anything writes.
//
// UNTIL THEN: this slot must not gate a PACK. See the WsPurgeResult block in
// cmd_workspace.cpp -- a pack that renumbers without a live sequence reissues
// WS_IDs, and it does so without printing anything.
//
#pragma pack(push, 1)
struct LargeHeaderExtension {
    uint64_t record_count;     // total records (64-bit)
    uint64_t data_start_64;    // data section offset
    uint64_t record_size_64;   // bytes per record
    uint64_t autoq_next;       // next one-field PRIMARY key number when DBF64_FLAG_AUTOQ_LIVE (see above)
    uint32_t table_flags;      // x64 table capability flags
    uint32_t null_bitmap_bytes; // width of the trailing NULL bitmap (AIF-169 P1);
                                // was `reserved32`, always written as 0, and
                                // must be 0 unless DBF64_FLAG_HAS_NULL_BITMAP
    uint64_t write_generation; // columnar C1a (CS-d, 2026-12-18 PT): +1 once
                               // per session that writes row bytes (first
                               // write), and once per whole-file rewrite
                               // (PACK, ZAP, ...). Was reserved[0], always 0,
                               // so older tables read as generation 0 and
                               // older exes leave it alone. A column copy
                               // (.xcol) built at generation G is stale once
                               // this differs from G.
    uint64_t protect_change;   // DBF64_FLAG_PROTECTED: the permission that changing this table
    uint64_t protect_read;     // takes, and the one that reading takes (0 = none). Were
                               // reserved[2], always 0. See xbase/table_protect.hpp.
};
#pragma pack(pop)

static_assert(sizeof(LargeHeaderExtension) == 64,
              "LargeHeaderExtension must be exactly 64 bytes");

// Base 32-byte header + 64-byte x64 extension. Field descriptors still begin
// immediately after this prelude in the current compatibility geometry.
constexpr uint16_t LARGE_HEADER_SIZE =
    32 + static_cast<uint16_t>(sizeof(LargeHeaderExtension));

// -----------------------------------------------------------------------------
// OPTIONAL X64 METADATA LOCATOR / VECTOR METADATA BLOCK
//
// X64MetaLocator is reserved for a later locator geometry. The current metadata
// authority phase stores X64M immediately after the descriptor terminator and
// before record data, with data_start_64/header_size pointing after X64M.
// -----------------------------------------------------------------------------
#pragma pack(push, 1)
struct X64MetaLocator {
    uint64_t meta_offset;   // absolute file offset of metadata block
    uint32_t meta_length;   // metadata block length in bytes
    uint16_t meta_version;  // metadata sub-format version
    uint16_t meta_flags;    // reserved
};
#pragma pack(pop)

static_assert(sizeof(X64MetaLocator) == 16,
              "X64MetaLocator must be exactly 16 bytes");

#pragma pack(push, 1)
struct X64MetaHeader {
    char     magic[4];            // "X64M"
    uint16_t version;             // metadata version
    uint16_t flags;               // policy / reserved

    uint32_t total_length;        // total metadata block length in bytes

    uint32_t table_name_offset;   // relative to string_pool_offset
    uint16_t table_name_length;   // bytes
    uint16_t reserved0;

    uint32_t field_entry_offset;  // relative to metadata block start
    uint32_t field_count;         // number of X64FieldNameEntry records

    uint32_t string_pool_offset;  // relative to metadata block start
    uint32_t string_pool_length;  // bytes

    uint32_t checksum;            // optional; zero if unused
    uint32_t reserved1;
};
#pragma pack(pop)

static_assert(sizeof(X64MetaHeader) == 44,
              "X64MetaHeader must be exactly 44 bytes");

#pragma pack(push, 1)
struct X64FieldNameEntry {
    uint32_t field_index;   // 1-based field index
    uint32_t name_offset;   // relative to string_pool_offset
    uint16_t name_length;   // bytes
    uint16_t flags;         // reserved / policy
};
#pragma pack(pop)

static_assert(sizeof(X64FieldNameEntry) == 12,
              "X64FieldNameEntry must be exactly 12 bytes");

#pragma pack(push, 1)
struct X64FieldMetaEntry {
    uint32_t field_index;   // 1-based field index
    uint32_t name_offset;   // relative to string_pool_offset
    uint16_t name_length;   // bytes
    uint16_t flags;         // reserved / policy
    uint32_t field_length;  // authoritative runtime field length in bytes
};
#pragma pack(pop)

static_assert(sizeof(X64FieldMetaEntry) == 16,
              "X64FieldMetaEntry must be exactly 16 bytes");

} // namespace xbase

// AIF-186 (ruling M-b): the generated little-endian codec for the five records
// above (spec src/formats/spec/x64_header.json). Every read and write of them
// goes through xbase::disk::decode / encode / read / write -- never a raw read
// into the struct or a memcpy, which are host byte order and wrong on a
// big-endian machine. The structs stay, as in-memory carriers.
#include "xbase/formats/x64_header.gen.hpp"

namespace xbase {

// -----------------------------------------------------------------------------
// X64 TABLE FLAGS
// -----------------------------------------------------------------------------
constexpr uint32_t DBF64_FLAG_HAS_MEMO              = 0x00000001;
constexpr uint32_t DBF64_FLAG_HAS_RECID_PK          = 0x00000002;
constexpr uint32_t DBF64_FLAG_STRICT_FALLBACK_NAMES = 0x00000004;
constexpr uint32_t DBF64_FLAG_HAS_META_BLOCK        = 0x00000008;

// AIF-169 P1 -- x64 NATIVE NULL (docs/maintenance/DESIGN_X64_NATIVE_NULL_V1.md,
// sections 3.1-3.4 and the section 9 rulings).
//
// Set when at least one field is declared NULL. Each record then ends with a
// bitmap of LargeHeaderExtension::null_bitmap_bytes bytes, placed AFTER the
// last field, so record_size_64 = 1 + sum(field lengths) + null_bitmap_bytes.
// Bit k (LSB first, byte 0 first) belongs to the k-th field whose X64M entry
// carries X64_FIELD_FLAG_NULLABLE, counting in field order. There is no hidden
// `_NullFlags` column and no varlength ("full") bit: Varchar is its own lane.
//
// WHY A TABLE FLAG AND NOT ONLY THE PER-FIELD BIT. A binary that predates this
// flag refuses the table ("unknown bits") instead of reading the bitmap bytes
// as if the record ended at the last field. The trailing bytes are harmless to
// such a reader today, but a NULL it cannot see is a value it would report as
// blank -- the silent shape. Refusing is the only honest answer it can give.
constexpr uint32_t DBF64_FLAG_HAS_NULL_BITMAP       = 0x00000010;

// DQ-0084 B0 -- x64 BLOB (docs/maintenance/X64_BLOB_TYPE_SCOPING_V1.md, B-c).
// Set when at least one field is type W (BLOB, an 8-byte DTX object id whose
// object is Binary). WHY A TABLE FLAG: measured 2026-12-18 on the build before
// this one (Linux, development 8aed61b), a W(8) descriptor on an x64 table
// OPENED WITHOUT COMPLAINT, read the eight id bytes as character text,
// REPLACE wrote text over them, and PACK reported "Sidecar(s): none" -- the
// .dtx was stranded. Every binary that predates this flag now refuses the
// table ("unknown bits") instead of doing that.
constexpr uint32_t DBF64_FLAG_HAS_BLOB              = 0x00000020;

// AUTOINC plan, x64 step (owner 2026-12-25 PT: "yes" to the counter behind
// the one-field primary key, and card "Old programs refuse it"). Set the first
// time a number is drawn from LargeHeaderExtension::autoq_next. From then on
// autoq_next is the next number the one-field PRIMARY key hands out, and every
// writer must advance it. A binary that predates this flag finds the next
// number by reading the table and would leave the counter behind, so it refuses
// the table ("unknown bits") rather than let the counter fall behind and hand
// out a number already in use. Cleared when the PRIMARY designation moves.
constexpr uint32_t DBF64_FLAG_AUTOQ_LIVE            = 0x00000040;

// Set when protect_change and protect_read mean something: whoever changes, or also
// reads, this table needs a permission (xbase/table_protect.hpp). A binary that predates
// the flag would let anybody change the table, so it refuses the table ("unknown bits").
constexpr uint32_t DBF64_FLAG_PROTECTED             = 0x00000080;

// -----------------------------------------------------------------------------
// X64 MEMO STORAGE CONTRACT -- TWO CONVENTIONS ON ONE FORMAT
// -----------------------------------------------------------------------------
// Measured 2026-10-20. Recorded here because DBF64_FLAG_HAS_MEMO above is the
// flag everyone reaches for and IT DOES NOT ANSWER THE QUESTION THAT MATTERS.
//
// THE FLAG SAYS A TABLE HAS MEMO. THE FIELD WIDTH SAYS HOW TO READ IT.
//
//   M(8)   xbase::X64_MEMO_FIELD_LEN      a raw little-endian uint64 OBJECT ID.
//          DbArea::loadFieldsFromBuffer and DbArea::decodeFieldFromBuffer read
//          the eight bytes and hand callers std::to_string(object_id), or an
//          empty string when the id is 0. The .dtx sidecar store resolves that
//          id to a payload. The write-back path turns the text back into eight
//          raw bytes, so the READ and the WRITE must agree about the width.
//
//   M(16)  xbase::X64_MEMO_REF_TOKEN_LEN  a 16-hex MemoRef TOKEN, stored and
//          read LIKE A CHARACTER FIELD through the field-type codec. No object
//          id is involved and no store is consulted. cmd_workspace.cpp mints
//          these for the WORKSPACES catalog's SNAPSHOT column.
//
// CONSEQUENCES THAT HAVE EACH COST A DEFECT:
//
//   * THE TOKENS TRAVEL AND THE STORE DOES NOT. An M(16) token lives in the
//     record bytes, so any DBF-only copy -- a backup table, a flavour
//     conversion, a plain PACK rewrite -- carries the tokens while the .dtx
//     stays with the original. The copy's tokens then resolve against nothing.
//
//   * MemoKind IS { NONE, FPT, DBT } (include/xbase.hpp). THERE IS NO DTX KIND,
//     so `memoKind() != NONE` never fires for an x64 memo table and cannot be
//     used to ask "does this table have a sidecar store".
//
//   * THE ATTACH PATH TESTS THE TYPE ONLY. cmd_use.cpp tests `f.type == 'M' ||
//     f.type == 'm'` with no width test, so the engine opens a real MemoStore
//     for an M(16) table and every consumer downstream then refuses to read it.
//     ONE INCONSISTENCY, NOT TWO DESIGNS.
//
//   * PACK and MEMO GC REFUSE a memo width they cannot decode rather than
//     taking the plain path, because the plain path rewrites the DBF and leaves
//     the sidecar untouched -- stranding every payload the removed rows named:
//     unreachable, still on disk, and not collectable afterwards.
//
// ASK THE OWNER, NOT THE TYPE LETTER. xbase/x64_memo_slot.hpp holds the one
// predicate -- x64_memo_slot_kind() -> None / ObjectId8 / RefToken16 /
// UnknownWidth -- and R149 makes that ownership a rule a gate enforces. Twelve
// private copies of it existed before 2026-10-20 and every body was identical,
// which is the hazard rather than the comfort.

// -----------------------------------------------------------------------------
// X64 PER-FIELD META FLAGS -- X64FieldMetaEntry.flags
// -----------------------------------------------------------------------------
//
// The 16-bit `flags` word has been in X64FieldMetaEntry since the format was
// defined, written as a hardcoded zero and read by nobody. AIF-156 gives it its
// first meaning, because the x64 header is SELF-DESCRIBING: it already carries
// the table's logical name, its field names and the authoritative field
// lengths, so the key designation belongs there too rather than in a
// process-local map that forgets it at exit.
//
// AN OLDER BINARY READS THIS AS ZERO AND ENFORCES NOTHING, SILENTLY. That is
// inherent in giving a previously-ignored field a meaning, and it is the reason
// DBF64_FLAG_HAS_RECID_PK exists on the TABLE flags as the coarse summary: an
// old reader comparing against DBF64_KNOWN_TABLE_FLAGS can at least see that a
// table claims a key it does not understand, which is a question a per-field
// bit can never raise.
constexpr uint16_t X64_FIELD_FLAG_PRIMARY = 0x0001;

// AIF-169 P1. The field was declared NULL and owns one bit of the trailing
// null bitmap (see DBF64_FLAG_HAS_NULL_BITMAP). X64M IS THE AUTHORITY; the
// descriptor's byte-18 0x02 is written as a courtesy mirror for VFP-shaped
// readers, and a reader that finds the two disagreeing refuses the table.
// A PRIMARY field may never also be NULLABLE: a key that can be NULL is not a
// key.
constexpr uint16_t X64_FIELD_FLAG_NULLABLE = 0x0002;

// DQ-0149 K1 (2026-12-23 PT, owner rulings K-a..K-k, "go for multi-field").
// A PRIMARY key of 2..15 fields: every part carries X64_FIELD_FLAG_PRIMARY
// and its position in the key, 1..15, in these four bits. A ONE-FIELD key is
// written exactly as before (PRIMARY, position 0), so every table that has a
// key today keeps its bytes and older binaries still open it; position 0 is
// read as "the one-field key, which is also the table's number generator"
// (ruling K-b: PRIMARY + IDENTITY). An older binary refuses a table with a
// composite key (unknown bits), which is the point: it would otherwise read
// one part as the whole key.
constexpr uint16_t X64_FIELD_KEYSEQ_MASK  = 0x00F0;
constexpr unsigned X64_FIELD_KEYSEQ_SHIFT = 4;
constexpr unsigned X64_PRIMARY_KEY_MAX_PARTS = 15;

constexpr uint16_t X64_KNOWN_FIELD_FLAGS =
    X64_FIELD_FLAG_PRIMARY | X64_FIELD_FLAG_NULLABLE | X64_FIELD_KEYSEQ_MASK;

// Position of this field in a composite primary key, 1..15; 0 for a field that
// is not a part of one (including the one-field key's own field).
inline unsigned x64_field_key_seq(uint16_t field_flags) noexcept {
    return static_cast<unsigned>((field_flags & X64_FIELD_KEYSEQ_MASK) >> X64_FIELD_KEYSEQ_SHIFT);
}

inline bool x64_field_is_primary(uint16_t field_flags) noexcept {
    return (field_flags & X64_FIELD_FLAG_PRIMARY) != 0;
}

inline bool x64_field_is_nullable(uint16_t field_flags) noexcept {
    return (field_flags & X64_FIELD_FLAG_NULLABLE) != 0;
}

// Width in bytes of a bitmap holding `nullable_count` bits.
constexpr uint64_t x64_null_bitmap_bytes_for(uint64_t nullable_count) noexcept {
    return (nullable_count + 7u) / 8u;
}

constexpr uint32_t DBF64_KNOWN_TABLE_FLAGS =
    DBF64_FLAG_HAS_MEMO |
    DBF64_FLAG_HAS_RECID_PK |
    DBF64_FLAG_STRICT_FALLBACK_NAMES |
    DBF64_FLAG_HAS_META_BLOCK |
    DBF64_FLAG_HAS_NULL_BITMAP |
    DBF64_FLAG_HAS_BLOB |
    DBF64_FLAG_AUTOQ_LIVE |
    DBF64_FLAG_PROTECTED;

// -----------------------------------------------------------------------------
// X64 NAMING / VECTOR CONTRACT
// -----------------------------------------------------------------------------
// x64 name policy now derives from the build-vector authority (AIF-044); values preserved.
constexpr uint16_t X64_TABLE_NAME_LENGTH      = dottalk::build::x64::table_name_default; // was 128
constexpr uint16_t X64_FIELD_NAME_LENGTH      = dottalk::build::x64::field_name_default; // was 128
constexpr uint16_t X64_TABLE_NAME_LENGTH_MAX  = dottalk::build::x64::table_name_max;     // was 256
constexpr uint16_t X64_FIELD_NAME_LENGTH_MAX  = dottalk::build::x64::field_name_max;     // was 256
// Format-fixed (DBF/VFP descriptor compatibility) -- NOT a build vector; stays source-owned.
constexpr uint16_t X64_FALLBACK_FIELD_TOKEN_BYTES = 10; // DBF/VFP fallback token

// -----------------------------------------------------------------------------
// Policy helpers
// -----------------------------------------------------------------------------
inline bool x64_table_name_fits(std::size_t bytes) noexcept {
    return bytes <= X64_TABLE_NAME_LENGTH_MAX;   // allow up to the ceiling
}

inline bool x64_field_name_fits(std::size_t bytes) noexcept {
    return bytes <= X64_FIELD_NAME_LENGTH_MAX;   // allow up to the ceiling
}

inline std::string x64_fallback_field_token(const std::string& name)
{
    if (name.size() <= X64_FALLBACK_FIELD_TOKEN_BYTES) return name;
    return name.substr(0, X64_FALLBACK_FIELD_TOKEN_BYTES);
}

inline std::string x64_descriptor_field_token(const std::string& name)
{
    return x64_fallback_field_token(name);
}

inline bool x64_has_name_vector_metadata(uint32_t table_flags) noexcept
{
    return (table_flags & DBF64_FLAG_HAS_META_BLOCK) != 0;
}

inline uint16_t x64_effective_table_name_length(uint32_t table_flags) noexcept
{
    (void)table_flags;
    return X64_TABLE_NAME_LENGTH;
}

inline uint16_t x64_effective_field_name_length(uint32_t table_flags) noexcept
{
    (void)table_flags;
    return X64_FIELD_NAME_LENGTH;
}

inline bool x64_should_use_descriptor_name_fallback(uint32_t table_flags) noexcept
{
    return !x64_has_name_vector_metadata(table_flags);
}

inline std::uint16_t x64_compatible_u16_mirror(std::uint64_t value) noexcept
{
    return (value > static_cast<std::uint64_t>(std::numeric_limits<std::uint16_t>::max()))
        ? std::numeric_limits<std::uint16_t>::max()
        : static_cast<std::uint16_t>(value);
}

inline bool x64_compatible_u16_matches(std::uint16_t mirror, std::uint64_t wide) noexcept
{
    if (mirror == 0) {
        return true;
    }

    if (wide <= static_cast<std::uint64_t>(std::numeric_limits<std::uint16_t>::max())) {
        return mirror == static_cast<std::uint16_t>(wide);
    }

    return mirror == std::numeric_limits<std::uint16_t>::max();
}

inline std::string x64_resolve_field_name_or_fallback(uint32_t table_flags,
                                                      const std::string& metadata_name,
                                                      const std::string& fallback_name)
{
    if (x64_has_name_vector_metadata(table_flags) && !metadata_name.empty() &&
        x64_field_name_fits(metadata_name.size())) {
        return metadata_name;
    }
    return fallback_name;
}

// -----------------------------------------------------------------------------
// X64M metadata helpers
// -----------------------------------------------------------------------------
inline std::vector<char> x64_build_name_metadata(const std::string& table_name,
                                                 const std::vector<std::string>& field_names,
                                                 const std::vector<std::uint32_t>& field_lengths = {},
                                                 const std::vector<std::uint16_t>& field_flags = {})
{
    struct PendingFieldMeta {
        uint32_t field_index{};
        std::string name;
        uint32_t field_length{};
        uint16_t flags{};
    };

    const bool use_table_name = !table_name.empty() && x64_table_name_fits(table_name.size());

    std::vector<PendingFieldMeta> pending;
    pending.reserve(field_names.size());

    for (std::size_t i = 0; i < field_names.size(); ++i) {
        const std::string& name = field_names[i];
        if (name.empty()) continue;
        if (!x64_field_name_fits(name.size())) continue;

        const std::uint32_t len =
            (i < field_lengths.size()) ? field_lengths[i] : 0u;

        const std::uint16_t fl =
            (i < field_flags.size()) ? field_flags[i] : std::uint16_t{0};

        pending.push_back(PendingFieldMeta{static_cast<uint32_t>(i + 1), name, len, fl});
    }

    if (!use_table_name && pending.empty()) {
        return {};
    }

    const uint32_t entry_offset = static_cast<uint32_t>(sizeof(X64MetaHeader));
    const uint32_t field_count = static_cast<uint32_t>(pending.size());
    const uint32_t string_pool_offset =
        entry_offset + field_count * static_cast<uint32_t>(sizeof(X64FieldMetaEntry));

    std::vector<char> string_pool;
    string_pool.reserve((use_table_name ? table_name.size() : 0) + field_names.size() * 16);

    uint32_t table_name_offset = 0;
    uint16_t table_name_length = 0;
    if (use_table_name) {
        table_name_offset = static_cast<uint32_t>(string_pool.size());
        table_name_length = static_cast<uint16_t>(table_name.size());
        string_pool.insert(string_pool.end(), table_name.begin(), table_name.end());
    }

    std::vector<X64FieldMetaEntry> entries;
    entries.reserve(pending.size());

    for (const auto& p : pending) {
        X64FieldMetaEntry e{};
        e.field_index = p.field_index;
        e.name_offset = static_cast<uint32_t>(string_pool.size());
        e.name_length = static_cast<uint16_t>(p.name.size());
        e.flags = p.flags;
        e.field_length = p.field_length;
        string_pool.insert(string_pool.end(), p.name.begin(), p.name.end());
        entries.push_back(e);
    }

    const uint32_t total_length =
        string_pool_offset + static_cast<uint32_t>(string_pool.size());

    X64MetaHeader mh{};
    mh.magic[0] = 'X';
    mh.magic[1] = '6';
    mh.magic[2] = '4';
    mh.magic[3] = 'M';
    mh.version = 2;
    mh.flags = 0;
    mh.total_length = total_length;
    mh.table_name_offset = table_name_offset;
    mh.table_name_length = table_name_length;
    mh.reserved0 = 0;
    mh.field_entry_offset = entry_offset;
    mh.field_count = field_count;
    mh.string_pool_offset = string_pool_offset;
    mh.string_pool_length = static_cast<uint32_t>(string_pool.size());
    mh.checksum = 0;
    mh.reserved1 = 0;

    std::vector<char> out(total_length, 0);
    disk::encode(mh, reinterpret_cast<unsigned char*>(out.data()));
    for (std::size_t i = 0; i < entries.size(); ++i) {
        disk::encode(entries[i], reinterpret_cast<unsigned char*>(out.data()) + entry_offset +
                                     i * disk::kX64FieldMetaEntrySize);
    }
    if (!string_pool.empty()) {
        std::memcpy(out.data() + string_pool_offset,
                    string_pool.data(),
                    string_pool.size());
    }

    return out;
}

inline void x64_apply_name_metadata(DbArea& area,
                                    const std::vector<char>& block,
                                    std::string* why = nullptr)
{
    auto fail = [&](const char* msg) {
        if (why) *why = msg;
        throw std::runtime_error(std::string("Invalid x64 metadata block: ") + msg);
    };

    if (block.size() < sizeof(X64MetaHeader)) {
        fail("block shorter than X64MetaHeader");
    }

    X64MetaHeader mh{};
    disk::decode(reinterpret_cast<const unsigned char*>(block.data()), mh);

    if (std::memcmp(mh.magic, "X64M", 4) != 0) {
        fail("missing X64M magic");
    }
    if (mh.version != 1 && mh.version != 2) {
        fail("unsupported X64M version");
    }
    if (mh.total_length > block.size()) {
        fail("total_length exceeds available block bytes");
    }
    if (mh.string_pool_offset > mh.total_length ||
        mh.string_pool_length > mh.total_length - mh.string_pool_offset) {
        fail("string pool is out of range");
    }
    if (mh.field_entry_offset > mh.total_length) {
        fail("field entry offset is out of range");
    }
    const std::size_t entry_size =
        (mh.version == 1) ? sizeof(X64FieldNameEntry) : sizeof(X64FieldMetaEntry);
    const uint64_t entries_bytes =
        static_cast<uint64_t>(mh.field_count) * static_cast<uint64_t>(entry_size);
    if (entries_bytes > mh.total_length - mh.field_entry_offset) {
        fail("field entries exceed metadata block");
    }

    auto read_string = [&](uint32_t off, uint32_t len) -> std::string {
        if (len == 0) return {};
        if (off > mh.string_pool_length || len > mh.string_pool_length - off) {
            fail("string reference is out of range");
        }
        const char* base = block.data() + mh.string_pool_offset + off;
        return std::string(base, base + len);
    };

    if (mh.table_name_length != 0) {
        std::string table = read_string(mh.table_name_offset, mh.table_name_length);
        // READ accepts any stored name (table_name_length is uint16): the
        // TABLE_NAME_MAX cap governs what a build CREATES, so a table written
        // by a build with a larger cap still opens with its own name
        // (2026-12-15 PT, file-system name budget; the cap moved 256 -> 192).
        if (!table.empty()) {
            area.setLogicalName(std::move(table));
        }
    }

    for (uint32_t i = 0; i < mh.field_count; ++i) {
        uint32_t field_index = 0;
        uint32_t name_offset = 0;
        uint16_t name_length = 0;
        uint32_t field_length = 0;
        uint16_t meta_flags = 0;

        const std::size_t pos = static_cast<std::size_t>(mh.field_entry_offset) +
                                static_cast<std::size_t>(i) * entry_size;

        if (mh.version == 1) {
            X64FieldNameEntry e{};
            disk::decode(reinterpret_cast<const unsigned char*>(block.data()) + pos, e);
            field_index = e.field_index;
            name_offset = e.name_offset;
            name_length = e.name_length;
        } else {
            X64FieldMetaEntry e{};
            disk::decode(reinterpret_cast<const unsigned char*>(block.data()) + pos, e);
            field_index = e.field_index;
            name_offset = e.name_offset;
            name_length = e.name_length;
            field_length = e.field_length;
            // Carried through from 2026-09-07. Until then this word was read
            // into a local and dropped on the floor, which is why the PRIMARY
            // designation had nowhere durable to live. Version 1 entries
            // (X64FieldNameEntry) have a flags word too, but it has never been
            // written as anything but zero, so it is left alone rather than
            // given a meaning retroactively.
            meta_flags = e.flags;
            // FAIL CLOSED ON A FLAG THIS BINARY DOES NOT KNOW. A per-field bit
            // with a meaning we cannot see is a rule we would not enforce, in
            // silence -- the same reasoning DBF64_KNOWN_TABLE_FLAGS applies to
            // the table flags. Every writer to date has written only
            // X64_KNOWN_FIELD_FLAGS, so no existing table is refused by this.
            if ((meta_flags & static_cast<uint16_t>(~X64_KNOWN_FIELD_FLAGS)) != 0) {
                fail("field entry carries unknown flag bits");
            }
            // DQ-0149 K1: a key position means nothing without the PRIMARY bit.
            if (x64_field_key_seq(meta_flags) != 0 && !x64_field_is_primary(meta_flags)) {
                fail("field entry carries a key position without the PRIMARY bit");
            }
        }

        if (field_index == 0 || field_index > static_cast<uint32_t>(area.fieldCount())) {
            fail("field entry index is out of range");
        }

        std::string name = read_string(name_offset, name_length);
        if (!name.empty() && x64_field_name_fits(name.size())) {
            area.setFieldName(static_cast<int>(field_index), std::move(name));
        }

        if (field_length != 0) {
            area.setFieldLength(static_cast<int>(field_index), field_length);
        }

        // Unconditional: zero is a real answer here ("no designation"), so a
        // guard on non-zero would leave a stale flag standing after one is
        // cleared.
        area.setFieldX64Flags(static_cast<int>(field_index), meta_flags);
    }

    // DQ-0149 K1: the PRIMARY bits must describe ONE key. Either none, one
    // field at position 0 (the one-field key), or 2..15 fields holding
    // positions 1..N exactly once each. Anything else is a header this binary
    // cannot read as a key, so it refuses the table rather than guess.
    {
        const int nf = area.fieldCount();
        int legacy = 0, parts = 0;
        uint32_t seen = 0;
        for (int f = 1; f <= nf; ++f) {
            const uint16_t fl = area.fieldX64Flags(f);
            if (!x64_field_is_primary(fl)) continue;
            const unsigned seq = x64_field_key_seq(fl);
            if (seq == 0) { ++legacy; continue; }
            if ((seen >> seq) & 1u) fail("two fields hold the same primary key position");
            seen |= (1u << seq);
            ++parts;
        }
        if (legacy > 1) fail("more than one field carries the one-field PRIMARY mark");
        if (legacy == 1 && parts > 0) fail("a one-field PRIMARY mark beside a multi-field key");
        if (parts == 1) fail("a multi-field primary key with only one part");
        if (parts > 0 && seen != (((1u << (parts + 1)) - 1u) & ~1u)) {
            fail("the primary key positions are not 1..N");
        }
    }

    if (why) why->clear();
}

// -----------------------------------------------------------------------------
// 0x64 LOADER
// -----------------------------------------------------------------------------
namespace x64_loader {

inline bool validate_large_header_extension(const VfpHeader& vh,
                                            const LargeHeaderExtension& ext,
                                            std::string* why = nullptr)
{
    auto fail = [&](const char* msg) {
        if (why) {
            *why = msg;
        }
        return false;
    };

    if (vh.version != DBF_VERSION_64) {
        return fail("x64 compatible header version byte is not 0x64");
    }

    // x64 extension values are authoritative. Do not silently fall back to
    // the compatible 16-bit header values, because that masks damaged or
    // diminished x64 metadata.
    if (ext.data_start_64 < LARGE_HEADER_SIZE) {
        return fail("x64 data_start_64 is before the field descriptor area");
    }

    if (ext.record_size_64 == 0) {
        return fail("x64 record_size_64 is zero");
    }

    // The compatible VFP-style header should mirror the x64 extension geometry
    // when those compatible fields are populated.
    if (!x64_compatible_u16_matches(vh.header_size, ext.data_start_64)) {
        return fail("x64 data_start_64 disagrees with compatible header_size");
    }

    if (!x64_compatible_u16_matches(vh.record_size, ext.record_size_64)) {
        return fail("x64 record_size_64 disagrees with compatible record_size");
    }

    if ((ext.table_flags & ~DBF64_KNOWN_TABLE_FLAGS) != 0) {
        return fail("x64 table_flags contain unknown bits");
    }

    // AIF-169 P1. The width word was `reserved32` and every writer before this
    // one wrote 0, so "flag clear" must mean "width 0" -- anything else is a
    // header that claims bitmap bytes nobody will account for.
    if ((ext.table_flags & DBF64_FLAG_HAS_NULL_BITMAP) == 0) {
        if (ext.null_bitmap_bytes != 0) {
            return fail("x64 null_bitmap_bytes is non-zero but the null bitmap flag is clear");
        }
    } else {
        if (ext.null_bitmap_bytes == 0) {
            return fail("x64 null bitmap flag is set but null_bitmap_bytes is zero");
        }
        if (ext.null_bitmap_bytes >= ext.record_size_64) {
            return fail("x64 null_bitmap_bytes does not fit inside record_size_64");
        }
    }

    return true;
}

inline LargeHeaderExtension read_extension_at_start(std::istream& fp)
{
    fp.clear();
    fp.seekg(static_cast<std::streamoff>(sizeof(VfpHeader)), std::ios::beg);
    LargeHeaderExtension ext{};
    if (!disk::read(fp, ext)) {
        throw std::runtime_error("Truncated x64 64-byte extension");
    }
    return ext;
}

inline void readHeader(DbArea& area, std::istream& fp) {
    const uint8_t ver = vfp_loader::peekVersion(fp);
    if (ver != DBF_VERSION_64) {
        throw std::runtime_error("Not an xbase_64 file (expected 0x64)");
    }

    area.setVersionByte(ver);
    area.setKind(detect_area_kind_from_version(ver));

    VfpHeader vh{};
    if (!disk::read(fp, vh)) {
        throw std::runtime_error("Failed to read base 32-byte x64 header");
    }

    area.setVersionByte(vh.version);
    area.setKind(detect_area_kind_from_version(vh.version));
    area.setLastUpdated(vh.yy, vh.mm, vh.dd);

    LargeHeaderExtension ext{};
    if (!disk::read(fp, ext)) {
        throw std::runtime_error("Truncated x64 64-byte extension");
    }

    std::string why;
    if (!validate_large_header_extension(vh, ext, &why)) {
        throw std::runtime_error("Invalid x64 header extension: " + why);
    }

    // x64 record_count is authoritative. Preserve the full 64-bit value in
    // DbArea and let the legacy 32-bit mirror clamp only where required.
    area.setRecordCount64(ext.record_count);

    area.setDataStart(ext.data_start_64);
    area.setRecordLength(ext.record_size_64);
    area.setAutoQNext64(ext.autoq_next);
    area.setTableFlags(ext.table_flags);
    area.setProtectRule({(ext.table_flags & DBF64_FLAG_PROTECTED) != 0, ext.protect_change, ext.protect_read});
}

// AIF-169 P1. Called once the field vector is final (descriptors read, X64M
// names, lengths and flags applied). Installs the trailing null bitmap, or
// refuses the table when its description of the bitmap does not add up.
//
// EVERY CHECK HERE IS A REFUSAL, NOT A REPAIR. Each one is a disagreement
// between two places that describe the same bytes; picking one silently would
// decode some record wrong, and the reader cannot know which.
inline void x64_install_null_bitmap(DbArea& area, const LargeHeaderExtension& ext)
{
    auto fail = [](const std::string& msg) {
        throw std::runtime_error("Invalid x64 null metadata: " + msg);
    };

    const auto& fields = area.fields();
    const auto& extras = area.fieldExtras();

    std::vector<bool> nullable(fields.size(), false);
    std::uint64_t nullable_count = 0;
    std::uint64_t width = 1;                    // deleted-flag byte

    for (std::size_t i = 0; i < fields.size(); ++i) {
        const std::uint16_t ff = fields[i].x64_flags;
        const bool meta_null = x64_field_is_nullable(ff);
        const bool desc_null = (i < extras.size()) && extras[i].nullable;
        const std::string who =
            "field " + std::to_string(i + 1) + " (" + fields[i].name + ")";

        if (meta_null != desc_null) {
            fail(who + ": descriptor byte 18 and the X64M entry disagree about NULL");
        }
        if (meta_null && x64_field_is_primary(ff)) {
            fail(who + " is marked both PRIMARY and NULLABLE");
        }
        nullable[i] = meta_null;
        if (meta_null) ++nullable_count;
        width += fields[i].length;
    }

    const bool flagged = (ext.table_flags & DBF64_FLAG_HAS_NULL_BITMAP) != 0;
    if (!flagged) {
        if (nullable_count != 0) {
            fail("fields are marked NULLABLE but the table carries no null bitmap flag");
        }
        return;                                 // the common case: nothing to install
    }

    if (nullable_count == 0) {
        fail("the null bitmap flag is set but no field is marked NULLABLE");
    }
    const std::uint64_t want = x64_null_bitmap_bytes_for(nullable_count);
    if (ext.null_bitmap_bytes != want) {
        fail("null_bitmap_bytes is " + std::to_string(ext.null_bitmap_bytes) +
             " but " + std::to_string(nullable_count) + " NULLABLE field(s) need " +
             std::to_string(want));
    }
    if (ext.record_size_64 != width + want) {
        fail("record_size_64 is " + std::to_string(ext.record_size_64) +
             " but the fields plus the null bitmap make " + std::to_string(width + want));
    }

    area.installX64NullBitmap(static_cast<std::size_t>(width),
                              static_cast<std::size_t>(want),
                              nullable);
}

// DQ-0084 B0 (B-b, B-c). The BLOB flag and the W fields must agree, and a W
// field is always the 8-byte object id. A table that has W fields with the flag
// clear is a file this format never writes (hand-made, or patched); a table
// with the flag set and no W field claims a capability nobody accounts for.
// Both refuse at open, before any record is read, as the null bitmap does.
inline void x64_check_blob_fields(const DbArea& area, const LargeHeaderExtension& ext)
{
    const auto& fields = area.fields();
    std::size_t blob_count = 0;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        const char t = fields[i].type;
        if (t != 'W' && t != 'w') continue;
        ++blob_count;
        if (fields[i].length != X64_MEMO_FIELD_LEN) {
            throw std::runtime_error(
                "x64 header refused: field " + std::to_string(i + 1) + " (" +
                fields[i].name + ") is a BLOB (W) of width " +
                std::to_string(fields[i].length) + "; a BLOB slot is always " +
                std::to_string(X64_MEMO_FIELD_LEN) + " bytes");
        }
    }
    const bool flagged = (ext.table_flags & DBF64_FLAG_HAS_BLOB) != 0;
    if (blob_count != 0 && !flagged) {
        throw std::runtime_error(
            "x64 header refused: the table has BLOB (W) fields but no BLOB table flag");
    }
    if (blob_count == 0 && flagged) {
        throw std::runtime_error(
            "x64 header refused: the BLOB table flag is set but no field is a BLOB (W)");
    }
}

inline void readFields(DbArea& area,
                       std::istream& fp,
                       std::vector<VfpFieldExtras>& extras)
{
    const LargeHeaderExtension ext = read_extension_at_start(fp);

    fp.clear();
    fp.seekg(LARGE_HEADER_SIZE, std::ios::beg);
    if (!fp) {
        throw std::runtime_error("Failed to seek to x64 field descriptor area");
    }

    // Descriptors remain the compatibility fallback source and are still read
    // exactly like classic/VFP descriptors until the 0x0D terminator.
    vfp_loader::readFields(area, fp, extras);

    area.setX64TableFlags(ext.table_flags);
    x64_check_blob_fields(area, ext);

    if (!x64_has_name_vector_metadata(ext.table_flags)) {
        // No X64M block means no NULLABLE flags can exist, so this also refuses
        // a table whose header claims a bitmap it has no way to describe.
        x64_install_null_bitmap(area, ext);
        return;
    }

    const std::streampos pos_after_descriptors = fp.tellg();
    if (pos_after_descriptors < std::streampos(0)) {
        throw std::runtime_error("Failed to locate x64 metadata start");
    }

    const auto meta_start = static_cast<std::uint64_t>(pos_after_descriptors);
    if (ext.data_start_64 <= meta_start) {
        throw std::runtime_error("x64 metadata flag set but no metadata bytes before data_start_64");
    }

    const std::uint64_t meta_len64 = ext.data_start_64 - meta_start;
    if (meta_len64 > static_cast<std::uint64_t>(std::numeric_limits<std::uint32_t>::max())) {
        throw std::runtime_error("x64 metadata block is too large");
    }

    std::vector<char> block(static_cast<std::size_t>(meta_len64));
    fp.read(block.data(), static_cast<std::streamsize>(block.size()));
    if (!fp) {
        throw std::runtime_error("Failed to read x64 metadata block");
    }

    // Remember where this table's own metadata lives, so a later writer can
    // patch one fixed-size entry in place rather than walk the descriptors
    // again to re-derive the offset.
    area.setX64MetaExtent(meta_start, static_cast<std::uint32_t>(meta_len64));

    x64_apply_name_metadata(area, block);
    x64_install_null_bitmap(area, ext);
}

} // namespace x64_loader


// -----------------------------------------------------------------------------
// WRITE GENERATION (columnar C1a, CS-d; owner approved 2026-12-18 PT)
// -----------------------------------------------------------------------------
// DbArea moves LargeHeaderExtension::write_generation once per writing session
// (DbArea::bumpWriteGeneration_, dbf_file.cpp). Whole-file rewriters (PACK,
// ZAP, WORKSPACE WRITEBACK) build the new file from a copy of the old header,
// which carries the old number; they call one of these so the rewritten table
// reads as changed. Both do nothing for a classic/VFP header.

// The header block in memory, before it is written.
inline void bump_write_generation_in_header(unsigned char* hdr, std::size_t n) noexcept {
    const std::size_t off = sizeof(VfpHeader) + offsetof(LargeHeaderExtension, write_generation);
    if (hdr == nullptr || n < off + 8 || hdr[0] != DBF_VERSION_64) return;
    le::store_u64(hdr + off, le::load_u64(hdr + off) + 1);
}

// A table file on disk, after it was swapped into place. False only when the
// file is x64 and could not be read or written.
inline bool bump_write_generation_in_file(const std::string& path) {
    std::fstream f(path, std::ios::in | std::ios::out | std::ios::binary);
    if (!f) return false;
    unsigned char v = 0;
    f.read(reinterpret_cast<char*>(&v), 1);
    if (!f) return false;
    if (v != DBF_VERSION_64) return true;
    const std::streamoff off = static_cast<std::streamoff>(
        sizeof(VfpHeader) + offsetof(LargeHeaderExtension, write_generation));
    unsigned char b[8] = {};
    f.seekg(off, std::ios::beg);
    f.read(reinterpret_cast<char*>(b), sizeof(b));
    if (!f) return false;
    le::store_u64(b, le::load_u64(b) + 1);
    f.seekp(off, std::ios::beg);
    f.write(reinterpret_cast<const char*>(b), sizeof(b));
    f.flush();
    return static_cast<bool>(f);
}

} // namespace xbase
