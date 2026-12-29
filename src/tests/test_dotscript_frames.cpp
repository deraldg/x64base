// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: unit checks of the DotScript call stack
// project: project.x64base.runtime
// lane: AIF-218
// owner: member.derald
// status: experimental

// Frame runtime checks (AIF-218, M2 slice 1): binding, scope, return, depth.
#include "cli/dotscript_frames.hpp"

#include <cstdio>
#include <memory>
#include <string>
#include <variant>
#include <vector>

using namespace dottalk::dotscript;
namespace arr = dottalk::array;

namespace {
int failures = 0;
void expect(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); ++failures; }
}
FunctionRef def(const char* name, std::vector<std::string> params = {}) {
    auto d = std::make_shared<FunctionDef>();
    d->name = name;
    d->params = std::move(params);
    return d;
}
Value get(const VarStore& v, const char* n) { Value out; v.get(n, out); return out; }
bool num(const Value& v, double d) { return std::holds_alternative<double>(v) && std::get<double>(v) == d; }
}

int main() {
    VarStore vars;
    CallStack st(vars);
    auto one = def("ONE", {"P"});

    expect(st.enter(one, {}, {}, 0) == EnterStatus::ParamCount && st.empty() && vars.depth() == 1, "arity refused before a frame");

    vars.assign("g", Value{1.0});
    expect(st.enter(one, {Value{5.0}}, {"a.dts", 7}, 2) == EnterStatus::Ok, "enter");
    expect(num(get(vars, "p"), 5.0), "parameter bound");
    expect(st.top().if_depth == 2 && st.top().call_site.line == 7, "frame keeps call site and IF depth");
    expect(st.declare_local("g") && std::holds_alternative<arr::NilValue>(get(vars, "g")), "local starts NIL and shadows");
    expect(!st.declare_local("G") && !st.declare_local("p"), "redeclare refused");
    vars.assign("g", Value{9.0});
    vars.assign("fresh", Value{3.0});
    expect(!vars.in_current_scope("fresh"), "undeclared assignment is global");

    expect(st.enter(def("TWO"), {}, {}, 2) == EnterStatus::Ok, "enter inner");
    expect(num(get(vars, "g"), 9.0), "callee sees caller local");
    vars.assign("p", Value{6.0});
    st.leave();
    expect(num(get(vars, "p"), 6.0), "assignment reaches nearest binding");
    st.set_return(Value{std::string("r")});
    Frame done = st.leave();
    expect(done.returned && std::get<std::string>(done.result) == "r", "return value");
    expect(num(get(vars, "g"), 1.0) && num(get(vars, "fresh"), 3.0) && !vars.exists("p"), "outer state after leave");

    auto a = arr::create_sized(2);
    vars.assign("a", Value{a});
    st.enter(one, {get(vars, "a")}, {}, 0);
    arr::ArrayError e{};
    arr::set(std::get<arr::ArrayRef>(get(vars, "p")), 1, Value{4.0}, e);
    vars.assign("p", Value{arr::create_empty()});
    st.leave();
    Value el;
    arr::get(std::get<arr::ArrayRef>(get(vars, "a")), 1, el, e);
    expect(num(el, 4.0) && arr::same_object(std::get<arr::ArrayRef>(get(vars, "a")), a), "array shared, rebinding local");

    auto r = def("R");
    bool all = true;
    for (std::size_t i = 0; i < kDotScriptMaxCallDepth; ++i) all = all && st.enter(r, {}, {}, 0) == EnterStatus::Ok;
    expect(all && st.depth() == 1000, "1000 frames allowed");
    expect(st.enter(r, {}, {}, 0) == EnterStatus::Depth && st.depth() == 1000 && vars.depth() == 1001, "1001st refused");
    while (!st.empty()) st.leave();
    expect(vars.depth() == 1, "unwound");

    if (failures) std::printf("%d failed\n", failures);
    else std::printf("all frame checks held\n");
    return failures ? 1 : 0;
}
