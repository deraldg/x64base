// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: typed column batches and the shared batch evaluator (columnar lane C2c, CG-1)
// project: project.x64base.runtime
// lane: columnar_storage
// owner: member.derald
// status: supported
#pragma once
// Columnar step 2, CG-1 (DQ-0245; owner "Accept all, start CG-1",
// 2026-12-21 3:11 PM PT, rulings CG-a..CG-f). THE SHARED BATCH EVALUATOR.
//
// Vectorized execution (MonetDB/X100, Boncz, Zukowski and Nes, CWI, CIDR
// 2005; DuckDB's vectors and selection vectors, MIT): instead of asking
// "does this row pass?" once per row through the general evaluator, a
// predicate or an arithmetic expression runs over a whole BATCH of typed
// values at once, and the rows that pass are kept as a list of their
// positions in the batch (a selection list), never copied.
//
// One evaluator, two feeders (ruling CG-d):
//   - the column copy (.xcol) fills a TypedBatch from one 8,192-row block
//     (cli::xcol::BlockValues), today: SQLSEL aggregates (try_xcol_aggregate)
//     and, in CG-2, GROUP BY;
//   - Rangefinder step 4e will fill the same TypedBatch from the row file's
//     blocks (the bulk layer's RowSource), so FOR commands share these rules.
//
// The rules are the ones the row-at-a-time paths already have, so an answer
// never changes (rulings C2b-d, CG-b):
//   - batch_verdicts gives, for every row, exactly what zone_verdict gives
//     for that row alone (mn == mx == the row's value): a row whose WHERE
//     field cell is not a number the copy holds (NULL, blank, '1e5'), or a
//     term the zone rules never decide (text, opaque), is Defer;
//   - BatchNumeric computes what SQLSEL's PreparedNumeric computes for a row
//     (sqlsel_statement.cpp): + - * / over N/F fields and number literals,
//     x / 0 is 0, a blank field reads 0. A NULL operand, or a cell the copy
//     does not hold as a number and that is not blank, is not answered here.
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace xbase { class DbArea; }

namespace dottalk::expr {

struct BoundPredicate;
struct Expr;

// One column of a batch. kind 'N': 8-byte doubles (N/F as the copy stores
// them); 'D': 8 ASCII digits YYYYMMDD; 'C': fixed-width text of `width`
// bytes. status per row: 0 value, 1 NULL, anything else "not a value this
// batch holds" (the copy's blank / not-a-number).
struct BatchColumn {
    int field1 = 0;
    char kind = 'N';
    std::uint32_t width = 8;
    const unsigned char* values = nullptr;
    const unsigned char* status = nullptr;
};

struct TypedBatch {
    std::uint64_t first = 0;             // record number of row 0
    std::uint32_t rows = 0;
    const unsigned char* deleted = nullptr;   // 1 = deleted row (may be null: none)
    std::vector<BatchColumn> columns;

    const BatchColumn* column(int field1) const {
        for (const auto& c : columns) if (c.field1 == field1) return &c;
        return nullptr;
    }
};

// The number a 'N' or 'D' cell holds (D: YYYYMMDD as a number).
double batch_number(const BatchColumn& c, std::uint32_t row);

// Per row: 0 False, 1 True, 2 Defer -- zone_verdict's answer for that row
// alone. `out` is resized to batch.rows.
void batch_verdicts(const BoundPredicate& bp, const TypedBatch& batch, std::vector<std::uint8_t>& out);

// The selection list of a batch: the live (not deleted) rows the WHERE takes,
// in row order. bp == nullptr takes every live row. Stops at the first live
// row the WHERE defers: returns false with *deferred = that row; `selection`
// then holds the rows taken before it.
bool select_batch(const BoundPredicate* bp, const TypedBatch& batch,
                  std::vector<std::uint32_t>& selection, std::uint32_t* deferred);

// An aggregate argument of + - * / over N/F fields and number literals,
// prepared once against the table (alias.field binds when the part before
// the dot is one of `qualifiers`, upper-case; bare names always bind).
class BatchNumeric {
public:
    BatchNumeric();
    ~BatchNumeric();
    BatchNumeric(BatchNumeric&&) noexcept;
    BatchNumeric& operator=(BatchNumeric&&) noexcept;

    // False (with why) when the expression is anything else.
    bool prepare(const Expr* e, const xbase::DbArea& area,
                 const std::vector<std::string>& qualifiers, std::string* why);
    // Distinct 1-based fields it reads, first seen first.
    const std::vector<int>& fields() const;

    // Is this non-value cell blank? (record number, field1). The row path
    // reads a blank field as 0; anything else stops the batch.
    using BlankCheck = std::function<bool(std::uint64_t recno, int field1)>;

    // The value of each selected row, appended to `out` in selection order.
    // round_as_text: each value is passed through std::to_string and read
    // back with std::stod, as SQLSEL's row path stores a computed argument
    // as text before an aggregate reads it (ruling CG-c). False (with why,
    // naming field and record) when a row cannot be answered here.
    bool compute(const TypedBatch& batch, const std::vector<std::uint32_t>& selection,
                 const BlankCheck& blank, bool round_as_text,
                 std::vector<double>& out, std::string* why) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace dottalk::expr
