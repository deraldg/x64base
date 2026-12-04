// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: ODBC inspection harness fixture generator
// project: project.x64base.odbc
// lane: AIF-177
// owner: member.derald
// status: experimental
//
// Writes the disposable X64 tables the ODBC inspection probe matrix reads.
// Usage: odbc_inspect_fixture <empty-output-dir>
// One line per table on stdout: "OK <table>" or "SKIP <table>: <reason>".
// A type the engine cannot create or write is SKIPPED, never fatal, so the
// matrix reports it as a missing fixture instead of hiding every other probe.
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "memo/memostore.hpp"
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using xbase::dbf_create::FieldSpec;
using Row = std::vector<std::string>;  // "\x01" marks a stored NULL

static const std::string kNull = "\x01";

// primary: 1-based field to stamp as the table's durable PRIMARY key, 0 = none.
static bool make(const fs::path& dir, const std::string& name, const std::vector<FieldSpec>& fields,
                 const std::vector<Row>& rows, int primary = 0) {
    std::string error;
    const auto path = (dir / (name + ".dbf")).string();
    try {
        if (!xbase::dbf_create::create_dbf(path, fields, xbase::dbf_create::Flavor::X64, error)) {
            std::cout << "SKIP " << name << ": create failed: " << error << "\n";
            return false;
        }
        xbase::DbArea a;
        a.open(path);
        dottalk::memo::MemoStore memo;
        for (const auto& row : rows) {
            if (!a.appendBlank()) throw std::runtime_error("appendBlank");
            for (int i = 0; i < static_cast<int>(row.size()); ++i) {
                if (row[i] == kNull) { if (!a.setFieldNull(i + 1)) throw std::runtime_error("setFieldNull " + fields[i].name); }
                else if (fields[i].type=='M' && !row[i].empty()) {
                    if(!memo.is_open() && !memo.open((dir/(name+".dtx")).string(),dottalk::memo::OpenMode::TruncateAndCreate).ok)
                        throw std::runtime_error("memo sidecar create");
                    const auto id=memo.put_text_id(row[i]);
                    std::string check;
                    if(!id || !memo.get_text_id(id,check) || check!=row[i] || !a.set(i+1,std::to_string(id)))
                        throw std::runtime_error("memo payload readback/reference");
                }
                else if (!row[i].empty() && !a.set(i + 1, row[i])) throw std::runtime_error("set " + fields[i].name);
            }
            if (!a.writeCurrent()) throw std::runtime_error("writeCurrent");
        }
        std::string perr;
        if (primary && !a.setFieldPrimaryDurable(primary, true, &perr)) throw std::runtime_error("primary: " + perr);
        a.close();
    } catch (const std::exception& e) {
        std::cout << "SKIP " << name << ": write failed: " << e.what() << "\n";
        return false;
    }
    std::cout << "OK " << name << "\n";
    return true;
}

int main(int argc, char** argv) {
    if (argc != 2) { std::cerr << "usage: odbc_inspect_fixture <output-dir>\n"; return 2; }
    const fs::path dir = argv[1];
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (!fs::is_directory(dir) || !fs::is_empty(dir)) { std::cerr << "output dir must be new or empty\n"; return 2; }

    // Mini ERP set for WHERE / ORDER BY / JOIN / subquery probes.
    make(dir, "customers",
         {{"CUST_ID", 'N', 10, 0}, {"NAME", 'C', 24, 0}, {"STATE", 'C', 2, 0}, {"CREDIT", 'N', 12, 2}},
         {{"1", "Alpha Robotics", "WA", "75000.00"},
          {"2", "Blue River Pumps", "OR", "55000.00"},
          {"3", "Columbia Process", "OR", "90000.00"},
          {"4", "Dynatek Marine", "WA", "40000.00"}});
    make(dir, "orders",
         {{"ORDER_ID", 'N', 10, 0}, {"CUST_ID", 'N', 10, 0}, {"STATUS", 'C', 10, 0}, {"TOTAL", 'N', 14, 2}},
         {{"101", "1", "CONFIRMED", "2040.00"},
          {"102", "2", "PICKING", "1286.50"},
          {"103", "1", "SHIPPED", "898.25"}});
    make(dir, "lines",
         {{"ORDER_ID", 'N', 10, 0}, {"ITEM_ID", 'N', 10, 0}, {"QTY", 'N', 8, 0}},
         {{"101", "1", "2"}, {"101", "2", "1"}, {"102", "2", "5"}});
    make(dir, "items",
         {{"ITEM_ID", 'N', 10, 0}, {"SKU", 'C', 12, 0}},
         {{"1", "PDU-100"}, {"2", "SERV-CAL"}});

    // NULL vs blank, long text, and a value above 32-bit range.
    make(dir, "nulls",
         {{"ID", 'N', 18, 0}, {"LABEL", 'C', 12, 0, "", true}},
         {{"1", "abcdef"}, {"2", kNull}, {"4294967296", ""}});

    // One table per column type, so a refused type cannot hide the others.
    make(dir, "t_decimal", {{"ID", 'N', 4, 0}, {"AMOUNT", 'N', 20, 4}}, {{"1", "12345678901234.5678"}});
    make(dir, "t_date", {{"ID", 'N', 4, 0}, {"DAY", 'D', 8, 0}}, {{"1", "20240229"}});
    make(dir, "t_date_blank", {{"ID", 'N', 4, 0}, {"DAY", 'D', 8, 0}}, {{"1", ""}});
    make(dir, "t_logical", {{"ID", 'N', 4, 0}, {"FLAG", 'L', 1, 0}}, {{"1", "T"}, {"2", "F"}});
    make(dir, "t_integer", {{"ID", 'N', 4, 0}, {"QTY", 'I', 4, 0}}, {{"1", "42"}});
    make(dir, "t_currency", {{"ID", 'N', 4, 0}, {"PRICE", 'Y', 8, 4}}, {{"1", "1234.5678"}});
    make(dir, "t_float", {{"ID", 'N', 4, 0}, {"RATIO", 'F', 12, 3}}, {{"1", "2.500"}});
    make(dir, "t_double", {{"ID", 'N', 4, 0}, {"VALUE", 'B', 8, 4}}, {{"1", "3.1416"}});
    make(dir, "t_memo", {{"ID", 'N', 4, 0}, {"NOTES", 'M', 8, 0}}, {{"1", "memo text"}});
    make(dir, "t_memo_long", {{"ID", 'N', 4, 0}, {"NOTES", 'M', 8, 0}}, {{"1", std::string(10000,'x')+"memo end"}});
    // A memo column that the probe does NOT select.
    make(dir, "t_memo_side", {{"ID", 'N', 4, 0}, {"NAME", 'C', 10, 0}, {"NOTES", 'M', 8, 0}},
         {{"1", "visible", "hidden memo"}});
    // A durable PRIMARY designation on a field that is NOT the first one, so a
    // driver that guesses "first column" cannot pass SQLPrimaryKeys.
    // Text that a parameter must match exactly: an apostrophe and a backslash
    // (ODBC-012). Bound values reach SQLsel as literals with neither character.
    make(dir, "t_text", {{"ID", 'N', 4, 0}, {"NAME", 'C', 16, 0}},
         {{"1", "O'Brien"}, {"2", "back\\slash"}, {"3", "plain"}});
    make(dir, "t_primary", {{"CODE", 'C', 8, 0}, {"ID", 'N', 6, 0}}, {{"A", "1"}, {"B", "2"}}, 2);
    return 0;
}
