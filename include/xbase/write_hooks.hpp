// @dottalk.file v1
// subsystem: xbase
// layer: header
// owns: write-session hook seam (columnar C3 delta, CS-h)
// project: project.x64base.runtime
// lane: columnar_storage
// owner: member.derald
// status: supported

#pragma once

// Columnar C3a (2026-12-19 PT, owner "Accept all, start C3a", ruling CS-h):
// a write-session hook seam shaped like index_hooks. xbase calls three
// function pointers that an upper layer installs, and knows nothing of what
// they do. With nothing installed each call is one pointer test.
//
//   session_start  after a writing session's generation bump (C1a), with the
//                  new write generation; once per open, again after a re-arm
//   row_write      before an in-place row write (writeCurrent), with its
//                  record number; appends do not call it
//   session_close  from DbArea::close(), while the file is still open
//
// The CLI's column copy (xcol_store.cpp) records which rows a session changed
// so the copy can stay usable (the .xcold delta). A process that installs
// nothing (the ODBC driver, the BBS daemon) still bumps the generation, so
// its writes read as stale to the copy, as before.

#include <cstdint>

namespace xbase {

class DbArea;

namespace write_hooks {

struct Hooks {
    void (*session_start)(DbArea&, std::uint64_t generation) = nullptr;
    void (*row_write)(DbArea&, std::uint64_t recno) = nullptr;
    void (*session_close)(DbArea&) noexcept = nullptr;
};

// Returns the hooks it replaces, so a test can wrap them and put them back.
Hooks install(Hooks hooks) noexcept;
void session_start(DbArea& area, std::uint64_t generation);
void row_write(DbArea& area, std::uint64_t recno);
void session_close(DbArea& area) noexcept;

} // namespace write_hooks
} // namespace xbase
