// @dottalk.file v1
// subsystem: sqlsel
// layer: header
// owns: materialized typed SELECT result shared by CLI and future bindings
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_ODBC_SPIKE_CONTRACT_V1
#pragma once
#include "sqlsel/tuple_types.hpp"

namespace sqlsel {
// Extracted unchanged from the statement coordinator. Values remain native
// strings with column types and independent cell kinds; never rendered text.
// ok is execution success, unlike the CLI's bool meaning "statement handled".
// This carrier alone provides neither diagnostics nor a session-safe executor.
struct QueryResult {
    bool ok = false;
    dottalk::TupleColumns columns;   // M-g: one shared immutable header; rows share it (copy-on-write)
    std::vector<dottalk::TupleRow> rows;
};
} // namespace sqlsel
