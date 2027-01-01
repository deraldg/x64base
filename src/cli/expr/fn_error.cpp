// @dottalk.file v1
// subsystem: cli
// layer: expr
// owns: read-only error probe built-ins ERROR_STATE() and ERROR_GEN() (AIF-219 M5)
// project: project.x64base.dotscript
// lane: AIF-219
// owner: member.derald
// status: supported

#include "cli/expr/fn_error.hpp"
#include "cli/expr/fn_string.hpp"
#include "xbase_error_context.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string>
#include <vector>

namespace dottalk::expr {

std::string error_code_text(xbase::error::code c) {
    char buf[11] = {};
    std::snprintf(buf, sizeof(buf), "0x%08X", static_cast<unsigned int>(c.value));
    return std::string(buf);
}

namespace {

std::string trim_upper(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}


// ERROR_STATE([part])
// Read-only probe over the thread-local canonical last error (xbase_error_context.hpp).
// Never mutates tls_last_error or tls_error_generation.
static std::string err_state(const std::vector<std::string>& args) {
    const xbase::error::code c = xbase::error::get_last_error();
    const std::string part = args.empty() ? std::string("SEVERITY") : trim_upper(args[0]);

    if (part.empty() || part == "SEVERITY") {
        if (c.ok()) return "OK";
        switch (c.get_severity()) {
            case xbase::error::severity::warning: return "WARNING";
            case xbase::error::severity::error:   return "ERROR";
            case xbase::error::severity::success:
            default:                              return "OK";
        }
    }
    if (part == "OK") {
        return c.ok() ? ".T." : ".F.";
    }
    if (part == "CODE" || part == "HRESULT") {
        return error_code_text(c);
    }
    if (part == "FACILITY") {
        if (c.ok()) return "";
        return xbase::error::to_facility_string(c.get_facility());
    }
    if (part == "NUMBER") {
        if (c.ok()) return "0";
        return std::to_string(c.get_number());
    }
    if (part == "MESSAGE") {
        return xbase::error::to_string(c);
    }
    return "";
}

// ERROR_GEN()
// Read-only probe over the monotonic thread-local error generation counter.
// Increments on every set_last_error(); not reset by ERROR_CLEAR.
static std::string err_gen(const std::vector<std::string>& /*args*/) {
    return std::to_string(xbase::error::error_generation());
}

static const BuiltinFnSpec kErrorFns[] = {
    { "ERROR_STATE", 0, 1, &err_state },
    { "ERROR_GEN",   0, 0, &err_gen   },
};

static constexpr std::size_t kCount =
    sizeof(kErrorFns) / sizeof(kErrorFns[0]);

} // namespace

const BuiltinFnSpec* error_fn_specs() {
    return kErrorFns;
}

std::size_t error_fn_specs_count() {
    return kCount;
}

} // namespace dottalk::expr
