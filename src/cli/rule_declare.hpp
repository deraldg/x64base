// @dottalk.file v1
// subsystem: cli
// layer: header
// owns:
// project: project.x64base.runtime
// lane: AIF-184
// owner: member.derald
// status: supported

// rule_declare.hpp
// The checks made when a REQUIRED or DEFAULT rule is DECLARED (AIF-184 RD3),
// as opposed to when a row is written (new_row.hpp). CLI only.
//
//   RD-g  REQUIRED over rows that are already blank or NULL is refused and the
//         rows are listed; NOCHECK binds it anyway.
//   RD-f  a DEFAULT may sit on the named rule or on one table's binding.
//   RD-i  VALIDATE RULES lists every row that breaks a rule, however it got in.

#pragma once

#include "cli/rule_catalog.hpp"

#include <string>
#include <vector>

namespace dottalk::constraints::rules::declare {

// The rule a binding means: its named rule, found up the chain, with its own
// overrides on top. `pending` stands in for the stored version of its name.
FieldConstraint effective(const std::string& schemas_dir, const Binding& b, const RuleDef* pending = nullptr);

// May binding `b` be stored in `schemas_dir`? Looks at the table's own rows and
// at whether the DEFAULT fits the field. A table that cannot be found is not
// refused; `notes` says what was not checked.
bool check_binding(const std::string& schemas_dir, const Binding& b, bool nocheck,
                   std::vector<std::string>& notes, std::string& err);

// The same for a new version of rule `r`, over every binding of this database
// that names it. Databases nested inside this one are not looked at.
bool check_rule(const std::string& schemas_dir, const RuleDef& r, bool nocheck,
                std::vector<std::string>& notes, std::string& err);

// VALIDATE RULES [<field>|ALL] [FOR <condition>]: print, per field with a rule,
// how many live rows break it and the first of them. Changes nothing.
void report_breaches(xbase::DbArea& A, const std::string& field, const std::string& for_text);

} // namespace dottalk::constraints::rules::declare
