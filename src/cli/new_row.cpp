// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: the one step that completes a new row before it is stored (DEFAULT, then REQUIRED)
// project: project.x64base.runtime
// lane: AIF-184
// owner: member.derald
// status: supported

// src/cli/new_row.cpp
//
// AIF-184 RD1. REQUIRED used to be asked only about a field being written, so a
// new row that never named the field got in blank; DEFAULT was stored and never
// applied. SQLSEL INSERT calls this per row before it stages, COMMIT for every
// staged insert before the write-ahead marker. Since RD2 so do APPEND and the
// native INSERT before they write, and IMPORT and IMPORTSQL for every row of
// the file before the first one is written.
//
// THE ORDER for a new row, agreed with the keys and calculated-fields plans:
// DEFAULT, IDENTITY number, calculated fields, REQUIRED, check_keys(), foreign
// keys. The number is minted at apply, where the row first exists, so REQUIRED
// skips the fields it fills.

#include "cli/new_row.hpp"

#include <algorithm>
#include <cctype>
#include <exception>

#include "xbase.hpp"
#include "xbase_64.hpp"
#include "xbase/x64_memo_slot.hpp"
#include "cli/expr/api.hpp"
#include "expr_tuple_glue.hpp"
#include "cli/field_constraints.hpp"
#include "cli/field_store_validation.hpp"
#include "cli/iso_datetime.hpp"
#include "cli/rule_catalog.hpp"
#include "cli/unique_registry.hpp"

namespace {

std::string up_trim(const std::string& s)
{
    const auto b = s.find_first_not_of(' ');
    if (b == std::string::npos) return {};
    const auto e = s.find_last_not_of(' ');
    std::string out = s.substr(b, e - b + 1);
    for (char& ch : out) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return out;
}

bool blank(const std::string& s) { return s.find_first_not_of(' ') == std::string::npos; }

// RD-e: a default is a plain value, or today's date in a D field, or the
// current date and time in a T field. The words mean the engine's own DATE()
// and DATETIME(), read through the one clock a statement pins.
bool now_expression(char type, const std::string& word, std::string& expression)
{
    if (type == 'D' && (word == "DATE()" || word == "TODAY()" || word == "CURRENT_DATE"))
        expression = "DATE()";
    else if (type == 'T' && (word == "DATETIME()" || word == "NOW()" || word == "CURRENT_TIMESTAMP"))
        expression = "DATETIME()";
    else
        return false;
    return true;
}

// The default as the field stores it. False with `error` when it cannot be.
// `rule` is the constraint the default belongs to; it need not be bound yet.
bool resolve_default(xbase::DbArea& area, int field1, const dottalk::constraints::FieldConstraint& rule,
                     std::string& value, std::string& error)
{
    const std::string& text = *rule.default_value;
    const auto& field = area.fields()[static_cast<std::size_t>(field1 - 1)];
    const char type = static_cast<char>(std::toupper(static_cast<unsigned char>(field.type)));
    if (type == 'M' || type == 'G' || type == 'P' || type == 'W' ||
        xbase::is_x64_blob_field(area, field1)) {
        error = "a DEFAULT on a memo field is not applied yet; give the field a value";
        return false;
    }
    value = text;
    std::string expression;
    if (now_expression(type, up_trim(text), expression)) {
        const auto compiled = dottalk::expr::compile_where(expression);
        if (!compiled) { error = compiled.error; return false; }
        try {
            const dottalk::TupleRow no_row;
            value = compiled.program->evalString(dottalk::exprglue::make_record_view(no_row));
        } catch (const std::exception& ex) {
            error = ex.what();
            return false;
        }
    }
    if (type == 'D') {
        value = sqlsel::iso_date_to_dtos(value);
    } else if (type == 'T') {
        std::string why;
        if (sqlsel::iso_datetime_to_stamp(value, why) == sqlsel::IsoDatetime::Refused) { error = why; return false; }
    } else if (type == 'C' && value.size() > static_cast<std::size_t>(field.length)) {
        error = "it is longer than the field (" + std::to_string(field.length) + ")";
        return false;
    }
    if (!dottalk::fieldstore::validate_and_normalize(area, field1, value, error)) return false;
    // The rule's own range, list and pattern apply to its default too.
    return dottalk::constraints::validate_value_against(rule, area, field1, value, error);
}

} // namespace

namespace dottalk::newrow {

Rules Rules::load(xbase::DbArea& area)
{
    Rules out;
    if (!area.isOpen()) return out;
    const dottalk::constraints::rules::SnapshotScope one_rule_set;
    std::set<std::string> numbered{"SID"};
    bool numbered_known = false;

    const int n = static_cast<int>(area.fields().size());
    for (int field1 = 1; field1 <= n; ++field1) {
        const auto c = dottalk::constraints::rules::constraint_for_field(area, field1);
        if (area.isAutoIncField(field1)) continue;   // numbered by the file; no REQUIRED, no DEFAULT
        if (!c || (!c->required && !c->default_value)) continue;
        if (!numbered_known) {
            for (const auto& f : unique_reg::list_unique_fields(area)) numbered.insert(up_trim(f));
            numbered_known = true;
        }
        Field f;
        f.field1 = field1;
        f.name = area.fields()[static_cast<std::size_t>(field1 - 1)].name;
        const std::string upper = up_trim(f.name);
        f.required = c->required && numbered.count(upper) == 0;
        f.message = c->message;
        // A PRIMARY key is numbered, never given a fixed value.
        if (c->default_value && up_trim(unique_reg::primary_field(area)) != upper) {
            std::string value;
            if (resolve_default(area, field1, *c, value, f.fill_error))
                f.fill = std::move(value);
            else if (f.fill_error.empty())
                f.fill_error = "the value cannot be stored";
        }
        if (f.required || f.fill || !f.fill_error.empty()) out.fields_.push_back(std::move(f));
    }
    return out;
}

bool default_fits(xbase::DbArea& area, int field1, const dottalk::constraints::FieldConstraint& c, std::string& error)
{
    std::string value;
    return !c.default_value || resolve_default(area, field1, c, value, error);
}

std::string column_def(char type, const std::string& default_value)
{
    if (blank(default_value)) return {};
    const std::string word = up_trim(default_value);
    std::string expression;
    switch (type) {
    case 'N': case 'F': case 'I': case 'B': case 'Y':
        return default_value;
    case 'L':
        return word == "T" || word == ".T." || word == "Y" || word == "TRUE" || word == "1" ? "1" : "0";
    case 'D':
    case 'T':
        if (now_expression(type, word, expression)) return type == 'D' ? "CURRENT_DATE" : "CURRENT_TIMESTAMP";
        break;
    default:
        break;
    }
    std::string out = "'";
    for (const char ch : default_value) { out += ch; if (ch == '\'') out += ch; }
    return out + "'";
}

bool Rules::complete(Row& row, std::vector<int>& filled, std::string& error) const
{
    for (const auto& f : fields_) {
        if (row.values.count(f.field1) != 0 || row.nulls.count(f.field1) != 0) continue;
        if (!f.fill_error.empty()) {
            error = f.name + ": its DEFAULT cannot be used: " + f.fill_error;
            return false;
        }
        if (!f.fill) continue;
        row.values[f.field1] = *f.fill;
        filled.push_back(f.field1);
    }
    std::string missing;   // every empty REQUIRED field, so one refusal names them all
    for (const auto& f : fields_) {
        if (!f.required) continue;
        const auto v = row.values.find(f.field1);
        if (row.nulls.count(f.field1) == 0 && v != row.values.end() && !blank(v->second)) continue;
        missing += (missing.empty() ? std::string() : "; ") + f.name + ": a value is required" +
                   (f.message.empty() ? std::string() : " (" + f.message + ")");
    }
    if (missing.empty()) return true;
    error = std::move(missing);
    return false;
}

} // namespace dottalk::newrow
