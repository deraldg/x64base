// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: what the target of dot.run means, and the Dot text that calls the function, with no toolkit in it
// project: project.x64base.gui
// lane: AIF-224
// owner: member.derald
// status: experimental

// gui/uidef/uidef_dot_rules.cpp -- see uidef_dot.hpp.
#include "uidef_dot.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>

#include "uidef_words.hpp"

namespace uidef::dot {
namespace {

namespace fs = std::filesystem;

const char kBegin[] = "==dot.run==begin==", kEnd[] = "==dot.run==end==";

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string trim(const std::string& s) {
    const auto b = s.find_first_not_of(" \t\r");
    return b == std::string::npos ? std::string() : s.substr(b, s.find_last_not_of(" \t\r") - b + 1);
}
bool is_name(const std::string& s) {
    return !s.empty() && !std::isdigit(static_cast<unsigned char>(s[0])) &&
           std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; });
}

} // namespace

Function find(const std::string& folder, const std::string& target) {
    Function f;
    const auto no = [&f](const std::string& why) { f.error = why; return f; };
    const auto dot = target.find('.');
    const std::string program = target.substr(0, dot), name = dot == std::string::npos ? std::string() : target.substr(dot + 1);
    if (!is_name(program) || !is_name(name)) return no("its target must be a Dot program and a function in it, such as students.honor_roll, not \"" + target + "\".");
    const fs::path path = fs::path(folder) / "dot" / (program + ".prg");
    std::ifstream in(path, std::ios::binary);
    if (!in) return no("there is no Dot program " + path.generic_string() + ".");
    f.program = fs::absolute(path).generic_string();
    static const std::regex kFunction(R"(^\s*FUNCTION\s+(\w+)\s*\(([^)]*)\))", std::regex::icase), kFirst(R"(^DOT\s+[^\s&]+\s*(&&.*)?$)", std::regex::icase);
    bool first = true;
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (first) {
            if (line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);
            if (!std::regex_match(line, kFirst)) return no(path.generic_string() + " is no Dot program: its first line must be DOT 1.0.");
            first = false;
            continue;
        }
        std::smatch m;
        if (!std::regex_search(line, m, kFunction) || lower(m[1]) != lower(name)) continue;
        f.name = m[1];
        std::istringstream list(m[2]);
        for (std::string p; std::getline(list, p, ',');)
            if (!trim(p).empty()) f.fields.push_back(trim(p));
        return f;
    }
    return no("the Dot program " + path.generic_string() + " has no function " + name + ".");
}

std::string literal(char type, const std::string& value) {
    const std::string v = trim(value);
    switch (std::toupper(static_cast<unsigned char>(type))) {
    case 'N': case 'F': case 'I': case 'B': case 'Y': {
        static const std::regex kNumber(R"([+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?)");
        static const std::regex kPlain(R"(-?\d+(\.\d+)?)");   // written as it is, so that no digit is lost
        return v.empty() ? "NULL" : std::regex_match(v, kPlain) ? v : std::regex_match(v, kNumber) ? "VAL(\"" + v + "\")" : std::string();
    }
    case 'D': {
        std::string day;
        for (const char c : v) if (std::isdigit(static_cast<unsigned char>(c))) day += c;
        if (v.empty()) return "NULL";
        return day.size() != 8 ? std::string() : "{^" + day.substr(0, 4) + "-" + day.substr(4, 2) + "-" + day.substr(6) + "}";
    }
    case 'L':
        return v.empty() || v == "?" ? "NULL" : std::string("TtYy1.").find(v[0]) != std::string::npos && lower(v) != ".f." ? "TRUE" : "FALSE";
    default: break;
    }
    // No quote and no control character inside: no value can end its text early.
    std::string out = "\"";
    for (const unsigned char c : value)
        if (c == '"' || c == '\'' || c < 32) out += "\" + CHR(" + std::to_string(c) + ") + \"";
        else out += static_cast<char>(c);
    return out + "\"";
}

std::string call(const Function& f, const std::vector<std::string>& values) {
    std::string list;
    for (const auto& v : values) list += (list.empty() ? "" : ", ") + v;
    return "DOT 1.0\nREQUIRE \"" + f.program + "\"\n? \"" + kBegin + "\"\nLOCAL answer_of_" + f.name + " = " + f.name + "(" + list + ")\n"
           "IF answer_of_" + f.name + " IS NOT NULL\n? answer_of_" + f.name + "\nENDIF\n? \"" + kEnd + "\"\n";
}

Answer answer(const std::string& printed) {
    Answer a;
    static const std::regex kError(R"(DOT: (.*):(\d+): error (\w+): (.*))");
    std::string why;
    bool inside = false;
    std::istringstream in(printed);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::smatch m;
        if (const auto at = line.find(kBegin); at != std::string::npos) inside = true;
        else if (line.find(kEnd) != std::string::npos) { a.ok = true; break; }
        else if (const auto from = line.find("DOT: "); from != std::string::npos && std::regex_match(line.cbegin() + static_cast<std::ptrdiff_t>(from), line.cend(), m, kError))
            // THROW "..." is the program's own refusal, in its own words.
            why += std::string(m[4]) + (m[3] == "DOT_THROWN" ? "" : "\n(" + std::string(m[1]) + ", line " + std::string(m[2]) + ", " + std::string(m[3]) + ")") + "\n";
        else if (inside) a.text += line + "\n";
    }
    if (!a.ok) a.text = (why.empty() ? uidef::words::tr("The program did not answer.") + "\n" : why) + (a.text.empty() ? "" : "\n" + a.text);
    return a;
}

} // namespace uidef::dot
