// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "cli/expr/parser.hpp"
#include "cli/expr/eval.hpp"
#include <cctype>
#include <stdexcept>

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
    case TokKind::Minus: return 50;
    case TokKind::Eq:
    case TokKind::EqEq:
    case TokKind::Ne:
    case TokKind::Lt:
    case TokKind::Le:
    case TokKind::Gt:
    case TokKind::Ge: return 40;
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
    case TokKind::Number:   return std::make_unique<LitNumber>(t.number);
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
        return std::make_unique<LitDate>(v.substr(0, 4) + v.substr(5, 2) + v.substr(8, 2));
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
        else throw ParseError{"INTERVAL needs DAY, MONTH or YEAR"};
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
      auto rhs = expression(60);
      return std::make_unique<Arith>(std::make_unique<LitNumber>(0.0), ArithOp::Sub, std::move(rhs));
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
        if (iv->unit == 'D') {
          return std::make_unique<Arith>(std::move(left), op.kind == TokKind::Minus ? ArithOp::Sub : ArithOp::Add,
                                         std::make_unique<LitNumber>(iv->amount));
        }
        std::vector<std::unique_ptr<Expr>> args;
        args.push_back(std::move(left));
        args.push_back(std::make_unique<LitNumber>(sign * iv->amount * (iv->unit == 'Y' ? 12.0 : 1.0)));
        return std::make_unique<FunctionCall>("GOMONTH", std::move(args));
      }
      ArithOp a = ArithOp::Add;
      if (op.kind==TokKind::Minus) a = ArithOp::Sub;
      else if (op.kind==TokKind::Star) a = ArithOp::Mul;
      else if (op.kind==TokKind::Slash) a = ArithOp::Div;
      return std::make_unique<Arith>(std::move(left), a, std::move(right));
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



