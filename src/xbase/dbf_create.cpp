// @dottalk.file v1
// subsystem: xbase
// layer: helper
// owns: DBF creation; refuses table names too long for the file system (cap 192)
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "xbase/dbf_create.hpp"
#include "common/disk_case.hpp"

#include "xbase.hpp"
#include "xbase_vfp.hpp"
#include "xbase_64.hpp"
#include "xbase/ramfs.hpp"
#include "xbase/table_name_budget.hpp"
#include "foxpro_header.hpp"
#include "xbase/byte_order.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <limits>
#include <ostream>
#include <string>
#include <system_error>
#include <vector>

namespace xbase::dbf_create {
namespace {

using foxpro_header::TableFlavor;

static inline void put_u32_be(std::ostream& o, std::uint32_t v)
{
    o.put((char)((v >> 24) & 0xFF));
    o.put((char)((v >> 16) & 0xFF));
    o.put((char)((v >> 8) & 0xFF));
    o.put((char)(v & 0xFF));
}

static inline void put_u16_be(std::ostream& o, std::uint16_t v)
{
    o.put((char)((v >> 8) & 0xFF));
    o.put((char)(v & 0xFF));
}

static std::string replace_ext_local(const std::string& p, const char* newext)
{
    const auto dot = p.find_last_of('.');
    if (dot == std::string::npos) return p + newext;
    return p.substr(0, dot) + newext;
}

static bool create_dbt_seed(const std::string& dbfPath, std::string& err)
{
    const std::string memo = replace_ext_local(dbfPath, ".dbt");
    std::ofstream m(memo, std::ios::binary | std::ios::trunc);
    if (!m) {
        err = "could not create DBT sidecar";
        return false;
    }

    // The next-free-block number is little-endian on every host (AIF-186 M-b);
    // a raw host-order write here seeded 00 00 00 01 on s390x.
    unsigned char next[4];
    xbase::le::store_u32(next, 1u);
    m.write(reinterpret_cast<const char*>(next), sizeof(next));
    if (!m) {
        err = "could not seed DBT header";
        return false;
    }

    m.seekp(512 - 1);
    char z = 0;
    m.write(&z, 1);
    if (!m) {
        err = "could not pad DBT header";
        return false;
    }
    return true;
}

static bool create_fpt_seed(const std::string& dbfPath, std::string& err)
{
    const std::string memo = replace_ext_local(dbfPath, ".fpt");
    std::ofstream m(memo, std::ios::binary | std::ios::trunc);
    if (!m) {
        err = "could not create FPT sidecar";
        return false;
    }

    // FoxPro/VFP layout, measured against a VFP 9 CREATE TABLE (AIF-070 W0,
    // scoping doc 8c.2): bytes 0-3 next free block, 4-5 unused, 6-7 block
    // size, all big-endian. Next free is 512 / 64 = 8, the first block after
    // the header. This seed used to write next-free 1 and put the block size
    // at bytes 4-5, so readers saw block size 0 and VFP 9 refused the table.
    put_u32_be(m, 512u / 64u);  // next free block
    put_u16_be(m, 0u);          // unused
    put_u16_be(m, 64u);         // block size

    std::array<char, 512 - 8> rest{};
    m.write(rest.data(), static_cast<std::streamsize>(rest.size()));
    if (!m) {
        err = "could not seed FPT header";
        return false;
    }
    return true;
}

static std::string descriptor_name_for(const FieldSpec& f)
{
    // descriptor_name is optional and only controls the physical 10-byte
    // DBF/VFP field descriptor token. f.name remains the authoritative
    // logical/x64 metadata name.
    std::string fn = f.descriptor_name.empty() ? f.name : f.descriptor_name;
    if (fn.size() > 10) fn.resize(10);
    return fn;
}

static bool validate_lengths_for_flavor(const std::vector<FieldSpec>& fields,
                                        Flavor flavor,
                                        std::string& err)
{
    for (const auto& f : fields) {
        if (f.len == 0) {
            err = "field '" + f.name + "' has zero length";
            return false;
        }
        if (flavor != Flavor::X64 && f.len > 255u) {
            err = "field '" + f.name + "' exceeds classic/VFP 255-byte field length limit";
            return false;
        }
        if (flavor == Flavor::X64 && f.type != 'C' && f.len > 255u) {
            err = "only X64 character fields may currently exceed 255 bytes";
            return false;
        }
    }
    return true;
}

static std::uint8_t descriptor_length_for(const FieldSpec& f, bool x64_context)
{
    if (x64_context && f.type == 'C' && f.len > 255u) {
        return 0xFF;
    }
    return static_cast<std::uint8_t>(f.len);
}

static bool write_classic_dbf(const std::string& path,
                              const std::vector<FieldSpec>& fields,
                              TableFlavor flavor,
                              std::string& err)
{
    bool hasMemo = false;
    std::uint16_t recLen = 1; // delete flag

    for (const auto& f : fields)
    {
        recLen = static_cast<std::uint16_t>(recLen + f.len);
        if (f.type == 'M') hasMemo = true;
    }

    const std::uint16_t hdrLen =
        static_cast<std::uint16_t>(32 + fields.size() * 32 + 1);

    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        err = "could not create DBF file";
        return false;
    }

    xbase::HeaderRec hdr{};

    std::time_t t = std::time(nullptr);
    std::tm lt{};
#if defined(_WIN32)
    localtime_s(&lt, &t);
#else
    lt = *std::localtime(&t);
#endif

    hdr.last_updated[0] = static_cast<std::uint8_t>(lt.tm_year);
    hdr.last_updated[1] = static_cast<std::uint8_t>(lt.tm_mon + 1);
    hdr.last_updated[2] = static_cast<std::uint8_t>(lt.tm_mday);
    hdr.num_of_recs = 0;
    hdr.data_start  = static_cast<std::int16_t>(hdrLen);
    hdr.cpr         = static_cast<std::int16_t>(recLen);

    foxpro_header::stamp_header(
        hdr,
        flavor,
        hasMemo,
        false,
        foxpro_header::CP_DOS_437
    );

    if (!xbase::disk::write(out, hdr)) {
        err = "could not write classic DBF header";
        return false;
    }

    for (const auto& f : fields)
    {
        // Through the generated codec, like every other descriptor writer, so
        // the classic descriptor's bytes are stated once, in the spec.
        xbase::FieldRec fr{};
        const std::string fn = descriptor_name_for(f);
        std::memcpy(fr.field_name, fn.c_str(), fn.size());
        fr.field_type         = f.type;
        fr.field_data_address = 0;
        fr.field_length       = descriptor_length_for(f, false);
        fr.decimal_places     = static_cast<std::uint8_t>(f.dec);

        if (!xbase::disk::write(out, fr)) {
            err = "could not write classic field descriptors";
            return false;
        }
    }

    out.put((char)0x0D);
    out.put((char)0x1A);
    out.flush();
    out.close();
    if (!out) {
        err = "could not finalize classic DBF";
        return false;
    }

    if (hasMemo)
    {
        if (flavor == TableFlavor::FOXPRO_26)
            return create_fpt_seed(path, err);
        return create_dbt_seed(path, err);
    }

    return true;
}

// VfpHeaderDisk DELETED 2026-12-09, AIF-186. It was a second declaration of the
// 32-byte VFP header, byte for byte xbase::VfpHeader -- the same "one claim, two
// homes" shape as VFPFieldRec below. The header now has one carrier, and its bytes
// are written by the generated codec (xbase::disk::write), which states every
// offset and the byte order once, in src/formats/spec/dbf_header.json.
//
// VFPFieldRec DELETED 2026-09-04, AIF-091 M1. It was a SECOND DECLARATION of the
// VFP field descriptor -- byte for byte the same shape as xbase::VfpField, including
// the same wrong one: `flags` at BYTE 23 (the autoincrement STEP value) instead of
// byte 18, with the dBASE III `workarea` member that VFP does not have.
//
// One claim, two homes, and both of them wrong the same way. The write path used
// this copy and the read path used the header's, so correcting one would have left
// the engine writing descriptors it could no longer read correctly -- which is worse
// than the defect. Both create sites now use `xbase::VfpField` (xbase_vfp.hpp is
// already included above), so the descriptor layout is declared ONCE and the
// compile-time offset asserts that guard it guard every user of it.


// AIF-091 M2. Does this field type carry its length in the `_NullFlags` bitmap?
static bool is_varlength_type(char t) noexcept
{
    const char T = (char)std::toupper((unsigned char)t);
    return T == 'V' || T == 'Q';
}

// The hidden `_NullFlags` column, or nothing.
//
// WHY THIS RETURNS A PLAIN FieldSpec AND THE CALLER APPENDS IT TO THE FIELD
// LIST, rather than the writer special-casing it downstream: record length,
// header length and every descriptor `displacement` are computed by ONE loop
// over that list. Append the column and all four numbers follow. Special-case
// it instead and there are two places that know how wide a record is -- which
// is the exact shape of the defect this lane spent two commits on
// (fieldByteOffset_ accumulating lengths while the descriptor carried its own
// displacement). One list, one loop, one answer.
//
// Bit budget, in physical field order: a V/Q field contributes a varlength bit,
// a nullable field contributes a null bit, a field that is both contributes
// TWO. That is assign_null_bits() in include/xbase/vfp_null_bits.hpp, and the
// width here MUST agree with what it computes or the reader and the writer
// disagree about how many bytes the row has.
static bool build_null_flags_column(const std::vector<FieldSpec>& fields,
                                    FieldSpec& out)
{
    std::size_t bits = 0;
    for (const auto& f : fields) {
        if (is_varlength_type(f.type)) ++bits;
        if (f.nullable)                ++bits;
    }
    if (bits == 0) return false;

    out = FieldSpec{};
    out.name = "_NullFlags";
    out.type = '0';                                  // the digit zero, not NUL
    out.len  = static_cast<std::uint32_t>((bits + 7) / 8);
    out.dec  = 0;
    return true;
}

static bool write_vfp_dbf(const std::string& path,
                          const std::vector<FieldSpec>& fields_in,
                          std::string& err)
{
    // ---- the field list the FILE will carry ------------------------------
    // Everything below iterates `fields`, never `fields_in`.
    std::vector<FieldSpec> fields = fields_in;

    bool hasVarlength = false;
    for (const auto& f : fields_in) {
        if (is_varlength_type(f.type)) hasVarlength = true;
    }

    FieldSpec nullflags{};
    const bool hasNullFlags = build_null_flags_column(fields_in, nullflags);
    std::size_t nullflags_index = 0;
    if (hasNullFlags) {
        nullflags_index = fields.size();             // it is ALWAYS last
        fields.push_back(nullflags);
    }

    bool hasMemo = false;
    std::uint16_t recLen = 1; // delete flag

    for (const auto& f : fields)
    {
        recLen = static_cast<std::uint16_t>(recLen + f.len);
        if (f.type == 'M') hasMemo = true;
    }

    const std::uint16_t hdrLen =
        static_cast<std::uint16_t>(32 + fields.size() * sizeof(xbase::VfpField) + 1 + 263);

    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        err = "could not create VFP DBF file";
        return false;
    }

    xbase::HeaderRec stamp{};
    foxpro_header::stamp_header(
        stamp,
        TableFlavor::VFP,
        hasMemo,
        false,
        foxpro_header::CP_WINDOWS_ANSI,
        hasVarlength                     // -> version byte 0x32 (AIF-091 M2)
    );

    std::time_t t = std::time(nullptr);
    std::tm lt{};
#if defined(_WIN32)
    localtime_s(&lt, &t);
#else
    lt = *std::localtime(&t);
#endif

    xbase::VfpHeader hdr{};
    hdr.version        = stamp.version;
    hdr.yy             = static_cast<std::uint8_t>(lt.tm_year);
    hdr.mm             = static_cast<std::uint8_t>(lt.tm_mon + 1);
    hdr.dd             = static_cast<std::uint8_t>(lt.tm_mday);
    hdr.num_recs       = 0;
    hdr.header_size    = hdrLen;
    hdr.record_size    = recLen;
    hdr.in_transaction = 0;
    hdr.encrypted      = 0;
    hdr.table_flags    = foxpro_header::table_flags(stamp);
    hdr.codepage       = foxpro_header::code_page(stamp);
    hdr.reserved3      = 0;

    if (!xbase::disk::write(out, hdr)) {
        err = "could not write VFP header";
        return false;
    }

    std::uint32_t offset = 1; // delete flag byte

    for (std::size_t i = 0; i < fields.size(); ++i)
    {
        const FieldSpec& f = fields[i];

        xbase::VfpField vf{};
        std::string fn = descriptor_name_for(f);
        std::memcpy(vf.name, fn.c_str(), fn.size());

        vf.type         = f.type;
        vf.displacement = offset;
        vf.length       = descriptor_length_for(f, false);
        vf.decimals     = f.dec;

        // Field flags at BYTE 18, where the format puts them. This used to read
        // "Zero until CREATE learns to declare a nullable column (AIF-091 M1,
        // still owed)". It learned.
        //
        // 0x05 ON THE HIDDEN COLUMN, NOT 0x01, and that is a MEASUREMENT rather
        // than a reading of the spec: the M1 design doc said to write 0x01, and
        // tools/vfp/fixtures/nullfix.DBF -- written by Visual FoxPro 9 itself --
        // carries 0x05. VFP marks its own system column system AND BINARY, so
        // no codepage translation is ever applied to a bitmap. Writing 0x01
        // would produce a column VFP does not mark the way VFP marks its own.
        if (hasNullFlags && i == nullflags_index) {
            vf.flags = 0x05;                    // system (0x01) | binary (0x04)
        } else {
            vf.flags = f.nullable ? 0x02 : 0x00;
        }
        vf.autoinc_next = 0;
        vf.autoinc_step = 0;
        std::memset(vf.reserved, 0, sizeof(vf.reserved));

        if (!xbase::disk::write(out, vf)) {
            err = "could not write VFP field descriptors";
            return false;
        }

        offset = static_cast<std::uint32_t>(offset + f.len);
    }

    out.put((char)0x0D);

    std::array<char, 263> backlink{};
    out.write(backlink.data(), static_cast<std::streamsize>(backlink.size()));

    out.put((char)0x1A);
    out.flush();
    out.close();
    if (!out) {
        err = "could not finalize VFP DBF";
        return false;
    }

    if (hasMemo)
        return create_fpt_seed(path, err);

    return true;
}

} // namespace (anonymous) -- internal file/VFP/classic writers + helpers

// Byte-store-agnostic X64 (v64) DBF serializer.  Writes a complete, freshly
// created (0-record) X64 DBF image -- VfpHeader + LargeHeaderExtension +
// VfpField[] + 0x0D + x64 name-metadata block + 0x1A EOF -- into ANY ostream.
//
// The path-based create_dbf writer wraps this (into an ofstream); the in-memory
// table path (CREATE MEMORY) wraps it into DbArea's RAM byte store, so the
// header/field byte layout has exactly ONE source of truth.  `tableName` seeds
// the x64 name-metadata block (long-name preservation) and must be supplied by
// the caller (from the path stem, or the CREATE MEMORY table name).
bool serialize_x64_dbf(std::ostream& out,
                       const std::string& tableName,
                       const std::vector<FieldSpec>& fields,
                       std::string& err)
{
    bool hasMemo = false;
    bool hasBlob = false;   // DQ-0084 B0
    std::vector<std::string> fieldNames;
    std::vector<std::uint32_t> fieldLengths;
    std::vector<std::uint16_t> fieldFlags;
    fieldNames.reserve(fields.size());
    fieldLengths.reserve(fields.size());
    fieldFlags.reserve(fields.size());
    std::uint64_t nullableCount = 0;

    std::uint64_t recLenWide = 1; // delete flag
    for (const auto& f : fields)
    {
        if (f.len == 0) {
            err = "X64 field length cannot be zero";
            return false;
        }
        if (f.type != 'C' && f.len > 255u) {
            err = "Only X64 character fields may exceed 255 bytes in current CREATE";
            return false;
        }
        recLenWide += f.len;
        if (f.type == 'M') hasMemo = true;
        // DQ-0084 B0: a BLOB is an 8-byte DTX object id and its bytes live in
        // the same .dtx as the memos, so it needs the store exactly like M.
        if (f.type == 'W') {
            if (f.len != xbase::X64_MEMO_FIELD_LEN) {
                err = "X64 BLOB field '" + f.name + "' must be " +
                      std::to_string(xbase::X64_MEMO_FIELD_LEN) + " bytes wide (the DTX object id)";
                return false;
            }
            hasMemo = true;
            hasBlob = true;
        }
        fieldNames.push_back(f.name);
        fieldLengths.push_back(f.len);

        // AIF-169 P1. Until now `f.nullable` was dropped here, so
        // `CREATE X64 ... NULL` made a NOT NULL field and said nothing. The
        // declaration lives in the field's X64M entry, so it needs an entry:
        // the metadata builder skips a name that is empty or does not fit,
        // and a NULL declaration with nowhere to live must refuse, not vanish.
        if (f.nullable) {
            if (f.name.empty() || !xbase::x64_field_name_fits(f.name.size())) {
                err = "X64 field '" + f.name + "' is declared NULL but its name cannot be "
                      "recorded in the x64 metadata block, so the declaration has nowhere to live";
                return false;
            }
            ++nullableCount;
            fieldFlags.push_back(xbase::X64_FIELD_FLAG_NULLABLE);
        } else {
            fieldFlags.push_back(0);
        }
    }

    // The bitmap trails the last field and is part of every record.
    const std::uint64_t nullBitmapBytes = xbase::x64_null_bitmap_bytes_for(nullableCount);
    recLenWide += nullBitmapBytes;

    if (recLenWide > xbase::X64_MAX_RECORD_SIZE) {
        err = "X64 record length " + std::to_string(recLenWide) +
              " exceeds maximum " + std::to_string(xbase::X64_MAX_RECORD_SIZE) +
              " bytes (" + std::to_string(xbase::X64_MAX_RECORD_SIZE / (1024 * 1024)) +
              " MiB); use memo (M) fields for large data";
        return false;
    }

    const std::vector<char> metaBlock =
        xbase::x64_build_name_metadata(tableName, fieldNames, fieldLengths, fieldFlags);

    const std::uint64_t hdrLenWide =
        sizeof(xbase::VfpHeader) +
        sizeof(xbase::LargeHeaderExtension) +
        fields.size() * sizeof(xbase::VfpField) +
        1 +
        metaBlock.size();

    std::time_t t = std::time(nullptr);
    std::tm lt{};
#if defined(_WIN32)
    localtime_s(&lt, &t);
#else
    lt = *std::localtime(&t);
#endif

    xbase::VfpHeader hdr{};
    hdr.version        = xbase::DBF_VERSION_64;
    hdr.yy             = static_cast<std::uint8_t>(lt.tm_year);
    hdr.mm             = static_cast<std::uint8_t>(lt.tm_mon + 1);
    hdr.dd             = static_cast<std::uint8_t>(lt.tm_mday);
    hdr.num_recs       = 0;
    hdr.header_size    = xbase::x64_compatible_u16_mirror(hdrLenWide);
    hdr.record_size    = xbase::x64_compatible_u16_mirror(recLenWide);
    hdr.in_transaction = 0;
    hdr.encrypted      = 0;
    hdr.table_flags    = hasMemo ? 0x02 : 0x00;
    hdr.codepage       = foxpro_header::CP_WINDOWS_ANSI;
    hdr.reserved3      = 0;

    if (!xbase::disk::write(out, hdr)) {
        err = "could not write X64 header";
        return false;
    }

    xbase::LargeHeaderExtension ext{};
    ext.record_count   = 0;
    ext.data_start_64  = hdrLenWide;
    ext.record_size_64 = recLenWide;
    // The only write of this field anywhere. It is 1 on every x64 table ever
    // created and stays 1, because the slot is reserved and unwired
    // (ruling R119; see LargeHeaderExtension in xbase_64.hpp). Note the
    // consequence: "issued nothing" and "never wired" are the same byte
    // pattern on disk, so no reader can tell them apart. That is accepted for
    // as long as there are no readers.
    ext.autoq_next     = 1;
    ext.table_flags    = hasMemo ? xbase::DBF64_FLAG_HAS_MEMO : 0;
    if (hasBlob) {
        ext.table_flags |= xbase::DBF64_FLAG_HAS_BLOB;
    }
    if (!metaBlock.empty()) {
        ext.table_flags |= xbase::DBF64_FLAG_HAS_META_BLOCK;
    }
    // A table with no NULL field writes exactly what it wrote before P1: flag
    // clear, width 0, no trailing bytes. Checked byte by byte by the ctest
    // dottalkpp_x64_null_format_test (arm A).
    if (nullBitmapBytes != 0) {
        ext.table_flags |= xbase::DBF64_FLAG_HAS_NULL_BITMAP;
    }
    ext.null_bitmap_bytes = static_cast<std::uint32_t>(nullBitmapBytes);
    ext.write_generation = 0;
    ext.protect_change = 0;
    ext.protect_read   = 0;

    if (!xbase::disk::write(out, ext)) {
        err = "could not write X64 extension";
        return false;
    }

    std::uint64_t offset = 1; // delete flag byte

    for (const auto& f : fields)
    {
        if (offset > static_cast<std::uint64_t>(std::numeric_limits<std::uint32_t>::max())) {
            err = "X64 field displacement exceeds current compatible descriptor limit";
            return false;
        }

        xbase::VfpField vf{};
        const std::string fn = descriptor_name_for(f);
        std::memcpy(vf.name, fn.c_str(), fn.size());

        vf.type         = f.type;
        vf.displacement = static_cast<std::uint32_t>(offset);
        vf.length       = descriptor_length_for(f, true);
        vf.decimals     = f.dec;
        // Same descriptor, same byte. X64 writes VfpField descriptors -- which is
        // the write-side proof of what the read side now assumes: the x64 flavor
        // carries the VFP field descriptor BY INHERITANCE, flags byte included.
        // AIF-169 P1: 0x02 mirrors the X64M NULLABLE flag for VFP-shaped
        // readers. X64M is the authority and the reader refuses disagreement.
        vf.flags        = f.nullable ? 0x02 : 0;
        vf.autoinc_next = 0;
        vf.autoinc_step = 0;
        std::memset(vf.reserved, 0, sizeof(vf.reserved));

        if (!xbase::disk::write(out, vf)) {
            err = "could not write X64 field descriptors";
            return false;
        }

        offset += f.len;
    }

    out.put((char)0x0D);

    if (!metaBlock.empty()) {
        out.write(metaBlock.data(), static_cast<std::streamsize>(metaBlock.size()));
        if (!out) {
            err = "could not write X64 metadata block";
            return false;
        }
    }

    const char eof = static_cast<char>(0x1A);
    out.write(&eof, 1);

    out.flush();
    if (!out) {
        err = "could not finalize X64 DBF";
        return false;
    }

    return true;
}

// Path wrapper: owns the filesystem concerns (directory creation, ofstream
// lifetime) and delegates the byte layout to serialize_x64_dbf.
//
// In-memory tables (AIF-043 V3): a path under a mounted ramfs root is created
// straight into RAM -- no OS directory, no file. The identical serializer feeds
// the ramfs stream, so the RAM image is byte-identical to a disk .dbf, and the
// subsequent DbArea::open (V2) reads it back from ramfs. When no root is mounted
// (the default) is_virtual() is false and this branch is dead.
static bool write_x64_dbf(const std::string& path,
                          const std::vector<FieldSpec>& fields,
                          std::string& err,
                          const std::string& tableNameOverride = std::string())
{
    // Identity rule (AIF-110): the X64M authoritative table name defaults to
    // the path stem, but callers whose CREATE path differs from the table's
    // final identity (temp-file rewrites) MUST override it. The stem default
    // is what stamped "STUDENTS.__fldtmp" into a renamed canonical fixture.
    const std::string tableName = tableNameOverride.empty()
        ? std::filesystem::path(path).stem().string()
        : tableNameOverride;

    if (xbase::ramfs::is_virtual(path)) {
        auto rs = xbase::ramfs::open(path, /*create=*/true);
        if (!rs) {
            err = "could not create X64 RAM file";
            return false;
        }
        if (!serialize_x64_dbf(*rs, tableName, fields, err)) {
            return false;
        }
        rs->flush();
        if (!*rs) {
            err = "could not finalize X64 RAM file";
            return false;
        }
        return true;
    }

    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        err = "could not create X64 DBF file";
        return false;
    }

    if (!serialize_x64_dbf(out, tableName, fields, err)) {
        return false;
    }

    out.close();
    if (!out) {
        err = "could not finalize X64 DBF";
        return false;
    }

    return true;
}

std::string flavor_name(Flavor flavor)
{
    switch (flavor)
    {
    case Flavor::MSDOS: return "MSDOS/DBASE";
    case Flavor::FOX26: return "FOXPRO 2.6";
    case Flavor::VFP:   return "VFP";
    case Flavor::X64:   return "X64";
    }
    return "UNKNOWN";
}

bool supports_type_now(char code, Flavor flavor) noexcept
{
    const char T = (char)std::toupper((unsigned char)code);

    switch (flavor)
    {
    case Flavor::MSDOS:
    case Flavor::FOX26:
        switch (T)
        {
        case 'C':
        case 'N':
        case 'F':
        case 'D':
        case 'L':
        case 'M':
            return true;
        default:
            return false;
        }

    // VFP AND X64 ARE SPLIT HERE, AND THE SPLIT IS THE POINT. They shared one
    // case block until AIF-091 M2, so adding a type to one silently added it to
    // the other. `V` is a VFP format feature whose length lives in the hidden
    // `_NullFlags` column; whether x64 wants that mechanism, a different one, or
    // none is an OPEN DESIGN QUESTION and not something to answer by accident
    // through a shared switch. x64's list is byte-for-byte what it was.
    case Flavor::VFP:
        switch (T)
        {
        case 'C':
        case 'N':
        case 'F':
        case 'D':
        case 'L':
        case 'M':
        case 'I':
        case 'B':
        case 'Y':
        case 'T':
        case 'V':          // AIF-091 M2: Varchar. Q (Varbinary) is NOT yet here.
            return true;
        default:
            return false;
        }

    case Flavor::X64:
        switch (T)
        {
        case 'C':
        case 'N':
        case 'F':
        case 'D':
        case 'L':
        case 'M':
        case 'I':
        case 'B':
        case 'Y':
        case 'T':
        case 'W':          // DQ-0084 B0: BLOB, 8-byte DTX object id (x64 only)
            return true;
        default:
            return false;
        }
    }

    return false;
}

namespace {

// The create itself, after the caller has checked the name budget.
bool create_dbf_checked(const std::string& path_in,
                        const std::vector<FieldSpec>& fields,
                        Flavor flavor,
                        std::string& err)
{
    // EVERY WRITER THAT MAKES A TABLE COMES THROUGH HERE -- CREATE, COPY TO,
    // SORT TO, DDL -- and each writer below runs create_directories on the
    // parent. Given `DBF/SANDBOX/X` on a case-sensitive file system that made
    // a SECOND folder tree beside dbf/sandbox (measured 2026-12-22: SORT TO
    // DBF/SANDBOX/CN_S1 built data/DBF/SANDBOX/, and every later lookup of
    // that spelling then found the twin). The on-disk spelling is taken once
    // here so no writer can make a case-only twin of a folder or a table
    // (disk_case.hpp). RAM paths are left alone. Identity on Windows.
    const std::string path = xbase::ramfs::is_virtual(path_in)
        ? path_in
        : dottalk::diskcase::on_disk(std::filesystem::path(path_in)).string();

    if (!validate_lengths_for_flavor(fields, flavor, err)) {
        return false;
    }

    // In-memory tables (AIF-043 M1) are X64/v64 only -- the RAM byte store and
    // ramfs open path are wired for the v64 layout. Reject other flavors on a
    // virtual path with a clear message instead of a confusing ofstream failure.
    if (xbase::ramfs::is_virtual(path) && flavor != Flavor::X64) {
        err = "in-memory (mem) tables require X64 in M1";
        return false;
    }

    // A new table in the place of a protected one keeps the protection, and only
    // somebody who may change the old one makes it.
    const protect::Rule old_rule = protect::of_file(path);
    if (!protect::may_replace(path, err)) return false;
    if (old_rule.on && flavor != Flavor::X64) return protect::may_overwrite(path, err);

    switch (flavor)
    {
    case Flavor::VFP:
        return write_vfp_dbf(path, fields, err);
    case Flavor::X64:
        return write_x64_dbf(path, fields, err) && (!old_rule.on || protect::stamp(path, old_rule, err));
    case Flavor::FOX26:
        return write_classic_dbf(path, fields, TableFlavor::FOXPRO_26, err);
    case Flavor::MSDOS:
    default:
        return write_classic_dbf(path, fields, TableFlavor::MSDOS_DBASE, err);
    }
}

} // namespace

bool create_dbf(const std::string& path,
                const std::vector<FieldSpec>& fields,
                Flavor flavor,
                std::string& err)
{
    if (fields.empty()) {
        err = "no fields specified";
        return false;
    }

    // Here the path IS the table's home, so its name must fit the file system
    // WITH every file the engine later puts beside it (lock leases, journal,
    // PACK/FIELDMGR temps). Checked before anything is written, so a refusal
    // leaves nothing behind. Every command that makes a table (CREATE, COPY
    // TO, DDL CREATE, SORT TO, IMPORT, the catalogs) comes through here.
    // See include/xbase/table_name_budget.hpp (2026-12-15 PT).
    if (!xbase::name_budget::table_path_fits(path, err)) {
        return false;
    }
    return create_dbf_checked(path, fields, flavor, err);
}

// Identity-explicit overload (AIF-110): see header. Delegates everything to
// the path-based create; only the X64M table identity differs.
bool create_dbf(const std::string& path,
                const std::string& tableName,
                const std::vector<FieldSpec>& fields,
                Flavor flavor,
                std::string& err)
{
    if (fields.empty()) {
        err = "no fields specified";
        return false;
    }

    // This overload writes files that are NOT yet the table's home: the
    // founding caller is FIELDMGR's temp rewrite (<stem>.__fldtmp.dbf),
    // renamed into place afterwards, whose name is longer than the table's by
    // design and already inside the reserve. So the path need only be
    // creatable; the TABLE's name is checked against the cap.
    if (!xbase::name_budget::file_path_fits(path, err)) {
        return false;
    }
    if (!tableName.empty() && !xbase::name_budget::table_name_fits(tableName, err)) {
        return false;
    }

    if (tableName.empty() || flavor != Flavor::X64) {
        return create_dbf_checked(path, fields, flavor, err);
    }
    if (!validate_lengths_for_flavor(fields, flavor, err)) {
        return false;
    }
    return write_x64_dbf(path, fields, err, tableName);
}

} // namespace xbase::dbf_create
