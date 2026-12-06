// @dottalk.file v1
// subsystem: sqlsel
// layer: header
// owns: structured result of one DML or transaction-control statement
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_ODBC_SPIKE_CONTRACT_V1
#pragma once
#include "sqlsel/select_context.hpp"
#include <cstdint>
#include <vector>

namespace sqlsel {

// WM-2 (scoping doc s12, hand-off s2.3). What INSERT, UPDATE, DELETE, BEGIN,
// COMMIT and ROLLBACK report, as data instead of only as printed lines.
//
// NotAStatement: the text is not DML or transaction control; nothing ran and
// the caller decides what to try next (the CLI tries SELECT).
// RowCount: INSERT/UPDATE/DELETE succeeded; `affected` is exact (staged rows
// inside an explicit transaction, committed rows for an autocommit).
// TransactionControl: BEGIN/COMMIT/ROLLBACK succeeded.
// Refused: at least one Error diagnostic; `affected` is 0.
enum class StatementKind { NotAStatement, RowCount, TransactionControl, Refused };

struct StatementResult {
    StatementKind kind = StatementKind::NotAStatement;
    std::uint64_t affected = 0;
    // In the order they were produced. Every printed SQLSEL line is here with
    // its category; categories come from the source, never from parsing text.
    std::vector<Diagnostic> diagnostics;
    bool has_error() const noexcept {
        for (const auto& d : diagnostics) if (d.is_error()) return true;
        return false;
    }
};

} // namespace sqlsel
