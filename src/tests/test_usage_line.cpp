// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: the usage-line reader's rules (cli/usage_line.hpp)
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

// The house rule under test (DQ-0069, choice P-h): a usage line either reads
// completely or is refused with a reason. No line is half read.
#include <cstdio>
#include <string>
#include <vector>

#include "cli/usage_line.hpp"

using namespace cli::usageline;

namespace {
int failures = 0, checks = 0;

std::string show(const std::vector<Part>& parts, const Form& f)
{
    std::string out;
    for (const auto& p : parts) {
        if (!out.empty()) out += " ";
        if (p.kind == Part::Kind::Word) { out += p.word; continue; }
        if (p.kind == Part::Kind::Optional) {
            out += "[" + show(p.parts, f) + "]" + (p.repeats ? "..." : "");
            continue;
        }
        const Argument& a = f.arguments[p.argument];
        out += "{" + a.name;
        for (const auto& c : a.choices) out += " =" + c;
        out += std::string(a.required ? "" : " optional") + (a.repeats ? " repeats" : "") + "}";
    }
    return out;
}

void check(const std::string& line, const std::string& want, const std::vector<std::string>& names = {"CMD"})
{
    ++checks;
    const Form f = read_usage_line(line, names);
    const std::string got = f.readable ? show(f.parts, f) : "no: " + f.why;
    if (got == want && (f.readable || (f.parts.empty() && f.arguments.empty()))) return;
    ++failures;
    std::printf("FAIL %s\n  want %s\n  got  %s\n", line.c_str(), want.c_str(), got.c_str());
}
} // namespace

int main()
{
    // Read.
    check("CMD", "CMD");
    check("CMD ADD N <len> <dec> <raw>", "CMD ADD N {len} {dec} {raw}");
    check("CMD ADD <C|D|L> <len>", "CMD ADD {C|D|L =C =D =L} {len}");
    check("CMD PUSH <field|#>", "CMD PUSH {field|#}");
    check("CMD EXPORT CSV|TSV [<path>]", "CMD EXPORT {CSV|TSV =CSV =TSV} [{path optional}]");
    check("CMD [ON | OFF]", "CMD [{ON|OFF =ON =OFF optional}]");
    check("CMD [DELIM TAB|COMMA]", "CMD [DELIM {TAB|COMMA =TAB =COMMA optional}]");
    check("CMD SEED CSV|JSON <file>", "CMD SEED {CSV|JSON =CSV =JSON} {file}");
    check("CMD ALL [FILTER <mask> [DEEP]]", "CMD ALL [FILTER {mask optional} [DEEP]]");
    check("CMD <file>...", "CMD {file repeats}");
    check("CMD <file> ...", "CMD {file repeats}");
    check("CMD <raw...>", "CMD {raw repeats}");
    check("CMD [<key> <value>]...", "CMD [{key optional} {value optional}]...");
    check("SETORDER TO <tag>", "SETORDER TO {tag}", {"SET ORDER"});
    check("SET ORDER TO <tag>", "SET ORDER TO {tag}", {"SET ORDER"});
    check("TT LIST", "TT LIST", {"CMD", "TT"});

    // Refused, each with its reason.
    check("CMD <len", "no: a '<' is not closed");
    check("CMD [<len>", "no: a '[' is not closed");
    check("CMD <len>]", "no: a ']' has no '['");
    check("CMD []", "no: a '[ ]' is empty");
    check("CMD < >", "no: a '< >' has no name");
    check("CMD <cols>x<rows>", "no: two parts are joined with no space between them");
    check("CMD SELECT ...", "no: '...' follows a fixed word, so what comes next is not said");
    check("CMD ON | OFF", "no: '|' stands between more than single words");
    check("CMD AS JSON|AS TEXT", "no: '|' stands between more than single words");
    check("CMD [AS JSON|AS TEXT]", "no: something follows a '|' choice inside '[ ]', so what it splits is not clear");
    check("CMD [ALL|NEXT <n>]", "no: something follows a '|' choice inside '[ ]', so what it splits is not clear");
    check("CMD [ALL|<n>]", "no: '|' mixes a fixed word with something else");
    check("CMD <n>|ALL", "no: '|' stands between more than single words");
    check("CMD with no arguments is a report", "no: 'with' is not a command word");
    check("CMD \"<path>\"", "no: '\"' is not a command word");
    check("OTHER LIST", "no: it does not start with the command's name");
    check("<alias> CMD", "no: it does not start with the command's name");
    check("", "no: it does not start with the command's name");

    std::printf("usage lines: %d checks, %d failure(s)\n", checks, failures);
    return failures ? 1 : 0;
}
