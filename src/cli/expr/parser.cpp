// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: expression parser: operators incl. $, refuses unknown characters, EXISTS (SELECT 1)
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "cli/expr/parser.hpp"
#include "cli/expr/eval.hpp"
#include "cli/expr/exact_decimal.hpp"
#include "cli/expr/exact_number.hpp"
#include "cli/iso_datetime.hpp"
#include <cctype>
#include <cstdio>
#include <optional>
#include <string>
#include <stdexcept>
#include <typeinfo>

using namespace dottalk::expr;

namespace {
std::string upper_lexeme(const std::string& s) {
  std::string U = s;
  for (char& c : U) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return U;
}
bool is_word(const Token& t, const char* word) {
  return t.kind == TokKind::Ident && upper_lexeme(t.lexeme) == word;
}

// Constant folding (2026-12-11, after TPC-H gaps round A). A sum, difference,
// product or quotient of two plain number literals, and a DATE literal moved
// by an INTERVAL, are worked out once here instead of once per row: TPC-H Q06
// (BETWEEN 0.06 - 0.01 AND 0.06 + 0.01, DATE '1994-01-01' + INTERVAL 1 YEAR)
// ran about twice as slow as the same query with the values written out.
// The fold calls the same evaluator the row loop would, so the value is the
// same; if that evaluator throws, nothing is folded and the row loop reports
// the error as before. Only exact LitNumber and LitDate nodes fold: a field,
// a function, a NULL or a character literal never does.
bool is_plain_number(const Expr* e) {
  return e && typeid(*e) == typeid(LitNumber);
}
bool is_date_literal(const Expr* e) {
  return e && typeid(*e) == typeid(LitDate);
}
bool is_datetime_literal(const Expr* e) {
  return e && typeid(*e) == typeid(LitDateTime);
}
std::unique_ptr<Expr> fold_constant(std::unique_ptr<Expr> e) {
  const RecordView none{};
  try {
    if (auto* a = dynamic_cast<Arith*>(e.get())) {
      if (is_plain_number(a->lhs.get()) && is_plain_number(a->rhs.get())) {
        // DQ-0235: 0.1 * 3 is 0.3, and keeps its digits.
        ExactDecimal exact;
        if (exact_number(none, a, exact))
          return std::make_unique<LitNumber>(exact_to_double(exact), exact_to_text(exact));
        return std::make_unique<LitNumber>(a->evalNumber(none));
      }
      if (is_date_literal(a->lhs.get()) && is_plain_number(a->rhs.get()) &&
          (a->op == ArithOp::Add || a->op == ArithOp::Sub)) {
        const std::string d = a->evalString(none);
        if (d.size() == 8) return std::make_unique<LitDate>(d);
      }
      // DQ-0116: TIMESTAMP '..' +/- INTERVAL folds to a TIMESTAMP literal.
      if (a->interval_unit && is_datetime_literal(a->lhs.get()) && is_plain_number(a->rhs.get())) {
        const std::string t = a->evalString(none);
        if (t.size() >= 14) return std::make_unique<LitDateTime>(t);
      }
    } else if (auto* f = dynamic_cast<FunctionCall*>(e.get())) {
      if (f->name == "GOMONTH" && f->args.size() == 2 && is_date_literal(f->args[0].get()) &&
          is_plain_number(f->args[1].get())) {
        const std::string d = f->evalString(none);
        if (d.size() == 8) return std::make_unique<LitDate>(d);
      }
      if (f->from_interval && f->args.size() == 2 && is_datetime_literal(f->args[0].get()) &&
          is_plain_number(f->args[1].get())) {
        const std::string t = f->evalString(none);
        if (t.size() >= 14) return std::make_unique<LitDateTime>(t);
      }
    }
  } catch (...) {
  }
  return e;
}
} // namespace

int Parser::lbp(const Token& t) const {
  switch (t.kind) {
    // AIF-169 item 4: `IS [NOT] NULL` is a postfix test at comparison strength.
    // Every other identifier still has no infix power, which is what lets CASE
    // stop each sub-expression at WHEN / THEN / ELSE / END.
    // TPC-H gaps round A (2026-12-11): LIKE, IN and BETWEEN are infix at the
    // same strength, and NOT in infix position may only lead one of them
    // (`x NOT LIKE p`); NOT in prefix position is unchanged.
    case TokKind::Ident:
      return (is_word(t, "IS") || is_word(t, "LIKE") || is_word(t, "IN") || is_word(t, "BETWEEN")) ? 40 : 0;
    case TokKind::KW_NOT: return 40;
    case TokKind::Star:
    case TokKind::Slash: return 60; // highest infix precedence
    case TokKind::Plus:
    case TokKind::Minus:
    case TokKind::Concat: return 50;
    case TokKind::Eq:
    case TokKind::EqEq:
    case TokKind::Ne:
    case TokKind::Lt:
    case TokKind::Le:
    case TokKind::Gt:
    case TokKind::Ge:
    case TokKind::Dollar: return 40;
    case TokKind::KW_AND: return 20;
    case TokKind::KW_OR:  return 10;
    default: return 0;
  }
}

Token Parser::expect(TokKind k, const char* msg) {
  const Token& t = m_lex.peek();
  if (t.kind != k) throw ParseError{msg};
  m_lex.consume();
  return t;
}

std::unique_ptr<Expr> Parser::nud(Token t) {
  switch (t.kind) {
    case TokKind::Number:   return std::make_unique<LitNumber>(t.number, t.lexeme);
    case TokKind::String:   return std::make_unique<LitString>(t.lexeme);
    case TokKind::Ident: {
      std::string U = t.lexeme;
      for (char& c : U) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
      if (U == ".T." || U == "TRUE") return std::make_unique<LitBool>(true);
      if (U == ".F." || U == "FALSE") return std::make_unique<LitBool>(false);
      // AIF-169 item 4. NULL / .NULL. and CASE are words, not fields, unless
      // called like a function. A field literally named NULL or CASE would now
      // need quoting by alias; none exists in the tree (checked 2026-11-28).
      if ((U == "NULL" || U == ".NULL.") && m_lex.peek().kind != TokKind::LParen)
        return std::make_unique<LitNull>();
      if (U == "CASE" && m_lex.peek().kind != TokKind::LParen) return parse_case();
      // SQL DATE 'YYYY-MM-DD' literal (round A). DATE() stays the function.
      if (U == "DATE" && m_lex.peek().kind == TokKind::String) {
        const std::string v = m_lex.peek().lexeme;
        m_lex.consume();
        bool ok = v.size() == 10 && v[4] == '-' && v[7] == '-';
        for (std::size_t i = 0; ok && i < v.size(); ++i) {
          if (i != 4 && i != 7 && !std::isdigit(static_cast<unsigned char>(v[i]))) ok = false;
        }
        if (!ok) throw ParseError{"DATE literal must be 'YYYY-MM-DD'"};
        // A real calendar date (2026-12-18 PT): DATE '2024-13-01' used to pass
        // the shape check and match no row, silently; SQL refuses it.
        {
          const int y = std::stoi(v.substr(0, 4)), m = std::stoi(v.substr(5, 2)), d = std::stoi(v.substr(8, 2));
          static const int dm[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
          const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
          const int last = (m >= 1 && m <= 12) ? ((m == 2 && leap) ? 29 : dm[m - 1]) : 0;
          if (y < 1 || d < 1 || d > last)
            throw ParseError{"DATE literal '" + v + "' is not a calendar date"};
        }
        return std::make_unique<LitDate>(v.substr(0, 4) + v.substr(5, 2) + v.substr(8, 2));
      }
      // SQL TIMESTAMP 'YYYY-MM-DD hh:mm:ss[.fff][zone]' literal (OI-085). Same
      // rules as SQL writes into a T field (UTC; an offset converts), except
      // a non-zero fraction is kept for comparisons. DATETIME is a synonym.
      if ((U == "TIMESTAMP" || U == "DATETIME") && m_lex.peek().kind == TokKind::String) {
        const std::string v = m_lex.peek().lexeme;
        m_lex.consume();
        std::string stamp, why;
        if (sqlsel::iso_compare_stamp(v, stamp, why) != sqlsel::IsoDatetime::Converted)
          throw ParseError{"TIMESTAMP literal must be 'YYYY-MM-DD hh:mm:ss'" +
                           (why.empty() ? std::string() : " (" + why + ")")};
        return std::make_unique<LitDateTime>(stamp);
      }
      // INTERVAL n DAY|MONTH|YEAR (or INTERVAL 'n' ...), for date +/- (round A).
      if (U == "INTERVAL" && (m_lex.peek().kind == TokKind::Number || m_lex.peek().kind == TokKind::String)) {
        const Token n = m_lex.peek();
        m_lex.consume();
        double amount = n.number;
        if (n.kind == TokKind::String) {
          try { std::size_t used = 0; amount = std::stod(n.lexeme, &used); if (used != n.lexeme.size()) throw 0; }
          catch (...) { throw ParseError{"INTERVAL needs a whole number"}; }
        }
        const Token unit = m_lex.peek();
        auto lit = std::make_unique<IntervalLit>();
        lit->amount = amount;
        if (is_word(unit, "DAY") || is_word(unit, "DAYS")) lit->unit = 'D';
        else if (is_word(unit, "MONTH") || is_word(unit, "MONTHS")) lit->unit = 'M';
        else if (is_word(unit, "YEAR") || is_word(unit, "YEARS")) lit->unit = 'Y';
        // DQ-0116 (2026-12-18 PT): the time units, for a date-time operand.
        else if (is_word(unit, "HOUR") || is_word(unit, "HOURS")) lit->unit = 'h';
        else if (is_word(unit, "MINUTE") || is_word(unit, "MINUTES")) lit->unit = 'm';
        else if (is_word(unit, "SECOND") || is_word(unit, "SECONDS")) lit->unit = 's';
        else throw ParseError{"INTERVAL needs DAY, MONTH, YEAR, HOUR, MINUTE or SECOND"};
        m_lex.consume();
        return lit;
      }
      // EXTRACT(YEAR|MONTH|DAY FROM x) is YEAR(x) / MONTH(x) / DAY(x) (round A).
      if (U == "EXTRACT" && m_lex.peek().kind == TokKind::LParen) {
        m_lex.consume();
        const Token unit = m_lex.peek();
        std::string fn;
        if (is_word(unit, "YEAR")) fn = "YEAR";
        else if (is_word(unit, "MONTH")) fn = "MONTH";
        else if (is_word(unit, "DAY")) fn = "DAY";
        else throw ParseError{"EXTRACT supports YEAR, MONTH and DAY"};
        m_lex.consume();
        if (!is_word(m_lex.peek(), "FROM")) throw ParseError{"EXTRACT needs FROM"};
        m_lex.consume();
        std::vector<std::unique_ptr<Expr>> args;
        args.push_back(expression(0));
        expect(TokKind::RParen, "Missing ')' after EXTRACT");
        return std::make_unique<FunctionCall>(fn, std::move(args));
      }
      // CAST(x AS type) (TPC-DS gaps round 2, 2026-12-11). CAST keeps the
      // value and only does what changes it: a 'YYYY-MM-DD' string to DATE becomes a date literal;
      // DECIMAL(p,s) / NUMERIC(p,s) rounds to s places, and the result is an
      // exact decimal (DQ-0235); INT / INTEGER /
      // BIGINT / SMALLINT rounds to a whole number (half away from zero, as
      // DuckDB casts). DOUBLE, REAL, FLOAT, DATE over a date, and the
      // character types keep the value as it is. A number type refuses a text
      // that is no number and gives NULL for a blank (AIF-117).
      if (U == "CAST" && m_lex.peek().kind == TokKind::LParen) {
        m_lex.consume();
        auto value = expression(0);
        if (!is_word(m_lex.peek(), "AS")) throw ParseError{"CAST needs AS <type>"};
        m_lex.consume();
        const Token type_tok = m_lex.peek();
        if (type_tok.kind != TokKind::Ident) throw ParseError{"CAST needs a type name after AS"};
        m_lex.consume();
        std::string type = type_tok.lexeme;
        for (char& c : type) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        std::vector<double> mods;
        if (m_lex.peek().kind == TokKind::LParen) {
          m_lex.consume();
          for (;;) {
            if (m_lex.peek().kind != TokKind::Number) throw ParseError{"CAST type size must be a number"};
            mods.push_back(m_lex.peek().number);
            m_lex.consume();
            if (m_lex.peek().kind != TokKind::Comma) break;
            m_lex.consume();
          }
          expect(TokKind::RParen, "Missing ')' after CAST type size");
        }
        expect(TokKind::RParen, "Missing ')' after CAST");
        auto round_to = [&](double places) {
          std::vector<std::unique_ptr<Expr>> args;
          args.push_back(std::move(value));
          args.push_back(std::make_unique<LitNumber>(places));
          auto rounded = std::make_unique<FunctionCall>("ROUND", std::move(args));
          rounded->from_cast = true;
          return std::unique_ptr<Expr>(std::move(rounded));
        };
        if (type == "DATE") {
          if (auto* s = dynamic_cast<LitString*>(value.get())) {
            const std::string v = s->v;
            bool ok = v.size() == 10 && v[4] == '-' && v[7] == '-';
            for (std::size_t i = 0; ok && i < v.size(); ++i)
              if (i != 4 && i != 7 && !std::isdigit(static_cast<unsigned char>(v[i]))) ok = false;
            if (!ok) throw ParseError{"CAST to DATE needs 'YYYY-MM-DD'"};
            return std::make_unique<LitDate>(v.substr(0, 4) + v.substr(5, 2) + v.substr(8, 2));
          }
          return value;
        }
        if (type == "TIMESTAMP" || type == "DATETIME") {
          // OI-085: CAST('...' AS TIMESTAMP) on a literal is a TIMESTAMP literal.
          if (auto* s = dynamic_cast<LitString*>(value.get())) {
            std::string stamp, why;
            if (sqlsel::iso_compare_stamp(s->v, stamp, why) != sqlsel::IsoDatetime::Converted)
              throw ParseError{"CAST to TIMESTAMP needs 'YYYY-MM-DD hh:mm:ss'"};
            return std::make_unique<LitDateTime>(stamp);
          }
          return value;
        }
        if (type == "DECIMAL" || type == "NUMERIC")
          return mods.size() >= 2 ? round_to(mods[1]) : round_to(0);
        if (type == "INT" || type == "INTEGER" || type == "BIGINT" || type == "SMALLINT" ||
            type == "TINYINT" || type == "HUGEINT")
          return round_to(0);
        if (type == "DOUBLE" || type == "REAL" || type == "FLOAT") {
          if (dynamic_cast<const LitNumber*>(value.get())) return value;
          std::vector<std::unique_ptr<Expr>> args;
          args.push_back(std::move(value));
          auto same = std::make_unique<FunctionCall>("COALESCE", std::move(args));
          same->from_cast = true;
          return same;
        }
        if (type == "VARCHAR" || type == "CHAR" || type == "TEXT" || type == "STRING")
          return value;
        throw ParseError{"CAST to " + type + " is not supported"};
      }
      // NULLIF(a, b) is CASE WHEN a = b THEN NULL ELSE a END, as SQL defines it
      // (AIF-117). `a` stands in it twice, so its text is parsed twice.
      if (U == "NULLIF" && m_lex.peek().kind == TokKind::LParen) {
        m_lex.consume();
        Lexer start = m_lex;
        auto equal_left = expression(0);
        expect(TokKind::Comma, "NULLIF needs two arguments");
        auto equal_right = expression(0);
        expect(TokKind::RParen, "NULLIF needs two arguments");
        std::swap(m_lex, start);
        auto node = std::make_unique<CaseExpr>();
        node->otherwise = expression(0);
        std::swap(m_lex, start);
        node->arms.emplace_back(
            std::make_unique<Cmp>(std::move(equal_left), CmpOp::EQ, std::move(equal_right)),
            std::make_unique<LitNull>());
        return node;
      }
      // SUBSTRING(x, start[, length]) is SUBSTR, SQL 1-based (round 2).
      if (U == "SUBSTRING" && m_lex.peek().kind == TokKind::LParen) t.lexeme = "SUBSTR";
      if (m_lex.peek().kind != TokKind::LParen) return std::make_unique<FieldRef>(t.lexeme);
      m_lex.consume();
      std::vector<std::unique_ptr<Expr>> args;
      if (m_lex.peek().kind != TokKind::RParen) {
        for (;;) {
          args.push_back(expression(0));
          if (m_lex.peek().kind != TokKind::Comma) break;
          m_lex.consume();
        }
      }
      expect(TokKind::RParen, "Missing ')' after function arguments");
      return std::make_unique<FunctionCall>(t.lexeme, std::move(args));
    }
    // NOT sits between the comparisons and AND, in SQL and in xBase alike:
    // NOT a = b is NOT (a = b), and NOT a IS NULL is NOT (a IS NULL). It used
    // to bind tighter than everything (90), so NOT STATE = 'WA' compared
    // (NOT STATE) with 'WA' and silently matched no row. Found 2026-12-03 when
    // Excel Power Query folded a filter into "... AND NOT STATE IS NULL".
    case TokKind::KW_NOT:   return std::make_unique<Not>(expression(30));
    case TokKind::LParen: {
      auto e = expression(0);
      expect(TokKind::RParen, "Missing ')'");
      return e;
    }
    case TokKind::Minus: { // unary minus: 0 - expr
      // DQ-0211 item 2 (owner card 2026-12-21, "All three, as recommended"):
      // -1 is folded to one number here, like 0 - 1 already was, so C > -1
      // binds once instead of subtracting on every row (1M rows: 1.33 s, against
      // 0.11 s for C > 0-1). Only a plain number folds (fold_constant); -FIELD
      // stays 0 - FIELD. SQLSEL's seek still refuses negative bounds.
      auto rhs = expression(60);
      // DQ-0250: a written number keeps its digits under the sign. Folding it
      // as 0 - n would round it to 15 digits, as arithmetic does.
      if (is_plain_number(rhs.get())) {
        const auto* number = static_cast<const LitNumber*>(rhs.get());
        if (!number->text.empty()) {
          return std::make_unique<LitNumber>(number->v == 0.0 ? 0.0 : -number->v,
              number->text.front() == '-' ? number->text.substr(1) : "-" + number->text);
        }
      }
      return fold_constant(std::make_unique<Arith>(std::make_unique<LitNumber>(0.0), ArithOp::Sub, std::move(rhs)));
    }
    default:
      throw ParseError{"Unexpected token"};
  }
}

std::unique_ptr<Expr> Parser::led(std::unique_ptr<Expr> left, Token op) {
  switch (op.kind) {
    case TokKind::Star:
    case TokKind::Slash:
    case TokKind::Plus:
    case TokKind::Minus: {
      int bp = (op.kind==TokKind::Star || op.kind==TokKind::Slash) ? 60 : 50;
      auto right = expression(bp);
      // date +/- INTERVAL (round A): days are plain date arithmetic; months
      // and years go through GOMONTH, which keeps the day in range.
      if (auto* iv = dynamic_cast<IntervalLit*>(right.get())) {
        if (op.kind != TokKind::Plus && op.kind != TokKind::Minus)
          throw ParseError{"INTERVAL can only be added or subtracted"};
        const double sign = op.kind == TokKind::Minus ? -1.0 : 1.0;
        // DQ-0116: the node is marked as an interval, so a date-time operand
        // moves as a date-time when the row is evaluated (Arith::date_kind).
        if (iv->unit == 'D' || iv->unit == 'h' || iv->unit == 'm' || iv->unit == 's') {
          auto a = std::make_unique<Arith>(std::move(left),
                                           op.kind == TokKind::Minus ? ArithOp::Sub : ArithOp::Add,
                                           std::make_unique<LitNumber>(iv->amount));
          a->interval_unit = iv->unit;
          return fold_constant(std::move(a));
        }
        std::vector<std::unique_ptr<Expr>> args;
        args.push_back(std::move(left));
        args.push_back(std::make_unique<LitNumber>(sign * iv->amount * (iv->unit == 'Y' ? 12.0 : 1.0)));
        auto f = std::make_unique<FunctionCall>("GOMONTH", std::move(args));
        f->from_interval = true;
        return fold_constant(std::move(f));
      }
      ArithOp a = ArithOp::Add;
      if (op.kind==TokKind::Minus) a = ArithOp::Sub;
      else if (op.kind==TokKind::Star) a = ArithOp::Mul;
      else if (op.kind==TokKind::Slash) a = ArithOp::Div;
      return fold_constant(std::make_unique<Arith>(std::move(left), a, std::move(right)));
    }
    // DQ-0236 (2026-12-21 PT): SQL `a || b` is CONCAT(a, b), so the answer, its
    // character type and the name checks are the ones CONCAT has. NULL on
    // either side gives NULL, as SQL says. A number literal joins as it is
    // written (5, not 5.000000).
    case TokKind::Concat: {
      auto right = expression(50);
      const auto as_text = [](std::unique_ptr<Expr> e) -> std::unique_ptr<Expr> {
        if (!is_plain_number(e.get())) return e;
        char buf[40];
        std::snprintf(buf, sizeof buf, "%.15g", static_cast<const LitNumber*>(e.get())->v);
        return std::make_unique<LitString>(buf);
      };
      std::vector<std::unique_ptr<Expr>> args;
      args.push_back(as_text(std::move(left)));
      args.push_back(as_text(std::move(right)));
      return std::make_unique<FunctionCall>("CONCAT", std::move(args));
    }
    case TokKind::Eq:
    case TokKind::EqEq:
    case TokKind::Ne:
    case TokKind::Lt:
    case TokKind::Le:
    case TokKind::Gt:
    case TokKind::Ge: {
      CmpOp c = CmpOp::EQ;
      if (op.kind==TokKind::Ne) c = CmpOp::NE;
      else if (op.kind==TokKind::Lt) c = CmpOp::LT;
      else if (op.kind==TokKind::Le) c = CmpOp::LE;
      else if (op.kind==TokKind::Gt) c = CmpOp::GT;
      else if (op.kind==TokKind::Ge) c = CmpOp::GE;
      auto right = expression(41);
      return std::make_unique<Cmp>(std::move(left), c, std::move(right));
    }
    case TokKind::Dollar: {
      // `a $ b` (owner ruling 2026-12-15 PT: Visual FoxPro meaning) is true
      // when a occurs inside b, case-sensitive. It is DESUGARED to
      // AT(a, b) > 0 rather than given a node of its own, so every walker that
      // already understands a function call and a comparison (evaluation,
      // unknown-name checks, the compile-once scan path) handles it unchanged.
      // AT() is the one definition of "occurs inside"; $ is its spelling.
      auto right = expression(41);
      std::vector<std::unique_ptr<Expr>> args;
      args.push_back(std::move(left));
      args.push_back(std::move(right));
      return std::make_unique<Cmp>(
          std::make_unique<FunctionCall>("AT", std::move(args)),
          CmpOp::GT,
          std::make_unique<LitNumber>(0.0));
    }
    case TokKind::KW_AND: {
      auto right = expression(21);
      return std::make_unique<BoolBin>(std::move(left), BoolOp::AND, std::move(right));
    }
    case TokKind::KW_OR: {
      auto right = expression(11);
      return std::make_unique<BoolBin>(std::move(left), BoolOp::OR, std::move(right));
    }
    case TokKind::KW_NOT:
    case TokKind::Ident: {   // IS, LIKE, IN, BETWEEN, or NOT before one of the last three (lbp)
      if (op.kind == TokKind::KW_NOT || !is_word(op, "IS")) {
        bool neg = false;
        Token word = op;
        if (op.kind == TokKind::KW_NOT) {
          word = m_lex.peek();
          if (!(is_word(word, "LIKE") || is_word(word, "IN") || is_word(word, "BETWEEN")))
            throw ParseError{"NOT here must be followed by LIKE, IN or BETWEEN"};
          m_lex.consume();
          neg = true;
        }
        if (is_word(word, "LIKE")) {
          auto node = std::make_unique<Like>();
          node->operand = std::move(left);
          node->pattern = expression(41);
          node->negated = neg;
          if (is_word(m_lex.peek(), "ESCAPE")) {
            m_lex.consume();
            const Token e = m_lex.peek();
            if (e.kind != TokKind::String || e.lexeme.size() != 1)
              throw ParseError{"ESCAPE needs a one-character string, e.g. ESCAPE '!'"};
            m_lex.consume();
            node->escape = e.lexeme[0];
          }
          return node;
        }
        if (is_word(word, "BETWEEN")) {
          auto node = std::make_unique<Between>();
          node->operand = std::move(left);
          node->low = expression(41);
          if (m_lex.peek().kind != TokKind::KW_AND) throw ParseError{"BETWEEN needs AND"};
          m_lex.consume();
          node->high = expression(41);
          node->negated = neg;
          return node;
        }
        // IN ( item, ... )
        auto node = std::make_unique<InList>();
        node->operand = std::move(left);
        node->negated = neg;
        expect(TokKind::LParen, "IN needs a parenthesized list");
        if (m_lex.peek().kind == TokKind::RParen) throw ParseError{"IN list is empty"};
        for (;;) {
          node->items.push_back(expression(0));
          if (m_lex.peek().kind != TokKind::Comma) break;
          m_lex.consume();
        }
        expect(TokKind::RParen, "Missing ')' after IN list");
        if (dynamic_cast<const FieldRef*>(node->operand.get())) {
          node->numeric_set = true;
          for (const auto& item : node->items) {
            std::optional<double> n;
            if (const auto* number = dynamic_cast<const LitNumber*>(item.get())) {
              // DQ-0250: a long item is compared digit by digit, not looked up.
              if (!plain_number_exceeds_double(number->text)) n = number->v;
            }
            else if (const auto* date = dynamic_cast<const LitDate*>(item.get())) {
              const std::string& d = date->v;
              bool digits = d.size() == 8;
              for (const char c : d) digits = digits && std::isdigit(static_cast<unsigned char>(c));
              if (digits) n = std::stod(d);
            }
            if (!n) { node->numeric_set = false; node->numbers.clear(); break; }
            node->numbers.insert(*n == 0.0 ? 0.0 : *n);
          }
        }
        return node;
      }
      bool negated = false;
      if (m_lex.peek().kind == TokKind::KW_NOT) { m_lex.consume(); negated = true; }
      const Token n = m_lex.peek();
      if (!(is_word(n, "NULL") || is_word(n, ".NULL."))) {
        throw ParseError{"IS must be followed by NULL or NOT NULL"};
      }
      m_lex.consume();
      return std::make_unique<IsNullTest>(std::move(left), negated);
    }
    default:
      throw ParseError{"Unexpected infix operator"};
  }
}

std::unique_ptr<Expr> Parser::expression(int min_bp) {
  Token t = m_lex.peek();
  m_lex.consume();
  auto left = nud(t);
  while (true) {
    const Token& op = m_lex.peek();
    int bp = lbp(op);
    if (bp <= min_bp) break;
    m_lex.consume();
    left = led(std::move(left), op);
  }
  return left;
}

std::unique_ptr<Expr> Parser::parse_expr() { return expression(0); }

// CASE [subject] WHEN a THEN x [WHEN ...] [ELSE y] END   (AIF-169 item 4)
std::unique_ptr<Expr> Parser::parse_case() {
  auto node = std::make_unique<CaseExpr>();
  if (!is_word(m_lex.peek(), "WHEN")) node->subject = expression(0);
  if (!is_word(m_lex.peek(), "WHEN")) throw ParseError{"CASE needs at least one WHEN"};
  while (is_word(m_lex.peek(), "WHEN")) {
    m_lex.consume();
    auto condition = expression(0);
    if (!is_word(m_lex.peek(), "THEN")) throw ParseError{"CASE ... WHEN needs THEN"};
    m_lex.consume();
    auto value = expression(0);
    node->arms.emplace_back(std::move(condition), std::move(value));
  }
  if (is_word(m_lex.peek(), "ELSE")) {
    m_lex.consume();
    node->otherwise = expression(0);
  }
  if (!is_word(m_lex.peek(), "END")) throw ParseError{"CASE needs END"};
  m_lex.consume();
  return node;
}



