// @dottalk.file v1
// subsystem: cli
// layer: test
// owns: what DESCRIBE EXPR says about an expression agrees with its answers
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

// Three arms (AIF-201 phase D4, DQ-0012):
//   1. STATED    the described type, width, decimals and NULL-ness are exact.
//   2. MEASURED  the same expression is evaluated on rows that hold the widest
//                and the blankest values its fields allow; every answer must
//                have the described type's shape and fit the described width.
//   3. REFUSED   an expression that cannot run says why.
#include "cli/expr/api.hpp"
#include "cli/expr/expression_type.hpp"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

using namespace dottalk::expr;

namespace {
int failures = 0, answers = 0;
void fail(const std::string& what) { std::printf("FAIL %s\n", what.c_str()); ++failures; }

const std::map<std::string, ExprField> kFields = {
    {"NAME", {'C', 10, 0, false}}, {"PRICE", {'N', 8, 2, false}}, {"RATE", {'N', 3, 2, false}},
    {"QTY", {'N', 5, 0, false}},   {"GPA", {'N', 4, 2, true}},    {"BORN", {'D', 8, 0, false}},
    {"STAMP", {'T', 18, 0, false}}, {"OK", {'L', 1, 0, false}},    {"NOTE", {'M', 10, 0, false}},
};
using Row = std::map<std::string, std::string>;
const std::vector<Row> kRows = {
    {{"NAME", "Ada Byron "}, {"PRICE", "99999.99"}, {"RATE", ".99"}, {"QTY", "99999"}, {"GPA", "9.99"},
     {"BORN", "20001231"}, {"STAMP", "20261222183000.123"}, {"OK", "T"}, {"NOTE", "a long note, longer than ten"}},
    {{"NAME", "          "}, {"PRICE", "-9999.99"}, {"RATE", "-.9"}, {"QTY", "-9999"}, {"GPA", "-.99"},
     {"BORN", "19000101"}, {"STAMP", "19000101000000"}, {"OK", "F"}, {"NOTE", ""}},
    {{"NAME", "x         "}, {"PRICE", "0.01"}, {"RATE", "0"}, {"QTY", "1"}, {"GPA", "0"},
     {"BORN", "20240229"}, {"STAMP", "20240229235959"}, {"OK", "T"}, {"NOTE", "n"}},
};

std::string up(std::string s)
{
    for (char& c : s) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
    return s;
}

std::optional<ExprField> field_of(const std::string& n)
{
    const auto f = kFields.find(up(n));
    return f == kFields.end() ? std::nullopt : std::optional<ExprField>(f->second);
}

RecordView view_of(const Row& row)
{
    RecordView rv;
    rv.get_field_str = [&row](std::string_view n) { return row.at(up(std::string(n))); };
    rv.get_field_num = [&row](std::string_view n) -> std::optional<double> {
        const std::string& s = row.at(up(std::string(n)));
        char* end = nullptr;
        const double d = std::strtod(s.c_str(), &end);
        return end == s.c_str() ? std::nullopt : std::optional<double>(d);
    };
    rv.get_field_type = [](std::string_view n) -> std::optional<char> {
        const auto f = field_of(std::string(n));
        return f ? std::optional<char>(f->type) : std::nullopt;
    };
    return rv;
}

bool digits(const std::string& s) { return !s.empty() && s.find_first_not_of("0123456789") == std::string::npos; }

void check_answers(const std::string& text, const Expr* e, const ExprType& t)
{
    for (const Row& row : kRows) {
        const RecordView rv = view_of(row);
        std::string got;
        try {
            const auto* a = dynamic_cast<const Arith*>(e);
            if (a && t.type == 'N') {
                char buf[40];
                // As the description says to show it: at its decimals, when it has them.
                if (t.decimals) std::snprintf(buf, sizeof buf, "%.*f", *t.decimals, a->evalNumber(rv));
                else            std::snprintf(buf, sizeof buf, "%.15g", a->evalNumber(rv));
                got = buf;
            } else {
                got = e->evalString(rv);
            }
        } catch (const std::exception& ex) {
            fail(text + " did not run: " + ex.what());
            continue;
        }
        ++answers;
        bool shape = true;
        if (t.type == 'N') { char* end = nullptr; std::strtod(got.c_str(), &end); shape = !got.empty() && *end == '\0'; }
        if (t.type == 'D') shape = got.size() == 8 && digits(got);
        if (t.type == 'T') shape = got.size() >= 14 && digits(got.substr(0, 14));
        if (t.type == 'L') shape = got == ".T." || got == ".F.";
        if (!shape) fail(text + " = [" + got + "] is not a " + std::string(1, t.type));
        // LitNumber and Cmp print through evalString; a number literal prints six decimals there.
        if (t.width && !dynamic_cast<const LitNumber*>(e) && static_cast<int>(got.size()) > *t.width)
            fail(text + " = [" + got + "] is wider than the described " + std::to_string(*t.width));
    }
}

struct Case { const char* text; char type; int width; int decimals; bool nullable; bool run; };   // -1: not stated
struct Refusal { const char* text; const char* why; };
} // namespace

int main()
{
    const std::vector<Case> cases = {
        {"NAME + '!'", 'C', 11, -1, false, true},
        {"NAME - '!'", 'C', 11, -1, false, true},
        {"UPPER(LEFT(NAME, 3))", 'C', 3, -1, false, true},
        {"PADL(NAME, 15)", 'C', 15, -1, false, true},
        {"'ok: ' + OK", 'C', 7, -1, false, true},
        {"NOTE + '!'", 'C', -1, -1, false, true},
        {"PRICE + QTY", 'N', 9, 2, false, true},
        {"PRICE - QTY", 'N', 10, 2, false, true},
        {"PRICE * RATE", 'N', 12, 4, false, true},
        {"PRICE * QTY", 'N', 13, 2, false, true},
        {"RATE + RATE", 'N', 6, 2, false, true},
        {"RATE - RATE", 'N', 7, 2, false, true},
        {"PRICE / 3", 'N', 22, -1, false, true},
        {"PRICE * PRICE * PRICE * PRICE", 'N', 22, -1, false, true},
        {"GPA * 2", 'N', 6, 2, true, true},
        {"1 + 2", 'N', 1, 0, false, true},
        {"ABS(PRICE)", 'N', 8, -1, false, true},
        {"LEN(NAME)", 'N', 10, -1, false, true},
        {"YEAR(BORN)", 'N', 4, -1, false, true},
        {"BORN + 30", 'D', 8, -1, false, true},
        {"BORN - CTOD('19991231')", 'N', 8, -1, false, true},
        {"BORN + INTERVAL 1 MONTH", 'D', 8, -1, false, true},
        {"STAMP - INTERVAL 1 HOUR", 'T', 18, -1, false, true},
        {"PRICE > 3 AND NAME = 'A'", 'L', 3, -1, false, true},
        {"GPA > 3", 'L', 3, -1, true, true},
        {"GPA IS NULL", 'L', 3, -1, false, true},
        {"QTY IN (1, 2, GPA)", 'L', 3, -1, true, true},
        {"NAME LIKE 'A%'", 'L', 3, -1, false, true},
        {"NOT (QTY BETWEEN 1 AND 5)", 'L', 3, -1, false, true},
        {"CASE WHEN QTY > 3 THEN 'good' ELSE 'the other' END", 'C', 9, -1, false, true},
        {"CASE WHEN QTY > 3 THEN NAME END", 'C', 10, -1, true, false},
        {"COALESCE(GPA, QTY)", 'N', 5, 2, false, true},
        {"NOW()", 'T', 14, -1, false, false},
    };
    for (const auto& c : cases) {
        const auto compiled = dottalk::expr::compile_where(c.text);
        if (!compiled) { fail(std::string(c.text) + " did not compile: " + compiled.error); continue; }
        ExprType t;
        std::string err;
        if (!describe_expression(compiled.program.get(), field_of, t, err)) { fail(std::string(c.text) + ": " + err); continue; }
        const int w = t.width.value_or(-1), d = t.decimals.value_or(-1);
        if (t.type != c.type || w != c.width || d != c.decimals || t.nullable != c.nullable)
            fail(std::string(c.text) + " described as " + std::string(1, t.type ? t.type : '?') + " width " + std::to_string(w) +
                 " decimals " + std::to_string(d) + (t.nullable ? " null possible" : " not null"));
        if (c.run) check_answers(c.text, compiled.program.get(), t);
    }

    const std::vector<Refusal> refusals = {
        {"NAME + 5", "operator/operand type mismatch"},
        {"PRICE - NAME", "operator/operand type mismatch"},
        {"NOSUCH + 1", "no field named 'NOSUCH'"},
        {"UPPER(NOSUCH)", "no field named 'NOSUCH'"},
        {"FROB(NAME)", "no function named 'FROB'"},
        {"ATC('a', NAME)", "documented but no expression can run it"},
        {"LEFT(NAME)", "takes 2 argument(s), not 1"},
        {"BORN * 2", "only + and - apply to a date"},
        {"BORN + BORN", "two dates cannot be added"},
    };
    for (const auto& r : refusals) {
        const auto compiled = dottalk::expr::compile_where(r.text);
        if (!compiled) { fail(std::string(r.text) + " did not compile: " + compiled.error); continue; }
        ExprType t;
        std::string err;
        if (describe_expression(compiled.program.get(), field_of, t, err)) fail(std::string(r.text) + " was not refused");
        else if (err.find(r.why) == std::string::npos) fail(std::string(r.text) + " refused as: " + err);
    }

    ExprType t;
    std::string err;
    const auto clock = dottalk::expr::compile_where("BORN + DAY(DATE()) + QTY + QTY");
    if (!clock || !describe_expression(clock.program.get(), field_of, t, err)) fail("clock expression: " + err);
    else if (t.deterministic || t.fields != std::vector<std::string>{"BORN", "QTY"})
        fail("BORN + DAY(DATE()) + QTY + QTY: not marked as changing, or its fields are not BORN, QTY");

    std::printf("expression types: %zu described, %d answers checked, %zu refused, %d failure(s)\n",
                cases.size(), answers, refusals.size(), failures);
    return failures ? 1 : 0;
}
