// @dottalk.file v1
// subsystem: common
// layer: header
// owns: on-disk spelling of a typed file or folder name
// project: project.x64base.runtime
// lane: linux-name-case
// owner: member.derald
// status: supported

#pragma once

// THE ENGINE'S NAMES ARE CASE-INSENSITIVE; A POSIX FILE SYSTEM IS NOT.
//
// On Windows `USE udef` opens UDEF.dbf because NTFS ignores case. On Linux and
// Android the same line found nothing, and so did `SET ORDER TO students.cnx`
// beside STUDENTS.cnx and `DBF/SANDBOX/...` beside dbf/sandbox. Measured
// 2026-12-22 on a phone: 15 of the 17 curated-suite failures were this, and
// nothing else.
//
// The rule (owner-approved 2026-12-22):
//   1. The exact spelling, when it exists, is used. Nothing is searched.
//   2. Otherwise each folder in the path, then the leaf, is matched ignoring
//      case. A single match is used under its REAL spelling.
//   3. Two or more case-only matches and no exact one (UDEF.dbf and udef.dbf,
//      typed as Udef) is AMBIGUOUS: the typed path is returned unchanged, so it
//      does not exist and the caller refuses; twins() names the candidates so
//      the refusal can say which.
//   4. A leaf that matches nothing keeps its typed spelling, under the parents'
//      real spelling, so CREATE in DBF/SANDBOX makes the file in dbf/sandbox.
//
// THE REAL NAME IS FOUND ONCE, when a table opens (DbArea::open), and every
// sidecar -- the .lock, the memo, the .tbj journal, index containers -- is
// derived from that stored name. Two programs typing UDEF and udef therefore
// lock ONE file. That is the property this exists to give; a resolver that
// mapped only the DBF and let each sidecar keep the typed case would hand both
// programs a lock of their own.
//
// On Windows every function here is the identity: the file system already does
// this, and changing a spelling there could only change a printed path.

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace dottalk::diskcase {

namespace detail {

inline bool ieq(const std::string& a, const std::string& b)
{
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    }
    return true;
}

// Entries of `dir` whose name equals `name` ignoring case. Exact first if any.
inline std::vector<std::filesystem::path> matches_in(const std::filesystem::path& dir,
                                                     const std::string& name)
{
    namespace fs = std::filesystem;
    std::vector<fs::path> out;
    std::error_code ec;
    fs::directory_iterator it(dir.empty() ? fs::path(".") : dir, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        const std::string n = it->path().filename().string();
        if (ieq(n, name)) out.push_back(dir / n);
    }
    std::sort(out.begin(), out.end());
    return out;
}

inline bool present(const std::filesystem::path& p)
{
    std::error_code ec;
    return std::filesystem::exists(p, ec) && !ec;
}

} // namespace detail

// The on-disk spelling of `p` (rules 1-4 above). Never throws.
inline std::filesystem::path on_disk(const std::filesystem::path& p)
{
#ifdef _WIN32
    return p;
#else
    namespace fs = std::filesystem;
    if (p.empty() || detail::present(p)) return p;

    fs::path cur;
    bool lost = false;   // once a component misses, the rest keep their spelling
    for (const auto& part : p) {
        const std::string s = part.string();
        if (lost || s.empty() || s == "/" || s == "." || s == "..") {
            cur /= part;
            continue;
        }
        const fs::path exact = cur / part;
        if (detail::present(exact)) { cur = exact; continue; }
        const auto m = detail::matches_in(cur, s);
        if (m.size() == 1) { cur = m.front(); continue; }
        cur = exact;          // none, or ambiguous: keep the typed spelling
        lost = true;
    }
    return cur;
#endif
}

// When `p` does not exist exactly, the case-only spellings of its leaf that
// do, in its parent's real folder. Two or more means on_disk() refused to
// choose; the caller names them. Empty on Windows and when `p` exists.
inline std::vector<std::filesystem::path> twins(const std::filesystem::path& p)
{
#ifdef _WIN32
    (void)p;
    return {};
#else
    if (p.empty() || detail::present(p)) return {};
    const auto parent = on_disk(p.parent_path());
    return detail::matches_in(parent, p.filename().string());
#endif
}

// One line naming the twins, for a refusal. Empty when there is no ambiguity.
inline std::string ambiguity_note(const std::filesystem::path& p)
{
    const auto t = twins(p);
    if (t.size() < 2) return {};
    std::string s = "the name matches more than one file by case only (";
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (i) s += ", ";
        s += t[i].filename().string();
    }
    s += "); type the exact name";
    return s;
}

} // namespace dottalk::diskcase
