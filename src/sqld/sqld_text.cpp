// @dottalk.file v1
// subsystem: sqld
// layer: source
// owns: text above U+007F in a statement's comparisons -> the bytes the statement's tables hold
// project: project.x64base.jdbc
// lane: AIF-196
// owner: member.derald
// status: experimental
#include "sqld_text.hpp"

#include <algorithm>
#include <cctype>
#include <string_view>
#include <vector>

namespace sqld::text {
namespace {

constexpr std::size_t npos = std::string::npos;

bool is_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
bool is_word(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }
bool is_wide(char c) { return static_cast<unsigned char>(c) > 0x7F; }

std::size_t skip(const std::string& s, std::size_t i) {
    while (i < s.size() && is_space(s[i])) ++i;
    return i;
}
// The last character before `i` that is no space, or npos.
std::size_t before(const std::string& s, std::size_t i) {
    while (i > 0) if (!is_space(s[--i])) return i;
    return npos;
}
// The word that ends at `last`, upper-cased; `begin` is where it starts.
std::string word_ending(const std::string& s, std::size_t last, std::size_t& begin) {
    begin = last == npos ? 0 : last + 1;
    std::string w;
    while (begin > 0 && is_word(s[begin - 1])) --begin;
    if (last != npos) w = s.substr(begin, last + 1 - begin);
    for (char& c : w) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return w;
}
std::string word_at(const std::string& s, std::size_t i) {
    std::string w;
    for (; i < s.size() && is_word(s[i]); ++i) w += static_cast<char>(std::toupper(static_cast<unsigned char>(s[i])));
    return w;
}

// Past the quoted text at `i`; a doubled quote stays inside it.
std::size_t quoted_end(const std::string& s, std::size_t i) {
    const char q = s[i];
    for (++i; i < s.size(); ++i) {
        if (s[i] != q) continue;
        if (i + 1 < s.size() && s[i + 1] == q) { ++i; continue; }
        return i + 1;
    }
    return npos;
}

// Past a constant at `i`: 'text', or ('text' + CHR(39) + 'text'), the form in which the
// drivers write a bound value. npos when it is anything else.
std::size_t constant_end(const std::string& s, std::size_t i) {
    if (s[i] != '(') return quoted_end(s, i);
    for (;;) {
        i = skip(s, i + 1);
        if (i >= s.size()) return npos;
        if (s[i] == '\'') {
            i = quoted_end(s, i);
            if (i == npos) return npos;
        } else if (word_at(s, i) == "CHR") {
            i = skip(s, i + 3);
            if (i >= s.size() || s[i] != '(') return npos;
            const auto close = s.find_first_not_of("0123456789 ", i + 1);
            if (close == npos || s[close] != ')') return npos;
            i = close + 1;
        } else {
            return npos;
        }
        i = skip(s, i);
        if (i >= s.size()) return npos;
        if (s[i] == ')') return i + 1;
        if (s[i] != '+') return npos;
    }
}

// The text of the constant sql[begin, end), which constant_end accepted. False when it is
// not UTF-8, or when a backslash stands before a quote (the expression lexer escapes with it).
bool constant_text(const std::string& s, std::size_t begin, std::size_t end, std::string& out) {
    out.clear();
    for (std::size_t i = begin; i < end;) {
        if (s[i] == '\'' || s[i] == '"') {
            const std::size_t close = quoted_end(s, i) - 1;
            const char q = s[i];
            for (++i; i < close; ++i) {
                if (s[i] == '\\' && s[i + 1] == q) return false;
                out += s[i];
                if (s[i] == q || (s[i] == '\\' && s[i + 1] == '\\')) ++i;   // written twice
            }
            i = close + 1;
        } else if (std::isdigit(static_cast<unsigned char>(s[i]))) {
            unsigned code = 0;
            for (; std::isdigit(static_cast<unsigned char>(s[i])); ++i) {
                code = code * 10 + static_cast<unsigned>(s[i] - '0');
                if (code > 255) return false;
            }
            out += static_cast<char>(code);
        } else {
            ++i;
        }
    }
    return xbase::codepage::is_utf8(out);
}

// Where `operand` [NOT] LIKE starts, when the operand is a column name on its own.
// npos when it is part of an expression.
std::size_t like_operand(const std::string& s, std::size_t like_begin, bool& negated) {
    std::size_t begin = 0;
    std::size_t last = before(s, like_begin);
    if (word_ending(s, last, begin) == "NOT") { negated = true; last = before(s, begin); }
    if (last == npos) return npos;
    std::size_t start = last + 1;
    while (start > 0 && (is_word(s[start - 1]) || s[start - 1] == '.')) --start;
    if (start > last) return npos;
    const std::size_t prior = before(s, start);
    if (prior == npos) return npos;
    if (s[prior] == '(') return start;
    std::size_t ignored = 0;
    const std::string w = word_ending(s, prior, ignored);
    for (const char* k : {"WHERE", "AND", "OR", "NOT", "ON", "WHEN", "HAVING"}) if (w == k) return start;
    return npos;
}

}  // namespace

std::size_t where_at(const std::string& sql) {
    for (std::size_t i = 0; i < sql.size();) {
        if (sql[i] == '\'' || sql[i] == '"') {
            i = quoted_end(sql, i);
            if (i == npos) return npos;
        } else if (is_word(sql[i])) {
            const std::string w = word_at(sql, i);
            if (w == "WHERE") return i;
            i += w.size();
        } else {
            ++i;
        }
    }
    return npos;
}

std::string for_storing(const std::string& sql, const std::string& verb,
                        const std::function<std::string(std::size_t)>& token, std::vector<std::string>& values) {
    const bool insert = verb == "INSERT";
    const std::size_t stop = insert ? sql.size() : std::min(where_at(sql), sql.size());
    if (std::none_of(sql.begin(), sql.begin() + static_cast<std::ptrdiff_t>(stop), is_wide)) return sql;
    // A token as SQL text: its unit separators go as CHR(31).
    const auto written = [&](std::size_t index) {
        std::string t = "(", run;
        for (const char c : token(index)) {
            if (c != '\x1F') { run += c; continue; }
            if (!run.empty()) t += "'" + run + "' + ";
            run.clear();
            t += t.size() == 1 ? "CHR(31) + " : "CHR(31)";
        }
        return t + ")";
    };
    std::string out;
    int depth = 0;
    bool listed = false;   // past VALUES or SET, at the statement's own level
    for (std::size_t i = 0; i < sql.size();) {
        const char c = sql[i];
        if (i >= stop) return out + sql.substr(i);
        if (is_word(c)) {
            const std::string w = word_at(sql, i);
            if (depth == 0 && w == (insert ? "VALUES" : "SET")) listed = true;
            out += sql.substr(i, w.size());
            i += w.size();
            continue;
        }
        const bool quote = c == '\'' || c == '"';
        const std::size_t prev = before(sql, i);
        const char p = prev == npos ? ' ' : sql[prev];
        std::size_t end = npos;
        if (listed && depth == (insert ? 1 : 0) && (quote || c == '(') && (insert ? p == '(' || p == ',' : p == '='))
            end = constant_end(sql, i);
        if (end != npos) {
            const std::size_t next = skip(sql, end);
            const char after = next < sql.size() ? sql[next] : ';';
            std::string text;
            const bool whole = insert ? after == ',' || after == ')' : after == ',' || after == ';' || next == stop;
            if (whole && constant_text(sql, i, end, text) && std::any_of(text.begin(), text.end(), is_wide)) {
                out += written(values.size());
                values.push_back(std::move(text));
                i = end;
                continue;
            }
        }
        if (quote) {
            end = quoted_end(sql, i);
            if (end == npos) return out + sql.substr(i);
            out += sql.substr(i, end - i);
            i = end;
            continue;
        }
        if (c == '(') ++depth;
        else if (c == ')') --depth;
        out += c;
        ++i;
    }
    return out;
}

std::string for_tables(const std::string& sql, const xbase::codepage::TablePage& page, std::size_t from) {
    if (from >= sql.size() || std::none_of(sql.begin() + static_cast<std::ptrdiff_t>(from), sql.end(), is_wide)) return sql;
    const bool forced = page.source == xbase::codepage::Source::Override;
    std::string out;
    struct Level {
        bool in_list;   // the list of an IN
        bool shown;     // a column list, GROUP BY or ORDER BY: text the client gets back, left as sent
    };
    std::vector<Level> levels{{false, false}};   // the statement, then one for each open parenthesis
    for (std::size_t i = 0; i < sql.size();) {
        const char c = sql[i];
        if (is_word(c) && (i == 0 || !is_word(sql[i - 1]))) {
            const std::string w = word_at(sql, i);
            if (w == "SELECT" || w == "GROUP" || w == "ORDER") levels.back().shown = true;
            else if (w == "FROM" || w == "WHERE" || w == "HAVING") levels.back().shown = false;
            out += sql.substr(i, w.size());
            i += w.size();
            continue;
        }
        const std::size_t prev = before(sql, i);
        std::size_t word_begin = 0;
        const std::string word = word_ending(sql, prev, word_begin);
        std::size_t end = npos;
        if (c == '\'' || c == '"') end = quoted_end(sql, i);
        else if (c == '(' && word != "IN") end = constant_end(sql, i);
        if (end == npos) {
            if (c == '\'' || c == '"') return out + sql.substr(i);   // not closed: the parser reports it
            if (c == '(') levels.push_back({word == "IN", levels.back().shown});
            else if (c == ')' && levels.size() > 1) levels.pop_back();
            out += c;
            ++i;
            continue;
        }
        const std::string utf8 = sql.substr(i, end - i);
        std::string stored;
        if (i < from || levels.back().shown || std::none_of(utf8.begin(), utf8.end(), is_wide) ||
            !xbase::codepage::encode(page.page, utf8, stored) || stored == utf8) {
            out += utf8;
            i = end;
            continue;
        }

        const std::size_t next = skip(sql, end);
        const char after = next < sql.size() ? sql[next] : ';';
        const bool whole = std::string_view("+-*/|%").find(after) == std::string_view::npos;
        const char p = prev == npos ? ' ' : sql[prev];
        const char pp = prev == npos || prev == 0 ? ' ' : sql[prev - 1];
        const bool equal = p == '=' && std::string_view("<>!=").find(pp) == std::string_view::npos;
        const bool differs = (p == '>' && pp == '<') || (p == '=' && pp == '!');
        const bool listed = levels.back().in_list && (p == '(' || p == ',') && (after == ',' || after == ')');
        const bool like = word == "LIKE" && word_at(sql, next) != "ESCAPE";
        // Copied as written up to here, so an offset back in `sql` is one in `out`.
        const auto cut = [&](std::size_t begin) { out.resize(out.size() - (i - begin)); };
        bool negated = false;
        std::size_t operand = npos;
        if (whole && (equal || differs)) {
            cut(equal ? prev : prev - 1);
            out += (equal ? " IN (" : " NOT IN (") + stored + ", " + utf8 + ")";
        } else if (whole && listed) {
            out += stored + ", " + utf8;
        } else if (whole && like && (operand = like_operand(sql, word_begin, negated)) != npos) {
            const std::string test = sql.substr(operand, i - operand);
            cut(operand);
            out += "(" + test + stored + (negated ? " AND " : " OR ") + test + utf8 + ")";
        } else {
            // A quoted word elsewhere can be a name (AS "Pr\u00e9nom").
            const bool name = c == '"' && !equal && !differs && !listed && !like;
            const bool keep = name || (!forced && page.page == xbase::codepage::kWindows1252);
            out += keep ? utf8 : stored;
        }
        i = end;
    }
    return out;
}

}  // namespace sqld::text
