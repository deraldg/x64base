// @dottalk.file v1
// subsystem: dot
// layer: header
// owns: the rows behind classes over a table
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

// Rules DL61 to DL64 of the Dot language reference. Every read is a SELECT and
// every write an INSERT, UPDATE or DELETE of SQLSEL, so rules, keys, locks and the
// write-ahead log work as for every other program. The table must be open in the
// current workspace.
#pragma once

#include "dot/dot_transaction.hpp"
#include "dot/dot_value.hpp"
#include "sqlsel/query_result.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace dottalk::dot {

// The columns of a table and its primary key, as they are now.
struct TableLayout {
    std::string table;
    std::vector<std::string> columns;   // upper case
    std::string types;                  // the letter of each column
    std::vector<std::size_t> keys;      // places in `columns`, in key order
};
using LayoutRef = std::shared_ptr<const TableLayout>;

// A copy of one row, or a new row. save() writes the fields that were changed.
class TableRow final : public transaction::Member, public std::enable_shared_from_this<TableRow> {
public:
    TableRow(LayoutRef layout, const TupleColumns& columns, TupleRow row);   // use stored_row()
    explicit TableRow(LayoutRef layout);   // a new one, with the defaults of the table

    const TableLayout& layout() const { return *layout_; }
    std::uint64_t record() const { return record_; }   // 0: it is not stored yet
    void join_if_new();   // a row that the open transaction will add
    Value* field(const std::string& name);   // null: no such field
    void set(const std::string& name, Value v);
    Value memo(const std::string& name);
    void save();
    void remove();
    void committed(const std::vector<dottalk::rowkeys::MintedRow>& added) override;
    void rolled_back() noexcept override;

private:
    enum class State { New, Stored, Gone };

    LayoutRef layout_;
    TupleColumns columns_;
    TupleRow read_;                  // as it was read, to see whether someone changed it
    std::uint64_t record_ = 0;
    std::vector<Value> fields_;
    std::vector<bool> given_;        // for a new row: the fields the program set
    State state_ = State::New;

    // While a transaction is open that changed this row: how it was before. The
    // fields keep the values of the program when it is rolled back.
    struct Before { TupleColumns columns; TupleRow read; std::uint64_t record; State state; };
    std::unique_ptr<Before> before_;
    bool adding_ = false;            // record_ is the number of a new row until the commit
    std::uint64_t workspace_ = 0;    // where it is added

    void take(const TupleColumns& columns, TupleRow row);
    void insert();
    std::string stored(std::size_t i) const;
    void join();
    void read_again();
    std::string where() const;
    bool unchanged() const;
    void write(const std::string& sql);
    void need_stored(const char* word) const;
};
using TableRowRef = std::shared_ptr<TableRow>;

struct TableRows {
    LayoutRef layout;
    sqlsel::QueryResult rows;
    TableRowRef at(std::size_t index) const;
};

TableRowRef stored_row(const LayoutRef& layout, const TupleColumns& columns, const TupleRow& row);
LayoutRef layout_of(const std::string& table);   // the table is open in the current workspace
TableRowRef find_row(const std::string& table, const std::vector<Value>& key);   // null: there is none
std::shared_ptr<TableRows> all_rows(const std::string& table);                   // in key order
TableRowRef new_row(const std::string& table);

} // namespace dottalk::dot
