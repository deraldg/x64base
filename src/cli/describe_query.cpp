// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: DESCRIBE EXPR and DESCRIBE SQLSEL (a value's or a query's columns)
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

// src/cli/describe_query.cpp
#include "cli/describe_query.hpp"

#include <algorithm>
#include <cctype>
#include <exception>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>

#include "cli/command_output.hpp"
#include "cli/display_catalog_read.hpp"
#include "cli/expr/api.hpp"
#include "cli/expr/expression_type.hpp"
#include "cli/memo_display.hpp"
#include "cli/null_display.hpp"
#include "sqlsel/select_context.hpp"
#include "sqlsel_cli_hooks.hpp"
#include "workareas.hpp"
#include "xbase.hpp"
#include "xbase_field_getters.hpp"

using nlohmann::ordered_json;

namespace cli::describeq {
namespace {

std::string upcopy(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

const char* type_word(char t)
{
    switch (std::toupper(static_cast<unsigned char>(t))) {
        case 'C': case 'M': case 'V': return "text";
        case 'N': case 'F': case 'I': case 'B': case 'Y': return "number";
        case 'D': return "date";
        case 'T': return "date-time";
        case 'L': return "logical";
        case 'W': return "bytes";
        default:  return "not known";
    }
}

// A $memvar, a {..} block or a & macro is only known when the line runs.
// ('a' $ NAME, the contains operator, has a blank after the sign.)
bool reads_run_time_text(const std::string& s)
{
    char quote = 0;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (quote) { if (c == quote) quote = 0; continue; }
        if (c == '\'' || c == '"') { quote = c; continue; }
        if (c == '{' || c == '&') return true;
        if (c == '$' && i + 1 < s.size() && (std::isalpha(static_cast<unsigned char>(s[i + 1])) || s[i + 1] == '_'))
            return true;
    }
    return false;
}

} // namespace

bool describe_expr(xbase::DbArea* area, const std::string& text, ordered_json& doc, std::string& err)
{
    if (reads_run_time_text(text)) {
        err = "the expression reads a memory variable, a block or a macro; what it returns is known only when it runs.";
        return false;
    }
    auto compiled = dottalk::expr::compile_where(text);
    if (!compiled) {
        err = "could not read the expression: " + compiled.error;
        return false;
    }

    bool open = false;
    try { open = area && area->isOpen(); } catch (...) { open = false; }
    const auto field = [&](const std::string& name) -> std::optional<dottalk::expr::ExprField> {
        if (!open) return std::nullopt;
        const int i = xfg::resolve_field_index_std(*area, name);   // the evaluator's own field lookup
        if (i < 0) return std::nullopt;
        const auto& f = area->fields().at(static_cast<std::size_t>(i));
        return dottalk::expr::ExprField{f.type, cli::fielddisp::display_data_width(f), static_cast<int>(f.decimals),
                                        area->fieldIsNullable(i + 1)};
    };
    dottalk::expr::ExprType t;
    if (!dottalk::expr::describe_expression(compiled.program.get(), field, t, err)) {
        if (!open && err.rfind("no field named", 0) == 0) err += "; no table is open in the current area";
        err += ".";
        return false;
    }

    std::optional<int> cells = t.width;
    std::string prov = t.width_prov;
    if (cells && t.nullable && *cells < cli::nulldisp::kMarkerWidth) {
        cells = cli::nulldisp::kMarkerWidth;
        prov = "derived:nullable_marker";
    }
    const bool right = cli::fielddisp::is_numeric_type(t.type);

    doc = ordered_json::object();
    doc["describe"] = cli::fielddisp::kContract;
    doc["object"] = ordered_json{{"kind", "expression"}, {"text", text},
                                 {"alias", open ? ordered_json(upcopy(area->name())) : ordered_json(nullptr)}};
    ordered_json r;
    r["type"]          = t.type ? ordered_json(std::string(1, t.type)) : ordered_json(nullptr);
    r["decimals"]      = t.decimals ? ordered_json(*t.decimals) : ordered_json(nullptr);
    r["nullable"]      = t.nullable;
    r["display_width"] = ordered_json{{"value", cells ? ordered_json(*cells) : ordered_json(nullptr)}, {"prov", prov}};
    r["align"]         = ordered_json{{"value", right ? "right" : "left"},
                                      {"prov", t.type ? (right ? "derived:type_numeric" : "derived:type_text") : "none"}};
    doc["result"] = std::move(r);
    doc["deterministic"] = t.deterministic;
    doc["fields"] = t.fields;
    doc["warnings"] = t.warnings;
    return true;
}

void print_expr_text(const ordered_json& doc)
{
    const auto line = [](const std::string& s) { cli::cmdout::print_line(s); };
    const auto& r = doc["result"];
    line("DESCRIBE EXPR " + doc["object"]["text"].get<std::string>() + "  (" + doc["describe"].get<std::string>() + ")");
    line("  kind: expression  table: " +
         (doc["object"]["alias"].is_null() ? std::string("none open") : doc["object"]["alias"].get<std::string>()));
    line("  result: " + std::string(r["type"].is_null() ? "not known" : type_word(r["type"].get<std::string>()[0])) +
         (r["decimals"].is_null() ? std::string() : "  decimals: " + std::to_string(r["decimals"].get<int>())) +
         "  null: " + (r["nullable"].get<bool>() ? "possible" : "no"));
    line("  width: " + (r["display_width"]["value"].is_null() ? std::string("depends on the data")
                                                               : std::to_string(r["display_width"]["value"].get<int>())) +
         "  (" + r["display_width"]["prov"].get<std::string>() + ")  align: " + r["align"]["value"].get<std::string>());
    std::string reads;
    for (const auto& f : doc["fields"]) reads += " " + f.get<std::string>();
    line("  reads:" + (reads.empty() ? std::string(" no field") : reads));
    if (!doc["deterministic"].get<bool>()) line("  the answer can change between calls on the same row");
    for (const auto& w : doc["warnings"]) line("  warning: " + w.get<std::string>());
}

bool describe_select(const std::string& statement, SelectDescription& out, std::string& err)
{
    out = SelectDescription{};
    sqlsel::SelectContext context;
    context.resolve_table = sqlsel::detail::resolve_sqlsel_area;
    context.find_view = sqlsel::detail::find_workspace_view;   // DQ-0263
    // Memo and BLOB cells are read through the stored value of the row in hand
    // (the area's own field cache can hold another row during a scan); every
    // other cell is as stored.
    context.decode_field = [](xbase::DbArea& a, int field1, const std::string& raw) -> std::string {
        const auto& f = a.fields().at(static_cast<std::size_t>(field1 - 1));
        if (f.type != 'M' && f.type != 'G' && f.type != 'P' && f.type != 'W') return raw;
        std::string bytes;
        if (cli_memo::x64_blob_bytes(a, field1, raw, bytes)) return bytes;
        return cli_memo::resolve_display_value(a, field1, raw);
    };
    const auto result = sqlsel::execute_select(context, statement);
    for (const auto& d : result.diagnostics) {
        if (!d.is_error()) continue;
        err = d.text;
        while (!err.empty() && std::isspace(static_cast<unsigned char>(err.back()))) err.pop_back();
        return false;
    }
    if (!result.rows.ok) { err = "the SELECT produced no result."; return false; }
    out.rows = result.rows.rows.size();

    // The display hints of each source table, read once. `path` is where the
    // engine says the values came from (AIF-201 U5b).
    using Fields = std::vector<cli::fielddisp::FieldDescription>;
    std::map<std::string, std::pair<std::string, Fields>> tables;   // path -> table name, fields
    const auto hints = [&](const std::string& path) -> const std::pair<std::string, Fields>& {
        const auto found = tables.find(path);
        if (found != tables.end()) return found->second;
        std::pair<std::string, Fields> t;
        t.first = upcopy(std::filesystem::path(path).stem().string());
        try {
            const xbase::DbArea* a = nullptr;
            for (std::size_t i = 0; i < workareas::count() && !a; ++i) {
                const xbase::DbArea* w = workareas::db_const(i);
                if (w && w->isOpen() && w->filename() == path) a = w;
            }
            if (a) {
                t.second = cli::fielddisp::describe_fields(*a);
                std::string stored;
                (void)dottalk::display::overlay_all(*a, t.second, stored);
            }
        } catch (const std::exception&) {
            t.second.clear();   // no hints: the column keeps the derived ones
        }
        return tables.emplace(path, std::move(t)).first->second;
    };

    int ordinal = 0;
    for (std::size_t c = 0; c < result.rows.columns.size(); ++c) {
        const auto& col = result.rows.columns[c];
        cli::fielddisp::FieldDescription d;
        std::string source;
        bool from_field = false;
        if (const auto* origin = dottalk::column_source(col.source)) {
            const auto& t = hints(origin->path);
            source = t.first + "." + upcopy(origin->field);
            for (const auto& f : t.second) {
                if (upcopy(f.name) != upcopy(origin->field)) continue;
                d = f;
                from_field = true;
                break;
            }
        }
        d.ordinal  = ++ordinal;
        d.name     = col.name;
        d.type     = col.ftype == ' ' ? 'C' : col.ftype;
        d.length   = static_cast<unsigned>(std::max(0, col.flen));
        d.decimals = static_cast<unsigned>(std::max(0, col.fdec));
        d.primary  = false;   // a key of the table is not a key of the result
        d.autoinc  = false;   // nor does a query number its rows
        d.required = false;   // nor is its rule: nothing is written through a query
        d.default_value.clear();
        bool null_seen = false;
        std::size_t widest = 0;
        for (const auto& row : result.rows.rows) {
            const bool null = dottalk::is_null_cell(row.cell_kind(c));
            null_seen = null_seen || null;
            if (c < row.values.size())
                widest = std::max(widest, dottalk::render_tuple_cell(row.values[c], row.cell_kind(c)).size());
        }
        d.nullable = col.nullable || null_seen;

        // The stored caption belongs to the field's own name; an AS alias wins.
        const auto dot = col.name.rfind('.');
        const std::string label = dot == std::string::npos ? col.name : col.name.substr(dot + 1);
        const auto* origin = dottalk::column_source(col.source);
        if (!from_field || upcopy(label) != upcopy(origin->field) || d.caption_prov == "default:name") {
            d.caption = col.name;
            d.caption_prov = "default:name";
            d.caption_msgid.clear();
        }
        if (!from_field) {
            const bool right = cli::fielddisp::is_numeric_type(d.type);
            d.align = right ? "right" : "left";
            d.align_prov = right ? "derived:type_numeric" : "derived:type_text";
            d.display_width = static_cast<int>(std::max<std::size_t>(widest, 1));
            d.display_width_prov = out.rows ? "measured:rows" : "default:no_rows";
        } else if (null_seen && d.display_width < cli::nulldisp::kMarkerWidth) {
            d.display_width = cli::nulldisp::kMarkerWidth;
            d.display_width_prov = "derived:nullable_marker";
        }
        out.columns.push_back(std::move(d));
        out.sources.push_back(source);
    }
    return true;
}

} // namespace cli::describeq
