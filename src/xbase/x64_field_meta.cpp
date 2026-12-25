// @dottalk.file v1
// subsystem: xbase
// layer: helper
// owns: durable PRIMARY designation in the x64 metadata block
// project: project.x64base.runtime
// lane: AIF-156
// owner: member.derald
// status: supported

// File: src/xbase/x64_field_meta.cpp
// Purpose: THE X64 METADATA BLOCK'S FIRST WRITER.
//
// The block has only ever been BUILT, at CREATE, by
// x64_build_name_metadata() called from dbf_create.cpp. Nothing has ever
// rewritten one. That absence is the reason the PRIMARY key designation lived
// in a process-local std::unordered_map in unique_registry.cpp -- whose own
// boundary comment calls it "not persistent schema metadata" -- and therefore
// did not survive a close. A refusal built on a fact that evaporates at exit is
// not an enforced key.
//
// The x64 header is SELF-DESCRIBING: it already carries the table's logical
// name, its field names and the authoritative field lengths. The key
// designation belongs in the same place, for the same reason.
//
// Boundary: this unit owns the bytes. WHICH field should be primary, and what
// happens to a write that targets it, are command policy and live above the
// engine.
// Notes: ASCII only.

#include "xbase.hpp"
#include "xbase_64.hpp"

#include <cctype>
#include <cstddef>
#include <cstring>
#include <string>
#include <vector>

namespace xbase {

namespace {

// Byte offset of X64FieldMetaEntry::flags within the entry.
constexpr std::size_t kEntryFlagsOffset = offsetof(X64FieldMetaEntry, flags);

void set_err(std::string* err, const char* text) { if (err) *err = text; }

} // namespace

int DbArea::primaryFieldIndex() const noexcept
{
    // DQ-0149 K1: only the ONE-FIELD key (position 0). A composite key's parts
    // carry positions 1..N and are reported by primaryKeyFields() alone, so
    // nothing that enforces or mints a key changes meaning before K3.
    const int n = static_cast<int>(_fields.size());
    for (int f = 1; f <= n; ++f) {
        const std::uint16_t fl = _fields[static_cast<std::size_t>(f - 1)].x64_flags;
        if (x64_field_is_primary(fl) && x64_field_key_seq(fl) == 0) {
            return f;
        }
    }
    return 0;
}

std::vector<int> DbArea::primaryKeyFields() const
{
    const int one = primaryFieldIndex();
    if (one > 0) return {one};
    std::vector<int> by_seq(X64_PRIMARY_KEY_MAX_PARTS + 1, 0);
    const int n = static_cast<int>(_fields.size());
    for (int f = 1; f <= n; ++f) {
        const std::uint16_t fl = _fields[static_cast<std::size_t>(f - 1)].x64_flags;
        if (!x64_field_is_primary(fl)) continue;
        const unsigned seq = x64_field_key_seq(fl);
        if (seq >= 1 && seq <= X64_PRIMARY_KEY_MAX_PARTS) by_seq[seq] = f;
    }
    std::vector<int> out;
    for (unsigned q = 1; q <= X64_PRIMARY_KEY_MAX_PARTS; ++q) {
        if (by_seq[q] == 0) break;   // the reader refuses gaps, so this is the end
        out.push_back(by_seq[q]);
    }
    return out;
}

bool DbArea::setFieldPrimaryDurable(int field1, bool make_primary, std::string* err)
{
    if (!make_primary) return setPrimaryKeyDurable({}, err);
    return setPrimaryKeyDurable({field1}, err);
}

bool DbArea::setPrimaryKeyDurable(const std::vector<int>& parts, std::string* err)
{
    if (err) err->clear();
    const bool make_primary = !parts.empty();
    const bool composite = parts.size() >= 2;
    const int field1 = make_primary ? parts.front() : 0;
    if (_read_only) {
        set_err(err, "table is read-only");
        return false;
    }

    if (!isOpen()) {
        set_err(err, "no table is open");
        return false;
    }
    if (_dbf_version_byte != DBF_VERSION_64) {
        set_err(err, "only an x64 table can carry a durable PRIMARY designation; "
                     "this table's header has nowhere to record one");
        return false;
    }
    if (_x64_meta_start == 0 || _x64_meta_len < sizeof(X64MetaHeader)) {
        set_err(err, "this x64 table has no metadata block, so there is no entry "
                     "to stamp; the designation cannot be made durable here");
        return false;
    }

    const int nfields = static_cast<int>(_fields.size());
    if (parts.size() > X64_PRIMARY_KEY_MAX_PARTS) {
        set_err(err, "a primary key may have at most 15 fields");
        return false;
    }
    std::vector<unsigned> seq_of(static_cast<std::size_t>(nfields) + 1, 0);  // 0 = not a part
    std::vector<bool> is_part(static_cast<std::size_t>(nfields) + 1, false);
    std::uint64_t key_bytes = 0;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const int p = parts[i];
        if (p < 1 || p > nfields) {
            set_err(err, "field index is out of range");
            return false;
        }
        if (is_part[static_cast<std::size_t>(p)]) {
            set_err(err, "a field is named twice in the primary key");
            return false;
        }
        is_part[static_cast<std::size_t>(p)] = true;
        if (composite) {
            seq_of[static_cast<std::size_t>(p)] = static_cast<unsigned>(i + 1);
            const auto& fd = _fields[static_cast<std::size_t>(p - 1)];
            const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(fd.type)));
            if (t == 'M' || t == 'G' || t == 'P' || t == 'W' || t == 'B') {
                set_err(err, "a memo, general, picture or blob field cannot be part of a key");
                return false;
            }
            key_bytes += static_cast<std::uint64_t>(fd.length) + 1u;
        }
    }
    if (composite && key_bytes > 511u) {
        set_err(err, "the key's fields are too long together: the key may be at most 511 "
                     "bytes (each field's length plus one)");
        return false;
    }

    // ---- Read the metadata header -----------------------------------------
    X64MetaHeader mh{};
    io().clear();
    io().seekg(static_cast<std::streamoff>(_x64_meta_start), std::ios::beg);
    if (!disk::read(io(), mh)) {
        io().clear();
        set_err(err, "could not read the x64 metadata header");
        return false;
    }

    if (mh.magic[0] != 'X' || mh.magic[1] != '6' ||
        mh.magic[2] != '4' || mh.magic[3] != 'M') {
        set_err(err, "the x64 metadata block does not carry the X64M magic");
        return false;
    }

    // VERSION 1 IS LEFT ALONE ON PURPOSE. X64FieldNameEntry has a flags word
    // too, and it has never been written as anything but zero. Giving it a
    // meaning now would be inventing a claim about tables produced by a format
    // version that never made one.
    if (mh.version != 2) {
        set_err(err, "this table's metadata block predates per-field flags; "
                     "its entries cannot carry a PRIMARY designation");
        return false;
    }

    const std::uint64_t entries_base = _x64_meta_start + mh.field_entry_offset;
    const std::uint64_t entries_bytes =
        static_cast<std::uint64_t>(mh.field_count) * sizeof(X64FieldMetaEntry);
    if (mh.field_entry_offset > _x64_meta_len ||
        entries_bytes > _x64_meta_len - mh.field_entry_offset) {
        set_err(err, "the x64 metadata field entries run past the end of the block");
        return false;
    }

    // ---- Pass 1: read every entry's index and flags ------------------------
    //
    // AN ENTRY EXISTS ONLY FOR A FIELD WHOSE NAME WAS RECORDED. The builder
    // skips empty names and names that do not fit, so a field can be perfectly
    // real and still have no entry to stamp. That is a refusal with a reason,
    // not a silent no-op.
    struct Slot { std::uint32_t index; std::uint16_t flags; std::uint64_t flags_pos; };
    std::vector<Slot> slots;
    slots.reserve(mh.field_count);

    for (std::uint32_t i = 0; i < mh.field_count; ++i) {
        const std::uint64_t pos = entries_base + static_cast<std::uint64_t>(i) * sizeof(X64FieldMetaEntry);
        X64FieldMetaEntry e{};
        io().clear();
        io().seekg(static_cast<std::streamoff>(pos), std::ios::beg);
        if (!disk::read(io(), e)) {
            io().clear();
            set_err(err, "could not read an x64 metadata field entry");
            return false;
        }
        slots.push_back(Slot{e.field_index, e.flags, pos + kEntryFlagsOffset});
    }

    bool target_found = true;
    for (const int p : parts) {
        bool found = false;
        for (const Slot& s : slots) if (static_cast<int>(s.index) == p) found = true;
        if (!found) target_found = false;
    }
    (void)field1;
    if (!target_found) {
        set_err(err, "that field has no entry in this table's metadata block, so "
                     "there is nowhere durable to record the designation");
        return false;
    }

    // AIF-169 P1. A key that can be NULL is not a key: SQL forbids it and the
    // reader refuses a table whose X64M says both. Refused BEFORE any byte is
    // written, so a refusal leaves the table exactly as it was.
    for (const Slot& s : slots) {
        if (s.index >= 1 && static_cast<int>(s.index) <= nfields &&
            is_part[static_cast<std::size_t>(s.index)] &&
            x64_field_is_nullable(s.flags)) {
            set_err(err, "that field was declared NULL; a PRIMARY key field may not "
                         "be nullable");
            return false;
        }
    }

    bool moved_key = false;   // any entry's PRIMARY bit or position changes
    // ---- Pass 2: write only the entries whose flags actually change --------
    //
    // Clearing every other field first is not tidiness: a table has at most one
    // primary key, so a second stamp must MOVE the designation. Leaving the old
    // bit standing would produce a table with two, and primaryFieldIndex()
    // would then answer with whichever came first.
    for (const Slot& s : slots) {
        const bool in_range = s.index >= 1 && static_cast<int>(s.index) <= nfields;
        const bool want_primary = in_range && is_part[static_cast<std::size_t>(s.index)];
        // Clear PRIMARY and the position from every entry, then set them on
        // the parts: a second stamp MOVES the key, whatever shape it had.
        std::uint16_t next = static_cast<std::uint16_t>(
            s.flags & ~(X64_FIELD_FLAG_PRIMARY | X64_FIELD_KEYSEQ_MASK));
        if (want_primary) {
            next |= X64_FIELD_FLAG_PRIMARY;
            next |= static_cast<std::uint16_t>(
                (seq_of[static_cast<std::size_t>(s.index)] << X64_FIELD_KEYSEQ_SHIFT) &
                X64_FIELD_KEYSEQ_MASK);
        }

        if (next == s.flags) continue;
        moved_key = true;

        io().clear();
        io().seekp(static_cast<std::streamoff>(s.flags_pos), std::ios::beg);
        unsigned char nb[2];
        le::store_u16(nb, next);
        io().write(reinterpret_cast<const char*>(nb), sizeof(nb));
        if (!io()) {
            io().clear();
            set_err(err, "could not write an x64 metadata field entry");
            return false;
        }
    }

    // ---- The table-level summary bit ---------------------------------------
    //
    // DBF64_FLAG_HAS_RECID_PK has been declared and never set since the format
    // was defined. It earns its place here because a per-field bit cannot raise
    // a question an old reader can see: a binary that predates
    // X64_FIELD_FLAG_PRIMARY reads it as zero and enforces nothing, in silence.
    // The table flag is at least comparable against DBF64_KNOWN_TABLE_FLAGS, so
    // a table can announce a capability its reader does not have.
    //
    // Patched in place at its own offsetof, exactly as the append path patches
    // record_count -- so dialect tail bytes are never rewritten.
    {
        const std::streamoff flags_pos =
            static_cast<std::streamoff>(sizeof(VfpHeader)) +
            static_cast<std::streamoff>(offsetof(LargeHeaderExtension, table_flags));

        std::uint32_t tf = 0;
        unsigned char tb[4];
        io().clear();
        io().seekg(flags_pos, std::ios::beg);
        io().read(reinterpret_cast<char*>(tb), sizeof(tb));
        if (io()) tf = le::load_u32(tb);
        if (!io()) {
            io().clear();
            set_err(err, "could not read the x64 table flags");
            return false;
        }

        std::uint32_t next_tf = make_primary
            ? (tf | DBF64_FLAG_HAS_RECID_PK)
            : static_cast<std::uint32_t>(tf & ~DBF64_FLAG_HAS_RECID_PK);
        // AUTOINC plan, x64 step: the header counter belongs to the key it
        // numbered. When the designation moves, the next key number is found
        // from the table again (row_key_plan.cpp) and the counter restarts.
        if (moved_key) next_tf &= ~DBF64_FLAG_AUTOQ_LIVE;

        if (next_tf != tf) {
            io().clear();
            io().seekp(flags_pos, std::ios::beg);
            unsigned char nb[4];
            le::store_u32(nb, next_tf);
            io().write(reinterpret_cast<const char*>(nb), sizeof(nb));
            if (!io()) {
                io().clear();
                set_err(err, "could not write the x64 table flags");
                return false;
            }
        }
        _x64_table_flags = next_tf;
    }

    io().flush();
    if (!io()) {
        io().clear();
        set_err(err, "the metadata patch did not reach the file");
        return false;
    }
    io().clear();

    // ---- Bring the in-memory picture into line -----------------------------
    //
    // Last, and only after the bytes are down. An in-memory designation that
    // outlives a failed write is the same defect this whole change exists to
    // remove, one layer up.
    for (int f = 1; f <= nfields; ++f) {
        std::uint16_t cur = static_cast<std::uint16_t>(
            _fields[static_cast<std::size_t>(f - 1)].x64_flags &
            ~(X64_FIELD_FLAG_PRIMARY | X64_FIELD_KEYSEQ_MASK));
        if (is_part[static_cast<std::size_t>(f)]) {
            cur |= X64_FIELD_FLAG_PRIMARY;
            cur |= static_cast<std::uint16_t>(
                (seq_of[static_cast<std::size_t>(f)] << X64_FIELD_KEYSEQ_SHIFT) & X64_FIELD_KEYSEQ_MASK);
        }
        _fields[static_cast<std::size_t>(f - 1)].x64_flags = cur;
    }

    return true;
}

} // namespace xbase
