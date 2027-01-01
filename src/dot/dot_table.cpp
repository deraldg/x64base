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
#include "dot/dot_memo.hpp"
#include "dot/dot_minidb.hpp"
#include "dot/dot_query.hpp"
#include "xbase.hpp"

#include <algorithm>
#include <chrono>
#include <exception>
#include <thread>

namespace dottalk::dot {
namespace {

namespace tw = cli::temporary_workspace;

xbase::DbArea& area_of(const std::string& table)
{
    xbase::DbArea* area = tw::find_table(tw::current(), table);
    if (!area) throw Error{"SQL_42S02", table, 0};   // the caller has opened it
    return *area;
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

LayoutRef layout_of(const std::string& table)
{
    const xbase::DbArea& area = area_of(table);
    auto out = std::make_shared<TableLayout>();
    out->table = table;
    for (const auto& field : area.fields()) {
        out->columns.push_back(upper(field.name));
        out->types += field.type;
    }
    for (const int field1 : area.primaryKeyFields()) out->keys.push_back(static_cast<std::size_t>(field1 - 1));
    if (out->keys.empty()) raise(Message::DotTableNoKey, {{"table", table}});
    return out;
}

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

Value TableRow::memo(const std::string& name)
{
    const Value* value = field(name);
    if (!value) raise(Message::DotMember, {{"kind", layout_->table}, {"name", name}});
    return memo_object(name, layout_->types[static_cast<std::size_t>(value - fields_.data())], *value);
}

void TableRow::set(const std::string& name, Value v)
{
    Value* place = field(name);
    if (!given_.empty()) given_[static_cast<std::size_t>(place - fields_.data())] = true;
    *place = std::move(v);
}

// The record that was read. Its key alone is not enough: SQLSEL compares text
// without regard to case. A row that the transaction adds has no key yet.
std::string TableRow::where() const
{
    std::string out = " WHERE ";
    for (const std::size_t k : layout_->keys)
        if (const Value key = cell(columns_[k], read_, k); !is_null(key)) out += layout_->columns[k] + " = " + literal(key) + " AND ";
        else out += "EMPTY(" + layout_->columns[k] + ") AND ";
    return out + "RECNO() = " + std::to_string(record_);
}

bool TableRow::unchanged() const
{
    if (adding_) return true;   // nobody else has it
    const sqlsel::QueryResult now = select_rows("SELECT * FROM " + layout_->table + where());
    return now.rows.size() == 1 && now.rows[0].values == read_.values && now.rows[0].cell_kinds == read_.cell_kinds;
}

// An UPDATE or DELETE of this row, refused when it is not as it was read.
void TableRow::write(const std::string& sql)
{
    bool changed = false;
    std::exception_ptr unread;   // another program's commit can refuse the read: SQLSEL
                                 // must end its transaction first, then this error goes on
    const auto result = transaction::write(sql + where(), [&] {
        try { changed = !unchanged(); } catch (const Error&) { unread = std::current_exception(); }
        return changed || unread ? layout_->table : std::string();
    });
    if (unread) std::rethrow_exception(unread);
    if (!changed && result.has_error()) refuse(result.diagnostics, sql);
    if (changed || (result.affected != 1 && !adding_)) raise(Message::DotRowChanged, {{"table", layout_->table}});
}

void TableRow::need_stored(const char* word) const
{
    if (state_ == State::Gone) raise(Message::DotRowChanged, {{"table", layout_->table}});
    if (state_ == State::New) raise(Message::DotContext, {{"word", word}, {"context", message(Message::DotBeforeSave)}});
}

// ---- in a transaction -----------------------------------------------------------------

void TableRow::join()
{
    if (!transaction::open() || before_) return;
    before_ = std::make_unique<Before>(Before{columns_, read_, record_, state_});
    transaction::join(weak_from_this());
}

void TableRow::join_if_new()
{
    if (!sqlsel::transaction_active()) return;
    if (!sqlsel::transaction_adds(area_of(layout_->table), record_)) return;
    join();
    if (before_) before_->state = State::Gone;   // if it is rolled back, there is no such row
    adding_ = true;
    workspace_ = tw::current();
}

// Shows what is stored now, after a write. The write is done, so this is never an
// error: a program that tries a failed Save() again would write twice. Another
// program's commit can refuse the read for a moment.
void TableRow::read_again()
{
    state_ = State::Gone;   // unless it can be read: the next Save() refuses, and writes nothing
    const auto give_up = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    do {
        try {
            sqlsel::QueryResult now = select_rows("SELECT * FROM " + layout_->table + " WHERE RECNO() = " + std::to_string(record_));
            // A record of another program can have this number meanwhile. The new rows come last.
            if (now.rows.size() == 1 || (adding_ && !now.rows.empty())) take(now.columns, std::move(now.rows.back()));
            return;
        } catch (const Error&) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    } while (std::chrono::steady_clock::now() < give_up);
}

// Now the row has its number in the table and its key.
void TableRow::committed(const std::vector<dottalk::rowkeys::MintedRow>& added)
{
    before_.reset();
    if (!std::exchange(adding_, false) || state_ == State::Gone) return;
    tw::Entered back;
    const bool away = tw::current() != workspace_ && tw::visit(workspace_, back);
    state_ = State::Gone;   // unless it is found
    try {
        const std::string& path = area_of(layout_->table).filename();
        for (const auto& row : added)
            if (row.staged == record_ && row.path == path) {
                record_ = row.recno;
                read_again();
                break;
            }
    } catch (const Error&) {}   // the transaction is saved: the next use of the row will say what is wrong
    if (away) tw::go_back(back);
}

void TableRow::rolled_back() noexcept
{
    adding_ = false;
    if (!before_) return;
    columns_ = std::move(before_->columns);
    read_ = std::move(before_->read);
    record_ = before_->record;
    state_ = before_->state;
    before_.reset();
}

// A field as SQL. The bytes of a BLOB are written as X'0A1B', and a minidb fits there.
std::string TableRow::stored(std::size_t i) const
{
    const Value& value = fields_[i];
    if (layout_->types[i] != 'W' || is_null(value)) return literal(value, "Save( )");
    const auto* text = std::get_if<std::string>(&value);
    const auto* object = std::get_if<ObjectRef>(&value);
    const auto* db = object ? dynamic_cast<const MiniDb*>(object->get()) : nullptr;
    if (!text && !db) wrong_kind("Save( )", value);
    std::string out = "X'";
    for (const unsigned char c : text ? *text : db->payload()) {
        out += "0123456789ABCDEF"[c >> 4];
        out += "0123456789ABCDEF"[c & 15];
    }
    return out + "'";
}

void TableRow::save()
{
    if (state_ == State::New) return insert();
    need_stored("Save()");
    std::string set;
    for (std::size_t i = 0; i < fields_.size(); ++i)
        if (!same(fields_[i], cell(columns_[i], read_, i)))
            set += (set.empty() ? "" : ", ") + layout_->columns[i] + " = " + stored(i);
    if (set.empty()) {
        if (!unchanged()) raise(Message::DotRowChanged, {{"table", layout_->table}});
        return;
    }
    write("UPDATE " + layout_->table + " SET " + set);
    join();
    read_again();   // what is stored may differ from what was given: a number is rounded to its column
}

void TableRow::insert()
{
    std::string names, values;
    for (std::size_t i = 0; i < fields_.size(); ++i) {
        if (!given_[i]) continue;
        names += (names.empty() ? "" : ", ") + layout_->columns[i];
        values += (values.empty() ? "" : ", ") + stored(i);
    }
    if (names.empty()) { names = layout_->columns[0]; values = "DEFAULT"; }

    dottalk::rowkeys::minted_rows_arm();
    const auto result = transaction::write("INSERT INTO " + layout_->table + " (" + names + ") VALUES (" + values + ")");
    const auto minted = dottalk::rowkeys::minted_rows_take();
    if (result.has_error()) refuse(result.diagnostics, names);
    if (const std::uint64_t added = sqlsel::transaction_last_new_row(area_of(layout_->table))) {
        join();
        adding_ = true;
        workspace_ = tw::current();
        record_ = added;
        read_again();
        return;
    }
    const std::string mine = upper(area_of(layout_->table).logicalName());
    for (const auto& row : minted) {
        if (upper(row.table) != mine) continue;
        record_ = row.recno;
        read_again();
        return;
    }
}

void TableRow::remove()
{
    need_stored("Delete()");
    write("DELETE FROM " + layout_->table);
    join();
    state_ = State::Gone;
}

TableRowRef stored_row(const LayoutRef& layout, const TupleColumns& columns, const TupleRow& row)
{
    auto out = std::make_shared<TableRow>(layout, columns, row);
    out->join_if_new();
    return out;
}

TableRowRef TableRows::at(std::size_t index) const { return stored_row(layout, rows.columns, rows.rows[index]); }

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
        if (all) return stored_row(layout, found.columns, row);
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
