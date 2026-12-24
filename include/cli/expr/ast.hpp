// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace dottalk { namespace expr {

struct ExactDecimal;   // cli/expr/exact_decimal.hpp

// SQL NULL IN FLIGHT (AIF-169 item 4, 2026-11-28). An expression whose value is
// SQL NULL throws this rather than returning a string, because every string --
// "" included -- is a VALUE here: owner ruling 2026-11-28, "blank is a value,
// not NULL". What IS null today: an outer-join produced-absent cell (its
// exception derives from this), a NULL literal, a CASE with no matching WHEN and
// no ELSE, COALESCE over all-NULL arguments, and an aggregate over no
// contributing rows. Anything computed from a NULL is NULL, because the throw
// propagates; COALESCE and IS NULL are the two places that catch it. A predicate
// that throws it is UNKNOWN (SQLSEL's four-state seam). When x64 gains a stored
// null bit (DESIGN_X64_NATIVE_NULL_V1, R5) it becomes one more source of this
// throw, with no change in meaning. That happened in AIF-169 P3a: a SQLSEL
// TupleRow cell whose stored null bit is set (VFP or x64) throws this too.
struct SqlNull : std::runtime_error {
    explicit SqlNull(const std::string& what) : std::runtime_error(what) {}
};

struct RecordView {
    std::function<std::string(std::string_view)> get_field_str;
    std::function<std::optional<double>(std::string_view)> get_field_num;
    std::function<std::optional<char>(std::string_view)> get_field_type;

    // DQ-0250: true when the field's text was printed from a double (a
    // computed SQLSEL column), so two equal doubles are equal even where the
    // printed digits differ. Unset: only a B field is one.
    std::function<bool(std::string_view)> field_from_double;

    // ISNULL()'s accessor, and it is deliberately NOT a value accessor.
    //
    // A null field's value is the empty string. So is a blank field's. Every
    // accessor above therefore returns the SAME thing for both, which is why
    // ISNULL cannot be an ordinary function over an evaluated argument: it
    // would be handed "" and asked to distinguish null from blank, the one
    // question it exists to answer.
    //
    // nullopt means "no such field" and becomes an error at the call site,
    // matching how an unknown field behaves everywhere else. A field that
    // EXISTS but cannot be null answers false -- that is the true answer, not
    // an error. A row source that has no null concept at all leaves this unset,
    // and ISNULL() then refuses rather than answering "not null", because a
    // confident false here is a wrong answer that looks like a right one.
    std::function<std::optional<bool>(std::string_view)> get_field_is_null;
    // (AIF-169 P3a removed `field_null_unreadable`, IS NULL's refusal hook for
    // TupleRows that could not read a stored null bit. They read it now.)
};

struct Expr {
    virtual ~Expr() = default;
    virtual bool eval(const RecordView& rv) const = 0;

    // Allow expressions to return string results (DATEADD, DTOC, etc.)
    virtual std::string evalString(const RecordView& rv) const {
        // Default: convert bool result to ".T." / ".F." (FoxPro-ish)
        return eval(rv) ? ".T." : ".F.";
    }
};

struct LitString : Expr {
    std::string v;
    explicit LitString(std::string s) : v(std::move(s)) {}
    bool eval(const RecordView&) const override { return !v.empty(); }
    std::string evalString(const RecordView&) const override { return v; }
};

// How a number literal prints (eval.cpp).
std::string number_literal_text(double v, const std::string& written);

struct LitNumber : Expr {
    double v;
    // DQ-0250: the digits as written ("123456789012345672", "-0.5"), kept so a
    // comparison can be exact where a double cannot. A folded constant keeps
    // its exact digits too (0.1*3 is "0.3", DQ-0235); empty for a quotient
    // (1/3), which has only its double.
    std::string text;
    explicit LitNumber(double d) : v(d) {}
    LitNumber(double d, std::string written) : v(d), text(std::move(written)) {}
    bool eval(const RecordView&) const override { return v != 0.0; }
    // At least six decimals, more when the digits written have more.
    std::string evalString(const RecordView&) const override { return number_literal_text(v, text); }
};

struct LitBool : Expr {
    bool v;
    explicit LitBool(bool value) : v(value) {}
    bool eval(const RecordView&) const override { return v; }
    std::string evalString(const RecordView&) const override { return v ? ".T." : ".F."; }
};

struct FieldRef : Expr {
    std::string name;
    explicit FieldRef(std::string n) : name(std::move(n)) {}
    bool eval(const RecordView& rv) const override;
    std::string evalString(const RecordView& rv) const override;
};

struct FunctionCall : Expr {
    std::string name;
    std::vector<std::unique_ptr<Expr>> args;
    FunctionCall(std::string n, std::vector<std::unique_ptr<Expr>> a)
        : name(std::move(n)), args(std::move(a)) {}
    bool eval(const RecordView& rv) const override;
    std::string evalString(const RecordView& rv) const override;
    // DQ-0116 (2026-12-18 PT): set on the GOMONTH call the parser builds for
    // `x +/- INTERVAL n MONTH|YEAR`. On a date-time x the months move the date
    // part and the time is kept (SQL: timestamp + interval is a timestamp);
    // on anything else it is plain GOMONTH, as before.
    bool from_interval = false;
    // AIF-117: this is CAST(args[0] AS <number type>), which parses to ROUND
    // (whole and decimal types) or to a COALESCE of one (DOUBLE, REAL, FLOAT).
    // A blank args[0] gives NULL and a text that is no number refuses.
    bool from_cast = false;
};

enum class CmpOp { EQ, NE, LT, LE, GT, GE };

struct Cmp : Expr {
    std::unique_ptr<Expr> lhs, rhs;
    CmpOp op;
    Cmp(std::unique_ptr<Expr> L, CmpOp O, std::unique_ptr<Expr> R)
        : lhs(std::move(L)), rhs(std::move(R)), op(O) {}
    bool eval(const RecordView& rv) const override;
};

enum class BoolOp { AND, OR };

struct BoolBin : Expr {
    std::unique_ptr<Expr> lhs, rhs;
    BoolOp op;
    BoolBin(std::unique_ptr<Expr> L, BoolOp O, std::unique_ptr<Expr> R)
        : lhs(std::move(L)), rhs(std::move(R)), op(O) {}
    bool eval(const RecordView& rv) const override;
};

struct Not : Expr {
    std::unique_ptr<Expr> inner;
    explicit Not(std::unique_ptr<Expr> e) : inner(std::move(e)) {}
    bool eval(const RecordView& rv) const override;
};

// A native FOR / WHILE condition, VFP-style (owner ruling R5, 2026-11-28,
// DESIGN_X64_NATIVE_NULL_V1 section 9): NULL is carried through the
// expression, and a condition that comes out NULL is not true, so the row is
// not taken. AND / OR / NOT combine with the VFP (Kleene) tables: NULL AND
// .F. is .F., NULL OR .T. is .T., NOT NULL is NULL. A NULL arrives as a
// SqlNull throw from a record view built with sql_null = true (glue_xbase).
// Built 2026-12-19 PT (DQ for-null-compare); before it a stored NULL read as
// blank, so COUNT FOR C < 50 counted the NULL rows.
enum class Truth { False, True, Unknown };
Truth eval_truth(const Expr* e, const RecordView& rv);
inline bool eval_condition(const Expr* e, const RecordView& rv) {
    return eval_truth(e, rv) == Truth::True;
}

// ---------- Arithmetic ----------
enum class ArithOp { Add, Sub, Mul, Div };

struct Arith : Expr {
    std::unique_ptr<Expr> lhs, rhs;
    ArithOp op;
    Arith(std::unique_ptr<Expr> L, ArithOp O, std::unique_ptr<Expr> R)
        : lhs(std::move(L)), rhs(std::move(R)), op(O) {}
    bool   eval(const RecordView& rv) const override;
    double evalNumber(const RecordView& rv) const;

    // xBase: `+` and `-` over two CHARACTER operands are string operators,
    // not arithmetic. `+` concatenates as stored; `-` concatenates and moves
    // the left operand's trailing blanks to the end of the result. Until
    // 2026-11-28 evalString always returned the numeric sum, so
    // ALLTRIM(a) + ' ' + ALLTRIM(b) rendered 0.000000 in SQLSEL projection
    // and a bare 0 in the CALC fallback (AIF-169 F1; NULLASSERT NL_P2 note).
    // Character-ness is decided from operand TYPES (string literal, C/M/V
    // field, character-returning builtin, or a nested character Arith),
    // never from the values, so a C field holding "12" still concatenates.
    // Character + LOGICAL joins, the logical rendered .T. or .F. (the scalar
    // '?' path already did this). Any other mix of one character operand
    // with a non-character one under + or - refuses with an
    // "operator/operand type mismatch" error; until 2026-11-29 it was read
    // as a number and a '?' marker printed a bare 0 (AIF-169 marker line).
    bool is_character(const RecordView& rv) const;
    std::string evalString(const RecordView& rv) const override;

    // xBase date arithmetic (AIF-169 Q-D1, owner 2026-11-28), decided from
    // operand TYPES like the character rule above. A date operand is a D field
    // or the result of CTOD, DATE, TODAY, DATEADD or GOMONTH (or a nested date
    // Arith). date - date is whole days; date +/- number and number + date are
    // a date. ISO text is NOT a date: wrap it in CTOD(). A blank or unreadable
    // date refuses (owner ruling on the card: refuse with a clear error), as do
    // date + date, number - date, a fractional day count and * or / on a date.
    // Until this change D - D subtracted the stored YYYYMMDD numbers.
    //
    // DQ-0116 (2026-12-18 PT): interval_unit is set when the parser built this
    // node from `x +/- INTERVAL n DAY|HOUR|MINUTE|SECOND` ('D', 'h', 'm', 's').
    // When x is a date-time (a T field, TIMESTAMP '..', NOW(), UNOW(),
    // DATETIME(), UDATETIME() or another such interval), date_kind is Stamp:
    // the YYYYMMDDhhmmss value moves by that many days/hours/minutes/seconds
    // and stays a date-time. Until this change NOW() - INTERVAL 1 DAY took 1
    // from the 14-digit number (one second earlier). On a date, DAY is the
    // date arithmetic above, unchanged; HOUR/MINUTE/SECOND on a date refuse.
    char interval_unit = 0;
    enum class DateArith { None, Days, Date, Stamp };
    DateArith date_kind(const RecordView& rv) const;
};

// ---------- Exact decimals (DQ-0235 step 1, owner "approved" 2026-12-22 PT) ----------
// The exact value of e, or false when it only has a double. Exact: a number as
// written, an N, Y or I field, ROUND and CAST AS DECIMAL / INT, + - * over
// exact operands, and CASE / COALESCE when the value they take is exact. F and
// B fields, quotients and every other function are floating point, and a
// floating operand makes the result floating. Past 38 digits this throws
// ExactOverflow. The values above go through here on their own (evalNumber,
// evalString), so a caller needs it only to keep the digits.
bool exact_number(const RecordView& rv, const Expr* e, ExactDecimal& out);

// The same question asked of the types alone, for a computed column's header:
// true when every row's value of e is exact.
bool exact_number_type(const RecordView& rv, const Expr* e);

// DQ-0116: true when e is an INTERVAL shift (an interval Arith or an interval
// GOMONTH) whose base is a date-time, so its value is a date-time
// YYYYMMDDhhmmss. SQLSEL projection types such a column T.
bool interval_yields_datetime(const RecordView& rv, const Expr* e);

// ---------- SQL predicate words (TPC-H gaps round A, 2026-12-11) ----------
// DATE 'YYYY-MM-DD' (SQL). Its value is the house date text YYYYMMDD, the
// same text a D field yields, so it compares and does date arithmetic like a
// D field (expr_is_date knows it).
struct LitDate : LitString {
    explicit LitDate(std::string yyyymmdd) : LitString(std::move(yyyymmdd)) {}
};

// TIMESTAMP 'YYYY-MM-DD hh:mm:ss[.fff][zone]' (SQL; OI-085, 2026-12-15). Its
// value is the house T-field text YYYYMMDDhhmmss in UTC (owner T-field ruling
// 2026-12-04: no zone = UTC, an offset converts), plus '.fff' when the
// literal has a non-zero fraction. It compares as
// written, so a fraction finer than a millisecond equals no T field value.
// It compares like a T field (expr_is_datetime knows it).
struct LitDateTime : LitString {
    explicit LitDateTime(std::string stamp) : LitString(std::move(stamp)) {}
};

// <operand> [NOT] IN (a, b, ...). Each item compares as '=' does. SQL
// three-valued: no match but a NULL item (or a NULL operand) is UNKNOWN.
struct InList : Expr {
    std::unique_ptr<Expr> operand;
    std::vector<std::unique_ptr<Expr>> items;
    bool negated = false;
    // Re-profile round (2026-12-11): when every item is a constant with a
    // number (a number, or a date literal's YYYYMMDD), the parser fills this
    // set once and a field operand that reads as a number is looked up in it
    // instead of compared item by item. The answer is the linear walk's:
    // that walk compares two numbers with == as well. Filled before any
    // evaluation (parallel scans share the node read-only).
    bool numeric_set = false;
    std::unordered_set<double> numbers;
    bool eval(const RecordView& rv) const override;
};

// <operand> [NOT] BETWEEN low AND high: operand >= low AND operand <= high,
// each comparison as the '>=' / '<=' operators do, three-valued.
struct Between : Expr {
    std::unique_ptr<Expr> operand, low, high;
    bool negated = false;
    bool eval(const RecordView& rv) const override;
};

// <operand> [NOT] LIKE <pattern>: SQL wildcards, % any run, _ one character.
// The operand's trailing blanks are ignored (a C field is blank-padded);
// letter case follows the same rule as '=' (SET CASE).
struct Like : Expr {
    std::unique_ptr<Expr> operand, pattern;
    bool negated = false;
    // SQL `LIKE p ESCAPE 'c'` (OI-069, 2026-12-15): c before %, _ or c makes it
    // literal. 0 = no ESCAPE clause.
    char escape = 0;
    bool eval(const RecordView& rv) const override;
};

// INTERVAL n DAY|MONTH|YEAR. Only meaningful as the right operand of + or -
// on a date; the parser folds it away there, so evaluating one is an error.
struct IntervalLit : Expr {
    double amount = 0.0;
    char unit = 'D';   // D, M or Y; h, m, s (HOUR, MINUTE, SECOND; DQ-0116)
    bool eval(const RecordView&) const override;
};

// ---------- SQL NULL surface (AIF-169 item 4) ----------
// NULL / .NULL. as an expression. Its value is SQL NULL: evaluating it throws.
struct LitNull : Expr {
    bool eval(const RecordView&) const override { throw SqlNull("NULL"); }
    std::string evalString(const RecordView&) const override { throw SqlNull("NULL"); }
};

// <operand> IS [NOT] NULL. Always TRUE or FALSE, never UNKNOWN (SQL). A blank
// is a value, so IS NULL is FALSE for it.
struct IsNullTest : Expr {
    std::unique_ptr<Expr> operand;
    bool negated;
    IsNullTest(std::unique_ptr<Expr> o, bool n) : operand(std::move(o)), negated(n) {}
    bool eval(const RecordView& rv) const override;
};

// CASE [subject] WHEN a THEN x ... [ELSE y] END. Searched form when subject is
// null. A WHEN that is UNKNOWN (NULL) is not taken; a simple-CASE NULL subject
// matches nothing. No matching WHEN and no ELSE gives NULL.
struct CaseExpr : Expr {
    std::unique_ptr<Expr> subject;
    std::vector<std::pair<std::unique_ptr<Expr>, std::unique_ptr<Expr>>> arms;
    std::unique_ptr<Expr> otherwise;
    // The branch this row takes, or nullptr for a NULL result.
    const Expr* select(const RecordView& rv) const;
    bool eval(const RecordView& rv) const override;
    std::string evalString(const RecordView& rv) const override;
};

// ---------- Name check (2026-12-12, owner card "A + B + C") ----------
// True when the row answers to `name`: a field, or a name the row view
// answers itself (RECNO, DELETED, EOF, ...). It uses the row view's own
// lookup, so whatever an expression can read today still reads. Only an
// unknown name throws inside, and it is caught here.
bool row_knows_name(const RecordView& rv, const std::string& name);

// The first field name in `e` that the row does not answer to, walking every
// node kind (function arguments, CASE arms, IN items ...). Empty when every
// name is known. Lets a caller refuse an unknown name ONCE, before any row is
// read, the way VFP does ("Variable 'X' is not found", SQL error 1806).
std::optional<std::string> first_unknown_name(const Expr* e, const RecordView& rv);

// Calls `fn` on the name of every field reference in `e`, walking the same
// node kinds as first_unknown_name; `fn` may change the name. Lets a caller
// settle a qualified name (T.FIELD) once, before any row is read (DQ-0234).
void for_each_field_name(Expr* e, const std::function<void(std::string&)>& fn);

}} // namespace dottalk::expr
