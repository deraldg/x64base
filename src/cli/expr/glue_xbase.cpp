// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/expr/glue_xbase.cpp
#include "cli/expr/glue_xbase.hpp"

#include <algorithm>
#include <cctype>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <cstdlib>
#include <stdexcept>
#include <unordered_map>
#include <cstdint>

#include "cli/expr/eval.hpp"     // to_number
#include "value_normalize.hpp"   // util::normalize_for_compare
#include "xbase_field_getters.hpp"
#include "xbase_64.hpp"
#include "xbase/x64_memo_slot.hpp"
#include "cli/memo_display.hpp"
#include "memo/memo_auto.hpp"
#include "memo/memostore.hpp"

using util::normalize_for_compare;

namespace {

inline std::string upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return (char)std::toupper(c); });
    return s;
}

// AIF-120 R116: ONE field-name authority.
//
// This compared the name against fields()[i].name and nothing else. On an
// x64 table that is only half the question: a LONG field name is written to
// disk under a 10-byte DESCRIPTOR token (plus ~n and ~hash collision
// aliases, field_name_policy.hpp), and a caller naming that token missed
// here -- silently, because the miss returns "not a field" and every path
// downstream reads that as an empty value or a string literal.
//
// xfg::resolve_field_index_std (xbase_field_getters.hpp) already answers the
// whole question: logical names win, x64 descriptor tokens are accepted as
// aliases ONLY where they map uniquely, ambiguity is refused, and -1 means
// genuinely not a field. Four resolvers in this engine disagreed about what
// a field name is; they now all ask the same one.
//
// CONVENTION: the resolver returns 0-based with -1 for unknown; this function
// owes its callers 1-based with 0 for unknown. The conversion is the whole
// body -- get it wrong and every field read shifts by one while every row
// still looks like it worked.
inline int field_index_ci(const xbase::DbArea& a, std::string_view name) {
    const int idx0 = xfg::resolve_field_index_std(a, std::string{name});
    return idx0 < 0 ? 0 : idx0 + 1;
}

// Scan-evaluator lane M1: field-name -> 1-based index with a per-view cache, so
// repeated per-row field access during a scan does not re-scan (and re-allocate
// an uppercased copy of) every field descriptor on every access. The field
// layout is fixed for the bound area's lifetime, so the cache never staleness.
inline int field_index_ci_cached(const xbase::DbArea& a, std::string_view name,
                                 std::unordered_map<std::string, int>& cache) {
    std::string key = upper(std::string{name});
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    const int idx = field_index_ci(a, name);
    cache.emplace(std::move(key), idx);
    return idx;
}

// These types keep their whole value, so it is read as it is. Read through
// normalize_for_compare as an N of the field's declared decimals (0 for a B),
// 0.5 was refused as "not an integer" and FOR compared it as text (AIF-117).
inline bool is_stored_number(char type) {
    return type == 'B' || type == 'F' || type == 'I' || type == 'Y';
}

inline std::optional<double> logical_to_num(std::string v) {
    std::string U = upper(v);
    if (U == "T" || U == ".T." || U == "Y" || U == "1" || U == "TRUE")  return 1.0;
    if (U == "F" || U == ".F." || U == "N" || U == "0" || U == "FALSE") return 0.0;
    return std::nullopt;
}

// THE PREDICATE AND THE PARSER HAVE ONE OWNER -- xbase/x64_memo_slot.hpp (R149).
// What stood here were two of ten identical private bodies. Deleting them is
// the point: this predicate decides what a field READ returns, whether a value
// may be treated as an object id, and whether a WRITE lays down raw bytes --
// three layers that must not be able to disagree.
using xbase::is_x64_memo_field;
using xbase::parse_u64_or_zero;

static dottalk::memo::MemoStore* memo_store_for_area(xbase::DbArea& A) noexcept {
    auto* backend = cli_memo::memo_backend_for(A);
    if (!backend) return nullptr;
    return dynamic_cast<dottalk::memo::MemoStore*>(backend);
}

static std::string get_logical_field_text(xbase::DbArea& area, int field1) {
    if (field1 <= 0) return {};
    try {
        // DQ-0084 B2b: a BLOB field's value is its bytes (display marks it).
        if (xbase::is_blob_field(area, field1)) {
            std::string bytes;
            cli_memo::x64_blob_bytes(area, field1, area.get(field1), bytes);
            return bytes;
        }
        if (!is_x64_memo_field(area, field1)) {
            std::string raw = area.get(field1);
            std::string legacy;
            if (cli_memo::resolve_legacy_memo(area, field1, raw, legacy))
                return legacy;
            return raw;
        }

        const std::uint64_t oid = parse_u64_or_zero(area.get(field1));
        if (!oid) return {};

        auto* store = memo_store_for_area(area);
        if (!store) return {};

        std::string txt;
        if (!store->get_text_id(oid, txt, nullptr)) return {};
        return txt;
    } catch (...) {
        return {};
    }
}

// Raw analog of get_logical_field_text: sources the field from the record
// buffer via decodeFieldFromBuffer() (single-field decode) instead of the
// eager _fd cache, so a scan using readCurrentRaw() decodes only the fields the
// predicate touches. Memo handling is identical.
static std::string get_logical_field_text_raw(xbase::DbArea& area, int field1) {
    if (field1 <= 0) return {};
    try {
        if (xbase::is_blob_field(area, field1)) {
            std::string bytes;   // DQ-0084 B2b
            cli_memo::x64_blob_bytes(area, field1, area.decodeFieldFromBuffer(field1), bytes);
            return bytes;
        }
        if (!is_x64_memo_field(area, field1)) {
            std::string raw = area.decodeFieldFromBuffer(field1);
            std::string legacy;
            if (cli_memo::resolve_legacy_memo(area, field1, raw, legacy))
                return legacy;
            return raw;
        }

        const std::uint64_t oid = parse_u64_or_zero(area.decodeFieldFromBuffer(field1));
        if (!oid) return {};

        auto* store = memo_store_for_area(area);
        if (!store) return {};

        std::string txt;
        if (!store->get_text_id(oid, txt, nullptr)) return {};
        return txt;
    } catch (...) {
        return {};
    }
}

} // namespace

namespace dottalk { namespace expr { namespace glue {

std::optional<double> logical_number(const xbase::DbArea& area, int field1, const std::string& raw) {
    if (raw.find_first_not_of(" ?") != std::string::npos) return logical_to_num(raw);
    if (area.fieldIsNullable(field1) && area.fieldIsNullFromBuffer(field1)) return std::nullopt;
    return 0.0;
}

namespace {
// R5 (2026-12-19 PT): a condition view reports a stored NULL as SqlNull.
// Only tables with a nullable field pay for the check, and only for the
// fields that can be null.
void carry_sql_null(RecordView& rv, xbase::DbArea& area) {
    if (!conditions_carry_null()) return;
    bool any = false;
    const int n = static_cast<int>(area.fields().size());
    for (int i = 1; i <= n && !any; ++i) any = area.fieldIsNullable(i);
    if (!any) return;
    auto cache = std::make_shared<std::unordered_map<std::string, int>>();
    auto is_null = [&area, cache](std::string_view name) -> bool {
        const int idx = field_index_ci_cached(area, name, *cache);
        return idx > 0 && area.fieldIsNullable(idx) && area.fieldIsNullFromBuffer(idx);
    };
    auto str = rv.get_field_str;
    auto num = rv.get_field_num;
    rv.get_field_str = [str, is_null](std::string_view name) -> std::string {
        if (is_null(name)) throw SqlNull("field '" + std::string(name) + "' is NULL");
        return str(name);
    };
    rv.get_field_num = [num, is_null](std::string_view name) -> std::optional<double> {
        if (is_null(name)) throw SqlNull("field '" + std::string(name) + "' is NULL");
        return num(name);
    };
}
} // namespace

static RecordView make_record_view_plain(xbase::DbArea& area) {
    RecordView rv;

    // M1: field-name -> index cache shared by this view's accessors, kept alive
    // for the view's lifetime (shared_ptr so the view stays copyable). During a
    // compile-once scan the same view is reused across every row, so after the
    // first row all field-name resolutions are cache hits.
    auto idx_cache = std::make_shared<std::unordered_map<std::string, int>>();

    // String accessor: return logical field text for the field.
    // For x64 memo fields, this dereferences the raw DBF object-id to memo text.
    rv.get_field_str = [&area, idx_cache](std::string_view name)->std::string {
        // Special symbol: DELETED
        {
            std::string up;
            up.reserve(name.size());
            for (char c: name) up.push_back((char)std::toupper((unsigned char)c));
            if (up == "DELETED") {
                return area.isDeleted() ? "T" : "F";
            }
            // Cursor state, read off the area like DELETED (2026-12-09).
            if (up == "EOF")   return area.eof()   ? "T" : "F";
            if (up == "BOF")   return area.bof()   ? "T" : "F";
            if (up == "FOUND") return area.found() ? "T" : "F";
            if (up == "RECNO") {
                return std::to_string(area.recno64());
            }
            // Special symbol: RECCOUNT -- the DBF header's stored record count
            // (bytes 4-7, HeaderRec::num_of_recs), reached via recCount64().
            // Owner correction 2026-08-12: a DBF record count is a FACT IN THE
            // HEADER, not something a loop derives, so a spec asserting "all N
            // made the trip" by probing record N's value was working around a
            // missing accessor rather than around an absent fact. 64-bit
            // accessor deliberately: recCount() returns -1 past INT32_MAX.
            if (up == "RECCOUNT") {
                return std::to_string(area.recCount64());
            }
        }

        int idx = field_index_ci_cached(area, name, *idx_cache);
        if (idx <= 0) throw std::runtime_error("unknown field '" + std::string(name) + "'");
        return get_logical_field_text(area, idx);
    };

    // Numeric accessor: typed coercion by DBF field type (and DELETED -> 1/0)
    rv.get_field_num = [&area, idx_cache](std::string_view name)->std::optional<double> {
        // Special symbol: DELETED
        {
            std::string up;
            up.reserve(name.size());
            for (char c: name) up.push_back((char)std::toupper((unsigned char)c));
            if (up == "DELETED") {
                return area.isDeleted() ? 1.0 : 0.0;
            }
            if (up == "EOF")   return area.eof()   ? 1.0 : 0.0;
            if (up == "BOF")   return area.bof()   ? 1.0 : 0.0;
            if (up == "FOUND") return area.found() ? 1.0 : 0.0;
            if (up == "RECNO") {
                return static_cast<double>(area.recno64());
            }
            if (up == "RECCOUNT") {
                return static_cast<double>(area.recCount64());
            }
        }

        int idx = field_index_ci_cached(area, name, *idx_cache);
        if (idx <= 0) return std::nullopt;

        const auto& f = area.fields()[(size_t)(idx - 1)];
        const char ftype = (char)std::toupper((unsigned char)f.type);
        const int  flen  = (int)f.length;
        const int  fdec  = (int)f.decimals;
        const std::string raw = get_logical_field_text(area, idx);

        if (ftype == 'N') {
            if (auto canon = normalize_for_compare('N', flen, fdec, raw)) {
                try { return std::stod(*canon); } catch (...) { return std::nullopt; }
            }
            return std::nullopt;
        }
        if (ftype == 'D') {
            if (auto canon = normalize_for_compare('D', flen, fdec, raw)) {
                try { return std::stod(*canon); } catch (...) { return std::nullopt; }
            }
            return std::nullopt;
        }
        if (ftype == 'L') {
            return logical_number(area, idx, raw);
        }

        if (is_stored_number(ftype)) return dottalk::expr::to_number(raw);

        // Character/Memo: try numeric normalization as a soft fallback
        if (auto canon = normalize_for_compare('N', flen, fdec, raw)) {
            try { return std::stod(*canon); } catch (...) { /* fall through */ }
        }
        return std::nullopt;
    };

    rv.get_field_type = [&area, idx_cache](std::string_view name)->std::optional<char> {
        std::string key;
        for (char c : name) key.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
        if (key == "DELETED" || key == "EOF" || key == "BOF" || key == "FOUND") return 'L';
        if (key == "RECNO" || key == "RECCOUNT") return 'N';
        const int idx = field_index_ci_cached(area, name, *idx_cache);
        if (idx <= 0) return std::nullopt;
        return area.fields()[static_cast<std::size_t>(idx - 1)].type;
    };

    // ISNULL(). nullopt ONLY for a field that does not exist -- the call site
    // turns that into an error, matching an unknown field anywhere else.
    // fieldIsNullFromBuffer() already fails closed for a table with no bitmap
    // and for a field with no null bit, both of which answer false because that
    // is TRUE: a field that cannot be null is not null.
    rv.get_field_is_null = [&area, idx_cache](std::string_view name)->std::optional<bool> {
        const int idx = field_index_ci_cached(area, name, *idx_cache);
        if (idx <= 0) return std::nullopt;
        return area.fieldIsNullFromBuffer(idx);
    };

    return rv;
}

// Selective-decode record view (scan-evaluator lane M2). Identical accessor
// semantics to make_record_view(), but every field value is decoded on demand
// straight from the current record buffer (decodeFieldFromBuffer / the N/F
// numeric fast path) rather than from the eager per-field _fd cache. Intended
// for scans driven by readCurrentRaw(): only the fields the predicate reads are
// decoded, and N/F numerics decode with no heap allocation.
static RecordView make_record_view_raw_plain(xbase::DbArea& area) {
    RecordView rv;

    auto idx_cache = std::make_shared<std::unordered_map<std::string, int>>();

    rv.get_field_str = [&area, idx_cache](std::string_view name)->std::string {
        {
            std::string up;
            up.reserve(name.size());
            for (char c: name) up.push_back((char)std::toupper((unsigned char)c));
            if (up == "DELETED") {
                return area.isDeleted() ? "T" : "F";
            }
            // Cursor state, read off the area like DELETED (2026-12-09).
            if (up == "EOF")   return area.eof()   ? "T" : "F";
            if (up == "BOF")   return area.bof()   ? "T" : "F";
            if (up == "FOUND") return area.found() ? "T" : "F";
            if (up == "RECNO") {
                return std::to_string(area.recno64());
            }
            // Special symbol: RECCOUNT -- the DBF header's stored record count
            // (bytes 4-7, HeaderRec::num_of_recs), reached via recCount64().
            // Owner correction 2026-08-12: a DBF record count is a FACT IN THE
            // HEADER, not something a loop derives, so a spec asserting "all N
            // made the trip" by probing record N's value was working around a
            // missing accessor rather than around an absent fact. 64-bit
            // accessor deliberately: recCount() returns -1 past INT32_MAX.
            if (up == "RECCOUNT") {
                return std::to_string(area.recCount64());
            }
        }

        int idx = field_index_ci_cached(area, name, *idx_cache);
        if (idx <= 0) throw std::runtime_error("unknown field '" + std::string(name) + "'");
        return get_logical_field_text_raw(area, idx);
    };

    rv.get_field_num = [&area, idx_cache](std::string_view name)->std::optional<double> {
        {
            std::string up;
            up.reserve(name.size());
            for (char c: name) up.push_back((char)std::toupper((unsigned char)c));
            if (up == "DELETED") {
                return area.isDeleted() ? 1.0 : 0.0;
            }
            if (up == "EOF")   return area.eof()   ? 1.0 : 0.0;
            if (up == "BOF")   return area.bof()   ? 1.0 : 0.0;
            if (up == "FOUND") return area.found() ? 1.0 : 0.0;
            if (up == "RECNO") {
                return static_cast<double>(area.recno64());
            }
            if (up == "RECCOUNT") {
                return static_cast<double>(area.recCount64());
            }
        }

        int idx = field_index_ci_cached(area, name, *idx_cache);
        if (idx <= 0) return std::nullopt;

        // Fast path: N/F fields decode straight from the buffer with no alloc.
        double fast = 0.0;
        if (area.fieldNumFromBuffer(idx, fast)) return fast;

        // Fallback path mirrors make_record_view()'s numeric coercion exactly,
        // but sources the field text from the buffer (one field, not all).
        const auto& f = area.fields()[(size_t)(idx - 1)];
        const char ftype = (char)std::toupper((unsigned char)f.type);
        const int  flen  = (int)f.length;
        const int  fdec  = (int)f.decimals;
        const std::string raw = get_logical_field_text_raw(area, idx);

        if (ftype == 'N') {
            if (auto canon = normalize_for_compare('N', flen, fdec, raw)) {
                try { return std::stod(*canon); } catch (...) { return std::nullopt; }
            }
            return std::nullopt;
        }
        if (ftype == 'D') {
            if (auto canon = normalize_for_compare('D', flen, fdec, raw)) {
                try { return std::stod(*canon); } catch (...) { return std::nullopt; }
            }
            return std::nullopt;
        }
        if (ftype == 'L') {
            return logical_number(area, idx, raw);
        }

        if (is_stored_number(ftype)) return dottalk::expr::to_number(raw);

        if (auto canon = normalize_for_compare('N', flen, fdec, raw)) {
            try { return std::stod(*canon); } catch (...) { /* fall through */ }
        }
        return std::nullopt;
    };

    rv.get_field_type = [&area, idx_cache](std::string_view name)->std::optional<char> {
        std::string key;
        for (char c : name) key.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
        if (key == "DELETED" || key == "EOF" || key == "BOF" || key == "FOUND") return 'L';
        if (key == "RECNO" || key == "RECCOUNT") return 'N';
        const int idx = field_index_ci_cached(area, name, *idx_cache);
        if (idx <= 0) return std::nullopt;
        return area.fields()[static_cast<std::size_t>(idx - 1)].type;
    };

    // ISNULL(). nullopt ONLY for a field that does not exist -- the call site
    // turns that into an error, matching an unknown field anywhere else.
    // fieldIsNullFromBuffer() already fails closed for a table with no bitmap
    // and for a field with no null bit, both of which answer false because that
    // is TRUE: a field that cannot be null is not null.
    rv.get_field_is_null = [&area, idx_cache](std::string_view name)->std::optional<bool> {
        const int idx = field_index_ci_cached(area, name, *idx_cache);
        if (idx <= 0) return std::nullopt;
        return area.fieldIsNullFromBuffer(idx);
    };

    return rv;
}

bool conditions_carry_null() {
    static const bool on = [] {
        const char* v = std::getenv("DOTTALK_FOR_NULL");
        return !(v && v[0] == '0' && v[1] == '\0');
    }();
    return on;
}

RecordView make_record_view(xbase::DbArea& area, bool sql_null) {
    RecordView rv = make_record_view_plain(area);
    if (sql_null) carry_sql_null(rv, area);
    return rv;
}

RecordView make_record_view_raw(xbase::DbArea& area, bool sql_null) {
    RecordView rv = make_record_view_raw_plain(area);
    if (sql_null) carry_sql_null(rv, area);
    return rv;
}

}}} // namespace dottalk::expr::glue
