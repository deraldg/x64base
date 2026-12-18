// @dottalk.file v1
// subsystem: sqlsel
// layer: header
// owns: x64 BLOB rules for SQL text: X'..' hex literals and the B-h use refusals
// project: project.x64base.runtime
// lane: AIF-070
// owner: member.derald
// status: experimental

#pragma once
// SQL TEXT RULES FOR THE x64 BLOB (DQ-0084 phase B2, owner rulings B-h and
// B-l approved 2026-12-17 PT; go on B2 2026-12-18 PT).
//
// TWO JOBS, ONE TOKENIZER.
//
//  1. rewrite_hex_literals(): the SQL standard hex literal X'0A1B..' is a
//     BLOB value. SQLsel parses text and its values are strings, so bytes
//     travel the way the ODBC driver's SQL_C_BINARY parameters already do
//     (WM-10b, dml_context.hpp ByteValueScope): the literal is replaced by a
//     text expression that spells byte_value_token(prefix, i), and the bytes
//     ride beside the SQL. The store step turns the token into a Binary DTX
//     object, and refuses it anywhere but the whole value of a binary column.
//     A hex literal is accepted only where a value is STORED -- a value of an
//     INSERT ... VALUES list, or the right side of an UPDATE ... SET
//     assignment -- and refused by name anywhere else (a WHERE compare of
//     bytes is ruling B-h's to refuse, not a place to quietly match nothing).
//
//  2. blob_use_refusal(): ruling B-h. A BLOB is not compared, sorted,
//     grouped, made DISTINCT or fed to an expression. Allowed: the column as
//     a plain select item, IS [NOT] NULL, COUNT(), and as the target of an
//     INSERT column list or an UPDATE assignment. Without this the engine
//     sorted and grouped the "<blob N bytes>" display text (measured on Linux
//     2026-12-18 before B2: ORDER BY, GROUP BY, DISTINCT and MAX all "worked").
//
// KNOWN LIMIT, ON PURPOSE. The check reads the statement text against the
// BLOB field NAMES of the tables it names. A non-BLOB column that shares a
// name with a BLOB of another table in the same statement is refused too,
// qualified or not; rename or select it from a separate statement. ORDER BY
// <ordinal> pointing at a BLOB is not caught here.

#include <cctype>
#include <cstddef>
#include <string>
#include <unordered_set>
#include <vector>

namespace sqlsel::blobsql {

struct Tok {
    enum Kind { Ident, Str, Hex, Num, Punct, Op } kind = Punct;
    std::string text;            // Ident: upper-cased; Hex: the hex digits; else as written
    std::string raw;             // Ident: as written (quotes removed), for table lookup
    std::size_t begin = 0, end = 0;
};

inline bool ident_start(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
}
inline bool ident_char(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}
inline std::string upper_ascii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// Tokens of one statement. A string literal is one token (its quotes doubled
// inside); X'..' is a Hex token. An unterminated literal ends the scan.
inline std::vector<Tok> tokenize(const std::string& s) {
    std::vector<Tok> out;
    std::size_t i = 0;
    const std::size_t n = s.size();
    while (i < n) {
        const char c = s[i];
        if (std::isspace(static_cast<unsigned char>(c))) { ++i; continue; }
        Tok t;
        t.begin = i;
        if ((c == 'X' || c == 'x') && i + 1 < n && s[i + 1] == '\'' &&
            (i == 0 || !ident_char(s[i - 1]))) {
            std::size_t j = i + 2;
            while (j < n && s[j] != '\'') ++j;
            t.kind = Tok::Hex;
            t.text = s.substr(i + 2, (j < n ? j : n) - (i + 2));
            i = j < n ? j + 1 : n;
        } else if (c == '\'') {
            std::size_t j = i + 1;
            while (j < n) {
                if (s[j] == '\'') {
                    if (j + 1 < n && s[j + 1] == '\'') { j += 2; continue; }
                    break;
                }
                ++j;
            }
            t.kind = Tok::Str;
            t.text = s.substr(i, (j < n ? j + 1 : n) - i);
            i = j < n ? j + 1 : n;
        } else if (c == '"') {
            std::size_t j = s.find('"', i + 1);
            if (j == std::string::npos) j = n;
            t.kind = Tok::Ident;
            t.raw = s.substr(i + 1, j - i - 1);
            t.text = upper_ascii(t.raw);
            i = j < n ? j + 1 : n;
        } else if (ident_start(c)) {
            std::size_t j = i;
            while (j < n && (ident_char(s[j]) ||
                             (s[j] == '.' && j + 1 < n && ident_start(s[j + 1]))))
                ++j;
            t.kind = Tok::Ident;
            t.raw = s.substr(i, j - i);
            t.text = upper_ascii(t.raw);
            i = j;
        } else if (std::isdigit(static_cast<unsigned char>(c))) {
            std::size_t j = i;
            while (j < n && (std::isalnum(static_cast<unsigned char>(s[j])) || s[j] == '.')) ++j;
            t.kind = Tok::Num;
            t.text = s.substr(i, j - i);
            i = j;
        } else if (c == '(' || c == ')' || c == ',' || c == ';') {
            t.kind = Tok::Punct;
            t.text = std::string(1, c);
            ++i;
        } else {
            std::size_t j = i;
            while (j < n && std::string("=<>!+-*/|%^&~").find(s[j]) != std::string::npos) ++j;
            if (j == i) j = i + 1;
            t.kind = Tok::Op;
            t.text = s.substr(i, j - i);
            i = j;
        }
        t.end = i;
        out.push_back(std::move(t));
    }
    return out;
}

enum class Clause { None, Select, From, Where, Group, Having, Order, On, Set, Values, Into, Update };

inline bool is_kw(const Tok& t, const char* kw) { return t.kind == Tok::Ident && t.text == kw; }

// The clause a keyword token opens, or false when it opens none.
inline bool clause_of(const Tok& t, Clause& c) {
    if (t.kind != Tok::Ident) return false;
    const std::string& w = t.text;
    if (w == "SELECT") c = Clause::Select;
    else if (w == "FROM" || w == "JOIN") c = Clause::From;
    else if (w == "WHERE") c = Clause::Where;
    else if (w == "GROUP") c = Clause::Group;
    else if (w == "HAVING") c = Clause::Having;
    else if (w == "ORDER") c = Clause::Order;
    else if (w == "ON") c = Clause::On;
    else if (w == "SET") c = Clause::Set;
    else if (w == "VALUES") c = Clause::Values;
    else if (w == "INTO") c = Clause::Into;
    else if (w == "UPDATE") c = Clause::Update;
    else if (w == "UNION" || w == "INTERSECT" || w == "EXCEPT" || w == "LIMIT" ||
             w == "OFFSET" || w == "DELETE" || w == "INSERT") c = Clause::None;
    else return false;
    return true;
}

// The SQL text that spells `value` as SQLsel evaluates it: printable runs in
// quotes, anything else CHR(n), joined with +. The same shape the ODBC
// driver gives a byte token (driver.cpp text_literal).
inline std::string text_expression(const std::string& value) {
    std::string out = "(", run;
    bool first = true;
    const auto emit = [&](const std::string& part) {
        if (!first) out += " + ";
        out += part;
        first = false;
    };
    for (unsigned char c : value) {
        if (c >= 0x20 && c < 0x7F && c != '\'' && c != '"' && c != '\\') { run += char(c); continue; }
        if (!run.empty()) { emit("'" + run + "'"); run.clear(); }
        emit("CHR(" + std::to_string(unsigned(c)) + ")");
    }
    if (!run.empty()) emit("'" + run + "'");
    if (first) out += "''";
    out += ")";
    return out;
}

// Does the statement hold an X'..' literal at all? (Cheap gate.)
inline bool has_hex_literal(const std::string& sql) {
    for (const auto& t : tokenize(sql)) if (t.kind == Tok::Hex) return true;
    return false;
}

// Rewrites every X'..' of an INSERT/UPDATE into a byte-value token
// expression. `token_for(i)` gives the token text for byte value number
// `first_index + k`. Returns false with `error` on a misplaced or malformed
// literal; nothing is rewritten then.
template <typename TokenFor>
inline bool rewrite_hex_literals(const std::string& sql, std::size_t first_index,
                                 TokenFor token_for, std::string& out_sql,
                                 std::vector<std::string>& out_bytes, std::string& error) {
    const auto toks = tokenize(sql);
    const std::string verb = toks.empty() || toks[0].kind != Tok::Ident ? std::string() : toks[0].text;
    std::vector<Clause> stack;
    Clause clause = Clause::None;
    std::string rebuilt;
    std::size_t copied = 0;
    out_bytes.clear();
    for (std::size_t k = 0; k < toks.size(); ++k) {
        const Tok& t = toks[k];
        Clause c;
        if (clause_of(t, c)) { clause = c; continue; }
        if (t.kind == Tok::Punct && t.text == "(") { stack.push_back(clause); continue; }
        if (t.kind == Tok::Punct && t.text == ")") {
            if (!stack.empty()) { clause = stack.back(); stack.pop_back(); }
            continue;
        }
        if (t.kind != Tok::Hex) continue;
        const std::string shown = "X'" + (t.text.size() > 16 ? t.text.substr(0, 16) + "..." : t.text) + "'";
        // A whole stored value: VALUES ( .. , X'..' , .. ) at the VALUES
        // paren level, or SET col = X'..' [, | WHERE].
        const Tok* prev = k > 0 ? &toks[k - 1] : nullptr;
        const Tok* next = k + 1 < toks.size() ? &toks[k + 1] : nullptr;
        bool stored = false;
        if (verb == "INSERT" && !stack.empty() && stack.back() == Clause::Values &&
            prev && prev->kind == Tok::Punct && (prev->text == "(" || prev->text == ",") &&
            next && next->kind == Tok::Punct && (next->text == "," || next->text == ")"))
            stored = true;
        if (verb == "UPDATE" && clause == Clause::Set && stack.empty() &&
            prev && prev->kind == Tok::Op && prev->text == "=" &&
            (!next || (next->kind == Tok::Punct && (next->text == "," || next->text == ";")) ||
             is_kw(*next, "WHERE")))
            stored = true;
        if (!stored) {
            error = "the hex literal " + shown + " is a BLOB value; it is accepted only as a whole "
                    "value an INSERT ... VALUES or an UPDATE ... SET stores (BLOBs are not compared)";
            return false;
        }
        if (t.text.size() % 2 != 0) {
            error = "the hex literal " + shown + " has an odd number of digits; two digits make a byte";
            return false;
        }
        std::string bytes;
        bytes.reserve(t.text.size() / 2);
        for (std::size_t d = 0; d < t.text.size(); d += 2) {
            const auto hexv = [](char h) -> int {
                if (h >= '0' && h <= '9') return h - '0';
                if (h >= 'a' && h <= 'f') return h - 'a' + 10;
                if (h >= 'A' && h <= 'F') return h - 'A' + 10;
                return -1;
            };
            const int hi = hexv(t.text[d]), lo = hexv(t.text[d + 1]);
            if (hi < 0 || lo < 0) {
                error = "the hex literal " + shown + " holds a character that is not a hex digit";
                return false;
            }
            bytes.push_back(static_cast<char>((hi << 4) | lo));
        }
        rebuilt += sql.substr(copied, t.begin - copied);
        rebuilt += text_expression(token_for(first_index + out_bytes.size()));
        copied = t.end;
        out_bytes.push_back(std::move(bytes));
    }
    rebuilt += sql.substr(copied);
    out_sql = std::move(rebuilt);
    return true;
}

// The table names a statement reads or writes: the identifier after FROM,
// JOIN, INTO, UPDATE, and each later item of a FROM list.
inline std::vector<std::string> statement_tables(const std::string& sql) {
    const auto toks = tokenize(sql);
    std::vector<std::string> names;
    for (std::size_t k = 0; k + 1 < toks.size(); ++k) {
        const Tok& t = toks[k];
        const Tok& n = toks[k + 1];
        if (n.kind != Tok::Ident) continue;
        if (is_kw(t, "FROM") || is_kw(t, "JOIN") || is_kw(t, "INTO") ||
            (is_kw(t, "UPDATE") && k == 0)) {
            names.push_back(n.raw);
            // FROM a, b, c
            if (is_kw(t, "FROM")) {
                std::size_t j = k + 2;
                while (j + 1 < toks.size()) {
                    Clause ignored;
                    if (clause_of(toks[j], ignored) || is_kw(toks[j], "JOIN") || is_kw(toks[j], "INNER") ||
                        is_kw(toks[j], "LEFT") || is_kw(toks[j], "RIGHT") || is_kw(toks[j], "FULL") ||
                        is_kw(toks[j], "CROSS") || is_kw(toks[j], "LIMIT") || is_kw(toks[j], "UNION"))
                        break;
                    if (toks[j].kind == Tok::Ident && !is_kw(toks[j], "AS")) { ++j; continue; }   // alias
                    if (is_kw(toks[j], "AS")) { j += 2; continue; }
                    if (toks[j].kind == Tok::Punct && toks[j].text == "," &&
                        toks[j + 1].kind == Tok::Ident) {
                        names.push_back(toks[j + 1].raw);
                        j += 2;
                        continue;
                    }
                    break;
                }
            }
        }
    }
    return names;
}

// Ruling B-h. Returns "" when the statement uses no BLOB in a refused way,
// else the refusal (naming the column and the use). `blob_names` holds the
// upper-cased BLOB field names of the tables the statement names.
inline std::string blob_use_refusal(const std::string& sql,
                                    const std::unordered_set<std::string>& blob_names) {
    if (blob_names.empty()) return {};
    const auto toks = tokenize(sql);
    struct Frame { Clause clause; bool distinct; std::string func; };
    std::vector<Frame> stack;
    Frame cur{Clause::None, false, ""};
    const auto last_part = [](const std::string& id) {
        const auto dot = id.rfind('.');
        return dot == std::string::npos ? id : id.substr(dot + 1);
    };
    const auto refuse = [](const std::string& col, const char* why) {
        return col + " is a BLOB: it cannot be " + why +
               " (a BLOB is selected, stored, tested with IS [NOT] NULL, counted, measured with LENGTH or hashed with SHA256, nothing else)";
    };
    for (std::size_t k = 0; k < toks.size(); ++k) {
        const Tok& t = toks[k];
        const Tok* prev = k > 0 ? &toks[k - 1] : nullptr;
        const Tok* next = k + 1 < toks.size() ? &toks[k + 1] : nullptr;
        Clause c;
        if (clause_of(t, c)) {
            cur.clause = c;
            if (c == Clause::Select) cur.distinct = next && is_kw(*next, "DISTINCT");
            continue;
        }
        if (t.kind == Tok::Punct && t.text == "(") {
            stack.push_back(cur);
            Frame inner = cur;
            inner.func = (prev && prev->kind == Tok::Ident) ? prev->text : std::string();
            inner.distinct = next && is_kw(*next, "DISTINCT");
            cur = inner;
            continue;
        }
        if (t.kind == Tok::Punct && t.text == ")") {
            if (!stack.empty()) { cur = stack.back(); stack.pop_back(); }
            continue;
        }
        if (t.kind != Tok::Ident) continue;
        if (next && next->kind == Tok::Punct && next->text == "(") continue;   // a function name
        const std::string col = last_part(t.text);
        if (!blob_names.count(col)) continue;
        const bool is_null_test =
            next && is_kw(*next, "IS") &&
            ((k + 2 < toks.size() && is_kw(toks[k + 2], "NULL")) ||
             (k + 3 < toks.size() && is_kw(toks[k + 2], "NOT") && is_kw(toks[k + 3], "NULL")));
        // DQ-0084 B2b: a BLOB measured or hashed whole -- LEN/LENGTH/
        // OCTET_LENGTH(col), SHA256(col) -- is a number or a text, allowed in
        // any clause.
        if (!stack.empty() && prev && prev->kind == Tok::Punct && prev->text == "(" &&
            next && next->kind == Tok::Punct && next->text == ")" &&
            (cur.func == "LEN" || cur.func == "LENGTH" || cur.func == "OCTET_LENGTH" ||
             cur.func == "SHA256"))
            continue;
        switch (cur.clause) {
        case Clause::Where:
        case Clause::Having:
        case Clause::On:
            if (is_null_test) break;
            return refuse(col, "compared or tested in WHERE, ON or HAVING except by IS [NOT] NULL");
        case Clause::Group:
            return refuse(col, "grouped (GROUP BY)");
        case Clause::Order:
            return refuse(col, "sorted (ORDER BY)");
        case Clause::Select: {
            if (cur.distinct) return refuse(col, "made DISTINCT");
            if (!stack.empty()) {
                if (cur.func == "COUNT") break;
                return refuse(col, cur.func.empty() ? "used in an expression"
                                                    : ("passed to " + cur.func + "()").c_str());
            }
            const bool prev_ok = !prev || is_kw(*prev, "SELECT") || is_kw(*prev, "DISTINCT") ||
                                 (prev->kind == Tok::Punct && prev->text == ",");
            const bool next_ok = !next || is_kw(*next, "FROM") || is_kw(*next, "AS") ||
                                 (next->kind == Tok::Ident) ||
                                 (next->kind == Tok::Punct && (next->text == "," || next->text == ";"));
            if (prev_ok && next_ok) break;
            return refuse(col, "used in an expression");
        }
        case Clause::Set:
            if (prev && (is_kw(*prev, "SET") || (prev->kind == Tok::Punct && prev->text == ",")) &&
                next && next->kind == Tok::Op && next->text == "=")
                break;
            return refuse(col, "used in an expression");
        case Clause::Values:
            return refuse(col, "used in an expression");
        default:
            break;
        }
    }
    return {};
}

} // namespace sqlsel::blobsql
