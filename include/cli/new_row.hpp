// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: the one step that completes a new row before it is stored (DEFAULT, then REQUIRED)
// project: project.x64base.runtime
// lane: AIF-184
// owner: member.derald
// status: supported

#pragma once

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace xbase { class DbArea; }

namespace dottalk::newrow {

// AIF-184 RD1 (owner card "Start this step", 2026-12-23 PT; plan
// docs/maintenance/X64_REQUIRED_DEFAULT_SCOPING_V1.md, RD-a..RD-e).
//
// A new row as its writer staged it. A field in `values` or `nulls` was GIVEN,
// also when what was given is blank or NULL: the default is not used for it
// (RD-c). Every other field was not given.
struct Row {
    std::map<int, std::string> values;   // field1 -> stored text
    std::set<int>              nulls;    // field1 given as SQL NULL
};

// The REQUIRED and DEFAULT rules of one table, read once for a whole statement
// or commit. Today's date and the current time are taken once too, so every row
// of one statement gets the same value.
class Rules {
public:
    static Rules load(xbase::DbArea& area);

    // False for a table with no REQUIRED and no DEFAULT rule: the caller then
    // does nothing at all, and the row is stored exactly as before.
    bool any() const noexcept { return !fields_.empty(); }

    // Fill each field not given that has a DEFAULT, then check that every
    // REQUIRED field has a value (not blank and not NULL, RD-b). `filled` gets
    // the fields this call filled. On false `error` names the field, and `row`
    // must not be stored. A field the file numbers itself (PRIMARY, a UNIQUE
    // field, SID) gets its number later, under the append fence, so REQUIRED
    // does not ask for it here.
    bool complete(Row& row, std::vector<int>& filled, std::string& error) const;

private:
    struct Field {
        int                        field1 = 0;
        std::string                name;
        bool                       required = false;
        std::optional<std::string> fill;         // the default, ready to store
        std::string                fill_error;   // why the default cannot be stored
        std::string                message;      // the rule's own MESSAGE
    };
    std::vector<Field> fields_;
};

} // namespace dottalk::newrow
