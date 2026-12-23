// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: reading one command's usage contract back out of the HELP store
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

#pragma once

#include <string>
#include <vector>

namespace cmdhelp {

struct ContractRow {
    std::string role;   // USAGE_CONTRACT, USAGE_CONTRACT_NOTE, ... (HELP_LINE.NAME)
    std::string text;
};

struct Contract {
    std::string catalog;
    std::string command;
    std::string store_built;         // YYYY-MM-DD, from the store's table header
    std::vector<ContractRow> rows;   // in contract order
};

// The usage contract CMDHELP BUILD stored for one command, found by its exact
// name or a declared alias. Reads HELP_LINE in the HELP path, as HELP does.
// False with the reason when the store or the command is not there.
bool read_contract(const std::string& asked, Contract& out, std::string& err);

} // namespace cmdhelp
