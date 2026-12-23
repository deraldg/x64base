// @dottalk.file v1
// subsystem: xindex
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "cdx/cdx_meta.hpp"
#include "xbase.hpp"
#include "xindex/lmdb_key.hpp"   // host_stamp() for LMDB_HOST

#include <cctype>
#include <cstdint>
#include <fstream>
#include <limits>
#include <locale>
#include <sstream>
#include <string>

namespace xindex::cdxmeta {

static std::string sidecar_path_(const std::string& cdx) {
    return cdx + ".meta";
}

static std::string kind_to_string_(xbase::AreaKind k) {
    switch (k) {
        case xbase::AreaKind::V32:  return "v32";
        case xbase::AreaKind::V64:  return "v64";
        case xbase::AreaKind::V128: return "v128";
        case xbase::AreaKind::Tup:  return "tup";
        case xbase::AreaKind::Unknown:
        default:                    return "unknown";
    }
}

static std::string upper_ascii_copy_(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return s;
}

static std::string trim_ascii_copy_(std::string s) {
    auto is_space = [](unsigned char ch){ return std::isspace(ch) != 0; };

    while (!s.empty() && is_space(static_cast<unsigned char>(s.front()))) {
        s.erase(s.begin());
    }
    while (!s.empty() && is_space(static_cast<unsigned char>(s.back()))) {
        s.pop_back();
    }

    return s;
}

static std::string normalize_unsigned_ascii_(const std::string& s) {
    std::string out;
    out.reserve(s.size());

    for (unsigned char ch : s) {
        if (std::isdigit(ch)) {
            out.push_back(static_cast<char>(ch));
        }
    }

    return out;
}

// Stable 64-bit FNV-1a hash.
// Do NOT use std::hash here; it is not stable across runs/builds/platforms.
static std::uint64_t fnv1a64_(const std::string& s) {
    std::uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : s) {
        h ^= static_cast<std::uint64_t>(c);
        h *= 1099511628211ULL;
    }
    return h;
}

static std::uint64_t hash_schema_(const xbase::DbArea& a) {
    std::string s;
    const auto& defs = a.fields();

    for (const auto& f : defs) {
        s += upper_ascii_copy_(f.name);
        s.push_back('|');
        s.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(f.type))));
        s.push_back('|');
        s += std::to_string(static_cast<unsigned>(f.length));
        s.push_back('|');
        s += std::to_string(static_cast<unsigned>(f.decimals));
        s.push_back(';');
    }

    return fnv1a64_(s);
}

TableIdentity build_identity(const xbase::DbArea& a) {
    TableIdentity t;
    t.kind        = kind_to_string_(a.kind());
    t.version     = a.versionByte();
    t.rec_len     =
        (a.recLength64() > static_cast<std::uint64_t>(std::numeric_limits<std::uint32_t>::max()))
            ? std::numeric_limits<std::uint32_t>::max()
            : static_cast<std::uint32_t>(a.recLength64());
    t.field_count = static_cast<std::uint32_t>(a.fieldCount());
    t.schema_hash = hash_schema_(a);
    t.source      = a.filename();
    return t;
}

std::optional<MetaRecord> read_meta(const std::string& cdx_path, std::string* err) {
    if (err) err->clear();

    std::ifstream in(sidecar_path_(cdx_path), std::ios::binary);
    if (!in) {
        return std::nullopt;
    }

    MetaRecord m{};
    std::string line;
    bool legacy_mark = false;    // NEEDS_REBUILD=1
    bool rebuild_mark = false;   // REBUILD_REQUIRED=1 (format 3)
    bool rebuild_mark4 = false;  // REINDEX_REQUIRED=1 (format 4)

    try {
        while (std::getline(in, line)) {
            const auto pos = line.find('=');
            if (pos == std::string::npos) continue;

            const std::string k = trim_ascii_copy_(line.substr(0, pos));
            const std::string v = trim_ascii_copy_(line.substr(pos + 1));

            if (k == "META_VERSION")      m.meta_version       = static_cast<std::uint32_t>(std::stoul(v));
            else if (k == "BACKEND")      m.backend            = v;
            else if (k == "KIND")         m.table.kind         = v;
            else if (k == "VERSION")      m.table.version      = static_cast<std::uint8_t>(std::stoul(v));
            else if (k == "RECLEN")       m.table.rec_len      = static_cast<std::uint32_t>(std::stoul(v));
            else if (k == "FIELDS")       m.table.field_count  = static_cast<std::uint32_t>(std::stoul(v));
            else if (k == "HASH")         m.table.schema_hash  = static_cast<std::uint64_t>(std::stoull(normalize_unsigned_ascii_(v)));
            else if (k == "SOURCE")       m.table.source       = v;
            else if (k == "NEEDS_REBUILD") legacy_mark         = (v == "1");
            else if (k == "REBUILD_REQUIRED") rebuild_mark     = (v == "1");
            else if (k == "REINDEX_REQUIRED") rebuild_mark4    = (v == "1");
            else if (k == "KEY_FORMAT")  m.key_format        = static_cast<std::uint32_t>(std::stoul(v));
            else if (k == "LMDB_HOST")   m.lmdb_host         = v;
            else if (k == "DELETED_ROWS_KEYED") m.deleted_rows_keyed = (v == "1");
        }
    } catch (const std::exception& ex) {
        if (err) *err = std::string("read_meta parse error: ") + ex.what();
        return std::nullopt;
    }

    // From key format 3 the WM-14 mark is REBUILD_REQUIRED, and NEEDS_REBUILD=1
    // is always written as a guard for OLDER binaries (see write_meta).
    // From format 4 it is REINDEX_REQUIRED, for the same reason.
    m.needs_rebuild = (m.key_format >= lmdbkey::kDatetimeKeyFormat) ? rebuild_mark4
                    : (m.key_format >= lmdbkey::kKeyFormat)         ? rebuild_mark : legacy_mark;
    return m;
}

bool write_meta(const std::string& cdx_path, const MetaRecord& m, std::string* err) {
    if (err) err->clear();

    std::ofstream out(sidecar_path_(cdx_path), std::ios::binary | std::ios::trunc);
    if (!out) {
        if (err) *err = "write_meta: cannot open sidecar";
        return false;
    }
    out.imbue(std::locale::classic());

    out << "META_VERSION=" << m.meta_version << "\n";
    out << "BACKEND="      << m.backend << "\n";
    out << "KIND="         << m.table.kind << "\n";
    out << "VERSION="      << static_cast<unsigned>(m.table.version) << "\n";
    out << "RECLEN="       << m.table.rec_len << "\n";
    out << "FIELDS="       << m.table.field_count << "\n";
    out << "HASH="         << m.table.schema_hash << "\n";
    out << "SOURCE="       << m.table.source << "\n";
    // GUARD FOR OLDER BINARIES (AIF-186, KEY_FORMAT 3). A binary built before
    // format 3 accepts any KEY_FORMAT >= 2 and decodes the record numbers in the
    // old byte order, so it would read a format-3 env WRONG, with no error --
    // the installed ODBC driver and another machine's older CLI included. The
    // one refusal every such binary already honours is NEEDS_REBUILD=1, so a
    // format-3 sidecar always carries it, and the real WM-14 mark moves to
    // REBUILD_REQUIRED. An older binary then refuses ("run BUILDLMDB"), and if
    // its BUILDLMDB runs it rebuilds the env in its own format -- never a
    // silent misread in either direction.
    //
    // KEY_FORMAT 4 (T keys in time order, DQ-0250 step 2) repeats the move: a
    // format-3 binary would miss every T SEEK and write date-only T keys beside
    // the new ones. It refuses on REBUILD_REQUIRED=1, so a format-4 sidecar
    // always carries that too, and the real mark is REINDEX_REQUIRED.
    if (m.key_format >= lmdbkey::kDatetimeKeyFormat) {
        out << "NEEDS_REBUILD=1\n";
        out << "REBUILD_REQUIRED=1\n";
        if (m.needs_rebuild) out << "REINDEX_REQUIRED=1\n";
    } else if (m.key_format >= lmdbkey::kKeyFormat) {
        out << "NEEDS_REBUILD=1\n";
        if (m.needs_rebuild) out << "REBUILD_REQUIRED=1\n";
    } else if (m.needs_rebuild) {
        out << "NEEDS_REBUILD=1\n";
    }
    if (m.key_format > 1) out << "KEY_FORMAT=" << m.key_format << "\n";
    if (!m.lmdb_host.empty()) out << "LMDB_HOST=" << m.lmdb_host << "\n";
    if (m.deleted_rows_keyed) out << "DELETED_ROWS_KEYED=1\n";

    if (!out) {
        if (err) *err = "write_meta: write failed";
        return false;
    }

    return true;
}

bool matches(const TableIdentity& a, const MetaRecord& b) {
    return a.kind        == b.table.kind &&
           a.version     == b.table.version &&
           a.rec_len     == b.table.rec_len &&
           a.field_count == b.table.field_count &&
           a.schema_hash == b.table.schema_hash;
}

bool set_needs_rebuild(const xbase::DbArea& area, const std::string& cdx_path, bool on, std::string* err) {
    if (err) err->clear();
    auto meta = read_meta(cdx_path, err);
    if (!meta) {
        if (!on) return true;
        meta = MetaRecord{};
        meta->table = build_identity(area);
    }
    if (meta->needs_rebuild == on) return true;
    meta->needs_rebuild = on;
    return write_meta(cdx_path, *meta, err);
}

bool set_table_identity(const xbase::DbArea& area, const std::string& cdx_path, std::string* err) {
    if (err) err->clear();
    auto meta = read_meta(cdx_path, err);
    const TableIdentity now = build_identity(area);
    if (!meta) meta = MetaRecord{};
    else if (matches(now, *meta)) return true;
    meta->table = now;
    return write_meta(cdx_path, *meta, err);
}

std::uint32_t key_format_for(const xbase::DbArea& area) {
    for (const auto& fd : area.fields())
        if (dtkey::is_datetime_type(fd.type)) return lmdbkey::kDatetimeKeyFormat;
    return lmdbkey::kKeyFormat;
}

bool set_key_format(const xbase::DbArea& area, const std::string& cdx_path, std::uint32_t key_format, std::string* err) {
    if (err) err->clear();
    auto meta = read_meta(cdx_path, err);
    if (!meta) {
        meta = MetaRecord{};
        meta->table = build_identity(area);
    }
    const std::string host = lmdbkey::host_stamp();
    if (meta->key_format == key_format && meta->lmdb_host == host) return true;
    meta->key_format = key_format;
    meta->lmdb_host  = host;
    return write_meta(cdx_path, *meta, err);
}

bool set_deleted_rows_keyed(const xbase::DbArea& area, const std::string& cdx_path, bool on, std::string* err) {
    if (err) err->clear();
    auto meta = read_meta(cdx_path, err);
    if (!meta) {
        meta = MetaRecord{};
        meta->table = build_identity(area);
    }
    if (meta->deleted_rows_keyed == on) return true;
    meta->deleted_rows_keyed = on;
    return write_meta(cdx_path, *meta, err);
}

} // namespace xindex::cdxmeta
