// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: house GUI grid reads the table's DESCRIBE self-description (AIF-201)
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: candidate
//
// The Workbench table page carries what DESCRIBE reports for each field: the
// stored caption and help (only when the database stores them), the stored
// format applied to the grid cells (raw values kept for the record form and
// edits), hidden, align and the width in character cells. The table lives in a
// throwaway database (its own schemas/ folder) built by DDL CREATE from a
// schema file, the same path the DESCRIBE_STORED spec uses.
#include "workbench_session.hpp"
#include <chrono>
#include <cstdio>
#include <fstream>
namespace fs = std::filesystem;
using namespace dottalk::workbench;
static void require(bool value, const std::string& why) { if (!value) throw std::runtime_error(why); }
int main() {
    fs::path root;
    try {
        root = fs::temp_directory_path() / ("workbench_describe_" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        require(fs::create_directories(root / "schemas") && fs::create_directories(root / "dbf"), "fixture folders");
        const auto schema = root / "WBDSC.schema.json";
        {
            std::ofstream out(schema);
            out << R"({
  "version": "1.0", "encoding": "UTF-8", "date_policy": "ISO",
  "null_policy": "EMPTY_AS_EMPTY", "logical_policy": "TF",
  "name": "WBDSC", "table": "WBDSC",
  "description": "AIF-201 house GUI fixture",
  "domains": [
    { "name": "MONEY", "format": "999,999.99", "align": "right", "width": 10, "help": "An amount in dollars" }
  ],
  "fields": [
    { "name": "ID", "type": "N", "length": 6, "decimals": 0 },
    { "name": "NAME", "type": "C", "length": 20,
      "display": { "caption": "Customer name", "help": "Who the order is for" } },
    { "name": "PRICE", "type": "N", "length": 8, "decimals": 2,
      "display": { "domain": "MONEY", "caption": "Price" } },
    { "name": "SECRET", "type": "C", "length": 10, "display": { "hidden": true } }
  ]
})";
        }
        const auto table = (root / "dbf" / "WBDSC.dbf").generic_string();
        WorkbenchSession session;
        auto command = [&](const std::string& line) {
            Request r; r.action = Action::Command; r.name = line;
            auto value = session.submit(std::move(r)).get();
            require(value.ok(), line + ": " + value.error + "\n" + value.transcript);
            return value;
        };
        auto s = command("DDL CREATE DBF X64 " + table + " FROM " + schema.generic_string());
        command("USE " + table);
        command("APPEND BLANK");
        for (const char* line : {"REPLACE ID WITH 7", "REPLACE NAME WITH 'Ada'", "REPLACE PRICE WITH 1234.5",
                                 "REPLACE SECRET WITH 'x'"}) command(line);
        s = command("BROWSE");
        require(s.table.error.empty(), s.table.error);
        const auto& f = s.table.fields;
        require(f.size() == 4, "four fields described");
        require(f[0].caption.empty() && f[0].help.empty() && !f[0].hidden && f[0].align == "right",
            "plain numeric field: no stored caption, right aligned");
        require(f[1].caption == "Customer name" && f[1].help == "Who the order is for" && f[1].align == "left",
            "stored caption and help on NAME, got '" + f[1].caption + "' / '" + f[1].help + "'");
        require(f[2].caption == "Price" && f[2].format == "999,999.99" && f[2].help == "An amount in dollars" &&
            f[2].display_width == 10 && f[2].align == "right", "domain MONEY hints on PRICE");
        require(f[3].hidden, "SECRET hidden");
        // DESCRIBE FIT (derived:fit_v1): width = max(described width, caption cells);
        // hidden fields get no grid column; the form label is the widest caption.
        require(f[0].fit_width == 6 && f[1].fit_width == 20 && f[2].fit_width == 10 && f[3].fit_width == 0,
            "FIT widths 6/20/10/0, got " + std::to_string(f[0].fit_width) + "/" + std::to_string(f[1].fit_width) +
            "/" + std::to_string(f[2].fit_width) + "/" + std::to_string(f[3].fit_width));
        require(s.table.form_label_width == 13, "FIT form label width = 'Customer name' (13), got " +
            std::to_string(s.table.form_label_width));
        require(s.table.display_source.find("field(s) from database") != std::string::npos,
            "display source names the database: " + s.table.display_source);
        require(s.table.rows.size() == 1, "one row");
        const auto& row = s.table.rows[0];
        require(row.values.size() == 4 && row.display.size() == 4, "raw and display cells");
        require(row.display[2] == "  1,234.50", "PRICE formatted for the grid, got '" + row.display[2] + "'");
        require(row.values[2].find("1234.50") != std::string::npos, "raw PRICE kept, got '" + row.values[2] + "'");
        require(row.display[1] == row.values[1], "no format: display equals raw");
        command("USE");
        // The session redirects std::cout into its transcript; report on stderr.
        std::fprintf(stderr, "workbench describe: PASS\n");
    } catch (const std::exception& e) {
        std::fprintf(stderr, "workbench describe: FAIL: %s\n", e.what());
        std::error_code ec; if (!root.empty()) fs::remove_all(root, ec);
        return 1;
    }
    std::error_code ec; fs::remove_all(root, ec);
    return 0;
}
