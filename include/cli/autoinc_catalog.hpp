// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: SYSKEYSEQ, the key catalog's table of AUTOINC counters for classic tables
// project: project.x64base.runtime
// lane: AIF-156
// owner: member.derald
// status: supported

// AUTOINC plan, classic step (A3, 2026-12-30 PT; ruling A-b "a row in the
// database's key catalog"). A dBASE or FoxPro 2.6 table's AUTOINC field, its
// next number and its step are one live row of <db>/schemas/SYSKEYSEQ:
//
//   SEQ_ID, TABLE_NAME, TABLE_DIR (relative to schemas, as SYSFKEY stores it:
//   dbf/x32/STUDENTS and dbf/fox/STUDENTS are two tables), FIELD_NAME,
//   NEXT_NO, STEP, ACTIVE, VER_AT, BY_MEMBER.
//
// WHY A THIRD TABLE AND NOT A COLUMN OF SYSKEY. A SYSKEY row is a version: it
// is superseded, never edited. A counter is edited on every new row. SYSKEY
// also exists in databases already, without these columns, and an older
// program would read an AUTOINC row there as a UNIQUE key.
//
// NEXT_NO is written in place, without a lock on SYSKEYSEQ: only a program
// holding the DATA table's lock writes that row, and rows never move. Adding
// and retiring rows (key_catalog.cpp) takes the SYSKEYSEQ lock.

#pragma once

#include <string>

namespace dottalk::keys {

inline constexpr const char* kKeySeqTable = "SYSKEYSEQ";

// The folder of a table as the catalog stores it.
std::string seq_table_dir(const std::string& schemas_dir, const std::string& table_dir);

// Installs the reading half (xbase/autoinc_hooks.hpp). Returns true, so a
// static in a file every program links can call it.
bool install_autoinc_counter();

} // namespace dottalk::keys
