// @dottalk.file v1
// subsystem: sqlsel
// layer: header
// owns: per-connection DML context (SQL transaction state, lock owner, Unicode text parameters)
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_ODBC_SPIKE_CONTRACT_V1
#pragma once

#include <functional>
#include <iosfwd>
#include <memory>
#include <string>
#include <vector>

#include "sqlsel/statement_result.hpp"

namespace xbase { class DbArea; namespace locks { struct Owner; } }
namespace dottalk { namespace table { class TableStateStore; } }

namespace sqlsel {

// WM-3a/3b (AIF-177, OW1 option A, OW3). Everything one SQL connection owns:
// its transaction, the tables it has enlisted, and the lock owner those tables
// are locked under. Before WM-3 this was one process-wide object, so two ODBC
// connections in one process would have shared one transaction and borrowed
// each other's table locks (hand-off s7).
//
// The CLI uses default_dml_context(), whose lock owner is the process owner
// (xbase::locks::current_owner()), so every CLI behaviour is unchanged. A
// driver connection creates its own context, which gets a fresh owner, and
// makes it current with DmlContextScope for the length of a call.
//
// WM-3d: a created context also owns its table buffers and journals (a
// dottalk::table store of its own, locked as the context's owner), and numbers
// the tables it enlists itself, 0 upward, in place of CLI work-area slots. The
// default context keeps the CLI's store and its slots.
class DmlContext;

struct DmlContextDeleter {
    void operator()(DmlContext* context) const noexcept;
};
using DmlContextPtr = std::unique_ptr<DmlContext, DmlContextDeleter>;

// A new context with its own lock owner and no transaction.
DmlContextPtr create_dml_context();

// WM-3e-3 (AIF-177): a new context for a caller that is not the CLI -- an
// ODBC connection. DML in it resolves table names with `resolver` (the
// caller's own open tables; never the CLI workspace), keeps its buffers and
// journals in its own store, and sends its SQLSEL lines, the statement's and
// the commit's, to `out` (null: recorded in the StatementResult only).
using DmlTableResolver = std::function<xbase::DbArea*(const std::string& name)>;
DmlContextPtr create_dml_context(DmlTableResolver resolver, std::ostream* out = nullptr);

// Run one INSERT / UPDATE / DELETE / BEGIN / COMMIT / ROLLBACK in `context`.
// Anything else returns NotAStatement and runs nothing.
StatementResult execute_dml_statement(DmlContext& context, const std::string& statement);

// The CLI's context. Its lock owner is the process owner.
DmlContext& default_dml_context();

// The context DML runs in on this thread: the default unless a scope says
// otherwise.
DmlContext& current_dml_context();

const xbase::locks::Owner& dml_context_owner(const DmlContext& context);
bool dml_context_transaction_active(const DmlContext& context) noexcept;

// The index `area` has in the CURRENT context's table store: its CLI work-area
// slot in the default context, and in a created context the number that
// context gave it on first use (-1 when the context is full).
int dml_context_area_index(xbase::DbArea& area);

// Makes `context` current on this thread until the scope ends.
class DmlContextScope {
public:
    explicit DmlContextScope(DmlContext& context) noexcept;
    ~DmlContextScope();
    DmlContextScope(const DmlContextScope&) = delete;
    DmlContextScope& operator=(const DmlContextScope&) = delete;

private:
    DmlContext* prior_;
    dottalk::table::TableStateStore* prior_store_;
    const xbase::locks::Owner* prior_owner_;   // WM-3e-3: the thread's acting owner
};

// WM-10b (AIF-177). BYTE VALUES BESIDE THE SQL TEXT. SQLsel parses text, and a
// caller's bound values reach it as literals; bytes cannot (a NUL, or a
// megabyte of CHR() terms). A caller with byte values -- the ODBC driver's
// SQL_C_BINARY parameters -- puts byte_value_token(prefix, i) in the SQL as a
// text literal where value i belongs, and holds a ByteValueScope for the call.
// The prefix carries a per-statement nonce, so SQL text cannot forge a token.
// A token is accepted in exactly one place: as the whole value of a
// binary-flagged memo column in INSERT or UPDATE, where it becomes a Binary
// memo object holding the bytes. Anywhere else a store refuses it 0A000.
// Without a scope (the CLI) no token is recognised, so a binary memo has no
// SQL write path there and is refused as before.
std::string byte_value_token(const std::string& prefix, std::size_t index);

class ByteValueScope {
public:
    ByteValueScope(std::string prefix, std::vector<std::string> values);
    ~ByteValueScope();
    ByteValueScope(const ByteValueScope&) = delete;
    ByteValueScope& operator=(const ByteValueScope&) = delete;

private:
    const void* prior_;
};

// ODBC 0.3.8 (AIF-177 MW1). UNICODE TEXT VALUES BESIDE THE SQL TEXT. A
// SQL_C_WCHAR parameter holding a character above U+007F has no single byte
// form: a C field stores its table's code page, a memo stores UTF-8, and the
// driver cannot see which column a marker feeds. So, where a value is STORED
// (an INSERT, an UPDATE's SET list), the driver puts
// wide_text_token(prefix, i) in the SQL as a text literal and holds a
// WideTextScope with both renderings; the store step picks by the target:
// memo -> utf8, any other field -> utf8 encoded in the table's code page
// (DQ-0243; `ansi` only for a double-byte page the engine has no table for),
// or 22018 for a character the code page cannot hold. A token that is not a column's whole value
// (concatenated, compared) is refused 0A000. Without a scope (the CLI) no
// token is recognised. The prefix carries a per-statement nonce.
struct WideTextValue {
    std::string utf8;
    std::string ansi;
    bool ansi_ok = false;
};
std::string wide_text_token(const std::string& prefix, std::size_t index);

class WideTextScope {
public:
    WideTextScope(std::string prefix, std::vector<WideTextValue> values);
    ~WideTextScope();
    WideTextScope(const WideTextScope&) = delete;
    WideTextScope& operator=(const WideTextScope&) = delete;

private:
    const void* prior_;
};

} // namespace sqlsel
