// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: DESCRIBE FUNCTION (an expression function's arguments and result)
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

#pragma once

#include <string>

#include <nlohmann/json.hpp>

namespace cli::describefn {

// Fill `doc` with the describe_v1 document of one function, or return false
// with the reason. Three sources, none of them restated here: the catalog
// (FunctionDoc: summary, syntax, examples), the declared types
// (function_signature.hpp) and, for a name neither knows, the session's DEFFN
// functions. Reads no table.
bool describe_function(const std::string& name, nlohmann::ordered_json& doc, std::string& err);

void print_function_text(const nlohmann::ordered_json& doc);

} // namespace cli::describefn
