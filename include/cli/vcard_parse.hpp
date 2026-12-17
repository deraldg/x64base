// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: vCard reader
// project: project.x64base.runtime
// lane: AIF-206
// owner: member.derald
// status: supported

// cli/vcard_parse.hpp -- vCard reading shared by IMPORTSQL FILE ... FORMAT
// VCARD|VCARDPROP and DDL SEED VCARD|VCARDPROP (AIF-206 M5, owner-approved
// plan with rulings V-a..V-h, 2026-12-16 PT). EXPORT ... VCARD (step V2)
// writes what this reads back.
//
// Sources (credited in the lane doc): RFC 6350 (vCard 4.0), RFC 2426
// (vCard 3.0), the versit vCard 2.1 specification (QUOTED-PRINTABLE,
// CHARSET, bare parameters), RFC 6868 (^n ^^ ^' in parameter values).
//
//   parse_vcards   file bytes -> cards -> properties, or a refusal naming
//                  the card and the line
//   Card / Prop    one card; one property: group, NAME, parameters, value
//   params_text    canonical parameter text: NAME=v1,v2;NAME2=v (RFC 6868
//                  encoded, quoted where a value holds , ; or :)
//   split_struct   the components of a structured value (N, ADR, ORG)
//
// What the reader does (rulings V-c, V-d, V-f, V-g):
//   * Strips a UTF-8 BOM; takes CRLF or LF; unfolds a line that starts with
//     a space or tab (the first white space character is removed).
//   * 2.1 QUOTED-PRINTABLE: a trailing '=' is a soft line break; =XX is
//     decoded; a bad sequence is refused.
//   * CHARSET: UTF-8 in any version; ISO-8859-1 and Windows-1252 in 2.1
//     only, decoded to UTF-8; any other charset is refused. A value that is
//     not valid UTF-8 after decoding is refused.
//   * ENCODING=b / BASE64 values stay base64 text (white space removed);
//     they are checked, never decoded (V-d). data: URIs are kept as text.
//   * Text values are unescaped (\n \N -> line break, \\ \, \; \: -> the
//     character). Structured and list values (N, ADR, ORG, GENDER,
//     CLIENTPIDMAP, CATEGORIES, NICKNAME, REQUEST-STATUS) keep their
//     escapes, except that \n becomes a line break, so their ; and ,
//     separators stay readable (V-c).
//   * X- and unknown properties are kept (V-f). Refused: a missing BEGIN,
//     END or VERSION; a VERSION other than 2.1, 3.0, 4.0; a line with no
//     colon; a 3.0 / 4.0 card with no FN; a nested BEGIN (2.1 AGENT); a
//     non-blank line outside a card; a file with no card.
#pragma once

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace cli_vcard {

struct Param
{
    std::string name;                 // upper case
    std::vector<std::string> values;  // decoded (RFC 6868), unquoted
};

struct Prop
{
    std::size_t line = 0;   // physical line where the property starts
    std::string group;      // as written ("item1"), may be empty
    std::string name;       // upper case
    std::vector<Param> params;
    std::string value;      // decoded, unescaped per V-c
};

struct Card
{
    std::size_t line = 0;   // the BEGIN:VCARD line
    std::string version;    // 2.1 | 3.0 | 4.0
    std::vector<Prop> props;
};

namespace detail {

inline std::string upper(std::string s)
{
    for (char& c : s)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

inline bool iequals(const std::string& a, const char* b)
{
    return upper(a) == upper(std::string(b));
}

inline void put_utf8(std::string& out, std::uint32_t cp)
{
    if (cp < 0x80)
        out.push_back(static_cast<char>(cp));
    else if (cp < 0x800)
    {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    else
    {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

inline bool valid_utf8(const std::string& s)
{
    std::size_t i = 0;
    while (i < s.size())
    {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        std::size_t n = 0;
        std::uint32_t cp = 0;
        if (c < 0x80) { ++i; continue; }
        if ((c & 0xE0) == 0xC0) { n = 1; cp = c & 0x1F; }
        else if ((c & 0xF0) == 0xE0) { n = 2; cp = c & 0x0F; }
        else if ((c & 0xF8) == 0xF0) { n = 3; cp = c & 0x07; }
        else return false;
        for (std::size_t k = 1; k <= n; ++k)
        {
            if (i + k >= s.size()) return false;
            const unsigned char cc = static_cast<unsigned char>(s[i + k]);
            if ((cc & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (cc & 0x3F);
        }
        if ((n == 1 && cp < 0x80) || (n == 2 && cp < 0x800) || (n == 3 && cp < 0x10000) ||
            cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
            return false;
        i += n + 1;
    }
    return true;
}

// Windows-1252 0x80..0x9F; 0 = not assigned.
inline std::uint32_t cp1252_high(unsigned char c)
{
    static const std::uint32_t t[32] = {
        0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
        0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
        0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
        0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178};
    return t[c - 0x80];
}

// Bytes in `charset` -> UTF-8. False (with why) for an unknown charset or
// a byte the charset does not assign.
inline bool to_utf8(const std::string& bytes, const std::string& charset,
                    std::string& out, std::string& why)
{
    const std::string cs = upper(charset);
    if (cs.empty() || cs == "UTF-8" || cs == "UTF8" || cs == "US-ASCII" || cs == "ASCII")
    {
        if (!valid_utf8(bytes))
        {
            why = cs.empty() || cs.rfind("UTF", 0) == 0
                ? "the value is not valid UTF-8"
                : "the value is not " + charset;
            return false;
        }
        out = bytes;
        return true;
    }
    const bool latin1 = cs == "ISO-8859-1" || cs == "LATIN1" || cs == "ISO8859-1";
    const bool w1252 = cs == "WINDOWS-1252" || cs == "CP1252";
    if (!latin1 && !w1252)
    {
        why = "CHARSET=" + charset + " is not supported (UTF-8, ISO-8859-1, Windows-1252; ruling V-g)";
        return false;
    }
    out.clear();
    for (unsigned char c : bytes)
    {
        std::uint32_t cp = c;
        if (w1252 && c >= 0x80 && c <= 0x9F)
        {
            cp = cp1252_high(c);
            if (cp == 0)
            {
                why = "byte 0x" + std::string(1, "0123456789ABCDEF"[c >> 4]) +
                      std::string(1, "0123456789ABCDEF"[c & 15]) + " is not assigned in Windows-1252";
                return false;
            }
        }
        put_utf8(out, cp);
    }
    return true;
}

inline int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

inline bool qp_decode(const std::string& in, std::string& out, std::string& why)
{
    out.clear();
    for (std::size_t i = 0; i < in.size(); ++i)
    {
        if (in[i] != '=')
        {
            out.push_back(in[i]);
            continue;
        }
        if (i + 2 >= in.size())
        {
            why = "a bad QUOTED-PRINTABLE sequence (an '=' without two hex digits)";
            return false;
        }
        const int hi = hexval(in[i + 1]);
        const int lo = hexval(in[i + 2]);
        if (hi < 0 || lo < 0)
        {
            why = "a bad QUOTED-PRINTABLE sequence '=" + in.substr(i + 1, 2) + "'";
            return false;
        }
        out.push_back(static_cast<char>(hi * 16 + lo));
        i += 2;
    }
    return true;
}

// Base64 stays text (V-d): white space removed, alphabet and padding checked.
inline bool base64_text(const std::string& in, std::string& out, std::string& why)
{
    out.clear();
    for (char c : in)
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n')
            out.push_back(c);
    std::size_t pad = 0;
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        const char c = out[i];
        if (c == '=')
        {
            ++pad;
            continue;
        }
        const bool ok = std::isalnum(static_cast<unsigned char>(c)) || c == '+' || c == '/';
        if (!ok || pad > 0)
        {
            why = "a bad base64 value (character '" + std::string(1, c) + "' at offset " +
                  std::to_string(i) + ")";
            return false;
        }
    }
    if (pad > 2 || out.size() % 4 != 0)
    {
        why = "a bad base64 value (length " + std::to_string(out.size()) +
              " is not a multiple of 4, or too much padding)";
        return false;
    }
    return true;
}

inline bool structured_name(const std::string& n)
{
    return n == "N" || n == "ADR" || n == "ORG" || n == "GENDER" || n == "CLIENTPIDMAP" ||
           n == "CATEGORIES" || n == "NICKNAME" || n == "REQUEST-STATUS";
}

// V-c. Text: full unescape. Structured: only \n -> line break, the rest kept.
inline std::string unescape(const std::string& v, bool structured)
{
    std::string out;
    out.reserve(v.size());
    for (std::size_t i = 0; i < v.size(); ++i)
    {
        if (v[i] != '\\' || i + 1 >= v.size())
        {
            out.push_back(v[i]);
            continue;
        }
        const char n = v[i + 1];
        if (n == 'n' || n == 'N')
            out.push_back('\n');
        else if (!structured && (n == '\\' || n == ',' || n == ';' || n == ':'))
            out.push_back(n);
        else
        {
            out.push_back('\\');
            out.push_back(n);
        }
        ++i;
    }
    return out;
}

// RFC 6868: ^n -> LF, ^^ -> ^, ^' -> ". Any other ^ is kept as written.
inline std::string caret_decode(const std::string& v)
{
    std::string out;
    for (std::size_t i = 0; i < v.size(); ++i)
    {
        if (v[i] == '^' && i + 1 < v.size())
        {
            const char n = v[i + 1];
            if (n == 'n' || n == 'N') { out.push_back('\n'); ++i; continue; }
            if (n == '^') { out.push_back('^'); ++i; continue; }
            if (n == '\'') { out.push_back('"'); ++i; continue; }
        }
        out.push_back(v[i]);
    }
    return out;
}

inline std::string caret_encode(const std::string& v)
{
    std::string out;
    for (char c : v)
    {
        if (c == '^') out += "^^";
        else if (c == '\n') out += "^n";
        else if (c == '"') out += "^'";
        else out.push_back(c);
    }
    return out;
}

// Index of the colon that ends the name/parameter part, outside quotes.
inline std::size_t value_colon(const std::string& s)
{
    bool quoted = false;
    for (std::size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == '"') quoted = !quoted;
        else if (s[i] == ':' && !quoted) return i;
    }
    return std::string::npos;
}

// Split on `sep` outside double quotes.
inline std::vector<std::string> split_outside_quotes(const std::string& s, char sep)
{
    std::vector<std::string> out(1);
    bool quoted = false;
    for (char c : s)
    {
        if (c == '"') quoted = !quoted;
        if (c == sep && !quoted)
            out.emplace_back();
        else
            out.back().push_back(c);
    }
    return out;
}

inline bool name_token(const std::string& s)
{
    if (s.empty())
        return false;
    for (char c : s)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-')
            return false;
    return true;
}

// The parameter part says QUOTED-PRINTABLE (ENCODING=... or a 2.1 bare word).
inline bool says_qp(const std::string& head)
{
    const std::size_t semi = head.find(';');
    if (semi == std::string::npos)
        return false;
    for (const std::string& p : split_outside_quotes(head.substr(semi + 1), ';'))
    {
        const std::string u = upper(p);
        if (u == "QUOTED-PRINTABLE" || u == "ENCODING=QUOTED-PRINTABLE")
            return true;
    }
    return false;
}

inline void add_param(std::vector<Param>& params, const std::string& name, const std::string& value)
{
    for (Param& p : params)
        if (p.name == name)
        {
            p.values.push_back(value);
            return;
        }
    params.push_back(Param{name, {value}});
}

inline const Param* find_param(const std::vector<Param>& params, const char* name)
{
    for (const Param& p : params)
        if (p.name == name)
            return &p;
    return nullptr;
}

inline void drop_param(std::vector<Param>& params, const char* name)
{
    for (std::size_t i = 0; i < params.size(); ++i)
        if (params[i].name == name)
        {
            params.erase(params.begin() + static_cast<std::ptrdiff_t>(i));
            return;
        }
}

struct Logical
{
    std::size_t line = 0;
    std::string text;
};

} // namespace detail

// Canonical parameter text (stored in CARDPROP.PARAMS, written back by V2).
inline std::string params_text(const std::vector<Param>& params)
{
    std::string out;
    for (const Param& p : params)
    {
        if (!out.empty())
            out.push_back(';');
        out += p.name;
        out.push_back('=');
        for (std::size_t i = 0; i < p.values.size(); ++i)
        {
            if (i) out.push_back(',');
            const std::string enc = detail::caret_encode(p.values[i]);
            if (enc.find_first_of(",;:") != std::string::npos)
                out += "\"" + enc + "\"";
            else
                out += enc;
        }
    }
    return out;
}

// Components of a structured value (escapes still in, per V-c), each then
// unescaped for display: split on unescaped ';'.
inline std::vector<std::string> split_struct(const std::string& v)
{
    std::vector<std::string> raw(1);
    for (std::size_t i = 0; i < v.size(); ++i)
    {
        if (v[i] == '\\' && i + 1 < v.size())
        {
            raw.back().push_back(v[i]);
            raw.back().push_back(v[i + 1]);
            ++i;
        }
        else if (v[i] == ';')
            raw.emplace_back();
        else
            raw.back().push_back(v[i]);
    }
    for (std::string& r : raw)
        r = detail::unescape(r, false);
    return raw;
}

inline bool parse_vcards(std::istream& in, std::vector<Card>& cards, std::string& error)
{
    using namespace detail;
    cards.clear();
    std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF &&
        static_cast<unsigned char>(bytes[1]) == 0xBB && static_cast<unsigned char>(bytes[2]) == 0xBF)
        bytes.erase(0, 3);

    // Physical lines.
    std::vector<std::string> phys;
    {
        std::size_t at = 0;
        while (at <= bytes.size())
        {
            std::size_t nl = bytes.find('\n', at);
            if (nl == std::string::npos)
            {
                if (at < bytes.size())
                    phys.push_back(bytes.substr(at));
                break;
            }
            std::string l = bytes.substr(at, nl - at);
            if (!l.empty() && l.back() == '\r')
                l.pop_back();
            phys.push_back(std::move(l));
            at = nl + 1;
        }
    }

    // Logical lines: QUOTED-PRINTABLE soft breaks, then RFC unfolding.
    std::vector<Logical> logical;
    for (std::size_t i = 0; i < phys.size();)
    {
        Logical l{i + 1, phys[i]};
        ++i;
        for (;;)
        {
            const std::size_t colon = value_colon(l.text);
            const bool qp = colon != std::string::npos && says_qp(l.text.substr(0, colon));
            if (qp && !l.text.empty() && l.text.back() == '=' && i < phys.size())
            {
                l.text.pop_back();
                l.text += phys[i++];
                continue;
            }
            if (i < phys.size() && !phys[i].empty() && (phys[i][0] == ' ' || phys[i][0] == '\t'))
            {
                l.text += phys[i++].substr(1);
                continue;
            }
            break;
        }
        logical.push_back(std::move(l));
    }

    std::vector<Logical> body;   // the current card's lines
    bool inCard = false;
    std::size_t beginLine = 0;

    auto where = [&](std::size_t line) {
        return "card " + std::to_string(cards.size() + 1) + ", line " + std::to_string(line) + ": ";
    };

    auto finish = [&](std::size_t endLine) -> bool {
        Card card;
        card.line = beginLine;
        // VERSION first: it decides the charset rule for every other line.
        for (const Logical& l : body)
        {
            const std::size_t colon = value_colon(l.text);
            if (colon == std::string::npos)
            {
                error = where(l.line) + "a line with no colon";
                return false;
            }
            std::string head = l.text.substr(0, colon);
            const std::size_t dot = head.find('.');
            const std::size_t semi = head.find(';');
            std::string name = head.substr(0, semi);
            if (dot != std::string::npos && dot < semi)
                name = head.substr(dot + 1, semi == std::string::npos ? std::string::npos : semi - dot - 1);
            if (upper(name) == "VERSION")
            {
                if (!card.version.empty())
                {
                    error = where(l.line) + "VERSION appears twice";
                    return false;
                }
                card.version = l.text.substr(colon + 1);
                while (!card.version.empty() && (card.version.back() == ' ' || card.version.back() == '\t'))
                    card.version.pop_back();
                if (card.version != "2.1" && card.version != "3.0" && card.version != "4.0")
                {
                    error = where(l.line) + "VERSION " + card.version +
                            " is not supported (2.1, 3.0, 4.0; ruling V-b)";
                    return false;
                }
            }
        }
        if (card.version.empty())
        {
            error = where(beginLine) + "the card has no VERSION";
            return false;
        }
        const bool v21 = card.version == "2.1";
        bool sawFn = false;
        for (const Logical& l : body)
        {
            const std::size_t colon = value_colon(l.text);
            const std::string head = l.text.substr(0, colon);
            std::string raw = l.text.substr(colon + 1);
            std::vector<std::string> parts = split_outside_quotes(head, ';');
            Prop p;
            p.line = l.line;
            std::string nm = parts[0];
            const std::size_t dot = nm.find('.');
            if (dot != std::string::npos)
            {
                p.group = nm.substr(0, dot);
                nm = nm.substr(dot + 1);
                if (!name_token(p.group))
                {
                    error = where(l.line) + "bad group name '" + p.group + "'";
                    return false;
                }
            }
            if (!name_token(nm))
            {
                error = where(l.line) + "bad property name '" + nm + "'";
                return false;
            }
            p.name = upper(nm);
            if (p.name == "BEGIN")
            {
                error = where(l.line) + "a nested BEGIN (an embedded vCard, e.g. 2.1 AGENT) is not supported";
                return false;
            }
            for (std::size_t k = 1; k < parts.size(); ++k)
            {
                const std::string& part = parts[k];
                if (part.empty())
                    continue;
                const std::size_t eq = part.find('=');
                if (eq == std::string::npos)
                {
                    // 2.1 bare parameter: an encoding word, else a TYPE.
                    const std::string u = upper(part);
                    if (u == "QUOTED-PRINTABLE" || u == "BASE64" || u == "8BIT" || u == "7BIT" || u == "B")
                        add_param(p.params, "ENCODING", part);
                    else
                        add_param(p.params, "TYPE", part);
                    continue;
                }
                const std::string pname = upper(part.substr(0, eq));
                if (!name_token(pname))
                {
                    error = where(l.line) + "bad parameter name '" + part.substr(0, eq) + "'";
                    return false;
                }
                for (std::string v : split_outside_quotes(part.substr(eq + 1), ','))
                {
                    if (v.size() >= 2 && v.front() == '"' && v.back() == '"')
                        v = v.substr(1, v.size() - 2);
                    add_param(p.params, pname, caret_decode(v));
                }
            }

            // Encoding and character set (V-d, V-g).
            const Param* enc = find_param(p.params, "ENCODING");
            const std::string encv = enc && !enc->values.empty() ? upper(enc->values[0]) : std::string();
            const Param* cs = find_param(p.params, "CHARSET");
            const std::string charset = cs && !cs->values.empty() ? cs->values[0] : std::string();
            std::string why;
            if (!charset.empty() && !v21 && upper(charset) != "UTF-8" && upper(charset) != "UTF8")
            {
                error = where(l.line) + "CHARSET=" + charset + " in a " + card.version +
                        " card (3.0 and 4.0 are UTF-8; ruling V-g)";
                return false;
            }
            if (encv == "B" || encv == "BASE64")
            {
                std::string text;
                if (!base64_text(raw, text, why))
                {
                    error = where(l.line) + p.name + ": " + why;
                    return false;
                }
                p.value = text;
            }
            else
            {
                std::string decoded = raw;
                if (encv == "QUOTED-PRINTABLE")
                {
                    if (!qp_decode(raw, decoded, why))
                    {
                        error = where(l.line) + p.name + ": " + why;
                        return false;
                    }
                    drop_param(p.params, "ENCODING");
                }
                else if (encv == "8BIT" || encv == "7BIT")
                    drop_param(p.params, "ENCODING");
                std::string utf8;
                if (!to_utf8(decoded, charset, utf8, why))
                {
                    error = where(l.line) + p.name + ": " + why;
                    return false;
                }
                drop_param(p.params, "CHARSET");
                p.value = unescape(utf8, structured_name(p.name));
            }
            if (p.name == "VERSION")
                p.value = card.version;
            if (p.name == "FN")
                sawFn = true;
            card.props.push_back(std::move(p));
        }
        if (!v21 && !sawFn)
        {
            error = where(beginLine) + "a " + card.version + " card has no FN (RFC " +
                    (card.version == "4.0" ? "6350" : "2426") + " requires it)";
            return false;
        }
        (void)endLine;
        cards.push_back(std::move(card));
        return true;
    };

    for (const Logical& l : logical)
    {
        const bool blank = l.text.find_first_not_of(" \t") == std::string::npos;
        const std::size_t colon = value_colon(l.text);
        const std::string head = colon == std::string::npos ? l.text : upper(l.text.substr(0, colon));
        std::string val = colon == std::string::npos ? std::string() : upper(l.text.substr(colon + 1));
        while (!val.empty() && (val.back() == ' ' || val.back() == '\t'))
            val.pop_back();
        const bool isBegin = colon != std::string::npos && head == "BEGIN" && val == "VCARD";
        const bool isEnd = colon != std::string::npos && head == "END" && val == "VCARD";
        if (!inCard)
        {
            if (blank)
                continue;
            if (!isBegin)
            {
                error = "line " + std::to_string(l.line) +
                        ": text outside a card (expected BEGIN:VCARD)";
                return false;
            }
            inCard = true;
            beginLine = l.line;
            body.clear();
            continue;
        }
        if (isBegin)
        {
            error = where(l.line) + "a nested BEGIN:VCARD (the card that starts at line " +
                    std::to_string(beginLine) + " has no END)";
            return false;
        }
        if (isEnd)
        {
            if (!finish(l.line))
                return false;
            inCard = false;
            continue;
        }
        if (blank)
            continue;   // 2.1 writers end a base64 value with a blank line
        body.push_back(l);
    }
    if (inCard)
    {
        error = where(beginLine) + "the card has no END:VCARD";
        return false;
    }
    if (cards.empty())
    {
        error = "no vCard in the file (no BEGIN:VCARD line)";
        return false;
    }
    return true;
}

} // namespace cli_vcard
