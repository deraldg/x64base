// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: STRUCT helper translation unit (no command surface)
// project: project.x64base.runtime
// lane: AIF-050
// owner: member.derald
// status: supported

// LAYER helper (full-stack run 3, 2026-12-17 PT): this file exports nothing and
// is not a command surface, so it carries no @dottalk.usage block. It used to
// declare one for STRUCT, and those lines ("Minimal translation unit reserved
// for future STRUCT helper code") were published inside the real STRUCT HELP
// topic beside src/cli/cmd_struct.cpp's own contract. Same ruling as the
// PALETTE link stub (2026-12-16). STRUCT's contract lives in cmd_struct.cpp.

// src/cli/cmd_struct_basic.cpp
// Intentionally left minimal to avoid duplicate cmd_STRUCT() definition.
// Any future helpers for STRUCT can live here without exporting cmd_STRUCT().

#include "xbase.hpp"



