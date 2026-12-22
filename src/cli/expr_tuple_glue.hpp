// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: binds the expression engine to TupleRow; one text-equality rule for every SQLSEL plan
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once
// Bind the dottalk::expr AST engine to TupleRow for tuple-value FOR evaluation.
// Built-ins: RECNO(), DELETED(), best-effort EMPTY(<FIELD>).
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <cctype>
#include <algorithm>
#include <stdexcept>

#include "tuple_types.hpp"       // TupleRow, columns/values/fragments
#include "cli/expr/eval.hpp"         // dottalk::expr::to_number, iequals
#include "cli/expr/ast.hpp"          // dottalk::expr::RecordView

namespace dottalk::exprglue {

enum class Collation : uint8_t { CS = 0, CI = 1 };
inline Collation g_collation = Collation::CS;
inline void set_collation_ci(bool on) { g_collation = on ? Collation::CI : Collation::CS; }
inline bool is_ci() {
#ifdef SQLSEL_CORE_ONLY
    return false; // Native SELECT has an immutable comparison policy, no SET.
#else
    return g_collation == Collation::CI;
#endif
}
inline std::string norm_by_collation(std::string s) {
    if (!is_ci()) return s;
    for (auto& c : s) c = (char)std::toupper((unsigned char)c);
    return s;
}

inline std::string g_last_ambiguity;
inline bool g_has_ambiguity = false;
inline void note_ambiguity(const std::string& short_name_up) {
#ifdef SQLSEL_CORE_ONLY
    throw std::runtime_error("ambiguous column: " + short_name_up);
#else
    if (!g_has_ambiguity) { g_has_ambiguity = true; g_last_ambiguity = short_name_up; }
#endif
}
inline std::optional<std::string> pop_ambiguity_hint() {
    if (!g_has_ambiguity) return std::nullopt;
    g_has_ambiguity = false;
    return g_last_ambiguity;
}


struct CiIndex {
    std::unordered_map<std::string, size_t> by_up;
    std::unordered_map<std::string, size_t> by_short; // suffix map for short names
    static std::string up(std::string s) {
        for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return s;
    }
    static std::string short_name(const std::string& full) {
        auto pos = full.rfind('.');
        return (pos == std::string::npos) ? full : full.substr(pos + 1);
    }
    explicit CiIndex(const TupleRow& row) {
        for (size_t i = 0; i < row.columns.size(); ++i) {
            const auto& full = row.columns[i].name;
            const auto upfull = up(full);
            by_up.emplace(upfull, i);
            const auto sh = up(short_name(full));
            if (!by_short.count(sh)) by_short.emplace(sh, i);
            else by_short[sh] = static_cast<size_t>(-1);
        }
    }
    std::optional<size_t> find(std::string_view name) const {
        const std::string upname = up(std::string(name));
        auto it = by_up.find(upname);
        if (it != by_up.end()) return it->second;
        auto jt = by_short.find(upname);
        if (jt != by_short.end()) {
            if (jt->second != static_cast<size_t>(-1)) return jt->second;
            note_ambiguity(upname);
        }
        return std::nullopt;
    }
    // Comma-join hardening (2026-12-16 PT, Codex review CJ10): a bare name two
    // joined columns share is AMBIGUOUS, not unknown. find() answers nullopt for
    // both; the accessors below use this to say which, as the projection path
    // already does ("column 'X' is ambiguous; qualify it with a table alias").
    bool ambiguous(std::string_view name) const {
        const std::string upname = up(std::string(name));
        if (by_up.count(upname)) return false;
        auto jt = by_short.find(upname);
        return jt != by_short.end() && jt->second == static_cast<size_t>(-1);
    }
};

inline std::runtime_error unresolved_field_error(const CiIndex& idx, std::string_view name) {
    if (idx.ambiguous(name))
        return std::runtime_error("column '" + std::string(name) + "' is ambiguous; qualify it with a table alias");
    return std::runtime_error("unknown field '" + std::string(name) + "'");
}

inline std::optional<double> tuple_recno_number(const TupleRow& row) {
    if (row.fragments.empty()) return std::nullopt;
    return static_cast<double>(row.fragments.front().recno);
}

inline bool tuple_deleted(const TupleRow& row) {
    return !row.fragments.empty() && row.fragments.front().deleted;
}

inline std::string trim(std::string s) {
    auto issp = [](unsigned char c){ return c==' '||c=='\t'||c=='\r'||c=='\n'; };
    while (!s.empty() && issp((unsigned char)s.front())) s.erase(s.begin());
    while (!s.empty() && issp((unsigned char)s.back()))  s.pop_back();
    return s;
}

// A produced-absent cell IS SQL NULL (AIF-169 item 4), so its access exception
// is a SqlNull: COALESCE and IS NULL see it, and everything else propagates it.
// Kept as its own type because projection still renders it as <UNMATCHED>.
class ProducedAbsentCellAccess : public dottalk::expr::SqlNull {
public:
    explicit ProducedAbsentCellAccess(const std::string& field)
        : dottalk::expr::SqlNull("field '" + field + "' is produced-absent") {}
};

inline void require_present_cell(const TupleRow& row,
                                 std::size_t pos,
                                 std::string_view name) {
    if (row.cell_kind(pos) == TupleCellKind::ProducedAbsent) {
        throw ProducedAbsentCellAccess(std::string(name));
    }
    if (row.cell_kind(pos) == TupleCellKind::Null) {
        throw dottalk::expr::SqlNull("field '" + std::string(name) + "' is NULL");
    }
}

// Best-effort parser for EMPTY(<FIELD>) when the engine treats it as an identifier.
inline std::optional<bool> try_eval_empty_identifier(const std::string& ident, const CiIndex& idx, const TupleRow& row) {
    auto up = [](std::string s){ for (auto& c: s) c=(char)std::toupper((unsigned char)c); return s; };
    std::string U = up(ident);
    if (U.rfind("EMPTY(", 0) != 0) return std::nullopt;
    if (U.back() != ')') return std::nullopt;
    std::string inner = trim(std::string(ident.begin()+6, ident.end()-1));
    if (inner.empty()) return std::optional<bool>(true);
    if (auto pos = idx.find(inner)) {
        require_present_cell(row, *pos, inner);
        const std::string& v = row.values[*pos];
        bool only_space = std::all_of(v.begin(), v.end(), [](unsigned char c){ return std::isspace(c); });
        return std::optional<bool>(only_space || v.empty());
    }
    return std::optional<bool>(true);
}

inline dottalk::expr::RecordView make_record_view(const TupleRow& row) {
    CiIndex idx(row);
    dottalk::expr::RecordView rv;

    rv.get_field_str = [row, idx](std::string_view name) -> std::string {
        if (dottalk::expr::iequals(name, "RECNO()") || dottalk::expr::iequals(name, "RECNO")) {
            if (auto n = tuple_recno_number(row)) {
                long v = static_cast<long>(*n + 1e-9);
                return std::to_string(v);
            }
            return {};
        }
        if (dottalk::expr::iequals(name, "DELETED()") || dottalk::expr::iequals(name, "DELETED")) {
            return tuple_deleted(row) ? "T" : "F";
        }
        if (auto em = try_eval_empty_identifier(std::string(name), idx, row)) {
            return (*em ? "1" : "0");
        }
        if (auto pos = idx.find(name)) {
            require_present_cell(row, *pos, name);
            return norm_by_collation(row.values[*pos]);
        }
        auto is_bare = [](std::string_view s){
            if (s.empty()) return false;
            for (unsigned char c : s) {
                if (!(std::isalpha(c) || c=='_' )) return false;
            }
            return true;
        };
        (void)is_bare;
        throw unresolved_field_error(idx, name);
    };

    rv.get_field_num = [row, idx](std::string_view name) -> std::optional<double> {
        if (dottalk::expr::iequals(name, "RECNO()") || dottalk::expr::iequals(name, "RECNO")) {
            return tuple_recno_number(row);
        }
        if (dottalk::expr::iequals(name, "DELETED()") || dottalk::expr::iequals(name, "DELETED")) {
            return tuple_deleted(row) ? 1.0 : 0.0;
        }
        if (auto em = try_eval_empty_identifier(std::string(name), idx, row)) {
            return (*em ? 1.0 : 0.0);
        }
        if (auto pos = idx.find(name)) {
            require_present_cell(row, *pos, name);
            const std::string value = trim(row.values[*pos]);
            const char type = static_cast<char>(std::toupper(
                static_cast<unsigned char>(row.columns[*pos].ftype)));
            if (type == 'L') {
                std::string logical = value;
                for (char& c : logical) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                if (logical == ".T." || logical == "T" || logical == "TRUE" || logical == "Y") return 1.0;
                if (logical == ".F." || logical == "F" || logical == "FALSE" || logical == "N") return 0.0;
            }
            return dottalk::expr::to_number(value);
        }
        return std::nullopt;
    };

    rv.field_from_double = [idx, row](std::string_view name) {   // DQ-0250
        const auto pos = idx.find(name);
        return pos && dottalk::column_text_from_double(row.columns[*pos]);
    };

    rv.get_field_type = [idx, row](std::string_view name) -> std::optional<char> {
        if (dottalk::expr::iequals(name, "RECNO") ||
            dottalk::expr::iequals(name, "RECCOUNT")) return 'N';
        if (dottalk::expr::iequals(name, "DELETED")) return 'L';
        if (auto pos = idx.find(name)) return row.columns[*pos].ftype;
        return std::nullopt;
    };
    // AIF-169 P3a: a TupleRow now CARRIES the stored null bit (the builder
    // marks it TupleCellKind::Null), so ISNULL() can answer instead of
    // refusing. Any NULL kind answers true: stored, computed or produced-absent
    // are all SQL NULL (R5).
    rv.get_field_is_null = [idx, row](std::string_view name) -> std::optional<bool> {
        if (auto pos = idx.find(name)) return dottalk::is_null_cell(row.cell_kind(*pos));
        return std::nullopt;
    };

    return rv;
}

// PERF-1a (AIF-168, 2026-09-21): make_record_view() above is correct but
// expensive in a loop. Each call builds a CiIndex (two hash maps over every
// column) and then copies BOTH the TupleRow and that index BY VALUE into
// three separate std::function closures -- three deep copies of every cell
// string, per row evaluated. At Pinocchio scale that is the dominant share
// of the measured ~208 us/row SQLsel constant.
//
// This context builds the index once per column LAYOUT and rebinds rows by
// pointer assignment; the closures capture `this` and read through it.
// Semantics are IDENTICAL to make_record_view -- the accessor bodies are the
// same code reading *current_ instead of a captured copy (the dead is_bare
// lambda is not carried over; it had no effect).
//
// Contract: the RecordView& returned by view_for() is valid only while this
// context AND the bound row are both alive and unmoved -- bind, evaluate,
// discard, per row, exactly as the hot loops use it. The layout guard
// (column count + first/last column names) rebuilds the index when a
// differently shaped row arrives, so a context shared across stages stays
// correct; it exists to make layout drift SAFE, not to encourage sharing one
// context across unrelated loops.
class TupleViewContext {
public:
    const dottalk::expr::RecordView& view_for(const TupleRow& row) {
        if (!layout_matches(row)) rebuild(row);
        current_ = &row;
        return view_;
    }

private:
    bool layout_matches(const TupleRow& row) const {
        if (!idx_) return false;
        if (row.columns.size() != layout_count_) return false;
        if (layout_count_ == 0) return true;
        return row.columns.front().name == layout_first_ &&
               row.columns.back().name == layout_last_;
    }

    void rebuild(const TupleRow& row) {
        idx_.emplace(row);
        plain_.clear();
        layout_count_ = row.columns.size();
        layout_first_ = layout_count_ ? row.columns.front().name : std::string();
        layout_last_  = layout_count_ ? row.columns.back().name  : std::string();
        wire();
    }

    void wire() {
        view_.get_field_str = [this](std::string_view name) -> std::string {
            const TupleRow& row = *current_;
            if (dottalk::expr::iequals(name, "RECNO()") || dottalk::expr::iequals(name, "RECNO")) {
                if (auto n = tuple_recno_number(row)) {
                    long v = static_cast<long>(*n + 1e-9);
                    return std::to_string(v);
                }
                return {};
            }
            if (dottalk::expr::iequals(name, "DELETED()") || dottalk::expr::iequals(name, "DELETED")) {
                return tuple_deleted(row) ? "T" : "F";
            }
            if (const std::size_t* hit = cached(name)) {
                require_present_cell(row, *hit, name);
                return norm_by_collation(row.values[*hit]);
            }
            if (auto em = try_eval_empty_identifier(std::string(name), *idx_, row)) {
                return (*em ? "1" : "0");
            }
            if (auto pos = idx_->find(name)) {
                remember(name, *pos);
                require_present_cell(row, *pos, name);
                return norm_by_collation(row.values[*pos]);
            }
            throw unresolved_field_error(*idx_, name);
        };

        view_.get_field_num = [this](std::string_view name) -> std::optional<double> {
            const TupleRow& row = *current_;
            if (dottalk::expr::iequals(name, "RECNO()") || dottalk::expr::iequals(name, "RECNO")) {
                return tuple_recno_number(row);
            }
            if (dottalk::expr::iequals(name, "DELETED()") || dottalk::expr::iequals(name, "DELETED")) {
                return tuple_deleted(row) ? 1.0 : 0.0;
            }
            std::optional<std::size_t> pos;
            if (const std::size_t* hit = cached(name)) {
                pos = *hit;
            } else {
                if (auto em = try_eval_empty_identifier(std::string(name), *idx_, row)) {
                    return (*em ? 1.0 : 0.0);
                }
                pos = idx_->find(name);
                if (pos) remember(name, *pos);
            }
            if (pos) {
                require_present_cell(row, *pos, name);
                const std::string value = trim(row.values[*pos]);
                const char type = static_cast<char>(std::toupper(
                    static_cast<unsigned char>(row.columns[*pos].ftype)));
                if (type == 'L') {
                    std::string logical = value;
                    for (char& c : logical) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                    if (logical == ".T." || logical == "T" || logical == "TRUE" || logical == "Y") return 1.0;
                    if (logical == ".F." || logical == "F" || logical == "FALSE" || logical == "N") return 0.0;
                }
                return dottalk::expr::to_number(value);
            }
            return std::nullopt;
        };

        // AIF-169 P3a: see make_record_view -- the row carries the bit now.
        view_.get_field_is_null = [this](std::string_view name) -> std::optional<bool> {
            if (const std::size_t* hit = cached(name)) return dottalk::is_null_cell(current_->cell_kind(*hit));
            if (auto pos = idx_->find(name)) return dottalk::is_null_cell(current_->cell_kind(*pos));
            return std::nullopt;
        };

        view_.field_from_double = [this](std::string_view name) {   // DQ-0250
            if (const std::size_t* hit = cached(name)) return dottalk::column_text_from_double(current_->columns[*hit]);
            const auto pos = idx_->find(name);
            return pos && dottalk::column_text_from_double(current_->columns[*pos]);
        };

        view_.get_field_type = [this](std::string_view name) -> std::optional<char> {
            if (dottalk::expr::iequals(name, "RECNO") ||
                dottalk::expr::iequals(name, "RECCOUNT")) return 'N';
            if (dottalk::expr::iequals(name, "DELETED")) return 'L';
            if (const std::size_t* hit = cached(name)) return current_->columns[*hit].ftype;
            if (auto pos = idx_->find(name)) return current_->columns[*pos].ftype;
            return std::nullopt;
        };
    }

    // SINGLE-TABLE ROUND (2026-12-10), step 4: a field name resolved once per
    // layout. Only PLAIN names are remembered -- ones the value accessors
    // resolved through idx_->find after the RECNO/DELETED/EMPTY() forms said
    // no -- and every one of those tests depends on the name alone, so a hit
    // is exactly the position the full path would find again. Ambiguous names
    // (find returns nothing and notes the ambiguity) are never remembered, so
    // that note still fires on every access. Cleared with the index on a
    // layout change.
    const std::size_t* cached(std::string_view name) const {
        if (plain_.empty()) return nullptr;
        const auto it = plain_.find(std::string(name));
        return it == plain_.end() ? nullptr : &it->second;
    }
    void remember(std::string_view name, std::size_t pos) {
        if (plain_.size() < 256) plain_.emplace(std::string(name), pos);
    }

    const TupleRow* current_ = nullptr;
    std::optional<CiIndex> idx_;
    std::unordered_map<std::string, std::size_t> plain_;
    std::size_t layout_count_ = 0;
    std::string layout_first_;
    std::string layout_last_;
    dottalk::expr::RecordView view_;
};

} // namespace dottalk::exprglue
