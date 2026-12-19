// @dottalk.file v1
// subsystem: cli
// layer: implementation
// owns: .xcol column sidecar (columnar C1b)
// project: project.x64base.runtime
// lane: AIF-209
// owner: member.derald
// status: experimental
//
// See include/cli/xcol_store.hpp for the file layout and the freshness rule.
// Plan: docs/maintenance/lanes/columnar_storage/X64BASE_COLUMNAR_C1_PLAN_V1.md.
//
// PRIOR ART USED (and not rebuilt): DbArea::readRecordBlock / loadRecordRaw
// (the C0a block read path), DbArea::fieldNumFromBuffer (the exact double the
// FOR evaluator sees), DbArea::fieldIsNullFromBuffer, DbArea::writeGeneration
// (C1a), xbase::le byte order helpers, xbase::locks::try_lock_table, and the
// temp-file + rename swap PACK and ZAP use.

#include "cli/xcol_store.hpp"

#include "xbase.hpp"
#include "xbase_64.hpp"
#include "xbase_locks.hpp"
#include "xbase/byte_order.hpp"
#include "xbase/write_hooks.hpp"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <mutex>
#include <system_error>

namespace cli::xcol {
namespace {

namespace fs = std::filesystem;
namespace le = xbase::le;

constexpr char          kMagic[4]  = {'X', 'C', 'O', 'L'};
constexpr char          kEnd[8]    = {'X', 'C', 'O', 'L', 'E', 'N', 'D', '1'};
constexpr std::uint16_t kVersion   = 3;   // v2 (C2a): blank count per column block, D status 2;
                                          // v3 (C2b-2): N/F status 0 only for plain decimal text
constexpr std::size_t   kHeader    = 128;
constexpr std::size_t   kFooter    = 24;
constexpr std::size_t   kDirEntry  = 48;
constexpr std::size_t   kZoneBytes = 16;   // min and max key, each 16 bytes
constexpr std::size_t   kColIndex  = 8 + 8 + 4 + 4 + 8 + kZoneBytes * 2;   // 64
constexpr std::size_t   kBlockHead = 8 + 4 + 4;

// Header field offsets.
constexpr std::size_t H_VERSION = 4, H_FLAGS = 6, H_HEADER = 8, H_BLOCKROWS = 12,
                      H_GEN = 16, H_MTIME = 24, H_SIZE = 32, H_RECCOUNT = 40,
                      H_FINGER = 48, H_COLS = 56, H_BLOCKS = 60, H_DIR = 64,
                      H_INDEX = 72, H_BUILT = 80, H_TOTAL = 88, H_ROWS = 96;

std::uint64_t fnv1a(const unsigned char* p, std::size_t n, std::uint64_t h = 1469598103934665603ull)
{
    for (std::size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}

std::string upper(std::string s)
{
    for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// Value bytes per row in the column copy; 0 = the type has no column form.
std::uint32_t value_bytes(const xbase::FieldDef& f)
{
    switch (std::toupper(static_cast<unsigned char>(f.type))) {
        case 'N': case 'F': return 8;
        case 'C': case 'D': case 'L': case 'I': case 'Y': case 'T': return f.length;
        default: return 0;
    }
}

bool is_number(char t) { t = static_cast<char>(std::toupper(static_cast<unsigned char>(t))); return t == 'N' || t == 'F'; }

// Plain decimal text, padded with spaces: [+-]digits[.digits] with at least
// one digit (SQLSEL's is_numeric_literal over the trimmed text).
bool plain_decimal(const char* p, std::size_t n)
{
    std::size_t b = 0, e = n;
    while (b < e && p[b] == ' ') ++b;
    while (e > b && p[e - 1] == ' ') --e;
    if (b == e) return false;
    if (p[b] == '+' || p[b] == '-') ++b;
    bool digit = false, dot = false;
    for (std::size_t i = b; i < e; ++i) {
        const char c = p[i];
        if (c >= '0' && c <= '9') { digit = true; continue; }
        if (c == '.' && !dot) { dot = true; continue; }
        return false;
    }
    return digit;
}

// Descriptor fingerprint: names, types, widths, decimals, record length.
// Any structure change reads as stale whatever the generation says.
std::uint64_t fingerprint(const xbase::DbArea& a)
{
    std::string s;
    for (const auto& f : a.fields()) {
        s += upper(f.name); s += '\x1f'; s += f.type; s += '\x1f';
        s += std::to_string(f.length); s += '\x1f'; s += std::to_string(f.decimals); s += '\x1e';
    }
    s += std::to_string(a.recLength64());
    return fnv1a(reinterpret_cast<const unsigned char*>(s.data()), s.size());
}

struct Stamps {
    std::uint64_t gen = 0, size = 0, reccount = 0, finger = 0;
    std::int64_t mtime = 0;
};

bool table_stamps(xbase::DbArea& a, Stamps& st, std::string* err)
{
    std::error_code ec;
    const fs::path p(a.filename());
    const auto sz = fs::file_size(p, ec);
    if (ec) { if (err) *err = "cannot read the table's size: " + ec.message(); return false; }
    const auto mt = fs::last_write_time(p, ec);
    if (ec) { if (err) *err = "cannot read the table's modified time: " + ec.message(); return false; }
    st.size = static_cast<std::uint64_t>(sz);
    st.mtime = static_cast<std::int64_t>(mt.time_since_epoch().count());
    st.gen = a.writeGeneration();
    st.reccount = a.recCount64();
    st.finger = fingerprint(a);
    return true;
}

// Zone key: a 16-byte value whose memcmp order is the column's value order.
//   numbers  -> double mapped to an order-preserving big-endian uint64
//   I, Y     -> signed int mapped to an order-preserving big-endian uint64
//   T        -> (julian day, ms) as the same
//   C, D, L  -> the first 16 bytes of the field
void put_be64(unsigned char* p, std::uint64_t v)
{
    for (int i = 7; i >= 0; --i) { p[i] = static_cast<unsigned char>(v & 0xFF); v >>= 8; }
}
std::uint64_t order_double(double d)
{
    std::uint64_t u; std::memcpy(&u, &d, 8);
    return (u & 0x8000000000000000ull) ? ~u : (u | 0x8000000000000000ull);
}
// Inverse of order_double over a big-endian zone key.
double double_from_key(const unsigned char* k)
{
    std::uint64_t u = 0;
    for (int i = 0; i < 8; ++i) u = (u << 8) | k[i];
    u = (u & 0x8000000000000000ull) ? (u & ~0x8000000000000000ull) : ~u;
    double d; std::memcpy(&d, &u, 8);
    return d;
}
std::uint64_t order_signed(std::int64_t v) { return static_cast<std::uint64_t>(v) ^ 0x8000000000000000ull; }

void zone_key(char type, const unsigned char* val, std::uint32_t vb, unsigned char out[kZoneBytes])
{
    std::memset(out, 0, kZoneBytes);
    switch (std::toupper(static_cast<unsigned char>(type))) {
        case 'N': case 'F': { double d; std::memcpy(&d, val, 8); put_be64(out, order_double(d)); break; }
        case 'I': put_be64(out, order_signed(static_cast<std::int32_t>(le::load_u32(val)))); break;
        case 'Y': put_be64(out, order_signed(static_cast<std::int64_t>(le::load_u64(val)))); break;
        case 'T': {
            const std::int64_t jdn = static_cast<std::int32_t>(le::load_u32(val));
            const std::int64_t ms  = static_cast<std::int32_t>(le::load_u32(val + 4));
            put_be64(out, order_signed(jdn * 86400000LL + ms));
            break;
        }
        default: std::memcpy(out, val, std::min<std::size_t>(vb, kZoneBytes)); break;
    }
}

struct Column {
    int field1 = 0;              // 1-based field number in the table
    xbase::FieldDef def;
    std::uint32_t vb = 0;        // value bytes per row
    std::size_t rec_off = 0;     // byte offset of the field in the record
};

struct Zone {
    std::uint32_t nulls = 0, blanks = 0;
    bool have = false;
    unsigned char mn[kZoneBytes] = {}, mx[kZoneBytes] = {};
};

// One column block's zone: NULL and blank/unparsed counts, and the min and
// max order key of the values (status 0). Shared by build and verify.
Zone zone_of(char type, const unsigned char* status, const unsigned char* values,
             std::size_t rows, std::uint32_t vb)
{
    Zone z;
    unsigned char k[kZoneBytes];
    for (std::size_t i = 0; i < rows; ++i) {
        if (status[i] != 0) { if (status[i] == 1) ++z.nulls; else ++z.blanks; continue; }
        zone_key(type, values + i * vb, vb, k);
        if (!z.have) { std::memcpy(z.mn, k, kZoneBytes); std::memcpy(z.mx, k, kZoneBytes); z.have = true; }
        else {
            if (std::memcmp(k, z.mn, kZoneBytes) < 0) std::memcpy(z.mn, k, kZoneBytes);
            if (std::memcmp(k, z.mx, kZoneBytes) > 0) std::memcpy(z.mx, k, kZoneBytes);
        }
    }
    return z;
}

bool plan_columns(const xbase::DbArea& a, const std::vector<std::string>& want,
                  std::vector<Column>& cols, std::vector<std::string>& skipped, std::string* err)
{
    const auto& F = a.fields();
    std::size_t off = 1;   // record byte 0 is the delete flag
    std::vector<Column> all;
    for (std::size_t i = 0; i < F.size(); ++i) {
        Column c; c.field1 = static_cast<int>(i + 1); c.def = F[i]; c.vb = value_bytes(F[i]); c.rec_off = off;
        off += F[i].length;
        all.push_back(c);
    }
    if (off > a.recLength64()) { if (err) *err = "field widths exceed the record length"; return false; }
    if (want.empty()) {
        for (const auto& c : all) {
            if (c.vb) cols.push_back(c);
            else skipped.push_back(c.def.name + " (" + std::string(1, c.def.type) + ")");
        }
        return true;
    }
    for (const auto& w : want) {
        auto it = std::find_if(all.begin(), all.end(), [&](const Column& c) { return upper(c.def.name) == upper(w); });
        if (it == all.end()) { if (err) *err = "no field named " + w; return false; }
        if (!it->vb) { if (err) *err = "field " + it->def.name + " (" + std::string(1, it->def.type) + ") has no column form"; return false; }
        if (std::none_of(cols.begin(), cols.end(), [&](const Column& c) { return c.field1 == it->field1; }))
            cols.push_back(*it);
    }
    return true;
}

// Fill one column's status + value arrays for the row now loaded in `a`.
void encode_value(xbase::DbArea& a, const Column& c, const char* rec,
                  unsigned char& status, unsigned char* val)
{
    if (a.fieldIsNullFromBuffer(c.field1)) { status = 1; std::memset(val, 0, c.vb); return; }
    if (is_number(c.def.type)) {
        // Format v3 (C2b-2): status 0 only when the stored text is a PLAIN
        // decimal (optional sign, digits, at most one point, padding spaces),
        // the text SQLSEL's MIN/MAX compare as numbers (is_numeric_literal).
        // Anything else that strtod still reads ('1e5', hex, 'inf') is status
        // 2 like a blank, so no answer read from the copy can differ from one
        // read from the text.
        double d = 0.0;
        if (plain_decimal(rec + c.rec_off, c.def.length) && a.fieldNumFromBuffer(c.field1, d)) {
            status = 0; std::memcpy(val, &d, 8);
        } else { status = 2; std::memset(val, 0, 8); }
        return;
    }
    status = 0;
    std::memcpy(val, rec + c.rec_off, c.vb);
    // Format v2 (C2a): a D value that is not exactly eight digits (blank,
    // padded, junk) is status 2, so a block's date zone covers only values
    // the bound FOR leaf decides itself. The bytes are kept as they are.
    if (std::toupper(static_cast<unsigned char>(c.def.type)) == 'D') {
        bool digits = c.vb == 8;
        for (std::uint32_t i = 0; digits && i < c.vb; ++i) digits = val[i] >= '0' && val[i] <= '9';
        if (!digits) status = 2;
    }
}

struct Header {
    std::uint16_t version = 0;
    std::uint32_t block_rows = 0, cols = 0, blocks = 0;
    std::uint64_t dir = 0, index = 0, total = 0, rows = 0;
    std::int64_t built = 0;
    Stamps st;
};

bool read_header_footer(const std::string& path, Header& h, std::string& why,
                        std::vector<unsigned char>* header_bytes = nullptr)
{
    std::error_code ec;
    const auto sz = fs::file_size(path, ec);
    if (ec) { why = "no .xcol file"; return false; }
    if (sz < kHeader + kFooter) { why = "file too short (torn)"; return false; }
    std::ifstream in(path, std::ios::binary);
    if (!in) { why = "cannot open the .xcol file"; return false; }
    std::vector<unsigned char> hb(kHeader);
    in.read(reinterpret_cast<char*>(hb.data()), kHeader);
    if (!in || std::memcmp(hb.data(), kMagic, 4) != 0) { why = "not an .xcol file"; return false; }
    const unsigned char* p = hb.data();
    h.version = le::load_u16(p + H_VERSION);
    if (h.version != kVersion) { why = "unknown .xcol version " + std::to_string(h.version); return false; }
    h.block_rows = le::load_u32(p + H_BLOCKROWS);
    h.st.gen = le::load_u64(p + H_GEN);
    h.st.mtime = static_cast<std::int64_t>(le::load_u64(p + H_MTIME));
    h.st.size = le::load_u64(p + H_SIZE);
    h.st.reccount = le::load_u64(p + H_RECCOUNT);
    h.st.finger = le::load_u64(p + H_FINGER);
    h.cols = le::load_u32(p + H_COLS);
    h.blocks = le::load_u32(p + H_BLOCKS);
    h.dir = le::load_u64(p + H_DIR);
    h.index = le::load_u64(p + H_INDEX);
    h.built = static_cast<std::int64_t>(le::load_u64(p + H_BUILT));
    h.total = le::load_u64(p + H_TOTAL);
    h.rows = le::load_u64(p + H_ROWS);
    if (h.total != sz) { why = "file size does not match its header (torn)"; return false; }
    unsigned char fb[kFooter];
    in.seekg(static_cast<std::streamoff>(sz - kFooter), std::ios::beg);
    in.read(reinterpret_cast<char*>(fb), kFooter);
    if (!in || std::memcmp(fb, kEnd, 8) != 0) { why = "no footer (torn)"; return false; }
    if (le::load_u64(fb + 8) != fnv1a(hb.data(), kHeader)) { why = "header checksum mismatch (damaged)"; return false; }
    if (header_bytes) *header_bytes = std::move(hb);
    return true;
}

} // namespace

std::string sidecar_path(const xbase::DbArea& area)
{
    fs::path p(area.filename());
    p.replace_extension(".xcol");
    return p.string();
}

namespace {
// C3c (MERGECOL): when `old` is given, a block whose rows the old copy holds
// unchanged (same first record and row count, not in `dirty`) is taken from
// the old copy's values instead of being encoded from the rows. Its zones
// and checksums are then computed from those values exactly as for an
// encoded block, so the file is the one BUILDCOL would write.
struct Reuse {
    ColumnReader* old = nullptr;
    const std::vector<unsigned char>* dirty = nullptr;
    std::uint64_t expect_gen = 0, expect_reccount = 0, expect_size = 0;   // as the dirty list was taken
    std::uint32_t kept = 0, encoded = 0;
};
BuildReport build_impl(xbase::DbArea& a, const std::vector<std::string>& want, Reuse* reuse);
}

BuildReport build(xbase::DbArea& a, const std::vector<std::string>& want)
{
    return build_impl(a, want, nullptr);
}

namespace {
BuildReport build_impl(xbase::DbArea& a, const std::vector<std::string>& want, Reuse* reuse)
{
    BuildReport r;
    const auto t0 = std::chrono::steady_clock::now();
    if (!a.isOpen()) { r.error = "no table is open in this area"; return r; }
    if (a.versionByte() != xbase::DBF_VERSION_64) { r.error = "only x64 tables have a column copy (this table is not x64)"; return r; }
    if (a.isReadOnly()) { r.error = "the table is open read-only; BUILDCOL needs it open for writing so it can hold the table lock"; return r; }
    r.path = sidecar_path(a);

    std::vector<Column> cols;
    if (!plan_columns(a, want, cols, r.skipped, &r.error)) return r;
    if (cols.empty()) { r.error = "no field has a column form"; return r; }

    // Hold off cooperating writers for the build (xbase::locks table lock).
    const bool had_lock = xbase::locks::is_table_locked(a, nullptr);
    std::string lerr;
    if (!xbase::locks::try_lock_table(a, &lerr)) {
        r.error = "the table is locked by another session" + (lerr.empty() ? std::string() : " (" + lerr + ")");
        return r;
    }
    struct Unlock { xbase::DbArea& a; bool keep; ~Unlock() { if (!keep) xbase::locks::unlock_table(a); } } unlock{a, had_lock};

    Stamps st;
    if (!table_stamps(a, st, &r.error)) return r;
    if (reuse && (st.gen != reuse->expect_gen || st.reccount != reuse->expect_reccount || st.size != reuse->expect_size)) {
        r.error = "the table changed after its record of changes was read; run MERGECOL again";
        return r;
    }

    const std::string tmp = r.path + ".tmp";
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) { r.error = "cannot write " + tmp; return r; }
    std::vector<unsigned char> zero(kHeader, 0);
    out.write(reinterpret_cast<const char*>(zero.data()), kHeader);

    const std::uint64_t total = a.recCount64();
    const std::size_t reclen = static_cast<std::size_t>(a.recLength64());
    const std::uint32_t nblocks = static_cast<std::uint32_t>((total + kBlockRows - 1) / kBlockRows);
    std::vector<unsigned char> index;   // block index, written after the blocks
    index.reserve(static_cast<std::size_t>(nblocks) * (kBlockHead + cols.size() * kColIndex));
    std::uint64_t pos = kHeader;
    std::uint64_t data_hash = 1469598103934665603ull;
    auto emit = [&](const unsigned char* p, std::size_t n) {
        out.write(reinterpret_cast<const char*>(p), static_cast<std::streamsize>(n));
        data_hash = fnv1a(p, n, data_hash);
        pos += n;
    };

    std::vector<char> raw;
    std::vector<unsigned char> delflags;
    std::vector<std::vector<unsigned char>> status(cols.size()), values(cols.size());
    std::uint64_t first = 1;
    for (std::uint32_t b = 0; b < nblocks; ++b) {
        const std::size_t rows = static_cast<std::size_t>(std::min<std::uint64_t>(kBlockRows, total - first + 1));
        std::uint32_t deleted = 0;
        const bool keep = reuse && reuse->old && b < reuse->old->blocks() && b < reuse->dirty->size() &&
                          !(*reuse->dirty)[b] && reuse->old->block_first(b) == first &&
                          reuse->old->block_rows(b) == rows;
        if (keep) {
            BlockValues bv;
            std::string why;
            if (!reuse->old->read(b, bv, &why)) { r.error = "could not read the old copy: " + why; out.close(); fs::remove(tmp); return r; }
            delflags.assign(bv.deleted.begin(), bv.deleted.end());
            for (const auto d : delflags) deleted += d ? 1u : 0u;
            for (std::size_t c = 0; c < cols.size(); ++c) { status[c] = std::move(bv.status[c]); values[c] = std::move(bv.values[c]); }
            ++reuse->kept;
        } else {
        raw.clear();
        const std::size_t got = a.readRecordBlock(first, rows, raw);
        if (got != rows) { r.error = "could not read records " + std::to_string(first) + ".." + std::to_string(first + rows - 1); out.close(); fs::remove(tmp); return r; }
        delflags.assign(rows, 0);
        for (std::size_t c = 0; c < cols.size(); ++c) { status[c].assign(rows, 0); values[c].assign(rows * cols[c].vb, 0); }
        for (std::size_t i = 0; i < rows; ++i) {
            const char* rec = raw.data() + i * reclen;
            if (!a.loadRecordRaw(first + i, rec, reclen)) { r.error = "could not load record " + std::to_string(first + i); out.close(); fs::remove(tmp); return r; }
            if (a.isDeleted()) { delflags[i] = 1; ++deleted; }
            for (std::size_t c = 0; c < cols.size(); ++c)
                encode_value(a, cols[c], rec, status[c][i], values[c].data() + i * cols[c].vb);
        }
        if (reuse) ++reuse->encoded;
        }
        unsigned char bh[kBlockHead];
        le::store_u64(bh, first);
        le::store_u32(bh + 8, static_cast<std::uint32_t>(rows));
        le::store_u32(bh + 12, deleted);
        index.insert(index.end(), bh, bh + kBlockHead);
        emit(delflags.data(), delflags.size());
        for (std::size_t c = 0; c < cols.size(); ++c) {
            const std::uint64_t at = pos;
            const std::uint64_t h0 = fnv1a(status[c].data(), status[c].size());
            const std::uint64_t ch = fnv1a(values[c].data(), values[c].size(), h0);
            emit(status[c].data(), status[c].size());
            emit(values[c].data(), values[c].size());
            const Zone z = zone_of(cols[c].def.type, status[c].data(), values[c].data(), rows, cols[c].vb);
            unsigned char ci[kColIndex] = {};
            le::store_u64(ci, at);
            le::store_u64(ci + 8, pos - at);
            le::store_u32(ci + 16, z.nulls);
            le::store_u32(ci + 20, z.blanks);   // v2: blank/unparsed count (v1: have-zone flag)
            le::store_u64(ci + 24, ch);
            std::memcpy(ci + 32, z.mn, kZoneBytes);
            std::memcpy(ci + 48, z.mx, kZoneBytes);
            index.insert(index.end(), ci, ci + kColIndex);
        }
        first += rows;
    }

    // Column directory.
    const std::uint64_t dir_at = pos;
    for (const auto& c : cols) {
        unsigned char d[kDirEntry] = {};
        const std::string nm = c.def.name.substr(0, 31);
        std::memcpy(d, nm.data(), nm.size());
        le::store_u32(d + 32, static_cast<std::uint32_t>(c.field1));
        d[36] = static_cast<unsigned char>(c.def.type);
        d[37] = c.def.decimals;
        le::store_u32(d + 40, c.def.length);
        le::store_u32(d + 44, c.vb);
        emit(d, kDirEntry);
    }
    const std::uint64_t index_at = pos;
    emit(index.data(), index.size());

    const std::uint64_t file_total = pos + kFooter;
    unsigned char hb[kHeader] = {};
    std::memcpy(hb, kMagic, 4);
    le::store_u16(hb + H_VERSION, kVersion);
    le::store_u16(hb + H_FLAGS, 0);
    le::store_u32(hb + H_HEADER, static_cast<std::uint32_t>(kHeader));
    le::store_u32(hb + H_BLOCKROWS, kBlockRows);
    le::store_u64(hb + H_GEN, st.gen);
    le::store_u64(hb + H_MTIME, static_cast<std::uint64_t>(st.mtime));
    le::store_u64(hb + H_SIZE, st.size);
    le::store_u64(hb + H_RECCOUNT, st.reccount);
    le::store_u64(hb + H_FINGER, st.finger);
    le::store_u32(hb + H_COLS, static_cast<std::uint32_t>(cols.size()));
    le::store_u32(hb + H_BLOCKS, nblocks);
    le::store_u64(hb + H_DIR, dir_at);
    le::store_u64(hb + H_INDEX, index_at);
    le::store_u64(hb + H_BUILT, static_cast<std::uint64_t>(std::time(nullptr)));
    le::store_u64(hb + H_TOTAL, file_total);
    le::store_u64(hb + H_ROWS, total);

    unsigned char fb[kFooter];
    std::memcpy(fb, kEnd, 8);
    le::store_u64(fb + 8, fnv1a(hb, kHeader));
    le::store_u64(fb + 16, data_hash);
    out.write(reinterpret_cast<const char*>(fb), kFooter);
    out.seekp(0, std::ios::beg);
    out.write(reinterpret_cast<const char*>(hb), kHeader);
    out.flush();
    const bool wrote = static_cast<bool>(out);
    out.close();
    std::error_code ec;
    if (!wrote) { fs::remove(tmp, ec); r.error = "write failed: " + tmp; return r; }

    // The table must not have moved while we read it (a non-cooperating writer).
    Stamps after;
    if (!table_stamps(a, after, &r.error) || after.gen != st.gen || after.size != st.size ||
        after.mtime != st.mtime || after.reccount != st.reccount) {
        fs::remove(tmp, ec);
        if (r.error.empty()) r.error = "the table changed while the copy was being built; nothing was kept, run BUILDCOL again";
        return r;
    }
    fs::rename(tmp, r.path, ec);
    if (ec) { fs::remove(tmp, ec); r.error = "cannot move the copy into place: " + ec.message(); return r; }

    // The next write in this open moves the generation again (see
    // DbArea::rearmWriteGeneration), so the copy does not rely on file times.
    a.rearmWriteGeneration();
    delta_reset(a);   // C3a: the new copy holds every row written so far
    r.ok = true;
    r.rows = total;
    r.columns = static_cast<std::uint32_t>(cols.size());
    r.blocks = nblocks;
    r.file_bytes = file_total;
    r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return r;
}

} // namespace

Status status(xbase::DbArea& a)
{
    Status s;
    if (!a.isOpen()) { s.why = "no table open"; return s; }
    s.path = sidecar_path(a);
    Header h;
    if (!read_header_footer(s.path, h, s.why)) return s;
    s.file_bytes = h.total;
    s.rows = h.rows;
    s.columns = h.cols;
    s.built_unix = h.built;
    Stamps now;
    std::string err;
    if (!table_stamps(a, now, &err)) { s.state = State::Stale; s.why = err; return s; }
    s.state = State::Stale;
    if (now.finger != h.st.finger)        s.why = "table structure changed";
    else if (now.gen != h.st.gen)         s.why = "write generation " + std::to_string(h.st.gen) + " -> " + std::to_string(now.gen);
    else if (now.reccount != h.st.reccount) s.why = "record count " + std::to_string(h.st.reccount) + " -> " + std::to_string(now.reccount);
    else if (now.size != h.st.size)       s.why = "table size changed";
    else if (now.mtime != h.st.mtime)     s.why = "table modified time changed";
    else { s.state = State::Fresh; s.why.clear(); }
    if (s.state == State::Fresh && now.gen == 0) s.why = "checked by stamps only (generation 0)";
    return s;
}

VerifyReport verify(xbase::DbArea& a)
{
    VerifyReport v;
    const std::string path = sidecar_path(a);
    Header h;
    std::vector<unsigned char> hb;
    if (!read_header_footer(path, h, v.error, &hb)) return v;
    std::ifstream in(path, std::ios::binary);
    std::vector<unsigned char> all(static_cast<std::size_t>(h.total));
    in.read(reinterpret_cast<char*>(all.data()), static_cast<std::streamsize>(all.size()));
    if (!in) { v.error = "cannot read the .xcol file"; return v; }
    const std::size_t body_end = all.size() - kFooter;
    if (le::load_u64(all.data() + body_end + 16) != fnv1a(all.data() + kHeader, body_end - kHeader)) {
        v.error = "body checksum mismatch (damaged)"; return v;
    }
    if (h.dir + static_cast<std::uint64_t>(h.cols) * kDirEntry > body_end) { v.error = "column directory out of range"; return v; }
    std::vector<Column> cols(h.cols);
    const auto& F = a.fields();
    for (std::uint32_t c = 0; c < h.cols; ++c) {
        const unsigned char* d = all.data() + h.dir + c * kDirEntry;
        cols[c].field1 = static_cast<int>(le::load_u32(d + 32));
        cols[c].vb = le::load_u32(d + 44);
        if (cols[c].field1 < 1 || cols[c].field1 > static_cast<int>(F.size())) { v.error = "column names a field the table lacks"; return v; }
        cols[c].def = F[static_cast<std::size_t>(cols[c].field1 - 1)];
        std::size_t off = 1;
        for (int i = 1; i < cols[c].field1; ++i) off += F[static_cast<std::size_t>(i - 1)].length;
        cols[c].rec_off = off;
        if (cols[c].vb != value_bytes(cols[c].def)) { v.error = "column " + cols[c].def.name + " width differs from the table"; return v; }
    }
    const std::size_t reclen = static_cast<std::size_t>(a.recLength64());
    const unsigned char* ix = all.data() + h.index;
    std::vector<char> raw;
    std::vector<unsigned char> val(256);
    std::uint64_t expect_first = 1;
    for (std::uint32_t b = 0; b < h.blocks; ++b) {
        const std::uint64_t first = le::load_u64(ix);
        const std::uint32_t rows = le::load_u32(ix + 8);
        ix += kBlockHead;
        if (first != expect_first) { v.error = "block " + std::to_string(b) + " starts at the wrong record"; return v; }
        raw.clear();
        if (a.readRecordBlock(first, rows, raw) != rows) { v.error = "cannot read the table at record " + std::to_string(first); return v; }
        // Deleted flags sit just before the first column's data.
        const std::uint64_t col0 = le::load_u64(ix);
        const unsigned char* del = all.data() + col0 - rows;
        for (std::uint32_t c = 0; c < h.cols; ++c, ix += kColIndex) {
            const std::uint64_t at = le::load_u64(ix), len = le::load_u64(ix + 8), ch = le::load_u64(ix + 24);
            if (at + len > body_end || len != static_cast<std::uint64_t>(rows) * (1 + cols[c].vb)) { v.error = "column block out of range"; return v; }
            const unsigned char* stp = all.data() + at;
            const unsigned char* vp = stp + rows;
            if (fnv1a(vp, len - rows, fnv1a(stp, rows)) != ch) { v.error = "column " + cols[c].def.name + " block " + std::to_string(b) + " checksum mismatch"; return v; }
            if (val.size() < cols[c].vb) val.resize(cols[c].vb);
            for (std::uint32_t i = 0; i < rows; ++i) {
                const char* rec = raw.data() + static_cast<std::size_t>(i) * reclen;
                if (!a.loadRecordRaw(first + i, rec, reclen)) { v.error = "cannot load record " + std::to_string(first + i); return v; }
                if (c == 0 && (del[i] != 0) != a.isDeleted()) { v.error = "deleted flag differs at record " + std::to_string(first + i); return v; }
                unsigned char sv = 0;
                encode_value(a, cols[c], rec, sv, val.data());
                if (sv != stp[i] || std::memcmp(val.data(), vp + static_cast<std::size_t>(i) * cols[c].vb, cols[c].vb) != 0) {
                    v.error = "value differs: field " + cols[c].def.name + ", record " + std::to_string(first + i);
                    return v;
                }
                ++v.values;
            }
            // C2a reads the zones to skip blocks, so they are checked too.
            const Zone z = zone_of(cols[c].def.type, stp, vp, rows, cols[c].vb);
            if (z.nulls != le::load_u32(ix + 16) || z.blanks != le::load_u32(ix + 20) ||
                std::memcmp(z.mn, ix + 32, kZoneBytes) != 0 || std::memcmp(z.mx, ix + 48, kZoneBytes) != 0) {
                v.error = "column " + cols[c].def.name + " block " + std::to_string(b) + " zone (min/max) differs from its values";
                return v;
            }
        }
        v.rows += rows;
        expect_first = first + rows;
    }
    if (v.rows != a.recCount64()) { v.error = "the copy has " + std::to_string(v.rows) + " rows, the table " + std::to_string(a.recCount64()); return v; }
    v.ok = true;
    return v;
}

bool drop(xbase::DbArea& a, std::string* err)
{
    std::error_code ec;
    const std::string p = sidecar_path(a);
    fs::remove(p, ec);
    if (ec && fs::exists(p)) { if (err) *err = ec.message(); return false; }
    fs::remove(p + ".tmp", ec);
    delta_reset(a);
    return true;
}

// ---------------------------------------------------------------------------
// C3a delta (.xcold). Layout, little-endian:
//   header 48: "XCOLD\x01\0\0", copy gen u64, copy built i64, copy rows u64,
//              sessions u32, reserved u32, reserved u64
//   per session: gen_before u64, gen_after u64, reccount u64, size u64,
//                mtime i64, fingerprint u64, n u64, n x recno u64 (sorted)
//   footer 8: fnv1a of everything before it
// Rewritten whole at each session close (temp + rename), so a torn write
// leaves the old file. Ties to its copy by the copy's generation + build time.
namespace {

constexpr std::size_t kDeltaHeader = 48;
const char kDeltaMagic[8] = {'X', 'C', 'O', 'L', 'D', 1, 0, 0};

struct DeltaSession {
    std::uint64_t gen_before = 0, gen_after = 0, reccount = 0, size = 0, finger = 0;
    std::int64_t mtime = 0;
    std::vector<std::uint64_t> recnos;
};
struct DeltaFile {
    std::uint64_t copy_gen = 0, copy_rows = 0;
    std::int64_t copy_built = 0;
    std::vector<DeltaSession> sessions;
};

bool read_delta(const std::string& path, DeltaFile& d, std::string& why)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) { why = "no .xcold file"; return false; }
    std::vector<unsigned char> b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (b.size() < kDeltaHeader + 8 || std::memcmp(b.data(), kDeltaMagic, 8) != 0) { why = "delta file damaged (header)"; return false; }
    if (le::load_u64(b.data() + b.size() - 8) != fnv1a(b.data(), b.size() - 8)) { why = "delta file damaged (checksum)"; return false; }
    d.copy_gen = le::load_u64(b.data() + 8);
    d.copy_built = static_cast<std::int64_t>(le::load_u64(b.data() + 16));
    d.copy_rows = le::load_u64(b.data() + 24);
    const std::uint32_t n = le::load_u32(b.data() + 32);
    std::size_t at = kDeltaHeader;
    const std::size_t end = b.size() - 8;
    for (std::uint32_t i = 0; i < n; ++i) {
        if (at + 56 > end) { why = "delta file damaged (session)"; return false; }
        DeltaSession s;
        s.gen_before = le::load_u64(b.data() + at);
        s.gen_after = le::load_u64(b.data() + at + 8);
        s.reccount = le::load_u64(b.data() + at + 16);
        s.size = le::load_u64(b.data() + at + 24);
        s.mtime = static_cast<std::int64_t>(le::load_u64(b.data() + at + 32));
        s.finger = le::load_u64(b.data() + at + 40);
        const std::uint64_t k = le::load_u64(b.data() + at + 48);
        at += 56;
        if (k > (end - at) / 8) { why = "delta file damaged (records)"; return false; }
        s.recnos.resize(static_cast<std::size_t>(k));
        for (std::uint64_t j = 0; j < k; ++j, at += 8) s.recnos[static_cast<std::size_t>(j)] = le::load_u64(b.data() + at);
        d.sessions.push_back(std::move(s));
    }
    if (at != end) { why = "delta file damaged (length)"; return false; }
    return true;
}

bool write_delta(const std::string& path, const DeltaFile& d)
{
    std::vector<unsigned char> b(kDeltaHeader, 0);
    std::memcpy(b.data(), kDeltaMagic, 8);
    le::store_u64(b.data() + 8, d.copy_gen);
    le::store_u64(b.data() + 16, static_cast<std::uint64_t>(d.copy_built));
    le::store_u64(b.data() + 24, d.copy_rows);
    le::store_u32(b.data() + 32, static_cast<std::uint32_t>(d.sessions.size()));
    unsigned char w[8];
    const auto put = [&](std::uint64_t v) { le::store_u64(w, v); b.insert(b.end(), w, w + 8); };
    for (const auto& s : d.sessions) {
        put(s.gen_before); put(s.gen_after); put(s.reccount); put(s.size);
        put(static_cast<std::uint64_t>(s.mtime)); put(s.finger); put(s.recnos.size());
        for (const auto r : s.recnos) put(r);
    }
    put(fnv1a(b.data(), b.size()));
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
        out.flush();
        if (!out) return false;
    }
    std::error_code ec;
    fs::rename(tmp, path, ec);
    if (ec) { fs::remove(tmp, ec); return false; }
    return true;
}

// Open sessions in this process, by area.
struct Pending {
    std::uint64_t gen = 0;
    std::vector<std::uint64_t> recnos;
    // C3b (ruling C3-c): the table as this session found it, taken just after
    // its generation bump (so mtime is already new and is not kept).
    bool have_start = false;
    std::uint64_t start_reccount = 0, start_size = 0, start_finger = 0;
};
std::mutex& pending_mutex() { static std::mutex m; return m; }
std::map<const xbase::DbArea*, Pending>& pending() { static std::map<const xbase::DbArea*, Pending> m; return m; }

void hook_session_start(xbase::DbArea& a, std::uint64_t gen)
{
    try {
        std::error_code ec;
        if (!fs::exists(sidecar_path(a), ec)) return;   // no copy: nothing to keep fresh
        Stamps st;
        std::string err;
        const bool have = table_stamps(a, st, &err);
        std::lock_guard<std::mutex> lock(pending_mutex());
        Pending& p = pending()[&a];
        p.gen = gen;
        p.recnos.clear();
        p.have_start = have;
        p.start_reccount = st.reccount;
        p.start_size = st.size;
        p.start_finger = st.finger;
    } catch (...) {}
}

void hook_row_write(xbase::DbArea& a, std::uint64_t recno)
{
    try {
        std::lock_guard<std::mutex> lock(pending_mutex());
        const auto it = pending().find(&a);
        if (it != pending().end()) it->second.recnos.push_back(recno);
    } catch (...) {}
}

void hook_session_close(xbase::DbArea& a) noexcept
{
    try {
        Pending p;
        {
            std::lock_guard<std::mutex> lock(pending_mutex());
            const auto it = pending().find(&a);
            if (it == pending().end()) return;
            p = std::move(it->second);
            pending().erase(it);
        }
        if (p.gen == 0) return;
        Header h;
        std::string why;
        if (!read_header_footer(sidecar_path(a), h, why)) return;   // no copy now
        Stamps st;
        if (!table_stamps(a, st, &why)) return;
        const std::string path = delta_path(a);
        DeltaFile d;
        std::string dwhy;
        if (!read_delta(path, d, dwhy) || d.copy_gen != h.st.gen || d.copy_built != h.built) {
            d = DeltaFile{};
            d.copy_gen = h.st.gen;
            d.copy_built = h.built;
            d.copy_rows = h.rows;
        }
        std::sort(p.recnos.begin(), p.recnos.end());
        p.recnos.erase(std::unique(p.recnos.begin(), p.recnos.end()), p.recnos.end());
        DeltaSession s;
        s.gen_before = p.gen - 1;
        s.gen_after = p.gen;
        s.reccount = st.reccount;
        s.size = st.size;
        s.mtime = st.mtime;
        s.finger = st.finger;
        s.recnos = std::move(p.recnos);
        d.sessions.push_back(std::move(s));
        (void)write_delta(path, d);
    } catch (...) {}
}

// Installed once at start-up, in every process that links the CLI's column
// copy code (the ODBC driver and the BBS daemon do not).
const bool g_write_hooks_installed = [] {
    if (delta_enabled())
        xbase::write_hooks::install({hook_session_start, hook_row_write, hook_session_close});
    return true;
}();

} // namespace

std::string delta_path(const xbase::DbArea& area)
{
    fs::path p(area.filename());
    p.replace_extension(".xcold");
    return p.string();
}

bool delta_enabled()
{
    const char* v = std::getenv("DOTTALK_XCOL_DELTA");
    return !(v && (std::string(v) == "0" || std::string(v) == "OFF" || std::string(v) == "off"));
}

void delta_reset(xbase::DbArea& a)
{
    {
        std::lock_guard<std::mutex> lock(pending_mutex());
        pending().erase(&a);
    }
    std::error_code ec;
    const std::string p = delta_path(a);
    fs::remove(p, ec);
    fs::remove(p + ".tmp", ec);
}

namespace {
DeltaInfo delta_info_impl(xbase::DbArea& a, std::vector<unsigned char>* dirty);
}

DeltaInfo delta_info(xbase::DbArea& a) { return delta_info_impl(a, nullptr); }

namespace {
DeltaInfo delta_info_impl(xbase::DbArea& a, std::vector<unsigned char>* dirty)
{
    DeltaInfo di;
    if (!a.isOpen()) return di;
    Pending open;
    {
        std::lock_guard<std::mutex> lock(pending_mutex());
        const auto it = pending().find(&a);
        if (it != pending().end()) {
            di.open_session = true;
            open = it->second;
            std::sort(open.recnos.begin(), open.recnos.end());
            open.recnos.erase(std::unique(open.recnos.begin(), open.recnos.end()), open.recnos.end());
            di.open_rows = static_cast<std::uint64_t>(open.recnos.size());
        }
    }
    const std::string path = delta_path(a);
    std::error_code ec;
    const bool file = fs::exists(path, ec);
    di.present = file || di.open_session;
    if (!di.present) return di;
    Header h;
    std::string why;
    if (!read_header_footer(sidecar_path(a), h, why)) { di.valid = false; di.why = why; return di; }
    di.copy_gen = h.st.gen;
    Stamps now;
    if (table_stamps(a, now, &why)) di.gen_now = now.gen;
    DeltaFile d;
    if (file) {
        if (!read_delta(path, d, why)) { di.valid = false; di.why = why; return di; }
        if (d.copy_gen != h.st.gen || d.copy_built != h.built) { di.valid = false; di.why = "the delta belongs to an older copy"; return di; }
    }
    // C3b (ruling C3-c): this process's own open session on the area may be
    // read too: every generation before it has a closed session, it is the
    // generation now, and it found the table as the last closed session (or
    // the copy) left it. Its rows count as dirty for reading only.
    if (di.open_session && open.have_start && open.gen == now.gen && now.gen > h.st.gen) {
        bool chain = true;
        for (std::uint64_t g = h.st.gen + 1; chain && g < open.gen; ++g)
            chain = std::any_of(d.sessions.begin(), d.sessions.end(), [&](const DeltaSession& x) { return x.gen_after == g; });
        std::uint64_t rc = h.st.reccount, sz = h.st.size, fp = h.st.finger;
        if (!d.sessions.empty()) { rc = d.sessions.back().reccount; sz = d.sessions.back().size; fp = d.sessions.back().finger; }
        di.open_usable = chain && rc == open.start_reccount && sz == open.start_size && fp == open.start_finger &&
                         now.finger == fp && now.reccount >= h.rows;
    }
    if (!file) {
        di.why = "no closed session yet";
        if (dirty && di.open_usable) {
            dirty->assign(h.blocks, 0);
            for (const auto r : open.recnos)
                if (r >= 1 && r <= h.rows) (*dirty)[static_cast<std::size_t>((r - 1) / kBlockRows)] = 1;
        }
        return di;
    }
    di.sessions = static_cast<std::uint32_t>(d.sessions.size());
    std::vector<std::uint64_t> all;
    std::vector<std::uint64_t> gens;
    for (const auto& s : d.sessions) {
        all.insert(all.end(), s.recnos.begin(), s.recnos.end());
        gens.push_back(s.gen_after);
    }
    std::sort(all.begin(), all.end());
    all.erase(std::unique(all.begin(), all.end()), all.end());
    if (dirty) dirty->assign(h.blocks, 0);
    std::uint32_t last_block = std::numeric_limits<std::uint32_t>::max();
    for (const auto r : all) {
        if (r == 0 || r > h.rows) continue;   // a row past the copy's end is new, not changed
        ++di.changed_rows;
        const std::uint32_t blk = static_cast<std::uint32_t>((r - 1) / kBlockRows);
        if (blk != last_block) { ++di.dirty_blocks; last_block = blk; }
        if (dirty && blk < dirty->size()) (*dirty)[blk] = 1;
    }
    if (dirty && di.open_usable)
        for (const auto r : open.recnos)
            if (r >= 1 && r <= h.rows) (*dirty)[static_cast<std::size_t>((r - 1) / kBlockRows)] = 1;
    if (now.reccount > h.rows) di.new_rows = now.reccount - h.rows;
    // Complete: every generation after the copy's has a closed session.
    std::sort(gens.begin(), gens.end());
    di.complete = true;
    for (std::uint64_t g = h.st.gen + 1; g <= di.gen_now; ++g) {
        if (!std::binary_search(gens.begin(), gens.end(), g)) {
            di.complete = false;
            di.why = "generation " + std::to_string(g) + " has no closed session";
            break;
        }
    }
    if (!d.sessions.empty()) {
        // The session that closed LAST (the file's order) took the table's
        // final stamps; the generation now is the highest any session bumped
        // to (two areas can close in either order).
        const DeltaSession& s = d.sessions.back();
        std::uint64_t top = 0;
        for (const auto& x : d.sessions) top = std::max(top, x.gen_after);
        di.stamps_match = top == now.gen && s.reccount == now.reccount && s.size == now.size &&
                          s.mtime == now.mtime && s.finger == now.finger;
        if (di.complete && !di.stamps_match) {
            di.why = s.finger != now.finger ? "table structure changed" :
                     s.reccount != now.reccount ? "record count changed after the last session" :
                     s.size != now.size ? "table size changed after the last session" :
                     s.mtime != now.mtime ? "table modified time changed after the last session" :
                     "a later generation";
        }
    }
    return di;
}

} // namespace

std::string delta_line(xbase::DbArea& a)
{
    const DeltaInfo di = delta_info(a);
    if (!di.present) return {};
    std::string line = "XCOL DELTA  : ";
    if (!di.valid) return line + "unusable (" + di.why + ")";
    line += std::to_string(di.sessions) + " session(s), " + std::to_string(di.changed_rows) +
            " changed row(s) in " + std::to_string(di.dirty_blocks) + " block(s), " +
            std::to_string(di.new_rows) + " new row(s); generation " + std::to_string(di.copy_gen) +
            " -> " + std::to_string(di.gen_now);
    if (di.sessions > 0) {
        if (di.complete && di.stamps_match) line += ", complete";
        else line += ", incomplete (" + di.why + ")";
    }
    if (di.open_session) {
        line += "; open session here: " + std::to_string(di.open_rows) + " row(s)";
        if (di.open_usable) line += ", read here";   // C3b (ruling C3-c)
    }
    return line;
}

std::string status_line(xbase::DbArea& a)
{
    if (!a.isOpen()) return {};
    std::error_code ec;
    if (!fs::exists(sidecar_path(a), ec)) return {};
    const Status s = status(a);
    std::string line = "XCOL        : ";
    switch (s.state) {
        case State::Fresh:  line += "fresh"; break;
        case State::Stale:  line += "stale (" + s.why + ")"; break;
        case State::Absent: line += "unusable (" + s.why + ")"; return line;
    }
    line += ", " + std::to_string(s.rows) + " rows, " + std::to_string(s.columns) + " columns, " +
            std::to_string((s.file_bytes + 1023) / 1024) + " KB";
    if (s.built_unix > 0) {
        char buf[32] = {};
        const std::time_t t = static_cast<std::time_t>(s.built_unix);
        std::tm tmv{};
#if defined(_WIN32)
        localtime_s(&tmv, &t);
#else
        localtime_r(&t, &tmv);
#endif
        std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tmv);
        line += ", built " + std::string(buf);
    }
    if (s.state == State::Fresh && !s.why.empty()) line += " (" + s.why + ")";
    return line;
}


const ZoneRange* ZoneMap::cell(std::uint32_t block, int field1_no) const
{
    for (std::size_t c = 0; c < field1.size(); ++c)
        if (field1[c] == field1_no) return &cells[static_cast<std::size_t>(block) * field1.size() + c];
    return nullptr;
}

static_assert(kBlockRows == kBlockRowsPublic, "copy block size");

bool delta_read_enabled()
{
    static const bool on = [] {
        const char* v = std::getenv("DOTTALK_XCOL_DELTA_READ");
        return !(v && (std::string(v) == "0" || upper(v) == "OFF"));
    }();
    return on;
}

namespace {
// Fresh, or (C3b) stale with a complete delta whose stamps match the table
// now. On success `dirty` is per block (all 0 for a fresh copy) and rows_now
// is the table's record count. The failure text is the one a stale copy has
// always given, so a copy the delta cannot rescue reads exactly as before.
bool copy_usable(xbase::DbArea& a, std::vector<unsigned char>& dirty, std::uint32_t& ndirty,
                 std::uint64_t& rows_now, std::string& why)
{
    const Status st = status(a);
    dirty.clear();
    ndirty = 0;
    rows_now = st.rows;
    if (st.state == State::Fresh) { dirty.assign(static_cast<std::size_t>((st.rows + kBlockRows - 1) / kBlockRows), 0); return true; }
    why = st.state == State::Stale ? "stale (" + st.why + ")" : st.why;
    if (st.state != State::Stale || !delta_read_enabled()) return false;
    if (st.why == "table structure changed") return false;
    const DeltaInfo di = delta_info_impl(a, &dirty);
    const bool closed_ok = di.present && di.valid && di.sessions > 0 && di.complete && di.stamps_match && !di.open_session;
    const bool open_ok = di.present && di.valid && di.open_session && di.open_usable;
    if (!closed_ok && !open_ok) {
        dirty.clear();
        return false;
    }
    Stamps now;
    std::string err;
    if (!table_stamps(a, now, &err) || now.reccount < st.rows) { dirty.clear(); return false; }
    rows_now = now.reccount;
    ndirty = static_cast<std::uint32_t>(std::count(dirty.begin(), dirty.end(), static_cast<unsigned char>(1)));
    return true;
}
} // namespace

bool load_zone_map(xbase::DbArea& a, ZoneMap& zm, std::string* why)
{
    zm = ZoneMap{};
    auto fail = [&](const std::string& w) { if (why) *why = w; return false; };
    std::string uw;
    if (!copy_usable(a, zm.dirty, zm.dirty_blocks, zm.rows_now, uw)) return fail(uw);
    const std::string path = sidecar_path(a);
    Header h;
    std::string w;
    if (!read_header_footer(path, h, w)) return fail(w);
    const std::uint64_t ilen = static_cast<std::uint64_t>(h.blocks) * (kBlockHead + static_cast<std::uint64_t>(h.cols) * kColIndex);
    if (h.dir + static_cast<std::uint64_t>(h.cols) * kDirEntry > h.total || h.index + ilen > h.total - kFooter)
        return fail("index out of range");
    std::ifstream in(path, std::ios::binary);
    std::vector<unsigned char> dir(static_cast<std::size_t>(h.cols) * kDirEntry), ix(static_cast<std::size_t>(ilen));
    in.seekg(static_cast<std::streamoff>(h.dir));
    in.read(reinterpret_cast<char*>(dir.data()), static_cast<std::streamsize>(dir.size()));
    in.seekg(static_cast<std::streamoff>(h.index));
    in.read(reinterpret_cast<char*>(ix.data()), static_cast<std::streamsize>(ix.size()));
    if (!in) return fail("cannot read the block index");
    const auto& F = a.fields();
    std::vector<char> type(h.cols, 0);
    for (std::uint32_t c = 0; c < h.cols; ++c) {
        const int f1 = static_cast<int>(le::load_u32(dir.data() + c * kDirEntry + 32));
        if (f1 < 1 || f1 > static_cast<int>(F.size())) return fail("column names a field the table lacks");
        zm.field1.push_back(f1);
        type[c] = static_cast<char>(std::toupper(static_cast<unsigned char>(F[static_cast<std::size_t>(f1 - 1)].type)));
    }
    zm.blocks = h.blocks;
    zm.cells.resize(static_cast<std::size_t>(h.blocks) * h.cols);
    const unsigned char* p = ix.data();
    std::uint64_t expect = 1;
    for (std::uint32_t b = 0; b < h.blocks; ++b) {
        const std::uint64_t first = le::load_u64(p);
        const std::uint32_t rows = le::load_u32(p + 8);
        if (first != expect || rows == 0 || rows > h.block_rows) return fail("block index is inconsistent");
        zm.first.push_back(first);
        zm.rows.push_back(rows);
        expect = first + rows;
        p += kBlockHead;
        for (std::uint32_t c = 0; c < h.cols; ++c, p += kColIndex) {
            ZoneRange& z = zm.cells[static_cast<std::size_t>(b) * h.cols + c];
            if (b < zm.dirty.size() && zm.dirty[b]) continue;   // C3b: changed since the copy
            if (le::load_u32(p + 16) != 0 || le::load_u32(p + 20) != 0) continue;   // NULL or blank: unusable
            const unsigned char* mn = p + 32;
            const unsigned char* mx = p + 48;
            if (type[c] == 'N' || type[c] == 'F') {
                z.mn = double_from_key(mn);
                z.mx = double_from_key(mx);
                z.usable = !std::isnan(z.mn) && !std::isnan(z.mx);
            } else if (type[c] == 'D') {
                double lo = 0.0, hi = 0.0;
                bool ok = true;
                for (int i = 0; i < 8 && ok; ++i) {
                    ok = mn[i] >= '0' && mn[i] <= '9' && mx[i] >= '0' && mx[i] <= '9';
                    lo = lo * 10.0 + (mn[i] - '0');
                    hi = hi * 10.0 + (mx[i] - '0');
                }
                if (ok) { z.mn = lo; z.mx = hi; z.usable = true; }
            }
        }
    }
    if (expect != h.rows + 1) return fail("block index does not cover the table");
    if (zm.dirty.size() != zm.blocks) return fail("the copy changed while it was read");
    zm.copy_rows = h.rows;
    return true;
}


namespace {
bool env_is(const char* name, const char* value) {
    const char* v = std::getenv(name);
    return v && std::string(v) == value;
}
std::atomic<int> g_skip{-1}, g_trace{-1};
} // namespace

// g_skip holds the C2b-1 mode: 0 OFF, 1 AUTO, 2 ON (-1: not read yet).
static int mode_value() {
    int v = g_skip.load();
    if (v < 0) {
        v = 1;
        if (env_is("DOTTALK_XCOL_SKIP", "0") || env_is("DOTTALK_COLUMNAR", "0") ||
            env_is("DOTTALK_COLUMNAR", "OFF") || env_is("DOTTALK_COLUMNAR", "off")) v = 0;
        else if (env_is("DOTTALK_COLUMNAR", "ON") || env_is("DOTTALK_COLUMNAR", "on")) v = 2;
        g_skip.store(v);
    }
    return v;
}

bool skip_enabled() { return mode_value() != 0; }
void set_skip(bool on) {
    if (!on) { g_skip.store(0); return; }
    if (mode_value() != 2) g_skip.store(1);
}
Mode columnar_mode() {
    const int v = mode_value();
    return v == 0 ? Mode::Off : v == 2 ? Mode::On : Mode::Auto;
}
void set_columnar_mode(Mode m) { g_skip.store(m == Mode::Off ? 0 : m == Mode::On ? 2 : 1); }
const char* mode_name(Mode m) { return m == Mode::Off ? "OFF" : m == Mode::On ? "ON" : "AUTO"; }
bool report_line(bool used) { return trace_enabled() || (!used && mode_value() == 2); }

std::vector<SkipRange> false_ranges(const ZoneMap& zm,
                                    const std::function<bool(std::uint32_t)>& block_false,
                                    std::uint32_t* blocks_skipped) {
    std::vector<SkipRange> out;
    std::uint32_t n = 0;
    for (std::uint32_t b = 0; b < zm.blocks; ++b) {
        if (!block_false(b)) continue;
        ++n;
        const std::uint64_t first = zm.first[b];
        const std::uint64_t end = first + zm.rows[b];
        if (!out.empty() && out.back().end == first) out.back().end = end;
        else out.push_back({first, end});
    }
    if (blocks_skipped) *blocks_skipped = n;
    return out;
}

bool trace_enabled() {
    int v = g_trace.load();
    if (v < 0) { v = env_is("DOTTALK_XCOL_TRACE", "1") ? 1 : 0; g_trace.store(v); }
    return v == 1;
}
void set_trace(bool on) { g_trace.store(on ? 1 : 0); }


// ---- C2b-2: reading column VALUES -----------------------------------------
bool ColumnReader::open(xbase::DbArea& a, const std::vector<int>& field1s, std::string* why)
{
    auto fail = [&](const std::string& w) { if (why) *why = w; return false; };
    *this = ColumnReader{};
    {
        // C3b: a stale copy with a complete delta is read too; the caller
        // (load_zone_map's dirty list) never reads a dirty block from here.
        std::vector<unsigned char> dirty;
        std::uint32_t nd = 0;
        std::uint64_t rn = 0;
        std::string uw;
        if (!copy_usable(a, dirty, nd, rn, uw)) return fail(uw);
    }
    path_ = sidecar_path(a);
    Header h;
    std::string w;
    if (!read_header_footer(path_, h, w)) return fail(w);
    const std::uint64_t ilen = static_cast<std::uint64_t>(h.blocks) * (kBlockHead + static_cast<std::uint64_t>(h.cols) * kColIndex);
    if (h.dir + static_cast<std::uint64_t>(h.cols) * kDirEntry > h.total || h.index + ilen > h.total - kFooter)
        return fail("index out of range");
    std::ifstream in(path_, std::ios::binary);
    std::vector<unsigned char> dir(static_cast<std::size_t>(h.cols) * kDirEntry), ix(static_cast<std::size_t>(ilen));
    in.seekg(static_cast<std::streamoff>(h.dir));
    in.read(reinterpret_cast<char*>(dir.data()), static_cast<std::streamsize>(dir.size()));
    in.seekg(static_cast<std::streamoff>(h.index));
    in.read(reinterpret_cast<char*>(ix.data()), static_cast<std::streamsize>(ix.size()));
    if (!in) return fail("cannot read the block index");
    std::vector<std::uint32_t> at_col;   // requested column -> file column
    for (const int want : field1s) {
        bool found = false;
        for (std::uint32_t c = 0; c < h.cols; ++c) {
            if (static_cast<int>(le::load_u32(dir.data() + c * kDirEntry + 32)) != want) continue;
            at_col.push_back(c);
            vb_.push_back(le::load_u32(dir.data() + c * kDirEntry + 44));
            found = true;
            break;
        }
        if (!found) return fail("field " + std::to_string(want) + " is not in the copy");
    }
    cols_ = field1s.size();
    const unsigned char* p = ix.data();
    std::uint64_t expect = 1;
    for (std::uint32_t b = 0; b < h.blocks; ++b) {
        Block blk;
        blk.first = le::load_u64(p);
        blk.rows = le::load_u32(p + 8);
        if (blk.first != expect || blk.rows == 0 || blk.rows > h.block_rows) return fail("block index is inconsistent");
        expect = blk.first + blk.rows;
        const unsigned char* ci = p + kBlockHead;
        blk.deleted_at = le::load_u64(ci) - blk.rows;   // the flags sit just before column 0
        for (std::size_t k = 0; k < cols_; ++k) {
            const unsigned char* e = ci + static_cast<std::size_t>(at_col[k]) * kColIndex;
            Cell cell;
            cell.at = le::load_u64(e);
            cell.len = le::load_u64(e + 8);
            cell.nulls = le::load_u32(e + 16);
            cell.blanks = le::load_u32(e + 20);
            cell.check = le::load_u64(e + 24);
            if (cell.at + cell.len > h.total - kFooter ||
                cell.len != static_cast<std::uint64_t>(blk.rows) * (1 + vb_[k])) return fail("column block out of range");
            blk.cells.push_back(cell);
        }
        p += kBlockHead + static_cast<std::size_t>(h.cols) * kColIndex;
        blocks_.push_back(std::move(blk));
    }
    if (expect != h.rows + 1) return fail("block index does not cover the table");
    return true;
}

bool ColumnReader::read(std::uint32_t b, BlockValues& out, std::string* why)
{
    auto fail = [&](const std::string& w) { if (why) *why = w; return false; };
    if (b >= blocks_.size()) return fail("no such block");
    const Block& blk = blocks_[b];
    std::ifstream in(path_, std::ios::binary);
    out.first = blk.first;
    out.rows = blk.rows;
    out.deleted.resize(blk.rows);
    in.seekg(static_cast<std::streamoff>(blk.deleted_at));
    in.read(reinterpret_cast<char*>(out.deleted.data()), static_cast<std::streamsize>(blk.rows));
    out.status.resize(cols_);
    out.values.resize(cols_);
    std::vector<unsigned char> buf;
    for (std::size_t k = 0; k < cols_; ++k) {
        const Cell& cell = blk.cells[k];
        buf.resize(static_cast<std::size_t>(cell.len));
        in.seekg(static_cast<std::streamoff>(cell.at));
        in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
        if (!in) return fail("cannot read block " + std::to_string(b));
        if (fnv1a(buf.data() + blk.rows, buf.size() - blk.rows, fnv1a(buf.data(), blk.rows)) != cell.check)
            return fail("block " + std::to_string(b) + " checksum mismatch");
        out.status[k].assign(buf.begin(), buf.begin() + blk.rows);
        out.values[k].assign(buf.begin() + blk.rows, buf.end());
    }
    if (!in) return fail("cannot read block " + std::to_string(b));
    return true;
}

bool encode_rows(xbase::DbArea& a, const std::vector<int>& field1s,
                 std::uint64_t first, std::uint32_t rows, BlockValues& out, std::string* why)
{
    auto fail = [&](const std::string& w) { if (why) *why = w; return false; };
    std::vector<Column> all, cols;
    std::vector<std::string> skipped;
    std::string err;
    if (!plan_columns(a, {}, all, skipped, &err)) return fail(err);
    for (const int f1 : field1s) {
        const auto it = std::find_if(all.begin(), all.end(), [&](const Column& c) { return c.field1 == f1; });
        if (it == all.end()) return fail("field " + std::to_string(f1) + " has no column form");
        cols.push_back(*it);
    }
    out.first = first;
    out.rows = rows;
    out.deleted.assign(rows, 0);
    out.status.assign(cols.size(), {});
    out.values.assign(cols.size(), {});
    for (std::size_t c = 0; c < cols.size(); ++c) {
        out.status[c].assign(rows, 0);
        out.values[c].assign(static_cast<std::size_t>(rows) * cols[c].vb, 0);
    }
    if (rows == 0) return true;
    const std::size_t reclen = static_cast<std::size_t>(a.recLength64());
    std::vector<char> raw;
    const std::size_t got = a.readRecordBlock(first, rows, raw);
    if (got != rows) return fail("could not read records " + std::to_string(first) + ".." + std::to_string(first + rows - 1));
    for (std::uint32_t i = 0; i < rows; ++i) {
        const char* rec = raw.data() + static_cast<std::size_t>(i) * reclen;
        if (!a.loadRecordRaw(first + i, rec, reclen)) return fail("could not load record " + std::to_string(first + i));
        if (a.isDeleted()) out.deleted[i] = 1;
        for (std::size_t c = 0; c < cols.size(); ++c)
            encode_value(a, cols[c], rec, out.status[c][i], out.values[c].data() + static_cast<std::size_t>(i) * cols[c].vb);
    }
    return true;
}

MergeReport merge(xbase::DbArea& a)
{
    MergeReport m;
    if (!a.isOpen()) { m.build.error = "no table is open in this area"; return m; }
    const Status st = status(a);
    if (st.state == State::Absent) { m.build.error = "there is no column copy to merge into (" + st.why + "); run BUILDCOL"; return m; }
    if (st.state == State::Fresh) {
        std::error_code ec;
        if (!fs::exists(delta_path(a), ec)) { m.already_fresh = true; m.build.ok = true; m.build.path = sidecar_path(a); return m; }
    }
    std::vector<unsigned char> dirty;
    std::uint32_t nd = 0;
    std::uint64_t rows_now = 0;
    std::string why;
    // Stamps first: a write after this point changes them, and the build
    // (under the table lock) refuses if they moved.
    Stamps now;
    if (!table_stamps(a, now, &why)) { m.build.error = why; return m; }
    if (!copy_usable(a, dirty, nd, rows_now, why)) {
        m.build.error = "the copy's record of changes does not cover every write (" + why + "); run BUILDCOL";
        return m;
    }
    // The old copy's columns, in its order, so the new file names the same ones.
    Header h;
    if (!read_header_footer(sidecar_path(a), h, why)) { m.build.error = why; return m; }
    std::vector<std::string> names;
    std::vector<int> f1s;
    {
        std::ifstream in(sidecar_path(a), std::ios::binary);
        std::vector<unsigned char> dir(static_cast<std::size_t>(h.cols) * kDirEntry);
        in.seekg(static_cast<std::streamoff>(h.dir));
        in.read(reinterpret_cast<char*>(dir.data()), static_cast<std::streamsize>(dir.size()));
        if (!in) { m.build.error = "cannot read the copy's column directory"; return m; }
        const auto& F = a.fields();
        for (std::uint32_t c = 0; c < h.cols; ++c) {
            const int f1 = static_cast<int>(le::load_u32(dir.data() + c * kDirEntry + 32));
            if (f1 < 1 || f1 > static_cast<int>(F.size())) { m.build.error = "the copy names a field the table lacks"; return m; }
            f1s.push_back(f1);
            names.push_back(F[static_cast<std::size_t>(f1 - 1)].name);
        }
    }
    ColumnReader old;
    if (!old.open(a, f1s, &why)) { m.build.error = "cannot read the old copy: " + why; return m; }
    Reuse reuse;
    reuse.old = &old;
    reuse.dirty = &dirty;
    reuse.expect_gen = now.gen;
    reuse.expect_reccount = now.reccount;
    reuse.expect_size = now.size;
    m.dirty_blocks = nd;
    m.new_rows = rows_now > h.rows ? rows_now - h.rows : 0;
    m.build = build_impl(a, names, &reuse);
    m.kept = reuse.kept;
    m.encoded = reuse.encoded;
    return m;
}

} // namespace cli::xcol
