// @dottalk.file v1
// subsystem: sqld
// layer: header
// owns: the memory limit of one x64base_sqld worker (sqld.json member_limits.memory_mb)
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_SQLD_SERVER_V1
//
// Contract section 9l. One worker process serves one connection, so a limit on the
// process is a limit on the member's connection and on nobody else's.
#pragma once

#include <string>

namespace sqld::memory {

// Holds this process to `mb` megabytes, by the operating system: RLIMIT_DATA on Linux,
// a job object's process memory limit on Windows. macOS has neither, so there operator
// new counts what it hands out. It cannot be raised again from here.
// False with a sentence in `error` when the system has no such limit or refuses it; the
// caller must then not serve the connection.
bool limit_process(int mb, std::string& error);

// True once an allocation has failed since the last reset(). It is sticky because the
// engine has catch (...) blocks that carry on after a failed step: without this a
// statement that ran out of memory could end as a short, successful answer.
bool ran_out();
void reset();

// Gives freed memory back to the system where the C library keeps it (glibc).
void release();

}  // namespace sqld::memory
