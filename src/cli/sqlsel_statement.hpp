// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns:
// project: project.x64base.runtime
// lane: AIF-074
// owner: member.derald
// status: supported

// src/cli/sqlsel_statement.hpp -- SQLSEL set-oriented statement surface.
//
// This is the SQL statement coordinator. Everything beneath it consumes house
// engine seams: workspace-scoped area resolution, typed TupleRows, expression
// compile/eval, cursor guards, locks, table buffers, TBJ1 WAL, and COMMIT.
//
// SELECT does not read or disturb the current area, record pointers, SET FILTER,
// or SET RELATION. DML deliberately mutates one workspace-local target through
// the same storage and transaction machinery as native xBase commands.

#pragma once

#include <functional>
#include <string>
#include "sqlsel/query_result.hpp"
#include "sqlsel/statement_result.hpp"

namespace sqlsel {

// Try to execute `tail` as a SELECT statement. Returns false only when the text
// is not statement-shaped, allowing the caller's legacy predicate-scan path.
bool try_execute_select(const std::string& tail);

// The rows of a SELECT (or WITH ... SELECT) for a command that writes them
// somewhere, as the session sees them: its open tables, views and its own
// uncommitted changes. Text comes as UTF-8. False when it was refused; the
// reason is printed, as for a SELECT at the prompt.
bool select_rows(const std::string& statement, QueryResult& out);

// The same, and it prints nothing: what a SELECT would print besides its rows is
// in the diagnostics, in the user's language. rows.ok is false when it was refused.
SelectResult select_result(const std::string& statement);

// Execute any canonical SQLsel statement. SELECT remains backward-compatible
// with the keyword-optional SQLSEL form; INSERT/UPDATE/DELETE and transaction
// control require their SQL keyword.
bool try_execute_statement(const std::string& statement);

// WM-2 (AIF-177): run INSERT/UPDATE/DELETE/BEGIN/COMMIT/ROLLBACK and return the
// structured result. The CLI lines are still printed, byte-identical, in the
// same order; lower layers (journal, commit) still print directly until WM-3
// gives them a sink. Anything else returns NotAStatement and runs nothing.
// try_execute_statement is this call plus the SELECT fallback.
StatementResult execute_dml_statement(const std::string& statement);

// The same, and it prints nothing (Dot, AIF-224). An UPDATE or DELETE asks
// `objection` once its rows are locked and before anything is written: a text that
// is not empty refuses the statement with that reason, and nothing changes. So a
// caller can look at the locked rows and decide, with no gap before the write.
// It must not throw: the transaction would stay open.
// Outside a transaction a statement that cannot commit is rolled back, never held
// open for a later COMMIT: a refusal always means that nothing was written.
StatementResult dml_result(const std::string& statement, const std::function<std::string()>& objection = {});

// SET MODE uses this to prevent a live SQL transaction from being orphaned by
// changing command languages before COMMIT or ROLLBACK.
bool transaction_active() noexcept;

// The tables that the transaction has enlisted, in the order it met them.
std::vector<xbase::DbArea*> transaction_tables();

// A row that it will append has a record number until the commit, which may give it
// another; see dottalk::rowkeys::MintedRow. Whether `recno` is one, and the last one
// (0: none).
bool transaction_adds(const xbase::DbArea& area, std::uint64_t recno);
std::uint64_t transaction_last_new_row(const xbase::DbArea& area);

// ALL OR NOTHING IN A SCRIPT (owner 2026-12-25 PT, card "Refuse the save").
// A refused statement undoes only itself and the transaction stays open (OW6),
// which asks the caller to notice and ROLLBACK. A person at the prompt or a
// driver can; a script cannot. So while script_depth is above 0 (--script or
// DOTSCRIPT is reading lines), COMMIT refuses a transaction that had a failed
// line and rolls it back. SET TXNABORT OFF turns that off. The prompt and the
// ODBC/JDBC connections, which have their own contexts, are unchanged.
inline thread_local int script_depth = 0;

// Mark the open explicit transaction with its first failed line. No-op when
// there is none.
void note_failed_line(const std::string& why);

// A script that STOP_ON_ERROR stops must not leave its transaction open. A
// scope held by a failed autocommit is left alone (AIF-159: a refused commit
// never discards work).
void abandon_script_transaction();

// The ONE runtime description of the statement grammar. Exported so the SQLSEL
// usage printer shares it instead of keeping a second copy -- three authorities
// for one command's help is how the text drifts from the code (AIF-074 caught
// this twice in one day).
void print_statement_usage();

} // namespace sqlsel
