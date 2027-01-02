// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_turbo_pack.cpp
// TURBOPACK -- fast, low-level DBF compaction (byte-oriented)
// Removes physically deleted records (* flag) by rewriting only live ones.
//
// Scope / contract:
//   - Fast path for plain DBF tables only.
//   - Memo tables are explicitly refused.
//   - X64 tables are explicitly refused for now.
//
// POLICY (2026):
//   - Structural command (file-level operation)
//   - Leaves table CLOSED on success
//   - User must USE to reopen
//   - Indexes should be rebuilt/rebound after

// @dottalk.usage v1
// owner: DOT|TURBOPACK
// command: TURBOPACK
// category: destructive-table-structure
// status: supported
// noargs: destructive-current-table
// effect: fast-compact-plain-dbf
// mutates: table-file closes-table order-state
// usage-access: TURBOPACK USAGE
// summary:
//   Fast byte-oriented compaction for plain non-memo, non-x64 DBF tables.
//
// usage:
//   TURBOPACK USAGE
//   TURBOPACK
//
// examples:
//   TURBOPACK
//
// notes:
//   TURBOPACK USAGE prints usage before open-table checks.
//   TURBOPACK is a fast path for plain DBF tables only.
//   Memo tables and x64 tables are refused; use PACK instead.
//   TURBOPACK closes the table on success.
//   TURBOPACK needs the table EXCLUSIVELY (MW3, AIF-177, owner ruling 2026-12-15 PT):
//     it holds the engine table lock from before the area is closed until the
//     files are swapped and refuses, without waiting and with nothing changed,
//     while another session holds a table, record or write-intent lock (an open
//     ODBC transaction), a reader lease or a pending commit on the table.
//   Index containers must be rebuilt/rebound after TURBOPACK.
//
// risk:
//   requires_open_table: yes except usage
//   destructive_rewrite: yes
//   mutates_table_file: yes
//   closes_table: yes
//   clears_order_state: yes
//   requires_exclusive_table: yes -- refused while another session holds the table
//
// related:
//   PACK
//   ZAP
//   RECALL
//

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "xbase.hpp"
#include "xbase_64.hpp"
#include "xbase_locks.hpp"
#include "cli/command_output.hpp"
#include "cli/order_state.hpp"

#if __has_include("cli/path_resolver.hpp") && __has_include("cli/cmd_setpath.hpp")
  #include "cli/path_resolver.hpp"
  #include "cli/cmd_setpath.hpp"
  #define HAVE_PATHS 1
#else
  #define HAVE_PATHS 0
#endif

namespace {
    namespace fs = std::filesystem;
    using u8  = std::uint8_t;
    using u16 = std::uint16_t;
    using u32 = std::uint32_t;

    inline u16 le16(const u8* p) {
        return u16(p[0]) | (u16(p[1]) << 8);
    }

    inline u32 le32(const u8* p) {
        return u32(p[0]) | (u32(p[1]) << 8) | (u32(p[2]) << 16) | (u32(p[3]) << 24);
    }

    inline void put_le32(u8* p, u32 v) {
        p[0] = u8(v & 0xFF);
        p[1] = u8((v >> 8)  & 0xFF);
        p[2] = u8((v >> 16) & 0xFF);
        p[3] = u8((v >> 24) & 0xFF);
    }

    static std::string s8(const fs::path& p) {
#if defined(_WIN32)
        auto u = p.u8string();
        return std::string(u.begin(), u.end());
#else
        return p.string();
#endif
    }

    static bool ends_with_ci(std::string_view s, std::string_view suf) {
        if (s.size() < suf.size()) return false;
        for (size_t i = 0; i < suf.size(); ++i) {
            if (std::toupper(static_cast<unsigned char>(s[s.size() - suf.size() + i])) !=
                std::toupper(static_cast<unsigned char>(suf[i]))) {
                return false;
            }
        }
        return true;
    }

#if HAVE_PATHS
    namespace paths = dottalk::paths;
    static fs::path dbf_root() {
        try { return paths::get_slot(paths::Slot::DBF); }
        catch (...) { return fs::current_path(); }
    }
#else
    static fs::path dbf_root() { return fs::current_path(); }
#endif

    static fs::path resolve_dbf_slot(const fs::path& p) {
        if (p.is_absolute()) return p;
        return fs::weakly_canonical(dbf_root() / p);
    }

    static fs::path temp_target_for(const fs::path& src) {
        auto dir = src.parent_path();
        auto stem = src.stem().string();
        auto ext = src.extension().string();
        return dir / (stem + ".turbo.tmp" + ext);
    }

    static std::optional<fs::path> derive_current_dbf_path(xbase::DbArea& A) {
        if (!A.filename().empty()) {
            return fs::weakly_canonical(fs::path(A.filename()));
        }

        std::string base = A.dbfBasename();
        if (base.empty()) base = A.logicalName();
        if (base.empty()) return std::nullopt;

        fs::path guess = resolve_dbf_slot(base + ".dbf");
        if (fs::exists(guess) && fs::is_regular_file(guess)) return guess;

        std::string lower = base;
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](unsigned char c){ return std::tolower(c); });
        guess = resolve_dbf_slot(lower + ".dbf");
        if (fs::exists(guess) && fs::is_regular_file(guess)) return guess;

        return std::nullopt;
    }

    static void update_header_timestamp_and_count(std::string& header, u32 new_count) {
        if (header.size() < 32) return;

        std::time_t now = std::time(nullptr);
        std::tm tmv{};
    #if defined(_WIN32)
        localtime_s(&tmv, &now);
    #else
        tmv = *std::localtime(&now);
    #endif

        u8 yy = static_cast<u8>(tmv.tm_year % 100);
        u8 mm = static_cast<u8>(tmv.tm_mon + 1);
        u8 dd = static_cast<u8>(tmv.tm_mday);

        header[1] = static_cast<char>(yy);
        header[2] = static_cast<char>(mm);
        header[3] = static_cast<char>(dd);

        put_le32(reinterpret_cast<u8*>(&header[4]), new_count);
    }

    static bool compute_safe_record_count(const fs::path& srcP,
                                          u16 headerLen,
                                          u16 recLen,
                                          u32 headerCount,
                                          u32& actualCount,
                                          u32& safeCount,
                                          std::string& err)
    {
        actualCount = 0;
        safeCount = 0;
        err.clear();

        std::error_code ec;
        const auto fileSize = fs::file_size(srcP, ec);
        if (ec) {
            err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackFileSizeError, {{"detail", ec.message()}});
            return false;
        }

        if (fileSize < headerLen) {
            err = cli::cmdout::message_text(dottalk::helpdata::MessageId::PackShortFile);
            return false;
        }

        std::uintmax_t payload = fileSize - static_cast<std::uintmax_t>(headerLen);

        if (payload > 0) {
            std::ifstream tail(srcP, std::ios::binary);
            if (tail) {
                tail.seekg(static_cast<std::streamoff>(fileSize - 1), std::ios::beg);
                char last = 0;
                tail.read(&last, 1);
                if (tail && static_cast<unsigned char>(last) == 0x1A) {
                    --payload;
                }
            }
        }

        actualCount = static_cast<u32>(payload / recLen);
        safeCount   = std::min(headerCount, actualCount);
        return true;
    }
}

static void print_turbopack_usage_contract()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::TurbopackUsageText);
}

static bool turbopack_usage_token_contract(std::string tok)
{
    std::transform(tok.begin(), tok.end(), tok.begin(),
        [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return tok == "USAGE" || tok == "HELP" || tok == "?";
}
void cmd_TURBOPACK(xbase::DbArea& A, std::istringstream& S)
{
    // TURBOPACK_USAGE_CONTRACT_BRANCH
    {
        const std::streampos usage_pos = S.tellg();
        std::string usage_tok;
        if (S >> usage_tok) {
            S.clear();
            if (usage_pos != std::streampos(-1)) {
                S.seekg(usage_pos);
            }

            if (turbopack_usage_token_contract(usage_tok)) {
                print_turbopack_usage_contract();
                return;
            }
        } else {
            S.clear();
            if (usage_pos != std::streampos(-1)) {
                S.seekg(usage_pos);
            }
        }
    }

    using namespace std;

    if (!A.isOpen()) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackNoTableOpenText);
        return;
    }

    if (A.memoKind() != xbase::DbArea::MemoKind::NONE) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackMemoNotSupportedText);
        return;
    }

    if (A.versionByte() == xbase::DBF_VERSION_64) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackX64NotSupportedText);
        return;
    }

    auto srcOpt = derive_current_dbf_path(A);
    if (!srcOpt) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackCannotDeterminePathText);
        return;
    }

    fs::path srcP = *srcOpt;
    string srcStr = s8(srcP);

    if (!ends_with_ci(srcStr, ".dbf")) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackNotDbfText, {{"file", srcStr}});
        return;
    }

    if (!fs::exists(srcP) || !fs::is_regular_file(srcP)) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackFileNotFoundText, {{"file", srcStr}});
        return;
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
                "TURBOPACK", dottalk::helpdata::MessageId::TableExclusiveRefusedText,
                {{"detail", A.isReadOnly() && !A.protectRule().on
                    ? cli::cmdout::message_text(dottalk::helpdata::MessageId::TableReadOnlyReason)
                    : lock_err}});
            return;
        }
    }

    string origOrder;
    try { origOrder = orderstate::orderName(A); } catch (...) {}

    try { orderstate::clearOrder(A); } catch (...) {}
    try { A.close(); } catch (...) {}

    cli::cmdout::print_message(dottalk::helpdata::MessageId::TurbopackProcessingText, {{"file", srcStr}});

    ifstream in(srcStr, ios::binary);
    if (!in) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackCannotOpenSourceText);
        return;
    }

    u8 hdr32[32]{};
    in.read(reinterpret_cast<char*>(hdr32), 32);
    if (!in) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackCannotReadHeaderText);
        in.close();
        return;
    }

    u16 headerLen = le16(&hdr32[8]);
    u16 recLen    = le16(&hdr32[10]);
    u32 origCount = le32(&hdr32[4]);

    if (headerLen < 33 || recLen < 1 || headerLen > 4096) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackInvalidHeaderLenText);
        in.close();
        return;
    }

    u32 actualCount = 0;
    u32 safeCount   = 0;
    string safeErr;
    if (!compute_safe_record_count(srcP, headerLen, recLen, origCount,
                                   actualCount, safeCount, safeErr)) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackDetailText, {{"detail", safeErr}});
        in.close();
        return;
    }

    string header(headerLen, '\0');
    in.seekg(0, ios::beg);
    in.read(&header[0], headerLen);
    if (!in || static_cast<unsigned char>(header.back()) != 0x0D) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackInvalidHeaderTermText);
        in.close();
        return;
    }

    if (origCount != actualCount) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackHeaderCountMismatchText,
            {{"orig", std::to_string(origCount)}, {"actual", std::to_string(actualCount)}, {"safe", std::to_string(safeCount)}});
    }

    if (safeCount == 0 && origCount > 0) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackNoValidRecordsText);
    }

    in.seekg(static_cast<std::streamoff>(headerLen), ios::beg);

    fs::path tmpP = temp_target_for(srcP);
    ofstream out(s8(tmpP), ios::binary | ios::trunc);
    if (!out) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackCannotCreateTempText, {{"file", s8(tmpP)}});
        in.close();
        return;
    }

    update_header_timestamp_and_count(header, 0);
    out.write(header.data(), headerLen);
    if (!out) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackFailedWriteHeaderText);
        out.close();
        in.close();
        fs::remove(tmpP);
        return;
    }

    vector<char> rec(recLen);
    u32 kept = 0;

    for (u32 i = 0; i < safeCount; ++i) {
        in.read(rec.data(), recLen);
        if (!in) {
            cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackReadErrorText,
                {{"rec", std::to_string(i + 1)}, {"kept", std::to_string(kept)}});
            out.close();
            in.close();
            fs::remove(tmpP);
            return;
        }

        if (static_cast<u8>(rec[0]) != xbase::IS_DELETED) {
            rec[0] = xbase::NOT_DELETED;
            out.write(rec.data(), recLen);
            if (!out) {
                cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackWriteErrorText,
                    {{"kept", std::to_string(kept)}});
                out.close();
                in.close();
                fs::remove(tmpP);
                return;
            }
            ++kept;
        }
    }

    in.close();

    // Write EOF while still positioned after the last retained record.
    // Rewriting the header leaves the stream at the first record's flag.
    out.put(static_cast<char>(0x1A));
    if (!out) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackWriteErrorText,
            {{"kept", std::to_string(kept)}});
        out.close();
        fs::remove(tmpP);
        return;
    }
    update_header_timestamp_and_count(header, kept);
    out.seekp(0, ios::beg);
    out.write(header.data(), headerLen);
    out.close();
    if (!out) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackFailedUpdateHeaderText);
        fs::remove(tmpP);
        return;
    }

    fs::path bakP = srcP;
    bakP.replace_extension(".turbo.bak");

    error_code ec;
    fs::remove(bakP, ec);

    fs::rename(srcP, bakP, ec);
    if (ec) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackCannotCreateBackupText, {{"detail", ec.message()}});
        fs::remove(tmpP);
        return;
    }

    fs::rename(tmpP, srcP, ec);
    if (ec) {
        cli::cmdout::print_prefixed_message("TURBOPACK", dottalk::helpdata::MessageId::TurbopackCannotReplaceText, {{"detail", ec.message()}});
        error_code ec2;
        fs::rename(bakP, srcP, ec2);
        if (ec2) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::TurbopackRollbackFailedText);
        }
        return;
    }

    fs::remove(bakP, ec);

    cli::cmdout::print_message(dottalk::helpdata::MessageId::TurbopackCompleteText,
        {{"kept", std::to_string(kept)}, {"orig", std::to_string(origCount)}});
    cli::cmdout::print_message(dottalk::helpdata::MessageId::TurbopackReadyForUseText,
        {{"file", srcP.filename().string()}});
    cli::cmdout::print_message(dottalk::helpdata::MessageId::TurbopackSidecarsNoneText);
    cli::cmdout::print_message(dottalk::helpdata::MessageId::TurbopackReopenText,
        {{"stem", srcP.stem().string()}});
    if (!origOrder.empty()) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::TurbopackReindexOrderText,
            {{"order", origOrder}});
    } else {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::TurbopackReindexText);
    }
}
