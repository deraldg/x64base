// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: DESCRIBE DATABASE, the whole-database metadata answer
// project: project.x64base.runtime
// lane: self_describing_objects
// owner: member.derald
// status: experimental
//
// DESCRIBE DATABASE <dir> (metadata viewer M1, DQ-0082, owner rulings
// V-a..V-m 2026-12-17 PT). One answer for "what tables does this database
// hold, and what does each say about itself": the same per-field describe_v1
// facts and hints DESCRIBE gives an open table, plus what a single open table
// cannot show -- its index containers and tags, whether the LMDB env behind a
// CDX is there, its relations as declared in its DDL sidecar, its primary key,
// and the field-rule bindings of its own database.
//
// READ-ONLY BY CONSTRUCTION. Tables open with DbArea::OpenMode::ReadOnly in a
// private area (never a work area). Index containers are read with a plain
// std::ifstream through the generated cdxfile::disk / cnxfile::disk readers,
// NOT cdxfile::open (which opens read/write and creates a missing file) and
// NOT the index manager (whose openCdx writes a .meta sidecar). The LMDB env
// is only stat-ed, never opened. Nothing is built, repaired or written.
//
// Design: docs/maintenance/lanes/self_describing_objects/METADATA_VIEWER_SCOPING_V1.md

#pragma once

#include <string>

#include <nlohmann/json.hpp>

#include "cli/field_display.hpp"

namespace cli::describedb {

// One field as describe_v1 writes it (shared with DESCRIBE <alias> AS JSON so
// the two documents cannot drift apart).
nlohmann::ordered_json field_json(const cli::fielddisp::FieldDescription& d);

// Describe every DBF of the database at `dir` (absolute, or relative to the
// DATA slot). On failure returns false with `err` set and `out` untouched.
bool describe_database(const std::string& dir, nlohmann::ordered_json& out, std::string& err);

// The TEXT form of a document describe_database() produced.
void print_database_text(const nlohmann::ordered_json& doc);

} // namespace cli::describedb
