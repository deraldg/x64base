// @dottalk.file v1
// subsystem: dot
// layer: source
// owns: the rows behind classes over a table
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

#include "dot/dot_table.hpp"

#include "cli/new_row.hpp"
#include "cli/row_key_plan.hpp"
#include "cli/sqlsel_statement.hpp"
#include "cli/temporary_workspace.hpp"
#include "dot/dot_query.hpp"
#include "xbase.hpp"

#include <algorithm>
#include <exception>

namespace dottalk::dot {
namespace {

namespace tw = cli::temporary_workspace;

xbase::DbArea& area_of(const std::string& table)
{
    xbase::DbArea* area = tw::find_table(tw::current(), table);
    if (!area) throw Error{"SQL_42S02", table, 0};   // the caller has opened it
    return *area;
}

LayoutRef layout_of(const std::string& table)
{
    const xbase::DbArea& area = area_of(table);
    auto out = std::make_shared<TableLayout>();
    out->table = table;
    for (const auto& field : area.fields()) out->columns.push_back(upper(field.name));
    for (const int field1 : area.primaryKeyFields()) out->keys.push_back(static_cast<std::size_t>(field1 - 1));
    if (out->keys.empty()) raise(Message::DotTableNoKey, {{"table", table}});
    return out;
}

bool same(const Value& a, const Value& b)
{
    if (is_null(a) || is_null(b)) return is_null(a) && is_null(b);
    if (!(is_number(a) && is_number(b)) && a.index() != b.index()) return false;
    return is_true(compare("=", a, b));
}

// Whether a value of this kind can be the key of such a column. Dot converts nothing.
bool fits(char type, const Value& v)
{
    switch (type) {
    case 'N': case 'F': case 'I': case 'Y': case 'B': return is_number(v);
    case 'C': case 'V': return std::holds_alternative<std::string>(v);
    case 'D': return std::holds_alternative<Date>(v);
    case 'T': return std::holds_alternative<DateTime>(v);
    case 'L': return std::holds_alternative<bool>(v);
    default: return true;
    }
}

} // namespace

TableRow::TableRow(LayoutRef layout, const TupleColumns& columns, TupleRow row) : layout_(std::move(layout))
{
    take(columns, std::move(row));
}

TableRow::TableRow(LayoutRef layout)
    : layout_(std::move(layout)), fields_(layout_->columns.size()), given_(layout_->columns.size())
{
    // What the defaults are is shown; save() leaves them to INSERT, which fills them
    // in by the same rules.
    xbase::DbArea& area = area_of(layout_->table);
    dottalk::newrow::Row row;
    std::vector<int> filled;
    std::string missing;   // a required field without a value: save() will say so
    (void)dottalk::newrow::Rules::load(area).complete(row, filled, missing);
    TupleRow one;
    one.values.resize(1);
    for (const auto& [field1, text] : row.values) {
        const auto at = static_cast<std::size_t>(field1 - 1);
        TupleColumn column;
        column.ftype = area.fields()[at].type;
        one.values[0] = text;
        fields_[at] = cell(column, one, 0);
    }
}

void TableRow::take(const TupleColumns& columns, TupleRow row)
{
    columns_ = columns;
    read_ = std::move(row);
    record_ = read_.fragments.empty() ? 0 : read_.fragments.front().recno;
    fields_.clear();
    for (std::size_t i = 0; i < columns_.size(); ++i) fields_.push_back(cell(columns_[i], read_, i));
    state_ = State::Stored;
}

Value* TableRow::field(const std::string& name)
{
    const auto found = std::find(layout_->columns.begin(), layout_->columns.end(), name);
    return found == layout_->columns.end() ? nullptr : &fields_[static_cast<std::size_t>(found - layout_->columns.begin())];
}

void TableRow::set(const std::string& name, Value v)
{
    Value* place = field(name);
    if (state_ == State::New) given_[static_cast<std::size_t>(place - fields_.data())] = true;
    *place = std::move(v);
}

// The record that was read. Its key alone is not enough: SQLSEL compares text
// without regard to case.
std::string TableRow::where() const
{
    std::string out = " WHERE ";
    for (const std::size_t k : layout_->keys) out += layout_->columns[k] + " = " + literal(cell(columns_[k], read_, k)) + " AND ";
    return out + "RECNO() = " + std::to_string(record_);
}

bool TableRow::unchanged() const
{
    const sqlsel::QueryResult now = select_rows("SELECT * FROM " + layout_->table + where());
    return now.rows.size() == 1 && now.rows[0].values == read_.values && now.rows[0].cell_kinds == read_.cell_kinds;
}

// An UPDATE or DELETE of this row, refused when it is not as it was read.
void TableRow::write(const std::string& sql)
{
    bool changed = false;
    std::exception_ptr unread;   // another program's commit can refuse the read: SQLSEL
                                 // must end its transaction first, then this error goes on
    const auto result = sqlsel::dml_result(sql + where(), [&] {
        try { changed = !unchanged(); } catch (const Error&) { unread = std::current_exception(); }
        return changed || unread ? layout_->table : std::string();
    });
    if (unread) std::rethrow_exception(unread);
    if (!changed && result.has_error()) refuse(result.diagnostics, sql);
    if (changed || result.affected != 1) raise(Message::DotRowChanged, {{"table", layout_->table}});
}

void TableRow::need_stored(const char* word) const
{
    if (state_ == State::Gone) raise(Message::DotRowChanged, {{"table", layout_->table}});
    if (state_ == State::New) raise(Message::DotContext, {{"word", word}, {"context", message(Message::DotBeforeSave)}});
    if (state_ == State::Pending) raise(Message::DotContext, {{"word", word}, {"context", message(Message::DotBeforeCommit)}});
}

void TableRow::save()
{
    if (state_ == State::New) return insert();
    need_stored("Save()");
    std::string set;
    for (std::size_t i = 0; i < fields_.size(); ++i)
        if (!same(fields_[i], cell(columns_[i], read_, i)))
            set += (set.empty() ? "" : ", ") + layout_->columns[i] + " = " + literal(fields_[i]);
    if (set.empty()) {
        if (!unchanged()) raise(Message::DotRowChanged, {{"table", layout_->table}});
        return;
    }
    write("UPDATE " + layout_->table + " SET " + set);
    // What is stored may differ from what was given: a number is rounded to its column.
    sqlsel::QueryResult now = select_rows("SELECT * FROM " + layout_->table + " WHERE RECNO() = " + std::to_string(record_));
    if (now.rows.size() == 1) take(now.columns, std::move(now.rows[0]));
}

void TableRow::insert()
{
    std::string names, values;
    for (std::size_t i = 0; i < fields_.size(); ++i) {
        if (!given_[i]) continue;
        names += (names.empty() ? "" : ", ") + layout_->columns[i];
        values += (values.empty() ? "" : ", ") + literal(fields_[i]);
    }
    if (names.empty()) { names = layout_->columns[0]; values = "DEFAULT"; }

    const bool waits = sqlsel::transaction_active();
    dottalk::rowkeys::minted_rows_arm();
    const auto result = sqlsel::dml_result("INSERT INTO " + layout_->table + " (" + names + ") VALUES (" + values + ")");
    const auto minted = dottalk::rowkeys::minted_rows_take();
    if (result.has_error()) refuse(result.diagnostics, names);
    state_ = State::Pending;
    if (waits) return;

    const std::string mine = upper(area_of(layout_->table).logicalName());
    for (const auto& row : minted) {
        if (upper(row.table) != mine) continue;
        sqlsel::QueryResult now = select_rows("SELECT * FROM " + layout_->table + " WHERE RECNO() = " + std::to_string(row.recno));
        if (now.rows.size() == 1) take(now.columns, std::move(now.rows[0]));
        return;
    }
}

void TableRow::remove()
{
    need_stored("Delete()");
    write("DELETE FROM " + layout_->table);
    state_ = State::Gone;
}

TableRowRef TableRows::at(std::size_t index) const { return std::make_shared<TableRow>(layout, rows.columns, rows.rows[index]); }

TableRowRef find_row(const std::string& table, const std::vector<Value>& key)
{
    const LayoutRef layout = layout_of(table);
    if (key.size() != layout->keys.size())
        raise(Message::FuncParamCount, {{"name", "Find"}, {"expected", std::to_string(layout->keys.size())}, {"actual", std::to_string(key.size())}});
    const auto& fields = area_of(table).fields();
    std::string where;
    for (std::size_t i = 0; i < key.size(); ++i) {
        if (is_null(key[i])) return nullptr;   // no key is NULL
        if (!fits(fields[layout->keys[i]].type, key[i])) wrong_kind("Find( )", key[i]);
        where += (i ? " AND " : " WHERE ") + layout->columns[layout->keys[i]] + " = " + literal(key[i]);
    }
    const sqlsel::QueryResult found = select_rows("SELECT * FROM " + table + where);
    for (const TupleRow& row : found.rows) {   // more than one: text that differs only in case
        bool all = true;
        for (std::size_t i = 0; i < key.size(); ++i) all = all && same(key[i], cell(found.columns[layout->keys[i]], row, layout->keys[i]));
        if (all) return std::make_shared<TableRow>(layout, found.columns, row);
    }
    return nullptr;
}

std::shared_ptr<TableRows> all_rows(const std::string& table)
{
    auto out = std::make_shared<TableRows>();
    out->layout = layout_of(table);
    std::string order;
    for (const std::size_t k : out->layout->keys) order += (order.empty() ? " ORDER BY " : ", ") + out->layout->columns[k];
    out->rows = select_rows("SELECT * FROM " + table + order);
    return out;
}

TableRowRef new_row(const std::string& table) { return std::make_shared<TableRow>(layout_of(table)); }

} // namespace dottalk::dot
