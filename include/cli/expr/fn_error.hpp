// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: expression-visible error probe built-in functions (AIF-219 M5)
// project: project.x64base.dotscript
// lane: AIF-219
// owner: member.derald
// status: supported

#pragma once

#include <cstddef>

namespace dottalk::expr {

struct BuiltinFnSpec;

const BuiltinFnSpec* error_fn_specs();
std::size_t error_fn_specs_count();

} // namespace dottalk::expr
