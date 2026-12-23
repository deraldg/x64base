// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: DESCRIBE COMMAND (the forms a command accepts, from its usage contract)
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

#pragma once

#include <string>

#include <nlohmann/json.hpp>

namespace cli::describecmd {

// Fill `doc` with the describe_v1 document of one command, or return false with
// the reason. The source is the usage contract in the HELP store, so a new verb
// shows after the next CMDHELP BUILD. Runs nothing and reads no table.
// `store_built`, when asked for, gets the date the HELP store was built.
bool describe_command(const std::string& name, nlohmann::ordered_json& doc, std::string& err,
                      std::string* store_built = nullptr);

void print_command_text(const nlohmann::ordered_json& doc);

} // namespace cli::describecmd
