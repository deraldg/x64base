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
//   RD-h  COPY TO and SORT TO, whose new table gets the source's rules, are
//         refused while a row they would write is blank in a REQUIRED field.
//   RD-i  VALIDATE RULES lists every row that breaks a rule, however it got in.

#pragma once

#include "cli/rule_catalog.hpp"

#include <cstdint>
#include <memory>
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

// The REQUIRED fields of a table about to be written into `dst_dir` from `src`
// with its rules carried along (RD-h). any() is false when no REQUIRED rule
// would travel. A copy checks; it never fills a value in.
class CopyCheck {
public:
    // `fields1`: the source fields the output keeps; empty means all of them.
    CopyCheck(const xbase::DbArea& src, const std::string& dst_dir, const std::vector<int>& fields1 = {});
    ~CopyCheck();
    CopyCheck(const CopyCheck&) = delete;
    CopyCheck& operator=(const CopyCheck&) = delete;

    bool any() const;
    void row(const xbase::DbArea& src, std::uint64_t recno);   // the current row; deleted rows are not asked
    // Every row as the file holds it, read through a handle of its own.
    void whole_file(const xbase::DbArea& src);
    // "" when the copy may go on, else why not.
    std::string refusal() const;

private:
    struct State;
    std::unique_ptr<State> st_;
};

// VALIDATE RULES [<field>|ALL] [FOR <condition>]: print, per field with a rule,
// how many live rows break it and the first of them. Changes nothing.
void report_breaches(xbase::DbArea& A, const std::string& field, const std::string& for_text);

} // namespace dottalk::constraints::rules::declare
