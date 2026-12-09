// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "cli/expr/ast.hpp"
#include "cli/expr/eval.hpp"
#include "cli/expr/text_compare.hpp"
#include "predicate_eval.hpp"
#include "cli/expr/fn_string.hpp"
#include "cli/expr/fn_date.hpp"
#include "cli/expr/fn_numeric.hpp"
#include "cli/expr/fn_custom.hpp"
#include "date/date_arith.hpp"
#include "date/date_utils.hpp"
#include <cmath>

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

bool FieldRef::eval(const RecordView& rv) const {
  if (!rv.get_field_str) return false;
  auto s = rv.get_field_str(name);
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
  return find(numeric_fn_specs(), numeric_fn_specs_count());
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

std::string FunctionCall::evalString(const RecordView& rv) const {
  const std::string fn = upper_name(name);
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
  if (auto ln = dynamic_cast<const LitNumber*>(e)) return std::to_string(ln->v);
  if (auto lb = dynamic_cast<const LitBool*>(e)) return lb->v ? ".T." : ".F.";
  return e->evalString(rv);
}

static std::optional<double> value_as_number(const RecordView& rv, const Expr* e) {
  if (auto ln = dynamic_cast<const LitNumber*>(e)) return ln->v;
  if (auto lb = dynamic_cast<const LitBool*>(e)) return lb->v ? 1.0 : 0.0;
  if (auto fr = dynamic_cast<const FieldRef*>(e)) {
    if (rv.get_field_num) return rv.get_field_num(fr->name);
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

bool Cmp::eval(const RecordView& rv) const {
  // A numeric/date/logical field compared with a non-coercible string is a
  // type error, not a confident FALSE. This closes the shared wrong-answer
  // class recorded by AIF-074 before SQLsel adopts this evaluator.
  const auto lt = field_type(rv, lhs.get());
  const auto rt = field_type(rv, rhs.get());
  const auto incompatible_literal = [](std::optional<char> type, const Expr* other) {
    const auto* text = dynamic_cast<const LitString*>(other);
    if (!type || !text) return false;
    const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(*type)));
    return t == 'N' && !to_number(text->v).has_value();
  };
  if (incompatible_literal(lt, rhs.get()) || incompatible_literal(rt, lhs.get())) {
    throw std::runtime_error("incompatible field/literal types in comparison");
  }

  auto ln = value_as_number(rv, lhs.get());
  auto rn = value_as_number(rv, rhs.get());
  if (ln && rn) {
    double a = *ln, b = *rn;
    switch (op) {
      case CmpOp::EQ: return a == b;
      case CmpOp::NE: return a != b;
      case CmpOp::LT: return a <  b;
      case CmpOp::LE: return a <= b;
      case CmpOp::GT: return a >  b;
      case CmpOp::GE: return a >= b;
    }
  }

  std::string as = value_as_string(rv, lhs.get());
  std::string bs = value_as_string(rv, rhs.get());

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

namespace {
std::string date_operand_value(const RecordView& rv, const Expr* e);
bool expr_is_character(const RecordView& rv, const Expr* e);
bool expr_is_logical(const RecordView& rv, const Expr* e);
}

double Arith::evalNumber(const RecordView& rv) const {
  switch (date_kind(rv)) {
    case DateArith::Days:
      return static_cast<double>(dottalk::date::diff_days(date_operand_value(rv, rhs.get()),
                                                          date_operand_value(rv, lhs.get())));
    case DateArith::Date:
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
  switch (op) {
    case ArithOp::Add: return L + R;
    case ArithOp::Sub: return L - R;
    case ArithOp::Mul: return L * R;
    case ArithOp::Div: return (R==0.0 ? 0.0 : L / R);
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
      dynamic_cast<const IsNullTest*>(e)) {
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
  if (dynamic_cast<const FieldRef*>(e)) {
    const auto t = field_type(rv, e);
    return t && std::toupper(static_cast<unsigned char>(*t)) == 'D';
  }
  if (const auto* fn = dynamic_cast<const FunctionCall*>(e)) {
    const std::string name = upper_name(fn->name);
    if ((name == "COALESCE" || name == "NVL" || name == "IFNULL") && !fn->args.empty()) {
      return expr_is_date(rv, fn->args.front().get());
    }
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
  const DateArith dk = date_kind(rv);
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
