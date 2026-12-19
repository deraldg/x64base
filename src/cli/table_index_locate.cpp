// @dottalk.file v1
// subsystem: cli
// layer: implementation
// owns: the shared folder walk, index finder and read-only tag reader
// project: project.x64base.runtime
// lane: self_describing_objects
// owner: member.derald
// status: supported
//
// See include/cli/table_index_locate.hpp. find_index_for_dbf and the mode
// rules were moved here from cmd_workspace.cpp unchanged (metadata refactor
// R2, DQ-0100); the only addition is extra_dirs, searched right after the
// DBF's own folder. METADATA_REPORTS_GOLDEN pins what WORKSPACE OPEN prints.

#include "cli/table_index_locate.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <type_traits>
#include <string>

#include "cdx/cdx.hpp"
#include "cnx/cnx.hpp"
#include "common/path_state.hpp"
#include "dottalk/scratch_sidecar.hpp"
#include "xbase.hpp"
#include "xbase_64.hpp"
#include "xbase/field_name_policy.hpp"
#include "xbase/formats/cdx.gen.hpp"
#include "xbase/formats/cnx.gen.hpp"

namespace fs = std::filesystem;
namespace paths = dottalk::paths;

namespace cli::tableidx {

namespace {

constexpr const char* kCnxPrimaryExt = ".cnx";
constexpr const char* kCnxCompatExt  = ".cdx";

std::string s8(const fs::path& p) {
#if defined(_WIN32)
    auto u = p.u8string();
    return std::string(u.begin(), u.end());
#else
    return p.string();
#endif
}

bool ieq_ext(const fs::path& p, const char* extDotLower) {
    std::string e = p.extension().string();
    const size_t nRef = std::char_traits<char>::length(extDotLower);
    if (e.size() != nRef) return false;
    for (size_t i = 0; i < nRef; ++i) {
        unsigned char A = static_cast<unsigned char>(e[i]);
        unsigned char B = static_cast<unsigned char>(extDotLower[i]);
        if (std::tolower(A) != std::tolower(B)) return false;
    }
    return true;
}

std::string up(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

template <class Header, class Entry>
bool read_dir(std::istream& in, std::uint32_t magic, std::vector<TagEntry>& out, std::string& err)
{
    namespace cdxd = cdxfile::disk;
    namespace cnxd = cnxfile::disk;
    Header h{};
    bool ok = false;
    if constexpr (std::is_same_v<Header, cdxfile::CDXHeader>) ok = cdxd::read(in, h);
    else                                                     ok = cnxd::read(in, h);
    if (!ok || h.magic != magic) { err = "not a container of this kind (bad magic)"; return false; }
    if (h.tagdir_offset == 0 || h.tag_count == 0) return true;
    if (h.tag_count > 4096) { err = "tag count " + std::to_string(h.tag_count) + " out of range"; return false; }
    in.clear();
    in.seekg(static_cast<std::streamoff>(h.tagdir_offset), std::ios::beg);
    for (std::uint32_t i = 0; i < h.tag_count; ++i) {
        Entry e{};
        bool rd = false;
        if constexpr (std::is_same_v<Header, cdxfile::CDXHeader>) rd = cdxd::read(in, e);
        else                                                     rd = cnxd::read(in, e);
        if (!rd) { err = "tag directory cut short"; return false; }
        TagEntry t;
        t.name = up(std::string(e.name, strnlen(e.name, sizeof e.name)));
        t.flags = e.flags;
        t.key_len = e.key_len;
        out.push_back(std::move(t));
    }
    return true;
}

} // namespace

// --------- Index selection (moved from cmd_workspace.cpp) -------------------

static bool area_prefers_cdx_auto_index(const xbase::DbArea& A) {
    return A.versionByte() == xbase::DBF_VERSION_64 || A.kind() == xbase::AreaKind::V128;
}

IndexMode default_index_mode_for_area(const xbase::DbArea& A) {
    if (area_prefers_cdx_auto_index(A)) return IndexMode::ForceCdx;

    switch (A.kind()) {
    case xbase::AreaKind::V32:
    case xbase::AreaKind::V64:   // classic VFP stays in the CNX/INX lane
        return IndexMode::ForceCnx;
    case xbase::AreaKind::V128:
        return IndexMode::ForceCdx;
    case xbase::AreaKind::Tup:
    case xbase::AreaKind::Unknown:
    default:
        return IndexMode::None;
    }
}

IndexMode effective_index_mode_for_area(const xbase::DbArea& A, IndexMode requested) {
    if (requested == IndexMode::Auto) return default_index_mode_for_area(A);
    return requested;
}

std::optional<fs::path> find_index_for_dbf(const fs::path& dbfPath,
                                           IndexMode mode,
                                           bool fallback,
                                           bool allow_cnx_cdx_compat,
                                           const std::vector<fs::path>& extra_dirs) {
    auto file_ok = [](const fs::path& p) {
        std::error_code ec;
        return fs::exists(p, ec) && !ec && fs::is_regular_file(p, ec) && !ec;
    };

    const fs::path stem = fs::path(dbfPath).stem();
    std::string stem_upper = s8(stem);
    for (auto& ch : stem_upper) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));

    auto inx_candidates = [&](const fs::path& baseDir) -> std::vector<fs::path> {
        return { (baseDir / stem).concat(".inx") };
    };

    auto cnx_candidates = [&](const fs::path& baseDir) -> std::vector<fs::path> {
        std::vector<fs::path> out{(baseDir / stem).concat(kCnxPrimaryExt)};
        if (allow_cnx_cdx_compat) {
            out.push_back((baseDir / stem).concat(kCnxCompatExt));
        }
        return out;
    };

    const fs::path sibDir = dbfPath.parent_path().empty() ? fs::current_path() : dbfPath.parent_path();
    const fs::path idxDir = paths::get_slot(paths::Slot::INDEXES);
    const fs::path idxX32Dir = paths::get_slot(paths::Slot::INDEXES_X32);
    const fs::path idxX64Dir = paths::get_slot(paths::Slot::INDEXES_X64);

    auto append_unique_dir = [](std::vector<fs::path>& dirs, fs::path dir) {
        if (dir.empty()) return;
        const auto found = std::find_if(dirs.begin(), dirs.end(), [&](const fs::path& existing) {
            std::error_code ec1;
            std::error_code ec2;
            const fs::path a = fs::weakly_canonical(existing, ec1);
            const fs::path b = fs::weakly_canonical(dir, ec2);
            if (!ec1 && !ec2) return a == b;
            return existing == dir;
        });
        if (found == dirs.end()) dirs.push_back(std::move(dir));
    };

    auto dirs_for_mode = [&](IndexMode wanted) {
        std::vector<fs::path> dirs;
        append_unique_dir(dirs, sibDir);
        for (const auto& d : extra_dirs) append_unique_dir(dirs, d);
        // AIF-099 cross-slot fix (owner-caught live, 2026-08-09): the CONFIGURED
        // INDEXES slot outranks the hard-coded flavor slots. The old order
        // searched INDEXES_X32 before the configured slot whenever CNX was
        // wanted -- a leftover of the "CNX is an x32 thing" policy -- so an x64
        // table in an x64 workspace could attach the x32 twin's same-stem .cnx
        // (a FOREIGN container built over a different table). Observed:
        // dbf/x64/STUDENTS.dbf wearing indexes/x32/STUDENTS.cnx. Flavor slots
        // remain as LAST-RESORT fallbacks only. Proof: INDEX_X64_CNX Scope E
        // (decoy in the x32 slot must lose to the configured slot).
        append_unique_dir(dirs, idxDir);
        if (wanted == IndexMode::ForceCdx) append_unique_dir(dirs, idxX64Dir);
        if (wanted == IndexMode::ForceCnx || wanted == IndexMode::ForceInx) append_unique_dir(dirs, idxX32Dir);
        return dirs;
    };

    auto pick_first_existing = [&](const std::vector<fs::path>& cands) -> std::optional<fs::path> {
        for (const auto& p : cands) {
            if (file_ok(p)) return p;
        }
        return std::nullopt;
    };

    auto pick_inx = [&]() -> std::optional<fs::path> {
        for (const auto& dir : dirs_for_mode(IndexMode::ForceInx)) {
            if (auto p = pick_first_existing(inx_candidates(dir))) return p;
        }
        return std::nullopt;
    };

    auto pick_cnx = [&]() -> std::optional<fs::path> {
        for (const auto& dir : dirs_for_mode(IndexMode::ForceCnx)) {
            if (auto p = pick_first_existing(cnx_candidates(dir))) return p;
        }
        return std::nullopt;
    };

    auto pick_cdx = [&](const std::string& stemUpper) -> std::optional<fs::path> {
        for (const auto& dir : dirs_for_mode(IndexMode::ForceCdx)) {
            fs::path stem_cdx = dir / stem;
            stem_cdx.replace_extension(".cdx");

            const std::vector<fs::path> cdx_candidates = {
                dir / (stemUpper + ".cdx"),
                stem_cdx
            };
            for (const auto& p : cdx_candidates) {
                if (file_ok(p)) return p;
            }
        }
        return std::nullopt;
    };

    if (mode == IndexMode::ForceCdx) {
        if (auto p = pick_cdx(stem_upper)) return p;
        if (fallback) {
            if (auto q = pick_cnx()) return q;
            return pick_inx();
        }
        return std::nullopt;
    }

    if (mode == IndexMode::ForceInx) {
        if (auto p = pick_inx()) return p;
        if (fallback) return pick_cnx();
        return std::nullopt;
    }

    if (mode == IndexMode::ForceCnx) {
        if (auto p = pick_cnx()) return p;
        if (fallback) return pick_inx();
        return std::nullopt;
    }

    return std::nullopt;
}

std::optional<fs::path> find_index_for_open_area(const xbase::DbArea& A,
                                                 const fs::path& dbfPath,
                                                 IndexMode requested,
                                                 bool fallback,
                                                 const std::vector<fs::path>& extra_dirs) {
    const IndexMode effective = effective_index_mode_for_area(A, requested);
    if (effective == IndexMode::None || effective == IndexMode::Auto) return std::nullopt;
    const bool allow_cnx_cdx_compat = (requested != IndexMode::Auto);
    return find_index_for_dbf(dbfPath, effective, fallback, allow_cnx_cdx_compat, extra_dirs);
}

// --------- Folder walk (WORKSPACE OPEN's) -----------------------------------

std::vector<fs::path> list_dbfs(const fs::path& dir)
{
    std::vector<fs::path> out;
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return out;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code fec;
        if (!it->is_regular_file(fec) || !ieq_ext(it->path(), ".dbf")) continue;
        if (dottalk::is_engine_scratch_table(it->path())) continue;
        out.push_back(it->path());
    }
    std::sort(out.begin(), out.end(), [](const fs::path& a, const fs::path& b) {
        auto sa = s8(a.filename());
        auto sb = s8(b.filename());
        std::transform(sa.begin(), sa.end(), sa.begin(), [](unsigned char c){ return std::tolower(c); });
        std::transform(sb.begin(), sb.end(), sb.begin(), [](unsigned char c){ return std::tolower(c); });
        return sa < sb;
    });
    return out;
}

// --------- Tags -------------------------------------------------------------

bool read_tag_dir(const fs::path& container, std::vector<TagEntry>& out, std::string& err)
{
    std::ifstream in(container, std::ios::binary);   // read-only, never creates
    if (!in) { err = "cannot be read"; return false; }
    if (ieq_ext(container, ".cdx"))
        return read_dir<cdxfile::CDXHeader, cdxfile::TagDirEntry>(in, cdxfile::CDX_MAGIC, out, err);
    if (ieq_ext(container, ".cnx"))
        return read_dir<cnxfile::CNXHeader, cnxfile::TagDirEntry>(in, cnxfile::CNX_MAGIC, out, err);
    err = "not a .cdx or .cnx container";
    return false;
}

int field_for_tag(const xbase::DbArea& A, const std::string& tag)
{
    const std::string want = up(tag);
    std::vector<std::string> logical;
    for (const auto& f : A.fields()) logical.push_back(f.name);
    for (std::size_t i = 0; i < logical.size(); ++i)
        if (up(logical[i]) == want) return static_cast<int>(i);
    const auto plans = xbase::field_name_policy::plan_x64_unique_fallback(logical);
    for (std::size_t i = 0; i < plans.size() && i < logical.size(); ++i)
        if (up(plans[i].descriptor_name) == want) return static_cast<int>(i);
    return -1;
}

std::optional<TableIndex> table_index(const xbase::DbArea& A, const fs::path& dbfPath,
                                      const std::vector<fs::path>& extra_dirs)
{
    const auto hit = find_index_for_open_area(A, dbfPath, IndexMode::Auto, false, extra_dirs);
    if (!hit) return std::nullopt;
    TableIndex t;
    t.container = *hit;
    t.format = ieq_ext(*hit, ".cdx") ? "CDX" : (ieq_ext(*hit, ".cnx") ? "CNX" : "INX");
    if (t.format == "INX") return t;
    std::vector<TagEntry> es;
    std::string err;
    if (!read_tag_dir(*hit, es, err)) t.error = err;
    for (const auto& e : es) {
        TableIndexTag g;
        g.name = e.name;
        const int f = field_for_tag(A, e.name);
        if (f >= 0) g.field = A.fields()[static_cast<std::size_t>(f)].name;
        g.unique = e.unique();
        g.key_len = e.key_len;
        t.tags.push_back(std::move(g));
    }
    return t;
}

} // namespace cli::tableidx
