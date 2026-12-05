// @dottalk.file v1
// subsystem: sqlsel
// layer: header
// owns: journal refusal to SQL diagnostic mapping
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: experimental
#pragma once
#include "cli/table_state.hpp"
#include "sqlsel/select_context.hpp"
#include <optional>

namespace sqlsel {
// WM-1: native refusal data, never parsed CLI output. The write execution seam
// will return this diagnostic when it is connected; SELECT remains unchanged.
inline std::optional<Diagnostic> journal_open_diagnostic(
    const dottalk::table::JournalOpenRefusal& refusal) {
    using Cause = dottalk::table::JournalOpenCause;
    if (refusal.cause == Cause::None) return std::nullopt;
    const bool contention = refusal.cause == Cause::SameProcessArea ||
                            refusal.cause == Cause::ForeignOwner;
    return Diagnostic{contention ? DiagnosticCode::LockConflict : DiagnosticCode::Internal,
                      refusal.reason};
}
} // namespace sqlsel
