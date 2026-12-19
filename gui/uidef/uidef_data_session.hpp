// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: the uidef::data seam over the Workbench's serialized engine session
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_data_session.hpp -- shared-grids plan phase 1 (owner go
// 2026-12-19 PT, plan WORKBENCH_SHARED_GRIDS_PLAN_V1.md, gap G3).
//
// The Cascade app's grids reach data through uidef::data::Provider
// (uidef_data.hpp). Its in-process provider (uidef_data_local.cpp) calls the
// engine on the calling thread. The Workbench must not: its engine lives on
// the WorkbenchSession worker, and every engine call goes through that queue.
//
// This provider is the same seam for the Workbench. It does NOT re-implement
// the in-process provider: it runs that provider's own calls, and its cursors'
// construction, calls and destruction, on the session worker, one queued call
// at a time, so the edit and row paths stay the single write path
// (stage_field_edit, TABLE buffer, COMMIT/ROLLBACK, SQLSEL INSERT) the Cascade
// app already uses. The seam was written message-shaped for a socket (values
// in, values out), which is why a queue fits it unchanged.
//
// Lifetime: the WorkbenchSession owns the engine, CLOSE and SHUTDOWN. So this
// provider's detach(), close_all() and shutdown() do nothing; the Workbench
// ends its session as it always has (WorkbenchSession::shutdown).
//
// Threading: each call blocks the caller until the worker answers. Call it from
// the UI thread only while the session is idle (the Workbench's busy flag), so
// a long command does not freeze the window. A call made on the worker itself
// runs directly instead of queueing behind itself.
#pragma once

#include "uidef_data.hpp"

namespace dottalk::workbench { class WorkbenchSession; }

namespace uidef::data {

// The seam over this session. `inner` is the in-process provider
// (uidef::data::provider() from uidef_data_local.cpp); every call on it runs
// on the session's worker.
std::unique_ptr<Provider> make_session_provider(dottalk::workbench::WorkbenchSession& session,
                                                Provider& inner);

} // namespace uidef::data
