// @dottalk.file v1
// subsystem: cli
// layer: test
// owns: unit tests for ERROR_STATE() and ERROR_GEN() over xbase_error_context (AIF-219 M5)
// project: project.x64base.dotscript
// lane: AIF-219
// owner: member.derald
// status: supported

#include "cli/expr/fn_error.hpp"
#include "cli/expr/fn_string.hpp"
#include "xbase_error_context.hpp"

#include <cstdio>
#include <string>
#include <vector>

using namespace dottalk::expr;

namespace {

int failures = 0;

void check_eq(const char* label, const std::string& got, const std::string& want) {
    if (got != want) {
        std::printf("FAIL %s: got [%s], want [%s]\n", label, got.c_str(), want.c_str());
        ++failures;
    }
}

const BuiltinFnSpec* find_err_fn(const char* name) {
    const auto* specs = error_fn_specs();
    const std::size_t n = error_fn_specs_count();
    for (std::size_t i = 0; i < n; ++i) {
        if (std::string(specs[i].name) == name) return &specs[i];
    }
    return nullptr;
}

} // namespace

int main() {
    const auto* state_fn = find_err_fn("ERROR_STATE");
    const auto* gen_fn   = find_err_fn("ERROR_GEN");
    if (!state_fn || !gen_fn) {
        std::printf("FAIL missing ERROR_STATE or ERROR_GEN in error_fn_specs()\n");
        return 1;
    }

    // 1. Clean state
    xbase::error::clear_last_error();
    const std::uint64_t g0 = xbase::error::error_generation();
    check_eq("clean default",   state_fn->fn({}),            "OK");
    check_eq("clean severity",  state_fn->fn({"SEVERITY"}),  "OK");
    check_eq("clean ok",        state_fn->fn({"OK"}),        ".T.");
    check_eq("clean code",      state_fn->fn({"CODE"}),      "0x00000000");
    check_eq("clean hresult",   state_fn->fn({"HRESULT"}),   "0x00000000");
    check_eq("clean facility",  state_fn->fn({"FACILITY"}),  "");
    check_eq("clean number",    state_fn->fn({"NUMBER"}),    "0");
    check_eq("clean message",   state_fn->fn({"MESSAGE"}),   "OK");
    check_eq("clean gen",       gen_fn->fn({}),              std::to_string(g0));

    // 2. Recorded error (severity::error)
    xbase::error::set_last_error(xbase::error::e_invalid_argument());
    check_eq("err default",     state_fn->fn({}),            "ERROR");
    check_eq("err ok",          state_fn->fn({"ok"}),        ".F.");
    check_eq("err code",        state_fn->fn({" code "}),    "0xC0010002");
    check_eq("err facility",    state_fn->fn({"FACILITY"}),  "general");
    check_eq("err number",      state_fn->fn({"NUMBER"}),    "2");
    check_eq("err message",     state_fn->fn({"Message"}),   "Invalid argument");
    check_eq("err gen",         gen_fn->fn({}),              std::to_string(g0 + 1));

    // 3. Unknown part is read-only and does not mutate error state or generation
    check_eq("unknown part",    state_fn->fn({"BOGUS"}),     "");
    check_eq("after bogus err", state_fn->fn({}),            "ERROR");
    check_eq("after bogus gen", gen_fn->fn({}),              std::to_string(g0 + 1));

    // 4. Recorded warning (severity::warning) + STOP_ON_ERROR threshold interplay
    const std::uint64_t g_before_warn = xbase::error::error_generation();
    xbase::error::set_last_error(xbase::error::w_for_clause_ignored());
    check_eq("warn default",    state_fn->fn({}),            "WARNING");
    check_eq("warn ok",         state_fn->fn({"OK"}),        ".F.");
    check_eq("warn facility",   state_fn->fn({"FACILITY"}),  "cli");
    check_eq("warn number",     state_fn->fn({"NUMBER"}),    "9");
    check_eq("warn gen",        gen_fn->fn({}),              std::to_string(g0 + 2));

    xbase::error::set_errorstop(xbase::error::errorstop_level::off);
    check_eq("trip off on warn",     xbase::error::errorstop_tripped(g_before_warn) ? "1" : "0", "0");
    xbase::error::set_errorstop(xbase::error::errorstop_level::error);
    check_eq("trip error on warn",   xbase::error::errorstop_tripped(g_before_warn) ? "1" : "0", "0");
    xbase::error::set_errorstop(xbase::error::errorstop_level::warning);
    check_eq("trip warning on warn", xbase::error::errorstop_tripped(g_before_warn) ? "1" : "0", "1");
    xbase::error::set_errorstop(xbase::error::errorstop_level::off);

    // 5. clear_last_error resets ERROR_STATE() to OK but leaves ERROR_GEN() monotonic
    xbase::error::clear_last_error();
    check_eq("cleared default", state_fn->fn({}),            "OK");
    check_eq("cleared ok",      state_fn->fn({"OK"}),        ".T.");
    check_eq("cleared gen",     gen_fn->fn({}),              std::to_string(g0 + 2));

    if (failures > 0) {
        std::printf("dottalkpp_error_probe_test: FAIL (%d failure(s))\n", failures);
        return 1;
    }
    std::printf("dottalkpp_error_probe_test: PASS (25/25 checks)\n");
    return 0;
}
