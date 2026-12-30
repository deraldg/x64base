// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once
// src/cli/cmd_scan.hpp
//
// SCAN subsystem for DotTalk++
//
// Public command surface:
//   SCAN [FOR <expr>]
//   __SCAN_BUFFER <raw line>   // internal helper used by shell while buffering
//   ENDSCAN
//
// Behavioral contract:
//   - SCAN begins a buffered command block.
//   - __SCAN_BUFFER appends one raw command line into the active SCAN block.
//   - ENDSCAN executes the buffered lines once for each matching record.
//   - If an active order exists and ordered traversal is available, ENDSCAN
//     should traverse in current order.
//   - Otherwise traversal falls back to physical DBF order.
//   - SCAN may nest during ENDSCAN execution (AIF-218 M4); each running SCAN
//     owns its state and restores the cursor it found.

#include <sstream>

namespace xbase { class DbArea; }

// SCAN subsystem commands
void cmd_SCAN        (xbase::DbArea& A, std::istringstream& S);
void cmd_SCAN_BUFFER (xbase::DbArea& A, std::istringstream& S); // internal helper used by shell

// @dottalk.usage v1
// owner: DOT|ENDSCAN
// command: ENDSCAN
// category: syntax-command
// status: active
// noargs: closes-control-block
// effect: control-flow
// mutates: none
// usage-access: ENDSCAN USAGE
// summary:
//   Close a SCAN loop block.
//
// usage:
//   ENDSCAN
//
// notes:
//   Syntax command paired with SCAN. It does not mutate table data by itself.
//
// related:
//   SCAN
//
void cmd_ENDSCAN     (xbase::DbArea& A, std::istringstream& S);
