// @dottalk.file v1
// subsystem: datadict
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "datadict/ddict_catalog_paths.hpp"
#include "datadict/ddict_read_helpers.hpp"

#include <array>
#include <system_error>

// DD-089C extraction provenance. This file was extracted from
// src/cli/cmd_ddict.cpp by DD-089C.
//
// CORRECTED 2026-08-24. This banner used to read "extraction preview only /
// This generated candidate is not installed or wired by DD-089C" -- and that
// stopped being true when the file was wired, which nothing updated. It is
// COMPILED THREE SEPARATE WAYS today:
//   1. src/CMakeLists.txt GLOB_RECURSE over src/**/*.cpp sweeps src/datadict/
//   2. the DD-089H block re-adds four of these files by name via target_sources
//   3. root CMakeLists.txt links ddict_read_helpers + ddict_dbf_reader into the
//      dt_meta static library that metacollect uses
//
// A reader trusting the old banner concluded this code was inert. A comment
// cannot go red, so it drifted silently from the day the wiring landed --
// the same shape as a severed setting whose default survives it.

namespace dottalk::datadict {
namespace fs = std::filesystem;


namespace {
// The official long name first, then the older name its rows came from (owner
// ruling 2026-12-22 PT, DQ-0097).
struct TableInfo {
    const char* name;
    const char* older;
};

constexpr TableInfo kTables[] = {
    {"DATA_DICTIONARY_RUNS", "DDRUN"},
    {"DATA_DICTIONARY_BASELINES", "DDBASE"},
    {"DATA_DICTIONARY_SOURCE_ARTIFACTS", "DDSOURCE"},
    {"DATA_DICTIONARY_OBJECTS", "DDOBJECT"},
    {"DATA_DICTIONARY_OBJECT_ATTRIBUTES", "DDATTR"},
    {"DATA_DICTIONARY_RELATION_EDGES", "DDEDGE"},
    {"DATA_DICTIONARY_EVIDENCE_RECORDS", "DDEVID"},
    {"DATA_DICTIONARY_GATE_RECORDS", "DDGATE"},
    {"DATA_DICTIONARY_REVIEW_RECORDS", "DDREVIEW"},
    {"DATA_DICTIONARY_RUN_ARTIFACTS", "DDARTIF"},
    {"DATA_DICTIONARY_PROFILES", "DDPROFILE"},
};
} // namespace

namespace {
fs::path& override_slot() {
    static fs::path dir;
    return dir;
}
} // namespace

fs::path catalog_dir_override() { return override_slot(); }

ScopedCatalogDir::ScopedCatalogDir(fs::path dir) : previous_(override_slot()) {
    override_slot() = std::move(dir);
}

ScopedCatalogDir::~ScopedCatalogDir() { override_slot() = previous_; }

bool exists_quiet(const fs::path& p) {
    std::error_code ec;
    return fs::exists(p, ec);
}

std::uintmax_t size_quiet(const fs::path& p) {
    std::error_code ec;
    if (!fs::exists(p, ec) || !fs::is_regular_file(p, ec)) {
        return 0;
    }
    auto n = fs::file_size(p, ec);
    return ec ? 0 : n;
}

fs::path normalize_quiet(const fs::path& p) {
    std::error_code ec;
    auto c = fs::weakly_canonical(p, ec);
    return ec ? p : c;
}

std::vector<fs::path> base_roots() {
    std::vector<fs::path> roots;
    std::error_code ec;
    fs::path cwd = fs::current_path(ec);
    if (ec) {
        cwd = fs::path(".");
    }

    roots.push_back(cwd);
    roots.push_back(cwd / "..");
    roots.push_back(cwd / "../..");
    roots.push_back(cwd / "../../..");
    return roots;
}

std::vector<fs::path> catalog_candidates() {
    std::vector<fs::path> candidates;
    for (const auto& root : base_roots()) {
        // THE CANONICAL CATALOG, NAMED. Measured 2026-09-18: until this line
        // existed, nothing in this list named dottalkpp/data/datadict -- the
        // directory that actually holds DDOBJECT.dbf and its ten siblings. It
        // resolved only by accident, through root = cwd/.. , because the
        // launcher pushes the working directory to dottalkpp\data before
        // starting the Workbench. Run the same binary from the repo root and
        // the winner was dottalkpp/data/datadict/datadict, a nested mirror
        // that is byte-identical today (all eleven tables, md5-checked) and
        // that forks the day either side is regenerated.
        //
        // So the catalog the DDict panel read depended on the working
        // directory, and nothing in the panel or the code said so.
        candidates.push_back(root / "dottalkpp" / "data" / "datadict");
        candidates.push_back(root / "data" / "datadict");
        candidates.push_back(root / "data" / "metadata" / "datadict");
        candidates.push_back(root / "dottalkpp" / "data" / "metadata" / "datadict");
        // LAST WITHIN EACH ROOT, deliberately. The mirror lives INSIDE the
        // canonical directory, so it must never outrank its own parent. It is
        // kept as a candidate rather than deleted: removing a catalog is the
        // owner's call, and a tree that has only the mirror still resolves.
        candidates.push_back(root / "dottalkpp" / "data" / "datadict" / "datadict");
    }
    candidates.push_back(fs::path("dottalkpp") / "data" / "datadict");
    candidates.push_back(fs::path("data") / "metadata" / "datadict");
    candidates.push_back(fs::path("dottalkpp") / "data" / "metadata" / "datadict");
    candidates.push_back(fs::path("dottalkpp") / "data" / "datadict" / "datadict");
    return candidates;
}

fs::path find_catalog_dir() {
    if (!override_slot().empty()) {
        return normalize_quiet(override_slot());
    }
    for (const auto& c : catalog_candidates()) {
        if (exists_quiet(c)) {
            return normalize_quiet(c);
        }
    }
    // A MISS NAMES A REAL PLACE. This used to return
    // dottalkpp/data/metadata/datadict, which does not exist in this tree and
    // never has, so a failed search reported a directory nobody could go and
    // look at -- and the Workbench status line printed it beside a row count of
    // zero as though it were the answer.
    return normalize_quiet(fs::path("dottalkpp") / "data" / "datadict");
}

fs::path find_cdx_file(const std::string& table_name) {
    std::string lower = lower_copy(table_name);
    std::string upper = upper_copy(table_name);
    if (!override_slot().empty()) {
        const fs::path& d = override_slot();
        for (const auto& p : {d / (upper + ".cdx"), d / (lower + ".cdx"),
                              d / "indexes" / (upper + ".cdx"), d / "indexes" / (lower + ".cdx")}) {
            if (exists_quiet(p)) return normalize_quiet(p);
        }
        return {};
    }
    for (const auto& root : base_roots()) {
        std::vector<fs::path> candidates{
                        root / "data" / "indexes" / "datadict" / (lower + ".cdx"),
            root / "data" / "indexes" / "datadict" / (upper + ".cdx"),
            root / "dottalkpp" / "data" / "indexes" / "datadict" / (lower + ".cdx"),
            root / "dottalkpp" / "data" / "indexes" / "datadict" / (upper + ".cdx"),
root / "data" / "indexes" / (lower + ".cdx"),
            root / "data" / "indexes" / (upper + ".cdx"),
            root / "dottalkpp" / "data" / "indexes" / (lower + ".cdx"),
            root / "dottalkpp" / "data" / "indexes" / (upper + ".cdx"),
            root / "indexes" / (lower + ".cdx"),
            root / "indexes" / (upper + ".cdx"),
        };
        for (const auto& p : candidates) {
            if (exists_quiet(p)) {
                return normalize_quiet(p);
            }
        }
    }
    return {};
}

fs::path find_lmdb_dir(const std::string& table_name) {
    std::string lower = lower_copy(table_name);
    std::string upper = upper_copy(table_name);
    if (!override_slot().empty()) {
        const fs::path& d = override_slot();
        for (const auto& p : {d / "lmdb" / (upper + ".cdx.d"), d / "lmdb" / (lower + ".cdx.d")}) {
            if (exists_quiet(p)) return normalize_quiet(p);
        }
        return {};
    }
    for (const auto& root : base_roots()) {
        std::vector<fs::path> candidates{
                        root / "data" / "lmdb" / "datadict" / (lower + ".cdx.d"),
            root / "data" / "lmdb" / "datadict" / (upper + ".cdx.d"),
            root / "dottalkpp" / "data" / "lmdb" / "datadict" / (lower + ".cdx.d"),
            root / "dottalkpp" / "data" / "lmdb" / "datadict" / (upper + ".cdx.d"),
root / "data" / "lmdb" / (lower + ".cdx.d"),
            root / "data" / "lmdb" / (upper + ".cdx.d"),
            root / "dottalkpp" / "data" / "lmdb" / (lower + ".cdx.d"),
            root / "dottalkpp" / "data" / "lmdb" / (upper + ".cdx.d"),
            root / "lmdb" / (lower + ".cdx.d"),
            root / "lmdb" / (upper + ".cdx.d"),
        };
        for (const auto& p : candidates) {
            if (exists_quiet(p)) {
                return normalize_quiet(p);
            }
        }
    }
    return {};
}

CatalogStats collect_stats() {
    CatalogStats stats;
    stats.dir = find_catalog_dir();
    // Counts the set the reader uses (read_catalog_view): the long names, or the
    // older ones in a folder that has no DATA_DICTIONARY_OBJECTS.
    const bool official = exists_quiet(stats.dir / "DATA_DICTIONARY_OBJECTS.dbf");
    for (const auto& t : kTables) {
        const std::string name = official ? t.name : t.older;
        fs::path dbf = stats.dir / (name + ".dbf");
        fs::path dtx = stats.dir / (name + ".dtx");
        if (exists_quiet(dbf)) {
            ++stats.dbf_present;
            stats.total_dbf_bytes += size_quiet(dbf);
        }
        if (exists_quiet(dtx)) {
            ++stats.dtx_present;
        }
    }
    return stats;
}

} // namespace dottalk::datadict
