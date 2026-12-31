// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_replace.cpp -- REPLACE by field INDEX or NAME
// Usage:
//   REPLACE <field_index> WITH <value>
//   REPLACE <field_name>  WITH <value>
//
// Contract (current iteration):
// - TABLE ON: writes are buffered into the table buffer change list.
//   The record is locked first and stays locked until COMMIT or ROLLBACK, so
//   another program's change to it is refused (AIF-162).
// - TABLE OFF: REPLACE locks + writes immediately.
// - CLI remains responsible for:
//     * parsing
//     * RHS evaluation
//     * x64 memo text -> stored object-id conversion
//     * field-level validation of the stored value
//     * table-buffer dirty/stale bookkeeping
//
// @dottalk.usage v1
// owner: DOT|REPLACE
// command: REPLACE
// category: data
// status: supported
// noargs: usage
// effect: mutate
// mutates: table-data table-buffer memo stale-state index
// usage-access: REPLACE USAGE
// summary:
//   Replace one field in the current record by field name or field index,
//   preserving RHS expression evaluation, type validation, memo conversion,
//   and table-buffer semantics.
//
// usage:
//   REPLACE USAGE
//   REPLACE <field_index> WITH <value>
//   REPLACE <field_name> WITH <value>
//   REPLACE <field_index|field_name> WITH NULL
//   REPLACE <field_index|field_name> WITH .NULL.
//   REPLACE [ALL|REST|NEXT <n>|RECORD <n>] <field> WITH <value> [FOR <cond>] [WHILE <cond>]
//
// examples:
//   REPLACE LNAME WITH "Smith"
//   REPLACE 3 WITH TODAY
//   REPLACE NOTES WITH "updated memo text"
//   REPLACE VNAME WITH NULL
//   REPLACE STAMP WITH "20240115120000.250"
//   REPLACE ALL GPA WITH 4 FOR MAJOR = "MATH"
//   REPLACE SMALL WITH SMALL + 1 WHILE ID < 3
//
// notes:
//   Scoped REPLACE (DQ-0216, owner card 2026-12-21): a scope (ALL, REST, NEXT n,
//   RECORD n), FOR and WHILE may follow the value, and the scope may also come
//   before the field, as in dBase. FOR alone means ALL; WHILE means REST and stops
//   at the first row where it is false. SET FILTER and SET DELETED apply.
//   Every row is checked first (the WITH value is evaluated on each row and must
//   fit; FOR and WHILE must evaluate); any refusal writes nothing. Memo and BLOB
//   fields are refused in the scoped form. It prints "REPLACE: <n> replaced" and
//   leaves the cursor where it was. Spec REPLACE_SCOPE.
//   Before 2026-12-21 an unquoted FOR or WHILE was refused (2026-12-15 PT; it
//   used to be read as part of the WITH value). Spec WRITE_FOR_REFUSE.
//   REPLACE requires an open table and a current record.
//   REPLACE takes the field by name, in any letter case, or by its number as STRUCT
//   shows it (REPLACE 2 WITH 3 puts 3 into field 2). A field whose name is a number
//   is found by name first. A number the table does not have is refused and nothing
//   is written (owner, 2026-12-27).
//   RHS values pass through the expression/RHS evaluator and legacy string/date function handling.
//   X64 memo text is converted into stored object-id text before DBF storage.
//   Field values are validated and normalized before storage.
//   A datetime (T) value is digits, YYYYMMDDhhmmss with an optional .mmm for the
//     milliseconds (DQ-0250); finer digits round to the nearest millisecond, and a
//     date alone is midnight. The dashed form '2024-01-15 12:00:00' is refused here;
//     SQLSEL and IMPORTSQL take it.
//   WITH NULL (or .NULL.) sets the field's null bit and clears its value. It is
//     intercepted before the value pipeline, so a null is never evaluated,
//     normalized or width-validated into the string "NULL".
//   WITH NULL is REFUSED on a field whose descriptor carries no null flag: there
//     is no bit to record the answer in, and nothing is written.
//   WITH NULL is REFUSED while TABLE buffering is ON. The buffer stores one value
//     string per field and cannot represent NULL; buffering one would commit a
//     blank, which reads back as not-null. COMMIT or ROLLBACK first.
//   Only two kinds of table can hold a null: a VFP-flavour table carrying a
//     `_NullFlags` column, and an x64 table whose fields were declared NULL
//     (AIF-169 P1: a trailing null bitmap, DBF64_FLAG_HAS_NULL_BITMAP). On every
//     other table every field answers not-nullable and WITH NULL refuses.
//   When TABLE buffering is ON, REPLACE records a buffered field change and marks the field stale/dirty.
//   When TABLE buffering is OFF, REPLACE writes immediately through DbArea storage.
//   COMMIT owns durable application of buffered table changes.
//   With TABLE ON, REPLACE locks each record before it reads it and keeps the
//   lock until COMMIT or ROLLBACK. A record another program holds is refused
//   after the SET REPROCESS wait, and the refusal names the holder. A scoped
//   REPLACE locks all its records first: if one is held, nothing is replaced.
//   Past SET LOCKESCALATE records it takes one table lock instead.
//   A repeated REPLACE A WITH A + 1 counts on from the value that waits.
//   REPLACE is a table-data mutation command; do not classify it as read-only.
//
// risk:
//   writes_dbf_record: when TABLE buffering is OFF
//   writes_table_buffer: when TABLE buffering is ON
//   writes_memo: when replacing x64 memo fields with non-empty text
//   clears_memo_field: when replacing x64 memo fields with empty text
//   marks_dirty: when TABLE buffering is ON
//   marks_stale_field: yes
//   requires_current_record: yes
//   requires_open_table: yes
//   record_locking: yes; for one write when TABLE is OFF, until COMMIT or ROLLBACK when TABLE is ON
//
// related:
//   REPLACE_MULTI
//   TABLE
//   COMMIT
//   ROLLBACK
//   STRUCT
//   FIELDS
//

#include <algorithm>
#include <cctype>
#include <charconv>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cerrno>
#include <cstdio>
#include <ctime>
#include <stdexcept>
#include <limits>
#include <locale>
#include <sstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <cstdint>

#include "xbase.hpp"
#include "xbase_cli.hpp"
#include "xbase/field_codec.hpp"
#include "xbase/x64_memo_slot.hpp"
#include "cli/memo_field_store.hpp"
#include "cli/cmd_copy_memo.hpp"   // DQ-0084 B2b: blob_object_for_bytes
#include "xbase_64.hpp"
#include "xbase_field_getters.hpp"
#include "xbase_locks.hpp"
#include "textio.hpp"
#include "cli/settings.hpp"
#include "cli/table_state.hpp"
#include "cli/table_row_locks.hpp"
#include "cli/field_store_validation.hpp"
#include "cli/cli_currency.hpp"
#include "cli/command_output.hpp"
#include "cli/field_store_messages.hpp"

#include "cli/expr/fn_string.hpp"
#include "cli/expr/fn_date.hpp"
#include "cli/expr/exact_decimal.hpp"
#include "cli/expr/exact_number.hpp"
#include "cli/expr/rhs_eval.hpp"
#include "cli/expr/value_eval.hpp"

#include "memo/memo_auto.hpp"
#include "memo/memostore.hpp"

#include "workarea_util.hpp"
#include "cli/scan_selector.hpp"
using cli::Settings;

static std::string to_upper_copy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c){ return (char)std::toupper(c); });
    return s;
}

namespace {

struct Tok {
    enum Kind { Ident, Number, String, LParen, RParen, Comma, Plus, End } kind{};
    std::string text;
};

static std::string up_copy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c){ return static_cast<char>(std::toupper(c)); });
    return s;
}

static std::string trim_copy(std::string s) {
    std::size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;

    std::size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;

    return s.substr(a, b - a);
}

static bool is_ident_start(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) || c=='_' || c=='$';
}

static bool is_ident_char(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c=='_' || c=='$';
}

static std::vector<Tok> lex(const std::string& src) {
    std::vector<Tok> out;
    std::size_t i = 0;

    auto skip_ws = [&](){
        while (i < src.size() && std::isspace(static_cast<unsigned char>(src[i]))) ++i;
    };

    skip_ws();
    while (i < src.size()) {
        char c = src[i];
        if (std::isspace(static_cast<unsigned char>(c))) { skip_ws(); continue; }
        if (c == '(') { out.push_back({Tok::LParen, "("}); ++i; continue; }
        if (c == ')') { out.push_back({Tok::RParen, ")"}); ++i; continue; }
        if (c == ',') { out.push_back({Tok::Comma, ","}); ++i; continue; }
        if (c == '+') { out.push_back({Tok::Plus, "+"}); ++i; continue; }

        if (c == '\'' || c == '\"') {
            const char q = c;
            ++i;
            std::string s;
            while (i < src.size()) {
                char d = src[i++];
                if (d == q) {
                    if (i < src.size() && src[i] == q) { s.push_back(q); ++i; continue; }
                    break;
                }
                s.push_back(d);
            }
            out.push_back({Tok::String, s});
            continue;
        }

        if (std::isdigit(static_cast<unsigned char>(c)) ||
            (c=='.' && i+1<src.size() && std::isdigit(static_cast<unsigned char>(src[i+1])))) {
            std::size_t j = i;
            bool dot = false;
            while (j < src.size()) {
                char d = src[j];
                if (std::isdigit(static_cast<unsigned char>(d))) { ++j; continue; }
                if (d == '.' && !dot) { dot = true; ++j; continue; }
                break;
            }
            out.push_back({Tok::Number, src.substr(i, j-i)});
            i = j;
            continue;
        }

        if (is_ident_start(c)) {
            std::size_t j = i+1;
            while (j < src.size() && is_ident_char(src[j])) ++j;
            out.push_back({Tok::Ident, src.substr(i, j-i)});
            i = j;
            continue;
        }

        break;
    }

    out.push_back({Tok::End, ""});
    return out;
}

static int resolve_field_index_by_name_ci(xbase::DbArea& A, const std::string& name) {
    try {
        const std::string want = up_copy(name);
        const auto defs = A.fields();
        for (std::size_t i = 0; i < defs.size(); ++i) {
            if (up_copy(defs[i].name) == want) return static_cast<int>(i) + 1;
        }
    } catch (...) {}
    return 0;
}

// WM-3e-2 (AIF-177): the type gate and its helpers live in
// src/cli/field_store_validation.cpp, shared with MULTIREP, CALCWRITE and SQL.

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


class Parser {
public:
    Parser(xbase::DbArea& A, const std::vector<Tok>& t) : area_(A), toks_(t) {}
    bool parse_expr(std::string& out) {
        if (!parse_primary(out)) return false;
        while (accept(Tok::Plus)) {
            std::string rhs;
            if (!parse_primary(rhs)) return false;
            out += rhs;
        }
        return true;
    }

    bool at_end() const { return peek().kind == Tok::End; }

private:
    xbase::DbArea& area_;
    const std::vector<Tok>& toks_;
    std::size_t pos_ = 0;

    const Tok& peek() const { return toks_[pos_]; }
    bool accept(Tok::Kind k) { if (peek().kind == k) { ++pos_; return true; } return false; }
    bool expect(Tok::Kind k) { return accept(k); }

    bool parse_primary(std::string& out) {
        const Tok& t = peek();

        if (t.kind == Tok::String) { out = t.text; ++pos_; return true; }
        if (t.kind == Tok::Number) { out = t.text; ++pos_; return true; }

        if (t.kind == Tok::Ident) {
            std::string ident = t.text;
            ++pos_;

            if (accept(Tok::LParen)) {
                std::vector<std::string> args;
                if (!accept(Tok::RParen)) {
                    while (true) {
                        std::string a;
                        if (!parse_expr(a)) return false;
                        args.push_back(a);
                        if (accept(Tok::Comma)) continue;
                        if (!expect(Tok::RParen)) return false;
                        break;
                    }
                }

                const std::string fn = up_copy(ident);

                {
                    const auto* specs = dottalk::expr::string_fn_specs();
                    const std::size_t n = dottalk::expr::string_fn_specs_count();
                    for (std::size_t i = 0; i < n; ++i) {
                        const auto& s = specs[i];
                        if (fn == s.name) {
                            const int argc = static_cast<int>(args.size());
                            if (argc < s.min_args || argc > s.max_args) return false;
                            out = s.fn(args);
                            return true;
                        }
                    }
                }

                {
                    const auto* specs = dottalk::expr::date_fn_specs();
                    const std::size_t n = dottalk::expr::date_fn_specs_count();
                    for (std::size_t i = 0; i < n; ++i) {
                        const auto& s = specs[i];
                        if (fn == s.name) {
                            const int argc = static_cast<int>(args.size());
                            if (argc < s.min_args || argc > s.max_args) return false;
                            out = s.fn(args);
                            return true;
                        }
                    }
                }

                return false;
            }

            const int fld = resolve_field_index_by_name_ci(area_, ident);
            if (fld > 0) {
                try {
                    if (is_x64_memo_field(area_, fld)) {
                        const std::uint64_t oid = parse_u64_or_zero(area_.get(fld));
                        std::string txt;
                        if (auto* store = memo_store_for_area(area_); store && oid) {
                            (void)store->get_text_id(oid, txt, nullptr);
                        }
                        out = txt;
                    } else {
                        out = area_.get(fld);
                    }
                }
                catch (...) { out.clear(); }
                return true;
            }

            out = ident;
            return true;
        }

        return false;
    }
};


static bool eval_legacy_replace_expr(xbase::DbArea& A,
                                     const std::string& raw,
                                     std::string& out)
{
    const std::string t = trim_copy(raw);
    if (t.empty()) {
        out.clear();
        return true;
    }

    // Preserve the older REPLACE lexer/parser path.  The newer rhs_eval
    // layer handles most modern expression cases, but this local parser still
    // protects classic REPLACE behavior for quoted strings, string function
    // calls, field references, and + concatenation in this command.
    const std::vector<Tok> toks = lex(t);
    Parser parser(A, toks);

    std::string parsed;
    if (!parser.parse_expr(parsed)) {
        return false;
    }

    if (!parser.at_end()) {
        return false;
    }

    out = parsed;
    return true;
}

// Convert user text for an x64 memo field into the stored object-id string.
// On success, stored_value_out becomes either "" (no memo) or decimal object-id text.
extern "C" xbase::XBaseEngine* shell_engine(void);

struct RecordLockGuard {
    xbase::DbArea& A;
    std::uint64_t rn = 0;
    bool locked = false;

    RecordLockGuard(xbase::DbArea& area, std::uint64_t recno, bool acquire) : A(area), rn(recno) {
        if (!acquire) return;
        std::string err;
        locked = xbase::locks::try_lock_record(A, rn, &err);
        if (!locked) throw std::runtime_error(err.empty() ? cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceLockFailed) : err);
    }

    ~RecordLockGuard() {
        if (locked) xbase::locks::unlock_record(A, rn);
    }

    RecordLockGuard(const RecordLockGuard&) = delete;
    RecordLockGuard& operator=(const RecordLockGuard&) = delete;
};


static bool is_replace_usage_request(const std::string& raw)
{
    std::string t = up_copy(trim_copy(raw));

    // Dispatch normally passes only the tail ("USAGE"), but accept full raw
    // input too ("REPLACE USAGE") so usage stays robust across shell paths.
    if (t.rfind("REPLACE ", 0) == 0) {
        t = trim_copy(t.substr(8));
    }

    return t == "USAGE" || t == "HELP" || t == "?";
}

static void print_replace_usage()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::ReplaceUsageText);
}

} // namespace


// The RHS of REPLACE, evaluated against the CURRENT record: the expression
// evaluator first, then the legacy string/date forms, else the raw text.
// One definition for the single-record and the scoped form (2026-12-21).
// No value means NULL; a calculation with no answer throws ArithmeticRefusal.
static std::optional<std::string> evaluate_replace_value(xbase::DbArea& A, const std::string& value_raw)
{
    if (const auto digits = dottalk::expr::long_number_literal(value_raw); !digits.empty())
        return std::string(digits);
    const dottalk::table::WaitingValuesShown shown(A, cli::slot_of_area(&A));
    std::string user_value = value_raw;
    std::string err;
    const dottalk::expr::EvalValue ev =
        dottalk::expr::eval_rhs(&A, value_raw, &err);

    if (ev.kind != dottalk::expr::EvalValue::K_None) {
        switch (ev.kind) {
            case dottalk::expr::EvalValue::K_String:
                user_value = ev.text;
                break;

            case dottalk::expr::EvalValue::K_Number: {
                if (!ev.digits.empty()) { user_value = ev.digits; break; }   // DQ-0235: the exact value
                // Canonical engine form, locale-independent.  The process/global
                // locale can group thousands (e.g. "50,000,000"), which then fails
                // I-field int32 parsing and D-field YYYYMMDD parsing.  std::to_string
                // is fixed to the "C" locale for integral values; the classic locale
                // is imbued explicitly for the fractional path.
                const double n = ev.number;
                if (n >= -9.2e18 && n <= 9.2e18 &&
                    static_cast<double>(static_cast<long long>(n)) == n) {
                    user_value = std::to_string(static_cast<long long>(n));
                } else {
                    // Fractional: shortest round-trip fixed notation (exact, no
                    // scientific, locale-independent).  The default ostream
                    // precision (6 sig figs) silently truncated B/Y values with
                    // more precision (3.140625 -> "3.14062", 1234.5678 ->
                    // "1234.57"), corrupting the stored double / currency.
                    char buf[512];
                    auto res = std::to_chars(buf, buf + sizeof(buf), n,
                                             std::chars_format::fixed);
                    if (res.ec == std::errc()) {
                        user_value.assign(buf, res.ptr);
                    } else {
                        std::ostringstream os;
                        os.imbue(std::locale::classic());
                        os << std::setprecision(17) << n;
                        user_value = os.str();
                    }
                }
                break;
            }

            case dottalk::expr::EvalValue::K_Bool:
                user_value = ev.tf ? "T" : "F";
                break;

            case dottalk::expr::EvalValue::K_Date:
                user_value = std::to_string(ev.date8);
                break;

            default:
                break;
        }
    } else if (ev.refused) {
        throw dottalk::expr::ArithmeticRefusal(ev.text);
    } else if (ev.is_null) {
        return std::nullopt;
    } else {
        std::string legacy_value;
        if (eval_legacy_replace_expr(A, value_raw, legacy_value)) {
            user_value = legacy_value;
        }
    }
    return user_value;
}

// ---- Scoped REPLACE (DQ-0216, owner card 2026-12-21: "Add scoped REPLACE") --
//
//   REPLACE <field> WITH <value> [ALL | REST | NEXT <n> | RECORD <n>]
//                                [FOR <condition>] [WHILE <condition>]
//
// dBase/VFP scope rules: no scope and no FOR/WHILE is the current record (the
// single-record path below, unchanged); FOR alone means ALL; WHILE alone means
// REST. WHILE stops at the first row in scope where it is false; FOR skips a
// row. SET FILTER and SET DELETED apply, as for DELETE FOR.
//
// TWO PHASES, AND THE FIRST WRITES NOTHING. Phase one selects every row and,
// for each, evaluates the WITH value on THAT row and runs the same currency,
// width/type and constraint checks the single-record form runs. Any refusal --
// a FOR or WHILE that cannot be evaluated, a value that does not fit one row,
// a PRIMARY key -- stops the whole command with nothing written (the owner's
// bulk-write rule: IMPORT/COPY/SORT pre-validate and refuse the whole job).
// Phase two writes the prepared values through the same funnel
// (replaceFieldStored / replaceFieldNull), so TABLE ON buffers them and
// ROLLBACK undoes them, and TABLE OFF maintains the indexes row by row.
//
// NOT IN THIS SLICE, refused by name: memo and BLOB fields (their write
// creates a memo object, so it cannot be prepared without a side effect).
// The cursor is restored to the record it was on.

namespace {

struct ReplaceScope {
    bool any = false;
    enum class Kind { None, All, Rest, Next, Record } kind = Kind::None;
    std::int64_t n = 0;
    bool has_for = false;
    std::string for_expr;
    bool has_while = false;
    std::string while_expr;
};

// Top-level (outside quotes and parentheses) clause words in `text`, as
// (position, upper-cased word). Only whole words preceded by white space count,
// so `WITH REST_DAYS` and `WITH "FOR SALE"` stay values.
static std::vector<std::pair<std::size_t, std::string>>
top_level_clause_words(const std::string& text)
{
    static const char* kWords[] = {"FOR", "WHILE", "ALL", "REST", "NEXT", "RECORD"};
    std::vector<std::pair<std::size_t, std::string>> out;
    int depth = 0;
    char quote = 0;
    std::size_t i = 0;
    while (i < text.size()) {
        const char c = text[i];
        if (quote) { if (c == quote) quote = 0; ++i; continue; }
        if (c == '"' || c == '\'' || c == '[') { quote = (c == '[') ? ']' : c; ++i; continue; }
        if (c == '(') { ++depth; ++i; continue; }
        if (c == ')') { if (depth > 0) --depth; ++i; continue; }
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') {
            const std::size_t b = i;
            while (i < text.size() &&
                   (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '_')) ++i;
            if (depth != 0 || b == 0 ||
                !std::isspace(static_cast<unsigned char>(text[b - 1]))) continue;
            const std::string u = to_upper_copy(text.substr(b, i - b));
            for (const char* w : kWords) {
                if (u == w) { out.emplace_back(b, u); break; }
            }
            continue;
        }
        ++i;
    }
    return out;
}

static bool parse_count(const std::string& t, std::int64_t& n) {
    if (t.empty() || t.size() > 18) return false;
    for (char c : t) if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    n = std::stoll(t);
    return n > 0;
}

// Splits `tail` (everything after WITH) into the value and its clauses.
// Returns false with `err` set when the clauses are malformed.
static bool split_replace_scope(const std::string& tail, std::string& value,
                                ReplaceScope& sc, std::string& err)
{
    value = tail;
    const auto words = top_level_clause_words(tail);
    if (words.empty()) return true;

    sc.any = true;
    value = textio::trim(tail.substr(0, words.front().first));
    if (value.empty()) {
        err = cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceBefore, {{"word", words.front().second}});
        return false;
    }

    for (std::size_t k = 0; k < words.size(); ++k) {
        const std::string& w = words[k].second;
        const std::size_t from = words[k].first + w.size();
        const std::size_t to = (k + 1 < words.size()) ? words[k + 1].first : tail.size();
        const std::string arg = textio::trim(tail.substr(from, to - from));

        if (w == "FOR" || w == "WHILE") {
            const bool is_for = (w == "FOR");
            if (is_for ? sc.has_for : sc.has_while) {
                err = cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceTwice, {{"word", w}});
                return false;
            }
            if (arg.empty()) {
                err = cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceCondition, {{"word", w}});
                return false;
            }
            (is_for ? sc.for_expr : sc.while_expr) = arg;
            (is_for ? sc.has_for : sc.has_while) = true;
            continue;
        }
        if (sc.kind != ReplaceScope::Kind::None) {
            err = cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceOneScope);
            return false;
        }
        if (w == "ALL" || w == "REST") {
            if (!arg.empty()) {
                err = cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceNoArgument, {{"word", w}, {"arg", arg}});
                return false;
            }
            sc.kind = (w == "ALL") ? ReplaceScope::Kind::All : ReplaceScope::Kind::Rest;
            continue;
        }
        if (!parse_count(arg, sc.n)) {
            err = cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplacePositive, {{"word", w}});
            return false;
        }
        sc.kind = (w == "NEXT") ? ReplaceScope::Kind::Next : ReplaceScope::Kind::Record;
    }

    if (sc.kind == ReplaceScope::Kind::None) {
        // dBase defaults: FOR alone is ALL; WHILE (with or without FOR) is REST.
        sc.kind = sc.has_while ? ReplaceScope::Kind::Rest : ReplaceScope::Kind::All;
    }
    return true;
}

struct ReplaceCursorRestore {
    xbase::DbArea& a;
    std::uint64_t saved;
    explicit ReplaceCursorRestore(xbase::DbArea& area) : a(area), saved(area.recno64()) {}
    ~ReplaceCursorRestore() {
        try {
            if (a.hasRecno(saved)) (void)a.gotoRec64(saved);
        } catch (...) {}
    }
};

static void scoped_refuse(const std::string& why) {
    cli::cmdout::print_prefixed_message("REPLACE", dottalk::helpdata::MessageId::ReplaceRefusal,
        {{"detail", why}});
}

// One row's test of a FOR or WHILE condition on the CURRENT record, with an
// evaluation failure kept apart from "false".
static bool eval_row_condition(xbase::DbArea& A, const std::string& expr,
                               bool& result, std::string& err)
{
    cli::scan::SelectionSpec spec{};
    spec.scan_mode = cli::scan::ScanMode::Current;
    spec.use_expr = true;
    spec.expr = expr;
    const auto sel = cli::scan::collect_selected_recnos(A, spec);
    if (sel.eval_error_rows > 0) { err = sel.eval_error; return false; }
    result = !sel.recnos.empty();
    return true;
}

// The field by name, or by its position when the text is a number that no field
// is named (owner, 2026-12-27: "replace field 2 with 3"). Prints the refusal.
static int resolve_replace_field(const xbase::DbArea& A, const std::string& field_name)
{
    int idx0 = xfg::resolve_field_index_std(A, field_name);
    if (idx0 < 0) idx0 = xfg::field_index_from_number(A, field_name);
    if (idx0 >= 0) return idx0;
    if (xfg::is_field_number(field_name)) {
        cli::cmdout::print_line("REPLACE: " + xfg::no_such_field_number(A, field_name));
    } else {
        cli::cmdout::print_prefixed_message(
            "REPLACE", dottalk::helpdata::MessageId::ReplaceFieldNotFoundText);
    }
    return -1;
}

static void replace_scoped(xbase::DbArea& A, const std::string& field_name,
                           const std::string& value_raw, const ReplaceScope& sc)
{
    const int fldIndex0 = resolve_replace_field(A, field_name);
    if (fldIndex0 < 0) return;
    const int field1 = fldIndex0 + 1;
    const auto& fd = A.fields()[static_cast<std::size_t>(fldIndex0)];

    if (xbase::is_blob_field(A, field1) || is_x64_memo_field(A, field1) ||
        xfg::is_memo_type(fd.type) || fd.type == 'G' || fd.type == 'g') {
        scoped_refuse(cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceMemoScope, {{"field", fd.name}}));
        return;
    }

    const int area0 = cli::slot_of_area(&A);
    if (area0 < 0) {
        cli::cmdout::print_prefixed_message(
            "REPLACE", dottalk::helpdata::MessageId::ReplaceCannotDetermineCurrentAreaText);
        return;
    }

    const std::string nv = to_upper_copy(textio::trim(value_raw));
    const bool null_value = (nv == "NULL" || nv == ".NULL.");

    ReplaceCursorRestore restore(A);

    // ---- Phase 1a: the rows in scope (SET FILTER and SET DELETED apply). ----
    std::vector<std::uint64_t> rows;
    try {
        cli::scan::SelectionSpec spec{};
        if (sc.kind == ReplaceScope::Kind::Record) {
            spec.scan_mode = cli::scan::ScanMode::All;
        } else if (sc.kind == ReplaceScope::Kind::Rest) {
            spec.scan_mode = cli::scan::ScanMode::Rest;
        } else if (sc.kind == ReplaceScope::Kind::Next) {
            spec.scan_mode = cli::scan::ScanMode::NextN;
            spec.next_n = static_cast<int>(std::min<std::int64_t>(sc.n, INT_MAX));
        } else {
            spec.scan_mode = cli::scan::ScanMode::All;
        }
        // Without WHILE the FOR rides the shared selector (compiled once,
        // index-assisted where it can be). WHILE needs the rows in order, so
        // FOR is then tested row by row beside it.
        if (sc.has_for && !sc.has_while) {
            spec.use_expr = true;
            spec.expr = sc.for_expr;
        }
        spec.report_as = "REPLACE";   // SET OPTIMIZE REPORT line (DQ-0212)
        const auto sel = cli::scan::collect_selected_recnos(A, spec);
        if (sel.eval_error_rows > 0) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::ReplaceForFailure,
                {{"detail", sel.eval_error}, {"count", std::to_string(sel.eval_error_rows)}});
            return;
        }
        if (sc.kind == ReplaceScope::Kind::Record) {
            for (std::uint64_t rn : sel.recnos)
                if (static_cast<std::int64_t>(rn) == sc.n) { rows.push_back(rn); break; }
        } else {
            rows = sel.recnos;
        }
    } catch (const std::exception& e) {
        scoped_refuse(cli::cmdout::message_text(sc.has_for
            ? dottalk::helpdata::MessageId::ReplaceForError
            : dottalk::helpdata::MessageId::ReplaceScopeError,
            {{"detail", e.what()}}));
        return;
    }

    // ---- Phase 1b: WHILE / FOR per row, then the value per row. ----
    struct PlannedRow {
        std::uint64_t recno = 0;
        std::optional<std::string> stored;   // no value = NULL
        std::size_t read = 0;                // fingerprint of the record it was worked out from
    };
    const auto fingerprint = [&A] { return std::hash<std::string_view>{}(A.recordBytes()); };
    // The value for the CURRENT record, checked. False with `why` when refused.
    const auto plan_value = [&](PlannedRow& row, std::string& why) {
        std::optional<std::string> user_value;
        try {
            if (!null_value) user_value = evaluate_replace_value(A, value_raw);
        } catch (const dottalk::expr::ArithmeticRefusal& ex) {
            why = ex.what();
            return false;
        }
        row.stored.reset();
        if (!user_value) return true;
        std::string normalized, stored;
        if (!cli_currency::validate_and_normalize_currency_pair_field(A, field1, *user_value, normalized, why) ||
            !dottalk::cli::memo_field_store::build_x64_memo_stored_value(A, field1, normalized, stored, why)) return false;
        dottalk::fieldstore::StoreRefusal refusal;
        if (!dottalk::fieldstore::validate_and_normalize(A, field1, stored, why, &refusal)) {
            cli::cmdout::localize_field_error(refusal, why);
            return false;
        }
        row.stored = std::move(stored);
        return true;
    };
    std::vector<PlannedRow> plan;
    bool any_null = false;
    plan.reserve(rows.size());
    for (std::uint64_t rn : rows) {
        if (!A.gotoRec64(rn)) {
            scoped_refuse(cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceCannotRead,
                {{"rn", std::to_string(rn)}}));
            return;
        }
        PlannedRow row;
        row.recno = rn;
        row.read = fingerprint();
        try {
            if (sc.has_while) {
                bool go = false; std::string err;
                if (!eval_row_condition(A, sc.while_expr, go, err)) {
                    cli::cmdout::print_message(dottalk::helpdata::MessageId::ReplacePredicateError,
                        {{"word", "WHILE"}, {"detail", err}, {"rn", std::to_string(rn)}});
                    return;
                }
                if (!go) break;
                if (sc.has_for) {
                    bool take = false;
                    if (!eval_row_condition(A, sc.for_expr, take, err)) {
                        cli::cmdout::print_message(dottalk::helpdata::MessageId::ReplacePredicateError,
                            {{"word", "FOR"}, {"detail", err}, {"rn", std::to_string(rn)}});
                        return;
                    }
                    if (!take) continue;
                }
            }
        } catch (const std::exception& e) {
            scoped_refuse(cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceConditionError,
                {{"rn", std::to_string(rn)}, {"detail", e.what()}}));
            return;
        }

        std::string why;
        if (!plan_value(row, why)) {
            scoped_refuse(cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceRecordError,
                {{"rn", std::to_string(rn)}, {"detail", why}}));
            return;
        }
        if (!row.stored) any_null = true;
        plan.push_back(std::move(row));
    }

    // ---- Phase 1c: whole-command gates. ----
    if (!plan.empty()) {
        std::string gate_err;
        if (!xbase::cli::gateFieldWrites(A, {{field1, plan.front().stored.value_or("")}}, &gate_err)) {
            scoped_refuse(fd.name + ": " + gate_err);
            return;
        }
    }
    // Asked before the first write: a later row's NULL must not stop the command
    // with the earlier rows written.
    if (any_null && !null_value && !A.fieldIsNullable(field1)) {
        scoped_refuse(cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceNullDenied, {{"field", fd.name}}));
        return;
    }
    const bool buffered = dottalk::table::is_enabled(area0);
    if (buffered && any_null) {
        scoped_refuse(cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceNullBuffer,
            {{"value", null_value
            ? "WITH NULL"
            : cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceNullValue)}}));
        return;
    }
    if (buffered) {
        const std::size_t held = dottalk::table::get_tb(area0).record_count();
        if (held + plan.size() > dottalk::table::TableBuffer::kMaxChanges) {
            scoped_refuse(cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceCapacity,
                {{"rows", std::to_string(plan.size())}, {"held", std::to_string(held)}, {"limit", std::to_string(dottalk::table::TableBuffer::kMaxChanges)}}));
            return;
        }
    }

    // ---- Phase 2: write. ----
    //
    // OI-102: phase 1 held no lock, so another program may have changed a row
    // since. A direct write locks the row and reads it again; when it differs,
    // the conditions and the value are worked out again, and a row that no
    // longer qualifies is left alone and not counted.
    const auto still_qualifies = [&](PlannedRow& row, bool& take, std::string& err) {
        take = true;
        const std::size_t now = fingerprint();
        if (now == row.read) return true;
        cli::scan::SelectionSpec here{};   // SET FILTER and SET DELETED
        here.scan_mode = cli::scan::ScanMode::Current;
        const auto sel = cli::scan::collect_selected_recnos(A, here);
        if (sel.eval_error_rows > 0) { err = sel.eval_error; return false; }
        take = !sel.recnos.empty();
        if (take && sc.has_while && !eval_row_condition(A, sc.while_expr, take, err)) return false;
        if (take && sc.has_for && !eval_row_condition(A, sc.for_expr, take, err)) return false;
        if (!take) return true;
        if (!plan_value(row, err)) return false;
        if (!row.stored && !A.fieldIsNullable(field1)) {
            err = "the value is NULL and the field does not allow NULL";
            return false;
        }
        return true;
    };
    if (buffered) {   // every record, or none (AIF-162)
        std::vector<std::uint64_t> recnos;
        recnos.reserve(plan.size());
        for (const auto& row : plan) recnos.push_back(row.recno);
        std::uint64_t refused = 0;
        std::string lock_err;
        if (!dottalk::table::lock_rows_for_change(A, area0, recnos, refused, &lock_err)) {
            scoped_refuse("record " + std::to_string(refused) + ": " + lock_err);
            return;
        }
    }
    std::size_t written = 0;
    std::string warn;
    for (auto& row : plan) {
        const std::uint64_t rn = row.recno;
        std::string err;
        bool ok = false;
        try {
            xbase::locks::RecordWriteLock rec_lock;
            bool take = true;
            ok = A.gotoRec64(rn) &&
                 (buffered || xbase::cli::lockForDirectWrite(A, rec_lock, &err)) &&
                 still_qualifies(row, take, err);
            if (ok && !take) {
                if (buffered) dottalk::table::release_row_if_unchanged(area0, rn);
                continue;
            }
            ok = ok &&
                 (row.stored ? xbase::cli::replaceFieldStored(A, field1, *row.stored, &err)
                             : xbase::cli::replaceFieldNull(A, field1, true, &err));
        } catch (const std::exception& e) {
            ok = false; err = e.what();
        }
        if (!ok) {
            if (buffered)
                for (const auto& r : plan) dottalk::table::release_row_if_unchanged(area0, r.recno);
            cli::cmdout::print_prefixed_message("REPLACE", buffered
                ? dottalk::helpdata::MessageId::ReplaceStaged
                : dottalk::helpdata::MessageId::ReplaceStopped,
                {{"rn", std::to_string(rn)}, {"detail", err.empty()
                    ? cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceWriteReason)
                    : err}, {"count", std::to_string(written)}});
            return;
        }
        if (!err.empty() && warn.empty()) warn = err;
        ++written;
    }
    if (!warn.empty()) {
        cli::cmdout::print_prefixed_message("REPLACE", dottalk::helpdata::MessageId::ReplaceIndexWarning,
            {{"detail", warn}});
    }
    cli::cmdout::print_prefixed_message("REPLACE", buffered
        ? dottalk::helpdata::MessageId::ReplaceTotalBuffered
        : dottalk::helpdata::MessageId::ReplaceTotal,
        {{"count", std::to_string(written)}});
}

} // namespace

void cmd_REPLACE(xbase::DbArea& A, std::istringstream& in) {
    const std::string raw_args = in.str();
    if (is_replace_usage_request(raw_args)) {
        print_replace_usage();
        return;
    }

    if (!A.isOpen()) {
        cli::cmdout::print_prefixed_message(
            "REPLACE", dottalk::helpdata::MessageId::ReplaceNoFileOpenText);
        return;
    }

    std::string field_name, with, value_raw;
    in >> field_name >> with;

    // dBase order: the scope may come FIRST -- REPLACE ALL GPA WITH 4 FOR ...
    // (DQ-0216). A field that is itself named ALL/REST/NEXT/RECORD still works,
    // because then the word after it is WITH.
    std::string lead_scope;
    {
        const std::string u = to_upper_copy(field_name);
        if ((u == "ALL" || u == "REST") && to_upper_copy(with) != "WITH") {
            lead_scope = u;
            field_name = with;
            in >> with;
        } else if ((u == "NEXT" || u == "RECORD") && to_upper_copy(with) != "WITH") {
            lead_scope = u + " " + with;
            in >> field_name >> with;
        }
    }
    if (to_upper_copy(with) != "WITH") {
        print_replace_usage();
        return;
    }

    std::getline(in, value_raw);
    value_raw = textio::trim(value_raw);
    if (!lead_scope.empty()) value_raw += " " + lead_scope;

    // 2026-12-15 PT the FOR/WHILE words were refused (they used to be read as
    // part of the value). 2026-12-21 (DQ-0216) they are the scoped form.
    {
        std::string value_only, scope_err;
        ReplaceScope sc;
        if (!split_replace_scope(value_raw, value_only, sc, scope_err)) {
            scoped_refuse(scope_err);
            return;
        }
        if (sc.any) {
            replace_scoped(A, field_name, value_only, sc);
            return;
        }
    }

    const int fldIndex0 = resolve_replace_field(A, field_name);
    if (fldIndex0 < 0) return;

    const int field1 = fldIndex0 + 1;
    const std::uint64_t rn = A.recno64();
    if (rn == 0 || A.eof()) {   // BOF of an empty table, or the end-of-file position
        cli::cmdout::print_prefixed_message(
            "REPLACE", dottalk::helpdata::MessageId::ReplaceNoCurrentRecordText);
        return;
    }

    const int area0 = cli::slot_of_area(&A);
    if (area0 < 0) {
        cli::cmdout::print_prefixed_message(
            "REPLACE",
            dottalk::helpdata::MessageId::ReplaceCannotDetermineCurrentAreaText);
        return;
    }

    // OI-102: a direct write takes its record lock before the value is worked
    // out, and works it out from the record as it stands then. REPLACE A WITH
    // A + 1 from a copy read earlier wipes out what another program wrote since.
    // Under TABLE ON the lock is kept until COMMIT or ROLLBACK (AIF-162).
    xbase::locks::RecordWriteLock rec_lock;
    dottalk::table::RowChange change(A, area0);
    {
        std::string lock_err;
        const bool locked = dottalk::table::is_enabled(area0)
            ? dottalk::table::may_stage_current(A, area0, &lock_err) && change.lock(&lock_err)
            : xbase::cli::lockForDirectWrite(A, rec_lock, &lock_err);
        if (!locked) {
            cli::cmdout::print_prefixed_message(
                "REPLACE", dottalk::helpdata::MessageId::ReplaceDetailText,
                {{"detail", lock_err + "."}});
            return;
        }
    }

    // ---- REPLACE <field> WITH NULL --------------------------------------
    //
    // Intercepted BEFORE the value pipeline, because a null is not a value: it
    // must not be evaluated, currency-normalized, memo-encoded or width-validated,
    // and every one of those steps would happily turn it into the string "NULL".
    // Both spellings are taken -- bare NULL and the FoxPro .NULL. -- for the same
    // reason APPEND BLANK is now routed: the spelling a FoxPro user types should
    // reach the thing it names.
    // An expression whose value is NULL comes here too, once it is evaluated.
    const auto store_null = [&] {
        // THE FUNNEL OWNS THE NULLABILITY CHECK AND THE BUFFERED
        // REFUSAL NOW, along with the constraint gate that is the reason
        // this branch had to be wired at all. REPLACE <pk> WITH NULL was a
        // SECOND DOOR: a null is intercepted above BEFORE the value
        // pipeline -- correctly, since it must not be evaluated,
        // currency-normalized, memo-encoded or width-validated -- so a gate
        // on the value path alone never saw it. A nulled key is worse than
        // an overwritten one: the row keeps its place and loses its
        // identity.
        std::string null_err;
        if (!xbase::cli::replaceFieldNull(A, field1, true, &null_err)) {
            // The funnel does not know the spelling the user typed, so the
            // field name is prefixed here. It was part of the nullability
            // message before the funnel and a reason without a name is a
            // worse message than the one it replaced.
            cli::cmdout::print_prefixed_message(
                "REPLACE", dottalk::helpdata::MessageId::ReplaceDetailText,
                {{"detail", field_name + ": " +
                            (null_err.empty() ? cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceWriteReason)
                                              : null_err) + "."}});
            return;
        }

        // A true return with a NON-EMPTY err means "record written, index NOT
        // maintained" -- replaceFieldStored's contract, inherited here because
        // both go through the same envelope. Say so rather than printing a
        // clean success over a stale index.
        if (!null_err.empty()) {
            cli::cmdout::print_prefixed_message("REPLACE", dottalk::helpdata::MessageId::ReplaceNullWarning,
                {{"detail", null_err}});
            return;
        }

        if (Settings::instance().talk_on.load()) {
            cli::cmdout::print_prefixed_message("REPLACE", dottalk::helpdata::MessageId::ReplaceNullDone,
                {{"field", std::to_string(field1)}});
        }
    };
    {
        const std::string nv = to_upper_copy(textio::trim(value_raw));
        if (nv == "NULL" || nv == ".NULL.") { store_null(); return; }
    }

    // DQ-0084 B2b: is this REPLACE <blob> WITH <BLOB value>? A BLOB value is
    // FILETOBLOB(<path>) or another BLOB field; it is evaluated once, below.
    bool blob_valued = false;
    if (xbase::is_x64_blob_field(A, field1)) {
        std::string up = value_raw;
        const auto b = up.find_first_not_of(" \t");
        up = b == std::string::npos ? std::string() : up.substr(b, up.find_last_not_of(" \t") - b + 1);
        for (char& c : up) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        blob_valued = up.rfind("FILETOBLOB(", 0) == 0 && up.back() == ')';
        for (std::size_t i = 0; !blob_valued && i < A.fields().size(); ++i) {
            std::string n = A.fields()[i].name;
            for (char& c : n) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            if (n == up) { blob_valued = xbase::is_x64_blob_field(A, static_cast<int>(i) + 1); break; }
        }
    }

    std::string user_value;
    try {
        const std::optional<std::string> value =
            blob_valued ? std::optional<std::string>(value_raw) : evaluate_replace_value(A, value_raw);
        if (!value) { store_null(); return; }
        user_value = *value;
    } catch (const dottalk::expr::ArithmeticRefusal& ex) {
        cli::cmdout::print_prefixed_message("REPLACE", dottalk::helpdata::MessageId::ReplaceNothing,
            {{"detail", ex.what()}});
        return;
    }

    std::string stored_value = user_value;
    std::string memo_err;

    // DQ-0084 B2b: REPLACE <blob> WITH <BLOB value> -- FILETOBLOB(<path>) or
    // another BLOB field -- stores the value's bytes as a new Binary object.
    // Any other expression into a BLOB is text, and build_x64_memo_stored_value
    // below refuses it by name, as since B0.
    bool blob_stored = false;
    if (blob_valued) {
        {
            std::string err;
            dottalk::expr::EvalValue ev;
            try {
                ev = dottalk::expr::eval_rhs(&A, value_raw, &err);
            } catch (const std::exception& e) {
                err = e.what();
            }
            if (ev.kind != dottalk::expr::EvalValue::K_String) {
                cli::cmdout::print_prefixed_message("REPLACE", dottalk::helpdata::MessageId::ReplaceNothing,
                    {{"detail", err.empty()
                        ? cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceBlobFailure)
                        : err}});
                return;
            }
            if (!::cli::blob_object_for_bytes(A, field1, ev.text, stored_value, err)) {
                cli::cmdout::print_prefixed_message("REPLACE", dottalk::helpdata::MessageId::ReplaceBlobRefused,
                    {{"detail", err}});
                return;
            }
            blob_stored = true;
        }
    }

    std::string currency_norm;
    std::string currency_err;
    if (!cli_currency::validate_and_normalize_currency_pair_field(A, field1, user_value, currency_norm, currency_err)) {
        cli::cmdout::print_prefixed_message(
            "REPLACE",
            dottalk::helpdata::MessageId::ReplaceDetailText,
            {{"detail", currency_err + "."}});
        return;
    }
    if (!blob_stored) user_value = currency_norm;

    if (!blob_stored &&
        !dottalk::cli::memo_field_store::build_x64_memo_stored_value(A, field1, user_value, stored_value, memo_err)) {
        cli::cmdout::print_prefixed_message(
            "REPLACE",
            dottalk::helpdata::MessageId::ReplaceDetailText,
            {{"detail", memo_err + "."}});
        return;
    }

    std::string validate_err;
    dottalk::fieldstore::StoreRefusal refusal;
    if (!dottalk::fieldstore::validate_and_normalize(
            A, field1, stored_value, validate_err, &refusal)) {
        cli::cmdout::localize_field_error(refusal, validate_err);
        cli::cmdout::print_prefixed_message(
            "REPLACE",
            dottalk::helpdata::MessageId::ReplaceDetailText,
            {{"detail", validate_err + "."}});
        return;
    }

    // ---- THE WRITE, THROUGH THE FUNNEL ---------------------------------
    //
    // This function used to hand-roll the TABLE ON / TABLE OFF fork here, and
    // cmd_calcwrite.cpp hand-rolled the same one. Two copies of a fork is two
    // doors, and AIF-156 needed ONE place to refuse a write to a PRIMARY key.
    // xbase::cli::replaceFieldStored() now owns the fork, the buffer staging,
    // the persistent-journal note, the stale marking and the constraint gate.
    //
    // WHAT STAYS HERE IS THE PROSE. REPLACE and CALCWRITE say different things
    // about the same write, so the funnel returns outcomes and never prints.
    // Ask the table state ourselves for which sentence to use -- the funnel
    // does not report the route, because a caller that needs to know already
    // knows how to ask.
    const bool buffered = dottalk::table::is_enabled(area0);

    try {
        std::string write_err;
        const bool ok = xbase::cli::replaceFieldStored(A, field1, stored_value, &write_err);

        if (!ok) {
            cli::cmdout::print_prefixed_message(
                "REPLACE",
                dottalk::helpdata::MessageId::ReplaceDetailText,
                {{"detail", (write_err.empty()
                    ? cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceWriteReason)
                    : write_err) + "."}});
            return;
        }

        // A TRUE RETURN WITH A NON-EMPTY err MEANS "WRITTEN, INDEX NOT
        // MAINTAINED" -- the record is on disk and the index no longer tracks
        // it. That is a warning, not a failure, and flattening the two would
        // print a clean-looking error over a committed record. The funnel has
        // already marked the field stale; this reports it.
        //
        // NOTE, UNCHANGED FROM BEFORE THE FUNNEL: this reuses ReplaceDetailText,
        // which is also the hard-failure detail id. The text is prefixed so a
        // reader can tell them apart, but a caller keying on the message id
        // alone would read this success as a failure. A dedicated warning id is
        // a message-catalog change and is still not smuggled into this slice.
        if (!write_err.empty()) {
            cli::cmdout::print_prefixed_message("REPLACE", dottalk::helpdata::MessageId::ReplaceOneIndexWarning,
                {{"detail", write_err}});
        }

        if (Settings::instance().talk_on.load()) {
            if (buffered) {
                cli::cmdout::print_prefixed_message(
                    "REPLACE",
                    dottalk::helpdata::MessageId::ReplaceBufferedFieldRecordText,
                    {{"field", std::to_string(field1)}, {"recno", std::to_string(rn)}});
            } else {
                cli::cmdout::print_prefixed_message(
                    "REPLACE",
                    dottalk::helpdata::MessageId::ReplaceReplacedFieldRecordText,
                    {{"field", std::to_string(field1)}, {"recno", std::to_string(A.recno64())}});
            }
        }
    } catch (const std::exception& e) {
        cli::cmdout::print_prefixed_message(
            "REPLACE",
            dottalk::helpdata::MessageId::ReplaceWriteFailedDetailText,
            {{"detail", e.what()}});
    } catch (...) {
        cli::cmdout::print_prefixed_message(
            "REPLACE", dottalk::helpdata::MessageId::ReplaceWriteFailedText);
    }
}
