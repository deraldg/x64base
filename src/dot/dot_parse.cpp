// @dottalk.file v1
// subsystem: dot
// layer: helper
// owns: reading a Dot program into a syntax tree
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

#include "dot/dot_syntax.hpp"

#include <algorithm>
#include <set>
#include <utility>

namespace dottalk::dot {

namespace {

enum class T { Word, Sign, Number, Text, Date, Sql, End };   // End: the end of a line

struct Token {
    T kind;
    std::string text;    // a word as written; the value of a text literal
    std::string upper;   // a word in upper case; otherwise as text
    int line;
};

bool space(char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
bool digit(char c) { return c >= '0' && c <= '9'; }
bool word_start(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; }
bool word_char(char c) { return word_start(c) || digit(c); }

std::string upper(std::string s)
{
    for (char& c : s) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return s;
}

std::string trimmed(const std::string& s)
{
    std::size_t b = 0, e = s.size();
    while (b < e && space(s[b])) ++b;
    while (e > b && space(s[e - 1])) --e;
    return s.substr(b, e - b);
}

// The position after the quoted text that starts at `at`, or npos. A doubled
// quote is part of the text.
std::size_t quoted_end(const std::string& s, std::size_t at)
{
    const char quote = s[at];
    for (std::size_t i = at + 1; i < s.size(); ++i) {
        if (s[i] != quote) continue;
        if (i + 1 < s.size() && s[i + 1] == quote) { ++i; continue; }
        return i + 1;
    }
    return std::string::npos;
}

std::string without_comment(const std::string& s)
{
    std::size_t i = 0;
    while (i < s.size()) {
        if (s[i] == '"' || s[i] == '\'') {
            const std::size_t end = quoted_end(s, i);
            i = end == std::string::npos ? i + 1 : end;
        } else if (s.compare(i, 2, "&&") == 0) break;
        else ++i;
    }
    std::string out = s.substr(0, i);
    while (!out.empty() && space(out.back())) out.pop_back();
    return out;
}

[[noreturn]] void not_understood(const std::string& text, int line)
{
    raise(Message::DotSyntax, {{"text", text.empty() ? message(Message::DotEndOfLine) : text.substr(0, 40)}}, line);
}

void block_open(const std::string& opener, const std::string& closer, int line)
{
    raise(Message::DotBlock, {{"opener", opener}, {"closer", closer}, {"line", std::to_string(line)}}, line);
}

class Lexer {
public:
    explicit Lexer(const std::string& source)
    {
        std::size_t at = source.rfind("\xEF\xBB\xBF", 0) == 0 ? 3 : 0;   // UTF-8 byte order mark
        while (at <= source.size()) {
            std::size_t end = source.find('\n', at);
            if (end == std::string::npos) end = source.size();
            lines_.push_back(source.substr(at, end - at));
            at = end + 1;
        }
    }

    std::vector<Token> run()
    {
        for (std::size_t at = 0; at < lines_.size();) {
            const int start = static_cast<int>(at) + 1;
            std::string text = without_comment(lines_[at++]);
            while (!text.empty() && text.back() == ';' && at < lines_.size()) {
                text.back() = ' ';
                text += without_comment(lines_[at++]);
            }
            const std::string body = trimmed(text);
            if (body.empty()) continue;
            std::size_t n = 0;
            while (n < body.size() && word_char(body[n])) ++n;
            const std::string first = upper(body.substr(0, n));
            if (first == "INSERT" || first == "UPDATE" || first == "DELETE") {
                add(T::Sql, body, start);
                add(T::End, "", start);
                continue;
            }
            line(body, start);
            add(T::End, "", start);
            const std::size_t count = out_.size();
            if (out_[count - 2].kind == T::Word && out_[count - 2].upper == "QUERY" &&
                (count < 3 || out_[count - 3].text != ".")) query(at, start);
        }
        return std::move(out_);
    }

private:
    std::vector<std::string> lines_;
    std::vector<Token> out_;

    void add(T kind, const std::string& text, int line) { out_.push_back({kind, text, kind == T::Word ? upper(text) : text, line}); }

    void query(std::size_t& at, int start)
    {
        std::string body;
        while (at < lines_.size() && upper(trimmed(without_comment(lines_[at]))) != "ENDQUERY")
            body += without_comment(lines_[at++]) + "\n";
        if (at == lines_.size()) block_open("QUERY", "ENDQUERY", start);
        add(T::Sql, body, start + 1);
        add(T::End, "", static_cast<int>(at));
    }

    void line(const std::string& s, int line)
    {
        std::size_t i = 0;
        while (i < s.size()) {
            const char c = s[i];
            if (space(c)) { ++i; continue; }
            if (s.compare(i, 2, "{^") == 0) {
                const std::size_t end = s.find('}', i);
                Value date;
                const std::string body = end == std::string::npos ? s.substr(i) : s.substr(i + 2, end - i - 2);
                if (end == std::string::npos || !parse_date(trimmed(body), date)) not_understood(s.substr(i, end == std::string::npos ? end : end - i + 1), line);
                add(T::Date, trimmed(body), line);
                i = end + 1;
                continue;
            }
            if (c == '.') {
                bool dotted = false;
                for (const auto& [form, word] : {std::pair<const char*, const char*>{".T.", "TRUE"}, {".F.", "FALSE"}, {".NULL.", "NULL"}}) {
                    const std::string f = form;
                    if (upper(s.substr(i, f.size())) != f) continue;
                    add(T::Word, word, line);
                    i += f.size();
                    dotted = true;
                    break;
                }
                if (dotted) continue;
            }
            if (digit(c) || (c == '.' && i + 1 < s.size() && digit(s[i + 1]))) {
                std::size_t e = i;
                while (e < s.size() && digit(s[e])) ++e;
                if (e + 1 < s.size() && s[e] == '.' && digit(s[e + 1])) {
                    ++e;
                    while (e < s.size() && digit(s[e])) ++e;
                }
                add(T::Number, s.substr(i, e - i), line);
                i = e;
                continue;
            }
            if (c == '"' || c == '\'') {
                const std::size_t end = quoted_end(s, i);
                if (end == std::string::npos) not_understood(s.substr(i), line);
                std::string value;
                for (std::size_t k = i + 1; k + 1 < end; ++k) {
                    value += s[k];
                    if (s[k] == c) ++k;
                }
                add(T::Text, value, line);
                i = end;
                continue;
            }
            if (word_start(c)) {
                std::size_t e = i;
                while (e < s.size() && word_char(s[e])) ++e;
                add(T::Word, s.substr(i, e - i), line);
                i = e;
                continue;
            }
            const std::string two = s.substr(i, 2);
            if (two == "<>" || two == "!=" || two == "<=" || two == ">=") { add(T::Sign, two, line); i += 2; continue; }
            if (std::string("-+*/=<>()[]{},.?").find(c) == std::string::npos) not_understood(s.substr(i, 20), line);
            add(T::Sign, std::string(1, c), line);
            ++i;
        }
    }
};

const std::vector<std::pair<std::string, std::string>> kBlocks = {
    {"FUNCTION", "ENDFUNC"}, {"CLASS", "ENDCLASS"}, {"METHOD", "ENDMETHOD"}, {"IF", "ENDIF"}, {"FOR", "ENDFOR"},
    {"WHILE", "ENDWHILE"}, {"WALK", "ENDWALK"}, {"USING", "ENDUSING"}, {"TRY", "ENDTRY"}, {"TRANSACTION", "ENDTRANSACTION"}};

void check_blocks(const std::vector<Token>& tokens)
{
    std::vector<std::pair<std::size_t, int>> open;   // which block, and the line of its opener
    bool first = true;
    for (const Token& t : tokens) {
        const bool leads = first && t.kind == T::Word;
        first = t.kind == T::End;
        if (!leads) continue;
        for (std::size_t b = 0; b < kBlocks.size(); ++b) {
            if (t.upper == kBlocks[b].first) open.emplace_back(b, t.line);
            if (t.upper != kBlocks[b].second) continue;
            if (open.empty()) not_understood(t.upper, t.line);
            const auto [opener, line] = open.back();
            open.pop_back();
            if (opener != b) block_open(kBlocks[opener].first, kBlocks[opener].second, line);
        }
    }
    if (!open.empty()) block_open(kBlocks[open.back().first].first, kBlocks[open.back().first].second, open.back().second);
}

const std::set<std::string> kReserved = {
    "AND", "CATCH", "CLASS", "CONTINUE", "DELETE", "DO", "DOT", "ELSE", "ELSEIF", "ENDCLASS", "ENDFOR", "ENDFUNC",
    "ENDIF", "ENDMETHOD", "ENDQUERY", "ENDTRANSACTION", "ENDTRY", "ENDUSING", "ENDWALK", "ENDWHILE", "EXIT",
    "FALSE", "FOR", "FUNCTION", "IF", "INSERT", "IS", "LOCAL", "METHOD", "NOT", "NULL", "OPEN", "OR", "PARAMETERS", "PUBLIC",
    "QUERY", "REQUIRE", "RETURN", "SUPER", "THIS", "THROW", "TRANSACTION", "TRUE", "TRY", "UPDATE", "USING", "WALK", "WHILE"};

class Parser {
public:
    Parser(std::vector<Token> tokens, int file) : tokens_(std::move(tokens)), file_(file) {}

    NodeRef program()
    {
        NodeRef p = make(K::Program);
        need("DOT");
        need(T::Number);
        end_line();
        if (is("PARAMETERS")) {
            NodeRef n = make(K::Parameters);
            ++at_;
            n->names = names();
            end_line();
            p->kids.push_back(std::move(n));
        }
        while (is("REQUIRE")) {
            NodeRef n = make(K::Require);
            ++at_;
            n->text = need(T::Text).text;
            end_line();
            p->kids.push_back(std::move(n));
        }
        while (at_ < tokens_.size())
            p->kids.push_back(is("FUNCTION") ? routine(K::Function, "ENDFUNC") : is("CLASS") ? a_class() : statement());
        return p;
    }

private:
    std::vector<Token> tokens_;
    int file_;
    std::size_t at_ = 0;
    int depth_ = 0;

    struct Deeper {
        Parser& p;
        explicit Deeper(Parser& parser, int line) : p(parser)
        {
            if (++p.depth_ > kMaxNesting) raise(Message::DotNesting, {{"limit", std::to_string(kMaxNesting)}}, line);
        }
        ~Deeper() { --p.depth_; }
    };

    const Token& now() const { return tokens_[std::min(at_, tokens_.size() - 1)]; }
    bool more() const { return at_ < tokens_.size(); }
    // A word of the grammar or a sign.
    bool is(const char* word, std::size_t ahead = 0) const
    {
        return at_ + ahead < tokens_.size() && (tokens_[at_ + ahead].kind == T::Word || tokens_[at_ + ahead].kind == T::Sign) &&
               tokens_[at_ + ahead].upper == word;
    }
    bool take(const char* word) { if (!is(word)) return false; ++at_; return true; }
    [[noreturn]] void stop() const { not_understood(now().text, now().line); }
    void need(const char* word) { if (!take(word)) stop(); }
    const Token& need(T kind) { if (!more() || now().kind != kind) stop(); return tokens_[at_++]; }
    void end_line() { need(T::End); }
    std::string word() { return need(T::Word).upper; }
    std::string name() { if (!more() || kReserved.count(now().upper)) stop(); return word(); }
    std::vector<std::string> names()
    {
        std::vector<std::string> out{name()};
        while (take(",")) out.push_back(name());
        return out;
    }
    NodeRef make(K kind) const
    {
        NodeRef n = std::make_unique<Node>();
        n->kind = kind;
        n->line = now().line;
        n->file = file_;
        return n;
    }
    NodeRef wrap(K kind, NodeRef kid) const
    {
        NodeRef n = std::make_unique<Node>();
        n->kind = kind;
        n->line = kid->line;
        n->file = file_;
        n->kids.push_back(std::move(kid));
        return n;
    }

    NodeRef routine(K kind, const char* closer)
    {
        NodeRef n = make(kind);
        ++at_;
        n->name = name();
        need("(");
        if (!is(")")) n->names = names();
        need(")");
        end_line();
        n->kids.push_back(block());
        need(closer);
        end_line();
        return n;
    }

    // Classes are read and checked in full; running them is a later step.
    NodeRef a_class()
    {
        NodeRef n = make(K::Class);
        ++at_;
        n->name = name();
        if (take("INHERITS")) n->names.push_back(name());
        if (take("FOR")) { need("TABLE"); n->text = word(); }
        end_line();
        while (!is("ENDCLASS")) {
            if (is("METHOD")) { n->kids.push_back(routine(K::Method, "ENDMETHOD")); continue; }
            if (is("DATA") || is("PROPERTY")) {
                NodeRef member = make(is("DATA") ? K::Data : K::Property);
                ++at_;
                member->name = name();
                if (member->kind == K::Property || is("=")) { need("="); member->kids.push_back(expr()); }
                n->kids.push_back(std::move(member));
            } else if (take("TABLES")) {
                do n->tables.push_back(word()); while (take(","));
            } else if (take("TREE")) {
                if (!n->tree.empty()) { --at_; stop(); }   // a class has one
                need("KEY");
                n->tree.push_back(word());
                const std::string link = take("LINK") ? word() : std::string();
                need("PARENT");
                n->tree.push_back(word());
                if (!link.empty()) {
                    n->tree.push_back(link);
                    need("CHILD");
                    n->tree.push_back(word());
                    if (take("QUANTITY")) n->tree.push_back(word());
                }
            } else stop();
            end_line();
        }
        ++at_;
        end_line();
        return n;
    }

    NodeRef block()
    {
        static const std::set<std::string> ends = {"ENDFUNC", "ENDMETHOD", "ELSEIF", "ELSE", "ENDIF", "ENDFOR", "ENDWHILE",
                                                   "ENDWALK", "ENDUSING", "CATCH", "ENDTRY", "ENDTRANSACTION"};
        NodeRef n = make(K::Block);
        while (more() && !(now().kind == T::Word && ends.count(now().upper))) n->kids.push_back(statement());
        return n;
    }

    NodeRef items(K kind)
    {
        NodeRef n = make(kind);
        ++at_;
        do {
            NodeRef item = make(K::Item);
            item->name = name();
            if (take("=")) item->kids.push_back(value());
            n->kids.push_back(std::move(item));
        } while (take(","));
        end_line();
        return n;
    }

    // A block that `closer` ends.
    void body(Node& n, const char* closer)
    {
        n.kids.push_back(block());
        need(closer);
        end_line();
    }

    NodeRef statement()
    {
        const Deeper deeper(*this, now().line);
        if (now().kind == T::Sql) {
            NodeRef n = make(K::Sql);
            n->text = tokens_[at_++].text;
            end_line();
            return n;
        }
        if (is("LOCAL")) return items(K::Local);
        if (is("PUBLIC")) return items(K::Public);
        if (is("?")) {
            NodeRef n = make(K::Print);
            ++at_;
            if (now().kind != T::End) args(*n);
            end_line();
            return n;
        }
        if (is("IF")) {
            NodeRef n = make(K::If);
            do {
                ++at_;
                n->kids.push_back(expr());
                end_line();
                n->kids.push_back(block());
            } while (is("ELSEIF"));
            if (take("ELSE")) { end_line(); n->kids.push_back(block()); }
            need("ENDIF");
            end_line();
            return n;
        }
        if (is("FOR")) {
            const bool each = is("EACH", 1) && !is("=", 2);
            NodeRef n = make(each ? K::ForEach : K::For);
            at_ += each ? 2 : 1;
            n->name = name();
            if (each) {
                need("IN");
                n->kids.push_back(value());
            } else {
                need("=");
                n->kids.push_back(expr());
                need("TO");
                n->kids.push_back(expr());
                if (take("STEP")) n->kids.push_back(expr());
            }
            end_line();
            body(*n, "ENDFOR");
            return n;
        }
        if (is("WHILE")) {
            NodeRef n = make(K::While);
            ++at_;
            n->kids.push_back(expr());
            end_line();
            body(*n, "ENDWHILE");
            return n;
        }
        if (is("WALK")) {
            NodeRef n = make(K::Walk);
            ++at_;
            n->name = name();
            need("FROM");
            n->kids.push_back(expr());
            if (take("NOCYCLE")) n->text += "NOCYCLE ";
            if (is("BREADTH")) n->text += "BREADTH";
            if (take("DEPTH") || take("BREADTH")) need("FIRST");
            if (take("ORDER")) {
                need("BY");
                do {
                    n->names.push_back(word());
                    if (!take("ASC") && take("DESC")) n->names.back().insert(0, "-");
                } while (take(","));
            }
            end_line();
            body(*n, "ENDWALK");
            return n;
        }
        if (is("USING")) {
            NodeRef n = make(K::Using);
            ++at_;
            need("WORKSPACE");
            n->name = name();
            if (take("=")) { n->text = "="; n->kids.push_back(expr()); }
            else if (take("UNDER")) { n->kids.push_back(make(K::Name)); n->kids[0]->name = name(); }
            end_line();
            body(*n, "ENDUSING");
            return n;
        }
        if (is("OPEN")) {
            NodeRef n = make(K::Open);
            ++at_;
            need("TABLES");
            do n->names.push_back(word()); while (take(","));
            end_line();
            return n;
        }
        if (is("TRY")) {
            NodeRef n = make(K::Try);
            ++at_;
            end_line();
            n->kids.push_back(block());
            need("CATCH");
            n->name = name();
            end_line();
            body(*n, "ENDTRY");
            return n;
        }
        if (is("TRANSACTION")) {
            NodeRef n = make(K::Transaction);
            ++at_;
            end_line();
            n->kids.push_back(block());
            n->slot = now().line;
            need("ENDTRANSACTION");
            end_line();
            return n;
        }
        if (is("RETURN") || is("EXIT") || is("CONTINUE")) {
            NodeRef n = make(is("RETURN") ? K::Return : is("EXIT") ? K::Exit : K::Continue);
            ++at_;
            if (n->kind == K::Return && now().kind != T::End) n->kids.push_back(value());
            end_line();
            return n;
        }
        if (is("THROW")) {
            NodeRef n = make(K::Throw);
            ++at_;
            n->kids.push_back(expr());
            if (take(",")) n->kids.push_back(expr());
            end_line();
            return n;
        }
        if (is("DO")) {
            NodeRef n = make(K::Do);
            ++at_;
            if (now().kind == T::Text) n->text = tokens_[at_++].text;
            else {
                n->text = need(T::Word).text;
                if (take(".")) n->text += "." + need(T::Word).text;
            }
            if (take("WITH")) args(*n);
            end_line();
            return n;
        }
        const int line = now().line;
        NodeRef target = postfix();
        NodeRef n = wrap(is("=") ? K::Assign : K::CallLine, std::move(target));
        n->line = line;
        if (take("=")) n->kids.push_back(value());
        end_line();
        return n;
    }

    void args(Node& n)
    {
        do n.kids.push_back(expr()); while (take(","));
    }

    NodeRef value()
    {
        if (!is("QUERY")) return expr();
        ++at_;
        end_line();
        NodeRef n = make(K::Query);
        n->text = need(T::Sql).text;
        end_line();
        need("ENDQUERY");
        return n;
    }

    NodeRef expr()
    {
        const Deeper deeper(*this, now().line);
        return several("OR", K::Or, [this] { return several("AND", K::And, [this] { return inverted(); }); });
    }

    template <class F> NodeRef several(const char* word, K kind, F part)
    {
        NodeRef first = part();
        if (!is(word)) return first;
        NodeRef n = wrap(kind, std::move(first));
        while (take(word)) n->kids.push_back(part());
        return n;
    }

    NodeRef inverted()
    {
        if (!is("NOT")) return comparison();
        const Deeper deeper(*this, now().line);
        ++at_;
        return wrap(K::Not, inverted());
    }

    NodeRef comparison()
    {
        NodeRef left = chain({"+", "-"}, K::Sum);
        if (take("IS")) {
            const bool negative = take("NOT");
            need("NULL");
            return wrap(negative ? K::IsNotNull : K::IsNull, std::move(left));
        }
        for (const char* sign : {"=", "<>", "!=", "<=", ">=", "<", ">"}) {
            if (!take(sign)) continue;
            NodeRef n = wrap(K::Compare, std::move(left));
            n->name = sign;
            n->kids.push_back(chain({"+", "-"}, K::Sum));
            return n;
        }
        return left;
    }

    NodeRef chain(std::vector<const char*> signs, K kind)
    {
        const auto part = [&] { return kind == K::Sum ? chain({"*", "/"}, K::Product) : signed_value(); };
        NodeRef out = part();
        bool started = false;
        for (;;) {
            const auto sign = std::find_if(signs.begin(), signs.end(), [&](const char* s) { return is(s); });
            if (sign == signs.end()) return out;
            ++at_;
            if (!started) { out = wrap(kind, std::move(out)); started = true; }
            out->text += *sign;
            out->kids.push_back(part());
        }
    }

    NodeRef signed_value()
    {
        if (!is("-") && !is("+")) return postfix();
        const Deeper deeper(*this, now().line);
        const K kind = is("-") ? K::Minus : K::Plus;
        ++at_;
        return wrap(kind, signed_value());
    }

    NodeRef postfix()
    {
        NodeRef out = primary();
        const int before = depth_;
        struct Restore { int& depth; int to; ~Restore() { depth = to; } } restore{depth_, before};
        for (;;) {
            if (is(".") || is("(") || is("[")) {
                if (++depth_ > kMaxNesting) raise(Message::DotNesting, {{"limit", std::to_string(kMaxNesting)}}, now().line);
            }
            if (take(".")) {
                const std::string member = word();
                const bool call = is("(");
                out = wrap(call ? K::MethodCall : K::Member, std::move(out));
                out->name = member;
                if (call) call_args(*out);
            } else if (is("(")) {
                if (out->kind == K::Name) out->kind = K::Call;
                else out = wrap(K::CallValue, std::move(out));
                call_args(*out);
            } else if (take("[")) {
                out = wrap(K::Index, std::move(out));
                args(*out);
                need("]");
            } else return out;
        }
    }

    void call_args(Node& n)
    {
        need("(");
        if (!is(")")) args(n);
        need(")");
    }

    NodeRef primary()
    {
        NodeRef n = make(K::Null);
        const Token& t = now();
        if (t.kind == T::Number || t.kind == T::Text || t.kind == T::Date) {
            n->kind = t.kind == T::Number ? K::Number : t.kind == T::Text ? K::Text : K::Date;
            n->text = t.text;
            ++at_;
            return n;
        }
        for (const auto& [literal, kind] : {std::pair<const char*, K>{"TRUE", K::True}, {"FALSE", K::False}, {"NULL", K::Null},
                                            {"THIS", K::This}, {"SUPER", K::Super}}) {
            if (!take(literal)) continue;
            n->kind = kind;
            return n;
        }
        if (take("{")) {
            n->kind = K::ArrayOf;
            while (!is("}")) {
                n->kids.push_back(expr());
                if (!take(",")) break;
            }
            need("}");
            return n;
        }
        if (take("(")) {
            NodeRef inner = expr();
            need(")");
            // A group of its own: (a) cannot be assigned, or called, like the name a.
            return inner->kind == K::Name ? wrap(K::Group, std::move(inner)) : std::move(inner);
        }
        n->kind = K::Name;
        n->name = name();
        return n;
    }
};

} // namespace

NodeRef parse(const std::string& source, int file)
{
    std::vector<Token> tokens = Lexer(source).run();
    check_blocks(tokens);
    return Parser(std::move(tokens), file).program();
}

} // namespace dottalk::dot
