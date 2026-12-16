// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

#include "xbase.hpp"
#include "cli/table_object.hpp"

#include <vector>

namespace cli::smartlist {

int recno_width(const xbase::DbArea& a);

// `cols` (LIST FIELDS, 2026-12-15 PT): 1-based field numbers to print, in that
// order. nullptr or empty prints every field, as before.
void print_header(const xbase::DbArea& a, int recw,
                  const std::vector<int>* cols = nullptr);
void print_row(const xbase::DbArea& a, int recw,
               const std::vector<int>* cols = nullptr);

// Buffer-aware SMARTLIST row printer.
// The schema/widths still come from DbArea, but values come from table::Row
// so TABLE BUFFER overlays are visible without changing the DBF reader.
void print_row(const xbase::DbArea& schema_area,
               const dottalk::table::Row& row,
               int recw,
               bool physical_deleted = false,
               const dottalk::table::Overlay* overlay = nullptr,
               const std::vector<int>* cols = nullptr);

void print_footer(bool all, int limit, int printed);

} // namespace cli::smartlist
