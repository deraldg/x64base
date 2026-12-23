// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: DESCRIBE EXPR and DESCRIBE SQLSEL (a value's or a query's columns)
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

// include/cli/describe_query.hpp
#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "cli/field_display.hpp"

namespace xbase { class DbArea; }

namespace cli::describeq {

// DESCRIBE EXPR: fill `doc` with the describe_v1 document of one expression
// over `area` (nullptr: no table is open, constants and functions only), or
// return false with the reason. Reads the table's field list, never a row.
// Types and widths come from dottalk::expr::describe_expression.
bool describe_expr(xbase::DbArea* area, const std::string& text, nlohmann::ordered_json& doc, std::string& err);
void print_expr_text(const nlohmann::ordered_json& doc);

// DESCRIBE SQLSEL SELECT ...: one description per result column.
struct SelectDescription {
    std::vector<cli::fielddisp::FieldDescription> columns;
    std::vector<std::string> sources;   // "TABLE.FIELD", or empty for a computed column
    std::size_t rows = 0;               // rows the query returned
};

// Runs the SELECT over the open tables, as SQLSEL does, and keeps its column
// list; the rows are measured and dropped. SELECT only: nothing is written.
// Type, length and decimals are SQLSEL's own answer. A column that copies a
// table field takes that field's display hints, stored ones included; a
// computed column takes the width of its widest value (measured:rows).
bool describe_select(const std::string& statement, SelectDescription& out, std::string& err);

} // namespace cli::describeq
