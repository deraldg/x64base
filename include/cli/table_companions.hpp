// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns:
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: supported
// include/cli/table_companions.hpp
//
// THE FILES THAT BELONG TO A TABLE, ACROSS THE DBF, INDEXES AND LMDB ROOTS.
//
// One list, two consumers (2026-12-08):
//   ERASE <table>                 deletes every entry that exists.
//   DDL CREATE DBF ... OVERWRITE  retires the entries that describe the OLD
//                                 table (indexes, LMDB envs, memo store, redo
//                                 journal) before writing the new one.
// It was ERASE's private build_sidecar_list() until the Chinook import showed
// why OVERWRITE needs it: the old CDX/LMDB stayed in the INDEXES root, USE
// auto-attached them to the new, empty table, and a SQLSEL CDX-seek join then
// answered from 45 stale keys over 59 records with no warning.
//
// Header-only on purpose: cmd_erase.cpp and cmd_ddl.cpp are not compiled into
// the same set of targets, and an inline list cannot be linked into one and
// missing from the other.
#pragma once

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "common/path_resolver.hpp"
#include "common/path_state.hpp"

namespace dottalk::tablefiles {

namespace detail {
inline std::string s8(const std::filesystem::path& p)
{
#if defined(_WIN32)
    auto u = p.u8string();
    return std::string(u.begin(), u.end());
#else
    return p.string();
#endif
}
inline bool ieq(const std::string& a, const std::string& b)
{
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::toupper(static_cast<unsigned char>(a[i])) !=
            std::toupper(static_cast<unsigned char>(b[i]))) return false;
    return true;
}
inline bool istarts_with(const std::string& s, const std::string& prefix)
{
    if (prefix.size() > s.size()) return false;
    for (std::size_t i = 0; i < prefix.size(); ++i)
        if (std::toupper(static_cast<unsigned char>(s[i])) !=
            std::toupper(static_cast<unsigned char>(prefix[i]))) return false;
    return true;
}

// Stems of every .dbf in `dir` (the table's own DBF directory).
inline std::vector<std::string> table_stems_in(const std::filesystem::path& dir)
{
    namespace fs = std::filesystem;
    std::vector<std::string> out;
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(dir, ec) || ec) return out;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        if (ec) break;
        if (!e.is_regular_file()) continue;
        if (ieq(e.path().extension().string(), ".dbf"))
            out.push_back(e.path().stem().string());
    }
    return out;
}

// Does tag file <file_stem>.inx/.idx belong to table <table_stem>?
//   - <table_stem> itself, or <table_stem>_<tag> (the separator is required:
//     BOMAB_ID is not BOMA's, it does not even start with "BOMA_");
//   - and no OTHER table in the DBF directory claims it with a longer stem
//     (INV_ITEM_SKU belongs to INV_ITEM, not INV, when INV_ITEM.dbf exists).
// Longest existing stem wins. Case-insensitive, as every other name here.
inline bool family_owns_tag_file(const std::string& table_stem,
                                 const std::string& file_stem,
                                 const std::vector<std::string>& sibling_stems)
{
    auto claims = [&](const std::string& s) {
        return ieq(file_stem, s) || istarts_with(file_stem, s + "_");
    };
    if (!claims(table_stem)) return false;
    for (const auto& other : sibling_stems) {
        if (other.size() <= table_stem.size()) continue;
        if (claims(other)) return false;
    }
    return true;
}
} // namespace detail

// The DBF itself, its same-directory sidecars, its table-buffer journal, its
// public index files under the active INDEXES root, and the LMDB env for its
// CDX under the active LMDB root. Paths that do not exist are included; the
// caller decides what to do with each. Sorted, case-insensitively de-duplicated.
inline std::vector<std::filesystem::path> same_stem_companions(const std::filesystem::path& dbf_path)
{
    namespace fs = std::filesystem;
    const fs::path dir = dbf_path.parent_path();
    const std::string stem = dbf_path.stem().string();

    std::vector<fs::path> files;
    files.reserve(17);

    files.push_back(dbf_path);

    // Traditional DBF sidecars (optional, same DBF directory)
    files.push_back(dir / (stem + ".fpt"));
    files.push_back(dir / (stem + ".dbt"));
    files.push_back(dir / (stem + ".dtx"));         // memo sidecar
    files.push_back(dir / (stem + ".dti.json"));    // indexing stub sidecar
    files.push_back(dir / (stem + ".schema.json")); // schema sidecar
    files.push_back(dir / (stem + ".cpg"));         // code page override (DQ-0243)
    files.push_back(dir / (stem + ".xcol"));        // column copy (columnar C1b, rebuildable)
    files.push_back(dir / (stem + ".xcold"));       // column copy delta (columnar C3a)

    // THE TABLE-BUFFER REDO LOG, AND ITS NAME IS NOT STEM-BASED: it is the
    // whole DBF filename plus ".tbj" (table_state.cpp builds `area.filename()
    // + ".tbj"`). cmd_use.cpp replays one it finds on open, so a journal that
    // outlives its table is replayed into the next table of that name. The
    // areaN.tbj fallback is keyed to a work-area slot and is not swept.
    files.push_back(dir / (dbf_path.filename().string() + ".tbj"));
    // Record-level writers (2026-12-19 PT): extra journal slots "<dbf>.tbj<n>",
    // n = 2..64, one per concurrent writer. Recovery reads them like slot 1.
    {
        const std::string prefix = dbf_path.filename().string() + ".tbj";
        std::error_code ec;
        for (fs::directory_iterator it(dir.empty() ? fs::path(".") : dir, ec), end;
             !ec && it != end; it.increment(ec)) {
            const std::string name = it->path().filename().string();
            if (name.size() <= prefix.size() || name.size() > prefix.size() + 2 ||
                name.compare(0, prefix.size(), prefix) != 0) continue;
            const std::string tail = name.substr(prefix.size());
            if (tail.find_first_not_of("0123456789") != std::string::npos) continue;
            const int n = std::stoi(tail);
            if (n >= 2 && n <= 64) files.push_back(it->path());
        }
    }

    // Public index containers/files (optional, active INDEXES root)
    const fs::path inx = dottalk::paths::resolve_index(stem + ".inx");
    const fs::path cnx = dottalk::paths::resolve_index(stem + ".cnx");
    const fs::path cdx = dottalk::paths::resolve_index(stem + ".cdx");
    const fs::path idx = dottalk::paths::resolve_index(stem + ".idx");
    fs::path cdx_meta = cdx;
    cdx_meta += ".meta";
    // D2 A (2026-12-17 PT): the RAM CDX stale mark, "<container>.stale". It is
    // written only on the RAM disk, so on a real root it is normally absent.
    fs::path cdx_stale = cdx;
    cdx_stale += ".stale";
    files.push_back(inx);
    files.push_back(cnx);
    files.push_back(cdx);
    files.push_back(cdx_meta);
    files.push_back(cdx_stale);
    files.push_back(idx);

    // LMDB backend env for the public CDX container (optional, active LMDB root)
    files.push_back(dottalk::paths::resolve_lmdb_env_for_cdx(cdx));
    // DQ-0149 K2: the key indexes, one LMDB env per key under <stem>.kix in
    // the active LMDB root (cli/key_index.hpp).
    files.push_back(dottalk::paths::resolve_lmdb_root() / (stem + ".kix"));

    // Single-index families with tag suffixes (students_lname.inx,
    // students_gpa.idx) in the active INDEXES root belong to the table too --
    // but ONLY by family_owns_tag_file() below. Until 2026-12-08 this was a
    // bare prefix test, and `ERASE BOMA CONFIRM` deleted BOMAB_ID.inx, the
    // index of a different table (measured, Windows, sandbox). Since
    // 60be24363 DDL CREATE ... OVERWRITE walks this same list, so the same
    // guess retired other tables' indexes there too.
    const fs::path index_dir = cdx.parent_path();
    const std::vector<std::string> sibling_stems = detail::table_stems_in(dir);
    std::error_code walk_ec;
    if (!index_dir.empty() && fs::exists(index_dir, walk_ec) && !walk_ec) {
        for (const auto& entry : fs::directory_iterator(index_dir, walk_ec)) {
            if (walk_ec) break;
            if (!entry.is_regular_file()) continue;
            const fs::path candidate = entry.path();
            const std::string ext = candidate.extension().string();
            if (!detail::ieq(ext, ".inx") && !detail::ieq(ext, ".idx")) continue;
            if (detail::family_owns_tag_file(stem, candidate.stem().string(), sibling_stems))
                files.push_back(candidate);
        }
    }

    std::sort(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) {
        return detail::s8(a) < detail::s8(b);
    });
    files.erase(std::unique(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) {
        return detail::ieq(detail::s8(a), detail::s8(b));
    }), files.end());
    return files;
}

// The subset DDL CREATE ... OVERWRITE retires: everything DERIVED FROM or
// BOUND TO the old table's rows. Not the DBF (it is being rewritten) and not
// <stem>.schema.json, which a person wrote and may be the very schema the
// CREATE is reading.
inline bool is_overwrite_retired(const std::filesystem::path& dbf_path,
                                 const std::filesystem::path& companion)
{
    const std::string c = detail::s8(companion);
    if (detail::ieq(c, detail::s8(dbf_path))) return false;
    const std::string schema = dbf_path.stem().string() + ".schema.json";
    if (detail::ieq(companion.filename().string(), schema)) return false;
    return true;
}

namespace detail {
inline std::filesystem::path normal_dir(const std::filesystem::path& p)
{
    std::error_code ec;
    std::filesystem::path a = std::filesystem::absolute(p, ec);
    if (ec) a = p;
    std::filesystem::path c = std::filesystem::weakly_canonical(a, ec);
    if (ec) c = a.lexically_normal();
    if (c.filename().empty()) c = c.parent_path(); // drop a trailing separator
    return c;
}
inline bool same_part(const std::filesystem::path& a, const std::filesystem::path& b)
{
    // Any case, on every system: the engine resolves DBF/SANDBOX and
    // dbf/sandbox to the same folder on Linux too, as every other name here.
    return ieq(s8(a), s8(b));
}
// Is normalized `p` equal to, or somewhere below, normalized `root`?
inline bool is_within(const std::filesystem::path& p, const std::filesystem::path& root)
{
    if (root.empty()) return false;
    auto i = p.begin();
    for (const auto& part : root) {
        if (i == p.end() || !same_part(*i, part)) return false;
        ++i;
    }
    return true;
}
} // namespace detail

// MAY THIS COMPANION BELONG TO ANOTHER TABLE? (DQ-0106, owner ruling
// 2026-12-22 PT: "Refuse and name the files".) The INDEXES and LMDB roots are
// shared, and a file there is matched to a table by name only. For a table in
// the active DBF folder that name is the contract and nothing changes. For a
// table saved anywhere else, <stem>.cdx in a shared root is usually the index
// of the table of that name in the normal folder: on 2026-12-18 and 2026-12-22
// OVERWRITE deleted such indexes. A companion is the table's own when:
//   - the table is in the active DBF folder; or
//   - the companion lies in, or below, the table's own folder; or
//   - the table's folder is named "dbf" and the companion lies below the
//     folder that holds it (the bundle layout: X/dbf, X/indexes, X/lmdb).
// OVERWRITE and ERASE refuse when one that exists is none of these.
inline bool may_belong_to_another_table(const std::filesystem::path& dbf_path,
                                        const std::filesystem::path& companion)
{
    namespace fs = std::filesystem;
    const fs::path table_dir = detail::normal_dir(dbf_path.parent_path());
    const fs::path slot_dir =
        detail::normal_dir(dottalk::paths::get_slot(dottalk::paths::Slot::DBF));
    if (detail::is_within(table_dir, slot_dir) && detail::is_within(slot_dir, table_dir))
        return false;
    const fs::path file = detail::normal_dir(companion);
    if (detail::is_within(file, table_dir)) return false;
    if (detail::ieq(detail::s8(table_dir.filename()), "dbf") &&
        detail::is_within(file, table_dir.parent_path())) return false;
    return true;
}

} // namespace dottalk::tablefiles
