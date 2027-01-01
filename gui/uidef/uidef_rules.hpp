// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: the house apps' data rules, written once for both ways of running an app
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_rules.hpp -- one set of rules, two data layers.
//
// Owner 2026-12-25 PT, "all must sync ... processes and code": an app started
// with -Server must behave as it does over its own copy. So what the app
// decides (which boxes an Add row form has, that a code is locked once saved,
// that an ID must exist in the table it points to, what Commit says) is here,
// and uidef_data_local.cpp and uidef_data_server.cpp supply only the facts:
// one from the open table, the other over XWP. uidef_same_rules_test runs
// both over the same tables and compares.
#pragma once

#include "uidef_data.hpp"
#include "uidef_sql_literal.hpp"
#include "uidef_words.hpp"

#include <cctype>
#include <string>
#include <utility>
#include <vector>

namespace uidef::rules {

using sqllit::detail::trim;
using sqllit::detail::upper;

// A field of a declared UNIQUE key is typed when its row is added and stays as
// it is after that, because other tables name the row by it (owner 2026-12-24
// PT, "not allowing edits on unique keys"). The apps' rule, not the engine's.
inline std::string locked_code(const std::string& caption) {
    return words::tr("{field} is set when the row is added and can't be changed.", {{"field", caption}});
}

// The field's caption, or its name when the table stores none.
inline std::string caption_of(const std::vector<cli::fielddisp::FieldDescription>& fields, const std::string& field) {
    for (const auto& d : fields)
        if (upper(d.name) == upper(field)) return d.caption.empty() ? d.name : d.caption;
    return field;
}

// A HARD relation of one field: what is typed in `field` must be in `parent`.
struct Link { std::string field, parent, parent_field; };

// What a data layer answers when asked whether `parent` holds a value.
struct Parent {
    std::string error;    // it could not be asked
    std::string table;    // the parent's own spelling
    bool found = false;
};

// The question, as the SELECT both layers send. A deleted parent does not count.
inline std::string parent_sql(const std::string& table, const std::string& field, const std::string& literal) {
    return "SELECT " + field + " FROM " + table + " WHERE " + field + " = " + literal + " AND NOT DELETED()";
}

// Owner 2026-12-24 PT: IDs that point to another table are protected too. SOFT
// relations, the default, are not checked, and neither are those of several
// fields. The apps' check until the engine checks HARD relations itself
// (DQ-0279 FK2). Blank means "no reference". Not being able to ask is a
// refusal, never a pass. Empty = nothing to refuse; the caller puts the
// caption before it. `ask(link, value)` gives a Parent.
template <class Ask>
std::string no_such_parent(const std::vector<Link>& links, const std::string& field, const std::string& typed, Ask&& ask) {
    const std::string value = trim(typed);
    if (value.empty()) return {};
    for (const auto& link : links) {
        if (upper(link.field) != upper(field)) continue;
        const Parent p = ask(link, value);
        if (!p.error.empty()) return words::tr("could not be checked: {why}", {{"why", p.error}});
        if (!p.found) return words::tr("{value} is not in {table}. Nothing was changed.", {{"value", value}, {"table", p.table}});
    }
    return {};
}

// The boxes of an Add row form: every field but the key, the hidden ones and
// the types a text box cannot hold.
inline void add_form(data::NewRow& row, const std::vector<cli::fielddisp::FieldDescription>& fields) {
    for (const auto& d : fields) {
        if (d.hidden || upper(d.name) == upper(row.key)) continue;
        const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(d.type)));
        if (t == 'B' || t == 'T' || t == 'G' || t == 'W') continue;
        row.fields.push_back(d.name);
        row.captions.push_back(d.caption.empty() ? d.name : d.caption);
        row.types.push_back(d.type);
        row.required.push_back(d.required && d.default_value.empty() ? 1 : 0);
        row.defaults.push_back(d.default_value);
    }
    if (row.fields.empty()) row.reason = words::tr("This table has no field a new row could be given here.");
}

// Why a row cannot be added while `staged` changes wait.
inline std::string finish_first(int staged) {
    return words::tr("Commit or roll back the {n} staged change(s) first. A new row is written at once, because its key is made only when it is written.",
                     {{"n", std::to_string(staged)}});
}

// The column and value lists of the new row's INSERT; what is wrong with the
// values, or empty. A blank box is left out. `no_parent(field, typed)` is the
// data layer's no_such_parent().
template <class NoParent>
std::string insert_lists(const data::NewRow& row, const std::vector<std::pair<std::string, std::string>>& values,
                         NoParent&& no_parent, std::string& names, std::string& literals) {
    for (const auto& [field, typed] : values) {
        std::size_t i = 0;
        while (i < row.fields.size() && upper(row.fields[i]) != upper(field)) ++i;
        if (i == row.fields.size()) return words::tr("Field {field} is not on this form.", {{"field", field}});
        if (trim(typed).empty()) continue;
        std::string literal, error;
        if (!sqllit::to_literal(row.types[i], typed, literal, error)) return row.captions[i] + ": " + error;
        if (const std::string said = no_parent(row.fields[i], typed); !said.empty()) return row.captions[i] + ": " + said;
        names += (names.empty() ? "" : ", ") + row.fields[i];
        literals += (literals.empty() ? "" : ", ") + literal;
    }
    return names.empty() ? words::tr("Fill in at least one field.") : std::string();
}

// What Commit edits and Roll back say when they worked: both take every
// change staged in the app, whichever window it was made in.
inline std::string finished(bool commit, int changes) {
    return words::tr(commit ? "Committed {n} change(s)." : "Rolled back {n} change(s); nothing was written.", {{"n", std::to_string(changes)}});
}

} // namespace uidef::rules
