// @dottalk.file v1
// subsystem: session
// layer: header
// owns: shared native SQL session (ODBC driver, x64base_sqld)
// project: project.x64base.odbc
// lane: AIF-203
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_ODBC_SPIKE_CONTRACT_V1
#pragma once
#include <cstdint>
#include "sqlsel/select_context.hpp"
#include "sqlsel/statement_result.hpp"
#include "xbase/code_page.hpp"
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace xbase { class DbArea; }
namespace x64odbc {
enum class Code { closed, invalid_handle, invalid_path, unsupported, io, conversion };
struct Error : std::runtime_error {
    Code code;
    Error(Code c, const std::string& message) : std::runtime_error(message), code(c) {}
};
using Cell = std::variant<std::monostate, std::int64_t, std::string>;
struct Row { std::uint64_t record; std::vector<Cell> cells; };
using Cursor = std::uint64_t;
// Catalog metadata for SQLTables / SQLColumns / SQLPrimaryKeys (ODBC-011).
// Read from the DBF header only: no rows are decoded, so a table whose column
// types SELECT cannot read yet (memo) still describes.
struct FieldInfo {
    std::string name;
    char type{};
    std::uint32_t length{};
    std::uint8_t decimals{};
    bool nullable{};   // the descriptor carries the stored-NULL flag
    bool primary{};    // the x64 header's durable PRIMARY designation
    // DQ-0149 K1: position 1..N in the primary key (one-field or composite),
    // 0 when not a part. `primary` stays the one-field key only, which is what
    // XWP 7.7a names a row by; a composite key is reported, not used, until K4.
    std::uint8_t key_seq{};
    // AIF-201 U5a: what the table's database STORES for this field (the
    // display catalog, cli/display_catalog_read.hpp). Empty when nothing is
    // stored; derived hints are not reported here.
    std::string caption;
    std::string help;
    bool autoinc{};           // a VFP or classic field declared AUTOINC: the table numbers it, and it is read-only
    std::string column_def;   // the field's DEFAULT rule in COLUMN_DEF form, "" for none (AIF-184 RD3)
};

// DQ-0149: one key no two rows may share, its fields in key order.
struct UniqueKey {
    std::string name;                  // "PRIMARY", or the UNIQUE key's own name
    std::vector<std::string> fields;
};

// AIF-201 / AIF-196 (XWP 1.1 META kind 6): every display hint DESCRIBE reports
// for one field, derived ones included, each with its provenance. The same
// reader DESCRIBE and the GUI use (describe_fields + the display catalog).
struct DisplayInfo {
    int ordinal{};
    std::string name;
    char type{};                    // facts, as DESCRIBE reports them
    unsigned length{}, decimals{};
    std::string caption, caption_prov, caption_msgid;
    std::string format, format_prov;
    int display_width{};
    std::string display_width_prov;
    std::string align, align_prov;
    bool hidden{};
    std::string hidden_prov;
    std::string help, help_prov;
    std::string domain;
    bool required{};                // AIF-184 RD3: a new row must be given a value
    std::string default_value;      // what it gets when none is given; empty = none
};

// Experimental native seam only, NOT an ODBC API or SQL executor. No mutations
// are exposed. Owns cursors; callers cannot access the underlying DbArea.
// Serialized calls only. Current fixtures use ASCII C and integral N fields.
class Session final {
public:
    // WM-7 (AIF-177, OW2): read_write is the connection string's opt-in
    // (ACCESS=READWRITE). Without it the session never opens a table for
    // writing and execute_dml refuses.
    explicit Session(const std::filesystem::path& root, bool read_write = false);
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    sqlsel::SelectResult execute_select(const std::string& sql);
    // WM-11 (AIF-177): for the last execute_select, one entry per result
    // column: the table the column is a plain field of, or empty (an
    // expression, a constant, or a statement over more than one table).
    // SQLColAttribute's SQL_DESC_BASE_TABLE_NAME, which .NET's
    // OdbcCommandBuilder and Access need to write a row back.
    const std::vector<std::string>& last_select_base_tables() const noexcept;
    // DQ-0243: the file of the first table the last execute_select read, or
    // empty. A column with no one source (an expression) is read in its page.
    const std::string& last_select_text_table() const noexcept;
    // AIF-201 U5b: for the last execute_select, one entry per result column:
    // the caption the column's database stores for the table field the column
    // copies (cli/display_catalog_read.hpp), or empty. Empty for an
    // expression, for a column renamed with AS, and when nothing is stored.
    // SQLColAttribute's SQL_DESC_LABEL; the column NAME never changes.
    const std::vector<std::string>& last_select_labels() const noexcept;
    // WM-7: one INSERT, UPDATE or DELETE in this connection's own DML context
    // (its own lock owner, buffers, journals and transaction). The statement's
    // own diagnostics come back; affected is the exact row count.
    // Refusals the session adds: a read-only session (TransactionState, the
    // driver reports 25006 before calling), a table that is not x64 (Unsupported,
    // OW10). A data root on a network share is written like a local one (WM-12).
    sqlsel::StatementResult execute_dml(const std::string& sql);
    // DQ-0243: how a table's C and V text is read (xbase/code_page.hpp), for a
    // client that sends Unicode text to compare with it. Throws as
    // describe_table does for a name that is no table here.
    xbase::codepage::TablePage text_page(const std::string& table) const;
    // The page of the table the statement names after UPDATE, FROM, INTO or JOIN;
    // nothing when it names none that opens, or several whose pages differ. Used by
    // the ODBC driver for its parameters and by x64base_sqld for its SQL text.
    std::optional<xbase::codepage::TablePage> statement_page(const std::string& sql) const;
    // WM-7b (AIF-177, s4.2). Manual-commit mode: the first DML statement with
    // no transaction open begins one in this connection's context; SELECTs
    // before it read committed truth. Turning manual mode off is the driver's
    // business (it commits first).
    void set_manual_commit(bool manual) noexcept;
    bool transaction_active() const noexcept;
    // Commit or roll back the open transaction. No transaction: an empty
    // success (ODBC: SQLEndTran with nothing open is a no-op).
    sqlsel::StatementResult end_transaction(bool commit);
    bool read_write() const noexcept;
    // Where this database's LMDB index envs live (<lmdb>/<table>.cdx.d). Empty =
    // derived: <data root>/lmdb, the data root being the nearest folder at or above
    // the database whose sys holds an engine SYS table. A database copied below
    // another data root (the cascade_app copy) keeps its envs elsewhere, so the
    // derived root would be someone else's envs; the caller names it (x64base_sqld
    // sqld.json "lmdb"). Call before the first statement.
    void set_lmdb_root(const std::filesystem::path& lmdb);
    std::filesystem::path lmdb_root() const;
    // True when the data root is a UNC path or a remote drive (OW12; a fact,
    // no longer a refusal since WM-12).
    bool remote_root() const noexcept;
    Cursor open_table(const std::string& name);
    bool fetch(Cursor cursor, Row& row);
    void close_cursor(Cursor cursor);
    // Base names of the simple-named *.dbf files directly under the data root,
    // spelled as on disk. Names a SELECT could not address are left out.
    std::vector<std::string> list_tables();
    // Header facts for one table; throws Error like open_table on a bad name.
    std::vector<FieldInfo> describe_table(const std::string& name);
    // The PRIMARY key first when there is one, then the UNIQUE keys by name.
    std::vector<UniqueKey> unique_keys(const std::string& name);
    std::vector<DisplayInfo> describe_display(const std::string& name);
    void disconnect() noexcept;
private:
    Cursor open_table_impl(const std::string& name, bool sql_types);
    xbase::DbArea* writable_table(const std::string& name);
    void refresh_tables();
    // WM-7c (s10): before a table is first read or written. False, with the
    // refusal text kept for the statement, when the table may not be used.
    bool settle_journal(const std::filesystem::path& path, const std::string& name);
    // WM-8b (s7.3): after a write table is opened. False, with the refusal
    // kept for the statement, when a bound index cannot be maintained.
    bool attach_indexes(xbase::DbArea& area, const std::string& name);
    // WM-8c (s7.3 rule 3): after a commit that reached its decision but did
    // not finish applying, mark every bound CNX for rebuild on its next open.
    void mark_indexes_after_partial_commit(const sqlsel::StatementResult& result);
    struct SysScope {
        explicit SysScope(const std::filesystem::path& sys, const std::filesystem::path& lmdb = {});
        ~SysScope();
        SysScope(const SysScope&) = delete;
        SysScope& operator=(const SysScope&) = delete;
        std::filesystem::path saved_;
        // WM-14: the lmdb flavor also points INDEXES and LMDB at this data
        // tree, where the CLI's init_defaults puts them, so a bound .cdx finds
        // its LMDB env. Unused (and left alone) in the nolmdb flavor.
        std::filesystem::path saved_indexes_, saved_lmdb_;
    };
    std::filesystem::path table_path(const std::string& name) const;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
// ODBC-015: widen each numeric result column to fit the values it holds. Both
// clients of the session call it once, before they describe a SELECT's columns.
void fit_numeric_columns(sqlsel::QueryResult& r);
// ODBC-016: the name a client sees for a result column. alias.field is shown as field.
std::string result_label(const std::string& name);
}
