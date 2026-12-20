// @dottalk.file v1
// subsystem: xbase
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

// TABLE NAMES MUST FIT THE FILE SYSTEM (2026-12-15 PT, owner ruling: cap 192).
//
// A table's name becomes a FILE NAME, and file names are limited to 255 bytes
// (NTFS: 255 UTF-16 units; ext4, APFS, XFS: 255 bytes). The engine also puts
// files BESIDE a table whose names are the table's file name plus a tail, so
// the table's own name has to leave room for the longest tail. Before this
// header the build accepted a 256-byte table name: such a table could be
// created, then failed later at a lock, PACK or FIELDMGR rewrite, far from
// the mistake.
//
// The tails, measured over src/ and include/ on 2026-12-15 PT. The longest is
// the read-lock lease (xbase_locks.cpp, try_lock_read):
//     <file>.lock.r<pid>_<steady_clock count>_<sequence>
// Its worst case is computed below from the integer types that print it.
// Shorter ones, kept here so a reader sees the whole set:
//     <file>.tbj  <file>.tbj.lock  <file>.lock  <file>.lock.pending
//     <file>.tbj64.lock (journal slots)  <file>.lock.w<16 hex> (writer intent)
//     <stem>.__fldbak<ext>  <stem>.__fldtmp<ext>  <stem>.turbo.tmp<ext>
//     <stem>.pack.tmp<ext>  <stem>.pack.bak<ext>  <stem>.zap.tmp<ext>
//     <stem>.zap.bak<ext>   <stem>.__wbak<ext>
//     <stem>.cdx.meta  <stem>.dti.json  <stem>.cdx.d  <stem>.cnx  <stem>.inx
// Anyone adding a longer tail adds it to kOtherFileNameTails or
// kStemInserts; the static_asserts then say whether the reserve still holds.
//
// The reserve itself is a build vector (DOTTALK_TABLE_FILE_SUFFIX_RESERVE in
// config/build_vectors.cmake), so CMake can refuse a TABLE_NAME_MAX that
// cannot fit before anything compiles. This header proves the number.

#include "dottalk/build_vectors.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <string>
#include <string_view>

namespace xbase::name_budget {

inline constexpr std::size_t kFileNameMaxBytes = 255;

// Decimal digits of the largest value of an integer type, plus one for a sign
// when the type is signed.
template <typename T>
constexpr std::size_t max_printed_digits() noexcept {
    std::size_t digits = 0;
    for (auto v = std::numeric_limits<T>::max(); v != 0; v /= 10) ++digits;
    return digits + (std::numeric_limits<T>::is_signed ? 1u : 0u);
}

// try_lock_read: filename + ".lock.r" + pid + "_" + steady_clock count + "_" + ++lease_sequence
inline constexpr std::string_view kLeasePrefix = ".lock.r";
inline constexpr std::size_t kLeaseTailMax =
    kLeasePrefix.size() +
    max_printed_digits<std::uint32_t>() + 1 +        // Windows DWORD pid; POSIX pid_t is no wider in print
    max_printed_digits<std::int64_t>()  + 1 +        // steady_clock rep (signed 64-bit)
    max_printed_digits<unsigned long long>();        // lease_sequence

inline constexpr std::string_view kOtherFileNameTails[] = {
    ".tbj", ".tbj.lock", ".lock", ".lock.pending",
    ".tbj64.lock",               // record-level writers: journal slot 64's lock
    ".lock.w0123456789abcdef"    // record-level writers: shared intent (fnv64 hex)
};
inline constexpr std::string_view kStemInserts[] = {
    ".__fldbak", ".__fldtmp", ".turbo.tmp", ".pack.tmp", ".pack.bak",
    ".zap.tmp", ".zap.bak", ".__wbak"
};
// Companions that REPLACE the table's extension: stem + one of these.
inline constexpr std::string_view kCompanionExts[] = {
    ".cdx.meta", ".dti.json", ".cdx.d", ".cdx", ".cnx", ".inx", ".dtx", ".fpt", ".dbt"
};

inline constexpr std::size_t kTableExtBytes = 4;   // ".dbf"

template <std::size_t N>
constexpr std::size_t longest(const std::string_view (&list)[N]) noexcept {
    std::size_t m = 0;
    for (const auto& s : list) if (s.size() > m) m = s.size();
    return m;
}

// The most bytes the engine adds after a table's FILE NAME (stem + extension).
inline constexpr std::size_t kLongestFileNameTail = kLeaseTailMax;

static_assert(longest(kOtherFileNameTails) <= kLongestFileNameTail,
              "a file-name tail is longer than the read-lock lease; raise the reserve");
static_assert(longest(kStemInserts) <= kLongestFileNameTail,
              "a stem insert is longer than the read-lock lease; raise the reserve");
static_assert(longest(kCompanionExts) <= kTableExtBytes + kLongestFileNameTail,
              "a companion extension is longer than the reserve allows");

// The most bytes the engine adds to a table NAME (the stem): ".dbf" plus the tail.
inline constexpr std::size_t kSuffixReserve = kTableExtBytes + kLongestFileNameTail;

static_assert(kSuffixReserve == dottalk::build::table_file_suffix_reserve,
              "DOTTALK_TABLE_FILE_SUFFIX_RESERVE in config/build_vectors.cmake no longer "
              "matches the measured tails in include/xbase/table_name_budget.hpp");
static_assert(dottalk::build::x64::table_name_max + kSuffixReserve <= kFileNameMaxBytes,
              "TABLE_NAME_MAX leaves no room for the engine's file-name suffixes");

// Longest file name (stem + extension) a table may have.
inline constexpr std::size_t kTableFileNameMaxBytes = kFileNameMaxBytes - kLongestFileNameTail;

#ifdef _WIN32
// Without a longPathAware manifest, Win32 file APIs stop at MAX_PATH (260,
// including the terminating NUL), so a usable path is at most 259 characters.
inline constexpr std::size_t kWindowsPathMaxChars = 259;
#endif

namespace detail {
inline std::string shown(const std::string& s) {
    constexpr std::size_t kShow = 40;
    return s.size() <= kShow ? s : s.substr(0, kShow) + "...";
}
} // namespace detail

// Refuses a logical table name longer than this build's TABLE_NAME_MAX.
inline bool table_name_fits(const std::string& name, std::string& err)
{
    const std::size_t max = dottalk::build::x64::table_name_max;
    if (name.size() <= max) return true;
    err = "table name \"" + detail::shown(name) + "\" is " + std::to_string(name.size()) +
          " bytes; this build allows at most " + std::to_string(max);
    return false;
}

// Refuses a path the OS cannot create at all: a file name over 255 bytes or,
// on Windows, a full path over MAX_PATH. For files that are NOT a table's
// final home (FIELDMGR's temp rewrite, renamed into place afterwards), whose
// own names are longer than the table's by design.
inline bool file_path_fits(const std::string& path, std::string& err)
{
    const std::size_t slash = path.find_last_of("/\\");
    const std::string file = (slash == std::string::npos) ? path : path.substr(slash + 1);
    if (file.size() > kFileNameMaxBytes) {
        err = "file name \"" + detail::shown(file) + "\" is " + std::to_string(file.size()) +
              " bytes; file names are limited to " + std::to_string(kFileNameMaxBytes);
        return false;
    }
#ifdef _WIN32
    std::error_code ec;
    const std::filesystem::path abs = std::filesystem::absolute(std::filesystem::path(path), ec);
    if (!ec && abs.native().size() > kWindowsPathMaxChars) {
        err = "path is too long for Windows: " + std::to_string(abs.native().size()) +
              " characters; Windows allows " + std::to_string(kWindowsPathMaxChars);
        return false;
    }
#endif
    return true;
}

// Refuses a path whose table could not live on the file system with every
// file the engine puts beside it. Checked BEFORE anything is written, so a
// refusal leaves nothing behind. `err` names the name, its length and the limit.
inline bool table_path_fits(const std::string& path, std::string& err)
{
    const std::size_t slash = path.find_last_of("/\\");
    const std::string file = (slash == std::string::npos) ? path : path.substr(slash + 1);
    const std::size_t dot = file.find_last_of('.');
    const std::string stem = (dot == std::string::npos || dot == 0) ? file : file.substr(0, dot);

    const std::size_t max = dottalk::build::x64::table_name_max;
    if (stem.size() > max) {
        err = "table name \"" + detail::shown(stem) + "\" is " + std::to_string(stem.size()) +
              " bytes; this build allows at most " + std::to_string(max) +
              " (file names are limited to " + std::to_string(kFileNameMaxBytes) +
              " bytes, and the engine adds up to " + std::to_string(kSuffixReserve) +
              " bytes for the extension and lock files)";
        return false;
    }
    if (file.size() > kTableFileNameMaxBytes) {
        err = "table file name \"" + detail::shown(file) + "\" is " + std::to_string(file.size()) +
              " bytes; the most is " + std::to_string(kTableFileNameMaxBytes) +
              " (file names are limited to " + std::to_string(kFileNameMaxBytes) +
              " bytes, and the engine adds up to " + std::to_string(kLongestFileNameTail) +
              " bytes for lock files)";
        return false;
    }

#ifdef _WIN32
    std::error_code ec;
    const std::filesystem::path abs = std::filesystem::absolute(std::filesystem::path(path), ec);
    if (!ec) {
        const std::size_t chars = abs.native().size();   // UTF-16 units, what MAX_PATH counts
        if (chars + kLongestFileNameTail > kWindowsPathMaxChars) {
            err = "path is too long for Windows: " + std::to_string(chars) +
                  " characters, and the engine's lock files add up to " +
                  std::to_string(kLongestFileNameTail) + " more; Windows allows " +
                  std::to_string(kWindowsPathMaxChars) +
                  ". Use a shorter table name or folder";
            return false;
        }
    }
#endif
    return true;
}

} // namespace xbase::name_budget
