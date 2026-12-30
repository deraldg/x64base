// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: unit checks of DotScript indexed assignment in the array core
// project: project.x64base.runtime
// lane: AIF-038
// owner: member.derald
// status: experimental

// Indexed assignment checks (AIF-038, arrays spec sec. 8, 9, 11, 13, 35, 36).
#include "xexpr/array_value.hpp"
#include "xexpr/var_store.hpp"

#include <cstdio>
#include <limits>
#include <string>
#include <variant>
#include <vector>

using namespace dottalk::array;

namespace {
int failures = 0;
int checks = 0;
void expect(bool ok, const char* what) {
    ++checks;
    if (!ok) { std::printf("FAIL %s\n", what); ++failures; }
}
Value n(double d) { return Value{d}; }
Value at(const ArrayRef& a, long long i) { Value v; ArrayError e; get(a, i, v, e); return v; }
bool is(const Value& v, double d) { return std::holds_alternative<double>(v) && std::get<double>(v) == d; }
ArrayError refused(const Value& root, std::vector<Value> idx) {
    ElementLValue el; ResolveFailure why;
    return resolve_element(root, idx, el, why) ? ArrayError::None : why.err;
}
bool put(const Value& root, std::vector<Value> idx, Value v, ArrayError& e) {
    ElementLValue el; ResolveFailure why;
    if (!resolve_element(root, idx, el, why)) { e = why.err; return false; }
    LValue& slot = el;
    return slot.write(std::move(v), e);
}
bool bare(const std::string& line) { std::string rest; return bare_indexed_assignment(line, rest); }
}

int main() {
    ArrayError e = ArrayError::None;
    ArrayRef a = create_sized(3);
    Value root{a};
    expect(put(root, {n(1)}, n(10), e) && put(root, {n(3)}, n(30), e), "first and last");
    expect(is(at(a, 1), 10) && is(at(a, 3), 30) && std::holds_alternative<NilValue>(at(a, 2)), "only those changed");
    expect(a->mutation_sequence == 2 && a->structure_sequence == 0, "mutation counted, structure not");

    expect(refused(root, {n(0)}) == ArrayError::IndexRange, "zero");
    expect(refused(root, {n(-1)}) == ArrayError::IndexRange, "negative");
    expect(refused(root, {n(4)}) == ArrayError::IndexRange, "past the end");
    expect(refused(root, {n(1e300)}) == ArrayError::IndexRange, "huge");
    expect(refused(root, {n(2.5)}) == ArrayError::IndexType, "fraction");
    expect(refused(root, {n(std::numeric_limits<double>::quiet_NaN())}) == ArrayError::IndexType, "nan");
    expect(refused(root, {n(std::numeric_limits<double>::infinity())}) == ArrayError::IndexType, "infinity");
    expect(refused(root, {Value{std::string("2")}}) == ArrayError::IndexType, "text");
    expect(refused(root, {Value{true}}) == ArrayError::IndexType, "logical");
    expect(refused(root, {Value{}}) == ArrayError::IndexType, "nil");
    expect(refused(root, {root}) == ArrayError::IndexType, "array as index");
    expect(refused(n(5), {n(1)}) == ArrayError::NotArray, "scalar target");
    expect(refused(root, {n(1), n(1)}) == ArrayError::Intermediate, "scalar intermediate");
    expect(length(a) == 3 && a->mutation_sequence == 2, "refusals change nothing");

    ArrayRef g = create_nested({2, 3}, e);
    expect(put(Value{g}, {n(2), n(3)}, n(7), e), "nested write");
    expect(is(at(std::get<ArrayRef>(at(g, 2)), 3), 7), "nested read back");
    expect(std::holds_alternative<NilValue>(at(std::get<ArrayRef>(at(g, 1)), 3)), "other row kept");
    ElementLValue el; ResolveFailure why;
    expect(!resolve_element(Value{g}, {n(1), n(4)}, el, why) && why.level == 1 && why.length == 3, "failure level");

    expect(!put(root, {n(2)}, root, e) && e == ArrayError::Cycle, "direct cycle");
    ArrayRef w = create_sized(1);
    expect(put(Value{w}, {n(1)}, root, e), "store by reference");
    expect(!put(root, {n(2)}, Value{w}, e) && e == ArrayError::Cycle, "indirect cycle");
    expect(a->mutation_sequence == 2 && std::holds_alternative<NilValue>(at(a, 2)), "cycle refused before mutation");

    dottalk::dotscript::VarStore vars;
    vars.assign("A", root);
    vars.push_scope();
    Value arg; vars.get("A", arg); vars.assign("P", arg);
    Value p; vars.get("P", p);
    expect(put(p, {n(2)}, n(20), e), "write through a local");
    vars.assign("P", Value{create_empty()});
    vars.pop_scope();
    Value back; vars.get("A", back);
    expect(same_object(std::get<ArrayRef>(back), a) && is(at(a, 2), 20), "shared write seen, rebinding local");

    Value seen;
    expect(resolve_element(root, {n(2)}, el, why) && el.read(seen, e) && is(seen, 20), "lvalue read");
    std::string rest, name, expr;
    std::vector<std::string> idx;
    expect(bare_indexed_assignment("  $a[1] = 5 ", rest) && rest == "a[1] = 5", "bare form");
    expect(bare_indexed_assignment("$_m[1][2, F(3, 4)]=x", rest) && split_indexed_assignment(rest, name, idx, expr) &&
           name == "_m" && idx == std::vector<std::string>{"1", "2", "F(3, 4)"} && expr == "x", "bare nested split");
    expect(bare("$a [']'] = 5"), "space before bracket, bracket in quotes");
    expect(!bare("$a = 5") && !bare("$a=5") && !bare("$a = {1}[1]"), "no bare plain assignment");
    expect(!bare("$a[1]") && !bare("$a[1] == 5") && !bare("$a[1] + 1 = 5") && !bare("$a[1] < 5"), "not an assignment");
    expect(!bare("$a[] = 5") && !bare("$a[1 = 5") && !bare("$a[1,] = 5") && !bare("$a[1] ="), "malformed");
    expect(!bare("a[1] = 5") && !bare("$$a[1] = 5") && !bare("$ a[1] = 5") && !bare("$1[1] = 5") && !bare("$") &&
           !bare("? $a[1] = 5") && !bare("VAR a[1] = 5"), "other lines");

    std::printf("%d of %d checks held\n", checks - failures, checks);
    return failures ? 1 : 0;
}
