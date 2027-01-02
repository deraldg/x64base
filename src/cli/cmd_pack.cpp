// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_pack.cpp
// PACK -- physically removes deleted records by rewriting the DBF to a temp file
//         containing only non-deleted records, then atomically replaces the original.
//
// Memo-aware extension:
//   - legacy memo tables are still refused
//   - x64 M(8) memo tables are packed by rebuilding BOTH the DBF and the DTX sidecar
//   - x64 memo object ids are remapped to fresh ids in the new DTX
//   - x64 memo fields of ANY OTHER WIDTH are refused (2026-10-13). M(16) holds a
//     MemoRef token, not an id slot; the memo-aware path cannot see it, and the
//     plain path would strand every payload the removed rows named.
//
// POLICY (2026):
//   - Structural command (file-level operation)
//   - Leaves table CLOSED on success
//   - User must USE to reopen
//   - Indexes must be rebuilt/rebound after

// @dottalk.usage v1
// owner: DOT|PACK
// command: PACK
// category: destructive-table-structure
// status: supported
// noargs: destructive-current-table
// effect: compact-table-file
// mutates: table-file closes-table order-state memo-sidecar index-dirty-state
// usage-access: PACK USAGE
// summary:
//   Physically remove deleted records by rewriting the current DBF; x64 memo
//   tables rebuild both DBF and DTX sidecar with remapped memo ids.
//
// usage:
//   PACK USAGE
//   PACK
//
// examples:
//   PACK
//
// notes:
//   PACK USAGE prints usage before open-table checks.
//   PACK rewrites the current DBF with only non-deleted records and closes the table on success.
//   PACK supports x64 M(8) memo tables by rebuilding DBF and DTX together.
//     CORRECTED 2026-10-20: this was advertised and did NOT work. PACK released
//     the DBF handle and never the sidecar, so the DTX rename always failed and
//     the pack aborted. Fixed at the close site in cmd_PACK; proven by
//     m16_guard_regression.dts's M(8) arm. The sentence above was aspirational
//     until that date and is left standing because it states the intent.
//   Legacy memo tables are refused.
//   An x64 table holding a memo field of any width other than 8 is REFUSED, and
//     nothing is changed -- the table is not even closed. M(16) is a MemoRef
//     token rather than an object-id slot, so the memo-aware path does not see
//     it; the plain path would rewrite the DBF and leave the sidecar untouched,
//     stranding the payloads the removed rows named. WORKSPACES.SNAPSHOT is the
//     field this refusal exists for.
//   PACK needs the table EXCLUSIVELY (MW3, AIF-177, owner ruling 2026-12-15 PT):
//     it holds the engine table lock from before the area is closed until the
//     files are swapped and refuses, without waiting and with nothing changed,
//     while another session holds a table, record or write-intent lock (an open
//     ODBC transaction), a reader lease or a pending commit on the table.
//   Index containers must be rebuilt/rebound after PACK.
//
// risk:
//   requires_open_table: yes except usage
//   destructive_rewrite: yes
//   mutates_table_file: yes
//   mutates_memo_sidecar: x64 M(8) memo tables only
//   refuses_undecodable_memo_width: yes -- x64 M(n != 8), nothing changed
//   closes_table: yes
//   clears_order_state: yes
//   requires_exclusive_table: yes -- refused while another session holds the table
//
// related:
//   TURBOPACK
//   ZAP
//   RECALL
//

#include <algorithm>
#include "xbase/byte_order.hpp"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "xbase.hpp"
#include "xbase_64.hpp"
#include "xbase_locks.hpp"
#include "xbase/x64_memo_slot.hpp"
#include "textio.hpp"
#include "cli/command_output.hpp"
#include "cli/finish_temp_table.hpp"
#include "cli/order_state.hpp"
#include "cli/row_key_plan.hpp"   // identity_secure: the key counter outlives PACK
#include "memo/memostore.hpp"
#include "memo/memo_auto.hpp"   // cli_memo::memo_auto_on_close -- see the close site in cmd_PACK
#include <cctype>

// Optional path slot support (SETPATH)
#if __has_include("cli/cmd_setpath.hpp")
  #include "cli/cmd_setpath.hpp"
  #define HAVE_SETPATH 1
#else
  #define HAVE_SETPATH 0
#endif

// Optional CNX dirty marking
#if __has_include("cnx/cnx.hpp")
  #include "cnx/cnx.hpp"
  #define HAVE_CNX 1
#else
  #define HAVE_CNX 0
#endif

namespace fs = std::filesystem;

namespace {

struct MemoFieldInfo {
    int field1 = 0;             // 1-based field number
    std::size_t row_offset = 0; // byte offset within record image
};

static inline fs::path resolve_dbf_slot_path(fs::path p)
{
    if (p.empty()) return p;
    if (p.is_absolute()) return p;

#if HAVE_SETPATH
    try {
        fs::path root = dottalk::paths::get_slot(dottalk::paths::Slot::DBF);
        if (!root.empty() && fs::exists(root)) {
            return root / p;
        }
    } catch (...) {}
#endif

    try {
        return fs::absolute(p);
    } catch (...) {
        return p;
    }
}

static inline bool ends_with_ci(const std::string& s, const char* suffix)
{
    const std::string suf = (suffix ? std::string(suffix) : std::string{});
    if (s.size() < suf.size()) return false;

    const std::size_t off = s.size() - suf.size();
    for (std::size_t i = 0; i < suf.size(); ++i) {
        const unsigned char a = static_cast<unsigned char>(s[off + i]);
        const unsigned char b = static_cast<unsigned char>(suf[i]);
        if (std::tolower(a) != std::tolower(b)) return false;
    }
    return true;
}

static inline std::string s8(const fs::path& p)
{
#if defined(_WIN32)
    auto u = p.u8string();
    return std::string(u.begin(), u.end());
#else
    return p.string();
#endif
}

static inline void set_dbf_last_updated_and_reccount(
    std::vector<std::uint8_t>& hdrBlock,
    std::uint32_t recCount)
{
    if (hdrBlock.size() < 32) return;

    std::time_t now = std::time(nullptr);
    std::tm tmv{};
#if defined(_WIN32)
    localtime_s(&tmv, &now);
#else
    tmv = *std::localtime(&now);
#endif

    const std::uint8_t yy = static_cast<std::uint8_t>(tmv.tm_year % 100);
    const std::uint8_t mm = static_cast<std::uint8_t>(tmv.tm_mon + 1);
    const std::uint8_t dd = static_cast<std::uint8_t>(tmv.tm_mday);

    hdrBlock[1] = yy;
    hdrBlock[2] = mm;
    hdrBlock[3] = dd;

    hdrBlock[4] = static_cast<std::uint8_t>( recCount        & 0xFF);
    hdrBlock[5] = static_cast<std::uint8_t>((recCount >> 8)  & 0xFF);
    hdrBlock[6] = static_cast<std::uint8_t>((recCount >> 16) & 0xFF);
    hdrBlock[7] = static_cast<std::uint8_t>((recCount >> 24) & 0xFF);
}

static inline void set_x64_ext_record_count(
    std::vector<std::uint8_t>& hdrBlock,
    std::uint64_t recCount)
{
    if (hdrBlock.empty()) return;
    if (hdrBlock[0] != xbase::DBF_VERSION_64) return;

    const std::size_t off =
        sizeof(xbase::VfpHeader) + offsetof(xbase::LargeHeaderExtension, record_count);

    if (hdrBlock.size() < off + sizeof(std::uint64_t)) return;

    // AIF-186 M-b: little-endian on every host.
    xbase::le::store_u64(reinterpret_cast<unsigned char*>(hdrBlock.data()) + off,
                         static_cast<std::uint64_t>(recCount));
}

static inline std::uint16_t read_le16(const std::uint8_t* p)
{
    return static_cast<std::uint16_t>(p[0] | (static_cast<std::uint16_t>(p[1]) << 8));
}

static inline std::uint32_t read_le32(const std::uint8_t* p)
{
    return static_cast<std::uint32_t>(
        p[0] |
        (static_cast<std::uint32_t>(p[1]) << 8) |
        (static_cast<std::uint32_t>(p[2]) << 16) |
        (static_cast<std::uint32_t>(p[3]) << 24)
    );
}

// AIF-186 M-b: these said little-endian and were a host-order memcpy, true on
// x86 only. Now they are: the x64 memo slot (DTX object id) is LE on every host.
static inline std::uint64_t read_u64_le(const std::uint8_t* p)
{
    return ::xbase::le::load_u64(p);
}

static inline void write_u64_le(std::uint8_t* p, std::uint64_t v)
{
    ::xbase::le::store_u64(p, v);
}

static inline fs::path make_temp_path(const fs::path& orig, const std::string& /*tag*/)
{
    fs::path dir = orig.parent_path();
    std::string stem = orig.stem().string();
    std::string ext  = orig.extension().string();
    return dir / (stem + ".pack.tmp" + ext);
}

static inline fs::path make_bak_path(const fs::path& orig, const std::string& /*tag*/)
{
    fs::path dir = orig.parent_path();
    std::string stem = orig.stem().string();
    std::string ext  = orig.extension().string();
    return dir / (stem + ".pack.bak" + ext);
}

static inline fs::path dtx_path_for_dbf_path(const fs::path& dbf)
{
    fs::path p = dbf;
    p.replace_extension(".dtx");
    return p;
}

static void try_mark_index_dirty(const std::string& orderContainer)
{
    if (orderContainer.empty()) return;

    fs::path ip(orderContainer);
    std::string ext = textio::up(ip.extension().string());

#if HAVE_CNX && DOTTALK_HAS_XINDEX
    if (ext == ".CNX") {
        cnxfile::CNXHandle* h = nullptr;
        if (cnxfile::open(ip.string(), h) && h) {
            cnxfile::set_dirty(h, true);
            cnxfile::close(h);
            cli::cmdout::print_prefixed_message(
                "PACK", dottalk::helpdata::MessageId::PackCnxMarkedDirtyText,
                {{"file", s8(ip.filename())}});
            return;
        }
        cli::cmdout::print_prefixed_message(
            "PACK", dottalk::helpdata::MessageId::PackCnxCouldNotMarkText);
        return;
    }
#endif

    if (ext == ".INX" || ext == ".CDX") {
        cli::cmdout::print_prefixed_message(
            "PACK", dottalk::helpdata::MessageId::PackIndexRebuildText,
            {{"file", s8(ip.filename())}});
        return;
    }

    cli::cmdout::print_prefixed_message(
        "PACK", dottalk::helpdata::MessageId::PackOrderRebuildText,
        {{"file", s8(ip.filename())}});
}

static bool replace_file_with_backup(const fs::path& orig, const fs::path& tmp, const fs::path& bak)
{
    std::error_code ec;

    if (fs::exists(bak, ec)) {
        fs::remove(bak, ec);
    }

    fs::rename(orig, bak, ec);
    if (ec) {
        cli::cmdout::print_prefixed_message(
            "PACK", dottalk::helpdata::MessageId::PackFailedRenameBackupText,
            {{"detail", ec.message()}});
        return false;
    }

    fs::rename(tmp, orig, ec);
    if (ec) {
        cli::cmdout::print_prefixed_message(
            "PACK", dottalk::helpdata::MessageId::PackFailedReplaceText,
            {{"detail", ec.message()}});

        std::error_code ec2;
        fs::rename(bak, orig, ec2);
        if (ec2) {
            cli::cmdout::print_message(
                dottalk::helpdata::MessageId::PackRollbackFailedText,
                {{"detail", ec2.message()}});
        } else {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::PackOriginalRestoredText);
        }
        return false;
    }

    fs::remove(bak, ec);
    return true;
}

static bool replace_two_files_with_backup(const fs::path& origDbf,
                                          const fs::path& tmpDbf,
                                          const fs::path& bakDbf,
                                          const fs::path& origDtx,
                                          const fs::path& tmpDtx,
                                          const fs::path& bakDtx)
{
    std::error_code ec;

    if (fs::exists(bakDbf, ec)) fs::remove(bakDbf, ec);
    if (fs::exists(bakDtx, ec)) fs::remove(bakDtx, ec);

    fs::rename(origDbf, bakDbf, ec);
    if (ec) {
        cli::cmdout::print_prefixed_message(
            "PACK", dottalk::helpdata::MessageId::PackFailedRenameDbfBackupText,
            {{"detail", ec.message()}});
        return false;
    }

    ec.clear();
    if (fs::exists(origDtx)) {
        fs::rename(origDtx, bakDtx, ec);
        if (ec) {
            cli::cmdout::print_prefixed_message(
                "PACK", dottalk::helpdata::MessageId::PackFailedRenameDtxBackupText,
                {{"detail", ec.message()}});
            std::error_code ec2;
            fs::rename(bakDbf, origDbf, ec2);
            return false;
        }
    }

    ec.clear();
    fs::rename(tmpDbf, origDbf, ec);
    if (ec) {
        cli::cmdout::print_prefixed_message(
            "PACK", dottalk::helpdata::MessageId::PackFailedReplaceDbfText,
            {{"detail", ec.message()}});

        std::error_code ec2;
        if (fs::exists(bakDtx)) fs::rename(bakDtx, origDtx, ec2);
        ec2.clear();
        fs::rename(bakDbf, origDbf, ec2);
        return false;
    }

    ec.clear();
    fs::rename(tmpDtx, origDtx, ec);
    if (ec) {
        cli::cmdout::print_prefixed_message(
            "PACK", dottalk::helpdata::MessageId::PackFailedReplaceDtxText,
            {{"detail", ec.message()}});

        std::error_code ec2;
        fs::remove(origDbf, ec2);
        ec2.clear();
        fs::rename(bakDbf, origDbf, ec2);
        ec2.clear();
        if (fs::exists(bakDtx)) fs::rename(bakDtx, origDtx, ec2);
        return false;
    }

    fs::remove(bakDbf, ec);
    fs::remove(bakDtx, ec);
    return true;
}

// THE GATE FOUND THIS ONE, NOT THE CENSUS (R149, AIF-172). A hand sweep for
// the NAME is_x64_memo_field missed it, because it spelled the predicate inline
// with a bare 8. It is the function whose FALSE answer sent the M(16) catalog
// down the plain pack path with its payloads stranded.
static bool has_x64_memo_fields(const xbase::DbArea& a)
{
    if (a.versionByte() != xbase::DBF_VERSION_64) return false;

    // DQ-0084 B0: a BLOB W(8) slot names a DTX object too. PACK must carry
    // those objects, or it strands them exactly as it once stranded M(16).
    for (const auto& f : a.fields()) {
        if (xbase::is_x64_object_slot(f, /*is_x64=*/true)) {
            return true;
        }
    }
    return false;
}

// AN M(8) SLOT IS EMPTY WHEN IT IS ALL ZEROS *OR* ALL SPACES, and only the first
// of those was recognised. APPEND leaves the slot as eight ASCII SPACES, so
// read_u64_le returns 0x2020202020202020 -- decimal 2314885530818453536 -- which
// is not 0, so the old code looked that "id" up, failed, and printed
//
//   PACK: warning -- memo object 2314885530818453536 not found, clearing reference
//
// once per appended row, on every successful memo pack. The OUTCOME was already
// right (the slot is written as 0 either way); the DIAGNOSIS named an object that
// never existed, and a warning that cries wolf on normal data teaches the reader
// to skip warnings.
//
// THE TREE ALREADY KNEW ABOUT THIS SLOT STATE. AIF-163's reachability measurement
// counts a slot reading 0 or 0x2020202020202020 as empty -- "the blank-slot
// defect" -- and memo_verify.cpp reaches the same answer by a different road: it
// reads the slot as a STRING, so eight spaces trim to empty and land in
// empty_refs. PACK reads RAW BYTES, which is why it alone saw a number. The
// asymmetry was the bug, not the data.
//
// Normalising to 0 on the way out is deliberate: the packed table gets clean
// zeros where the source had spaces, which is what every other path here writes.
static bool x64_memo_slot_is_empty(const std::uint8_t* p)
{
    bool all_zero = true;
    bool all_space = true;
    for (std::size_t i = 0; i < 8; ++i) {
        if (p[i] != 0x00) all_zero  = false;
        if (p[i] != 0x20) all_space = false;
    }
    return all_zero || all_space;
}

// THE DESCRIPTOR TERMINATOR IS NOT AT THE END OF AN x64 HEADER BLOCK, and the
// check that assumed it was fired on EVERY x64 table -- including a plain one
// PACK then compacted successfully, which is how it was finally diagnosed as a
// false alarm rather than a property of memo tables.
//
// Classic/VFP: header_size points JUST PAST the 0x0D that ends the descriptor
// area, so the last byte of the block IS the terminator and `back()` is right.
//
// x64: data_start_64 points past the descriptors AND past the optional X64M
// metadata block, so the last byte of the block is normally METADATA. The
// terminator sits at the end of the descriptor area -- descriptors begin at
// LARGE_HEADER_SIZE and run in 32-byte steps -- which is where this looks.
// Measured on WORKSPACES: descriptors from 96, terminator at 800, 22 fields.
//
// This REPLACES the assumption with the real question rather than silencing the
// warning: a malformed x64 header with no terminator anywhere in the block still
// warns.
static bool header_block_has_terminator(const std::vector<std::uint8_t>& hdr)
{
    if (hdr.empty()) return false;

    if (hdr[0] != xbase::DBF_VERSION_64) {
        return hdr.back() == xbase::HEADER_TERM_BYTE;
    }

    for (std::size_t off = xbase::LARGE_HEADER_SIZE; off < hdr.size(); off += 32) {
        if (hdr[off] == xbase::HEADER_TERM_BYTE) return true;
    }
    return false;
}

// MEMO-TYPED FIELDS THIS PACK PATH CANNOT DECODE, and why that is a refusal
// rather than a fallback (measured 2026-10-13).
//
// Everything above gates on f.length == 8 -- the x64 uint64 object-id slot,
// xbase::X64_MEMO_FIELD_LEN. A SECOND CONVENTION EXISTS AND THIS FILE CANNOT
// READ IT: WORKSPACES.SNAPSHOT is M(16), holding a 16-hex MemoRef token rather
// than an id slot. It is built that way deliberately (cmd_workspace.cpp sets
// m.len = 16) and read back with get_by_name() like a character field. So
// collect_x64_memo_fields() skips it, has_x64_memo_fields() returns false, and
// the catalog has been taking the PLAIN path: DBF rewritten, DTX untouched.
//
// THE PLAIN PATH DOES NOT DELETE THE PAYLOADS -- IT STRANDS THEM, which is
// harder to notice and harder to undo. Measured on the live catalog: 282 rows,
// 148 delete-flagged, 121 SNAPSHOT tokens against exactly 121 DTX objects. A
// plain pack drops the 148 rows and keeps every byte they named, so 110 objects
// / 2,305,296 bytes become unreachable -- still on disk, no longer named by any
// row, and NOT collectable by MEMO GC either, because memo_verify.cpp gates on
// this same width and takes an early return above its orphan computation.
// Neither history nor garbage. PAYLOAD_SHA does not rescue them: the identity
// lives in the row the pack just removed.
//
// A SECOND, INDEPENDENT HAZARD sits on the same table and is already recorded
// in include/xbase_64.hpp: "this slot must not gate a PACK ... a pack that
// renumbers without a live sequence reissues WS_IDs, and it does so without
// printing anything."
//
// WIDENING THE PREDICATE IS NOT THE FIX HERE. It would let MEMO GC begin
// COLLECTING those 110 objects, and whether a retired workspace's snapshot is
// garbage is a retention ruling (D10.3 says retirement leaves a record rather
// than a hole). A guard does not get to decide that. Refuse, and let the ruling
// arrive on its own schedule.
static std::vector<std::string> undecodable_x64_memo_fields(const xbase::DbArea& a)
{
    std::vector<std::string> out;
    if (a.versionByte() != xbase::DBF_VERSION_64) return out;

    // ONE OWNER FOR THE WIDTH QUESTION (R149). This loop used to spell the test
    // `type == 'M' && length != 8` inline, which is the same predicate in the
    // negative -- and the ninth place it was written down.
    for (const auto& f : a.fields()) {
        if (xbase::is_undecodable_x64_memo_field(f, /*is_x64=*/true)) {
            out.push_back(f.name);
        }
    }
    return out;
}

static std::vector<MemoFieldInfo> collect_x64_memo_fields(const xbase::DbArea& a)
{
    std::vector<MemoFieldInfo> out;
    if (a.versionByte() != xbase::DBF_VERSION_64) return out;

    std::size_t off = 1; // delete flag
    const auto& fsf = a.fields();
    for (std::size_t i = 0; i < fsf.size(); ++i) {
        const auto& f = fsf[i];
        if (xbase::is_x64_object_slot(f, /*is_x64=*/true)) {   // M(8) or BLOB W(8)
            out.push_back(MemoFieldInfo{
                static_cast<int>(i) + 1,
                off
            });
        }
        off += f.length;
    }
    return out;
}

static bool compute_safe_record_count(const fs::path& origPath,
                                      std::uint16_t headerLen,
                                      std::uint16_t recordLen,
                                      std::uint32_t headerRecCount,
                                      std::uint32_t& actualRecCount,
                                      std::uint32_t& safeRecCount,
                                      std::string& err)
{
    actualRecCount = 0;
    safeRecCount = 0;
    err.clear();

    std::error_code ec;
    const auto fileSize = fs::file_size(origPath, ec);
    if (ec) {
        err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackFileSizeError, {{"detail", ec.message()}});
        return false;
    }

    if (fileSize < headerLen) {
        err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackShortFile);
        return false;
    }

    const std::uintmax_t payloadBytes = fileSize - static_cast<std::uintmax_t>(headerLen);
    std::uintmax_t usableBytes = payloadBytes;

    if (usableBytes > 0) {
        std::ifstream tail(origPath, std::ios::binary);
        if (tail) {
            tail.seekg(static_cast<std::streamoff>(fileSize - 1), std::ios::beg);
            char last = 0;
            tail.read(&last, 1);
            if (tail && static_cast<unsigned char>(last) == 0x1A) {
                --usableBytes;
            }
        }
    }

    actualRecCount = static_cast<std::uint32_t>(usableBytes / recordLen);
    safeRecCount = std::min(headerRecCount, actualRecCount);
    return true;
}

static bool pack_x64_memo_table(const fs::path& origPath,
                                const fs::path& tmpPath,
                                const fs::path& bakPath,
                                std::uint32_t& kept_out,
                                std::uint32_t& deleted_out,
                                std::string& err,
                                const std::vector<MemoFieldInfo>& memoFields)
{
    kept_out = 0;
    deleted_out = 0;
    err.clear();

    const fs::path origDtx = dtx_path_for_dbf_path(origPath);
    const fs::path tmpDtx  = make_temp_path(origDtx, "pack");
    const fs::path bakDtx  = make_bak_path(origDtx, "pack");

    if (!fs::exists(origDtx)) {
        err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackMissingSidecar, {{"path", s8(origDtx)}});
        return false;
    }

    std::ifstream src(origPath, std::ios::binary);
    if (!src) {
        err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackCannotOpenReadText);
        return false;
    }

    std::uint8_t hdr32[32]{};
    src.read(reinterpret_cast<char*>(hdr32), 32);
    if (!src) {
        err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackFailedRead32Text);
        return false;
    }

    const std::uint32_t origRecCount = read_le32(hdr32 + 4);
    const std::uint16_t headerLen    = read_le16(hdr32 + 8);
    const std::uint16_t recordLen    = read_le16(hdr32 + 10);

    if (headerLen < 33 || recordLen < 1 || headerLen > 4096) {
        err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackInvalidHeaderText, {{"hl", std::to_string(headerLen)}, {"rl", std::to_string(recordLen)}});
        return false;
    }

    std::uint32_t actualRecCount = 0;
    std::uint32_t safeRecCount = 0;
    if (!compute_safe_record_count(origPath, headerLen, recordLen, origRecCount,
                                   actualRecCount, safeRecCount, err)) {
        return false;
    }

    std::vector<std::uint8_t> headerBlock(headerLen);
    src.seekg(0, std::ios::beg);
    src.read(reinterpret_cast<char*>(headerBlock.data()), headerLen);
    if (!src) {
        err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackFailedReadHeaderBlockText);
        return false;
    }
    src.close();

    if (!header_block_has_terminator(headerBlock)) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::PackHeaderNoTerminatorText);
    }

    if (origRecCount != actualRecCount) {
        cli::cmdout::print_prefixed_message(
            "PACK", dottalk::helpdata::MessageId::PackHeaderCountMismatchText,
            {{"orig", std::to_string(origRecCount)},
             {"actual", std::to_string(actualRecCount)},
             {"safe", std::to_string(safeRecCount)}});
    }

    dottalk::memo::MemoStore oldStore;
    {
        const auto r = oldStore.open_read_only(origDtx.string());
        if (!r.ok) {
            err = r.error.empty() ? cli::cmdout::message_text(dottalk::helpdata::MessageId::PackOpenDtxError) : r.error;
            return false;
        }
    }

    dottalk::memo::MemoStore newStore;
    {
        const auto r = newStore.open(tmpDtx.string(), dottalk::memo::OpenMode::TruncateAndCreate);
        if (!r.ok) {
            err = r.error.empty() ? cli::cmdout::message_text(dottalk::helpdata::MessageId::PackCreateDtxError) : r.error;
            return false;
        }
    }

    std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
    if (!out) {
        err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackCannotCreateTempText, {{"path", s8(tmpPath)}});
        newStore.close();
        fs::remove(tmpDtx);
        return false;
    }

    set_dbf_last_updated_and_reccount(headerBlock, 0);
    set_x64_ext_record_count(headerBlock, 0);

    out.write(reinterpret_cast<const char*>(headerBlock.data()),
              static_cast<std::streamsize>(headerBlock.size()));
    if (!out) {
        err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackFailedWriteInitialHeaderText);
        out.close();
        fs::remove(tmpPath);
        newStore.close();
        fs::remove(tmpDtx);
        return false;
    }

    src.open(origPath, std::ios::binary);
    if (!src) {
        err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackCannotReopenText);
        out.close();
        fs::remove(tmpPath);
        newStore.close();
        fs::remove(tmpDtx);
        return false;
    }

    src.seekg(static_cast<std::streamoff>(headerLen), std::ios::beg);

    std::vector<std::uint8_t> recbuf(recordLen);

    for (std::uint32_t i = 0; i < safeRecCount; ++i) {
        src.read(reinterpret_cast<char*>(recbuf.data()), recordLen);
        if (!src) {
            err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackFailedReadRecordsText);
            src.close();
            out.close();
            fs::remove(tmpPath);
            newStore.close();
            fs::remove(tmpDtx);
            return false;
        }

        if (!recbuf.empty() && recbuf[0] == static_cast<std::uint8_t>(xbase::IS_DELETED)) {
            ++deleted_out;
            continue;
        }

        for (const auto& mf : memoFields) {
            if (mf.row_offset + 8 > recbuf.size()) {
                err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackMemoOffsetError);
                src.close();
                out.close();
                fs::remove(tmpPath);
                newStore.close();
                fs::remove(tmpDtx);
                return false;
            }

            if (x64_memo_slot_is_empty(recbuf.data() + mf.row_offset)) {
                write_u64_le(recbuf.data() + mf.row_offset, 0);
                continue;
            }

            const std::uint64_t old_id = read_u64_le(recbuf.data() + mf.row_offset);

            // DQ-0084 B0: carry the object AS IT IS -- text stays a TextUtf8
            // object, bytes stay a Binary object. This used get_text_id(), which
            // REFUSES a Binary object, so PACK reported "not found" and zeroed
            // the slot of every BLOB (and of every binary-flagged memo, the
            // ODBC D7 shape) -- silent loss of the bytes.
            std::string text;
            std::string memo_err;
            auto kind = dottalk::memo::MemoPayloadKind::Unknown;
            if (!oldStore.get_payload_id(old_id, text, &kind)) {
                cli::cmdout::print_prefixed_message(
                    "PACK", dottalk::helpdata::MessageId::PackMemoNotFoundText,
                    {{"id", std::to_string(old_id)}});
                write_u64_le(recbuf.data() + mf.row_offset, 0);
                continue;
            }

            std::uint64_t new_id = 0;
            if (kind == dottalk::memo::MemoPayloadKind::Binary) {
                if (!newStore.update_binary_id(0, text, new_id, &memo_err)) new_id = 0;
            } else {
                new_id = newStore.put_text_id(text, &memo_err);
            }
            if (new_id == 0) {
                err = memo_err.empty()
                    ? cli::cmdout::message_text(dottalk::helpdata::MessageId::PackMemoCreateError, {{"id", std::to_string(old_id)}})
                    : memo_err;
                src.close();
                out.close();
                fs::remove(tmpPath);
                newStore.close();
                fs::remove(tmpDtx);
                return false;
            }

            write_u64_le(recbuf.data() + mf.row_offset, new_id);
        }

        out.write(reinterpret_cast<const char*>(recbuf.data()), recordLen);
        if (!out) {
            err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackFailedWriteRecordsText);
            src.close();
            out.close();
            fs::remove(tmpPath);
            newStore.close();
            fs::remove(tmpDtx);
            return false;
        }

        ++kept_out;
    }

    const char eof_marker = static_cast<char>(0x1A);
    out.write(&eof_marker, 1);
    if (!out) {
        err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackFailedWriteEofText);
        src.close();
        out.close();
        fs::remove(tmpPath);
        newStore.close();
        fs::remove(tmpDtx);
        return false;
    }

    set_dbf_last_updated_and_reccount(headerBlock, kept_out);
    set_x64_ext_record_count(headerBlock, static_cast<std::uint64_t>(kept_out));
    // Columnar C1a: the packed table reads as changed (xbase_64.hpp).
    xbase::bump_write_generation_in_header(headerBlock.data(), headerBlock.size());

    out.seekp(0, std::ios::beg);
    out.write(reinterpret_cast<const char*>(headerBlock.data()),
              static_cast<std::streamsize>(headerBlock.size()));
    if (!out) {
        err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackFailedRewriteHeaderText);
        src.close();
        out.close();
        fs::remove(tmpPath);
        newStore.close();
        fs::remove(tmpDtx);
        return false;
    }

    out.flush();
    if (!out) {
        err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackFlushError, {{"file", "DBF"}});
        src.close();
        out.close();
        fs::remove(tmpPath);
        newStore.close();
        fs::remove(tmpDtx);
        return false;
    }

    const auto fr = newStore.flush();
    if (!fr.ok) {
        err = fr.error.empty() ? cli::cmdout::message_text(dottalk::helpdata::MessageId::PackFlushError, {{"file", "DTX"}}) : fr.error;
        src.close();
        out.close();
        fs::remove(tmpPath);
        newStore.close();
        fs::remove(tmpDtx);
        return false;
    }

    src.close();
    const auto result = cli::close_flushed_pair(out, newStore, tmpPath, tmpDtx);
    oldStore.close();
    if (result != cli::PairCloseResult::Ok) {
        const auto failure = [](const fs::path& file) {
            return cli::cmdout::message_text(dottalk::helpdata::MessageId::TableTempFinalizeFailed,
                                             {{"path", s8(file)}});
        };
        err = failure(result == cli::PairCloseResult::DtxFailed ? tmpDtx : tmpPath);
        if (result == cli::PairCloseResult::BothFailed) err += " " + failure(tmpDtx);
        return false;
    }

    if (!replace_two_files_with_backup(origPath, tmpPath, bakPath, origDtx, tmpDtx, bakDtx)) {
        err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackPairError);

        // A FAILED REPLACE MUST NOT LEAVE ITS TEMPS. Every other error path in
        // this function removes them; this one did not, so the aborted pack of
        // 2026-10-20 left PK8T.pack.tmp.dbf and PK8T.pack.tmp.dtx on disk beside
        // the table it had not changed. replace_two_files_with_backup already
        // rolls the ORIGINALS back, which is why nothing was damaged -- the gap
        // was only the two files it had built and no longer needed.
        std::error_code ec_tmp;
        fs::remove(tmpPath, ec_tmp);
        ec_tmp.clear();
        fs::remove(tmpDtx, ec_tmp);
        return false;
    }

    return true;
}

} // namespace

static void print_pack_usage_contract()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::PackUsageText);
}

static bool pack_usage_token_contract(std::string tok)
{
    std::transform(tok.begin(), tok.end(), tok.begin(),
        [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return tok == "USAGE" || tok == "HELP" || tok == "?";
}
void cmd_PACK(xbase::DbArea& A, std::istringstream& in)
{
    // PACK_USAGE_CONTRACT_BRANCH
    {
        const std::streampos usage_pos = in.tellg();
        std::string usage_tok;
        if (in >> usage_tok) {
            in.clear();
            if (usage_pos != std::streampos(-1)) {
                in.seekg(usage_pos);
            }

            if (pack_usage_token_contract(usage_tok)) {
                print_pack_usage_contract();
                return;
            }
        } else {
            in.clear();
            if (usage_pos != std::streampos(-1)) {
                in.seekg(usage_pos);
            }
        }
    }

    if (!A.isOpen() || A.filename().empty()) {
        cli::cmdout::print_prefixed_message("PACK", dottalk::helpdata::MessageId::PackNoTableOpenText);
        return;
    }

    const bool x64_memo_pack =
        (A.versionByte() == xbase::DBF_VERSION_64) &&
        has_x64_memo_fields(A);

    if (A.memoKind() != xbase::DbArea::MemoKind::NONE && !x64_memo_pack) {
        cli::cmdout::print_prefixed_message("PACK", dottalk::helpdata::MessageId::PackMemoNotSupportedText);
        return;
    }

    // THE GATE ABOVE CANNOT CATCH THIS ONE, which is why the guard is separate
    // rather than folded into it. MemoKind is NONE/FPT/DBT -- LEGACY SIDECARS
    // ONLY, there is no DTX kind -- so for every x64 memo table memoKind() is
    // NONE and that refusal never fires. x64_memo_pack then merely SELECTS a
    // path, with no arm for an x64 memo table the path cannot read.
    //
    // Refuse here, BEFORE orderstate is cleared and the area is closed, so a
    // refusal costs the caller nothing. See undecodable_x64_memo_fields above.
    {
        const std::vector<std::string> blind = undecodable_x64_memo_fields(A);
        if (!blind.empty()) {
            std::string names;
            for (std::size_t i = 0; i < blind.size(); ++i) {
                if (i) names += ", ";
                names += blind[i];
            }
            cli::cmdout::print_prefixed_message(
                "PACK", dottalk::helpdata::MessageId::PackUnsupportedMemo,
                {{"fields", names}});
            return;
        }
    }

    // MW3 (AIF-177, owner ruling 2026-12-15 PT): this command replaces the
    // table's files, so it holds the table EXCLUSIVELY from here until it
    // returns -- close, rewrite and rename included -- and refuses, without
    // waiting, when any other session holds the table: a table or record
    // lock, an open ODBC write transaction, a reader. Taken before the area is
    // touched, so a refusal changes nothing.
    xbase::locks::ExclusiveTableHold exclusive;
    {
        std::string lock_err;
        if (!exclusive.acquire(A, &lock_err)) {
            cli::cmdout::print_prefixed_message(
                "PACK", dottalk::helpdata::MessageId::TableExclusiveRefusedText,
                {{"detail", A.isReadOnly() && !A.protectRule().on
                    ? cli::cmdout::message_text(dottalk::helpdata::MessageId::TableReadOnlyReason)
                    : lock_err}});
            return;
        }
    }

    // AUTOINC plan, x64 step (2026-12-25 PT): the numbers of the rows PACK
    // removes are never handed out again. The header block is copied into
    // the packed file, so the counter set here travels with it.
    dottalk::rowkeys::identity_secure(A);

    std::string orderContainer;
    try { orderContainer = orderstate::orderName(A); } catch (...) {}

    std::string dbf_path_str = A.filename();
    const std::vector<MemoFieldInfo> memoFields = collect_x64_memo_fields(A);

    try { orderstate::clearOrder(A); } catch (...) {}

    // RELEASE THE SIDECAR, NOT JUST THE DBF. A.close() drops the DBF handle and
    // nothing else; the AREA's MemoStore lives in cli_memo's g_store, put there
    // by memo_auto_on_use when the table was opened, and it keeps the .dtx OPEN.
    //
    // WITHOUT THIS LINE THE x64 MEMO PACK COULD NEVER SUCCEED, and it is not a
    // race or a stale lock -- it is structural. pack_x64_memo_table closes its
    // own oldStore and newStore immediately before the rename, so the handle
    // that blocks it is the area's, and PACK REQUIRES AN OPEN TABLE, so for an
    // x64 memo table that handle is ALWAYS present. Measured 2026-10-20 on build
    // Oct 15 09:32:22 by m16_guard_regression.dts's contrast arm:
    //
    //   PACK: Failed to rename original DTX to backup: The process cannot
    //         access the file because it is being used by another process.
    //   PACK: failed replacing original DBF/DTX with packed pair
    //   PACK: operation aborted. Table remains closed.
    //
    // The usage block above has advertised "x64 M(8) memo tables are packed by
    // rebuilding BOTH the DBF and the DTX sidecar" since the feature was
    // written. It appears never to have worked on a table with deleted rows:
    // the two earlier runtime measurements both missed it, one having zero
    // deleted rows and the other being the catalog, which takes the plain path.
    //
    // The idiom is cmd_workspace.cpp's, used there twice (:1386, :1759).
    try { cli_memo::memo_auto_on_close(A); } catch (...) {}
    try { A.close(); } catch (...) {}

    fs::path origPath = resolve_dbf_slot_path(fs::path(dbf_path_str));
    if (!ends_with_ci(s8(origPath), ".dbf")) {
        origPath.replace_extension(".dbf");
    }

    if (!fs::exists(origPath)) {
        cli::cmdout::print_prefixed_message(
            "PACK", dottalk::helpdata::MessageId::PackFileNotFoundText, {{"path", s8(origPath)}});
        return;
    }

    const fs::path tmpPath = make_temp_path(origPath, "pack");
    const fs::path bakPath = make_bak_path(origPath, "pack");

    std::uint32_t kept = 0;
    std::uint32_t deleted = 0;

    if (x64_memo_pack) {
        std::string err;
        if (!pack_x64_memo_table(origPath, tmpPath, bakPath, kept, deleted, err, memoFields)) {
            cli::cmdout::print_prefixed_message(
                "PACK", dottalk::helpdata::MessageId::PackDetailText, {{"detail", err}});
            cli::cmdout::print_prefixed_message(
                "PACK", dottalk::helpdata::MessageId::PackAbortedText);
            return;
        }
    } else {
        std::ifstream src(origPath, std::ios::binary);
        if (!src) {
            cli::cmdout::print_prefixed_message("PACK", dottalk::helpdata::MessageId::PackCannotOpenReadText);
            return;
        }

        std::uint8_t hdr32[32]{};
        src.read(reinterpret_cast<char*>(hdr32), 32);
        if (!src) {
            cli::cmdout::print_prefixed_message("PACK", dottalk::helpdata::MessageId::PackFailedRead32Text);
            return;
        }

        const std::uint32_t origRecCount = read_le32(hdr32 + 4);
        const std::uint16_t headerLen    = read_le16(hdr32 + 8);
        const std::uint16_t recordLen    = read_le16(hdr32 + 10);

        if (headerLen < 33 || recordLen < 1 || headerLen > 4096) {
            cli::cmdout::print_prefixed_message(
                "PACK", dottalk::helpdata::MessageId::PackInvalidHeaderText,
                {{"hl", std::to_string(headerLen)}, {"rl", std::to_string(recordLen)}});
            return;
        }

        std::uint32_t actualRecCount = 0;
        std::uint32_t safeRecCount = 0;
        std::string safeCountErr;
        if (!compute_safe_record_count(origPath, headerLen, recordLen, origRecCount,
                                       actualRecCount, safeRecCount, safeCountErr)) {
            cli::cmdout::print_prefixed_message(
                "PACK", dottalk::helpdata::MessageId::PackDetailText, {{"detail", safeCountErr}});
            return;
        }

        std::vector<std::uint8_t> headerBlock(headerLen);
        src.seekg(0, std::ios::beg);
        src.read(reinterpret_cast<char*>(headerBlock.data()), headerLen);
        if (!src) {
            cli::cmdout::print_prefixed_message("PACK", dottalk::helpdata::MessageId::PackFailedReadHeaderBlockText);
            return;
        }

        if (!header_block_has_terminator(headerBlock)) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::PackHeaderNoTerminatorText);
        }

        if (origRecCount != actualRecCount) {
            cli::cmdout::print_prefixed_message(
                "PACK", dottalk::helpdata::MessageId::PackHeaderCountMismatchText,
                {{"orig", std::to_string(origRecCount)},
                 {"actual", std::to_string(actualRecCount)},
                 {"safe", std::to_string(safeRecCount)}});
        }

        src.close();

        std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
        if (!out) {
            cli::cmdout::print_prefixed_message(
                "PACK", dottalk::helpdata::MessageId::PackCannotCreateTempText, {{"path", s8(tmpPath)}});
            return;
        }

        std::vector<std::uint8_t> recbuf(recordLen);

        set_dbf_last_updated_and_reccount(headerBlock, 0);
        set_x64_ext_record_count(headerBlock, 0); // x64 non-memo fix

        out.write(reinterpret_cast<const char*>(headerBlock.data()), headerLen);
        if (!out) {
            cli::cmdout::print_prefixed_message("PACK", dottalk::helpdata::MessageId::PackFailedWriteInitialHeaderText);
            out.close();
            fs::remove(tmpPath);
            return;
        }

        src.open(origPath, std::ios::binary);
        if (!src) {
            cli::cmdout::print_prefixed_message("PACK", dottalk::helpdata::MessageId::PackCannotReopenText);
            out.close();
            fs::remove(tmpPath);
            return;
        }

        src.seekg(static_cast<std::streamoff>(headerLen), std::ios::beg);

        for (std::uint32_t i = 0; i < safeRecCount; ++i) {
            src.read(reinterpret_cast<char*>(recbuf.data()), recordLen);
            if (!src) {
                cli::cmdout::print_prefixed_message("PACK", dottalk::helpdata::MessageId::PackFailedReadRecordsText);
                src.close();
                out.close();
                fs::remove(tmpPath);
                return;
            }

            if (!recbuf.empty() && recbuf[0] == static_cast<std::uint8_t>(xbase::IS_DELETED)) {
                ++deleted;
                continue;
            }

            out.write(reinterpret_cast<const char*>(recbuf.data()), recordLen);
            if (!out) {
                cli::cmdout::print_prefixed_message("PACK", dottalk::helpdata::MessageId::PackFailedWriteRecordsText);
                src.close();
                out.close();
                fs::remove(tmpPath);
                return;
            }

            ++kept;
        }

        const char eof_marker = static_cast<char>(0x1A);
        out.write(&eof_marker, 1);
        if (!out) {
            cli::cmdout::print_prefixed_message("PACK", dottalk::helpdata::MessageId::PackFailedWriteEofText);
            src.close();
            out.close();
            fs::remove(tmpPath);
            return;
        }

        set_dbf_last_updated_and_reccount(headerBlock, kept);
        set_x64_ext_record_count(headerBlock, static_cast<std::uint64_t>(kept)); // x64 non-memo fix
        // Columnar C1a: the packed table reads as changed (xbase_64.hpp).
        xbase::bump_write_generation_in_header(headerBlock.data(), headerBlock.size());

        out.seekp(0, std::ios::beg);
        out.write(reinterpret_cast<const char*>(headerBlock.data()), headerLen);
        if (!out) {
            cli::cmdout::print_prefixed_message("PACK", dottalk::helpdata::MessageId::PackFailedRewriteHeaderText);
            src.close();
            out.close();
            fs::remove(tmpPath);
            return;
        }

        src.close();
        if (!cli::finish_temp_table(out, tmpPath)) {
            cli::cmdout::print_prefixed_message(
                "PACK", dottalk::helpdata::MessageId::TableTempFinalizeFailed,
                {{"path", s8(tmpPath)}});
            return;
        }

        if (!replace_file_with_backup(origPath, tmpPath, bakPath)) {
            return;
        }
    }

    try_mark_index_dirty(orderContainer);

    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::PackCompleteText,
        {{"kept", std::to_string(kept)}, {"deleted", std::to_string(deleted)}});
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::PackReadyForUseText,
        {{"file", origPath.filename().string()}});
    if (x64_memo_pack) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::PackSidecarsRebuiltText);
    } else {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::PackSidecarsNoneText);
    }
    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::PackReopenText,
        {{"stem", origPath.stem().string()}});
    cli::cmdout::print_message(dottalk::helpdata::MessageId::PackRebuildIndexesText);
}
