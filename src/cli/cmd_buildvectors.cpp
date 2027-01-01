// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: DOT|BUILDVECTORS
// command: BUILDVECTORS
// aliases: BUILD VECTORS, BUILD INFO
// category: diagnostics
// status: supported
// noargs: report
// effect: report
// mutates: none
// usage-access: BUILDVECTORS
// summary:
//   Report the compiled engine capacity "build vectors" (AIF-044) -- the selected
//   maximums this binary was configured with, plus a fingerprint.
//
// usage:
//   BUILDVECTORS
//   BUILD VECTORS
//   BUILD INFO
//
// notes:
//   Read-only. Values come from the generated build-vector authority
//   (config/build_vectors.cmake -> dottalk::build::*). The fingerprint distinguishes
//   two binaries built with different capacities.
//   The report includes the DotScript limits: call depth
//   (DOTTALK_DOTSCRIPT_MAX_CALL_DEPTH, default 1000), script depth
//   (DOTTALK_DOTSCRIPT_MAX_SCRIPT_DEPTH, default 16) and DEFCMD depth
//   (DOTTALK_DOTSCRIPT_MAX_DEFCMD_DEPTH, default 64); and for the Dot language
//   the depth of a tree for WALK (DOTTALK_DOT_MAX_TREE_DEPTH, default 1000).
//
// risk:
//   mutates_table_data: no
//
// related:
//   ABOUT
//   VERSION
//

#include "xbase.hpp"
#include "cli/build_vectors_report.hpp"

#include <iostream>
#include <sstream>

void cmd_BUILDVECTORS(xbase::DbArea&, std::istringstream&)
{
    dottalk::build::print_build_vectors(std::cout);
}
