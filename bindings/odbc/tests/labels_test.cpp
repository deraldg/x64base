// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: result-set column labels from the display catalog (SQL_DESC_LABEL)
// project: project.x64base.odbc
// lane: AIF-201
// owner: member.derald
// status: experimental
// AIF-201 U5b. Session::last_select_labels: a result column that is a plain
// copy of a table field, under that field's name, carries the caption the
// field's database stores; an AS alias, an expression and an aggregate do
// not; a UNION of two different fields does not. The column NAME and the
// rows never change. Real standalone consumer; no shell engine.
#include "session/session.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
namespace fs = std::filesystem;
static void require(bool value, const std::string& message) { if (!value) throw std::runtime_error(message); }
static void table(const fs::path& path, const std::vector<xbase::dbf_create::FieldSpec>& fields,
                  const std::vector<std::vector<std::string>>& rows) {
    std::string error;
    require(xbase::dbf_create::create_dbf(path.string(), fields, xbase::dbf_create::Flavor::X64, error), "create " + path.string() + ": " + error);
    xbase::DbArea area;
    area.open(path.string());
    for (const auto& row : rows) {
        require(area.appendBlank(), "append " + path.string());
        for (std::size_t i = 0; i < row.size(); ++i) require(area.set(static_cast<int>(i + 1), row[i]), "set " + path.string());
        require(area.writeCurrent(), "write " + path.string());
    }
}
struct Case { const char* sql; std::vector<std::string> names; std::vector<std::string> labels; };
int main() {
    const auto root = fs::temp_directory_path() / ("odbc-labels-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try {
        fs::create_directories(root / "dbf");
        fs::create_directories(root / "schemas");
        table(root / "dbf" / "cust.dbf", {{"ID", 'N', 4, 0}, {"NAME", 'C', 10, 0}}, {{"1", "Ann"}, {"2", "Bob"}});
        table(root / "dbf" / "ord.dbf", {{"OID", 'N', 4, 0}, {"CID", 'N', 4, 0}, {"AMT", 'N', 8, 2}},
              {{"10", "1", "5.00"}, {"11", "2", "7.50"}});
        // The display catalog as DDL CREATE stores it: one ACTIVE row per field.
        // ID has a row with no caption; OID has an INACTIVE row.
        table(root / "schemas" / "SYSDISPFLD.dbf",
              {{"TABLE_NAME", 'C', 32, 0}, {"FIELD_NAME", 'C', 32, 0}, {"CAPTION", 'C', 40, 0}, {"HELP", 'C', 60, 0}, {"ACTIVE", 'L', 1, 0}},
              {{"CUST", "NAME", "Customer name", "", "T"}, {"CUST", "ID", "", "Key", "T"},
               {"ORD", "AMT", "Amount", "", "T"}, {"ORD", "OID", "Order no.", "", "F"}});
        x64odbc::Session session(root / "dbf");
        const std::vector<Case> cases = {
            {"SELECT ID, NAME FROM cust", {"ID", "NAME"}, {"", "Customer name"}},
            {"SELECT * FROM cust", {"ID", "NAME"}, {"", "Customer name"}},
            {"SELECT NAME AS WHO, ID+1 FROM cust", {"WHO", "ID+1"}, {"", ""}},
            {"SELECT c.NAME, o.AMT, o.OID FROM cust c JOIN ord o ON c.ID=o.CID", {"c.NAME", "o.AMT", "o.OID"}, {"Customer name", "Amount", ""}},
            {"SELECT c.NAME, SUM(o.AMT) FROM cust c JOIN ord o ON c.ID=o.CID GROUP BY c.NAME", {"c.NAME", "SUM(o.AMT)"}, {"Customer name", ""}},
            {"SELECT x.NAME FROM (SELECT NAME FROM cust) x", {"NAME"}, {"Customer name"}},
            {"SELECT NAME FROM cust UNION SELECT NAME FROM cust", {"NAME"}, {"Customer name"}},
            {"SELECT CID FROM ord UNION SELECT ID FROM cust", {"CID"}, {""}},
            {"SELECT COUNT(*) FROM cust", {"COUNT(*)"}, {""}},
        };
        for (const auto& c : cases) {
            const auto result = session.execute_select(c.sql);
            require(result.rows.ok, std::string("query failed: ") + c.sql);
            const auto& labels = session.last_select_labels();
            require(result.rows.columns.size() == c.names.size() && labels.size() == c.labels.size(), std::string("column count: ") + c.sql);
            for (std::size_t i = 0; i < c.names.size(); ++i) {
                require(result.rows.columns[i].name == c.names[i], std::string("name changed: ") + c.sql + " col " + std::to_string(i + 1) + " '" + result.rows.columns[i].name + "'");
                require(labels[i] == c.labels[i], std::string("label: ") + c.sql + " col " + std::to_string(i + 1) + " got '" + labels[i] + "' want '" + c.labels[i] + "'");
            }
        }
        // AIF-184 RD3: a field's DEFAULT rule in COLUMN_DEF form: text quoted, a
        // number bare, today as CURRENT_DATE, a logical as 1; "" without a rule.
        table(root / "dbf" / "def.dbf", {{"T", 'C', 12, 0}, {"N", 'N', 4, 0}, {"D", 'D', 8, 0}, {"L", 'L', 1, 0}, {"X", 'C', 3, 0}}, {});
        table(root / "schemas" / "SYSRULEBIND.dbf",
              {{"TABLE_NAME", 'C', 64, 0}, {"FIELD_NAME", 'C', 32, 0}, {"ACTIVE", 'C', 1, 0}, {"DEF_VAL", 'C', 40, 0}},
              {{"DEF", "T", "T", "It's 30"}, {"DEF", "N", "T", "5"}, {"DEF", "D", "T", "DATE()"}, {"DEF", "L", "T", "T"}});
        const std::vector<std::string> defs = {"'It''s 30'", "5", "CURRENT_DATE", "1", ""};
        const auto described = session.describe_table("def");
        require(described.size() == defs.size(), "describe_table column count");
        for (std::size_t i = 0; i < defs.size(); ++i)
            require(described[i].column_def == defs[i], "column_def of " + described[i].name + " is '" + described[i].column_def + "'");
        // A table outside any database (a sibling folder, not under root,
        // since a database covers the folders below it): no labels, no failure.
        const auto outside = root.string() + "-loose";
        fs::create_directories(outside);
        table(fs::path(outside) / "cust.dbf", {{"NAME", 'C', 10, 0}}, {{"Zed"}});
        x64odbc::Session loose(outside);
        require(loose.execute_select("SELECT NAME FROM cust").rows.ok && loose.last_select_labels() == std::vector<std::string>{""}, "loose table label");
        // A failed statement leaves no labels behind.
        require(!session.execute_select("SELECT NOPE FROM cust").rows.ok && session.last_select_labels().empty(), "labels after a failed SELECT");
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << "\n";
        std::error_code ec; fs::remove_all(root, ec); fs::remove_all(root.string() + "-loose", ec);
        return 1;
    }
    std::error_code ec; fs::remove_all(root, ec); fs::remove_all(root.string() + "-loose", ec);
    std::cout << "PASS: result labels from stored captions (plain fields, joins, derived, UNION; alias, expression, aggregate unlabeled) and defaults from field rules\n";
    return 0;
}
