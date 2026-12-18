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
//   No OS record locking occurs here; COMMIT owns locking.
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
//
// examples:
//   REPLACE LNAME WITH "Smith"
//   REPLACE 3 WITH TODAY
//   REPLACE NOTES WITH "updated memo text"
//   REPLACE VNAME WITH NULL
//
// notes:
//   REPLACE has no FOR or WHILE clause (2026-12-15 PT): an unquoted FOR or WHILE
//   outside parentheses is refused and nothing is written (it used to be read as
//   part of the WITH value). Spec WRITE_FOR_REFUSE.
//   REPLACE requires an open table and a current record.
//   REPLACE resolves fields by standard field index/name rules.
//   RHS values pass through the expression/RHS evaluator and legacy string/date function handling.
//   X64 memo text is converted into stored object-id text before DBF storage.
//   Field values are validated and normalized before storage.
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
//   record_locking: immediate-write path relies on DbArea/write backend locking behavior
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
#include "cli/field_store_validation.hpp"
#include "cli/cli_currency.hpp"
#include "cli/command_output.hpp"

#include "cli/expr/fn_string.hpp"
#include "cli/expr/fn_date.hpp"
#include "cli/expr/rhs_eval.hpp"
#include "cli/expr/value_eval.hpp"

#include "memo/memo_auto.hpp"
#include "memo/memostore.hpp"

#include "workarea_util.hpp"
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
        if (!locked) throw std::runtime_error(err.empty() ? "lock failed" : err);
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


// The first FOR or WHILE word in `text` that stands outside quotes and
// parentheses, upper-cased, or "" when there is none. Quoted text and function
// arguments are skipped, so `WITH "FOR SALE"` and `WITH LEFT(X, 3)` are values.
static std::string unquoted_scope_keyword(const std::string& text) {
    int depth = 0;
    char quote = 0;
    std::string word;
    auto check = [&](const std::string& w) -> std::string {
        const std::string u = to_upper_copy(w);
        return (u == "FOR" || u == "WHILE") ? u : std::string{};
    };
    for (char c : text) {
        if (quote) { if (c == quote) quote = 0; continue; }
        if (c == '"' || c == '\'' || c == '[') {
            if (depth == 0) { if (auto k = check(word); !k.empty()) return k; }
            word.clear();
            quote = (c == '[') ? ']' : c;
            continue;
        }
        if (c == '(') { ++depth; word.clear(); continue; }
        if (c == ')') { if (depth > 0) --depth; word.clear(); continue; }
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') { word.push_back(c); continue; }
        if (depth == 0) { if (auto k = check(word); !k.empty()) return k; }
        word.clear();
    }
    if (depth == 0) return check(word);
    return {};
}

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
    if (to_upper_copy(with) != "WITH") {
        print_replace_usage();
        return;
    }

    std::getline(in, value_raw);
    value_raw = textio::trim(value_raw);

    // 2026-12-15 PT: REPLACE has no FOR or WHILE clause yet. Before this check
    // `REPLACE TOPICKEY WITH "X" FOR <pred>` took the whole tail as the value
    // and STORED the text `"X" FOR <pred>` in the field (measured on cloud
    // Linux). A FOR or WHILE word outside quotes and parentheses now refuses
    // before anything is written.
    if (const std::string kw = unquoted_scope_keyword(value_raw); !kw.empty()) {
        cli::cmdout::print_line("REPLACE: " + kw +
            " is not supported in REPLACE yet - refusing; nothing was written.");
        return;
    }

    const int fldIndex0 = xfg::resolve_field_index_std(A, field_name);
    if (fldIndex0 < 0) {
        cli::cmdout::print_prefixed_message(
            "REPLACE", dottalk::helpdata::MessageId::ReplaceFieldNotFoundText);
        return;
    }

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

    // ---- REPLACE <field> WITH NULL --------------------------------------
    //
    // Intercepted BEFORE the value pipeline, because a null is not a value: it
    // must not be evaluated, currency-normalized, memo-encoded or width-validated,
    // and every one of those steps would happily turn it into the string "NULL".
    // Both spellings are taken -- bare NULL and the FoxPro .NULL. -- for the same
    // reason APPEND BLANK is now routed: the spelling a FoxPro user types should
    // reach the thing it names.
    {
        const std::string nv = to_upper_copy(textio::trim(value_raw));
        if (nv == "NULL" || nv == ".NULL.") {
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
                                (null_err.empty() ? std::string("write failed")
                                                  : null_err) + "."}});
                return;
            }

            // A true return with a NON-EMPTY err means "record written, index NOT
            // maintained" -- replaceFieldStored's contract, inherited here because
            // both go through the same envelope. Say so rather than printing a
            // clean success over a stale index.
            if (!null_err.empty()) {
                cli::cmdout::print_prefixed_message(
                    "REPLACE", dottalk::helpdata::MessageId::ReplaceDetailText,
                    {{"detail", "NULL written, but the index was not maintained: " +
                                null_err + ". Treat the index as stale for this "
                                "field."}});
                return;
            }

            if (Settings::instance().talk_on.load()) {
                cli::cmdout::print_prefixed_message(
                    "REPLACE", dottalk::helpdata::MessageId::ReplaceDetailText,
                    {{"detail", "field " + std::to_string(field1) + " set to NULL"}});
            }
            return;
        }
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

    std::string user_value = value_raw;
    if (!blob_valued) {
        std::string err;
        const dottalk::expr::EvalValue ev =
            dottalk::expr::eval_rhs(&A, value_raw, &err);

        if (ev.kind != dottalk::expr::EvalValue::K_None) {
            switch (ev.kind) {
                case dottalk::expr::EvalValue::K_String:
                    user_value = ev.text;
                    break;

                case dottalk::expr::EvalValue::K_Number: {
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
        } else {
            std::string legacy_value;
            if (eval_legacy_replace_expr(A, value_raw, legacy_value)) {
                user_value = legacy_value;
            }
        }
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
                cli::cmdout::print_prefixed_message(
                    "REPLACE", dottalk::helpdata::MessageId::ReplaceDetailText,
                    {{"detail", (err.empty() ? std::string("the BLOB value could not be evaluated") : err) + "; nothing written."}});
                return;
            }
            if (!::cli::blob_object_for_bytes(A, field1, ev.text, stored_value, err)) {
                cli::cmdout::print_prefixed_message(
                    "REPLACE", dottalk::helpdata::MessageId::ReplaceDetailText,
                    {{"detail", "refused: " + err + "; nothing written."}});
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
    if (!dottalk::fieldstore::validate_and_normalize(
            A, field1, stored_value, validate_err)) {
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
                {{"detail", (write_err.empty() ? std::string("write failed") : write_err) + "."}});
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
            cli::cmdout::print_prefixed_message(
                "REPLACE",
                dottalk::helpdata::MessageId::ReplaceDetailText,
                {{"detail", "record written, but " + write_err +
                            "; REINDEX/REBUILD needed."}});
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
                    {{"field", std::to_string(field1)}, {"recno", std::to_string(A.recno())}});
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
