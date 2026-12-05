// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: the keys a new row is given (declared PRIMARY / registered unique, SID)
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: supported

#pragma once

#include <string>
#include <utility>
#include <vector>

namespace xbase { class DbArea; }

namespace dottalk::rowkeys {

// The keys the file mints for the new, blank row `A` is on, as (field,
// value) pairs: each declared PRIMARY or registered unique field that is
// blank, and a blank SID, each the column's highest value plus one. Planned
// and not set; the buffer is re-read before return. `trace` prints the
// [APPEND TRACE] lines APPEND has always printed.
std::vector<std::pair<int, std::string>> plan_new_row_keys(xbase::DbArea& A, bool trace);

} // namespace dottalk::rowkeys
