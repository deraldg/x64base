// @dottalk.file v1
// subsystem: xbase
// layer: header
// owns:
// project: project.x64base.runtime
// lane: AIF-070
// owner: member.derald
// status: experimental

// ole_unwrap.hpp -- take the portable file out of a FoxPro/VFP General value.
//
// Owner ruling G-d, 2026-12-04 (docs/maintenance/GENERAL_FIELD_FPT_READS_SCOPING_V1.md,
// section 8b). A General (G) value, as xbase::fpt::read_memo returns it, is:
//
//   Access-style OLE header   u16 0x1C15, u16 header size, names...
//   OLE1 object header        u32 version, u32 format (2 = embedded),
//                             class / topic / item as u32-length-prefixed ANSI
//   u32 native size, native data
//   (presentation data follows; ignored)
//
// Measured on the VFPX sample tables: PBrush native data is a BMP whose own
// size field is self-consistent. Package native data carries the original
// file; that layout is from the OLE1 Package format and is NOT yet proven on a
// VFP-written sample. Every other class refuses: its native data only means
// something to the program that wrote it.
//
// Pure function over bytes; no I/O.

#pragma once

#include <string>

namespace xbase::ole {

struct Unwrapped {
    bool        ok{false};
    std::string bytes;        // the file inside, when ok
    std::string class_name;   // OLE class, when the header parsed
    std::string kind;         // "BMP" or "packaged file", when ok
    std::string file_name;    // Package only: the original file name, if stored
    std::string error;        // reason, when !ok
};

Unwrapped unwrap_general(const std::string& general_value);

} // namespace xbase::ole
