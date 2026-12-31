// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: the map file of IMPORTSQL MAP and EXPORT MAP: how somebody else's file fits one of our tables
// project: project.x64base.runtime
// lane: AIF-206
// owner: member.derald
// status: experimental

// cli/import_map.hpp -- IMPORTSQL MAP CHECK|LOAD <mapfile> <file> TO <table>
// (2026-12-31 PT, DQ-0413; closes OI-075, where MAP was a stub that reported
// success). Prior art: SQL*Loader control files, bcp format files, PostgreSQL
// COPY (col, ...), and solutions/solution_import.py, whose rules these are.
//
// A map file is text in sections, as rules.meta is. # or ; starts a comment.
//
//   [FILE]
//   FORMAT=SDF              CSV SEMICOLON TAB PIPE SDF JSON NDJSON SQLITE
//   PLACES=number 1-6, title 7-36       SDF: the places of each column
//   TABLE=books             SQLITE: which table
//   HEADER=NO               no line of names: the columns are called 1, 2, 3
//   ENCODING=CP437          WINDOWS-1252, CP850 ...; without it UTF-8
//   DATES=MM/DD/YYYY        how a day is written; without it YYYY-MM-DD
//   CENTURY=1950            for a YY year: 50 is 1950, and 49 is 2049
//   DECIMAL=COMMA           or POINT: takes 1.234,50 with $ and thousands too
//   DECIMALS=PRICE 2        EXPORT: at least this many places after the point
//   CENTS=PRICE, OWES       our fields whose amounts leave the point out
//   EMPTY=n/a, 00000000     values that mean there is none
//   NUMBER=LOAN             our field that gets 1, 2, 3: their rows had no key
//   LEFT OUT=Remarks        columns agreed to be of no use
//   ROWS=6                  how many there must be
//   [COLUMNS]
//   BOOK=number             our field = their column
//   KIND='adult'            our field = the same text in every row
//   [CHANGE KIND]
//   A=adult                 their value = ours; any other value stays
//   [TOTALS]
//   PRICE=77.94             what our field must add up to
//
// Nothing is guessed or dropped in silence: a column the map does not name, a
// day that is no day, an amount with more decimals than the field, another
// number of rows or another total each refuse the file, with the line. A file
// with one wrong habit has it on every line, so the first eight lines that are
// wrong are named, and the others are counted.
//
// THE SAME MAP WRITES THE FILE (EXPORT MAP, 2026-12-31 PT). theirs() turns our
// values into their cells: days, codes, cents and empty words the other way
// round. A LEFT OUT column is written empty, because their program may look for
// it; a constant must be what the row holds; NUMBER is not written. Then the
// row is read back by row() and compared, so a file never says something the
// map would not bring in again. ROWS and TOTALS are for a file that comes in.
//
// This only turns their cells into ours. IMPORTSQL reads the file and puts the
// cells through its own gates, and the one row writer stores them.

#pragma once

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "cli/expr/exact_decimal.hpp"
#include "textio.hpp"
#include "xbase/code_page.hpp"

namespace cli::import_map {

struct Field { std::string name; char type = 'C'; int decimals = 0; bool nullable = false; };

// One line in cells. A cell in double quotes may hold the separator and "".
inline std::vector<std::string> split_quoted(const std::string& s, char sep)
{
    std::vector<std::string> out(1);
    bool quoted = false, start = true;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (quoted) {
            if (c != '"') out.back() += c;
            else if (i + 1 < s.size() && s[i + 1] == '"') { out.back() += c; ++i; }
            else quoted = false;
        }
        else if (c == sep) { out.emplace_back(); start = true; continue; }
        else if (c == '"' && start) quoted = true;
        else out.back() += c;
        start = false;
    }
    return out;
}

class Map {
public:
    char delim = 0;              // as IMPORTSQL names its formats
    std::string places;          // SDF
    std::string sqlite_table;
    bool header = true;
    std::string subject = "the table";     // EXPORT MAP of a SELECT: "the answer"

    bool load(const std::string& path, std::vector<Field> fields, std::string& err)
    {
        fields_ = std::move(fields);
        std::ifstream in(path, std::ios::binary);
        if (!in) { err = "there is no map file " + path; return false; }
        std::string line, section, target;
        std::map<std::string, std::string> file;
        std::set<std::string> sections;
        for (std::size_t n = 1; std::getline(in, line); ++n) {
            if (n == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);
            line = textio::trim(line);
            if (line.empty() || line[0] == '#' || line[0] == ';') continue;
            auto bad = [&](const std::string& why) { err = "map file, line " + std::to_string(n) + ": " + why; return false; };
            if (line.front() == '[') {
                if (line.back() != ']') return bad("a section ends with ]");
                const std::string name = textio::trim(line.substr(1, line.size() - 2));
                section = textio::up(name);
                target.clear();
                if (section.compare(0, 7, "CHANGE ") == 0) {
                    target = textio::trim(section.substr(7));
                    if (!field(target)) return bad(subject + " has no field " + target);
                    section = "CHANGE";
                }
                else if (section != "FILE" && section != "COLUMNS" && section != "TOTALS")
                    return bad("the sections are [FILE], [COLUMNS], [CHANGE <field>] and [TOTALS]");
                if (!sections.insert(section + " " + target).second) return bad("this section is there twice");
                continue;
            }
            const auto eq = line.find('=');
            if (section.empty() || eq == std::string::npos) return bad("write a section such as [FILE], and under it NAME=value");
            std::string key = textio::trim(line.substr(0, eq)), value = textio::trim(line.substr(eq + 1));
            const std::string name = textio::up(key);
            bool fresh = true;
            if (section == "CHANGE") fresh = change_[target].emplace(unquoted(key), unquoted(value)).second;
            else if (section == "FILE") {
                static const std::set<std::string> known{"FORMAT", "PLACES", "TABLE", "HEADER", "ENCODING", "DATES", "CENTURY",
                                                         "DECIMAL", "DECIMALS", "CENTS", "EMPTY", "NUMBER", "LEFT OUT", "ROWS"};
                if (!known.count(name)) return bad("[FILE] has no " + key);
                fresh = file.emplace(name, value).second;
            }
            else {
                if (!field(name)) return bad(subject + " has no field " + key);
                if (value.empty()) return bad(key + " needs a value");
                if (section == "TOTALS") {
                    Total t;
                    if (!numeric(field(name)->type) || !dottalk::expr::parse_exact_decimal(value, t.want))
                        return bad("a total is a number such as 4310.50, for a field of numbers");
                    fresh = totals_.emplace(name, t).second;
                }
                else {
                    Column c;
                    c.field = *field(name);
                    c.constant = value.size() > 1 && value.front() == '\'' && value.back() == '\'';
                    c.source = c.constant ? value.substr(1, value.size() - 2) : unquoted(value);
                    fresh = std::none_of(columns_.begin(), columns_.end(), [&](const Column& x) { return x.field.name == c.field.name; });
                    columns_.push_back(std::move(c));
                }
            }
            if (!fresh) return bad(key + " is there twice");
        }
        if (columns_.empty()) { err = "the map file has no [COLUMNS]"; return false; }
        for (const auto& t : totals_) if (!mapped(t.first)) { err = "[TOTALS] names " + t.first + ", and [COLUMNS] does not"; return false; }
        for (const auto& c : change_) if (!mapped(c.first)) { err = "[CHANGE " + c.first + "] has no column under [COLUMNS]"; return false; }
        return options(file, err);
    }

    // The names of their columns. Every one is used, or is left out by name.
    bool bind(std::vector<std::string> heads, std::string& err)
    {
        heads_ = heads.size();
        seen_ = read_ = 0;
        first_.clear();
        for (auto& t : totals_) t.second.sum = {};
        std::set<std::string> have, used;
        for (std::string& h : heads) {
            h = textio::trim(h);
            if (!text(h, err)) { err = "the names of the columns: " + err; return false; }
            if (!have.insert(textio::up(h)).second) { err = "two columns of the file have the name " + (h.empty() ? "'' (none)" : h); return false; }
        }
        const std::string names = joined(heads);
        for (Column& c : columns_) {
            if (c.constant || c.counted) continue;
            const auto at = std::find_if(heads.begin(), heads.end(), [&](const std::string& h) { return textio::up(h) == textio::up(c.source); });
            if (at == heads.end()) { err = "the file has no column " + c.source + ". It has " + names; return false; }
            c.at = static_cast<std::size_t>(at - heads.begin());
            used.insert(textio::up(c.source));
        }
        for (const std::string& l : left_out_) {
            if (!have.count(textio::up(l))) { err = "LEFT OUT names " + l + ", which the file does not have. It has " + names; return false; }
            used.insert(textio::up(l));
        }
        std::vector<std::string> lost;
        for (const std::string& h : heads) if (!used.count(textio::up(h))) lost.push_back(h);
        if (!lost.empty()) { err = "the file also has " + joined(lost) + ". Give each a field under [COLUMNS], or name it in LEFT OUT"; return false; }
        return true;
    }

    std::vector<std::string> names() const
    {
        std::vector<std::string> out;
        for (const Column& c : columns_) out.push_back(c.field.name);
        return out;
    }

    // Their cells to ours. `none` goes in as NULL where the field takes one.
    bool row(const std::vector<std::string>& in, std::size_t line, const std::string& none, std::vector<std::string>& out, std::string& err)
    {
        const std::string where = "line " + std::to_string(line);
        ++read_;
        if (in.size() != heads_) {
            err = where + " has " + std::to_string(in.size()) + " values, and the file has " + std::to_string(heads_) + " columns";
            return false;
        }
        std::vector<std::string> cells;
        for (const Column& c : columns_) {
            const std::string theirs = c.counted ? std::to_string(read_) : c.constant ? c.source : in[c.at] == none ? std::string() : in[c.at];
            std::string v = theirs, why;
            bool ok = c.constant || c.counted || text(v, why);
            const std::string bare = textio::trim(v);
            if (const auto ch = change_.find(c.field.name); ok && ch != change_.end())
                if (const auto to = ch->second.find(bare); to != ch->second.end()) v = to->second;
            const std::string now = textio::trim(v);
            if (now.empty() || empty_.count(now)) v.clear();
            else if (ok && c.field.type != 'C' && c.field.type != 'V' && c.field.type != 'M' && c.field.type != 'W') {
                v = now;
                if (c.field.type == 'D' || c.field.type == 'T') ok = day(v, c.field.type == 'T', why);
                else if (numeric(c.field.type)) ok = number(v, c, why);
            }
            if (!ok) {
                err = where + ", " + (c.constant || c.counted ? c.field.name : c.source) + ": " + (why.empty() ? "'" + theirs.substr(0, 40) + "' is no value for it" : why);
                return false;
            }
            if (const auto t = totals_.find(c.field.name); t != totals_.end() && !v.empty()) {
                dottalk::expr::ExactDecimal d;
                try {
                    if (dottalk::expr::parse_exact_decimal(v, d)) t->second.sum = dottalk::expr::exact_add(t->second.sum, d);
                } catch (const dottalk::expr::ArithmeticRefusal& e) { err = where + ", " + c.source + ": " + e.what(); return false; }
            }
            cells.push_back(v.empty() && c.field.nullable ? none : v);
        }
        if (++seen_ == 1) first_ = cells;
        out = std::move(cells);
        return true;
    }

    // After the last row: what the customer said against what the file has.
    bool finish(std::string& err) const
    {
        if (rows_ >= 0 && static_cast<std::size_t>(rows_) != seen_) {
            err = "the map file says " + std::to_string(rows_) + " rows, and the file has " + std::to_string(seen_);
            return false;
        }
        for (const auto& t : totals_)
            if (!dottalk::expr::exact_sub(t.second.want, t.second.sum).is_zero()) {
                err = "the map file says " + t.first + " adds up to " + dottalk::expr::exact_to_text(t.second.want) + ", and the file has " +
                      dottalk::expr::exact_to_text(t.second.sum);
                return false;
            }
        return true;
    }

    // Our fields, theirs, and the first row, for a person to look at.
    std::vector<std::string> report(const std::string& none, const char* arrow = " <- ") const
    {
        std::vector<std::string> out;
        std::size_t a = 0, b = 0;
        for (const Column& c : columns_) { a = std::max(a, c.field.name.size()); b = std::max(b, shown(c).size()); }
        for (std::size_t i = 0; i < columns_.size(); ++i) {
            std::string l = columns_[i].field.name, s = shown(columns_[i]);
            l.resize(a, ' ');
            s.resize(b, ' ');
            l += arrow + s;
            if (i < first_.size()) l += "  " + (first_[i] == none ? "NULL" : first_[i].substr(0, 60));
            l.erase(l.find_last_not_of(' ') + 1);
            out.push_back(std::move(l));
        }
        return out;
    }

    // Fields the map says nothing about, but for those the table numbers.
    std::string unfilled(const std::vector<std::string>& minted) const
    {
        std::vector<std::string> out;
        for (const Field& f : fields_)
            if (!mapped(f.name) && std::none_of(minted.begin(), minted.end(), [&](const std::string& m) { return textio::up(m) == f.name; }))
                out.push_back(f.name);
        return joined(out);
    }

    // ---- the way out
    struct Place { std::string name; std::size_t first = 0, last = 0; bool right = false, zeros = false; };
    struct Ours { std::string value; char type = 'C'; bool none = false; };     // text is UTF-8, a day YYYYMMDD or ISO

    int page() const { return page_; }
    bool asks_totals() const { return rows_ >= 0 || !totals_.empty(); }

    // Their columns in the order of the file, and where ours come in `names`.
    // `unused`: ours that no line of the map speaks of.
    bool bind_out(const std::vector<std::string>& names, std::vector<Place>& out, std::string& unused, std::string& err)
    {
        for (const auto& c : change_) {
            std::map<std::string, std::string> back;
            for (const auto& a : c.second)
                if (!back.emplace(a.second, a.first).second) {
                    err = "[CHANGE " + c.first + "] turns both " + back[a.second] + " and " + a.first + " into " + a.second + ", so the way back is not known";
                    return false;
                }
            back_[c.first] = std::move(back);
        }
        out.clear();
        from_.clear();
        std::vector<std::string> spare;
        for (Column& c : columns_) {
            const auto at = std::find(names.begin(), names.end(), c.field.name);
            if (at == names.end()) {
                if (c.counted) continue;
                err = "there is no " + c.field.name + " to write. There is " + joined(names);
                return false;
            }
            c.at = static_cast<std::size_t>(at - names.begin());
            if (!c.constant && !c.counted) add(out, {c.source, 0, 0, numeric(c.field.type), c.cents}, &c - columns_.data());
        }
        for (const std::string& n : names) if (!mapped(n)) spare.push_back(n);
        unused = joined(spare);
        for (const std::string& l : left_out_) add(out, {l}, kNone);
        if (out.empty()) { err = "[COLUMNS] names no column of the file"; return false; }
        if (delim == 'D' && !take_places(out, err)) return false;
        if (!header && !by_number(out, err)) return false;
        std::vector<std::string> heads;
        for (const Place& p : out) heads.push_back(p.name);
        return bind_names(heads, err);
    }

    // One row of ours as their cells, read back and compared before it is used.
    bool theirs(const std::vector<Ours>& in, std::size_t line, std::vector<std::string>& out, std::string& err)
    {
        const std::string where = "row " + std::to_string(line) + ", ";
        out.assign(from_.size(), std::string());
        std::vector<std::string> ours(columns_.size());
        for (std::size_t i = 0; i < columns_.size(); ++i) {
            const Column& c = columns_[i];
            if (c.counted) continue;
            const Ours& o = in[c.place];
            std::string v = o.none ? std::string() : o.value, why;
            v.erase(v.find_last_not_of(' ') + 1);
            if (o.type != 'C' && o.type != 'V' && o.type != 'M' && o.type != ' ') v = textio::trim(v);
            if (o.type == 'D' && v.size() == 8 && digits(v)) v = v.substr(0, 4) + "-" + v.substr(4, 2) + "-" + v.substr(6);
            ours[i] = v;
            if (c.constant) {
                if (v != c.source) { err = where + c.field.name + ": the map file says it is always '" + c.source + "', and this is '" + v.substr(0, 40) + "'"; return false; }
                continue;
            }
            if (!their_value(v, c, o.type, why)) { err = where + c.field.name + ": " + why; return false; }
            for (std::size_t k = 0; k < from_.size(); ++k) if (from_[k] == static_cast<std::ptrdiff_t>(i)) out[k] = v;
        }
        std::vector<std::string> back;
        const std::string none(1, '\x01');
        const int page = page_;
        page_ = xbase::codepage::kUtf8;              // the cells are still UTF-8 here
        const bool read = row(out, line, none, back, err);
        page_ = page;
        if (!read) { err = where + "the map would not bring this in again: " + err; return false; }
        for (std::size_t i = 0; i < columns_.size(); ++i) {
            const Column& c = columns_[i];
            if (c.counted || c.constant) continue;
            const std::string got = back[i] == none ? std::string() : back[i];
            dottalk::expr::ExactDecimal a, b;
            const bool same = got == ours[i] || (numeric(c.field.type) && dottalk::expr::parse_exact_decimal(got, a) &&
                dottalk::expr::parse_exact_decimal(ours[i], b) && dottalk::expr::exact_sub(a, b).is_zero());
            if (!same) {
                err = where + c.field.name + ": '" + ours[i].substr(0, 40) + "' would come back as '" + got.substr(0, 40) + "'";
                return false;
            }
        }
        return true;
    }

private:
    static constexpr std::ptrdiff_t kNone = -1;
    struct Column { Field field; std::string source; bool constant = false, counted = false, cents = false; std::size_t at = 0, place = 0; int shown = 0; };
    struct Total { dottalk::expr::ExactDecimal want, sum; };

    std::vector<Field> fields_;
    std::vector<Column> columns_;
    std::map<std::string, std::map<std::string, std::string>> change_;
    std::map<std::string, std::map<std::string, std::string>> back_;     // change_, the other way
    std::vector<std::ptrdiff_t> from_;                                   // the way out: which of columns_ fills each of theirs
    std::map<std::string, Total> totals_;
    std::set<std::string> empty_;
    std::vector<std::string> left_out_, first_;
    std::string dates_ = "YYYY-MM-DD", no_value_;
    int century_ = 0, page_ = xbase::codepage::kUtf8;
    char point_ = 0;                                  // 0: numbers are plain, as SQL writes them
    long rows_ = -1;
    std::size_t heads_ = 0, seen_ = 0, read_ = 0;     // seen_: the good ones of the rows read

    static bool numeric(char t) { return t == 'N' || t == 'F' || t == 'I' || t == 'B' || t == 'Y'; }
    static bool digits(const std::string& s) { return !s.empty() && s.find_first_not_of("0123456789") == std::string::npos; }
    static std::string shown(const Column& c) { return c.counted ? "(1, 2, 3)" : c.constant ? "'" + c.source + "'" : c.source; }
    static std::string unquoted(const std::string& s)
    {
        return s.size() > 1 && s.front() == '"' && s.back() == '"' ? split_quoted(s, '\0').front() : s;
    }
    static std::string joined(const std::vector<std::string>& v)
    {
        std::string out;
        for (const std::string& s : v) out += (out.empty() ? "" : ", ") + s;
        return out;
    }
    static std::vector<std::string> list(const std::string& s)
    {
        std::vector<std::string> out;
        std::string part;
        bool quoted = false;
        auto end = [&] { part = unquoted(textio::trim(part)); if (!part.empty()) out.push_back(part); part.clear(); };
        for (const char c : s) {
            if (c == '"') quoted = !quoted;
            if (c == ',' && !quoted) end(); else part += c;
        }
        end();
        return out;
    }
    const Field* field(const std::string& name) const
    {
        for (const Field& f : fields_) if (f.name == name) return &f;
        return nullptr;
    }
    bool mapped(const std::string& name) const
    {
        return std::any_of(columns_.begin(), columns_.end(), [&](const Column& c) { return c.field.name == name; });
    }

    bool options(std::map<std::string, std::string>& file, std::string& err)
    {
        static const std::map<std::string, char> formats{{"CSV", ','}, {"COMMA", ','}, {"SEMICOLON", ';'}, {"TAB", '\t'}, {"PIPE", '|'},
                                                         {"SDF", 'D'}, {"JSON", 'J'}, {"NDJSON", 'N'}, {"SQLITE", 'Q'}};
        const auto f = formats.find(textio::up(file["FORMAT"]));
        if (f == formats.end()) { err = "[FILE] needs FORMAT: CSV, SEMICOLON, TAB, PIPE, SDF, JSON, NDJSON or SQLITE"; return false; }
        delim = f->second;
        places = file["PLACES"];
        sqlite_table = file["TABLE"];
        if ((delim == 'D') == places.empty()) { err = "PLACES goes with FORMAT=SDF, such as PLACES=number 1-6, title 7-36"; return false; }
        if ((delim == 'Q') == sqlite_table.empty()) { err = "TABLE goes with FORMAT=SQLITE, and names its table"; return false; }
        if (!file["HEADER"].empty()) {
            const std::string h = textio::up(file["HEADER"]);
            const bool lines = delim == ',' || delim == ';' || delim == '\t' || delim == '|';
            if ((h != "YES" && h != "NO") || !lines) { err = "HEADER is YES or NO, for a file with separators"; return false; }
            header = h == "YES";
        }
        if (!file["ENCODING"].empty()) {
            page_ = xbase::codepage::parse_name(file["ENCODING"]);
            if (page_ != xbase::codepage::kUtf8 && !xbase::codepage::supported(page_)) { err = "ENCODING " + file["ENCODING"] + " is not known"; return false; }
        }
        if (!file["DATES"].empty()) dates_ = textio::up(file["DATES"]);
        if (!file["CENTURY"].empty()) {
            if (!digits(file["CENTURY"]) || file["CENTURY"].size() != 4) { err = "CENTURY is the first of the hundred years, such as 1950"; return false; }
            century_ = std::stoi(file["CENTURY"]);
        }
        if (!date_form()) { err = "DATES is written with YYYY, MM and DD, such as MM/DD/YYYY. For a year of two digits, YY, CENTURY says which hundred years"; return false; }
        if (!file["DECIMAL"].empty()) {
            const std::string d = textio::up(file["DECIMAL"]);
            if (d != "POINT" && d != "COMMA") { err = "DECIMAL is POINT or COMMA"; return false; }
            point_ = d == "COMMA" ? ',' : '.';
        }
        for (const std::string& s : list(file["EMPTY"])) { empty_.insert(s); if (no_value_.empty()) no_value_ = s; }
        for (const std::string& s : list(file["DECIMALS"])) {
            const auto sp = s.find(' ');
            const std::string many = sp == std::string::npos ? "" : textio::trim(s.substr(sp));
            const auto c = std::find_if(columns_.begin(), columns_.end(), [&](const Column& x) { return x.field.name == textio::up(s.substr(0, sp)); });
            if (c == columns_.end() || !numeric(c->field.type) || many.size() != 1 || !digits(many)) {
                err = "DECIMALS is a field of numbers under [COLUMNS] and how many, such as PRICE 2. This is " + s;
                return false;
            }
            c->shown = many[0] - '0';
        }
        left_out_ = list(file["LEFT OUT"]);
        for (const std::string& s : list(file["CENTS"])) {
            const auto c = std::find_if(columns_.begin(), columns_.end(), [&](const Column& x) { return x.field.name == textio::up(s); });
            if (c == columns_.end() || !numeric(c->field.type)) { err = "CENTS names " + s + ", which is no field of numbers under [COLUMNS]"; return false; }
            c->cents = true;
        }
        if (!file["NUMBER"].empty()) {
            const Field* f = field(textio::up(file["NUMBER"]));
            if (!f || !numeric(f->type)) { err = "NUMBER names " + file["NUMBER"] + ", which is no field of numbers in the table"; return false; }
            if (mapped(f->name)) { err = "NUMBER names " + f->name + ", which has a column under [COLUMNS] too"; return false; }
            Column c;
            c.field = *f;
            c.counted = true;
            columns_.push_back(std::move(c));
        }
        if (!file["ROWS"].empty()) {
            if (!digits(file["ROWS"]) || file["ROWS"].size() > 9) { err = "ROWS is a number"; return false; }
            rows_ = std::stol(file["ROWS"]);
        }
        return true;
    }

    // Their bytes as UTF-8. Text that is not what the map says is not guessed at.
    bool text(std::string& v, std::string& err) const
    {
        if (page_ != xbase::codepage::kUtf8) { v = xbase::codepage::decode(page_, v); return true; }
        if (xbase::codepage::is_utf8(v)) return true;
        err = "this is not UTF-8. Older Windows files often need ENCODING=WINDOWS-1252, and DOS files CP437 or CP850";
        return false;
    }

    void add(std::vector<Place>& out, Place p, std::ptrdiff_t from) { out.push_back(std::move(p)); from_.push_back(from); }

    // bind() keeps where their columns are in `at`; the way out needs ours too.
    bool bind_names(const std::vector<std::string>& heads, std::string& err)
    {
        for (Column& c : columns_) c.place = c.at;
        return bind(heads, err);
    }

    // PLACES gives each of their columns its first and last place.
    bool take_places(std::vector<Place>& out, std::string& err)
    {
        std::vector<Place> spans;
        for (std::string s : split_quoted(places, ',')) {
            s = textio::trim(s);
            const auto sp = s.find(' ');
            Place p;
            p.name = s.substr(0, sp);
            const std::string at = sp == std::string::npos ? "" : textio::trim(s.substr(sp));
            const auto dash = at.find('-');
            const std::string a = at.substr(0, dash), b = dash == std::string::npos ? a : at.substr(dash + 1);
            if (!digits(a) || !digits(b) || a.size() > 6 || b.size() > 6 || std::stoul(a) < 1 || std::stoul(b) < std::stoul(a)) {
                err = "PLACES: '" + s + "' is no name and places, such as TITLE 7-36";
                return false;
            }
            p.first = std::stoul(a) - 1;
            p.last = std::stoul(b);
            if (p.name != "-") spans.push_back(std::move(p));
        }
        std::sort(spans.begin(), spans.end(), [](const Place& x, const Place& y) { return x.first < y.first; });
        std::vector<Place> sorted;
        std::vector<std::ptrdiff_t> from;
        for (const Place& s : spans) {
            if (!sorted.empty() && s.first < sorted.back().last) { err = "PLACES: " + sorted.back().name + " and " + s.name + " overlap"; return false; }
            const auto o = std::find_if(out.begin(), out.end(), [&](const Place& x) { return textio::up(x.name) == textio::up(s.name); });
            if (o == out.end()) { err = "PLACES names " + s.name + ", which no field fills. Give it one under [COLUMNS], or name it in LEFT OUT"; return false; }
            sorted.push_back(s);
            sorted.back().right = o->right;
            sorted.back().zeros = o->zeros;
            from.push_back(from_[static_cast<std::size_t>(o - out.begin())]);
        }
        if (sorted.size() != out.size()) { err = "PLACES does not name every column under [COLUMNS] and LEFT OUT"; return false; }
        out = std::move(sorted);
        from_ = std::move(from);
        return true;
    }

    // A file without names calls its columns 1, 2, 3, and has them in that order.
    bool by_number(std::vector<Place>& out, std::string& err)
    {
        std::vector<Place> sorted(out.size());
        std::vector<std::ptrdiff_t> from(out.size());
        for (std::size_t i = 0; i < out.size(); ++i) {
            const std::string& n = out[i].name;
            const std::size_t k = digits(n) && n.size() < 6 ? std::stoul(n) : 0;
            if (k < 1 || k > out.size() || !sorted[k - 1].name.empty()) {
                err = "with HEADER=NO the columns are called 1 to " + std::to_string(out.size()) + ", each once, and the map file has " + n;
                return false;
            }
            sorted[k - 1] = out[i];
            from[k - 1] = from_[i];
        }
        out = std::move(sorted);
        from_ = std::move(from);
        return true;
    }

    // Our value as it stands in their file.
    bool their_value(std::string& v, const Column& c, char type, std::string& why) const
    {
        if (v.empty()) { v = no_value_; return true; }
        if (const auto ch = back_.find(c.field.name); ch != back_.end())
            if (const auto to = ch->second.find(textio::trim(v)); to != ch->second.end()) { v = to->second; return true; }
        if (type == 'D' || type == 'T') {
            if (v.size() < 10 || v[4] != '-' || v[7] != '-' || !digits(v.substr(0, 4) + v.substr(5, 2) + v.substr(8, 2))) { why = "'" + v + "' is no day"; return false; }
            std::string s = dates_;
            auto put = [&](const char* mark, const std::string& part) { if (const auto at = s.find(mark); at != std::string::npos) { s.replace(at, std::string(mark).size(), part); return true; } return false; };
            if (!put("YYYY", v.substr(0, 4))) put("YY", v.substr(2, 2));
            put("MM", v.substr(5, 2));
            put("DD", v.substr(8, 2));
            v = s + v.substr(10);
            return true;
        }
        if (!numeric(type)) return true;
        dottalk::expr::ExactDecimal d;
        if (!dottalk::expr::parse_exact_decimal(v, d)) {
            char* end = nullptr;                     // a double may be shown as 1.5e-05
            const double x = std::strtod(v.c_str(), &end);
            if (end != v.c_str() + v.size() || !dottalk::expr::exact_from_double(x, d)) { why = "'" + v + "' is no number"; return false; }
        }
        if (c.cents) {
            const dottalk::expr::ExactDecimal bare = dottalk::expr::exact_detail::stripped(d);
            if (bare.scale > 2) { why = "'" + v + "' has " + std::to_string(bare.scale) + " decimals, and cents hold 2"; return false; }
            v = dottalk::expr::exact_to_text(bare, 2);
            v.erase(v.find('.'), 1);
            return true;
        }
        v = dottalk::expr::exact_to_text(d, std::max(c.shown, static_cast<int>(d.scale)));
        if (point_ == ',') std::replace(v.begin(), v.end(), '.', ',');
        return true;
    }

    bool date_form() const
    {
        std::map<char, int> parts;
        for (const char c : dates_) {
            if (std::isalnum(static_cast<unsigned char>(c)) && c != 'Y' && c != 'M' && c != 'D') return false;
            if (std::isalpha(static_cast<unsigned char>(c))) ++parts[c];
        }
        for (const char* p : {"YY", "MM", "DD"}) if (dates_.find(p) == std::string::npos) return false;
        if (parts['Y'] == 4 && dates_.find("YYYY") == std::string::npos) return false;
        return parts['M'] == 2 && parts['D'] == 2 && (parts['Y'] == 4 || (parts['Y'] == 2 && century_ > 0));
    }

    bool day(std::string& v, bool with_time, std::string& err) const
    {
        const std::string theirs = v;
        err = "'" + theirs.substr(0, 40) + "' is no day written as " + dates_;
        // Between marks a month or day may be one digit; without marks each has two.
        const bool marks = std::any_of(dates_.begin(), dates_.end(), [](char c) { return !std::isalpha(static_cast<unsigned char>(c)); });
        int y = 0, m = 0, d = 0;
        std::size_t at = 0;
        for (std::size_t i = 0; i < dates_.size();) {
            const char p = dates_[i];
            if (!std::isalpha(static_cast<unsigned char>(p))) {
                if (at >= v.size() || v[at] != p) return false;
                ++at; ++i;
                continue;
            }
            std::size_t want = 0, got = 0;
            for (; i < dates_.size() && dates_[i] == p; ++i) ++want;
            int n = 0;
            while (got < want && at < v.size() && std::isdigit(static_cast<unsigned char>(v[at]))) { n = n * 10 + (v[at++] - '0'); ++got; }
            if (got != want && (got == 0 || p == 'Y' || !marks)) return false;
            (p == 'Y' ? y : p == 'M' ? m : d) = p == 'Y' && want == 2 ? century_ + (n - century_ % 100 + 100) % 100 : n;
        }
        const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
        static const int last[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        if (y < 1 || m < 1 || m > 12 || d < 1 || d > last[m - 1] + (m == 2 && leap ? 1 : 0)) return false;
        std::string time = at < v.size() ? v.substr(at) : std::string();
        if (!time.empty() && time[0] != ' ' && time[0] != 'T') return false;
        if (!time.empty()) time[0] = ' ';
        if (!with_time && time.find_first_not_of(" 0:.") != std::string::npos) {
            err = "'" + theirs.substr(0, 40) + "' has a time, and the field holds only a day";
            return false;
        }
        char iso[32];
        std::snprintf(iso, sizeof iso, "%04d-%02d-%02d", y, m, d);
        v = with_time ? iso + time : std::string(iso);
        err.clear();
        return true;
    }

    bool number(std::string& v, const Column& c, std::string& err) const
    {
        const std::string theirs = v;
        err = "'" + theirs.substr(0, 40) + "' is no " + (c.cents ? "amount in cents" : "number");
        bool minus = false;
        auto sign = [&] {
            if (!v.empty() && (v.front() == '-' || v.front() == '+')) { minus = v.front() == '-'; v = textio::trim(v.substr(1)); return true; }
            return false;
        };
        bool signed_ = sign();
        if (point_ != 0 || c.cents) {
            for (const char* money : {"$", "\xE2\x82\xAC", "\xC2\xA3"})
                if (v.compare(0, std::string(money).size(), money) == 0) { v = textio::trim(v.substr(std::string(money).size())); break; }
            if (!signed_) signed_ = sign();
            if (!signed_ && !v.empty() && v.back() == '-') { minus = true; v = textio::trim(v.substr(0, v.size() - 1)); }   // 12.50- as older programs write it
        }
        if (c.cents) {
            if (!digits(v)) return false;
            if (v.size() < 3) v.insert(0, 3 - v.size(), '0');
            v.insert(v.size() - 2, ".");
        }
        else if (point_ != 0) {
            const char group = point_ == ',' ? '.' : ',';
            const auto p = v.find(point_);
            std::string whole = v.substr(0, p);
            const std::string part = p == std::string::npos ? "" : v.substr(p + 1);
            if (whole.find(group) != std::string::npos) {
                std::vector<std::string> g(1);
                for (const char ch : whole) if (ch == group) g.emplace_back(); else g.back() += ch;
                for (std::size_t i = 0; i < g.size(); ++i)
                    if (!digits(g[i]) || (i == 0 ? g[i].size() > 3 : g[i].size() != 3)) return false;
                whole.erase(std::remove(whole.begin(), whole.end(), group), whole.end());
            }
            v = whole + (p == std::string::npos ? "" : "." + part);
        }
        dottalk::expr::ExactDecimal d;
        bool ok = v.find_first_not_of("0123456789.") == std::string::npos && dottalk::expr::parse_exact_decimal(v, d);
        if (!ok && point_ == 0 && !c.cents && v.find_first_of("eE") != std::string::npos && std::isdigit(static_cast<unsigned char>(v.front()))) {
            char* end = nullptr;                      // 1.5e-05, as SQLite and JSON may write it
            const double x = std::strtod(v.c_str(), &end);
            ok = end == v.c_str() + v.size() && dottalk::expr::exact_from_double(x, d);
        }
        if (!ok) {
            if (point_ == 0 && v.find_first_not_of("0123456789.,") == std::string::npos) err += ". DECIMAL says whether the point or the comma stands before the cents";
            return false;
        }
        d = dottalk::expr::exact_detail::stripped(d);
        const int room = c.field.type == 'I' ? 0 : c.field.type == 'Y' ? 4 : c.field.type == 'B' ? 38 : c.field.decimals;
        if (d.scale > room) {
            err = "'" + theirs.substr(0, 40) + "' has " + std::to_string(d.scale) + " decimals, and " + c.field.name + " holds " + std::to_string(room);
            return false;
        }
        d.negative = minus && !d.is_zero();
        v = dottalk::expr::exact_to_text(d);
        err.clear();
        return true;
    }
};

} // namespace cli::import_map
