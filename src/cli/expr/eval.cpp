// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: expression evaluator: values, operators ($, LIKE ESCAPE), date/datetime compares, functions
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "cli/expr/ast.hpp"
#include "cli/expr/eval.hpp"
#include "cli/expr/exact_decimal.hpp"
#include "cli/expr/exact_number.hpp"
#include "cli/expr/text_compare.hpp"
#include "predicate_eval.hpp"
#include "cli/expr/fn_string.hpp"
#include "cli/expr/fn_date.hpp"
#include "cli/expr/fn_numeric.hpp"
#include "cli/expr/fn_error.hpp"
#include "cli/expr/fn_custom.hpp"
#include "date/date_arith.hpp"
#include "date/date_utils.hpp"
#include "cli/iso_datetime.hpp"
#include <cmath>
#include <typeinfo>
#include <cstdio>
#include <cstdlib>

#include <cctype>
#include <optional>
#include <string>
#include <stdexcept>
#include <vector>

using namespace dottalk::expr;

static bool expression_case_sensitive() {
#ifdef SQLSEL_CORE_ONLY
    return false; // Standalone v1 fixed comparison policy; no SET/global shell state.
#else
    return predx::get_case_sensitive();
#endif
}

// A field standing alone as a condition. A logical field is its own value
// (AIF-117: it was read as "not blank", so F counted as true and FOR
// ACTIVE took every row). A blank logical is false, as in FoxPro; a stored NULL
// throws SqlNull out of the accessor. A number is true when it is not zero, as
// QTY + 0 always was; blank is false. Every other type: true when not blank.
bool FieldRef::eval(const RecordView& rv) const {
  if (!rv.get_field_str) return false;
  auto s = rv.get_field_str(name);
  if (rv.get_field_type) {
    const auto type = rv.get_field_type(name);
    if (type && (*type == 'L' || *type == 'l')) {
      // T / Y as stored in the table, .T. / TRUE / 1 as a computed cell prints.
      const auto first = s.find_first_not_of(" \t.");
      if (first == std::string::npos) return false;
      const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(s[first])));
      return c == 'T' || c == 'Y' || c == '1';
    }
    const char kind = type ? static_cast<char>(std::toupper(static_cast<unsigned char>(*type))) : ' ';
    if (kind == 'N' || kind == 'F' || kind == 'B' || kind == 'I' || kind == 'Y') {
      const auto number = to_number(s);
      return number && *number != 0.0;
    }
  }
  for (char ch: s) {
    if (!std::isspace(static_cast<unsigned char>(ch))) return true;
  }
  return false;
}

std::string FieldRef::evalString(const RecordView& rv) const {
  if (!rv.get_field_str) throw std::runtime_error("field accessor unavailable");
  return rv.get_field_str(name);
}

namespace {

std::string upper_name(std::string s) {
  for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return s;
}

const BuiltinFnSpec* find_builtin(const std::string& name) {
  const auto find = [&](const BuiltinFnSpec* specs, std::size_t count) -> const BuiltinFnSpec* {
    for (std::size_t i = 0; i < count; ++i) if (name == specs[i].name) return &specs[i];
    return nullptr;
  };
  if (const auto* p = find(string_fn_specs(), string_fn_specs_count())) return p;
  if (const auto* p = find(date_fn_specs(), date_fn_specs_count())) return p;
  if (const auto* p = find(numeric_fn_specs(), numeric_fn_specs_count())) return p;
  return find(error_fn_specs(), error_fn_specs_count());
}

bool logical_text(const std::string& raw, bool& out) {
  std::string s = upper_name(raw);
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
  if (s == ".T." || s == "T" || s == "TRUE" || s == "1") { out = true; return true; }
  if (s == ".F." || s == "F" || s == "FALSE" || s == "0" || s.empty()) { out = false; return true; }
  return false;
}

} // namespace


// ---------- INTERVAL on date-times (DQ-0116, 2026-12-18 PT) ----------
// SQL: a timestamp plus or minus an interval is a timestamp. The parser marks
// the Arith (DAY/HOUR/MINUTE/SECOND) or GOMONTH (MONTH/YEAR) node it builds
// from an INTERVAL; these helpers decide, per row, whether its base is a
// date-time, and move the YYYYMMDDhhmmss value by calendar fields. Whole days
// and months move the date part and keep the clock time, so the result is the
// same whether the stamp is local (NOW()) or UTC (a T field, UNOW()).
static std::string value_as_string(const RecordView& rv, const Expr* e);
namespace { void check_cast(const RecordView& rv, const FunctionCall* fn); }
namespace {
bool expr_is_datetime(const RecordView& rv, const Expr* e);

int month_days(int y, int m);

// A FOR condition reaches the parser after its constant calls were expanded
// to text (C0d/C0e, and the per-row expansion before them), so NOW() arrives
// as the bare number 20261218103000 and CTOD("2024-03-01") as 20240301. A
// number is never a valid INTERVAL operand in SQL, so an interval whose base
// is a whole number literal that reads as a valid YYYYMMDDhhmmss or YYYYMMDD
// takes it as that date-time or date. Returns 14, 8, or 0 (any other number).
int number_literal_moment(const Expr* e, std::string& text) {
  if (!e || typeid(*e) != typeid(LitNumber)) return 0;
  const double v = static_cast<const LitNumber*>(e)->v;
  if (!(v >= 10000101.0) || v != std::floor(v) || v >= 1e14) return 0;
  char buf[32];
  std::snprintf(buf, sizeof buf, "%.0f", v);
  const std::string t = buf;
  if (t.size() != 8 && t.size() != 14) return 0;
  const int y = std::stoi(t.substr(0, 4)), mo = std::stoi(t.substr(4, 2)), d = std::stoi(t.substr(6, 2));
  if (y < 1 || mo < 1 || mo > 12 || d < 1 || d > month_days(y, mo)) return 0;
  if (t.size() == 14 && (std::stoi(t.substr(8, 2)) > 23 || std::stoi(t.substr(10, 2)) > 59 ||
                         std::stoi(t.substr(12, 2)) > 59)) return 0;
  text = t;
  return static_cast<int>(t.size());
}

// The base value as text for shift_stamp (a number literal without ".000000").
std::string interval_base_text(const RecordView& rv, const Expr* e) {
  std::string t;
  if (number_literal_moment(e, t)) return t;
  return value_as_string(rv, e);
}

bool interval_base_is_datetime(const RecordView& rv, const Expr* e) {
  if (expr_is_datetime(rv, e)) return true;
  {
    std::string t;
    if (number_literal_moment(e, t) == 14) return true;
  }
  if (const auto* fn = dynamic_cast<const FunctionCall*>(e)) {
    const std::string n = upper_name(fn->name);
    if (n == "NOW" || n == "UNOW" || n == "DATETIME" || n == "UDATETIME") return true;
    if ((n == "COALESCE" || n == "NVL" || n == "IFNULL") && !fn->args.empty())
      return interval_base_is_datetime(rv, fn->args.front().get());
  }
  return false;
}

long long interval_whole_count(const RecordView& rv, const Expr* e);

int month_days(int y, int m) {
  static const int dm[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
  return (m == 2 && leap) ? 29 : dm[m - 1];
}

std::string shift_stamp(const std::string& raw, char unit, long long n) {
  std::string v = raw;
  while (!v.empty() && v.back() == ' ') v.pop_back();
  while (!v.empty() && v.front() == ' ') v.erase(v.begin());
  if (v.empty()) {
    throw std::runtime_error("date arithmetic on a blank date-time -- a blank has no point in "
                             "time; refusing");
  }
  std::string digits = v, frac;
  if (const auto dot = v.find('.'); dot != std::string::npos) {
    digits = v.substr(0, dot);
    frac = v.substr(dot);
  }
  bool ok = digits.size() == 14;
  for (char c : digits) ok = ok && std::isdigit(static_cast<unsigned char>(c));
  if (!ok) {
    throw std::runtime_error("date arithmetic: '" + v + "' is not a date-time YYYYMMDDhhmmss; refusing");
  }
  int y = std::stoi(digits.substr(0, 4)), mo = std::stoi(digits.substr(4, 2)), d = std::stoi(digits.substr(6, 2));
  long long secs = std::stoll(digits.substr(8, 2)) * 3600 + std::stoll(digits.substr(10, 2)) * 60 +
                   std::stoll(digits.substr(12, 2));
  std::string d8 = digits.substr(0, 8);
  if (unit == 'M') {
    long long months = static_cast<long long>(y) * 12 + (mo - 1) + n;
    long long ny = months >= 0 ? months / 12 : -((-months + 11) / 12);
    const int nm = static_cast<int>(months - ny * 12) + 1;
    if (ny < 1 || ny > 9999) throw std::runtime_error("date arithmetic: the result is out of range; refusing");
    y = static_cast<int>(ny);
    if (d > month_days(y, nm)) d = month_days(y, nm);
    char buf[40];
    std::snprintf(buf, sizeof buf, "%04d%02d%02d", y, nm, d);
    d8 = buf;
  } else {
    const long long unit_secs = unit == 'D' ? 86400 : unit == 'h' ? 3600 : unit == 'm' ? 60 : 1;
    secs += n * unit_secs;
    long long carry = secs >= 0 ? secs / 86400 : -((-secs + 86399) / 86400);
    secs -= carry * 86400;
    if (carry != 0) {
      if (carry > 4000000 || carry < -4000000)
        throw std::runtime_error("date arithmetic: the result is out of range; refusing");
      d8 = dottalk::date::add_days(d8, static_cast<int>(carry));
      if (d8.size() != 8) throw std::runtime_error("date arithmetic: the result is out of range; refusing");
    }
  }
  char tbuf[80];
  std::snprintf(tbuf, sizeof tbuf, "%02lld%02lld%02lld", secs / 3600, (secs / 60) % 60, secs % 60);
  return d8 + tbuf + frac;
}
} // namespace

bool dottalk::expr::interval_yields_datetime(const RecordView& rv, const Expr* e) {
  if (const auto* ar = dynamic_cast<const Arith*>(e))
    return ar->interval_unit && interval_base_is_datetime(rv, ar->lhs.get());
  if (const auto* fn = dynamic_cast<const FunctionCall*>(e))
    return fn->from_interval && fn->args.size() == 2 && interval_base_is_datetime(rv, fn->args[0].get());
  return false;
}

std::string FunctionCall::evalString(const RecordView& rv) const {
  const std::string fn = upper_name(name);
  check_cast(rv, this);
  // DQ-0116: GOMONTH built from `t +/- INTERVAL n MONTH|YEAR` on a date-time.
  if (from_interval && args.size() == 2 && interval_base_is_datetime(rv, args[0].get())) {
    return shift_stamp(interval_base_text(rv, args[0].get()), 'M', interval_whole_count(rv, args[1].get()));
  }
  if (fn == "DELETED" || fn == "RECNO" || fn == "RECCOUNT" ||
      fn == "EOF" || fn == "BOF" || fn == "FOUND") {
    if (!args.empty()) throw std::runtime_error(fn + "() takes no arguments");
    if (!rv.get_field_str) throw std::runtime_error(fn + "() is unavailable");
    return rv.get_field_str(fn);
  }

  // ISNULL(<field>) -- THE ARGUMENT IS NOT EVALUATED, AND THAT IS THE POINT.
  //
  // Handled here, before the generic argument loop below, for the same reason
  // DELETED() is: it asks about the ROW rather than about a value. But it is
  // stricter than DELETED, because evaluating its argument would DESTROY the
  // information it needs -- a null field and a blank field both evaluate to the
  // empty string, so by the time a normal function received its argument the
  // distinction would already be gone.
  //
  // The argument must therefore be a bare FIELD REFERENCE. ISNULL("x"),
  // ISNULL(1+2) and ISNULL(UPPER(f)) are refused rather than silently answered,
  // because there is no honest answer to give: a literal is not a cell and has
  // no null bit.
  if (fn == "ISNULL") {
    if (args.size() != 1) {
      throw std::runtime_error("ISNULL() takes exactly one field name");
    }
    const auto* fref = dynamic_cast<const FieldRef*>(args[0].get());
    if (!fref) {
      throw std::runtime_error(
          "ISNULL() takes a field name, not an expression -- only a stored cell "
          "has a null bit");
    }
    if (!rv.get_field_is_null) {
      throw std::runtime_error(
          "ISNULL() is unavailable for this row source");
    }
    const std::optional<bool> answer = rv.get_field_is_null(fref->name);
    if (!answer) {
      throw std::runtime_error("ISNULL(): unknown field '" + fref->name + "'");
    }
    return *answer ? ".T." : ".F.";
  }

  // COALESCE(a, b, ...) -- the first argument that is not SQL NULL (AIF-169
  // item 4). NVL and IFNULL are the two-argument spellings other dialects use.
  // A blank is a value, so COALESCE('', 'x') is ''.
  if (fn == "COALESCE" || fn == "NVL" || fn == "IFNULL") {
    if (args.empty() || ((fn == "NVL" || fn == "IFNULL") && args.size() != 2)) {
      throw std::runtime_error(fn + "() received the wrong number of arguments");
    }
    for (const auto& arg : args) {
      try { return arg->evalString(rv); } catch (const SqlNull&) {}
    }
    throw SqlNull(fn + "(): every argument is NULL");
  }
  // DQ-0235: ROUND, and the ROUND that CAST AS DECIMAL / INT parses to, rounds
  // the digits. std::round(1.005 * 100) / 100 gave 1, since the double 1.005
  // is a little below it.
  if (fn == "ROUND") {
    ExactDecimal exact;
    if (exact_number(rv, this, exact)) return exact_to_text(exact);
  }
  std::vector<std::string> argv;
  argv.reserve(args.size());
  for (const auto& arg : args) argv.push_back(arg->evalString(rv));

  if (const auto* spec = find_builtin(fn)) {
    const int argc = static_cast<int>(argv.size());
    if (argc < spec->minArgs || argc > spec->maxArgs) {
      throw std::runtime_error(fn + "() received the wrong number of arguments");
    }
    return spec->eval(argv);
  }
#ifndef SQLSEL_CORE_ONLY
  if (const auto* custom = find_custom_fn(fn)) {
    const int argc = static_cast<int>(argv.size());
    if (argc < custom->minArgs || argc > custom->maxArgs) {
      throw std::runtime_error(fn + "() received the wrong number of arguments");
    }
    return custom->eval(argv);
  }
  if (any_user_fn() && find_user_fn(fn))   // AIF-218 FQ3
    throw std::runtime_error(refuse_user_call(fn, "this expression"));
#endif
  throw std::runtime_error("unknown function '" + name + "'");
}

bool FunctionCall::eval(const RecordView& rv) const {
  const std::string result = evalString(rv);
  bool logical = false;
  if (logical_text(result, logical)) return logical;
  if (const auto number = to_number(result)) return *number != 0.0;
  return !result.empty();
}

static std::string value_as_string(const RecordView& rv, const Expr* e) {
  if (auto fr = dynamic_cast<const FieldRef*>(e)) {
    if (rv.get_field_str) return rv.get_field_str(fr->name);
    return {};
  }
  if (auto ls = dynamic_cast<const LitString*>(e)) return ls->v;
  if (auto ln = dynamic_cast<const LitNumber*>(e)) return ln->evalString(rv);
  if (auto lb = dynamic_cast<const LitBool*>(e)) return lb->v ? ".T." : ".F.";
  return e->evalString(rv);
}

static std::optional<double> value_as_number(const RecordView& rv, const Expr* e) {
  if (auto ln = dynamic_cast<const LitNumber*>(e)) return ln->v;
  if (auto lb = dynamic_cast<const LitBool*>(e)) return lb->v ? 1.0 : 0.0;
  if (auto fr = dynamic_cast<const FieldRef*>(e)) {
    if (rv.get_field_num) {
      const std::optional<double> n = rv.get_field_num(fr->name);
      // Unknown-name fix (2026-12-12, owner card "A + B + C"): "no number"
      // meant both "this field is blank or holds text" and "there is no such
      // field", and arithmetic read both as 0, so `NOSUCH + 1` printed 1 per
      // row. A blank N field still reads as 0 (VFP); an unknown name refuses.
      // The check runs only on the no-number path and costs one name lookup.
      if (!n && !dottalk::expr::row_knows_name(rv, fr->name)) {
        throw std::runtime_error("unknown field '" + fr->name + "'");
      }
      return n;
    }
    if (rv.get_field_str) return to_number(rv.get_field_str(fr->name));
    return std::nullopt;
  }
  if (auto ls = dynamic_cast<const LitString*>(e)) return to_number(ls->v);
  if (auto ar = dynamic_cast<const Arith*>(e)) {
    if (ar->is_character(rv)) return std::nullopt;   // string `+`/`-` (AIF-169 F1)
    return ar->evalNumber(rv);
  }
  if (dynamic_cast<const LitNull*>(e)) throw SqlNull("NULL");
  if (auto ce = dynamic_cast<const CaseExpr*>(e)) {
    const Expr* chosen = ce->select(rv);
    if (!chosen) throw SqlNull("CASE matched no WHEN and has no ELSE");
    return value_as_number(rv, chosen);
  }
  if (auto fn = dynamic_cast<const FunctionCall*>(e)) {
    const std::string name = upper_name(fn->name);
    if (name == "COALESCE" || name == "NVL" || name == "IFNULL") {
      check_cast(rv, fn);
      for (const auto& arg : fn->args) {
        try {
          (void)value_as_string(rv, arg.get());
          return value_as_number(rv, arg.get());
        } catch (const SqlNull&) {}
      }
      throw SqlNull(name + "(): every argument is NULL");
    }
    return to_number(fn->evalString(rv));
  }
  return std::nullopt;
}

static std::optional<char> field_type(const RecordView& rv, const Expr* e) {
  const auto* fr = dynamic_cast<const FieldRef*>(e);
  if (!fr || !rv.get_field_type) return std::nullopt;
  return rv.get_field_type(fr->name);
}

// ---------- Exact decimals (DQ-0235 step 1) ----------
std::string dottalk::expr::number_literal_text(double v, const std::string& written) {
  if (is_plain_number_text(written)) {
    ExactDecimal exact;
    return parse_exact_decimal(written, exact) ? exact_to_text(exact, 6) : written;
  }
  return std::to_string(v);
}

namespace {
// N, Y and I store decimal digits; F and B stay floating point (rule 1). A
// column SQLSEL printed from a double is a double whatever its type says.
bool field_is_exact(const RecordView& rv, const FieldRef* fr) {
  if (!rv.get_field_type) return false;
  const auto t = rv.get_field_type(fr->name);
  if (!t) return false;
  const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(*t)));
  if (c != 'N' && c != 'Y' && c != 'I') return false;
  return !(rv.field_from_double && rv.field_from_double(fr->name));
}

// CAST to a number type: a blank has no value, and a text that is no number has
// no answer (AIF-117). Arithmetic over numbers is always a number.
void check_cast(const RecordView& rv, const FunctionCall* fn) {
  if (!fn->from_cast || div0_gives_zero()) return;
  const Expr* operand = fn->args.front().get();
  if (const auto* ar = dynamic_cast<const Arith*>(operand); ar && !ar->is_character(rv)) return;
  const std::string text = value_as_string(rv, operand);
  const auto first = text.find_first_not_of(' ');
  if (first == std::string::npos) throw SqlNull("CAST of a blank");
  const std::string word = text.substr(first, text.find_last_not_of(' ') - first + 1);
  if (is_plain_number_text(word)) return;
  // 1e5 is a number; stod's inf, nan and 0x10 are not.
  std::size_t used = 0;
  if (word.find_first_not_of("0123456789+-.eE") == std::string::npos) {
    try { (void)std::stod(word, &used); } catch (const std::exception&) { used = 0; }
  }
  if (used != word.size()) throw NotANumber(word);
}

bool is_coalesce(const std::string& fn) { return fn == "COALESCE" || fn == "NVL" || fn == "IFNULL"; }

// ROUND's first argument: its exact value, or a floating value read at 15
// digits (rule 4), or a text that is a number.
bool round_operand(const RecordView& rv, const Expr* e, ExactDecimal& out) {
  if (exact_number(rv, e, out)) return true;
  const auto* ar = dynamic_cast<const Arith*>(e);
  bool number = ar && !ar->is_character(rv) && ar->date_kind(rv) == Arith::DateArith::None;
  if (const auto t = field_type(rv, e)) {
    const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(*t)));
    number = c == 'N' || c == 'F' || c == 'B' || c == 'Y' || c == 'I';
  }
  if (number || dynamic_cast<const LitNumber*>(e)) {
    const auto v = value_as_number(rv, e);
    return exact_from_double(v.value_or(0.0), out);
  }
  return parse_exact_decimal(value_as_string(rv, e), out);
}
} // namespace

bool dottalk::expr::exact_number(const RecordView& rv, const Expr* e, ExactDecimal& out) {
  if (const auto* fr = dynamic_cast<const FieldRef*>(e)) {
    if (!rv.get_field_str || !field_is_exact(rv, fr)) return false;
    const std::string text = rv.get_field_str(fr->name);
    if (parse_exact_decimal(text, out)) return true;
    // A blank number reads as 0 in arithmetic (VFP), as value_as_number does.
    if (text.find_first_not_of(' ') != std::string::npos) return false;
    out = ExactDecimal{};
    return true;
  }
  if (const auto* ln = dynamic_cast<const LitNumber*>(e)) {
    if (!is_plain_number_text(ln->text)) return false;   // a quotient, or 1e5
    if (!parse_exact_decimal(ln->text, out)) throw ExactOverflow();
    return true;
  }
  if (const auto* ar = dynamic_cast<const Arith*>(e)) {
    // Two exact operands are numbers, so no date or character rule applies;
    // only an INTERVAL shift may start from a number literal.
    if (ar->op == ArithOp::Div || ar->interval_unit) return false;
    ExactDecimal l, r;
    if (!exact_number(rv, ar->lhs.get(), l) || !exact_number(rv, ar->rhs.get(), r)) return false;
    out = ar->op == ArithOp::Add ? exact_add(l, r) : ar->op == ArithOp::Sub ? exact_sub(l, r) : exact_mul(l, r);
    return true;
  }
  if (const auto* ce = dynamic_cast<const CaseExpr*>(e)) {
    const Expr* chosen = ce->select(rv);
    if (!chosen) throw SqlNull("CASE matched no WHEN and has no ELSE");
    return exact_number(rv, chosen, out);
  }
  if (const auto* fn = dynamic_cast<const FunctionCall*>(e)) {
    check_cast(rv, fn);
    const std::string name = upper_name(fn->name);
    if (name == "ROUND" && (fn->args.size() == 1 || fn->args.size() == 2)) {
      if (!round_operand(rv, fn->args[0].get(), out)) return false;
      double places = 0.0;
      if (fn->args.size() == 2) places = value_as_number(rv, fn->args[1].get()).value_or(0.0);
      if (!std::isfinite(places)) return false;
      if (places < 100.0) out = exact_round(out, places > -100.0 ? static_cast<int>(places) : -100);
      return true;
    }
    if (is_coalesce(name)) {
      for (const auto& arg : fn->args) {
        try {
          (void)value_as_string(rv, arg.get());
          return exact_number(rv, arg.get(), out);
        } catch (const SqlNull&) {}
      }
      throw SqlNull(name + "(): every argument is NULL");
    }
  }
  return false;
}

bool dottalk::expr::exact_number_type(const RecordView& rv, const Expr* e) {
  if (const auto* fr = dynamic_cast<const FieldRef*>(e)) return field_is_exact(rv, fr);
  if (const auto* ln = dynamic_cast<const LitNumber*>(e)) return is_plain_number_text(ln->text);
  if (dynamic_cast<const LitNull*>(e)) return true;      // no value, so nothing inexact
  if (const auto* ar = dynamic_cast<const Arith*>(e)) {
    return ar->op != ArithOp::Div && !ar->interval_unit &&
           exact_number_type(rv, ar->lhs.get()) && exact_number_type(rv, ar->rhs.get());
  }
  if (const auto* ce = dynamic_cast<const CaseExpr*>(e)) {
    for (const auto& arm : ce->arms) if (!exact_number_type(rv, arm.second.get())) return false;
    return !ce->otherwise || exact_number_type(rv, ce->otherwise.get());
  }
  if (const auto* fn = dynamic_cast<const FunctionCall*>(e)) {
    const std::string name = upper_name(fn->name);
    if (name == "ROUND") return true;
    if (!is_coalesce(name)) return false;
    for (const auto& arg : fn->args) if (!exact_number_type(rv, arg.get())) return false;
    return true;
  }
  return false;
}

namespace {
bool expr_is_date(const RecordView& rv, const Expr* e);

// OI-080 (owner card 2026-12-11, "compares as date"): an ISO date text
// 'YYYY-MM-DD' compared with a date operand (a D field, DATE '...', CTOD()...)
// is read as that date. It used to compare as TEXT ('19950101' vs
// '1995-01-01'), which returned wrong rows with no warning.
bool iso_date_text(const std::string& v, std::string& yyyymmdd) {
  if (v.size() != 10 || v[4] != '-' || v[7] != '-') return false;
  for (std::size_t i : {0u, 1u, 2u, 3u, 5u, 6u, 8u, 9u}) {
    if (!std::isdigit(static_cast<unsigned char>(v[i]))) return false;
  }
  yyyymmdd = v.substr(0, 4) + v.substr(5, 2) + v.substr(8, 2);
  return true;
}
} // namespace

namespace {
// OI-085 (2026-12-15, comparison readiness): a T field (or a TIMESTAMP
// literal) compared with anything date-like is compared as a point in time.
// Before this, the T text YYYYMMDDhhmmss met ISO text or a D value's
// YYYYMMDD as plain numbers or text and returned wrong rows with no warning:
// `t >= '2005-01-03 00:00:00'` and `t >= DATE '2005-01-03'` both matched
// every row.
bool expr_is_datetime(const RecordView& rv, const Expr* e) {
  if (dynamic_cast<const LitDateTime*>(e)) return true;
  if (dynamic_cast<const FieldRef*>(e)) {
    const auto t = field_type(rv, e);
    return t && std::toupper(static_cast<unsigned char>(*t)) == 'T';
  }
  // DQ-0116: an INTERVAL moved date-time compares as a point in time.
  if (dynamic_cast<const Arith*>(e) || dynamic_cast<const FunctionCall*>(e))
    return dottalk::expr::interval_yields_datetime(rv, e);
  return false;
}

// DQ-0250 step 1 (2026-12-22 PT, ruling MS-d): two stamps are compared as
// text, which is their order in time: fourteen digits, then the fraction
// without trailing zeros. As doubles, 1,000 milliseconds of one second were
// 257 values.
std::string without_zero_fraction(std::string stamp) {
  if (stamp.find('.') != std::string::npos) {
    while (stamp.back() == '0') stamp.pop_back();
    if (stamp.back() == '.') stamp.pop_back();
  }
  return stamp;
}

// The comparable value of one side, as the text YYYYMMDDhhmmss[.f]. Empty
// for a blank value (the old comparison decides blanks, unchanged). A
// literal that cannot be a date or time refuses instead of comparing as
// text: that silent text comparison is the bug.
std::optional<std::string> datetime_key(const RecordView& rv, const Expr* e) {
  if (const auto* lt = dynamic_cast<const LitDateTime*>(e)) return without_zero_fraction(lt->v);
  const auto blank = [](const std::string& v) { return v.find_first_not_of(' ') == std::string::npos; };
  if (expr_is_datetime(rv, e)) {
    const std::string v = value_as_string(rv, e);
    if (blank(v)) return std::nullopt;
    std::string stamp, why;
    if (sqlsel::iso_compare_stamp(v, stamp, why) == sqlsel::IsoDatetime::Converted) return without_zero_fraction(stamp);
    return std::nullopt;
  }
  if (expr_is_date(rv, e)) {
    const std::string v = value_as_string(rv, e);
    if (blank(v)) return std::nullopt;
    std::string stamp, why;
    if (sqlsel::iso_compare_stamp(v, stamp, why) == sqlsel::IsoDatetime::Converted) return without_zero_fraction(stamp);
    return std::nullopt;
  }
  if (const auto* ls = dynamic_cast<const LitString*>(e)) {
    if (blank(ls->v)) return std::nullopt;
    std::string stamp, why;
    switch (sqlsel::iso_compare_stamp(ls->v, stamp, why)) {
      case sqlsel::IsoDatetime::Converted: return without_zero_fraction(stamp);
      case sqlsel::IsoDatetime::Refused:
        throw std::runtime_error("'" + ls->v + "' is not a valid date-time: " + why);
      case sqlsel::IsoDatetime::NotIso:
        break;
    }
    throw std::runtime_error("cannot compare a date-time with '" + ls->v +
                             "': write 'YYYY-MM-DD hh:mm:ss[.mmm]', TIMESTAMP '...' or 'YYYYMMDDhhmmss[.mmm]'");
  }
  const std::string v = value_as_string(rv, e);
  if (blank(v)) return std::nullopt;
  std::string stamp, why;
  if (sqlsel::iso_compare_stamp(v, stamp, why) == sqlsel::IsoDatetime::Converted) return without_zero_fraction(stamp);
  return std::nullopt;
}

// 2026-12-31 PT: a date (D field, DATE '...', CTOD()...) compared with
// date-AND-TIME text is that date at midnight against that moment. iso_date_text
// takes only 'YYYY-MM-DD', so '2024-12-31 23:59:59' used to compare as TEXT
// ('20240720' vs '2024-12-31 ...'): wrong rows, no warning. Text of any other
// shape is not claimed here.
bool date_meets_datetime_text(const RecordView& rv, const Expr* date, const Expr* text) {
  const auto* ls = dynamic_cast<const LitString*>(text);
  if (!ls || ls->v.size() < 14 || dynamic_cast<const LitDate*>(text) || !expr_is_date(rv, date)) return false;
  std::string stamp, why;
  return sqlsel::iso_compare_stamp(ls->v, stamp, why) != sqlsel::IsoDatetime::NotIso;
}
} // namespace

namespace {
bool expr_is_character(const RecordView& rv, const Expr* e);

// The operand's number as its own digits, when it has them: a literal as
// written, a field or character expression whose text is a plain number, or
// exact arithmetic (DQ-0235). False for a value that only exists as a double
// (B, a quotient, a computed column).
bool exact_number_text(const RecordView& rv, const Expr* e, std::string& out) {
  if (const auto* ln = dynamic_cast<const LitNumber*>(e)) out = ln->text;
  else if (const auto* fr = dynamic_cast<const FieldRef*>(e)) {
    const auto t = field_type(rv, e);
    if (t && std::toupper(static_cast<unsigned char>(*t)) == 'B') return false;
    if (rv.field_from_double && rv.field_from_double(fr->name)) return false;
    out = value_as_string(rv, e);
  } else if (expr_is_character(rv, e)) out = value_as_string(rv, e);
  else {
    ExactDecimal exact;
    if (!exact_number(rv, e, exact)) return false;
    out = exact_to_text(exact);
    return true;
  }
  const auto space = [](char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; };
  while (!out.empty() && space(out.back())) out.pop_back();
  std::size_t lead = 0;
  while (lead < out.size() && space(out[lead])) ++lead;
  out.erase(0, lead);
  return is_plain_number_text(out);
}

// True when the operand's own text is too short to hold more digits than a
// double keeps, so a tie of doubles needs no second look. Asked first because
// TPC-H Q06 ties on one row in six (DISCOUNT BETWEEN 0.05 AND 0.07).
bool is_short_number(const RecordView& rv, const Expr* e) {
  if (const auto* ln = dynamic_cast<const LitNumber*>(e)) return ln->text.size() <= kExactDoubleDigits;
  const auto* fr = dynamic_cast<const FieldRef*>(e);
  if (!fr || !rv.get_field_str) return false;
  const std::string text = rv.get_field_str(fr->name);
  const std::size_t first = text.find_first_not_of(' ');
  return first == std::string::npos || text.find_last_not_of(' ') - first < kExactDoubleDigits;
}
} // namespace

// The comparison behind every relational operator, IN and BETWEEN.
static bool compare_exprs(const RecordView& rv, const Expr* lhs_in, CmpOp op, const Expr* rhs_in) {
  const Expr* lhs = lhs_in;
  const Expr* rhs = rhs_in;
  if (expr_is_datetime(rv, lhs) || expr_is_datetime(rv, rhs) ||
      date_meets_datetime_text(rv, lhs, rhs) || date_meets_datetime_text(rv, rhs, lhs)) {
    const auto a = datetime_key(rv, lhs);
    const auto b = datetime_key(rv, rhs);
    if (a && b) {
      switch (op) {
        case CmpOp::EQ: return *a == *b;
        case CmpOp::NE: return *a != *b;
        case CmpOp::LT: return *a <  *b;
        case CmpOp::LE: return *a <= *b;
        case CmpOp::GT: return *a >  *b;
        case CmpOp::GE: return *a >= *b;
      }
    }
  }
  std::unique_ptr<LitDate> as_date;
  {
    std::string d8;
    const auto* ls = dynamic_cast<const LitString*>(lhs);
    const auto* rs = dynamic_cast<const LitString*>(rhs);
    if (rs && !dynamic_cast<const LitDate*>(rhs) && iso_date_text(rs->v, d8) && expr_is_date(rv, lhs)) {
      as_date = std::make_unique<LitDate>(d8);
      rhs = as_date.get();
    } else if (ls && !dynamic_cast<const LitDate*>(lhs) && iso_date_text(ls->v, d8) && expr_is_date(rv, rhs)) {
      as_date = std::make_unique<LitDate>(d8);
      lhs = as_date.get();
    }
  }
  // A numeric/date/logical field compared with a non-coercible string is a
  // type error, not a confident FALSE. This closes the shared wrong-answer
  // class recorded by AIF-074 before SQLsel adopts this evaluator.
  const auto lt = field_type(rv, lhs);
  const auto rt = field_type(rv, rhs);
  const auto incompatible_literal = [](std::optional<char> type, const Expr* other) {
    const auto* text = dynamic_cast<const LitString*>(other);
    if (!type || !text) return false;
    const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(*type)));
    return t == 'N' && !to_number(text->v).has_value();
  };
  if (incompatible_literal(lt, rhs) || incompatible_literal(rt, lhs)) {
    throw std::runtime_error("incompatible field/literal types in comparison");
  }

  auto ln = value_as_number(rv, lhs);
  auto rn = value_as_number(rv, rhs);
  if (ln && rn) {
    double a = *ln, b = *rn;
    // DQ-0250: different doubles always order their values rightly, but equal
    // ones can stand for different long values, so only a tie looks again.
    std::string at, bt;
    if (a == b && !(is_short_number(rv, rhs) && is_short_number(rv, lhs)) &&
        exact_number_text(rv, lhs, at) && exact_number_text(rv, rhs, bt) &&
        (plain_number_exceeds_double(at) || plain_number_exceeds_double(bt))) {
      a = compare_plain_numbers(at, bt);
      b = 0.0;
    }
    switch (op) {
      case CmpOp::EQ: return a == b;
      case CmpOp::NE: return a != b;
      case CmpOp::LT: return a <  b;
      case CmpOp::LE: return a <= b;
      case CmpOp::GT: return a >  b;
      case CmpOp::GE: return a >= b;
    }
  }

  std::string as = value_as_string(rv, lhs);
  std::string bs = value_as_string(rv, rhs);

  const bool case_on = expression_case_sensitive();
  const auto match = dottalk::expr::compare_text_values(as, bs);

  switch (op) {
    case CmpOp::EQ:
      return dottalk::expr::text_match_is_true(match, case_on);

    case CmpOp::NE:
      return !dottalk::expr::text_match_is_true(match, case_on);

    case CmpOp::LT:
    case CmpOp::LE:
    case CmpOp::GT:
    case CmpOp::GE: {
      const std::string lhs_exact = dottalk::expr::normalize_text_exact(as);
      const std::string rhs_exact = dottalk::expr::normalize_text_exact(bs);

      if (case_on) {
        if (op == CmpOp::LT) return lhs_exact <  rhs_exact;
        if (op == CmpOp::LE) return lhs_exact <= rhs_exact;
        if (op == CmpOp::GT) return lhs_exact >  rhs_exact;
        if (op == CmpOp::GE) return lhs_exact >= rhs_exact;
      } else {
        const std::string lhs_fold = dottalk::expr::normalize_text_folded(as);
        const std::string rhs_fold = dottalk::expr::normalize_text_folded(bs);

        if (op == CmpOp::LT) return lhs_fold <  rhs_fold;
        if (op == CmpOp::LE) return lhs_fold <= rhs_fold;
        if (op == CmpOp::GT) return lhs_fold >  rhs_fold;
        if (op == CmpOp::GE) return lhs_fold >= rhs_fold;
      }
    }
  }

  return false;
}

bool Cmp::eval(const RecordView& rv) const {
  return compare_exprs(rv, lhs.get(), op, rhs.get());
}

// ---------- SQL predicate words (TPC-H gaps round A, 2026-12-11) ----------
bool InList::eval(const RecordView& rv) const {
  if (numeric_set) {
    // Same answer as the walk below: with a number on both sides it compares
    // with ==. An operand that does not read as a number takes the walk.
    const std::optional<double> n = value_as_number(rv, operand.get());
    if (n) {
      if (numbers.count(*n == 0.0 ? 0.0 : *n) == 0) return negated;
      // A long operand can share an item's double without equalling it
      // (DQ-0250): the walk decides.
      std::string text;
      if (!exact_number_text(rv, operand.get(), text) || !plain_number_exceeds_double(text)) return !negated;
    }
  }
  // A NULL operand throws SqlNull out of the first comparison: UNKNOWN.
  bool saw_null = false;
  for (const auto& item : items) {
    try {
      if (compare_exprs(rv, operand.get(), CmpOp::EQ, item.get())) return !negated;
    } catch (const SqlNull&) {
      saw_null = true;   // a NULL operand or item: this comparison is UNKNOWN
    }
  }
  if (saw_null) throw SqlNull("IN list with NULL");
  return negated;
}

bool Between::eval(const RecordView& rv) const {
  // AND of two comparisons, three-valued; NOT BETWEEN negates the result.
  int lo = 0, hi = 0;   // 1 true, 0 false, -1 unknown
  try { lo = compare_exprs(rv, operand.get(), CmpOp::GE, low.get()) ? 1 : 0; }
  catch (const SqlNull&) { lo = -1; }
  if (lo == 0) return negated;
  try { hi = compare_exprs(rv, operand.get(), CmpOp::LE, high.get()) ? 1 : 0; }
  catch (const SqlNull&) { hi = -1; }
  if (hi == 0) return negated;
  if (lo < 0 || hi < 0) throw SqlNull("BETWEEN with NULL");
  return !negated;
}

namespace {
// SQL LIKE: % any run (also empty), _ exactly one character. Iterative with
// one backtrack point, so it is linear-ish and never recurses.
bool like_match(const std::string& s, const std::string& p) {
  std::size_t si = 0, pi = 0, star_p = std::string::npos, star_s = 0;
  while (si < s.size()) {
    if (pi < p.size() && (p[pi] == '_' || p[pi] == s[si])) { ++si; ++pi; continue; }
    if (pi < p.size() && p[pi] == '%') { star_p = pi++; star_s = si; continue; }
    if (star_p != std::string::npos) { pi = star_p + 1; si = ++star_s; continue; }
    return false;
  }
  while (pi < p.size() && p[pi] == '%') ++pi;
  return pi == p.size();
}
// LIKE with an ESCAPE character (OI-069): the pattern becomes tokens first,
// so an escaped % or _ is an ordinary character. Same greedy-backtrack walk as
// like_match. An escape at the end of the pattern stands for itself.
bool like_match_escaped(const std::string& s, const std::string& p, char esc) {
  enum Kind : char { Lit, One, Any };
  std::vector<std::pair<Kind, char>> t;
  for (std::size_t i = 0; i < p.size(); ++i) {
    if (p[i] == esc && i + 1 < p.size()) { t.push_back({Lit, p[++i]}); continue; }
    if (p[i] == '%') t.push_back({Any, 0});
    else if (p[i] == '_') t.push_back({One, 0});
    else t.push_back({Lit, p[i]});
  }
  std::size_t si = 0, ti = 0, star_t = std::string::npos, star_s = 0;
  while (si < s.size()) {
    if (ti < t.size() && (t[ti].first == One || (t[ti].first == Lit && t[ti].second == s[si]))) {
      ++si; ++ti; continue;
    }
    if (ti < t.size() && t[ti].first == Any) { star_t = ti++; star_s = si; continue; }
    if (star_t != std::string::npos) { ti = star_t + 1; si = ++star_s; continue; }
    return false;
  }
  while (ti < t.size() && t[ti].first == Any) ++ti;
  return ti == t.size();
}
std::string fold_upper(std::string v) {
  for (char& c : v) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return v;
}
} // namespace

bool Like::eval(const RecordView& rv) const {
  std::string v = operand->evalString(rv);      // SqlNull propagates: UNKNOWN
  std::string p = pattern->evalString(rv);
  while (!v.empty() && (v.back() == ' ' || v.back() == '\t')) v.pop_back();
  if (!expression_case_sensitive()) { v = fold_upper(v); p = fold_upper(p); }
  if (escape != 0) {
    char esc = escape;
    if (!expression_case_sensitive()) esc = static_cast<char>(std::toupper(static_cast<unsigned char>(esc)));
    return like_match_escaped(v, p, esc) != negated;
  }
  return like_match(v, p) != negated;
}

bool IntervalLit::eval(const RecordView&) const {
  throw std::runtime_error("INTERVAL must be added to or subtracted from a date");
}

bool BoolBin::eval(const RecordView& rv) const {
  if (op==BoolOp::AND) {
    if (!lhs->eval(rv)) return false;
    return rhs->eval(rv);
  } else {
    if (lhs->eval(rv)) return true;
    return rhs->eval(rv);
  }
}

bool Not::eval(const RecordView& rv) const { return !inner->eval(rv); }

Truth dottalk::expr::eval_truth(const Expr* e, const RecordView& rv) {
  if (const auto* b = dynamic_cast<const BoolBin*>(e)) {
    const Truth l = eval_truth(b->lhs.get(), rv);
    if (b->op == BoolOp::AND) {
      if (l == Truth::False) return Truth::False;         // as BoolBin::eval: right not read
      const Truth r = eval_truth(b->rhs.get(), rv);
      if (r == Truth::False) return Truth::False;
      return (l == Truth::True && r == Truth::True) ? Truth::True : Truth::Unknown;
    }
    if (l == Truth::True) return Truth::True;
    const Truth r = eval_truth(b->rhs.get(), rv);
    if (r == Truth::True) return Truth::True;
    return (l == Truth::False && r == Truth::False) ? Truth::False : Truth::Unknown;
  }
  if (const auto* n = dynamic_cast<const Not*>(e)) {
    const Truth t = eval_truth(n->inner.get(), rv);
    return t == Truth::True ? Truth::False : t == Truth::False ? Truth::True : Truth::Unknown;
  }
  try {
    return e->eval(rv) ? Truth::True : Truth::False;
  } catch (const SqlNull&) {
    return Truth::Unknown;
  }
}

namespace {
std::string date_operand_value(const RecordView& rv, const Expr* e);
bool expr_is_character(const RecordView& rv, const Expr* e);
bool expr_is_logical(const RecordView& rv, const Expr* e);
}

namespace {
// AIF-117: what a division answers when its divisor is 0 or no number. A blank
// (no value) gives NULL, since a blank passes the usual guard B <> 0; anything
// else refuses.
double divide_by_nothing(const RecordView& rv, const Expr* divisor) {
  if (div0_gives_zero()) return 0.0;
  if (!dynamic_cast<const Arith*>(divisor) && !dynamic_cast<const LitNumber*>(divisor) &&
      value_as_string(rv, divisor).find_first_not_of(' ') == std::string::npos)
    throw SqlNull("the divisor is blank");
  throw DivideByZero();
}
}

double Arith::evalNumber(const RecordView& rv) const {
  // DQ-0235: worked out in decimal digits when both operands are exact, then
  // the nearest double. Otherwise floating point, as below.
  {
    ExactDecimal exact;
    if (exact_number(rv, this, exact)) return exact_to_double(exact);
  }
  switch (date_kind(rv)) {
    case DateArith::Days:
      return static_cast<double>(dottalk::date::diff_days(date_operand_value(rv, rhs.get()),
                                                          date_operand_value(rv, lhs.get())));
    case DateArith::Date:
    case DateArith::Stamp:
      return std::stod(evalString(rv));
    case DateArith::None:
      break;
  }
  if (op == ArithOp::Add || op == ArithOp::Sub) {
    // Exactly one character operand and no string rule applies: refuse
    // instead of silently reading the text as 0 (AIF-169 marker-line fix,
    // 2026-11-29; the old behaviour printed a bare "0" for "label:" + x).
    // A NULL literal is left to the SQL NULL path.
    const bool lc = expr_is_character(rv, lhs.get());
    const bool rc = expr_is_character(rv, rhs.get());
    const Expr* other = lc ? rhs.get() : lhs.get();
    if (lc != rc && !dynamic_cast<const LitNull*>(other)) {
      throw std::runtime_error(std::string("operator/operand type mismatch: character ") +
                               (op == ArithOp::Add ? "+" : "-") +
                               (expr_is_logical(rv, other) ? " logical" : " non-character") +
                               " operand; refusing");
    }
  }
  auto L = value_as_number(rv, lhs.get()).value_or(0.0);
  auto R = value_as_number(rv, rhs.get()).value_or(0.0);
  // TPC-H gaps round A (2026-12-11, TPC-H Q06): a sum or difference is
  // read back at 15 significant digits, the precision a double holds
  // exactly. 0.06 - 0.01 was 0.049999999999999996 and 0.06 + 0.01 was
  // 0.06999999999999999, so BETWEEN 0.06 - 0.01 AND 0.06 + 0.01 left out
  // every stored 0.07 (DuckDB, with exact decimals, kept them).
  //
  // Fast path (2026-12-11): a whole number is already exact; otherwise, when
  // the 15 significant digits fit an integer m below 2^53 and the power of ten
  // p is at most 1e22 (both exact doubles), m / p is the correctly rounded
  // double nearest the 15-digit decimal, which is what strtod of the %.15g
  // text returns. Near-ties and values out of that range keep the text round
  // trip. Measured equal to it on 40 million cases (sums and differences of
  // 2-9 decimal values, and random doubles).
  const auto decimal_clean = [](double v) {
    if (!std::isfinite(v)) return v;
    const double a = std::fabs(v);
    if (a < 1e15 && std::floor(v) == v) return v;
    if (a >= 1e-7 && a < 1e15) {
      const int exp10 = static_cast<int>(std::floor(std::log10(a)));
      const int k = 14 - exp10;  // decimals to keep
      if (k > 0 && k <= 22) {
        static const double pow10[] = {1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11,
                                       1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
        const double x = v * pow10[k];
        const double m = std::nearbyint(x);
        // A near-tie (the product's own rounding can make one) takes the
        // text path, so the answer always equals it.
        if (std::fabs(m) < 9007199254740992.0 && std::fabs(x - m) < 0.499) return m / pow10[k];
      }
    }
    char buf[40];
    std::snprintf(buf, sizeof buf, "%.15g", v);
    return std::strtod(buf, nullptr);
  };
  switch (op) {
    case ArithOp::Add: return decimal_clean(L + R);
    case ArithOp::Sub: return decimal_clean(L - R);
    case ArithOp::Mul: return L * R;
    case ArithOp::Div: return R == 0.0 ? divide_by_nothing(rv, rhs.get()) : L / R;
  }
  return 0.0;
}

bool Arith::eval(const RecordView& rv) const {
  if (is_character(rv)) return !evalString(rv).empty();
  if (date_kind(rv) == DateArith::Date) return !evalString(rv).empty();
  return evalNumber(rv) != 0.0;
}

namespace {
// Builtins whose RESULT is character. BuiltinFnSpec carries no return type,
// so the list lives here; a function missing from it only means `+` on it
// stays numeric, which is the pre-2026-11-28 behaviour.
bool is_character_function(const std::string& fn) {
  static const char* const names[] = {
    "UPPER", "LOWER", "ALLTRIM", "LTRIM", "RTRIM", "TRIM", "LEFT", "RIGHT",
    "SUBSTR", "CONCAT", "STRCAT", "SOUNDEX", "STRTRAN", "CHRTRAN", "STUFF",
    "PADL", "PADR", "PADC", "PROPER", "CHR", "SPACE", "REPLICATE", "STR",
    "TRANSFORM", "DTOC", "DTOS", "CDOW", "CMONTH"
  };
  for (const char* n : names) if (fn == n) return true;
  return false;
}

bool expr_is_character(const RecordView& rv, const Expr* e) {
  if (dynamic_cast<const LitString*>(e)) return true;
  if (dynamic_cast<const FieldRef*>(e)) {
    const auto t = field_type(rv, e);
    if (!t) return false;
    const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(*t)));
    return c == 'C' || c == 'M' || c == 'V';
  }
  if (const auto* fn = dynamic_cast<const FunctionCall*>(e)) {
    const std::string name = upper_name(fn->name);
    if ((name == "COALESCE" || name == "NVL" || name == "IFNULL") && !fn->args.empty()) {
      return expr_is_character(rv, fn->args.front().get());
    }
    return is_character_function(name);
  }
  if (const auto* ar = dynamic_cast<const Arith*>(e)) return ar->is_character(rv);
  if (const auto* ce = dynamic_cast<const CaseExpr*>(e)) {
    if (!ce->arms.empty()) return expr_is_character(rv, ce->arms.front().second.get());
    return ce->otherwise && expr_is_character(rv, ce->otherwise.get());
  }
  return false;
}

// A LOGICAL-typed operand, decided from its type like expr_is_character.
// Used so "label:" + <logical> joins as text (.T./.F.) the way the scalar
// '?' path already does (AIF-169 marker-line fix, 2026-11-29).
bool expr_is_logical(const RecordView& rv, const Expr* e) {
  if (dynamic_cast<const Cmp*>(e) || dynamic_cast<const BoolBin*>(e) ||
      dynamic_cast<const Not*>(e) || dynamic_cast<const LitBool*>(e) ||
      dynamic_cast<const IsNullTest*>(e) || dynamic_cast<const InList*>(e) ||
      dynamic_cast<const Between*>(e) || dynamic_cast<const Like*>(e)) {
    return true;
  }
  if (dynamic_cast<const FieldRef*>(e)) {
    const auto t = field_type(rv, e);
    return t && std::toupper(static_cast<unsigned char>(*t)) == 'L';
  }
  if (const auto* fn = dynamic_cast<const FunctionCall*>(e)) {
    static const char* const names[] = {
      "ISNULL", "DELETED", "EOF", "BOF", "FOUND", "EMPTY", "BETWEEN", "INLIST", "LIKE"
    };
    const std::string name = upper_name(fn->name);
    for (const char* n : names) if (name == n) return true;
  }
  return false;
}

bool is_date_function(const std::string& fn) {
  return fn == "CTOD" || fn == "DATE" || fn == "TODAY" || fn == "DATEADD" || fn == "GOMONTH";
}

bool expr_is_date(const RecordView& rv, const Expr* e) {
  if (dynamic_cast<const LitDate*>(e)) return true;
  if (dynamic_cast<const FieldRef*>(e)) {
    const auto t = field_type(rv, e);
    return t && std::toupper(static_cast<unsigned char>(*t)) == 'D';
  }
  if (const auto* fn = dynamic_cast<const FunctionCall*>(e)) {
    const std::string name = upper_name(fn->name);
    if ((name == "COALESCE" || name == "NVL" || name == "IFNULL") && !fn->args.empty()) {
      return expr_is_date(rv, fn->args.front().get());
    }
    if (fn->from_interval && dottalk::expr::interval_yields_datetime(rv, e)) return false;   // DQ-0116
    return is_date_function(name);
  }
  if (const auto* ar = dynamic_cast<const Arith*>(e)) {
    return ar->date_kind(rv) == Arith::DateArith::Date;
  }
  if (const auto* ce = dynamic_cast<const CaseExpr*>(e)) {
    if (!ce->arms.empty()) return expr_is_date(rv, ce->arms.front().second.get());
    return ce->otherwise && expr_is_date(rv, ce->otherwise.get());
  }
  return false;
}

std::string date_operand_label(const Expr* e) {
  if (const auto* fr = dynamic_cast<const FieldRef*>(e)) return "'" + fr->name + "'";
  return "the date operand";
}

// A date operand as YYYYMMDD. Blank or unreadable refuses (owner ruling).
std::string date_operand_value(const RecordView& rv, const Expr* e) {
  const std::string raw = value_as_string(rv, e);
  const std::size_t first = raw.find_first_not_of(' ');
  if (first == std::string::npos) {
    throw std::runtime_error("date arithmetic on a blank date (" + date_operand_label(e) +
                             ") -- a blank date has no day number; refusing");
  }
  const std::string date8 = dottalk::date::parse_ctod(raw);
  if (date8.empty()) {
    throw std::runtime_error("date arithmetic: " + date_operand_label(e) + " holds '" + raw +
                             "', which is not a valid date; refusing");
  }
  return date8;
}

// Whole days to move a date by. A fraction or a non-number refuses.
int date_day_count(const RecordView& rv, const Expr* e) {
  const auto n = value_as_number(rv, e);
  if (!n || !std::isfinite(*n)) {
    throw std::runtime_error("date arithmetic: the day count is not a number; refusing");
  }
  if (*n != std::floor(*n)) {
    throw std::runtime_error("date arithmetic: a date moves by whole days, not " +
                             std::to_string(*n) + "; refusing");
  }
  return static_cast<int>(*n);
}

// DQ-0116: an INTERVAL count on a date-time, a whole number.
long long interval_whole_count(const RecordView& rv, const Expr* e) {
  const auto n = value_as_number(rv, e);
  if (!n || !std::isfinite(*n)) {
    throw std::runtime_error("date arithmetic: the INTERVAL count is not a number; refusing");
  }
  if (*n != std::floor(*n)) {
    throw std::runtime_error("date arithmetic: an INTERVAL moves by whole units, not " +
                             std::to_string(*n) + "; refusing");
  }
  if (std::fabs(*n) > 1e12) throw std::runtime_error("date arithmetic: the INTERVAL count is out of range; refusing");
  return static_cast<long long>(*n);
}

// Simple-CASE equality: the same number-first, then collation-aware text rule
// Cmp's EQ uses, so `CASE x WHEN v` and `WHEN x = v` agree.
bool case_values_equal(const RecordView& rv, const Expr* a, const Expr* b) {
  const auto an = value_as_number(rv, a);
  const auto bn = value_as_number(rv, b);
  if (an && bn) return *an == *bn;
  const auto match = dottalk::expr::compare_text_values(value_as_string(rv, a),
                                                        value_as_string(rv, b));
  return dottalk::expr::text_match_is_true(match, expression_case_sensitive());
}
} // namespace

// ---------- SQL NULL surface (AIF-169 item 4) ----------
bool IsNullTest::eval(const RecordView& rv) const {
  bool is_null = false;
  try {
    (void)operand->evalString(rv);
  } catch (const SqlNull&) {
    is_null = true;
  }
  if (!is_null) {
    if (const auto* fr = dynamic_cast<const FieldRef*>(operand.get())) {
      if (rv.get_field_is_null) {
        // A DbArea row: the field's stored null bit (VFP), false for a field
        // that cannot be null. nullopt is an unknown field, already refused
        // by evalString above.
        const auto answer = rv.get_field_is_null(fr->name);
        if (answer && *answer) is_null = true;
      }
    }
  }
  return negated ? !is_null : is_null;
}

const Expr* CaseExpr::select(const RecordView& rv) const {
  if (subject) {
    bool subject_null = false;
    try { (void)value_as_string(rv, subject.get()); } catch (const SqlNull&) { subject_null = true; }
    if (!subject_null) {
      for (const auto& arm : arms) {
        try {
          if (case_values_equal(rv, subject.get(), arm.first.get())) return arm.second.get();
        } catch (const SqlNull&) {
          // a NULL WHEN value never matches
        }
      }
    }
  } else {
    for (const auto& arm : arms) {
      try {
        if (arm.first->eval(rv)) return arm.second.get();
      } catch (const SqlNull&) {
        // UNKNOWN is not TRUE: the arm is not taken
      }
    }
  }
  return otherwise.get();   // nullptr when there is no ELSE: the result is NULL
}

bool CaseExpr::eval(const RecordView& rv) const {
  const Expr* chosen = select(rv);
  if (!chosen) throw SqlNull("CASE matched no WHEN and has no ELSE");
  return chosen->eval(rv);
}

std::string CaseExpr::evalString(const RecordView& rv) const {
  const Expr* chosen = select(rv);
  if (!chosen) throw SqlNull("CASE matched no WHEN and has no ELSE");
  return value_as_string(rv, chosen);
}

bool Arith::is_character(const RecordView& rv) const {
  if (op != ArithOp::Add && op != ArithOp::Sub) return false;
  // DQ-0116: an INTERVAL shift is never string concatenation (a TIMESTAMP
  // literal is stored as text; text that is not a date refuses below).
  if (interval_unit) return false;
  const bool lc = expr_is_character(rv, lhs.get());
  const bool rc = expr_is_character(rv, rhs.get());
  if (lc && rc) return true;
  // text + logical joins, logical rendered .T./.F. (only `+`; `-` refuses).
  if (op == ArithOp::Add && lc != rc) {
    return expr_is_logical(rv, lc ? rhs.get() : lhs.get());
  }
  return false;
}

Arith::DateArith Arith::date_kind(const RecordView& rv) const {
  if (interval_unit) {   // DQ-0116
    if (interval_base_is_datetime(rv, lhs.get())) return DateArith::Stamp;
    std::string d8;
    if (number_literal_moment(lhs.get(), d8) == 8) {
      if (interval_unit != 'D') {
        throw std::runtime_error("date arithmetic: INTERVAL HOUR, MINUTE and SECOND move a date-time "
                                 "(a T field, TIMESTAMP '..' or NOW()), not a date; refusing");
      }
      return DateArith::Date;
    }
    if (interval_unit != 'D') {
      throw std::runtime_error("date arithmetic: INTERVAL HOUR, MINUTE and SECOND move a date-time "
                               "(a T field, TIMESTAMP '..' or NOW()), not a date; refusing");
    }
  }
  const bool ld = expr_is_date(rv, lhs.get());
  const bool rd = expr_is_date(rv, rhs.get());
  if (!ld && !rd) return DateArith::None;
  if (op == ArithOp::Mul || op == ArithOp::Div) {
    throw std::runtime_error("date arithmetic: only + and - apply to a date; refusing");
  }
  const Expr* other = ld ? rhs.get() : lhs.get();
  if (!(ld && rd) && expr_is_character(rv, other)) {
    throw std::runtime_error("date arithmetic: a date and character text cannot be combined "
                             "-- wrap ISO text in CTOD(); refusing");
  }
  if (op == ArithOp::Sub) {
    if (ld && rd) return DateArith::Days;
    if (ld) return DateArith::Date;
    throw std::runtime_error("date arithmetic: a number minus a date has no meaning; refusing");
  }
  if (ld && rd) throw std::runtime_error("date arithmetic: two dates cannot be added; refusing");
  return DateArith::Date;
}

std::string Arith::evalString(const RecordView& rv) const {
  {
    ExactDecimal exact;   // DQ-0235, rule 7: six decimals, more when the answer has more
    if (exact_number(rv, this, exact)) return exact_to_text(exact, 6);
  }
  const DateArith dk = date_kind(rv);
  if (dk == DateArith::Stamp) {   // DQ-0116
    long long n = interval_whole_count(rv, rhs.get());
    if (op == ArithOp::Sub) n = -n;
    return shift_stamp(interval_base_text(rv, lhs.get()), interval_unit, n);
  }
  if (interval_unit == 'D' && dk == DateArith::Date) {   // DQ-0116: an expanded date number
    std::string d8;
    if (number_literal_moment(lhs.get(), d8) == 8) {
      long long n = interval_whole_count(rv, rhs.get());
      if (op == ArithOp::Sub) n = -n;
      return shift_stamp(d8 + "000000", 'D', n).substr(0, 8);
    }
  }
  if (dk == DateArith::Date) {
    const bool ld = expr_is_date(rv, lhs.get());
    const std::string base = date_operand_value(rv, ld ? lhs.get() : rhs.get());
    int days = date_day_count(rv, ld ? rhs.get() : lhs.get());
    if (op == ArithOp::Sub) days = -days;
    return dottalk::date::add_days(base, days);
  }
  if (dk == DateArith::Days) return std::to_string(evalNumber(rv));
  if (!is_character(rv)) return std::to_string(evalNumber(rv));
  auto operand_text = [&](const Expr* e) -> std::string {
    if (!expr_is_character(rv, e) && expr_is_logical(rv, e)) return e->eval(rv) ? ".T." : ".F.";
    return value_as_string(rv, e);
  };
  const std::string L = operand_text(lhs.get());
  const std::string R = operand_text(rhs.get());
  if (op == ArithOp::Add) return L + R;
  const std::size_t last = L.find_last_not_of(' ');
  const std::string core = (last == std::string::npos) ? std::string() : L.substr(0, last + 1);
  return core + R + std::string(L.size() - core.size(), ' ');
}

// ---------- Name check (2026-12-12, owner card "A + B + C") ----------
namespace dottalk { namespace expr {

bool row_knows_name(const RecordView& rv, const std::string& name) {
  if (rv.get_field_type && rv.get_field_type(name)) return true;
  if (!rv.get_field_str) return true;   // this view cannot tell: do not refuse
  try {
    (void)rv.get_field_str(name);
    return true;
  } catch (const SqlNull&) {
    return true;                        // a known cell that holds NULL
  } catch (const std::runtime_error& ex) {
    return std::string(ex.what()).rfind("unknown field", 0) != 0;
  }
}

namespace {
bool walk_names(const Expr* e, const RecordView& rv, std::optional<std::string>& out) {
  if (!e || out) return !out;
  if (const auto* f = dynamic_cast<const FieldRef*>(e)) {
    if (!row_knows_name(rv, f->name)) out = f->name;
  } else if (const auto* c = dynamic_cast<const FunctionCall*>(e)) {
    for (const auto& a : c->args) walk_names(a.get(), rv, out);
  } else if (const auto* cmp = dynamic_cast<const Cmp*>(e)) {
    walk_names(cmp->lhs.get(), rv, out);
    walk_names(cmp->rhs.get(), rv, out);
  } else if (const auto* b = dynamic_cast<const BoolBin*>(e)) {
    walk_names(b->lhs.get(), rv, out);
    walk_names(b->rhs.get(), rv, out);
  } else if (const auto* n = dynamic_cast<const Not*>(e)) {
    walk_names(n->inner.get(), rv, out);
  } else if (const auto* a = dynamic_cast<const Arith*>(e)) {
    walk_names(a->lhs.get(), rv, out);
    walk_names(a->rhs.get(), rv, out);
  } else if (const auto* in = dynamic_cast<const InList*>(e)) {
    walk_names(in->operand.get(), rv, out);
    for (const auto& item : in->items) walk_names(item.get(), rv, out);
  } else if (const auto* btw = dynamic_cast<const Between*>(e)) {
    walk_names(btw->operand.get(), rv, out);
    walk_names(btw->low.get(), rv, out);
    walk_names(btw->high.get(), rv, out);
  } else if (const auto* l = dynamic_cast<const Like*>(e)) {
    walk_names(l->operand.get(), rv, out);
    walk_names(l->pattern.get(), rv, out);
  } else if (const auto* t = dynamic_cast<const IsNullTest*>(e)) {
    walk_names(t->operand.get(), rv, out);
  } else if (const auto* k = dynamic_cast<const CaseExpr*>(e)) {
    walk_names(k->subject.get(), rv, out);
    for (const auto& arm : k->arms) {
      walk_names(arm.first.get(), rv, out);
      walk_names(arm.second.get(), rv, out);
    }
    walk_names(k->otherwise.get(), rv, out);
  }
  // Literals, NULL, INTERVAL and any other node read no field name.
  return !out;
}
} // namespace

std::optional<std::string> first_unknown_name(const Expr* e, const RecordView& rv) {
  std::optional<std::string> out;
  walk_names(e, rv, out);
  return out;
}

void for_each_field_name(Expr* e, const std::function<void(std::string&)>& fn) {
  if (!e) return;
  if (auto* f = dynamic_cast<FieldRef*>(e)) {
    fn(f->name);
  } else if (auto* c = dynamic_cast<FunctionCall*>(e)) {
    for (auto& a : c->args) for_each_field_name(a.get(), fn);
  } else if (auto* cmp = dynamic_cast<Cmp*>(e)) {
    for_each_field_name(cmp->lhs.get(), fn);
    for_each_field_name(cmp->rhs.get(), fn);
  } else if (auto* b = dynamic_cast<BoolBin*>(e)) {
    for_each_field_name(b->lhs.get(), fn);
    for_each_field_name(b->rhs.get(), fn);
  } else if (auto* n = dynamic_cast<Not*>(e)) {
    for_each_field_name(n->inner.get(), fn);
  } else if (auto* a = dynamic_cast<Arith*>(e)) {
    for_each_field_name(a->lhs.get(), fn);
    for_each_field_name(a->rhs.get(), fn);
  } else if (auto* in = dynamic_cast<InList*>(e)) {
    for_each_field_name(in->operand.get(), fn);
    for (auto& item : in->items) for_each_field_name(item.get(), fn);
  } else if (auto* btw = dynamic_cast<Between*>(e)) {
    for_each_field_name(btw->operand.get(), fn);
    for_each_field_name(btw->low.get(), fn);
    for_each_field_name(btw->high.get(), fn);
  } else if (auto* l = dynamic_cast<Like*>(e)) {
    for_each_field_name(l->operand.get(), fn);
    for_each_field_name(l->pattern.get(), fn);
  } else if (auto* t = dynamic_cast<IsNullTest*>(e)) {
    for_each_field_name(t->operand.get(), fn);
  } else if (auto* k = dynamic_cast<CaseExpr*>(e)) {
    for_each_field_name(k->subject.get(), fn);
    for (auto& arm : k->arms) {
      for_each_field_name(arm.first.get(), fn);
      for_each_field_name(arm.second.get(), fn);
    }
    for_each_field_name(k->otherwise.get(), fn);
  }
}

}} // namespace dottalk::expr
