// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: isolated JDBC live-test tables for the read-only SQL server
// project: project.x64base.jdbc
// lane: AIF-196
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_XWP_V1
// Copyright (c) 2026 Derald Grimwood
// Licensed under the GNU GPL v3; see LICENSING.md
// Optional test data builder only. The driver itself has no native dependency.
#include "bindings/odbc/tests/fixture.hpp"
#include <iostream>
namespace fs = std::filesystem;
void table(const fs::path& path, const std::vector<xbase::dbf_create::FieldSpec>& fields,
           const std::vector<std::vector<std::string>>& rows,
           xbase::dbf_create::Flavor flavor = xbase::dbf_create::Flavor::X64) {
    std::string error;
    if (!xbase::dbf_create::create_dbf(path.string(), fields, flavor, error))
        throw std::runtime_error(error);
    xbase::DbArea area;
    area.open(path.string());
    for (const auto& row : rows) {
        if (!area.appendBlank()) throw std::runtime_error("append");
        for (size_t i = 0; i < row.size(); ++i)
            if (!row[i].empty() && !area.set(i + 1, row[i])) throw std::runtime_error("set " + std::to_string(i));
        if (!area.writeCurrent()) throw std::runtime_error("write");
    }
}
int main(int argc, char** argv) try {
    if (argc != 2 || !fs::create_directory(argv[1])) return 2;
    fs::path dir(argv[1]);
    table(dir/"typed.dbf", {{"ID",'N',6,0},{"LABEL",'C',16,0},{"AMT",'N',9,2},{"BORN",'D',8,0},
          {"ACTIVE",'L',1,0},{"MOMENT",'T',8,0},{"NUM",'I',4,0},{"REALVAL",'B',8,0}},
          {{"1","one","12.50","20240115","T","20240115120000.250","42","2.5"},{"2"}});
    table(dir/"other.dbf", {{"VNAME",'V',20,0},{"PRICE",'Y',8,4},{"FVAL",'F',10,2}},
          {{"var","12.3456","1.25"}}, xbase::dbf_create::Flavor::VFP);
    memo_fixture(dir,"notes",std::string(200000,'x'),false);
    binary_memo_fixture(dir,"images",std::string("a\0b",3),true);
    vfp_fpt_fixture(dir,"memo",std::string("g\0p",3));
    sql_fixture(dir,10);
    std::vector<std::vector<std::string>> rows;
    for (int i=1;i<=1000;++i) rows.push_back({std::to_string(i)});
    table(dir/"big.dbf", {{"ID",'N',6,0}},rows);
} catch (const std::exception& e) { std::cerr << e.what(); return 1; }
