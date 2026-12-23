// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: the usage-line reader (one contract usage line as words and blanks)
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

// src/cli/usage_line.cpp
#include "cli/usage_line.hpp"

#include <cctype>
#include <cstring>
#include <utility>

namespace cli::usageline {
namespace {

struct Token {
    enum class Kind { Word, Blank, Open, Close, Bar, Dots };
    Kind kind;
    std::string text;      // Word, Blank
    bool space_before;
};

bool is_literal(const std::string& s)
{
    if (s.empty()) return false;
    for (const char c : s) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (!std::isupper(u) && !std::isdigit(u) && !std::strchr("_-?*/.#=:&", c)) return false;
    }
    return true;
}

std::vector<std::string> split_bar(const std::string& s)
{
    std::vector<std::string> out(1);
    for (const char c : s) {
        if (c == '|') out.emplace_back();
        else out.back() += c;
    }
    return out;
}

// False with the reason when a mark is left open.
bool tokenize(const std::string& s, std::vector<Token>& out, std::string& why)
{
    using K = Token::Kind;
    bool space = true;
    for (std::size_t i = 0; i < s.size();) {
        const char c = s[i];
        if (std::isspace(static_cast<unsigned char>(c))) { space = true; ++i; continue; }
        if (c == '<') {
            const auto end = s.find('>', i);
            if (end == std::string::npos) { why = "a '<' is not closed"; return false; }
            out.push_back({K::Blank, s.substr(i + 1, end - i - 1), space});
            i = end + 1;
        } else if (c == '[') { out.push_back({K::Open, "", space}); ++i; }
        else if (c == ']')   { out.push_back({K::Close, "", space}); ++i; }
        else if (c == '|')   { out.push_back({K::Bar, "", space}); ++i; }
        else if (s.compare(i, 3, "...") == 0) { out.push_back({K::Dots, "", space}); i += 3; }
        else {
            const std::size_t from = i;
            while (i < s.size() && !std::isspace(static_cast<unsigned char>(s[i])) &&
                   !std::strchr("<[]|", s[i]) && s.compare(i, 3, "...") != 0) ++i;
            out.push_back({K::Word, s.substr(from, i - from), space});
        }
        space = false;
    }
    return true;
}

class Reader {
public:
    Reader(const std::vector<Token>& t, Form& f) : t_(t), f_(f) {}

    bool read()
    {
        if (!sequence(f_.parts, false)) return false;
        return at_ == t_.size() || fail("a ']' has no '['");
    }

private:
    using K = Token::Kind;

    bool fail(const std::string& why) { f_.why = why; return false; }
    bool is(std::size_t i, K k) const { return i < t_.size() && t_[i].kind == k; }

    // Read items up to the end of the line, or to the ']' of the open bracket.
    bool sequence(std::vector<Part>& out, bool optional)
    {
        const std::size_t start = at_;
        while (at_ < t_.size() && !is(at_, K::Close)) {
            const Token& tok = t_[at_];
            if (at_ > start && !tok.space_before && tok.kind != K::Dots)
                return fail("two parts are joined with no space between them");
            Part p;
            if (tok.kind == K::Word) {
                if (!word(p, optional, start)) return false;
            } else if (tok.kind == K::Blank) {
                if (!blank(p, optional)) return false;
            } else if (tok.kind == K::Open) {
                p.kind = Part::Kind::Optional;
                ++at_;
                if (!sequence(p.parts, true)) return false;
                if (!is(at_, K::Close)) return fail("a '[' is not closed");
                ++at_;
                if (p.parts.empty()) return fail("a '[ ]' is empty");
                if (is(at_, K::Dots)) { p.repeats = true; ++at_; }
            } else if (tok.kind == K::Dots) {
                return fail("'...' follows a fixed word, so what comes next is not said");
            } else {
                return fail("'|' stands between more than single words");
            }
            if (is(at_, K::Bar)) return fail("'|' stands between more than single words");
            out.push_back(std::move(p));
        }
        return true;
    }

    // WORD, or WORD|WORD. Spaces around '|' are read only when the choice is
    // all that a [ ] holds; elsewhere "ON | OFF" could split the whole line.
    bool word(Part& p, bool in_optional, std::size_t seq_start)
    {
        std::vector<std::string> words{t_[at_].text};
        bool spaced = false;
        const std::size_t first = at_++;
        while (is(at_, K::Bar)) {
            if (!is(at_ + 1, K::Word)) return fail("'|' mixes a fixed word with something else");
            spaced = spaced || t_[at_].space_before || t_[at_ + 1].space_before;
            words.push_back(t_[at_ + 1].text);
            at_ += 2;
        }
        for (const auto& w : words)
            if (!is_literal(w)) return fail("'" + w + "' is not a command word");
        if (words.size() == 1) { p.word = words[0]; return true; }
        if (spaced && !(in_optional && first == seq_start && is(at_, K::Close)))
            return fail("'|' stands between more than single words");
        // [ALL|NEXT <n>] and [AS JSON|AS TEXT] may split the whole bracket, and
        // [SUM|MAX <n>] may not; nothing in the line says which.
        if (in_optional && at_ < t_.size() && !is(at_, K::Close))
            return fail("something follows a '|' choice inside '[ ]', so what it splits is not clear");
        if (first > seq_start && t_[first - 1].kind == K::Word)
            for (const auto& w : words)
                if (w == t_[first - 1].text) return fail("'|' stands between more than single words");
        Argument a;
        for (const auto& w : words) a.name += (a.name.empty() ? "" : "|") + w;
        a.choices = std::move(words);
        add(p, std::move(a), in_optional);
        return true;
    }

    bool blank(Part& p, bool optional)
    {
        Argument a;
        a.name = t_[at_++].text;
        if (a.name.size() > 3 && a.name.compare(a.name.size() - 3, 3, "...") == 0) {
            a.name.resize(a.name.size() - 3);
            a.repeats = true;
        }
        if (a.name.find_first_not_of(" \t") == std::string::npos) return fail("a '< >' has no name");
        // <C|D|L> lists what may be typed. <field|#> names two kinds of value.
        // '#' alone is a placeholder in these contracts, never a word to type.
        const auto alts = split_bar(a.name);
        bool literals = alts.size() > 1;
        for (const auto& s : alts) literals = literals && is_literal(s) && s != "#";
        if (literals) a.choices = alts;
        if (is(at_, K::Dots)) { a.repeats = true; ++at_; }
        add(p, std::move(a), optional);
        return true;
    }

    void add(Part& p, Argument a, bool optional)
    {
        a.required = !optional;
        p.kind = Part::Kind::Argument;
        p.argument = f_.arguments.size();
        f_.arguments.push_back(std::move(a));
    }

    const std::vector<Token>& t_;
    Form& f_;
    std::size_t at_{0};
};

std::string compact(const std::string& s)
{
    std::string out;
    for (const char c : s)
        if (c != ' ' && c != '_' && c != '-')
            out += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

bool starts_with_name(const std::vector<Part>& parts, const std::vector<std::string>& names)
{
    std::string so_far;
    for (const auto& p : parts) {
        if (p.kind != Part::Kind::Word) return false;
        so_far += compact(p.word);
        for (const auto& n : names)
            if (!so_far.empty() && so_far == compact(n)) return true;
    }
    return false;
}

} // namespace

Form read_usage_line(const std::string& line, const std::vector<std::string>& names)
{
    Form f;
    f.line = line;
    std::vector<Token> tokens;
    f.readable = tokenize(line, tokens, f.why) && Reader(tokens, f).read();
    if (f.readable && !starts_with_name(f.parts, names)) {
        f.readable = false;
        f.why = "it does not start with the command's name";
    }
    if (!f.readable) {
        f.parts.clear();
        f.arguments.clear();
    }
    return f;
}

} // namespace cli::usageline
