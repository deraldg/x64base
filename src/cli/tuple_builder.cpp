// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: tuple row building for SQLSEL and ODBC results, incl. stored captions as labels
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/tuple_builder.cpp
#include "tuple_builder.hpp"

#include <algorithm>
#include <deque>
#include <map>
#include <mutex>
#include <cctype>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

#include "cli/table_state.hpp"
#include "cli/memo_display.hpp"
#include "set_relations.hpp"
#include "workareas.hpp"
#include "xbase.hpp"
#include "xbase_field_getters.hpp"

namespace {

std::string trim(std::string s) {
    auto issp = [](unsigned char c) { return std::isspace(c) != 0; };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), [&](unsigned char c) { return !issp(c); }));
    s.erase(std::find_if(s.rbegin(), s.rend(), [&](unsigned char c) { return !issp(c); }).base(), s.end());
    return s;
}

std::string up(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

void strip_inline_comment(std::string& s) {
    auto cut_at = [&](std::size_t pos) {
        if (pos != std::string::npos) s.erase(pos);
    };

    std::size_t p = s.find("&&");
    if (p != std::string::npos) { cut_at(p); return; }

    p = s.find("//");
    if (p != std::string::npos) { cut_at(p); return; }

    p = s.find(" (");
    if (p != std::string::npos) { cut_at(p); return; }

    p = s.find(" ;");
    if (p != std::string::npos) { cut_at(p); return; }
}

bool area_is_open(const xbase::DbArea* a) {
    if (!a) return false;
    try { return a->isOpen(); } catch (...) { return false; }
}

#ifndef SQLSEL_CORE_ONLY
const xbase::DbArea* resolve_area(std::size_t slot) {
    if (slot >= workareas::count()) return nullptr;
    return workareas::db(slot);
}
#endif


#ifndef SQLSEL_CORE_ONLY
int current_slot() {
    return static_cast<int>(workareas::current_slot());
}
#endif


std::string basename_upper(std::string path) {
    std::replace(path.begin(), path.end(), '\\', '/');
    const auto slash = path.find_last_of('/');
    if (slash != std::string::npos) path.erase(0, slash + 1);
    const auto dot = path.find_last_of('.');
    if (dot != std::string::npos) path.erase(dot);
    return up(path);
}

#ifndef SQLSEL_CORE_ONLY
std::string area_display_name_upper(int slot) {
    const xbase::DbArea* A = resolve_area(static_cast<std::size_t>(slot));
    if (!area_is_open(A)) return "";
    try { return basename_upper(A->name()); } catch (...) { return ""; }
}
#endif


// AIF-169 P3a. A STORED null -- the field's VFP `_NullFlags` bit or x64
// trailing-bitmap bit -- reaches SQLSEL as SQL NULL (TupleCellKind::Null), not
// as the blank its value bytes hold. Read from the record buffer, the same
// source every builder below decodes the value from. A field that cannot be
// null answers false, which is the true answer.
bool stored_null_at(const xbase::DbArea& ar, int field1) noexcept {
    if (field1 <= 0) return false;
    try { return ar.fieldIsNullable(field1) && ar.fieldIsNullFromBuffer(field1); }
    catch (...) { return false; }
}

// If TABLE buffering is enabled for an area, return the highest-priority buffered value for (recno, field1).
// out_null (AIF-169 P3b): set when the winning buffered write is a staged NULL.
#ifndef SQLSEL_CORE_ONLY
bool get_buffer_override(int area0, dottalk::RecordNo recno, int field1, std::string& out_val,
                         bool* out_null = nullptr) {
    if (!dottalk::table::in_range(area0)) return false;
    if (!dottalk::table::is_enabled(area0)) return false;

    const auto& tb = dottalk::table::get_tb_const(area0);
    if (tb.empty()) return false;

    const auto range = tb.changes.equal_range(recno);
    if (range.first == range.second) return false;

    bool found = false;
    std::uint64_t best_prio = 0;
    std::string best;
    bool best_null = false;

    for (auto it = range.first; it != range.second; ++it) {
        const auto& ce = it->second;
        const auto nv = ce.new_values.find(field1);
        if (nv == ce.new_values.end()) continue;

        if (!found || ce.priority >= best_prio) {
            found = true;
            best_prio = ce.priority;
            best = nv->second;
            best_null = ce.is_null(field1);
        }
    }

    if (!found) return false;
    out_val = best;
    if (out_null) *out_null = best_null;
    return true;
}
#endif


struct NameResolve {
    int slot = -1;
    bool ambiguous = false;
    std::vector<int> matches;
};

#ifndef SQLSEL_CORE_ONLY
NameResolve resolve_slot_by_area_name_all(const std::string& areaNameUpper) {
    NameResolve r;
    const std::size_t n = workareas::count();

    for (std::size_t i = 0; i < n; ++i) {
        const xbase::DbArea* A = resolve_area(i);
        if (!area_is_open(A)) continue;

        bool matched = false;

        // optional alias source
        try {
            const std::string alias = up(std::string(workareas::name(i)));
            if (!alias.empty() && alias == areaNameUpper) matched = true;
        } catch (...) {}

        if (!matched) {
            try {
                const std::string base = basename_upper(A->name());
                if (!base.empty() && base == areaNameUpper) matched = true;
            } catch (...) {}
        }

        if (matched) r.matches.push_back(static_cast<int>(i));
    }

    if (r.matches.size() == 1) {
        r.slot = r.matches[0];
    } else if (!r.matches.empty()) {
        r.ambiguous = true;
    }

    return r;
}
#endif


struct FieldRef {
    int area_slot = -1;     // -1 => current slot
    std::string field;      // FIELD or "*"
};

struct ParseResult {
    bool ok = true;
    std::string error;
    std::vector<FieldRef> refs;
};

// Tokens: "*", "FIELD", "#n.FIELD|*", "AREA.FIELD|*"
ParseResult parse_tokens(const std::vector<std::string>& toks) {
    ParseResult pr;

    for (auto tok : toks) {
        strip_inline_comment(tok);
        tok = trim(tok);
        if (tok.empty()) continue;

        if (!tok.empty() && tok[0] == '#') {
            std::size_t i = 1;
            while (i < tok.size() && std::isdigit(static_cast<unsigned char>(tok[i])) != 0) ++i;

            int slot = -1;
            try { slot = std::stoi(tok.substr(1, i - 1)); } catch (...) { slot = -1; }

            if (i < tok.size() && tok[i] == '.') ++i;
            std::string rest = trim((i <= tok.size()) ? tok.substr(i) : std::string{});
            if (rest.empty()) rest = "*";

            pr.refs.push_back(FieldRef{slot, rest});
            continue;
        }

#ifndef SQLSEL_CORE_ONLY
        const std::size_t dot = tok.find('.');
        if (dot != std::string::npos) {
            const std::string area = trim(tok.substr(0, dot));
            std::string field = trim(tok.substr(dot + 1));
            if (field.empty()) field = "*";

            const NameResolve nr = resolve_slot_by_area_name_all(up(area));
            if (nr.ambiguous) {
                std::ostringstream oss;
                oss << "ERROR: TUPLE area name '" << area << "' is ambiguous; matching slots: ";
                for (std::size_t k = 0; k < nr.matches.size(); ++k) {
                    if (k) oss << ", ";
                    oss << nr.matches[k];
                }
                oss << ". Use #<slot>.";
                pr.ok = false;
                pr.error = oss.str();
                return pr;
            }

            if (nr.slot >= 0) {
                pr.refs.push_back(FieldRef{nr.slot, field});
                continue;
            }

            // Unknown name -> keep literal token; will resolve to empty value later.
            pr.refs.push_back(FieldRef{-1, tok});
            continue;
        }
#endif

        pr.refs.push_back(FieldRef{-1, tok}); // FIELD or "*"
    }

    return pr;
}

#ifndef SQLSEL_CORE_ONLY
std::vector<std::pair<int, std::string>> expand(const FieldRef& r) {
    std::vector<std::pair<int, std::string>> out;

    const int slot = (r.area_slot >= 0) ? r.area_slot : current_slot();
    const xbase::DbArea* A = resolve_area(static_cast<std::size_t>(slot));

    if (r.field == "*") {
        if (!area_is_open(A)) return out;
        try {
            for (const auto& fd : A->fields()) out.emplace_back(slot, fd.name);
        } catch (...) {}
        return out;
    }

    out.emplace_back(slot, r.field);
    return out;
}
#endif


// This is the SOURCE of every TupleFragment::recno, and it read recno() -- the
// 32-bit adapter that signals -1 past INT32_MAX. Widening TupleFragment::recno to
// an unsigned RecordNo without widening this turned that visible -1 into
// 18446744073709551615: a signal became a plausible-looking record number, which is
// precisely the failure mode xbase.hpp chose -1 to avoid. Widen the producer or do
// not widen the field.
dottalk::RecordNo safe_recno(const xbase::DbArea* A) {
    if (!A) return 0;
    try { return A->recno64(); } catch (...) { return 0; }
}

int resolve_field1(const xbase::DbArea* ar, const std::string& canonicalField) {
    if (!area_is_open(ar)) return 0;

    try {
        const int idx0 = xfg::resolve_field_index_std(*ar, canonicalField);
        if (idx0 >= 0) return idx0 + 1; // 1-based field #
    } catch (...) {}

    return 0;
}

} // namespace

namespace dottalk {

// AIF-201 U5b: column origins, interned so a TupleColumn carries one int.
// std::deque keeps element addresses stable as it grows, so column_source()
// can hand out a pointer without holding the lock.
namespace {
std::mutex g_column_source_mutex;
std::deque<ColumnSource> g_column_sources;                 // id N at [N-1]
std::map<std::pair<std::string, std::string>, int> g_column_source_ids;
}

int intern_column_source(const std::string& path, const std::string& field) {
    if (path.empty() || field.empty()) return 0;
    std::lock_guard<std::mutex> lock(g_column_source_mutex);
    auto key = std::make_pair(path, field);
    if (auto it = g_column_source_ids.find(key); it != g_column_source_ids.end()) return it->second;
    g_column_sources.push_back(ColumnSource{path, field});
    const int id = static_cast<int>(g_column_sources.size());
    g_column_source_ids.emplace(std::move(key), id);
    return id;
}

const ColumnSource* column_source(int id) {
    if (id <= 0) return nullptr;
    std::lock_guard<std::mutex> lock(g_column_source_mutex);
    if (static_cast<std::size_t>(id) > g_column_sources.size()) return nullptr;
    return &g_column_sources[static_cast<std::size_t>(id - 1)];
}

#ifndef SQLSEL_CORE_ONLY
TupleBuildResult build_tuple_default(const TupleBuildOptions& opt) {
    return build_tuple_from_spec("*", opt);
}
#endif


#ifndef SQLSEL_CORE_ONLY
TupleBuildResult build_tuple_from_spec(const std::string& spec_in, const TupleBuildOptions& opt) {
    TupleBuildResult res;

    if (opt.refresh_relations) {
        relations_api::refresh_for_current_parent();
    }

    std::string spec = trim(spec_in);
    if (spec.empty()) spec = "*";

    // tokenize by comma
    std::vector<std::string> toks;
    {
        std::stringstream ss(spec);
        std::string tok;
        while (std::getline(ss, tok, ',')) toks.push_back(tok);
    }

    const auto pr = parse_tokens(toks);
    if (!pr.ok) {
        res.ok = false;
        res.error = pr.error;
        return res;
    }

    std::vector<std::pair<int, std::string>> items;
    for (const auto& r : pr.refs) {
        auto v = expand(r);
        items.insert(items.end(), v.begin(), v.end());
    }

    if (items.empty()) {
        res.ok = true;
        res.row = TupleRow{};
        return res;
    }

    TupleRow row;
    row.columns.reserve(items.size());
    row.values.reserve(items.size());
    row.cell_kinds.reserve(items.size());

    std::unordered_set<int> touched_slots;

    for (const auto& item : items) {
        const int slot = item.first;
        const std::string fieldName = item.second;

        const xbase::DbArea* ar = resolve_area(static_cast<std::size_t>(slot));
        std::string canonicalField = fieldName;

        // Resolve canonical case / authoritative display name by schema or x64 fallback alias.
        if (area_is_open(ar)) {
            try {
                const auto& fs = ar->fields();
                const int idx0 = xfg::resolve_field_index_std(*ar, fieldName);
                if (idx0 >= 0 && idx0 < static_cast<int>(fs.size())) {
                    canonicalField = fs[static_cast<std::size_t>(idx0)].name;
                }
            } catch (...) {}
        }

        // Column label
        std::string colName = canonicalField;
        if (opt.header_area_prefix) {
            const std::string areaName = area_display_name_upper(slot);
            if (!areaName.empty()) colName = areaName + "." + canonicalField;
        }

        // Base value from DBF
        std::string val;
        const bool have_area = area_is_open(ar);
        int field1 = 0;

        if (have_area) {
            try {
                bool matched = false;
                const auto& fs = ar->fields();
                const int idx0 = xfg::resolve_field_index_std(*ar, canonicalField);

                if (idx0 >= 0 && idx0 < static_cast<int>(fs.size())) {
                    const auto& fd = fs[static_cast<std::size_t>(idx0)];
                    field1 = idx0 + 1; // 1-based
                    val = xfg::getFieldAsString(*const_cast<xbase::DbArea*>(ar), fd.name);
                    matched = true;
                }

                if (!matched) {
                    if (opt.strict_fields) {
                        res.ok = false;
                        std::ostringstream oss;
                        oss << "ERROR: field '" << fieldName << "' not found in area slot " << slot << ".";
                        res.error = oss.str();
                        return res;
                    }

                    field1 = resolve_field1(ar, canonicalField);
                    val = xfg::getFieldAsString(*const_cast<xbase::DbArea*>(ar), canonicalField);
                }
            } catch (...) {
                val.clear();
                field1 = 0;
            }
        } else if (opt.strict_fields) {
            res.ok = false;
            std::ostringstream oss;
            oss << "ERROR: area slot " << slot << " is not open.";
            res.error = oss.str();
            return res;
        }

        // Overlay TABLE-buffered edits only for preview-oriented callers.
        // A buffered override decides the cell: a buffered value wins over a
        // stored null bit (P3a), a buffered NULL makes the cell NULL (P3b).
        bool buffer_overrode = false;
        bool buffer_null = false;   // AIF-169 P3b: the override is a staged NULL
        if (opt.overlay_table_buffer && have_area) {
            const int area0 = slot;
            const dottalk::RecordNo recno = safe_recno(ar);

            std::string ov;
            if (field1 > 0 && get_buffer_override(area0, recno, field1, ov, &buffer_null)) {
                val = ov;
                buffer_overrode = true;
            }
        }

        // Resolve x64 memo object-id strings to display text.
        if (have_area && field1 > 0) {
            try {
                std::string bytes;
                if (opt.blob_bytes &&
                    cli_memo::x64_blob_bytes(*const_cast<xbase::DbArea*>(ar), field1, val, bytes))
                    val = std::move(bytes);   // DQ-0084 B2b: the value; display marks it later
                else
                    val = cli_memo::resolve_display_value(*const_cast<xbase::DbArea*>(ar), field1, val);
            } catch (...) {
                // Leave raw value unchanged on lookup failure.
            }
        }

        TupleColumn col{colName, slot, canonicalField};
        // AIF-074 P1.2 (R16a): carry the engine FieldDef type surface.
        if (have_area && field1 > 0) {
            try {
                const auto& fd = ar->fields().at(static_cast<std::size_t>(field1 - 1));
                col.ftype = fd.type;
                col.flen  = static_cast<int>(fd.length);
                col.fdec  = static_cast<int>(fd.decimals);
                col.nullable = ar->fieldIsNullable(field1);   // AIF-169 item 4
                col.source = intern_column_source(ar->filename(), fd.name);   // as in the plan path (DQ-0243)
            } catch (...) {}
        }
        const bool stored_null =
            have_area && (buffer_overrode ? buffer_null : stored_null_at(*ar, field1));   // AIF-169 P3a
        row.columns.push_back(col);
        row.values.push_back(stored_null ? std::string() : val);
        row.cell_kinds.push_back(stored_null ? TupleCellKind::Null : TupleCellKind::Present);

        if (have_area) touched_slots.insert(slot);
    }

    // Fragments: DBF-level provenance
    for (int slot : touched_slots) {
        const xbase::DbArea* ar = resolve_area(static_cast<std::size_t>(slot));
        if (!area_is_open(ar)) continue;

        TupleFragment f;
        f.area_slot = slot;
        f.recno = safe_recno(ar);
        f.kind = TupleSourceKind::DBF;
        try { f.deleted = ar->isDeleted(); } catch (...) { f.deleted = false; }

        try {
            f.note = "DBF:" + basename_upper(ar->name());
        } catch (...) {
            f.note = "DBF";
        }

        row.fragments.push_back(std::move(f));
    }

    res.ok = true;
    res.row = std::move(row);
    return res;
}
#endif


// PERF-1b (AIF-168): the constant half of build_tuple_from_spec, run once.
// The body deliberately MIRRORS build_tuple_from_spec's resolution and error
// texts line for line (kept duplicated rather than refactored so the proven
// per-row path above is untouched); the per-row half lives in
// build_tuple_from_plan below.
TupleBuildPlan compile_tuple_plan(const std::string& spec_in, const TupleBuildOptions& opt, xbase::DbArea* explicit_area) {
    TupleBuildPlan plan;
    plan.opt = opt;

    std::string spec = trim(spec_in);
    if (spec.empty()) spec = "*";

    std::vector<std::string> toks;
    {
        std::stringstream ss(spec);
        std::string tok;
        while (std::getline(ss, tok, ',')) toks.push_back(tok);
    }

    // Explicit plans accept only local #0 fields; never consult shell aliases.
    if (explicit_area) for (const auto& tok : toks) {
        if (trim(tok).rfind("#0.", 0) != 0) {
            plan.error = "Explicit tuple plan requires local #0 fields";
            return plan;
        }
    }
    const auto pr = parse_tokens(toks);
    if (!pr.ok) {
        plan.ok = false;
        plan.error = pr.error;
        return plan;
    }

    std::vector<std::pair<int, std::string>> items;
    for (const auto& r : pr.refs) {
        std::vector<std::pair<int, std::string>> v;
#ifndef SQLSEL_CORE_ONLY
        if (!explicit_area) v = expand(r);
        else
#endif
        if (r.field == "*") {
            for (const auto& field : explicit_area->fields()) v.emplace_back(0, field.name);
        } else v.emplace_back(0, r.field);
        items.insert(items.end(), v.begin(), v.end());
    }

    if (items.empty()) {
        plan.ok = true;   // empty plan builds an empty row, like the spec path
        return plan;
    }

    plan.items.reserve(items.size());
    plan.prototype.columns.reserve(items.size());
    plan.prototype.cell_kinds.reserve(items.size());

    std::vector<int> touched_order;   // first-touch order, deduplicated

    for (const auto& item : items) {
        const int slot = item.first;
        const std::string fieldName = item.second;

        const xbase::DbArea* ar = explicit_area;
#ifndef SQLSEL_CORE_ONLY
        if (!ar) ar = resolve_area(static_cast<std::size_t>(slot));
#endif
        std::string canonicalField = fieldName;
        const bool have_area = area_is_open(ar);
        int field1 = 0;
        bool resolve_threw = false;   // spec path: an exception here bypasses
                                      // strict_fields and yields an empty cell

        if (have_area) {
            try {
                const auto& fs = ar->fields();
                const int idx0 = xfg::resolve_field_index_std(*ar, fieldName);
                if (idx0 >= 0 && idx0 < static_cast<int>(fs.size())) {
                    canonicalField = fs[static_cast<std::size_t>(idx0)].name;
                    field1 = idx0 + 1;
                }
            } catch (...) { field1 = 0; resolve_threw = true; }

            if (field1 == 0 && !resolve_threw) {
                if (opt.strict_fields) {
                    plan.ok = false;
                    std::ostringstream oss;
                    oss << "ERROR: field '" << fieldName << "' not found in area slot " << slot << ".";
                    plan.error = oss.str();
                    return plan;
                }
                field1 = resolve_field1(ar, canonicalField);
            }
        } else if (opt.strict_fields) {
            plan.ok = false;
            std::ostringstream oss;
            oss << "ERROR: area slot " << slot << " is not open.";
            plan.error = oss.str();
            return plan;
        }

        std::string colName = canonicalField;
        if (opt.header_area_prefix) {
            std::string areaName = explicit_area ? basename_upper(explicit_area->name()) : std::string();
#ifndef SQLSEL_CORE_ONLY
            if (!explicit_area) areaName = area_display_name_upper(slot);
#endif
            if (!areaName.empty()) colName = areaName + "." + canonicalField;
        }

        TupleColumn col{colName, slot, canonicalField};
        if (have_area && field1 > 0) {
            try {
                const auto& fd = ar->fields().at(static_cast<std::size_t>(field1 - 1));
                col.ftype = fd.type;
                col.flen  = static_cast<int>(fd.length);
                col.fdec  = static_cast<int>(fd.decimals);
                col.nullable = ar->fieldIsNullable(field1);   // AIF-169 item 4
                col.source = intern_column_source(ar->filename(), fd.name);   // U5b, once per plan
            } catch (...) {}
        }
        plan.prototype.columns.push_back(std::move(col));
        plan.prototype.cell_kinds.push_back(TupleCellKind::Present);

        TupleBuildPlan::Item pi;
        pi.slot = slot;
        pi.field1 = (have_area && !resolve_threw) ? field1 : 0;
        // A threw column stays permanently empty on the spec path; an empty
        // lookup name makes build_tuple_from_plan reproduce that exactly.
        pi.canonical = resolve_threw ? std::string{} : canonicalField;
        plan.items.push_back(std::move(pi));

        if (have_area &&
            std::find(touched_order.begin(), touched_order.end(), slot) == touched_order.end()) {
            touched_order.push_back(slot);
        }
    }

    for (int slot : touched_order) {
        const xbase::DbArea* ar = explicit_area;
#ifndef SQLSEL_CORE_ONLY
        if (!ar) ar = resolve_area(static_cast<std::size_t>(slot));
#endif
        if (!area_is_open(ar)) continue;
        TupleBuildPlan::FragmentSeed seed;
        seed.slot = slot;
        try { seed.note = "DBF:" + basename_upper(ar->name()); }
        catch (...) { seed.note = "DBF"; }
        plan.fragment_seeds.push_back(std::move(seed));
    }

    plan.ok = true;
    return plan;
}

#ifndef SQLSEL_CORE_ONLY
TupleBuildPlan compile_tuple_plan(const std::string& spec, const TupleBuildOptions& opt) {
    return compile_tuple_plan(spec, opt, nullptr);
}
#endif


#ifndef SQLSEL_CORE_ONLY
TupleBuildResult build_tuple_from_plan(const TupleBuildPlan& plan) {
    TupleBuildResult res;
    if (!plan.ok) {
        res.ok = false;
        res.error = plan.error;
        return res;
    }

    if (plan.opt.refresh_relations) {
        relations_api::refresh_for_current_parent();
    }

    TupleRow row;
    row.columns = plan.prototype.columns;       // SSO-cheap descriptor copies
    row.cell_kinds = plan.prototype.cell_kinds;
    row.values.reserve(plan.items.size());

    for (const auto& item : plan.items) {
        const xbase::DbArea* ar = resolve_area(static_cast<std::size_t>(item.slot));
        const bool have_area = area_is_open(ar);

        std::string val;
        int field1 = have_area ? item.field1 : 0;   // mirrors the spec path's
                                                    // catch(...) { field1 = 0; }
        if (have_area) {
            try {
                if (item.field1 > 0) {
                    // PERF-1c: decode straight from the record buffer -- the
                    // same codec loadFieldsFromBuffer uses, one field, one
                    // allocation, no _fd staging copy. Identical bytes to
                    // rtrim(get(idx0+1)). Valid after readCurrent OR
                    // readCurrentRaw/gotoRec64Raw.
                    val = xfg::rtrim_copy(ar->decodeFieldFromBuffer(item.field1));
                } else if (!item.canonical.empty()) {
                    val = xfg::getFieldAsString(
                        *const_cast<xbase::DbArea*>(ar), item.canonical);
                }
            } catch (...) {
                val.clear();
                field1 = 0;
            }
        }

        bool buffer_overrode = false;
        bool buffer_null = false;   // AIF-169 P3b: the override is a staged NULL
        if (plan.opt.overlay_table_buffer && have_area && field1 > 0) {
            std::string ov;
            if (get_buffer_override(item.slot, safe_recno(ar), field1, ov, &buffer_null)) {
                val = ov;
                buffer_overrode = true;
            }
        }

        if (have_area && field1 > 0) {
            try {
                std::string bytes;
                if (plan.opt.blob_bytes &&
                    cli_memo::x64_blob_bytes(*const_cast<xbase::DbArea*>(ar), field1, val, bytes))
                    val = std::move(bytes);   // DQ-0084 B2b
                else
                    val = cli_memo::resolve_display_value(
                        *const_cast<xbase::DbArea*>(ar), field1, val);
            } catch (...) {
                // Leave raw value unchanged on lookup failure.
            }
        }

        // AIF-169 P3a: the stored null bit, exactly as the spec path.
        if (have_area && (buffer_overrode ? buffer_null : stored_null_at(*ar, field1)) &&
            row.values.size() < row.cell_kinds.size()) {
            row.cell_kinds[row.values.size()] = TupleCellKind::Null;
            val.clear();
        }
        row.values.push_back(std::move(val));
    }

    for (const auto& seed : plan.fragment_seeds) {
        const xbase::DbArea* ar = resolve_area(static_cast<std::size_t>(seed.slot));
        if (!area_is_open(ar)) continue;
        TupleFragment f;
        f.area_slot = seed.slot;
        f.recno = safe_recno(ar);
        f.kind = TupleSourceKind::DBF;
        try { f.deleted = ar->isDeleted(); } catch (...) { f.deleted = false; }
        f.note = seed.note;
        row.fragments.push_back(std::move(f));
    }

    res.ok = true;
    res.row = std::move(row);
    return res;
}
#endif


TupleBuildResult build_tuple_for_area(const TupleBuildPlan& plan, xbase::DbArea& area) {
    TupleBuildResult res;
    if (!plan.ok) {
        res.ok = false;
        res.error = plan.error;
        return res;
    }
    // NO refresh_relations, NO workareas access, NO overlay, NO memo resolve:
    // this is the R21 worker path. The caller guarantees the plan is
    // single-source and memo-free (the parallel scan declines otherwise).

    TupleRow row;
    row.columns = plan.prototype.columns;
    row.cell_kinds = plan.prototype.cell_kinds;
    row.values.reserve(plan.items.size());

    for (const auto& item : plan.items) {
        std::string val;
        if (item.field1 > 0) {
            // PERF-1c: buffer decode, no _fd staging. Valid after readCurrent
            // OR readCurrentRaw/gotoRec64Raw -- the worker path uses the raw
            // navigation and never pays the eager all-fields decode at all.
            try { val = xfg::rtrim_copy(area.decodeFieldFromBuffer(item.field1)); }
            catch (...) { val.clear(); }
        } else if (!item.canonical.empty()) {
            try { val = xfg::getFieldAsString(area, item.canonical); }
            catch (...) { val.clear(); }
        }
        // AIF-169 P3a: the stored null bit (R21 worker path, no overlay).
        if (stored_null_at(area, item.field1) && row.values.size() < row.cell_kinds.size()) {
            row.cell_kinds[row.values.size()] = TupleCellKind::Null;
            val.clear();
        }
        row.values.push_back(std::move(val));
    }

    for (const auto& seed : plan.fragment_seeds) {
        TupleFragment f;
        f.area_slot = seed.slot;                       // provenance label only
        try { f.recno = area.recno64(); } catch (...) { f.recno = 0; }
        f.kind = TupleSourceKind::DBF;
        try { f.deleted = area.isDeleted(); } catch (...) { f.deleted = false; }
        f.note = seed.note;
        row.fragments.push_back(std::move(f));
    }

    res.ok = true;
    res.row = std::move(row);
    return res;
}

// PERF-4 (AIF-168): the per-row halves of the two builders above, applied to
// an EXISTING row. Each body mirrors its builder's value/fragment code line
// for line (kept duplicated rather than refactored, the compile_tuple_plan
// precedent: the proven fresh-build paths stay untouched). What is deliberately
// NOT redone per row: the prototype columns copy, the cell_kinds copy, the
// vector constructions, and the fragment note -- the plan guarantees they are
// row-invariant.
#ifndef SQLSEL_CORE_ONLY
void refill_tuple_from_plan(const TupleBuildPlan& plan, TupleRow& row) {
    if (!plan.ok) return;

    if (plan.opt.refresh_relations) {
        relations_api::refresh_for_current_parent();
    }

    const std::size_t n = plan.items.size();
    for (std::size_t i = 0; i < n && i < row.values.size(); ++i) {
        const auto& item = plan.items[i];
        const xbase::DbArea* ar = resolve_area(static_cast<std::size_t>(item.slot));
        const bool have_area = area_is_open(ar);

        std::string& val = row.values[i];
        val.clear();
        int field1 = have_area ? item.field1 : 0;

        if (have_area) {
            try {
                if (item.field1 > 0) {
                    val = xfg::rtrim_copy(ar->decodeFieldFromBuffer(item.field1));
                } else if (!item.canonical.empty()) {
                    val = xfg::getFieldAsString(
                        *const_cast<xbase::DbArea*>(ar), item.canonical);
                }
            } catch (...) {
                val.clear();
                field1 = 0;
            }
        }

        bool buffer_overrode = false;
        bool buffer_null = false;   // AIF-169 P3b: the override is a staged NULL
        if (plan.opt.overlay_table_buffer && have_area && field1 > 0) {
            std::string ov;
            if (get_buffer_override(item.slot, safe_recno(ar), field1, ov, &buffer_null)) {
                val = ov;
                buffer_overrode = true;
            }
        }

        if (have_area && field1 > 0) {
            try {
                std::string bytes;
                if (plan.opt.blob_bytes &&
                    cli_memo::x64_blob_bytes(*const_cast<xbase::DbArea*>(ar), field1, val, bytes))
                    val = std::move(bytes);   // DQ-0084 B2b
                else
                    val = cli_memo::resolve_display_value(
                        *const_cast<xbase::DbArea*>(ar), field1, val);
            } catch (...) {
                // Leave raw value unchanged on lookup failure.
            }
        }

        // AIF-169 P3a. A refilled row REUSES the previous row's cell_kinds,
        // so the kind is set on EVERY row, not only when it turns Null --
        // otherwise one null would stick to every row after it.
        if (i < row.cell_kinds.size()) {
            const bool stored_null =
                have_area && (buffer_overrode ? buffer_null : stored_null_at(*ar, field1));
            row.cell_kinds[i] = stored_null ? TupleCellKind::Null : TupleCellKind::Present;
            if (stored_null) val.clear();
        }
    }

    std::size_t fi = 0;
    for (const auto& seed : plan.fragment_seeds) {
        const xbase::DbArea* ar = resolve_area(static_cast<std::size_t>(seed.slot));
        if (!area_is_open(ar)) continue;   // fresh build skips closed areas too
        if (fi >= row.fragments.size()) break;
        TupleFragment& f = row.fragments[fi++];
        f.recno = safe_recno(ar);
        try { f.deleted = ar->isDeleted(); } catch (...) { f.deleted = false; }
    }
}
#endif


void refill_tuple_for_area(const TupleBuildPlan& plan, xbase::DbArea& area, TupleRow& row) {
    if (!plan.ok) return;
    // R21 worker path: no workareas, no overlay, no memo resolve -- exactly
    // build_tuple_for_area's boundary.

    const std::size_t n = plan.items.size();
    for (std::size_t i = 0; i < n && i < row.values.size(); ++i) {
        const auto& item = plan.items[i];
        std::string& val = row.values[i];
        val.clear();
        if (item.field1 > 0) {
            try { val = xfg::rtrim_copy(area.decodeFieldFromBuffer(item.field1)); }
            catch (...) { val.clear(); }
        } else if (!item.canonical.empty()) {
            try { val = xfg::getFieldAsString(area, item.canonical); }
            catch (...) { val.clear(); }
        }
        // AIF-169 P3a: set on every row -- the refilled row reuses its kinds.
        if (i < row.cell_kinds.size()) {
            const bool stored_null = stored_null_at(area, item.field1);
            row.cell_kinds[i] = stored_null ? TupleCellKind::Null : TupleCellKind::Present;
            if (stored_null) val.clear();
        }
    }

    for (TupleFragment& f : row.fragments) {
        try { f.recno = area.recno64(); } catch (...) { f.recno = 0; }
        try { f.deleted = area.isDeleted(); } catch (...) { f.deleted = false; }
    }
}

} // namespace dottalk
