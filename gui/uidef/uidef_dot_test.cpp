// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: proof that dot.run finds a function of an app's Dot program, calls it with the row's values, and shows its answer
// project: project.x64base.gui
// lane: AIF-224
// owner: member.derald
// status: experimental

// gui/uidef/uidef_dot_test.cpp -- uidef_dot_rules.cpp, and the text it writes given
// to the real engine:  uidef_dot_test <dottalkpp>. Draws nothing.
#include "uidef_dot.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace {

namespace fs = std::filesystem;
namespace dot = uidef::dot;

int g_fail = 0;
void check(bool ok, const std::string& what, const std::string& got = {}) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) { ++g_fail; if (!got.empty()) std::printf("     %s\n", got.c_str()); }
}
void write(const fs::path& p, const std::string& s) { std::ofstream(p, std::ios::binary) << s; }

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) { std::printf("usage: uidef_dot_test <dottalkpp>\n"); return 2; }
    const fs::path engine = fs::absolute(argv[1]);
    const fs::path home = fs::absolute(fs::temp_directory_path() / ("uidef_dot_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())));
    fs::create_directories(home / "app one" / "dot");
    fs::create_directories(home / "data");
    const std::string app = (home / "app one").string();
    write(home / "app one" / "dot" / "orders.prg",
          "DOT 1.0\n&& what the buttons do\n"
          "FUNCTION Greet(name, day, amount, paid, note)\n"
          "? \"Hello \" + name\n? DTOS(day), amount + 1, paid, note IS NULL\nRETURN amount\nENDFUNC\n"
          "function quiet( )\nLOCAL x = 1\nENDFUNC\n"
          "FUNCTION no_credit(name)\n? \"looking\"\nTHROW name + \" has no credit.\"\nENDFUNC\n"
          "FUNCTION broken()\nRETURN 1 / 0\nENDFUNC\n");
    write(home / "app one" / "dot" / "old.prg", "? \"DotScript\"\n");

    // ---- the target
    const auto greet = dot::find(app, "orders.greet");
    check(greet.error.empty() && greet.name == "Greet" && greet.fields == std::vector<std::string>{"name", "day", "amount", "paid", "note"},
          "a function is found in any case, with its parameters", greet.error);
    const auto quiet = dot::find(app, "orders.quiet");
    check(quiet.error.empty() && quiet.fields.empty(), "and one without parameters", quiet.error);
    for (const auto& [target, why] : {std::pair<std::string, std::string>{"orders", "a Dot program and a function"}, {"", "a Dot program and a function"},
                                      {"../orders.quiet", "a Dot program and a function"}, {"a/b.quiet", "a Dot program and a function"}, {"orders.quiet()", "a Dot program and a function"},
                                      {"bills.quiet", "there is no Dot program"}, {"orders.pay", "has no function pay"}, {"old.pay", "its first line must be DOT 1.0"}}) {
        const auto f = dot::find(app, target);
        check(f.error.find(why) != std::string::npos, "refused: \"" + target + "\"", f.error);
    }

    // ---- a field as Dot writes it
    check(dot::literal('N', " -12.50 ") == "-12.50" && dot::literal('N', "1e3") == "VAL(\"1e3\")" && dot::literal('N', "") == "NULL" && dot::literal('N', "1); QUIT").empty(), "numbers");
    check(dot::literal('D', "20270131") == "{^2027-01-31}" && dot::literal('D', "2027-01-31") == "{^2027-01-31}" && dot::literal('D', "").compare("NULL") == 0 && dot::literal('D', "soon").empty(), "days");
    check(dot::literal('L', "T") == "TRUE" && dot::literal('L', ".T.") == "TRUE" && dot::literal('L', ".F.") == "FALSE" && dot::literal('L', "F") == "FALSE" && dot::literal('L', "") == "NULL", "yes and no");
    check(dot::literal('C', "a\"b\n") == "\"a\" + CHR(34) + \"b\" + CHR(10) + \"\"", "text cannot end its own quotes", dot::literal('C', "a\"b\n"));

    // ---- the real engine
    const auto run = [&](const dot::Function& f, const std::vector<std::string>& values) {
        const fs::path program = home / "data" / "run.prg", script = home / "data" / "run.dts", out = home / "data" / "run.txt";
        std::error_code ec;
        fs::remove(out, ec);
        write(program, dot::call(f, values));
        write(script, "DO \"" + program.generic_string() + "\" OUT \"" + out.generic_string() + "\"\n");
        fs::current_path(home / "data");
        std::string line = "\"" + engine.string() + "\" --script \"" + script.string() + "\" > engine.log 2>&1";
#ifdef _WIN32
        line = "\"" + line + "\"";   // cmd takes one pair away
#endif
        (void)!std::system(line.c_str());
        std::ifstream in(out, std::ios::binary);
        std::stringstream s;
        s << in.rdbuf();
        return dot::answer(s.str());
    };
    const auto said = run(greet, {dot::literal('C', "O'Neil \"Bo\" && Co"), dot::literal('D', "20270131"), dot::literal('N', "2.5"), dot::literal('L', "T"), dot::literal('C', "")});
    if (said.text.find("DOT_NOT_AVAILABLE") != std::string::npos || said.text.find("does not include Dot") != std::string::npos) {
        check(!said.ok, "this build has no Dot, and the answer says so");
    } else {
        check(said.ok && said.text == "Hello O'Neil \"Bo\" && Co\n20270131 3.5 .T. .F.\n2.5\n", "what it prints and what it returns", said.text);
        const auto nothing = run(quiet, {});
        check(nothing.ok && nothing.text.empty(), "a function that says nothing", nothing.text);
        const auto refused = run(dot::find(app, "orders.no_credit"), {dot::literal('C', "Ann")});
        check(!refused.ok && refused.text == "Ann has no credit.\n\nlooking\n", "THROW is the program's own refusal, in its own words", refused.text);
        const auto broken = run(dot::find(app, "orders.broken"), {});
        check(!broken.ok && broken.text.find("(orders.prg, line 16, DOT_DIVIDE_ZERO)") != std::string::npos, "an error names its line", broken.text);
    }
    check(!dot::answer("").ok && dot::answer("").text.find("did not answer") != std::string::npos, "no answer is said");

    fs::current_path(fs::temp_directory_path());
    std::error_code ec;
    fs::remove_all(home, ec);
    std::printf("%s\n", g_fail ? "uidef_dot_test: FAIL" : "uidef_dot_test: PASS");
    return g_fail ? 1 : 0;
}
