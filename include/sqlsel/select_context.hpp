// @dottalk.file v1
// subsystem: sqlsel
// layer: header
// owns: caller-owned SELECT resolution and structured execution results
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_ODBC_SPIKE_CONTRACT_V1
#pragma once
#include "sqlsel/query_result.hpp"
#include <functional>
#include "xbase_locks.hpp"
#include <utility>

namespace xbase { class DbArea; }
namespace sqlsel {
enum class DiagnosticSeverity { Information, Warning, Error };
enum class DiagnosticCode { Information, Syntax, UnknownTable, UnknownColumn,
    Unsupported, LockConflict, AccessDenied, Evaluation, Internal,
    // WM-2 (AIF-177 scoping s12): DML categories. Appended so existing values
    // keep their numbers.
    ConstraintViolation, StringTruncation, TransactionState,
    // WM-3e (AIF-177): the type gate's cause, split by SQLSTATE. Appended.
    NumericOutOfRange, InvalidCharacterValue, InvalidDatetimeFormat,
    // Owner ruling 2026-12-09: a number written with more decimals than its
    // field holds is ROUNDED (as the CLI does) and the statement warns 01S07.
    // Severity Warning; appended.
    FractionalTruncation,
    // DQ-0051 (owner 2026-12-17): a statement stopped by its host's timeout or
    // cancel (sqlsel/interrupt.hpp). Appended.
    Canceled,
    // Record-level writers, RL-1 (owner 2026-12-19 PT): a row another
    // transaction holds. Only that statement is refused; the transaction keeps
    // its other staged work. HYT00 (lock timeout, no wait). Appended.
    RowLocked,
    // AIF-117 (owner 2026-12-24 PT): x / 0 and MOD(x, 0). Appended.
    DivisionByZero };
struct Diagnostic {
    DiagnosticCode code;
    std::string text;
    DiagnosticSeverity severity;
    Diagnostic(DiagnosticCode c, std::string message,
               DiagnosticSeverity level = DiagnosticSeverity::Error)
        : code(c), text(std::move(message)),
          severity(c == DiagnosticCode::Information && level == DiagnosticSeverity::Error
              ? DiagnosticSeverity::Information : level) {}
    bool is_error() const noexcept { return severity == DiagnosticSeverity::Error; }
    const char* sqlstate() const noexcept {
        switch (code) {
        case DiagnosticCode::Information: return "01000";
        case DiagnosticCode::Syntax: return "42000";
        case DiagnosticCode::UnknownTable: return "42S02";
        case DiagnosticCode::UnknownColumn: return "42S22";
        case DiagnosticCode::Unsupported: return "0A000";
        case DiagnosticCode::LockConflict: return "40001";
        case DiagnosticCode::AccessDenied: return "HY000";
        case DiagnosticCode::Evaluation: return "22000";
        case DiagnosticCode::ConstraintViolation: return "23000";
        case DiagnosticCode::StringTruncation: return "22001";
        case DiagnosticCode::TransactionState: return "25000";
        case DiagnosticCode::NumericOutOfRange: return "22003";
        case DiagnosticCode::InvalidCharacterValue: return "22018";
        case DiagnosticCode::InvalidDatetimeFormat: return "22007";
        case DiagnosticCode::FractionalTruncation: return "01S07";
        case DiagnosticCode::Canceled: return "57014";
        case DiagnosticCode::RowLocked: return "HYT00";
        case DiagnosticCode::DivisionByZero: return "22012";
        default: return "HY000";
        }
    }
};
struct SelectContext {
    xbase::locks::Owner lock_owner = xbase::locks::new_owner();
    // Areas are borrowed for one synchronous call. The caller owns their
    // lifetime and serializes access. Null means unknown table. Exceptions are
    // converted to Internal diagnostics. No shell engine fallback exists.
    std::function<xbase::DbArea*(const std::string&)> resolve_table;
    // Optional caller-owned field decoder for non-NULL source cells. The
    // default is the native text codec. Exceptions abort the query; never
    // render them or substitute empty data. Used by standalone ODBC for B.
    std::function<std::string(xbase::DbArea&, int, const std::string&)> decode_field;
    // DQ-0263: the SELECT text of a view of that name, or null. Asked only
    // for a name the statement reads as a table. An open table of the same
    // name wins. Null function: no views (the ODBC driver, the SQL server).
    std::function<const std::string*(const std::string&)> find_view;
};
struct SelectResult {
    QueryResult rows;
    std::vector<Diagnostic> diagnostics;
};
// SELECT only, explicit keyword required. No DML/transaction dispatch. The
// result is fully materialized; no output is rendered. Memo resolution may be
// supplied by decode_field; external parallel workers are not supplied. JOIN uses shared native
// reader leases owned by this context, and so does single-table SELECT (WM-6,
// AIF-177): a writer's commit in progress refuses it with 40001.
SelectResult execute_select(const SelectContext& context, const std::string& statement);
} // namespace sqlsel
