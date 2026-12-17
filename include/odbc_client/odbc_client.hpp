// @dottalk.file v1
// subsystem: odbc_client
// layer: header
// owns: odbc_client
// project: project.x64base.runtime
// lane: odbc_client
// owner: member.derald
// status: experimental
//
// The ODBC client adapter (AIF-205, ODBC client lane, step C0): dottalkpp as an ODBC
// *client* that reads other databases. The reverse of the x64base ODBC driver
// in bindings/odbc. Design and the owner's rulings OC-a..OC-l:
// docs/maintenance/X64BASE_ODBC_CLIENT_SCOPING_V1.md.
//
// This header keeps sql.h / sqlext.h out of every other translation unit, the
// same way include/sqlite/sqlite_adapter.hpp keeps sqlite3.h out (ruling OC-b).
//
// Two halves:
//   - PORTABLE: connection-string handling, the read-only statement check
//     and the SQL -> x64 type map. No ODBC headers, unit-tested on any build.
//   - LIVE: the driver manager (Windows odbc32, unixODBC elsewhere). Built
//     only when DOTTALK_HAVE_ODBC=1; otherwise available() is false and every
//     live call fails with a message that names the missing piece.
//
// Read-only (ruling OC-c) is enforced twice: Connection::open() sets
// SQL_ATTR_ACCESS_MODE = SQL_MODE_READ_ONLY before connecting, and
// Connection::query() refuses any text read_only_statement() rejects before it
// reaches the driver. Secrets (ruling OC-e) never pass through this header as
// text the caller logs: mask_conn_string() is the only form that may be shown.

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace odbc_client {

// --- connection strings (portable) ---------------------------------------------

struct ConnPair {
    std::string key;     // as written
    std::string value;   // braces removed
};

// Splits "K=V;K={V;with;semicolons};..." into pairs. Keys are trimmed; a value
// in braces keeps its inner text ("}}" is a literal "}"). Returns false, with
// err, on an unterminated brace or an empty key.
bool parse_conn_string(const std::string& text, std::vector<ConnPair>& out, std::string& err);

// Joins pairs back into a connection string. A value holding ';', '{', '}' or
// leading/trailing blanks is written in braces.
std::string join_conn_string(const std::vector<ConnPair>& pairs);

// True when a key carries a secret: PWD, PASSWORD, and any key containing
// PASSWORD, SECRET or TOKEN (case-insensitive). Ruling OC-e refuses these in
// anything the user types; the secret only ever comes from the credential store.
bool is_secret_key(const std::string& key);

// True for keys that make a driver write the connection string somewhere
// (SAVEFILE writes a File DSN, password included). Refused like a secret.
bool is_persisting_key(const std::string& key);

// The connection string with every secret value replaced by "***".
std::string mask_conn_string(const std::string& text);

// Case-insensitive lookup; "" when absent.
std::string conn_value(const std::vector<ConnPair>& pairs, const std::string& key);

// Fail-safe local test for the network switch (ruling OC-e): true only when the
// driver name is one of the file-based drivers we know read local files
// (SQLite, Access, Excel, Text/CSV, dBASE, Visual FoxPro, Paradox, x64base).
// Every other driver, including any server driver, counts as network.
bool driver_reads_local_files(const std::string& driver_name);

// --- read-only statement check (portable) ----------------------------------------

// Accepts exactly one statement that starts with SELECT, WITH, VALUES, or an
// opening parenthesis before one of those. Refuses:
//   - a second statement (a ';' outside quotes/comments, other than trailing),
//   - any of INSERT UPDATE DELETE MERGE UPSERT REPLACE INTO CREATE ALTER DROP
//     TRUNCATE RENAME GRANT REVOKE DENY EXEC EXECUTE CALL DO LOCK COPY LOAD
//     ATTACH DETACH PRAGMA SET COMMIT ROLLBACK BEGIN as a word outside quotes,
//     identifiers in [], "" or `` and comments (so SELECT ... INTO and
//     WITH x AS (DELETE ...) are refused, and so is FOR UPDATE).
// The scanner understands '...' (with ''), "...", [...], `...`, -- and /* */.
// On refusal, `why` says which word or rule refused it.
bool read_only_statement(const std::string& sql, std::string& why);

// --- SQL type -> x64 field (portable; ruling OC-d) --------------------------------

struct LandType {
    bool ok{true};
    char type{'C'};     // C N I B Y D T L M W
    int  len{0};        // C and N width; 0 where the type has a fixed width
    int  dec{0};        // N decimals
    std::string note;   // why refused, or a remark ("UTC", "code page")
    std::string text() const;  // "C(40)", "N(20,0)", "M", "refused"
};

// sql_type is the ODBC SQL type code from SQLColumns DATA_TYPE / SQLDescribeCol;
// column_size and decimal_digits as the driver reports them (column_size 0 or
// negative means unknown/unbounded); type_name is the driver's own name
// (MONEY, SMALLMONEY and DATETIMEOFFSET are recognised by name).
LandType land_type(int sql_type, long long column_size, int decimal_digits,
                   const std::string& type_name);

// A number as a driver sent it, made readable: ".5" -> "0.5", "-.25" -> "-0.25"
// (our own x64base driver and some others leave out the leading zero). Any
// other text is returned unchanged. Applied to numeric columns on fetch (C1).
std::string tidy_number_text(const std::string& text);

// True for the ODBC SQL type codes that hold numbers (DECIMAL, NUMERIC,
// FLOAT, REAL, DOUBLE, the integers, BIT is NOT included).
bool is_numeric_sql_type(int sql_type);

// --- live: the driver manager ------------------------------------------------------

// True when this build links an ODBC driver manager.
bool available();
// "Windows ODBC Driver Manager (odbc32)", "unixODBC", or why there is none.
std::string driver_manager_name();

struct DriverEntry { std::string name; std::string attributes; };
struct DsnEntry    { std::string name; std::string driver; bool system{false}; };

bool list_drivers(std::vector<DriverEntry>& out, std::string& err);
bool list_dsns(std::vector<DsnEntry>& out, std::string& err);

struct Column {
    std::string name;
    int sql_type{0};
    std::string type_name;   // from SQLColAttribute(SQL_DESC_TYPE_NAME) when given
    long long size{0};
    int digits{0};
    int nullable{2};         // 0 no, 1 yes, 2 unknown
};

struct Cell {
    bool null{false};
    std::string text;        // UTF-8; binary as 0x... hex
};

using Row = std::vector<Cell>;

struct TableEntry { std::string catalog, schema, name, type; };

struct ColumnEntry {
    std::string table;
    std::string name;
    int sql_type{0};
    std::string type_name;
    long long size{0};
    int digits{0};
    int nullable{2};
};

struct IndexEntry {
    std::string name;
    bool unique{false};
    std::vector<std::string> columns;   // in key order
};

class Connection {
public:
    Connection();
    ~Connection();
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;

    // Connects with SQL_DRIVER_NOPROMPT after setting read-only access mode
    // and a login timeout. `conn` may carry a secret; it is not kept.
    bool open(const std::string& conn, std::string& err);
    void close() noexcept;
    bool is_open() const noexcept;

    // SQLGetInfo text after open (empty when the driver does not say).
    std::string dbms_name() const;
    std::string dbms_version() const;
    std::string driver_name() const;
    std::string driver_version() const;
    // SQLGetConnectAttr(SQL_ATTR_ACCESS_MODE) after open: true when the driver
    // reports read-only. Many drivers ignore the request; our own check stands.
    bool driver_reports_read_only() const;

    bool tables(const std::string& schema, const std::string& pattern,
                std::vector<TableEntry>& out, std::string& err);
    bool columns(const std::string& schema, const std::string& table,
                 std::vector<ColumnEntry>& out, std::string& err);

    // SQLPrimaryKeys: the key columns in key order. A driver that does not
    // support it gives an empty list and err set; callers treat that as
    // "not reported", not as a failure (step C1).
    bool primary_keys(const std::string& schema, const std::string& table,
                      std::vector<std::string>& out, std::string& err);
    // SQLStatistics (SQL_INDEX_ALL, SQL_QUICK): the table's indexes; the
    // table-statistics row is skipped. Same "not reported" rule.
    bool indexes(const std::string& schema, const std::string& table,
                 std::vector<IndexEntry>& out, std::string& err);
    // SQL_IDENTIFIER_QUOTE_CHAR applied to each dot-separated part
    // ("dbo.Order Details" -> "dbo"."Order Details"); a driver that quotes
    // nothing gets the name back as written. A part that already holds the
    // quote character is refused (err set, returns "").
    std::string quote_identifier(const std::string& name, std::string& err) const;
    // Runs a read-only statement (refused by read_only_statement() first).
    // Calls on_columns once, then on_row for up to max_rows rows; sets
    // truncated when more rows were waiting. max_rows 0 = no cap.
    bool query(const std::string& sql, std::size_t max_rows,
               const std::function<void(const std::vector<Column>&)>& on_columns,
               const std::function<void(const Row&)>& on_row,
               bool& truncated, std::string& err);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// --- credential store (ruling OC-e) ---------------------------------------------------

// Target names: 1..64 of A-Z a-z 0-9 . _ -
bool valid_cred_target(const std::string& target);

// Windows: the Credential Manager, generic credential "x64base odbc <target>",
// persisted for the local machine (visible in Control Panel and `cmdkey /list`).
// Elsewhere: <state>/creds/<target>.cred, mode 0600, where <state> is
// $X64BASE_ODBC_STATE or ~/.local/share/x64base/odbc.
std::string cred_store_name();
bool cred_save(const std::string& target, const std::string& user, const std::string& secret, std::string& err);
bool cred_load(const std::string& target, std::string& user, std::string& secret, std::string& err);
bool cred_delete(const std::string& target, std::string& err);
bool cred_list(std::vector<std::string>& targets, std::string& err);

// Overwrites the string's bytes before clearing it.
void wipe(std::string& s) noexcept;

} // namespace odbc_client
