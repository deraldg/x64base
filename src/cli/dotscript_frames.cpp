// @dottalk.file v1
// subsystem: cli
// layer: core
// owns: the DotScript call stack: frames, parameter binding, RETURN value and the depth cap
// project: project.x64base.runtime
// lane: AIF-218
// owner: member.derald
// status: experimental

// src/cli/dotscript_frames.cpp -- see include/cli/dotscript_frames.hpp.

#include "cli/dotscript_frames.hpp"

#include <utility>

namespace dottalk::dotscript {

const char* origin_name(FunctionOrigin origin) {
    switch (origin) {
        case FunctionOrigin::Function: return "FUNCTION";
        case FunctionOrigin::DefFn:    return "DEFFN";
        case FunctionOrigin::DefCmd:   return "DEFCMD";
    }
    return "FUNCTION";
}

EnterStatus CallStack::check(const FunctionDef& function, std::size_t argc) const {
    if (argc != function.params.size()) return EnterStatus::ParamCount;
    if (frames_.size() + outside >= kDotScriptMaxCallDepth) return EnterStatus::Depth;
    return EnterStatus::Ok;
}

EnterStatus CallStack::enter(FunctionRef function, std::vector<Value> args,
                             SourceSite call_site, std::size_t if_depth) {
    const EnterStatus status = check(*function, args.size());
    if (status != EnterStatus::Ok) return status;

    Frame frame;
    frame.function = std::move(function);
    frame.call_site = std::move(call_site);
    frame.if_depth = if_depth;
    frames_.push_back(std::move(frame));
    vars_.push_scope();
    const auto& params = frames_.back().function->params;
    for (std::size_t i = 0; i < params.size(); ++i)
        vars_.declare(params[i], VarScope::Local, std::move(args[i]));
    return EnterStatus::Ok;
}

Frame CallStack::leave() {
    Frame frame = std::move(frames_.back());
    frames_.pop_back();
    vars_.pop_scope();
    return frame;
}

bool CallStack::declare_local(const std::string& name) {
    if (frames_.empty() || vars_.in_current_scope(name)) return false;
    vars_.declare(name, VarScope::Local, Value{});
    return true;
}

void CallStack::set_return(Value v) {
    Frame& frame = frames_.back();
    frame.result = std::move(v);
    frame.returned = true;
}

std::size_t CallStack::active_count(const std::string& name) const {
    std::size_t n = 0;
    for (const Frame& f : frames_)
        if (f.function->name == name) ++n;
    return n;
}

} // namespace dottalk::dotscript
