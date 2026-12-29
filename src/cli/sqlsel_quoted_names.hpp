// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: SQLSEL double-quoted word rule: column when the tables have one, else text or refused (AIF-117)
// project: project.x64base.runtime
// lane: AIF-117
// owner: member.derald
// status: supported

// ============================================================================
// File: src/cli/sqlsel_quoted_names.hpp
// Purpose: a double-quoted word on its own in a SQLSEL statement is a column
//          when the statement's tables have one (AIF-117, owner card "Approve
//          the engine fix for quoted column names?", 2026-12-24 PT).
//
// SQL quotes a NAME with "..." and text with '...'. This dialect also takes
// "ab" as text, and until this change a quoted word on its own was always text:
// DELETE FROM T WHERE "SAL" > 250 compared the word SAL with 250, which is true
// for every row, and deleted them all. The rules, decided once per statement
// from its text and its tables' column names:
//   1. "X" that is a column of the tables in scope (the query's own, then the
//      outer queries') is that column. The names in UPDATE ... SET "X" = and in
//      INSERT INTO T ("X") are always names.
//   2. "X" that is no column is text when a column or a function stands beside
//      it: WHERE MAJOR = "CSCI". Values in VALUES (...) are text.
//   3. "X" that is no column, compared with constants only or standing alone as
//      a select, GROUP BY, ORDER BY or aggregate item, is refused by name.
// A quoted alias (AS "total qty") is left alone, and so is anything whose tables
// are not known yet (a derived table inside a subquery): that query is read
// again, by this same rule, when it runs.
// Text that stays text is rewritten as '...', so a later pass over a piece of
// the statement, with other tables, cannot read it differently.
//
// Text in, text out; no engine state. unquote_identifiers (table names and
// qualified columns, DQ-0236) has run before this.
// ============================================================================
#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace sqlsel::quoted_names {

// The upper-cased column names of a table, or nullopt when they are not known.
using ColumnLookup = std::function<std::optional<std::unordered_set<std::string>>(const std::string&)>;

struct Result {
    std::string text;                    // the statement, rewritten
    std::string refusal;                 // not empty: refuse, with this reason
    std::vector<std::string> columns;    // quoted words read as columns by rule 1
};

namespace detail {

enum class Kind { Word, Number, Text, Quoted, Compare, Open, Close, Comma, Other };
enum class Clause { List, From, Where, Group, Having, Order, Limit, Set, Names, Values };

struct Token {
    Kind kind = Kind::Other;
    std::size_t begin = 0, end = 0;
    std::string raw;            // the word as written: a table lookup is case-sensitive on Linux
    std::string word;           // upper-cased word, or the body of a quoted word
    std::size_t scope = 0;      // the query this token belongs to
    std::size_t frame = 0;      // the parenthesis it stands in
    Clause clause = Clause::List;
    bool dotted = false;        // part of a qualified or table name: not on its own
};

struct Scope {
    std::size_t parent = 0;
    bool root = true;
    Clause clause = Clause::List;
    bool on = false;            // past ON, until the next JOIN or comma
    bool expects_table = false;
    std::size_t frame = 0;      // the parenthesis the query itself stands in
    std::vector<std::string> tables;
    bool open = false;          // reads something whose columns are not known here
    std::unordered_set<std::string> aliases;   // select aliases, upper-cased
};

struct Frame { std::size_t scope = 0; bool from_group = false; std::size_t parent = 0; };

inline std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
inline bool word_char(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }
inline bool identifier(const std::string& s) {
    return !s.empty() && !std::isdigit(static_cast<unsigned char>(s.front())) &&
           std::all_of(s.begin(), s.end(), word_char);
}

// Words after which a value starts, so a quoted word there is no alias.
inline bool keyword(const std::string& w) {
    static const std::unordered_set<std::string> words{
        "SELECT", "DISTINCT", "ALL", "FROM", "WHERE", "GROUP", "ORDER", "BY", "HAVING", "LIMIT", "ON",
        "AND", "OR", "NOT", "IN", "IS", "LIKE", "BETWEEN", "ESCAPE", "CASE", "WHEN", "THEN", "ELSE",
        "UNION", "INTERSECT", "EXCEPT", "JOIN", "INNER", "LEFT", "RIGHT", "FULL", "CROSS", "OUTER",
        "NATURAL", "USING", "SET", "VALUES", "AS", "EXISTS"};
    return words.count(w) != 0;
}
inline bool aggregate(const std::string& w) {
    static const std::unordered_set<std::string> words{
        "COUNT", "SUM", "AVG", "MIN", "MAX", "STDDEV", "STDDEV_SAMP", "VAR_SAMP", "VARIANCE"};
    return words.count(w) != 0;
}

inline std::vector<Token> tokenize(const std::string& s, bool& whole) {
    std::vector<Token> out;
    whole = true;
    for (std::size_t i = 0; i < s.size();) {
        const char c = s[i];
        if (std::isspace(static_cast<unsigned char>(c))) { ++i; continue; }
        Token t;
        t.begin = i;
        if (c == '\'' || c == '"') {
            std::size_t j = s.find(c, i + 1);
            while (j != std::string::npos && j + 1 < s.size() && s[j + 1] == c) j = s.find(c, j + 2);
            if (j == std::string::npos) { whole = false; return out; }   // the parser reports it
            t.kind = c == '"' ? Kind::Quoted : Kind::Text;
            t.word = s.substr(i + 1, j - i - 1);
            // N'..', X'..' and the like belong to the letter before them.
            if (i > 0 && word_char(s[i - 1])) t.kind = Kind::Text;
            i = j + 1;
        } else if (word_char(c) || (c == '.' && i + 1 < s.size() && std::isdigit(static_cast<unsigned char>(s[i + 1])) &&
                                    (i == 0 || !word_char(s[i - 1])))) {
            const bool number = std::isdigit(static_cast<unsigned char>(c)) || c == '.';
            std::size_t j = i + 1;
            while (j < s.size() && (word_char(s[j]) ||
                   (number && s[j] == '.' && j + 1 < s.size() && std::isdigit(static_cast<unsigned char>(s[j + 1]))))) ++j;
            t.kind = number ? Kind::Number : Kind::Word;
            t.raw = s.substr(i, j - i);
            t.word = upper(t.raw);
            i = j;
        } else if (c == '.') {
            // xBase .AND. .OR. .NOT. .T. .F. .NULL. are one word; any other dot
            // joins the names on both sides of it.
            std::size_t j = i + 1;
            while (j < s.size() && std::isalpha(static_cast<unsigned char>(s[j]))) ++j;
            const std::string w = upper(s.substr(i + 1, j - i - 1));
            static const std::unordered_set<std::string> logic{"AND", "OR", "NOT", "T", "F", "NULL"};
            if (j < s.size() && s[j] == '.' && logic.count(w)) {
                t.kind = Kind::Word;
                t.word = w == "T" ? "TRUE" : w == "F" ? "FALSE" : w;
                i = j + 1;
            } else {
                t.dotted = true;
                ++i;
            }
        } else if (c == '=' || c == '<' || c == '>' || c == '$' || c == '#' ||
                   (c == '!' && i + 1 < s.size() && s[i + 1] == '=')) {
            t.kind = Kind::Compare;
            ++i;
            while (i < s.size() && (s[i] == '=' || s[i] == '>')) ++i;
        } else {
            t.kind = c == '(' ? Kind::Open : c == ')' ? Kind::Close : c == ',' ? Kind::Comma : Kind::Other;
            ++i;
        }
        t.end = i;
        out.push_back(std::move(t));
    }
    // Both sides of a joining dot are parts of one name.
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (out[i].kind != Kind::Other || !out[i].dotted) continue;
        if (i > 0 && out[i - 1].end == out[i].begin) out[i - 1].dotted = true;
        if (i + 1 < out.size() && out[i + 1].begin == out[i].end) out[i + 1].dotted = true;
    }
    return out;
}

// Which query, parenthesis and clause each token stands in, and which tables
// and aliases each query names.
inline void place(std::vector<Token>& tokens, std::vector<Scope>& scopes, std::vector<Frame>& frames) {
    scopes.assign(1, Scope{});
    frames.assign(1, Frame{});
    std::vector<std::size_t> open{0};
    const auto next_is_query = [&](std::size_t i) {
        return i + 1 < tokens.size() && (tokens[i + 1].word == "SELECT" || tokens[i + 1].word == "WITH") &&
               tokens[i + 1].kind == Kind::Word;
    };
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        Token& t = tokens[i];
        std::size_t f = open.back();
        std::size_t q = frames[f].scope;
        const bool at_base = f == scopes[q].frame;
        const bool from_level = scopes[q].clause == Clause::From && (at_base || frames[f].from_group);
        if (t.kind == Kind::Open) {
            t.scope = q; t.frame = f; t.clause = scopes[q].clause;
            Frame inner{q, false, f};
            if (next_is_query(i)) {
                if (from_level && scopes[q].expects_table) {
                    scopes[q].open = true;
                    scopes[q].expects_table = false;
                }
                Scope sub;
                sub.parent = q;
                sub.root = false;
                sub.frame = frames.size();
                if (tokens[i + 1].word == "WITH") sub.open = true;
                inner.scope = scopes.size();
                scopes.push_back(sub);
            } else {
                inner.from_group = from_level && scopes[q].expects_table;
            }
            open.push_back(frames.size());
            frames.push_back(inner);
            continue;
        }
        if (t.kind == Kind::Close) {
            if (open.size() > 1) open.pop_back();
            f = open.back();
            q = frames[f].scope;
            t.scope = q; t.frame = f; t.clause = scopes[q].clause;
            continue;
        }
        if (t.kind == Kind::Word && !t.dotted && at_base) {
            const std::string& w = t.word;
            const std::string prior = i > 0 && tokens[i - 1].kind == Kind::Word ? tokens[i - 1].word : "";
            Scope* s = &scopes[q];
            if (w == "SELECT" && (prior == "UNION" || prior == "INTERSECT" || prior == "EXCEPT" || prior == "ALL")) {
                // The next operand of a set operation is a query of its own.
                Scope sub;
                sub.parent = s->parent;
                sub.root = s->root;
                sub.frame = s->frame;
                q = scopes.size();
                scopes.push_back(sub);
                frames[f].scope = q;
                s = &scopes[q];
            } else if (w == "FROM" && prior != "DISTINCT") {
                s->clause = Clause::From; s->expects_table = true; s->on = false;
            } else if (w == "UPDATE" && i == 0) {
                s->clause = Clause::From; s->expects_table = true;
            } else if (w == "DELETE" && i == 0) {
                s->clause = Clause::From;
            } else if (w == "INSERT" && i == 0) {
                s->clause = Clause::Names;
            } else if (w == "INTO" && s->clause == Clause::Names) {
                s->expects_table = true;
            } else if (w == "SET" && s->clause == Clause::From) s->clause = Clause::Set;
            else if (w == "VALUES" && s->clause == Clause::Names) s->clause = Clause::Values;
            else if (w == "WHERE") s->clause = Clause::Where;
            else if (w == "HAVING") s->clause = Clause::Having;
            else if (w == "LIMIT") s->clause = Clause::Limit;
            else if ((w == "GROUP" || w == "ORDER") && i + 1 < tokens.size() && tokens[i + 1].word == "BY")
                s->clause = w == "GROUP" ? Clause::Group : Clause::Order;
        }
        if (t.kind == Kind::Word && scopes[q].clause == Clause::From && from_level) {
            Scope& s = scopes[q];
            if (t.word == "JOIN") { s.on = false; s.expects_table = true; }
            else if (t.word == "ON") { s.on = true; }
            else if (s.expects_table && t.word != "FROM" && t.word != "UPDATE") {
                s.tables.push_back(t.raw);
                s.expects_table = false;
            }
        } else if (t.kind == Kind::Word && scopes[q].clause == Clause::Names && scopes[q].expects_table &&
                   t.word != "INTO") {
            scopes[q].tables.push_back(t.raw);
            scopes[q].expects_table = false;
        } else if (t.kind == Kind::Quoted && from_level && !scopes[q].on) {
            // A table name or alias unquote_identifiers would not take; the
            // FROM parser refuses it in its own words.
            t.dotted = true;
            if (scopes[q].expects_table) scopes[q].open = true;
            scopes[q].expects_table = false;
        } else if (t.kind == Kind::Comma && from_level) {
            scopes[q].on = false;
            scopes[q].expects_table = true;
        }
        t.scope = q; t.frame = f; t.clause = scopes[q].clause;
    }
}

// A name after a finished value in the select list is its alias, with AS or not.
inline bool alias_position(const std::vector<Token>& tokens, const std::vector<Scope>& scopes, std::size_t i) {
    const Token& t = tokens[i];
    if (i == 0 || t.dotted || t.clause != Clause::List || t.frame != scopes[t.scope].frame) return false;
    const Token& p = tokens[i - 1];
    if (p.kind == Kind::Word && p.word == "AS") return true;
    return p.kind == Kind::Number || p.kind == Kind::Text || p.kind == Kind::Quoted || p.kind == Kind::Close ||
           (p.kind == Kind::Word && !keyword(p.word));
}

} // namespace detail

inline Result resolve(const std::string& text, const ColumnLookup& columns_of) {
    using namespace detail;
    Result result;
    result.text = text;
    if (text.find('"') == std::string::npos) return result;
    bool whole = true;
    std::vector<Token> tokens = tokenize(text, whole);
    if (!whole) return result;
    std::vector<Scope> scopes;
    std::vector<Frame> frames;
    place(tokens, scopes, frames);
    for (std::size_t i = 0; i < tokens.size(); ++i)
        if ((tokens[i].kind == Kind::Word || tokens[i].kind == Kind::Quoted) &&
            !(tokens[i].kind == Kind::Word && keyword(tokens[i].word)) && alias_position(tokens, scopes, i))
            scopes[tokens[i].scope].aliases.insert(upper(tokens[i].word));

    enum class Use { Leave, Name, Text, Unknown };
    std::vector<Use> uses(tokens.size(), Use::Leave);
    std::vector<std::optional<std::unordered_set<std::string>>> known(scopes.size());
    std::vector<char> asked(scopes.size(), 0);
    const auto find_column = [&](const std::string& name, std::size_t q) {   // 1 yes, 0 no, -1 not known
        for (;;) {
            if (!asked[q]) {
                asked[q] = 1;
                std::unordered_set<std::string> all;
                bool complete = !scopes[q].open && !scopes[q].tables.empty();
                for (const auto& table : scopes[q].tables) {
                    const auto names = columns_of(table);
                    if (names) all.insert(names->begin(), names->end());
                    else complete = false;
                }
                scopes[q].open = !complete;
                known[q] = std::move(all);
            }
            if (known[q]->count(name)) return 1;
            if (scopes[q].open) return -1;
            if (scopes[q].root) return 0;
            q = scopes[q].parent;
        }
    };
    const auto tables_text = [&](std::size_t q) {
        std::string out;
        for (const auto& t : scopes[q].tables) out += (out.empty() ? "" : ", ") + t;
        return out;
    };
    const auto refuse = [&](const Token& t) {
        if (result.refusal.empty())
            result.refusal = "\"" + t.word + "\" is not a column of " + tables_text(t.scope) +
                             "; double quotes mark a name, so write text in single quotes ('" + t.word + "')";
    };

    for (std::size_t i = 0; i < tokens.size(); ++i) {
        const Token& t = tokens[i];
        if (t.kind != Kind::Quoted || t.dotted) continue;
        const bool name = identifier(t.word);
        const std::string column = upper(t.word);
        if (t.clause == Clause::Values) { uses[i] = Use::Text; continue; }
        if (t.clause == Clause::Names) { if (name) uses[i] = Use::Name; continue; }
        const bool target = t.clause == Clause::Set && t.frame == scopes[t.scope].frame && i > 0 &&
            (tokens[i - 1].kind == Kind::Comma || tokens[i - 1].word == "SET") &&
            i + 1 < tokens.size() && tokens[i + 1].kind == Kind::Compare;
        if (target) { if (name) uses[i] = Use::Name; continue; }
        if (alias_position(tokens, scopes, i)) continue;
        if ((t.clause == Clause::Order || t.clause == Clause::Group || t.clause == Clause::Having) &&
            scopes[t.scope].aliases.count(column)) {
            if (name) uses[i] = Use::Name;
            continue;
        }
        const int found = name ? find_column(column, t.scope) : 0;
        if (found == 1) {
            uses[i] = Use::Name;
            if (std::find(result.columns.begin(), result.columns.end(), column) == result.columns.end())
                result.columns.push_back(column);
        } else {
            uses[i] = found == 0 ? Use::Text : Use::Unknown;
        }
        // Rule 3, a whole item. A phrase that could be no name is left as text.
        if (found == 0 && name && (t.clause == Clause::List || t.clause == Clause::Group || t.clause == Clause::Order)) {
            const bool base = t.frame == scopes[t.scope].frame;
            const Token* p = i > 0 ? &tokens[i - 1] : nullptr;
            const Token* n = i + 1 < tokens.size() ? &tokens[i + 1] : nullptr;
            static const std::unordered_set<std::string> before{"SELECT", "DISTINCT", "ALL", "BY"};
            static const std::unordered_set<std::string> after{
                "FROM", "AS", "ASC", "DESC", "NULLS", "HAVING", "ORDER", "LIMIT", "UNION", "INTERSECT", "EXCEPT"};
            const bool ends = !n || n->kind == Kind::Comma || n->kind == Kind::Close || n->kind == Kind::Quoted ||
                (n->kind == Kind::Word && (after.count(n->word) || !keyword(n->word)));
            const bool starts = !p || (p->kind == Kind::Comma && base) ||
                (p->kind == Kind::Word && before.count(p->word));
            const bool in_aggregate = p && i > 1 && n && n->kind == Kind::Close &&
                ((p->kind == Kind::Open && aggregate(tokens[i - 2].word)) ||
                 (i > 2 && p->word == "DISTINCT" && aggregate(tokens[i - 3].word)));
            if ((base && starts && ends) || in_aggregate) refuse(t);
        }
    }

    // Rule 3, a comparison of constants only. Each parenthesis is cut into
    // conditions at AND, OR, commas and clause words; a condition that compares,
    // holds a quoted word that is no column, and names nothing else is refused.
    static const std::unordered_set<std::string> cuts{
        "AND", "OR", "SELECT", "DISTINCT", "FROM", "WHERE", "GROUP", "ORDER", "BY", "HAVING", "LIMIT", "ON", "SET",
        "WHEN", "THEN", "ELSE", "JOIN", "UNION", "INTERSECT", "EXCEPT", "VALUES"};
    static const std::unordered_set<std::string> constants{
        "NOT", "LIKE", "IN", "IS", "NULL", "BETWEEN", "ESCAPE", "TRUE", "FALSE", "INTERVAL"};
    static const std::unordered_set<std::string> compares{"LIKE", "IN", "IS", "BETWEEN"};
    for (std::size_t f = 0; f < frames.size(); ++f) {
        bool comparing = false, names_something = false;
        const Token* word = nullptr;
        const auto finish = [&] {
            if (comparing && word && !names_something) refuse(*word);
            comparing = names_something = false;
            word = nullptr;
        };
        for (std::size_t i = 0; i < tokens.size(); ++i) {
            const Token& t = tokens[i];
            const bool here = t.frame == f;
            if (!here) {   // inside a parenthesis of this one, or outside it
                bool inside = false;
                for (std::size_t up_f = t.frame; up_f != 0; up_f = frames[up_f].parent)
                    if (frames[up_f].parent == f) { inside = true; break; }
                if (!inside) continue;
            }
            if (here && (t.kind == Kind::Comma || (t.kind == Kind::Word && !t.dotted && cuts.count(t.word)))) {
                finish();
                continue;
            }
            if (here && (t.kind == Kind::Compare || (t.kind == Kind::Word && compares.count(t.word)))) comparing = true;
            if (t.kind == Kind::Quoted) {
                if (uses[i] == Use::Text && t.clause != Clause::Values) { if (!word) word = &t; }
                else names_something = true;
            } else if (t.kind == Kind::Word && !constants.count(t.word)) {
                const bool typed = (t.word == "DATE" || t.word == "TIME" || t.word == "TIMESTAMP") &&
                    i + 1 < tokens.size() && tokens[i + 1].kind == Kind::Text;
                if (!typed) names_something = true;
            }
        }
        finish();
    }
    if (!result.refusal.empty()) return result;

    std::string out;
    std::size_t at = 0;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        if (uses[i] != Use::Name && uses[i] != Use::Text) continue;
        const Token& t = tokens[i];
        out.append(text, at, t.begin - at);
        at = t.end;
        if (uses[i] == Use::Name) out += t.word;
        else if (t.word.find('"') != std::string::npos) out.append(text, t.begin, t.end - t.begin);
        else {
            out += '\'';
            for (const char c : t.word) { if (c == '\'') out += '\''; out += c; }
            out += '\'';
        }
    }
    out.append(text, at, std::string::npos);
    result.text = std::move(out);
    return result;
}

} // namespace sqlsel::quoted_names
