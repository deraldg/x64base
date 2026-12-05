// @dottalk.file v1
// subsystem: sqlsel
// layer: header
// owns: per-connection DML context (SQL transaction state and lock owner)
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_ODBC_SPIKE_CONTRACT_V1
#pragma once

#include <memory>

namespace xbase { namespace locks { struct Owner; } }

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
// NOT YET PER CONTEXT (WM-3d): the table buffer and the journal are still keyed
// by work-area slot, and the journal and commit_group still lock under the
// process owner. Until 3d lands, only the default context is used.
class DmlContext;

struct DmlContextDeleter {
    void operator()(DmlContext* context) const noexcept;
};
using DmlContextPtr = std::unique_ptr<DmlContext, DmlContextDeleter>;

// A new context with its own lock owner and no transaction.
DmlContextPtr create_dml_context();

// The CLI's context. Its lock owner is the process owner.
DmlContext& default_dml_context();

// The context DML runs in on this thread: the default unless a scope says
// otherwise.
DmlContext& current_dml_context();

const xbase::locks::Owner& dml_context_owner(const DmlContext& context);
bool dml_context_transaction_active(const DmlContext& context) noexcept;

// Makes `context` current on this thread until the scope ends.
class DmlContextScope {
public:
    explicit DmlContextScope(DmlContext& context) noexcept;
    ~DmlContextScope();
    DmlContextScope(const DmlContextScope&) = delete;
    DmlContextScope& operator=(const DmlContextScope&) = delete;

private:
    DmlContext* prior_;
};

} // namespace sqlsel
