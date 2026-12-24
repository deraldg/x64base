// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "cli/expr/lexer.hpp"
#include "cli/expr/parser.hpp"   // ParseError: an unknown character refuses
#include <cctype>
#include <cstdlib>

using namespace dottalk::expr;

static bool is_ident_start(char c) {
  return std::isalpha(static_cast<unsigned char>(c)) || c=='_';
}
static bool is_ident_part(char c) {
  return std::isalnum(static_cast<unsigned char>(c)) || c=='_' || c=='.';
}

Lexer::Lexer(std::string src): m_src(std::move(src)) {}

void Lexer::skipSpace() {
  while (!eof()) {
    char c = cur();
    if (std::isspace(static_cast<unsigned char>(c))) { ++m_i; continue; }
    // allow .AND. / .OR. / .NOT. forms
    if (c=='.' && std::isalpha(static_cast<unsigned char>(peekch()))) break;
    break;
  }
}

Token Lexer::readIdent() {
  size_t start = m_i++;
  while (!eof() && is_ident_part(cur())) ++m_i;
  Token t;
  t.kind = TokKind::Ident;
  t.lexeme = std::string(m_src.substr(start, m_i - start));
  std::string U;
  U.reserve(t.lexeme.size());
  for (char ch: t.lexeme) U.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(ch))));
  if (U=="AND") t.kind = TokKind::KW_AND;
  else if (U=="OR") t.kind = TokKind::KW_OR;
  else if (U=="NOT") t.kind = TokKind::KW_NOT;
  return t;
}

Token Lexer::readNumber() {
  size_t start = m_i;
  while (!eof() && std::isdigit(static_cast<unsigned char>(cur()))) ++m_i;
  if (!eof() && cur()=='.') {
    ++m_i;
    while (!eof() && std::isdigit(static_cast<unsigned char>(cur()))) ++m_i;
  }
  Token t;
  t.kind = TokKind::Number;
  t.lexeme = std::string(m_src.substr(start, m_i - start));
  t.number = std::strtod(t.lexeme.c_str(), nullptr);
  return t;
}

Token Lexer::readString(char quote) {
  std::string out;
  while (!eof()) {
    char c = cur(); ++m_i;
    if (c==quote) {
      // SQL/xBase doubled-quote escaping: 'DON''T' and "A""B".
      if (!eof() && cur()==quote) { out.push_back(quote); ++m_i; continue; }
      break;
    }
    if (c=='\\' && !eof()) {
      char n = cur(); ++m_i;
      if (n==quote || n=='\\') out.push_back(n);
      else { out.push_back('\\'); out.push_back(n); }
    } else {
      out.push_back(c);
    }
  }
  Token t;
  t.kind = TokKind::String;
  t.lexeme = std::move(out);
  return t;
}

const Token& Lexer::peek() {
  if (!m_hasLook) { m_look = next(); m_hasLook = true; }
  return m_look;
}
void Lexer::consume() { m_hasLook = false; }

Token Lexer::next() {
  skipSpace();
  if (eof()) return Token{TokKind::End, ""};

  char c = cur();

  // .5 is a number, as in FoxPro and in this shell's own ? and REPLACE
  // (rhs_eval.cpp). A dot before a letter is .T., .AND., .NULL. and the like.
  if (c=='.' && std::isdigit(static_cast<unsigned char>(peekch()))) return readNumber();

  if (c=='.') {
    size_t start = m_i++;
    while (!eof() && cur()!='.') ++m_i;
    if (!eof() && cur()=='.') ++m_i;
    std::string s = m_src.substr(start, m_i-start);
    std::string U;
    for (char ch: s) U.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(ch))));
    if (U==".AND.") return Token{TokKind::KW_AND, s};
    if (U==".OR.")  return Token{TokKind::KW_OR,  s};
    if (U==".NOT.") return Token{TokKind::KW_NOT, s};
    return Token{TokKind::Ident, s};
  }

  if (is_ident_start(c)) return readIdent();
  if (std::isdigit(static_cast<unsigned char>(c))) return readNumber();
  if (c=='"' || c=='\'') { ++m_i; return readString(c); }

  if (c=='(') { ++m_i; return Token{TokKind::LParen, "("}; }
  if (c==')') { ++m_i; return Token{TokKind::RParen, ")"}; }
  if (c==',') { ++m_i; return Token{TokKind::Comma, ","}; }
  if (c=='=') {
    if (peekch()=='=') { m_i+=2; return Token{TokKind::EqEq, "=="}; }
    ++m_i; return Token{TokKind::Eq, "="};
  }
  if (c=='!' && peekch()=='=') { m_i+=2; return Token{TokKind::Ne, "!="}; }
  // DQ-0224 / DQ-0211 item 3 (owner card 2026-12-21, "All three, as
  // recommended"): a lone `!` is NOT, as in FoxPro and Clipper (`!DELETED()`,
  // `!L`, `!(A > 5)`). It used to refuse as an unknown character in COUNT,
  // LIST and SQLSEL, and SCAN FOR matched no row in silence until DQ-0208.
  if (c=='!') { ++m_i; return Token{TokKind::KW_NOT, "!"}; }

  // xBase NOT-EQUAL, added 2026-08-27. `<>` is the canonical spelling in dBase,
  // FoxPro and Clipper, and `#` is its short form; `cmd_locate.cpp:260`,
  // `predicate_chain.cpp`, `normalize_where.cpp` and `rhs_eval.cpp:317` all
  // already accept them. This lexer accepted only the C spelling `!=`, so the
  // engine understood the programmer's dialect and not its own.
  //
  // NOTHING ELSE NEEDED CHANGING, and that is why the omission survived so
  // long: TokKind::Ne already existed and parser.cpp:84 already mapped it to
  // CmpOp::NE. The operator was fully implemented and simply unspellable.
  //
  // `<>` previously lexed as Lt then Gt, so `A <> "1"` parsed as `A < ` and
  // stopped, and compile_where correctly reported "unexpected input after the
  // end of the expression: '>'". It was the CALLERS that then threw that
  // report away -- see cmd_list.cpp and cmd_count.cpp, fixed in the same
  // change.
  if (c=='<' && peekch()=='>') { m_i+=2; return Token{TokKind::Ne, "<>"}; }
  if (c=='#')                  { ++m_i;  return Token{TokKind::Ne, "#"};  }

  if (c=='<' && peekch()=='=') { m_i+=2; return Token{TokKind::Le, "<="}; }
  if (c=='>' && peekch()=='=') { m_i+=2; return Token{TokKind::Ge, ">="}; }
  if (c=='<') { ++m_i; return Token{TokKind::Lt, "<"}; }
  if (c=='>') { ++m_i; return Token{TokKind::Gt, ">"}; }

  if (c=='+') { ++m_i; return Token{TokKind::Plus,  "+"}; }
  if (c=='-') { ++m_i; return Token{TokKind::Minus, "-"}; }
  if (c=='*') { ++m_i; return Token{TokKind::Star,  "*"}; }
  if (c=='/') { ++m_i; return Token{TokKind::Slash, "/"}; }

  // `||` is the SQL text join (DQ-0236). One `|` alone refuses below.
  if (c=='|' && peekch()=='|') { m_i+=2; return Token{TokKind::Concat, "||"}; }

  // `$` is the xBase substring operator (dBASE, FoxPro, Clipper): `a $ b` is
  // true when a occurs inside b. A `$` that begins a name ($var, DotScript
  // memvars) never reaches this lexer: eval_bool routes those to the DotScript
  // bridge first.
  if (c=='$') { ++m_i; return Token{TokKind::Dollar, "$"}; }

  // `&&` is the house inline-comment marker: the rest of the line is a comment,
  // which is exactly what End means here.
  if (c=='&' && peekch()=='&') { m_i = m_src.size(); return Token{TokKind::End, ""}; }

  // 2026-12-15 PT: a character this lexer does not know REFUSES. It used to be
  // returned as End, which made compile_where's "nothing left over" check
  // (api.cpp) pass on a truncated predicate: `"implemented" $ TEXT` compiled as
  // the bare string "implemented", COUNT printed 0 and LIST printed every row.
  // That is the ED-01b silent-prefix class again, one level down in the lexer.
  // A Visual FoxPro strict date {^yyyy-mm-dd} is not part of this grammar
  // ({..} is the DotScript bridge form); name the spelling that works.
  if (c == '{' && peekch() == '^') {
    throw ParseError{ "{^...} date literals are not supported; write DATE 'YYYY-MM-DD' "
                      "or TIMESTAMP 'YYYY-MM-DD hh:mm:ss'" };
  }
  throw ParseError{ std::string("unexpected character '") + c + "' in expression" };
}


