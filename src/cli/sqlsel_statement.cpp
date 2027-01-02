// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: SQLSEL statement execution: SELECT/joins/DML, one-phase one-table commits, statement timeout and CANCEL
// project: project.x64base.runtime
// lane: AIF-074
// owner: member.derald
// status: supported

// src/cli/sqlsel_statement.cpp -- see sqlsel_statement.hpp.
//
// P3 slice 1 grammar:
//   SELECT <select-list> FROM <table> [WHERE <predicate>] [LIMIT <n>]
//   <select-list> := '*' | <col> [, <col>]*      (bare column names only in v1)
//
// consumes:
//   cli::find_open_area_by_name_ci        workarea_util.hpp        (P0.2)
//   cli::ScopedEngineArea                 workarea_util.hpp        (P0.2)
//   dottalk::expr::compile_bool_predicate cli/expr/value_eval.hpp
//   dottalk::expr::eval_bool_compiled     cli/expr/value_eval.hpp
//   dottalk::build_tuple_from_spec        tuple_builder.hpp        (typed P1.2)
// searched-and-absent:
//   statement parser -- no SELECT/FROM grammar exists anywhere in src/ (verified
//   twice, AIF-073 + AIF-074); this file is the lane's only new capability.

#include "sqlsel_statement.hpp"
#ifdef _WIN32
// Declared here, not through <windows.h>: windows.h's STRICT macro breaks
// cdx.hpp (BindPolicy::STRICT) in this translation unit's include set.
extern "C" __declspec(dllimport) unsigned long __stdcall GetEnvironmentVariableA(const char*, char*, unsigned long);
#endif
#include "sqlsel/select_context.hpp"
#include "sqlsel/journal_diagnostic.hpp"
#include "sqlsel/dml_context.hpp"
#include "sqlsel/interrupt.hpp"   // DQ-0051: statement timeout / cancel check points
#include "sqlsel/blob_sql.hpp"    // DQ-0084 B2: X'..' literals and the B-h BLOB-use refusals
#include "cli/text_show.hpp"   // DQ-0243
#include "sqlsel_cli_hooks.hpp"   // WM-3c: CLI-only operations, by table

#include <bit>
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <iterator>  // std::back_inserter (range-seek intersection)
#include <cstring>   // OI-078: std::strlen in split_top_level_bool
#include <limits>    // TPC-DS round 1: std::numeric_limits in rewrite_comma_joins
#include <cmath>
#include <thread>   // PERF-2 (AIF-168): SET PARALLEL scan workers
#include "cli/settings.hpp"   // PERF-2: Settings::parallelWorkers()
#include <deque>
#include <filesystem>
#include <iomanip>
#include <cstdlib>
#include "expr/date/date_utils.hpp"   // ClockPin (C0e)
#include <cstdio>   // WM-3e: std::snprintf for SQL datetime literals
#include <iostream>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <atomic>
#include <chrono>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include "rule_catalog.hpp"   // OI-077 SnapshotScope, one per DML statement
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "xbase.hpp"
#include "xbase_error_context.hpp"
#include "xbase_field_getters.hpp"
#include "xbase_locks.hpp"
#include "xbase/field_codec.hpp"
#include "cli/field_constraints.hpp"
#include "cli/field_store_validation.hpp"
#include "cli/table_buffer.hpp"
#include "cli/table_state.hpp"
#include "cli/workarea_cursor_restore.hpp"
#include "textio.hpp"
#include "workarea_util.hpp"
#include "tuple_builder.hpp"
#include "tuple_types.hpp"
#include "cli/expr/value_eval.hpp"
#include "cli/expr/exact_number.hpp"   // DQ-0250: digits compared exactly
#include "cli/expr/exact_decimal.hpp"  // DQ-0235: exact decimal keys
#include "cli/expr/api.hpp"
#include "expr_tuple_glue.hpp"
#include "xindex/attach.hpp"
#include "xindex/index_manager.hpp"
#include "xindex/null_key.hpp"       // index-only MIN/MAX: NULL class byte of nullable tags
#include "cli/index_upkeep.hpp"     // index-only MIN/MAX: reopen tagless after the read
#include "cli/index_assist.hpp"     // index-assisted selection S1: the shared index probe
#include "sqlsel/mode.hpp"
#include "cli/sqlsel_quoted_names.hpp"  // AIF-117: "X" on its own is the column X when there is one
#include "memo/memo_auto.hpp"          // WM-10: the area's bound memo store
#include "memo/memo_text_strict.hpp"   // DQ-0466: a memo slot nobody has written
#include "memo/memostore.hpp"          // WM-10: payload kind of the current object
#include "xbase/x64_memo_slot.hpp"     // WM-10: which memo slots SQL may write
#include "xbase/x64_blob_limits.hpp"   // DQ-0084 B2: SET BLOBMAX
#include "cli/new_row.hpp"             // AIF-184 RD1: DEFAULT and REQUIRED on a new row
#include "cli/iso_datetime.hpp"        // WM-3e ISO D/T literals, shared with IMPORTSQL
#include "dottalk/dtschema.hpp"         // DTSCHEMA 4: session-posture header sniff
#ifndef SQLSEL_CORE_ONLY
#include "predicate_eval.hpp"           // SET CASE: one text-equality rule (2026-12-16 PT)
#include "cli/memo_display.hpp"         // DQ-0084 B2b: a BLOB cell is its bytes on the CLI too
#include "cli/xcol_store.hpp"           // Columnar C2b-1: zone maps of a fresh column copy
#include "cli/expr/bound_predicate.hpp" // Columnar C2b-1: WHERE leaves against block min/max
#include "cli/expr/typed_batch.hpp"     // Columnar CG-1: the shared batch evaluator
#endif

#include "help/helpdata_messages.hpp"
#ifndef SQLSEL_CORE_ONLY
#include "cli/command_output.hpp"
#include "cli/field_store_messages.hpp"
#endif
#include <array>

namespace {
using dottalk::helpdata::MessageId;

#ifndef SQLSEL_CORE_ONLY
// Only an interactive shell call opts in. A driver or a server using the
// same statement engine must retain its canonical diagnostic text.
thread_local bool sql_cli_messages = false;
struct SqlCliMessages {
    bool previous = sql_cli_messages;
    SqlCliMessages() { sql_cli_messages = true; }
    ~SqlCliMessages() { sql_cli_messages = previous; }
};
#endif

std::string sql_template(MessageId id) {
#ifdef SQLSEL_CORE_ONLY
    // Standalone consumers do not link the shell or its catalog provider.
    static constexpr dottalk::helpdata::MessageDef defaults[] = {
#include "help/sqlsel_message_defs.inc"
    };
    for (const auto& def : defaults)
        if (def.id == id) return def.text;
#else
    if (sql_cli_messages) return cli::cmdout::message_text(id);
    if (const auto* def = dottalk::helpdata::find_message(id)) return def->text;
#endif
    return {};
}

template<class T>
std::string sql_display_value(const T& value) {
    std::ostringstream out;
    out << value;
    return out.str();
}

// Insert each argument once. A user identifier may itself contain "{arg2}".
template<class... Args>
std::string sql_message(MessageId id, const Args&... args) {
    auto text = sql_template(id);
    if constexpr (sizeof...(args) > 0) {
        std::array<std::string, sizeof...(args)> values{sql_display_value(args)...};
        for (size_t pos = 0; (pos = text.find("{arg", pos)) != std::string::npos;) {
            if (pos + 5 >= text.size()) break;
            const size_t index = static_cast<size_t>(text[pos + 4] - '1');
            if (index < values.size() && text[pos + 5] == '}') {
                text.replace(pos, 6, values[index]);
                pos += values[index].size();
            } else ++pos;
        }
    }
    return text;
}
} // namespace

extern "C" xbase::XBaseEngine* shell_engine();

namespace {

using sqlsel::DiagnosticCode;
struct UnsupportedSelect : std::runtime_error { using std::runtime_error::runtime_error; };
struct QueryExecution;
} // namespace
namespace sqlsel {
// TPC-DS round 1 (2026-12-11): runs a pending WITH name or derived table the
// first time the statement reads it. Defined beside register_relation.
const QueryResult* materialize_pending_relation(QueryExecution& execution, const std::string& key);
// DQ-0263: registers the workspace's view `name` as a pending relation. False
// when there is no such view, or an open table of that name hides it.
bool register_view(QueryExecution& execution, const std::string& name, const std::string& key);
} // namespace sqlsel
namespace {
struct QueryExecution {
    sqlsel::SelectContext context;
    // WM-3c: the CLI's work-area operations, or null (the ODBC driver, and any
    // context-built execution). `if (execution.cli)` reads as it always did.
    const sqlsel::detail::CliHooks* cli = nullptr;
    int parallel_workers = 0;
    std::vector<sqlsel::Diagnostic> diagnostics;
    std::unordered_map<xbase::DbArea*, std::uint64_t> cursors;
    // DQ-0243: the statement's first table, whose code page an expression's
    // text is shown in (a plain column knows its own table).
    std::string shown_table;
    // AIF-177 D7 (ODBC-018): upper-cased identifiers the statement may use as
    // field names. With an external decoder, a materialized JOIN source decodes
    // only these, so an unused field it cannot decode does not fail the query.
    // all_fields keeps every field (SELECT *, alias.*, or text not analysed).
    bool all_fields = true;
    std::unordered_set<std::string> referenced_fields;
    // DQ-0466: the rows of an UPDATE or DELETE. A row that cannot be read is an
    // error, and a memo keeps its object number until read_memos() gives its text.
    bool writes = false;
    // TPC-H gaps round C (2026-12-11, owner card "Go C as planned"): derived
    // tables and WITH names, each materialized ONCE per statement and kept in
    // memory (no temporary file). Keyed by upper-cased name; a name here
    // shadows an open table of the same name, as a CTE does in SQL.
    std::unordered_map<std::string, std::shared_ptr<sqlsel::QueryResult>> relations;
    std::size_t derived_counter = 0;
    // TPC-DS round 1 (2026-12-11, owner card "Structural check, 2-round tag"):
    // a WITH name or derived table is only REGISTERED when the statement is
    // read, and runs the first time something reads its rows. A statement
    // refused while its text is checked (FROM, select list, ORDER BY, ...) so
    // runs nothing: TPC-DS Q75 ran all its WITH bodies for 14.85 s and was then
    // refused on its FROM clause.
    struct PendingRelation {
        std::string body;                    // the query text
        std::vector<std::string> columns;    // a column list, or empty
        std::string label;                   // "WITH name" / "derived table alias"
        bool running = false;                // guards a name that reads itself
        bool view = false;                   // DQ-0263: a view of the workspace
    };
    std::unordered_map<std::string, std::shared_ptr<PendingRelation>> pending_relations;
    // DQ-0263: views. A view's rows are kept for the whole statement, so one
    // read twice (also by another view) runs once. views_running is the chain
    // being run now, which is how a circle is seen. views_hidden: warned once.
    std::unordered_map<std::string, std::shared_ptr<sqlsel::QueryResult>> view_results;
    std::vector<std::string> views_running;
    std::unordered_set<std::string> views_hidden;
    static std::string relation_key(const std::string& name) {
        std::string key = name;
        for (char& c : key) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return key;
    }
    // A WITH name or derived table first, then a view of the workspace.
    bool is_relation(const std::string& name) {
        const std::string key = relation_key(name);
        if (relations.count(key) != 0 || pending_relations.count(key) != 0) return true;
        return context.find_view && sqlsel::register_view(*this, name, key);
    }
    // The relation's rows, run now if still pending; null when `name` is not a
    // relation or running it failed (its refusal is already reported).
    const sqlsel::QueryResult* relation(const std::string& name) {
        const std::string key = relation_key(name);
        const auto it = relations.find(key);
        if (it != relations.end()) return it->second.get();
        if (pending_relations.count(key) == 0) return nullptr;
        return sqlsel::materialize_pending_relation(*this, key);
    }
    xbase::DbArea* resolve(const std::string& name) {
        auto* area = context.resolve_table ? context.resolve_table(name) : nullptr;
        if (area && !area->isOpen()) return nullptr;
        if (area && cli && shown_table.empty()) shown_table = area->filename();
        if (area && !cli) {
            cursors.emplace(area, area->recno64());
            for (const auto& f : area->fields()) {
                if (!context.decode_field && (f.type == 'M' || f.type == 'G' || f.type == 'P' || f.type == 'W'))
                    throw UnsupportedSelect(sql_message(MessageId::SqlselExternalSelectMemoDecodingIsNotSupported));
            }
        }
        return area;
    }
    ~QueryExecution() {
        for (const auto& [area, recno] : cursors) {
            try { area->gotoRec64(recno); } catch (...) {}
        }
    }
};
#ifndef SQLSEL_CORE_ONLY
QueryExecution cli_execution() {
    QueryExecution result;
    result.cli = &sqlsel::detail::cli_hooks();
    result.context.resolve_table = sqlsel::detail::resolve_sqlsel_area;
    result.context.find_view = sqlsel::detail::find_workspace_view;   // DQ-0263
    // WM-3b: reads lock under the DML context's owner, so a SELECT inside a
    // transaction is recognised as the holder of that transaction's tables.
    result.context.lock_owner = ::sqlsel::dml_context_owner(::sqlsel::current_dml_context());
    result.parallel_workers = cli::Settings::parallelWorkers();
    return result;
}
#endif

// A field whose cell holds only the number of an object in the memo file.
bool stored_in_memo_file(const xbase::DbArea& area, int field1) {
    const char type = area.fields()[static_cast<std::size_t>(field1 - 1)].type;
    return type == 'M' || type == 'W' || type == 'G' || type == 'P';
}

// DQ-0466: the content of a memo cell for an UPDATE or DELETE, on the CLI, over
// ODBC and in the SQL server alike. It never falls back to the object number:
// a memo that cannot be read throws, and the statement changes nothing.
std::string memo_content_for_write(xbase::DbArea& area, int field1, const std::string& stored,
                                   std::uint64_t recno) {
    std::string content;
    bool read = false;
    if (area.versionByte() == xbase::DBF_VERSION_64) {
        if (!xbase::is_x64_memo_field(area, field1) && !xbase::is_x64_blob_field(area, field1)) return stored;
        const std::uint64_t id = xbase::parse_u64_or_zero(stored);
        if (id == 0 || id == dottalk::memo::kSpaceFilledMemoSlot) return {};
        auto* store = dynamic_cast<dottalk::memo::MemoStore*>(cli_memo::memo_store_for(area));
        read = store && store->get_payload_id(id, content);
    } else {
#ifndef SQLSEL_CORE_ONLY
        if (cli_memo::x64_blob_bytes(area, field1, stored, content, &read)) {
            if (read) return content;
        } else {
            std::string reason;
            const auto answer = cli_memo::read_memo_text_strict(area, field1, stored, content, reason);
            if (answer == cli_memo::MemoTextAnswer::NotMemo) return stored;
            read = answer == cli_memo::MemoTextAnswer::Text;
        }
#endif
    }
    if (!read)
        throw std::runtime_error(area.fields()[static_cast<std::size_t>(field1 - 1)].name +
                                 sql_message(MessageId::SqlselTheMemoOfRecordCouldNotBeRead, std::to_string(recno)));
    return content;
}

// What a cell of a memo or BLOB field holds in a row read here: the memo's text,
// as a single-table SELECT gives it (tuple_builder), or the BLOB's bytes, as over
// ODBC (the driver's decode_field); display alone turns those into "<blob N
// bytes>" (emit_query_result). Until DQ-0466 a memo kept its object number here,
// so a join showed it. An UPDATE or DELETE reads its memos in read_memos().
std::string stored_cell_value(const QueryExecution& execution, xbase::DbArea& area, int field1,
                              std::string value) {
#ifndef SQLSEL_CORE_ONLY
    if (execution.cli) {
        std::string bytes;
        if (cli_memo::x64_blob_bytes(area, field1, value, bytes)) return bytes;
        return cli_memo::resolve_display_value(area, field1, value);
    }
#endif
    return value;
}

void execution_decode(QueryExecution& execution, const dottalk::TupleBuildPlan& plan,
                      xbase::DbArea& area, dottalk::TupleRow& row) {
    if(execution.cli || !execution.context.decode_field) return;
    for(size_t i=0;i<plan.items.size();++i) if(plan.items[i].field1>0 && !dottalk::is_null_cell(row.cell_kind(i)))
        row.values[i]=execution.context.decode_field(area,plan.items[i].field1,row.values[i]);
}
dottalk::TupleBuildResult execution_build(QueryExecution& execution, const dottalk::TupleBuildPlan& plan, xbase::DbArea& area) {
    if (sqlsel::interrupt::should_stop()) {   // DQ-0051 check point: execute_select reports the stop
        dottalk::TupleBuildResult stopped;
        stopped.ok = false;
        stopped.error = sql_message(MessageId::SqlselStatementStopped);
        return stopped;
    }
    if (execution.cli) return execution.cli->build_tuple(plan);
    auto result=dottalk::build_tuple_for_area(plan, area);
    if(result.ok) execution_decode(execution,plan,area,result.row);
    return result;
}
// AIF-117: 22012 for a division by zero and 22018 for a CAST of text that is no
// number, on every path. The evaluator's reason reaches the message as text,
// through a predicate verdict, a projection or a DML value, so it is known by
// the refusal's own words.
DiagnosticCode refusal_code(DiagnosticCode code, const std::string& text) {
    if (code == DiagnosticCode::Information) return code;
    static const std::string zero = dottalk::expr::DivideByZero().what();
    if (text.find(zero) != std::string::npos) return DiagnosticCode::DivisionByZero;
    if (text.find(dottalk::expr::NotANumber::reason) != std::string::npos)
        return DiagnosticCode::InvalidCharacterValue;
    return code;
}

thread_local bool g_quiet_select = false;   // select_result: diagnostics are returned, not printed

class DiagnosticBuilder {
    QueryExecution& execution_;
    DiagnosticCode code_;
    std::ostringstream text_;
public:
    DiagnosticBuilder(QueryExecution& e, DiagnosticCode c) : execution_(e), code_(c) {}
    template<class T> DiagnosticBuilder& operator<<(const T& value) { text_ << value; return *this; }
    ~DiagnosticBuilder() {
        if (execution_.cli && !g_quiet_select) std::cout << text_.str();
        else {
            const std::string text = text_.str();
            execution_.diagnostics.emplace_back(refusal_code(code_, text), text);
        }
    }
};
DiagnosticBuilder diagnostic(QueryExecution& e, DiagnosticCode c) { return DiagnosticBuilder(e,c); }

std::string up(std::string s)   { return textio::up(std::move(s)); }
std::string trim(std::string s) { return textio::trim(std::move(s)); }

// Find a top-level keyword (outside single/double quotes), case-insensitive,
// bounded by non-identifier characters. Returns npos when absent.
std::size_t find_kw(const std::string& text, const std::string& kw, std::size_t from = 0) {
    const std::string U = up(text);
    const std::string K = up(kw);
    bool in_s = false, in_d = false;
    int paren_depth = 0;
    for (std::size_t i = from; i + K.size() <= U.size(); ++i) {
        const char c = U[i];
        if (c == '\'' && !in_d) { in_s = !in_s; continue; }
        if (c == '"'  && !in_s) { in_d = !in_d; continue; }
        if (in_s || in_d) continue;
        if (c == '(') { ++paren_depth; continue; }
        if (c == ')') { if (paren_depth > 0) --paren_depth; continue; }
        if (paren_depth != 0) continue;
        if (U.compare(i, K.size(), K) != 0) continue;
        const bool left_ok  = (i == 0) ||
                              !(std::isalnum(static_cast<unsigned char>(U[i - 1])) || U[i - 1] == '_');
        const std::size_t after = i + K.size();
        const bool right_ok = (after >= U.size()) ||
                              !(std::isalnum(static_cast<unsigned char>(U[after])) || U[after] == '_');
        if (left_ok && right_ok) return i;
    }
    return std::string::npos;
}

// AIF-177 D7 (ODBC-018): every identifier in the statement, upper-cased, as the
// set of names a field could be referenced by. A SUPERSET by construction: a
// keyword, alias, function or literal word only widens it, which costs a decode
// and never a wrong answer. Returns false (decode every field) on a select-all
// star or on text whose field use is not visible by name.
bool statement_field_references(const std::string& statement,
                                std::unordered_set<std::string>& names) {
    names.clear();
    const std::string U = up(statement);
    auto ident_start = [](char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; };
    auto ident_char = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
    // Tokens outside quotes, for classifying '*'. Words inside quotes are still
    // collected below; only their punctuation is ignored.
    std::vector<std::string> tokens;
    std::vector<std::size_t> stars;
    bool in_s = false, in_d = false;
    for (std::size_t i = 0; i < U.size();) {
        const char c = U[i];
        if (ident_start(c)) {
            std::size_t j = i;
            while (j < U.size() && ident_char(U[j])) ++j;
            const std::string word = U.substr(i, j - i);
            names.insert(word);
            if (!in_s && !in_d) tokens.push_back(word);
            i = j;
            continue;
        }
        if (c == '\'' && !in_d) in_s = !in_s;
        else if (c == '"' && !in_s) in_d = !in_d;
        else if (!in_s && !in_d && !std::isspace(static_cast<unsigned char>(c))) {
            // A macro (&) or name-indirect function can reach a field no name shows.
            if (c == '&') return false;
            if (c == '*') stars.push_back(tokens.size());
            tokens.push_back(std::string(1, c));
        }
        ++i;
    }
    for (const char* indirect : {"FIELD", "EVAL", "EVALUATE"})
        if (names.count(indirect)) return false;
    for (const std::size_t at : stars) {
        const std::string before = at > 0 ? tokens[at - 1] : std::string();
        const std::string after = at + 1 < tokens.size() ? tokens[at + 1] : std::string();
        if (before == "(" && after == ")") continue;                 // COUNT(*)
        if (after == "FROM" || after == "," || after.empty()) return false;
        if (before == "SELECT" || before == "DISTINCT" || before == "ALL" ||
            before == "," || before == ".") return false;            // select-all
        const bool operand_before = before == ")" || ident_char(before[0]);
        const bool operand_after = after == "(" || after == "." || ident_char(after[0]) ||
                                   after == "-" || after == "+";
        if (!operand_before || !operand_after) return false;          // not provably multiplication
    }
    return true;
}

std::vector<std::string> split_csv(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    bool in_single = false;
    bool in_double = false;
    int depth = 0;
    for (const char c : s) {
        if (c == '\'' && !in_double) in_single = !in_single;
        else if (c == '"' && !in_single) in_double = !in_double;
        else if (!in_single && !in_double && c == '(') ++depth;
        else if (!in_single && !in_double && c == ')' && depth > 0) --depth;
        if (c == ',' && !in_single && !in_double && depth == 0) {
            const std::string item = trim(cur);
            if (!item.empty()) out.push_back(item);
            cur.clear();
            continue;
        }
        cur.push_back(c);
    }
    const std::string last = trim(cur);
    if (!last.empty()) out.push_back(last);
    return out;
}

// v1 accepts bare column names only: NAME or TABLE.NAME. Anything else (a call,
// an operator, a literal) is reported, never silently mis-projected (R16d).
// Text with any parentheses that wrap ALL of it removed: `(a = b AND c = d)`
// -> `a = b AND c = d`. TPC-DS gaps round 2 (Q05): an ON written in
// parentheses hid its equality from the join's hash bucket, and a 685 x 7,212
// LEFT JOIN ran as a nested loop for 30 s.
std::string unwrap_parens(std::string s) {
    s = trim(s);
    while (s.size() >= 2 && s.front() == '(' && s.back() == ')') {
        int depth = 0;
        bool wraps = true, in_s = false;
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '\'') in_s = !in_s;
            if (in_s) continue;
            if (s[i] == '(') ++depth;
            else if (s[i] == ')' && --depth == 0 && i + 1 < s.size()) { wraps = false; break; }
        }
        if (!wraps) break;
        s = trim(s.substr(1, s.size() - 2));
    }
    return s;
}

bool is_bare_column(const std::string& s) {
    if (s.empty()) return false;
    int dots = 0;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c == '.') { if (++dots > 1) return false; continue; }
        if (!(std::isalnum(c) || c == '_')) return false;
    }
    if (s.front() == '.' || s.back() == '.') return false;
    // TPC-DS gaps round 2 (Q27, Q36): `NULL AS s_state` is the SQL NULL
    // literal, not a column named NULL.
    if (s.size() == 4 && up(s) == "NULL") return false;
    return !std::isdigit(static_cast<unsigned char>(s.front()));
}

// Numeric-literal test and typed comparison, matching the engine's P1.4 rule:
// compare numerically when BOTH sides are numeric literals, else as trimmed text.
// One ordering model, shared with relation equality (R16 orthogonality).
bool is_numeric_literal(const std::string& s) {
    if (s.empty()) return false;
    std::size_t i = 0;
    if (s[0] == '+' || s[0] == '-') i = 1;
    bool digit = false, dot = false;
    for (; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (std::isdigit(c)) { digit = true; continue; }
        if (c == '.' && !dot) { dot = true; continue; }
        return false;
    }
    return digit;
}

// DQ-0250 step 1 (2026-12-22 PT, ruling MS-d): the digits are compared, not the
// nearest doubles, which cannot tell apart values of more than 15 digits.
bool value_less(const std::string& a, const std::string& b) {
    if (is_numeric_literal(a) && is_numeric_literal(b))
        return dottalk::expr::compare_plain_numbers(a, b) < 0;
    return a < b;
}

// A column whose text was printed from a double: a B field, or a number SQLSEL
// computed (an aggregate, an expression). Its last digits are the printing's,
// so against ANOTHER column it still compares as a double: a B field holding
// 123456789012.12 prints 123456789012.1199951172 and equals the N field
// 123456789012.12. Two values of one such column need no exception.
bool column_is_approximate(const dottalk::TupleColumn& column) {
    return dottalk::column_text_from_double(column);
}

// ONE TEXT-EQUALITY RULE (2026-12-16 PT, comma-join hardening after Codex's
// review; owner card "Follow SET CASE everywhere"). SQLSEL's WHERE (Cmp::eval)
// has always compared text trimmed and, unless SET CASE ON, case-folded; the
// ODBC core folds always. The 2-table JOIN ON, GROUP BY, DISTINCT, the set
// operations and the hashed IN probe compared case-sensitively, so the same
// `ON a.K = b.K` kept 'abc' = 'ABC' with three tables and dropped it with two.
// Every SQLSEL equality and every hash key that stands for one now goes
// through sql_text_key, so the answer no longer depends on the plan.
// Ordering (value_less) is unchanged: this is about which rows are EQUAL.
bool sql_text_folds() {
#ifdef SQLSEL_CORE_ONLY
    return true;   // the driver core has no SET CASE; Cmp::eval folds there too
#else
    return !predx::get_case_sensitive();
#endif
}

// The text an equality compares (already trimmed): upper-cased unless SET CASE ON.
std::string sql_text_key(std::string t) {
    if (sql_text_folds())
        for (char& c : t) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return t;
}

// `approximate`: the two values come from different columns and one of them is
// column_is_approximate(); they are equal when their doubles are.
bool value_equal(const std::string& a_raw, const std::string& b_raw, bool approximate = false) {
    const std::string a = trim(a_raw);
    const std::string b = trim(b_raw);
    if (!a.empty() && !b.empty() && is_numeric_literal(a) && is_numeric_literal(b)) {
        if (dottalk::expr::compare_plain_numbers(a, b) == 0) return true;
        if (!approximate) return false;
        try { return std::stod(a) == std::stod(b); } catch (...) { return false; }
    }
    if (a == b) return true;
    return a.size() == b.size() && sql_text_folds() && sql_text_key(a) == sql_text_key(b);
}

// ---- ORDER BY and SQL NULL (AIF-169 P3a; R4 and owner cards 2026-11-29) ----
//
// NULL SORTS AS THE LOWEST VALUE: first under ASC, last under DESC -- the
// SQLite / SQL Server rule, so the SQLite oracle agrees with every default
// sort. An item may say NULLS FIRST or NULLS LAST, which wins in either
// direction. Every non-Present cell kind is NULL here (stored, computed and
// outer-join produced-absent alike), because R5 gives them one meaning.
// Before P3a the join sort ordered a produced-absent cell by its visible
// <UNMATCHED> text; that was a placeholder, recorded at the site as one.
enum class NullsOrder { Default, First, Last };

bool nulls_sort_first(bool descending, NullsOrder nulls) {
    if (nulls == NullsOrder::First) return true;
    if (nulls == NullsOrder::Last) return false;
    return !descending;
}

// Strict weak ordering over ONE sort key.
bool sql_order_before(const std::string& a, dottalk::TupleCellKind a_kind,
                      const std::string& b, dottalk::TupleCellKind b_kind,
                      bool descending, NullsOrder nulls) {
    const bool a_null = dottalk::is_null_cell(a_kind);
    const bool b_null = dottalk::is_null_cell(b_kind);
    if (a_null || b_null) {
        if (a_null && b_null) return false;
        const bool first = nulls_sort_first(descending, nulls);
        return a_null ? first : !first;
    }
    return descending ? value_less(b, a) : value_less(a, b);
}

bool sql_order_equal(const std::string& a, dottalk::TupleCellKind a_kind,
                     const std::string& b, dottalk::TupleCellKind b_kind) {
    const bool a_null = dottalk::is_null_cell(a_kind);
    const bool b_null = dottalk::is_null_cell(b_kind);
    if (a_null || b_null) return a_null && b_null;
    return value_equal(a, b);
}

// The modifiers after an ORDER BY key: [ASC|DESC] [NULLS FIRST|NULLS LAST].
// The bad-direction wording is the one SQLSEL has always printed (a regression
// asserts it), so it is kept word for word.
bool parse_order_modifiers(std::istream& in, bool& descending, NullsOrder& nulls,
                           std::string& error) {
    descending = false;
    nulls = NullsOrder::Default;
    std::vector<std::string> raw;
    for (std::string token; in >> token;) raw.push_back(token);
    std::size_t i = 0;
    if (i < raw.size() && up(raw[i]) != "NULLS") {
        const std::string direction = up(raw[i]);
        if (direction != "ASC" && direction != "DESC") {
            error = sql_message(MessageId::SqlselOrderDirection, raw[i]);
            return false;
        }
        descending = direction == "DESC";
        ++i;
    }
    if (i < raw.size() && up(raw[i]) == "NULLS") {
        const std::string which = i + 1 < raw.size() ? up(raw[i + 1]) : std::string();
        if (which != "FIRST" && which != "LAST") {
            error = sql_message(MessageId::SqlselOrderNulls);
            return false;
        }
        nulls = which == "FIRST" ? NullsOrder::First : NullsOrder::Last;
        i += 2;
    }
    if (i < raw.size()) {
        error = sql_message(MessageId::SqlselOrderByUnexpectedAfterTheKeyExpected, raw[i]);
        return false;
    }
    return true;
}

const char* nulls_order_label(bool descending, NullsOrder nulls) {
    return nulls_sort_first(descending, nulls) ? " NULLS FIRST" : " NULLS LAST";
}

// ---- Typed ORDER BY (owner card 2026-12-10: "Go, typed comparison") ----
//
// Before this round every sort compared two values with value_less: as
// numbers when BOTH looked numeric, else as text. That is type-blind (a C
// field holding '9' and '10' sorted 9 before 10, which no SQL engine does)
// and it is not a strict weak ordering ('10a' < '9' < '10' < '10a' loops).
// A sort key now compares by the COLUMN's declared type:
//   C, V, M and other text      right-trimmed binary text (SQL PAD SPACE);
//   N, F, I, B, Y               numbers; a blank or unparseable cell sorts
//                               below every number, among its kind by text;
//   D, T                        binary text of the stored stamp (YYYYMMDD);
//   L                           F before T, anything else below both;
//   unresolved (' ')            numbers when EVERY non-NULL, non-blank cell
//                               of the column parses as one, else text.
// Each comparison class is a total order, so the sort is well defined.
// NULL placement is unchanged: sql_order_before's rule (NULL lowest).
enum class OrderCompare { Text, Number, Logical };

OrderCompare order_compare_for_type(char ftype) {
    switch (std::toupper(static_cast<unsigned char>(ftype))) {
        case 'N': case 'F': case 'I': case 'B': case 'Y': return OrderCompare::Number;
        case 'L': return OrderCompare::Logical;
        default: return OrderCompare::Text;
    }
}

bool order_type_resolved(char ftype) { return ftype != ' ' && ftype != '\0'; }

// One decorated key cell. text views the caller's string, so the rows must
// not move while the cells are alive (the sorts below permute indices).
struct OrderCell {
    bool null = false;
    int rank = 0;          // class rank inside a comparison kind
    double number = 0.0;
    std::string_view text;
};

std::string_view order_rtrim(std::string_view v) {
    while (!v.empty() && (v.back() == ' ' || v.back() == '\t' || v.back() == '\r' || v.back() == '\n'))
        v.remove_suffix(1);
    return v;
}

std::string_view order_trim(std::string_view v) {
    v = order_rtrim(v);
    while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.remove_prefix(1);
    return v;
}

OrderCell make_order_cell(const std::string& value, bool is_null, OrderCompare kind) {
    OrderCell cell;
    cell.null = is_null;
    if (is_null) return cell;
    if (kind == OrderCompare::Text) {
        cell.text = order_rtrim(value);
        return cell;
    }
    cell.text = order_trim(value);
    if (kind == OrderCompare::Number) {
        const std::string t(cell.text);
        if (is_numeric_literal(t)) {
            try { cell.number = std::stod(t); cell.rank = 1; } catch (...) { cell.rank = 0; }
        }
        return cell;
    }
    // Logical
    std::string u(cell.text);
    for (char& c : u) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (u == "T" || u == ".T." || u == "Y" || u == "TRUE") cell.rank = 2;
    else if (u == "F" || u == ".F." || u == "N" || u == "FALSE") cell.rank = 1;
    return cell;
}

// Three-way compare of two non-NULL cells of one kind.
int order_cell_compare(const OrderCell& a, const OrderCell& b, OrderCompare kind) {
    if (kind != OrderCompare::Text) {
        if (a.rank != b.rank) return a.rank < b.rank ? -1 : 1;
        if (kind == OrderCompare::Number && a.rank == 1) {
            if (a.number < b.number) return -1;
            if (b.number < a.number) return 1;
            // One double can stand for several long values (DQ-0250).
            return dottalk::expr::compare_plain_numbers(a.text, b.text);
        }
        if (kind == OrderCompare::Logical && a.rank > 0) return 0;
    }
    const int c = a.text.compare(b.text);   // char_traits<char>: unsigned bytes
    return c < 0 ? -1 : (c > 0 ? 1 : 0);
}

struct OrderKeySpec {
    std::size_t position = 0;     // column position (multi-key sorts)
    bool descending = false;
    NullsOrder nulls = NullsOrder::Default;
    OrderCompare compare = OrderCompare::Text;
};

// Sorts row INDICES 0..n-1 by decorated cells (cells[row * keys + k]).
// Ties keep input order, so the result equals std::stable_sort over the
// same keys. With 0 <= top_n < n only the first top_n positions are sorted
// (Top-N); the rest follow in no stated order and the caller discards them.
std::vector<std::size_t> order_indices(const std::vector<OrderCell>& cells,
                                       const std::vector<OrderKeySpec>& keys,
                                       std::size_t n, long long top_n) {
    std::vector<std::size_t> index(n);
    for (std::size_t i = 0; i < n; ++i) index[i] = i;
    const std::size_t width = keys.size();
    const auto before = [&](std::size_t ia, std::size_t ib) {
        for (std::size_t k = 0; k < width; ++k) {
            const OrderCell& a = cells[ia * width + k];
            const OrderCell& b = cells[ib * width + k];
            if (a.null || b.null) {
                if (a.null && b.null) continue;
                const bool first = nulls_sort_first(keys[k].descending, keys[k].nulls);
                return a.null ? first : !first;
            }
            const int c = order_cell_compare(a, b, keys[k].compare);
            if (c == 0) continue;
            return keys[k].descending ? c > 0 : c < 0;
        }
        return ia < ib;
    };
    if (top_n >= 0 && static_cast<std::size_t>(top_n) < n) {
        std::partial_sort(index.begin(), index.begin() + top_n, index.end(), before);
    } else {
        std::sort(index.begin(), index.end(), before);
    }
    return index;
}

template <class Row>
void apply_order(std::vector<Row>& rows, const std::vector<std::size_t>& index) {
    std::vector<Row> ordered;
    ordered.reserve(rows.size());
    for (const std::size_t i : index) ordered.push_back(std::move(rows[i]));
    rows = std::move(ordered);
}

// The single-key plain scan's sort: Row carries key (std::string) and
// key_null (bool). Typed by the ORDER BY field's declared type.
template <class Row>
void sort_single_key_rows(std::vector<Row>& rows, OrderCompare compare, bool descending,
                          NullsOrder nulls, long long top_n) {
    std::vector<OrderKeySpec> keys(1);
    keys[0].descending = descending;
    keys[0].nulls = nulls;
    keys[0].compare = compare;
    std::vector<OrderCell> cells;
    cells.reserve(rows.size());
    for (const Row& row : rows) cells.push_back(make_order_cell(row.key, row.key_null, compare));
    const auto index = order_indices(cells, keys, rows.size(), top_n);
    cells.clear();
    apply_order(rows, index);
}

// One ORDER BY item split into its key text and modifiers. The key is the
// first token when the rest parses as modifiers (the long-standing form,
// whose refusal wording regressions pin); otherwise trailing modifiers are
// peeled from the end so an expression key with spaces -- SUBSTR(a, 1, 5)
// DESC -- keeps its text. A key of one token followed by a word that is not
// a modifier still gets the old refusal.
struct OrderItemText {
    std::string key;
    bool descending = false;
    NullsOrder nulls = NullsOrder::Default;
};

bool parse_order_item(const std::string& item, OrderItemText& out, std::string& error) {
    out = OrderItemText{};
    std::istringstream in(item);
    std::string first;
    in >> first;
    if (first.empty()) { error = sql_message(MessageId::SqlselOrderByItemIsEmpty); return false; }
    std::string modifier_error;
    if (first.find('(') == std::string::npos &&
        parse_order_modifiers(in, out.descending, out.nulls, modifier_error)) {
        out.key = first;
        return true;
    }
    // Peel [ASC|DESC] [NULLS FIRST|LAST] from the end.
    std::string rest = trim(item);
    const auto peel_word = [&](std::string& text) -> std::string {
        const std::size_t space = text.find_last_of(" \t");
        if (space == std::string::npos) return std::string();
        const std::string word = text.substr(space + 1);
        return word;
    };
    const auto drop_word = [&](std::string& text) {
        const std::size_t space = text.find_last_of(" \t");
        text = trim(text.substr(0, space));
    };
    std::string word = up(peel_word(rest));
    if (word == "FIRST" || word == "LAST") {
        std::string probe = rest;
        drop_word(probe);
        if (up(peel_word(probe)) == "NULLS") {
            out.nulls = word == "FIRST" ? NullsOrder::First : NullsOrder::Last;
            drop_word(probe);
            rest = probe;
            word = up(peel_word(rest));
        }
    }
    if (word == "ASC" || word == "DESC") {
        out.descending = word == "DESC";
        drop_word(rest);
    }
    // TPC-DS round 3 (Q36 Q70 Q86): a CASE expression is a key too.
    const bool expression_key = rest.find('(') != std::string::npos ||
                                rest.find_first_of("+-*/|") != std::string::npos ||
                                find_kw(rest, "CASE") == 0;
    if (!expression_key || rest.empty()) {
        error = modifier_error.empty() ? sql_message(MessageId::SqlselInvalidOrderByItem, item) : modifier_error;
        return false;
    }
    out.key = rest;
    return true;
}

bool parse_order_list(const std::string& text, std::vector<OrderItemText>& out,
                      std::string& error, std::string* failed_item = nullptr) {
    out.clear();
    for (const std::string& item : split_csv(text)) {
        OrderItemText one;
        if (!parse_order_item(item, one, error)) {
            if (failed_item) *failed_item = item;
            return false;
        }
        out.push_back(std::move(one));
    }
    if (out.empty()) { error = sql_message(MessageId::SqlselOrderByRequiresAtLeastOneKey); return false; }
    return true;
}

bool is_identifier(const std::string& s) {
    if (s.empty() || std::isdigit(static_cast<unsigned char>(s.front()))) return false;
    return std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '_';
    });
}

// TPC-DS gaps round 2 (Q16 Q32 Q62 Q92 Q94 Q95 Q99): a select-list alias may
// be a quoted identifier, `AS "order count"`, as SQL allows; the quotes are
// dropped and the name keeps its case and spaces. True when the alias is an
// identifier or such a quoted name.
bool accept_select_alias(std::string& label) {
    if (label.size() >= 3 && label.front() == '"' && label.back() == '"' &&
        label.find('"', 1) == label.size() - 1) {
        label = label.substr(1, label.size() - 2);
        return true;
    }
    return is_identifier(label);
}

// AIF-177 (owner ruling 2026-12-07, option A): a select-list column alias
// without AS, as SQL-92 allows (`<derived column> ::= <value expression>
// [ [AS] <column name> ]`). SQL Server writes every linked-server row query
// that way: `SELECT Tbl1002.Journal_ID Col1005, ... ORDER BY Col1005 ASC`.
// Each item `<expr> <identifier>` is rewritten to `<expr> AS <identifier>`
// before anything else reads the list, so every projection path (plain,
// expression, aggregate, JOIN) and ORDER BY see the one form they already know.
// Rewritten only when the item has no top-level AS, the last top-level word is
// an identifier that is not a keyword, and the text before it ends an
// expression (a name, a number, a closing parenthesis or quote) and does not
// end in an operator word. Anything else is left exactly as written.
std::string add_implicit_alias(const std::string& raw) {
    const std::string item = trim(raw);
    if (find_kw(item, "AS") != std::string::npos) return item;
    bool in_s = false, in_d = false;
    int depth = 0;
    std::size_t split = std::string::npos;   // last top-level whitespace
    for (std::size_t i = 0; i < item.size(); ++i) {
        const char c = item[i];
        if (c == '\'' && !in_d) { in_s = !in_s; continue; }
        if (c == '"' && !in_s) { in_d = !in_d; continue; }
        if (in_s || in_d) continue;
        if (c == '(') { ++depth; continue; }
        if (c == ')') { if (depth > 0) --depth; continue; }
        if (depth == 0 && std::isspace(static_cast<unsigned char>(c))) split = i;
    }
    if (split == std::string::npos || in_s || in_d || depth != 0) return item;
    const std::string head = trim(item.substr(0, split));
    const std::string alias = trim(item.substr(split + 1));
    if (head.empty() || !is_identifier(alias)) return item;
    static const std::array<const char*, 18> not_alias{{
        "END", "NULL", "TRUE", "FALSE", "ASC", "DESC", "AND", "OR", "NOT", "IS",
        "LIKE", "IN", "BETWEEN", "THEN", "ELSE", "WHEN", "CASE", "ESCAPE"}};
    const std::string alias_up = up(alias);
    for (const char* kw : not_alias) if (alias_up == kw) return item;
    const unsigned char last = static_cast<unsigned char>(head.back());
    if (!(std::isalnum(last) || last == '_' || last == ')' || last == '\'' || last == '"')) return item;
    // The word that ends `head`, when it is a word: an operator word means
    // `alias` is its operand (`x IS y`, `NOT y`), not a label.
    std::size_t word_start = head.size();
    while (word_start > 0) {
        const unsigned char c = static_cast<unsigned char>(head[word_start - 1]);
        if (!(std::isalnum(c) || c == '_')) break;
        --word_start;
    }
    const std::string head_word = up(head.substr(word_start));
    static const std::array<const char*, 13> operator_words{{
        "AND", "OR", "NOT", "IS", "LIKE", "IN", "BETWEEN", "THEN", "ELSE", "WHEN",
        "CASE", "ESCAPE", "DISTINCT"}};
    for (const char* kw : operator_words) if (head_word == kw) return item;
    return head + " AS " + alias;
}
std::string add_implicit_aliases(const std::string& select_list) {
    if (trim(select_list) == "*") return select_list;
    std::string out;
    for (const std::string& item : split_csv(select_list)) {
        if (!out.empty()) out += ", ";
        out += add_implicit_alias(item);
    }
    return out.empty() ? select_list : out;
}

struct TableRef {
    std::string name;
    std::string alias;
    xbase::DbArea* area = nullptr;
    const sqlsel::QueryResult* relation = nullptr;   // round C: a derived table or WITH name
};

// The short name a derived/WITH column is known by: its label after the last
// dot ("c.c_custkey" -> "c_custkey"), as SQL names a derived column.
std::string relation_column_field(const dottalk::TupleColumn& column) {
    const std::string& label = column.name.empty() ? column.field : column.name;
    const std::size_t dot = label.rfind('.');
    return dot == std::string::npos ? label : label.substr(dot + 1);
}



bool parse_table_ref(const std::string& text, TableRef& out, std::string& error) {
    if (text.find('"') != std::string::npos) {
        // unquote_identifiers has taken the quotes off every name that can
        // stand alone; what is left has a space or is a reserved word.
        error = sql_message(MessageId::SqlselAQuotedTableNameOrAliasMust, trim(text));
        return false;
    }
    std::istringstream in(text);
    std::vector<std::string> words;
    for (std::string word; in >> word;) words.push_back(word);
    if (words.empty()) {
        error = sql_message(MessageId::SqlselExpectedATableName);
        return false;
    }
    if (words.size() == 1) {
        out.name = words[0];
        out.alias = words[0];
    } else if (words.size() == 2) {
        out.name = words[0];
        out.alias = words[1];
    } else if (words.size() == 3 && up(words[1]) == "AS") {
        out.name = words[0];
        out.alias = words[2];
    } else {
        error = sql_message(MessageId::SqlselExpectedTableAsAlias);
        return false;
    }
    if (!is_identifier(out.name) || !is_identifier(out.alias)) {
        error = sql_message(MessageId::SqlselTableNamesAndAliasesMustBeIdentifiers);
        return false;
    }
    return true;
}

struct ResolvedColumn {
    int side = -1;
    std::size_t field_index = 0;
    std::string label;
    char type = ' ';
};

std::optional<std::size_t> field_index_ci(xbase::DbArea& area, const std::string& name) {
    const auto& fields = area.fields();
    const std::string want = up(name);
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (up(fields[i].name) == want) return i;
    }
    return std::nullopt;
}

bool qualifier_matches(const TableRef& table, const std::string& qualifier) {
    return up(qualifier) == up(table.alias) || up(qualifier) == up(table.name);
}

} // namespace
namespace sqlsel {
std::vector<std::string> split_top_level_bool(const std::string& text, const char* kw);
} // namespace sqlsel
namespace {

bool resolve_join_column(const std::string& token,
                         const TableRef& left,
                         const TableRef& right,
                         bool require_qualified,
                         ResolvedColumn& out,
                         std::string& error) {
    if (!is_bare_column(token)) {
        error = "'" + token + sql_message(MessageId::SqlselIsNotAColumnName);
        return false;
    }
    const std::size_t dot = token.find('.');
    const std::string qualifier = dot == std::string::npos ? "" : token.substr(0, dot);
    const std::string field = dot == std::string::npos ? token : token.substr(dot + 1);
    if (require_qualified && qualifier.empty()) {
        error = sql_message(MessageId::SqlselJoinOnColumnsMustBeQualifiedGot, token);
        return false;
    }

    const bool may_left = qualifier.empty() || qualifier_matches(left, qualifier);
    const bool may_right = qualifier.empty() || qualifier_matches(right, qualifier);
    const auto li = may_left ? field_index_ci(*left.area, field) : std::nullopt;
    const auto ri = may_right ? field_index_ci(*right.area, field) : std::nullopt;
    if (li && ri) {
        error = sql_message(MessageId::SqlselColumnAmbiguous, token);
        return false;
    }
    if (!li && !ri) {
        error = sql_message(MessageId::SqlselColumnWasNotFoundInEitherJoined, token);
        return false;
    }
    out.side = li ? 0 : 1;
    out.field_index = li ? *li : *ri;
    const auto& fd = (li ? left.area : right.area)->fields()[out.field_index];
    out.type = fd.type;
    out.label = (li ? left.alias : right.alias) + "." + fd.name;
    return true;
}

// SQLSEL JOIN is a statement over two independently open xBase tables. Saving
// two cursors makes the statement session-neutral; it does not make the two
// reads one point in time. This guard does that with the engine's own
// cooperative shared reader seam. Leases are taken without waiting, in a path-based
// canonical order, so two reversed JOINs cannot form an AB-BA wait. A lock the
// current owner already held is preserved; SQLSEL releases only its reader leases.
struct JoinReadTransaction {
    struct Held {
        xbase::DbArea* area = nullptr;
        bool acquired_here = false;
    };

    std::array<Held, 2> held{};
    std::size_t held_count = 0;
    std::string first_name;
    std::string second_name;
    std::string error;
    bool ready = false;
    xbase::locks::Owner owner_;
    xbase::locks::ReadLockFailure failure = xbase::locks::ReadLockFailure::None;

    static std::string path_key(const xbase::DbArea& area) {
        const std::string raw = std::filesystem::path(area.filename())
                                    .lexically_normal().generic_string();
        return up(raw) + "\n" + raw;
    }

    static std::string table_name(const xbase::DbArea& area) {
        return up(std::filesystem::path(area.filename()).stem().string());
    }

    static bool owned_by_current_process(const xbase::DbArea& area) {
        xbase::locks::LockHolder holder;
        return xbase::locks::table_lock_holder(area, &holder) &&
               holder.owner_id == xbase::locks::current_owner().id;
    }

    JoinReadTransaction(xbase::DbArea& a, xbase::DbArea& b, const xbase::locks::Owner& owner) : owner_(owner) {
        std::array<xbase::DbArea*, 2> order{{&a, &b}};
        std::sort(order.begin(), order.end(), [](const auto* lhs, const auto* rhs) {
            return path_key(*lhs) < path_key(*rhs);
        });
        first_name = table_name(*order[0]);
        second_name = table_name(*order[1]);

        for (std::size_t i = 0; i < order.size(); ++i) {
            xbase::DbArea* area = order[i];
            if (i > 0 && area == order[i - 1]) continue;

            std::string lock_error;
            if (!xbase::locks::try_lock_read(*area, owner_, &lock_error, &failure)) {
                error = table_name(*area) + ": " +
                        (lock_error.empty() ? sql_message(MessageId::SqlselTableLockRefused) : lock_error);
                release_acquired();
                return;
            }
            held[held_count++] = Held{area, true};
        }
        ready = true;
    }

    ~JoinReadTransaction() { release_acquired(); }

    JoinReadTransaction(const JoinReadTransaction&) = delete;
    JoinReadTransaction& operator=(const JoinReadTransaction&) = delete;

private:
    void release_acquired() noexcept {
        while (held_count > 0) {
            Held& one = held[--held_count];
            if (one.acquired_here && one.area) {
                std::string ignored;
                (void)xbase::locks::unlock_read(
                    *one.area, owner_, &ignored);
            }
        }
    }
};

// AIF-169 P3a: `nulls`, when given, receives each field's STORED null bit (VFP
// `_NullFlags` or x64 trailing bitmap), parallel to `values`. A null field's
// value is returned empty; the caller turns the bit into TupleCellKind::Null.
bool read_area_row(QueryExecution& execution, xbase::DbArea& area, std::vector<std::string>& values,
                   std::vector<bool>* nulls = nullptr) {
    try {
        if (!area.readCurrent()) return false;
        values.clear();
        values.reserve(area.fields().size());
        if (nulls) nulls->assign(area.fields().size(), false);
        int field1 = 0;
        for (const auto& fd : area.fields()) {
            ++field1;
            const bool is_null = area.fieldIsNullable(field1) && area.fieldIsNullFromBuffer(field1);
            if (nulls) (*nulls)[static_cast<std::size_t>(field1 - 1)] = is_null;
            values.push_back(is_null ? std::string() : xfg::getFieldAsString(area, fd.name));
            if (!is_null && execution.cli && stored_in_memo_file(area, field1))
                values.back() = stored_cell_value(execution, area, field1, values.back());
            // An unreferenced field keeps its native text: no consumer reads it.
            if(!is_null && !execution.cli && execution.context.decode_field &&
               (execution.all_fields || execution.referenced_fields.count(up(fd.name))))
                values.back()=execution.context.decode_field(area,field1,values.back());
        }
        return true;
    } catch (...) {
        if(!execution.cli) throw;
        return false;
    }
}

// READ-PATH (2026-12-10, owner go): the row reader for join sources.
//
// read_area_row() above is called right after a gotoRec64(), and both of them
// read the record from disk and decode EVERY field: two seeks, two reads and
// two full decodes per row. This reader does the work once, and only what the
// statement can use:
//   1. one RAW read per row (gotoRec64Raw: bytes + deleted flag, no decode);
//   2. sequential scans read a block of records (about 64 KB) per seek
//      (DbArea::readRecordBlock) instead of one record per seek;
//   3. a field whose name appears nowhere in the statement text is not
//      decoded (statement_field_references: the same lexical superset ODBC-018
//      uses; SELECT *, alias.*, a macro or FIELD()/EVAL() turn it off).
// Values are the strings read_area_row would have produced: the field is
// found by the same name lookup, decoded by the same codec
// (decodeFieldFromBuffer == loadFieldsFromBuffer per field), rtrimmed the same
// way, and handed to the same external decoder. Null bits come from the same
// record buffer. On a failed block read the reader falls back to the per-row
// raw read, which fails exactly where the old read failed.
//
// The work area is left as the old loops left it: positioned on the last row
// read, with every field decoded (one full readCurrent() at the end).
// SINGLE-TABLE ROUND (2026-12-10): the block-read half of SourceRowReader,
// shared with the single-table scan. Positions the area on a record RAW (bytes
// + deleted flag, no decode: the gotoRec64Raw contract), serving sequential
// records from one ~64 KB block read and falling back to a single raw read
// where the block did not cover the record. On destruction the area is left
// as the old full-decode navigation left it: on the last record read, with
// every field decoded.
class RawBlockCursor {
public:
    explicit RawBlockCursor(xbase::DbArea& area) : area_(area) {
        rec_len_ = static_cast<std::size_t>(area.recLength64());
        per_block_ = rec_len_ == 0 ? 1 : std::max<std::size_t>(1, kBlockBytes / rec_len_);
    }
    RawBlockCursor(const RawBlockCursor&) = delete;
    RawBlockCursor& operator=(const RawBlockCursor&) = delete;
    ~RawBlockCursor() {
        if (!used_) return;
        try { if (area_.recno64() >= 1) area_.readCurrent(); } catch (...) {}
    }

    // A record of an ascending scan: served from the current block, or a new
    // block starting at it.
    bool sequential(std::uint64_t recno) {
        if (sqlsel::interrupt::should_stop()) return false;   // DQ-0051 check point
        if (rec_len_ == 0) return at(recno);
        if (recno < block_first_ || recno >= block_first_ + block_count_) {
            block_first_ = recno;
            block_count_ = 0;
            try { block_count_ = area_.readRecordBlock(recno, per_block_, block_); }
            catch (...) { block_count_ = 0; }
        }
        if (recno >= block_first_ && recno < block_first_ + block_count_) {
            used_ = true;
            return area_.loadRecordRaw(recno, block_.data() + (recno - block_first_) * rec_len_, rec_len_);
        }
        return at(recno);
    }

    // A record reached in any order (an index probe): one raw read.
    bool at(std::uint64_t recno) {
        if (sqlsel::interrupt::should_stop()) return false;   // DQ-0051 check point
        used_ = true;
        try { return area_.gotoRec64Raw(recno); } catch (...) { return false; }
    }

private:
    static constexpr std::size_t kBlockBytes = 64 * 1024;
    xbase::DbArea& area_;
    bool used_ = false;
    std::size_t rec_len_ = 0;
    std::size_t per_block_ = 1;
    std::vector<char> block_;
    std::uint64_t block_first_ = 0;
    std::size_t block_count_ = 0;
};

class SourceRowReader {
public:
    SourceRowReader(QueryExecution& execution, xbase::DbArea& area)
        : execution_(execution), area_(area), cursor_(area) {
        const auto& fields = area.fields();
        slot_.reserve(fields.size());
        needed_.reserve(fields.size());
        for (const auto& fd : fields) {
            const int idx0 = xfg::resolve_field_index_std(area, fd.name);
            slot_.push_back(idx0 < 0 ? 0 : idx0 + 1);
            needed_.push_back(execution.all_fields ||
                              execution.referenced_fields.count(up(fd.name)) != 0);
        }
        decode_hook_ = !execution.cli && static_cast<bool>(execution.context.decode_field);
    }
    SourceRowReader(const SourceRowReader&) = delete;
    SourceRowReader& operator=(const SourceRowReader&) = delete;

    // Rows of a sequential scan (ascending recno). False: the row could not be
    // read (the caller skips it, as before). A write never skips one (DQ-0466).
    bool read_sequential(std::uint64_t recno, std::vector<std::string>& values,
                         std::vector<bool>* nulls) {
        if (!cursor_.sequential(recno)) return unread(recno);
        return decode(values, nulls);
    }

    // A row reached by an index probe (any order).
    bool read_at(std::uint64_t recno, std::vector<std::string>& values,
                 std::vector<bool>* nulls) {
        if (!cursor_.at(recno)) return unread(recno);
        return decode(values, nulls);
    }

private:
    // A statement that was stopped is refused by refuse_if_stopped().
    bool unread(std::uint64_t recno) const {
        if (execution_.writes && !sqlsel::interrupt::should_stop())
            throw std::runtime_error(sql_message(MessageId::SqlselCouldNotReadRecord, std::to_string(recno)));
        return false;
    }

    bool decode(std::vector<std::string>& values, std::vector<bool>* nulls) {
        try {
            const std::size_t n = slot_.size();
            values.clear();
            values.resize(n);
            if (nulls) nulls->assign(n, false);
            for (std::size_t i = 0; i < n; ++i) {
                const int field1 = static_cast<int>(i) + 1;
                const bool is_null = area_.fieldIsNullable(field1) && area_.fieldIsNullFromBuffer(field1);
                if (nulls) (*nulls)[i] = is_null;
                if (is_null || !needed_[i] || slot_[i] == 0) continue;
                values[i] = xfg::rtrim_copy(area_.decodeFieldFromBuffer(slot_[i]));
                if (execution_.cli && !execution_.writes && stored_in_memo_file(area_, field1))
                    values[i] = stored_cell_value(execution_, area_, field1, values[i]);
                if (decode_hook_)
                    values[i] = execution_.context.decode_field(area_, field1, values[i]);
            }
            return true;
        } catch (...) {
            // A write does not pass over a row it cannot read (DQ-0466).
            if (!execution_.cli || execution_.writes) throw;
            return false;
        }
    }

    QueryExecution& execution_;
    xbase::DbArea& area_;
    RawBlockCursor cursor_;
    std::vector<int> slot_;
    std::vector<bool> needed_;
    bool decode_hook_ = false;
};

// Cell kinds for a row read by read_area_row: Present, or Null where the bit is set.
std::vector<dottalk::TupleCellKind> kinds_from_nulls(const std::vector<bool>& nulls,
                                                     std::size_t width) {
    std::vector<dottalk::TupleCellKind> kinds(width, dottalk::TupleCellKind::Present);
    for (std::size_t i = 0; i < width && i < nulls.size(); ++i) {
        if (nulls[i]) kinds[i] = dottalk::TupleCellKind::Null;
    }
    return kinds;
}

enum class PredicateState { True, False, Unknown, Error };

struct PredicateVerdict {
    PredicateState state = PredicateState::Error;
    std::string error;
};

using sqlsel::QueryResult;

// Text is shown as UTF-8, each column read in its own table's code page
// (DQ-0243). Only the printing: WHERE, ORDER BY and joins see stored bytes.
thread_local QueryResult* g_rows_wanted = nullptr;   // select_rows: the answer goes here, not on the screen

void emit_query_result(const QueryExecution& execution, const QueryResult& result) {
    if (g_rows_wanted) {
        *g_rows_wanted = result;
        for (auto& row : g_rows_wanted->rows)
            for (std::size_t i = 0; i < row.values.size() && i < result.columns.size(); ++i)
                if (row.cell_kind(i) == dottalk::TupleCellKind::Present)
                    row.values[i] = cli::shown_cell(result.columns[i], row.values[i], execution.shown_table);
        g_rows_wanted->ok = true;
        return;
    }
    for (std::size_t i = 0; i < result.columns.size(); ++i) {
        if (i) std::cout << " | ";
        std::cout << result.columns[i].name;
    }
    std::cout << "\n";
    for (const auto& row : result.rows) {
        for (std::size_t i = 0; i < row.values.size(); ++i) {
            if (i) std::cout << " | ";
            // DQ-0084 B2b: a BLOB cell is bytes; it is shown, never printed (B-i).
            if (i < result.columns.size() && result.columns[i].ftype == 'W' &&
                row.cell_kind(i) == dottalk::TupleCellKind::Present)
                std::cout << sql_message(MessageId::SqlselBlob) << row.values[i].size()
                          << (row.values[i].size() == 1 ? sql_message(MessageId::SqlselByte) : sql_message(MessageId::SqlselBytes));
            else
                std::cout << trim(dottalk::render_tuple_cell(
                    i < result.columns.size() && row.cell_kind(i) == dottalk::TupleCellKind::Present
                        ? cli::shown_cell(result.columns[i], row.values[i], execution.shown_table)
                        : row.values[i],
                    row.cell_kind(i)));
        }
        std::cout << "\n";
    }
    std::cout << sql_message(MessageId::SqlselRowsSelected, result.rows.size());
}

bool tuple_value_equal(const dottalk::TupleRow& lhs,
                       const dottalk::TupleRow& rhs) {
    if (lhs.values.size() != rhs.values.size()) return false;
    for (std::size_t i = 0; i < lhs.values.size(); ++i) {
        const auto left_kind = lhs.cell_kind(i);
        const auto right_kind = rhs.cell_kind(i);
        if (left_kind != right_kind) return false;
        if (dottalk::is_null_cell(left_kind)) continue;   // NULL kinds compare by kind
        if (!value_equal(lhs.values[i], rhs.values[i])) return false;
    }
    return true;
}

// SPEED ROUND (2026-12-12, owner card "Go, as planned"): ONE KEY PER ROW.
// Set operations and DISTINCT used to ask "seen before?" by walking every
// prior row with tuple_value_equal -- O(n x m), each step trimming and
// strtod-parsing every cell (Q14's INTERSECT: ~176 million row comparisons).
// tuple_row_key builds a string that is equal exactly when tuple_value_equal
// says the rows are equal, so a hash set gives the same answer in O(n + m):
//   - cell kinds must match; a NULL kind keys by its kind alone;
//   - a trimmed value that is a numeric literal keys by its digits without
//     sign or zero padding (DQ-0250; it was the double's bits), so 1, 1.0 and
//     1.00 agree as before and long values stay apart;
//   - anything else keys by its trimmed text, exactly value_equal's fallback.
// Each part is length-prefixed so no two different rows share a key.
// `approximate`, one flag per column, is value_equal's: a set operation whose
// two sides differ in kind there keys the number by its double.
std::string tuple_row_key(const dottalk::TupleRow& row, const std::vector<char>* approximate = nullptr) {
    std::string key;
    key.reserve(row.values.size() * 12);
    key += std::to_string(row.values.size());
    key += '|';
    for (std::size_t i = 0; i < row.values.size(); ++i) {
        const auto kind = row.cell_kind(i);
        key += static_cast<char>('A' + static_cast<int>(kind));
        if (dottalk::is_null_cell(kind)) continue;
        const std::string v = trim(row.values[i]);
        bool numeric = false;
        if (!v.empty() && is_numeric_literal(v)) {
            if (approximate && i < approximate->size() && (*approximate)[i]) {
                try {
                    double d = std::stod(v);
                    if (d == 0.0) d = 0.0;
                    std::uint64_t bits = 0;
                    std::memcpy(&bits, &d, sizeof bits);
                    key += 'N';
                    key.append(reinterpret_cast<const char*>(&bits), sizeof bits);
                    numeric = true;
                } catch (...) {}
            }
            if (!numeric) {
                key += 'X';
                dottalk::expr::append_plain_number_key(v, key);
                key += ';';   // never part of a number, so it ends the cell
                numeric = true;
            }
        }
        if (!numeric) {
            key += 'T';
            key += std::to_string(v.size());
            key += ':';
            key += sql_text_key(v);   // value_equal's text rule (SET CASE)
        }
    }
    return key;
}

void distinct_rows(std::vector<dottalk::TupleRow>& rows) {
    std::vector<dottalk::TupleRow> unique;
    unique.reserve(rows.size());
    std::unordered_set<std::string> seen;
    seen.reserve(rows.size() * 2);
    for (auto& row : rows) {
        if (seen.insert(tuple_row_key(row)).second) unique.push_back(std::move(row));
    }
    rows = std::move(unique);
}

PredicateState evaluate_tuple_predicate_node(const dottalk::expr::Expr* node,
                                             const dottalk::expr::RecordView& view) {
    if (const auto* boolean = dynamic_cast<const dottalk::expr::BoolBin*>(node)) {
        const PredicateState left = evaluate_tuple_predicate_node(boolean->lhs.get(), view);
        if (boolean->op == dottalk::expr::BoolOp::AND) {
            if (left == PredicateState::False) return PredicateState::False;
            const PredicateState right = evaluate_tuple_predicate_node(boolean->rhs.get(), view);
            if (left == PredicateState::True) return right;
            if (right == PredicateState::False) return PredicateState::False;
            return PredicateState::Unknown;
        }
        if (left == PredicateState::True) return PredicateState::True;
        const PredicateState right = evaluate_tuple_predicate_node(boolean->rhs.get(), view);
        if (left == PredicateState::False) return right;
        if (right == PredicateState::True) return PredicateState::True;
        return PredicateState::Unknown;
    }
    if (const auto* negation = dynamic_cast<const dottalk::expr::Not*>(node)) {
        const PredicateState inner = evaluate_tuple_predicate_node(negation->inner.get(), view);
        if (inner == PredicateState::True) return PredicateState::False;
        if (inner == PredicateState::False) return PredicateState::True;
        return inner;
    }
    try {
        return node->eval(view) ? PredicateState::True : PredicateState::False;
    } catch (const dottalk::expr::SqlNull&) {
        // Produced-absent cells AND computed NULLs (AIF-169 item 4) are UNKNOWN.
        return PredicateState::Unknown;
    }
}

// NULL-READY: SQLsel owns a four-state predicate seam. Produced-absent outer
// cells, computed NULLs and (since AIF-169 P3a) stored NULL cells all yield
// UNKNOWN. Boolean
// composition follows SQL truth tables, while every other evaluator error
// remains a reported failure.
// PERF-1a (AIF-168): the context overload is the hot path -- the caller
// hoists one TupleViewContext out of its row loop and the per-row cost drops
// from copy-row-three-times-plus-build-two-hash-maps to a pointer rebind.
PredicateVerdict evaluate_tuple_predicate(const dottalk::expr::Expr* program,
                                          const dottalk::TupleRow& row,
                                          dottalk::exprglue::TupleViewContext& view_ctx) {
    if (!program) return {PredicateState::True, {}};
    try {
        const auto& view = view_ctx.view_for(row);
        return {evaluate_tuple_predicate_node(program, view), {}};
    } catch (const std::exception& ex) {
        return {PredicateState::Error, ex.what()};
    } catch (...) {
        return {PredicateState::Error, sql_message(MessageId::SqlselUnknownPredicateEvaluationError)};
    }
}

// One-shot convenience for cold call sites (subquery scalar comparisons and
// the like). Still cheaper than the old body: the context builds the index
// once but never deep-copies the row into the closures.
PredicateVerdict evaluate_tuple_predicate(const dottalk::expr::Expr* program,
                                          const dottalk::TupleRow& row) {
    dottalk::exprglue::TupleViewContext local_ctx;
    return evaluate_tuple_predicate(program, row, local_ctx);
}

// PERF-1c (AIF-168): collect every field name a compiled predicate can read,
// so the scan materializes ONLY those columns. Returns false on any node
// kind it does not recognize -- the caller then thins NOTHING (fail safe:
// an unthinned row is merely slower, never wrong). RECNO()/DELETED() are
// FunctionCalls with no field args and read fragments, not values; a bare
// unknown ident still throws "unknown field" through the CiIndex miss
// whether or not its value cell was materialized, so unmapped names cost
// nothing to correctness.
bool collect_predicate_fields(const dottalk::expr::Expr* node,
                              std::vector<std::string>& out) {
    using namespace dottalk::expr;
    if (!node) return true;
    if (dynamic_cast<const LitString*>(node) ||
        dynamic_cast<const LitNumber*>(node) ||
        dynamic_cast<const LitBool*>(node)) return true;
    if (const auto* f = dynamic_cast<const FieldRef*>(node)) {
        out.push_back(f->name);
        return true;
    }
    if (const auto* c = dynamic_cast<const FunctionCall*>(node)) {
        for (const auto& a : c->args) {
            if (!collect_predicate_fields(a.get(), out)) return false;
        }
        return true;
    }
    if (const auto* c = dynamic_cast<const Cmp*>(node)) {
        return collect_predicate_fields(c->lhs.get(), out) &&
               collect_predicate_fields(c->rhs.get(), out);
    }
    if (const auto* b = dynamic_cast<const BoolBin*>(node)) {
        return collect_predicate_fields(b->lhs.get(), out) &&
               collect_predicate_fields(b->rhs.get(), out);
    }
    if (const auto* n = dynamic_cast<const Not*>(node)) {
        return collect_predicate_fields(n->inner.get(), out);
    }
    if (const auto* a = dynamic_cast<const Arith*>(node)) {
        return collect_predicate_fields(a->lhs.get(), out) &&
               collect_predicate_fields(a->rhs.get(), out);
    }
    // TPC-H gaps round A (2026-12-11): IN (list), BETWEEN, LIKE.
    if (const auto* in = dynamic_cast<const InList*>(node)) {
        if (!collect_predicate_fields(in->operand.get(), out)) return false;
        for (const auto& item : in->items) {
            if (!collect_predicate_fields(item.get(), out)) return false;
        }
        return true;
    }
    if (const auto* b = dynamic_cast<const Between*>(node)) {
        return collect_predicate_fields(b->operand.get(), out) &&
               collect_predicate_fields(b->low.get(), out) &&
               collect_predicate_fields(b->high.get(), out);
    }
    if (const auto* l = dynamic_cast<const Like*>(node)) {
        return collect_predicate_fields(l->operand.get(), out) &&
               collect_predicate_fields(l->pattern.get(), out);
    }
    return false;   // unknown node kind -> do not thin
}

// Unknown-name fix B (2026-12-12, owner card "A + B + C"): the first field
// name in `program` that a row with `columns` does not answer to, asked of a
// blank row through the same TupleRow view the scan evaluates with -- so
// RECNO, DELETED, short and alias-qualified names answer exactly as they do
// per row. Checked once, before any row is read, so an unknown name refuses
// on an empty table too (VFP: SQL error 1806, "Column 'X' is not found").
std::optional<std::string> unknown_name_in_layout(const dottalk::expr::Expr* program,
                                                  const std::vector<dottalk::TupleColumn>& columns) {
    if (!program) return std::nullopt;
    dottalk::TupleRow blank;
    blank.columns = columns;
    blank.values.assign(columns.size(), std::string());
    dottalk::exprglue::TupleViewContext context;
    return dottalk::expr::first_unknown_name(program, context.view_for(blank));
}

enum class JoinKind { Inner, Left, Right, Full, Cross };

const char* join_kind_name(JoinKind kind) {
    switch (kind) {
        case JoinKind::Inner: return "INNER";
        case JoinKind::Left: return "LEFT";
        case JoinKind::Right: return "RIGHT";
        case JoinKind::Full: return "FULL";
        case JoinKind::Cross: return "CROSS";
    }
    return "INNER";
}

struct MultiJoinStage {
    JoinKind kind = JoinKind::Inner;
    TableRef table;
    std::string on_text;
};

class MultiJoinReadTransaction {
public:
    explicit MultiJoinReadTransaction(const std::vector<TableRef>& tables, const xbase::locks::Owner& owner) : owner_(owner) {
        std::vector<xbase::DbArea*> order;
        for (const auto& table : tables) {
            if (std::find(order.begin(), order.end(), table.area) == order.end()) {
                order.push_back(table.area);
            }
        }
        std::sort(order.begin(), order.end(), [](const auto* left, const auto* right) {
            return JoinReadTransaction::path_key(*left) < JoinReadTransaction::path_key(*right);
        });
        for (xbase::DbArea* area : order) {

            std::string lock_error;
            if (!xbase::locks::try_lock_read(*area, owner_, &lock_error, &failure)) {
                error = JoinReadTransaction::table_name(*area) + ": " +
                        (lock_error.empty() ? sql_message(MessageId::SqlselTableLockRefused) : lock_error);
                release();
                return;
            }
            held_.push_back({area, true});
            if (!fence.empty()) fence += " -> ";
            fence += JoinReadTransaction::table_name(*area);
        }
        ready = true;
    }
    ~MultiJoinReadTransaction() { release(); }
    MultiJoinReadTransaction(const MultiJoinReadTransaction&) = delete;
    MultiJoinReadTransaction& operator=(const MultiJoinReadTransaction&) = delete;

    bool ready = false;
    xbase::locks::Owner owner_;
    xbase::locks::ReadLockFailure failure = xbase::locks::ReadLockFailure::None;
    std::string fence;
    std::string error;

private:
    struct Held { xbase::DbArea* area = nullptr; bool acquired = false; };
    std::vector<Held> held_;
    void release() noexcept {
        while (!held_.empty()) {
            const Held one = held_.back();
            held_.pop_back();
            if (one.acquired && one.area) {
                std::string ignored;
                (void)xbase::locks::unlock_read(
                    *one.area, owner_, &ignored);
            }
        }
    }
};

bool parse_multi_join_clause(const std::string& clause,
                             TableRef& first,
                             std::vector<MultiJoinStage>& stages,
                             std::string& error,
                             std::size_t min_joins = 2) {
    std::vector<std::size_t> joins;
    for (std::size_t from = 0;;) {
        const std::size_t pos = find_kw(clause, "JOIN", from);
        if (pos == std::string::npos) break;
        joins.push_back(pos);
        from = pos + 4;
    }
    // WM-5: a two-table JOIN over a table with staged rows runs here too
    // (min_joins 1), because this executor reads through materialize_join_source.
    if (joins.empty() || joins.size() < min_joins) return false;

    std::vector<std::size_t> modifier_starts(joins.size());
    std::vector<JoinKind> kinds(joins.size(), JoinKind::Inner);
    for (std::size_t i = 0; i < joins.size(); ++i) {
        std::size_t end = joins[i];
        while (end > 0 && std::isspace(static_cast<unsigned char>(clause[end - 1]))) --end;
        std::size_t begin = end;
        while (begin > 0 && std::isalpha(static_cast<unsigned char>(clause[begin - 1]))) --begin;
        const std::string word = up(clause.substr(begin, end - begin));
        modifier_starts[i] = joins[i];
        if (word == "INNER") { kinds[i] = JoinKind::Inner; modifier_starts[i] = begin; }
        else if (word == "LEFT") { kinds[i] = JoinKind::Left; modifier_starts[i] = begin; }
        else if (word == "CROSS") { kinds[i] = JoinKind::Cross; modifier_starts[i] = begin; }
        else if (word == "RIGHT" || word == "FULL") {
            // TPC-DS round 3 (Q51, Q97): one RIGHT / FULL stage over a derived
            // table or WITH name runs here (the two-table path reads stored
            // tables only); in a longer chain it is still refused.
            if (joins.size() != 1) {
                error = sql_message(MessageId::SqlselMultiJoinChainsCurrentlyAcceptInnerLeft, word);
                return false;
            }
            kinds[i] = word == "RIGHT" ? JoinKind::Right : JoinKind::Full;
            modifier_starts[i] = begin;
        }
    }

    if (!parse_table_ref(trim(clause.substr(0, modifier_starts[0])), first, error)) return false;
    for (std::size_t i = 0; i < joins.size(); ++i) {
        const std::size_t begin = joins[i] + 4;
        const std::size_t end = i + 1 < joins.size() ? modifier_starts[i + 1] : clause.size();
        const std::string segment = trim(clause.substr(begin, end - begin));
        const std::size_t on_pos = find_kw(segment, "ON");
        if (kinds[i] == JoinKind::Cross && on_pos != std::string::npos) {
            error = sql_message(MessageId::SqlselCrossJoinStageDoesNotAcceptAn);
            return false;
        }
        if (kinds[i] != JoinKind::Cross && on_pos == std::string::npos) {
            error = sql_message(MessageId::SqlselJoinStageRequiresAnOnPredicate, join_kind_name(kinds[i]));
            return false;
        }
        MultiJoinStage stage;
        stage.kind = kinds[i];
        const std::string table_text = kinds[i] == JoinKind::Cross
            ? segment : trim(segment.substr(0, on_pos));
        stage.on_text = kinds[i] == JoinKind::Cross
            ? std::string{} : unwrap_parens(segment.substr(on_pos + 2));
        if (!parse_table_ref(table_text, stage.table, error)) return false;
        stages.push_back(std::move(stage));
    }
    return true;
}

std::vector<dottalk::TupleColumn> join_source_columns(const TableRef& table) {
    std::vector<dottalk::TupleColumn> columns;
    if (table.relation) {
        for (const auto& column : table.relation->columns) {
            dottalk::TupleColumn c = column;
            c.field = relation_column_field(column);
            c.name = table.alias + "." + c.field;
            c.area_slot = -1;
            columns.push_back(c);
        }
        return columns;
    }
    columns.reserve(table.area->fields().size());
    for (const auto& field : table.area->fields()) {
        columns.push_back({table.alias + "." + field.name, -1, field.name,
                           field.type, static_cast<int>(field.length),
                           static_cast<int>(field.decimals)});
        columns.back().source = dottalk::intern_column_source(table.area->filename(), field.name);   // U5b
    }
    return columns;
}

// WM-5 (AIF-177, D3). Defined beside the transaction state, further down.
// table_has_staged_changes: the table is enlisted in the CURRENT context's SQL
// transaction and its buffer holds something. overlay_staged_rows: fold that
// buffer into rows read from the file -- staged values replace stored ones,
// staged deletes drop the row, staged inserts are appended.
} // namespace
namespace sqlsel {
bool table_has_staged_changes(const xbase::DbArea* area);
std::vector<std::uint64_t> staged_recnos(const xbase::DbArea* area);
void overlay_staged_rows(QueryExecution& execution, const TableRef& table,
                         const dottalk::TupleColumns& columns,
                         std::vector<dottalk::TupleRow>& rows,
                         std::uint64_t only = 0);   // not 0: the rows are of this record alone
} // namespace sqlsel
namespace {
using sqlsel::table_has_staged_changes;
using sqlsel::staged_recnos;
using sqlsel::overlay_staged_rows;

// MEMORY BUDGET B1 (DQ-0089, owner ruling M-f 2026-12-17 PT): UPDATE and
// DELETE used to materialize EVERY row of the table and only then apply
// WHERE -- measured on Linux, a 1,000,000-row table took 1.56 GB to change
// nothing. A DmlRowFilter decides WHERE while the rows are read, so only the
// rows the statement can touch are kept. The caller's verdict is unchanged:
// - a row whose record has staged changes is kept UNDECIDED, because the
//   overlay (overlay_staged_rows) rewrites its values after the read, and
//   the caller evaluates it after the overlay exactly as before;
// - a row whose WHERE errors is kept UNDECIDED and reading STOPS there: the
//   caller re-evaluates it, reports the same error, and never looks at a
//   later row (it breaks at the first error), so nothing it used is lost;
// - a TRUE row is recorded in `decided`, so WHERE runs once per row, as it
//   did before.
// DQ-0466: the memo fields that `program` names, by field number. A name that is
// no field of the table as it stands counts as every memo.
std::set<int> memo_fields_of(xbase::DbArea& area, dottalk::expr::Expr* program) {
    std::set<int> memos, named;
    for (int f = 1; f <= static_cast<int>(area.fields().size()); ++f)
        if (stored_in_memo_file(area, f)) memos.insert(f);
    if (memos.empty()) return memos;
    bool all = false;
    dottalk::expr::for_each_field_name(program, [&](std::string& name) {
        const auto at = field_index_ci(area, name.substr(name.rfind('.') + 1));
        if (!at) all = true;
        else if (memos.count(static_cast<int>(*at) + 1) != 0) named.insert(static_cast<int>(*at) + 1);
    });
    return all ? memos : named;
}

// Puts the content of those memos in the place of their object numbers. Called
// only for a row the statement sees: not deleted, and with what this transaction
// staged in it. Throws for a memo that cannot be read.
void read_memos(xbase::DbArea& area, const std::set<int>& fields, dottalk::TupleRow& row) {
    for (const int field1 : fields) {
        const auto i = static_cast<std::size_t>(field1 - 1);
        if (i < row.values.size() && !dottalk::is_null_cell(row.cell_kind(i)))
            row.values[i] = memo_content_for_write(area, field1, row.values[i],
                                                   row.fragments.empty() ? 0 : row.fragments.front().recno);
    }
}

struct DmlRowFilter {
    const dottalk::expr::Expr* where = nullptr;
    xbase::DbArea* area = nullptr;
    std::vector<std::uint64_t> staged;             // sorted recnos the overlay may rewrite
    std::unordered_set<std::uint64_t> decided;     // recnos whose WHERE was already TRUE
    dottalk::exprglue::TupleViewContext ctx;
    bool stopped = false;
    std::set<int> where_memos, set_memos;          // DQ-0466: the memo fields WHERE and SET read

    // A kept row stays as it is stored: plan_dml_rows reads its memos again.
    bool keep(const dottalk::TupleRow& stored, std::uint64_t recno) {
        if (std::binary_search(staged.begin(), staged.end(), recno)) return true;
        dottalk::TupleRow read;
        if (!where_memos.empty()) { read = stored; read_memos(*area, where_memos, read); }
        const dottalk::TupleRow& row = where_memos.empty() ? stored : read;
        const PredicateVerdict verdict = evaluate_tuple_predicate(where, row, ctx);
        if (verdict.state == PredicateState::Error) { stopped = true; return true; }
        if (verdict.state != PredicateState::True) return false;
        decided.insert(recno);
        return true;
    }
};

// COLUMNAR C2b-1 (2026-12-19 PT): the record ranges [first, end) of the
// blocks a FRESH column copy proves false for `where` on EVERY row (zone map
// min/max through the FOR binder, bound_predicate.cpp). Empty, with why, when
// the copy is absent, stale or switched off (SET COLUMNAR OFF), or when no
// WHERE term binds. blocks = the copy's block count (0 = no copy was used).
struct XcolSkip {
    std::vector<std::pair<std::uint64_t, std::uint64_t>> ranges;
    std::uint32_t blocks = 0, skipped = 0;
    std::uint32_t dirty = 0;      // C3b: changed since the copy (never skipped)
    std::uint64_t new_rows = 0;   // C3b: past the copy's end (always read)
    std::string why;
};
XcolSkip xcol_skip_ranges(QueryExecution& execution, xbase::DbArea& area,
                          const dottalk::expr::Expr* where,
                          const std::vector<std::string>& qualifiers) {
    XcolSkip out;
#ifndef SQLSEL_CORE_ONLY
    if (!execution.cli || !where) return out;
    if (!cli::xcol::skip_enabled()) { out.why = "SET COLUMNAR OFF"; return out; }
    const auto bound = dottalk::expr::bind_expr_for_zones(where, area, qualifiers);
    if (!bound) { out.why = sql_message(MessageId::SqlselNoWhereTermTheCopyCanDecide); return out; }
    cli::xcol::ZoneMap zm;
    if (!cli::xcol::load_zone_map(area, zm, &out.why)) return out;
    out.blocks = zm.blocks;
    out.dirty = zm.dirty_blocks;
    out.new_rows = zm.new_rows();
    const auto ranges = cli::xcol::false_ranges(zm, [&](std::uint32_t b) {
        return dottalk::expr::zone_verdict(*bound, [&](int f1, double& mn, double& mx) {
            const cli::xcol::ZoneRange* z = zm.cell(b, f1);
            if (!z || !z->usable) return false;
            mn = z->mn; mx = z->mx;
            return true;
        }) == dottalk::expr::BoundVerdict::False;
    }, &out.skipped);
    for (const auto& r : ranges) out.ranges.emplace_back(r.first, r.end);
#else
    (void)execution; (void)area; (void)where; (void)qualifiers;
#endif
    return out;
}

// The one access line (ruling C2b-c): under BUILDCOL TRACE ON, or under SET
// COLUMNAR ON when no copy was used.
void report_xcol_skip(QueryExecution& execution, const std::string& what,
                      const XcolSkip& x, bool used, const std::string& not_used_why) {
#ifndef SQLSEL_CORE_ONLY
    if (!cli::xcol::report_line(used)) return;
    std::string line = "XCOL: SQLSEL " + what + " ";
    if (used) {
        line += sql_message(MessageId::SqlselSkippedOfBlocks, std::to_string(x.skipped), std::to_string(x.blocks));
        if (x.dirty > 0 || x.new_rows > 0)   // C3b
            line += sql_message(MessageId::SqlselChangedSinceTheCopyNewRowS, x.dirty, x.new_rows);
        if (x.blocks > 0 && static_cast<std::uint64_t>(x.dirty) * 4 > x.blocks)   // ruling C3-f
            line += sql_message(MessageId::SqlselMergecolSuggested);
    } else {
        line += sql_message(MessageId::SqlselNoSkipping, (x.blocks > 0 ? not_used_why : x.why));
    }
    diagnostic(execution, DiagnosticCode::Information) << line << "\n";
#else
    (void)execution; (void)what; (void)x; (void)used; (void)not_used_why;
#endif
}

bool materialize_join_source(QueryExecution& execution, const TableRef& table,
                             const dottalk::TupleColumns& columns,
                             std::vector<dottalk::TupleRow>& rows,
                             std::string& error,
                             DmlRowFilter* filter = nullptr) {
    (void)error;
    const std::uint64_t count = static_cast<std::uint64_t>(table.area->recCount64());
    // READ-PATH: one focus for the whole scan (nothing else runs inside it),
    // one raw read per row, a block of rows per disk read.
    const auto focus = execution.cli ? execution.cli->focus_area(*table.area) : nullptr;
    SourceRowReader reader(execution, *table.area);
    // C2b-1: an UPDATE/DELETE source (B1 filter) passes over the blocks the
    // column copy proves false for its WHERE -- only with nothing staged by
    // this transaction (a staged record must reach the overlay whatever its
    // block says).
    XcolSkip xs;
    const bool xcol_try = filter && filter->where && filter->staged.empty();
    if (xcol_try) xs = xcol_skip_ranges(execution, *table.area, filter->where, {table.alias, table.name});
    std::size_t xs_next = 0;
    for (std::uint64_t recno = 1; recno <= count; ++recno) {
        if (sqlsel::interrupt::should_stop()) break;   // DQ-0051 check point
        while (xs_next < xs.ranges.size() && xs.ranges[xs_next].second <= recno) ++xs_next;
        if (xs_next < xs.ranges.size() && xs.ranges[xs_next].first <= recno) {
            recno = xs.ranges[xs_next].second - 1;
            continue;
        }
        std::vector<std::string> values;
        std::vector<bool> nulls;
        if (!reader.read_sequential(recno, values, &nulls) || table.area->isDeleted()) continue;
        dottalk::TupleRow row;
        row.columns = columns;
        row.values = std::move(values);
        row.cell_kinds = kinds_from_nulls(nulls, row.values.size());   // AIF-169 P3a
        row.fragments.push_back({-1, recno, dottalk::TupleSourceKind::DBF,
                                 false, "SQLSEL:" + table.alias});
        if (filter && !filter->keep(row, recno)) continue;
        rows.push_back(std::move(row));
        if (filter && filter->stopped) break;
    }
    if (xcol_try) report_xcol_skip(execution, table.name + sql_message(MessageId::SqlselUpdateDeleteSource), xs, xs.blocks > 0, "");
    // WM-5 (D3): every reader that materializes a table -- DML sources,
    // multi-join chains, and a SELECT over a table this transaction has
    // written -- sees the transaction's own staged rows. A table that is not
    // enlisted (every read outside a SQL transaction) is returned untouched.
    overlay_staged_rows(execution, table, columns, rows);
    return true;
}

bool resolve_multi_result_column(const QueryResult& source,
                                 const std::string& token,
                                 std::size_t& position,
                                 std::string& error) {
    const std::string want = up(token);
    std::optional<std::size_t> found;
    for (std::size_t i = 0; i < source.columns.size(); ++i) {
        const std::string full = up(source.columns[i].name);
        const std::size_t dot = full.rfind('.');
        const std::string short_name = dot == std::string::npos ? full : full.substr(dot + 1);
        const bool matches = token.find('.') == std::string::npos
            ? want == short_name : want == full;
        if (!matches) continue;
        if (found) {
            error = sql_message(MessageId::SqlselColumnAmbiguous, token);
            return false;
        }
        found = i;
    }
    if (!found) {
        error = sql_message(MessageId::SqlselColumnWasNotFoundInTheJoined, token);
        return false;
    }
    position = *found;
    return true;
}

bool project_multi_join_columns(const std::string& select_list,
                                const QueryResult& full,
                                QueryResult& result,
                                std::string& error) {
    if (trim(select_list) == "*") {
        result = full;
        return true;
    }
    std::vector<std::size_t> positions;
    for (const std::string& token : split_csv(select_list)) {
        if (!is_bare_column(token)) {
            error = sql_message(MessageId::SqlselMultiJoinDirectProjectionAcceptsColumnsExpression);
            return false;
        }
        std::size_t position = 0;
        if (!resolve_multi_result_column(full, token, position, error)) return false;
        positions.push_back(position);
        result.columns.push_back(full.columns[position]);
    }
    result.ok = true;
    for (const auto& source_row : full.rows) {
        dottalk::TupleRow row;
        row.columns = result.columns;
        row.fragments = source_row.fragments;
        for (const std::size_t position : positions) {
            row.values.push_back(source_row.values[position]);
            row.cell_kinds.push_back(source_row.cell_kind(position));
        }
        result.rows.push_back(std::move(row));
    }
    return true;
}

// ---- hash join for in-memory join stages (OI-077 follow-up, 2026-12-09) ----
//
// The multi-join path materializes every source, then compared every left row
// with every right row through the full ON predicate: 1,659 x 1,598 candidate
// rows for the S/4-style VBAP -> LIPS stage, 5.3 s of a 7.4 s oracle run. When
// the ON predicate has a top-level AND term `left_col = right_col`, the stage
// now buckets the right rows by that column once and only offers each left row
// the rows in its bucket. THE FULL ON PREDICATE STILL DECIDES EVERY CANDIDATE,
// exactly as before, so the bucket only has to be a SUPERSET of the true
// matches, never exact. Cmp::eval's `=` is true either numerically (both sides
// parse through to_number) or textually (trimmed, case-folded unless SET case
// is on). SPEED ROUND 5: stages now bucket on EVERY such term (composite
// keys, see lean_bucket_keys), one key per part. NULL cells never satisfy
// `=` (UNKNOWN), so they are neither filed nor probed. Logical columns read
// .T./.F. through their own numeric rule, so an L key is not hashed.
void collect_and_equalities(const dottalk::expr::Expr* node,
                            std::vector<std::pair<std::string, std::string>>& out) {
    using namespace dottalk::expr;
    if (const auto* b = dynamic_cast<const BoolBin*>(node)) {
        if (b->op != BoolOp::AND) return;   // an OR term cannot bound the bucket
        collect_and_equalities(b->lhs.get(), out);
        collect_and_equalities(b->rhs.get(), out);
        return;
    }
    if (const auto* c = dynamic_cast<const Cmp*>(node)) {
        if (c->op != CmpOp::EQ) return;
        const auto* l = dynamic_cast<const FieldRef*>(c->lhs.get());
        const auto* r = dynamic_cast<const FieldRef*>(c->rhs.get());
        if (l && r) out.emplace_back(l->name, r->name);
    }
}

// The bucket keys one value is filed under (see the note above collect_and_equalities).
void hash_join_keys(const std::string& raw, std::string& text_key, std::optional<std::string>& number_key) {
    const std::string trimmed = dottalk::exprglue::trim(raw);
    text_key = "S:";
    std::size_t a = 0, z = raw.size();
    while (a < z && std::isspace(static_cast<unsigned char>(raw[a]))) ++a;
    while (z > a && std::isspace(static_cast<unsigned char>(raw[z - 1]))) --z;
    for (std::size_t i = a; i < z; ++i) text_key.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(raw[i]))));
    number_key.reset();
    if (const auto n = dottalk::expr::to_number(trimmed)) {
        double v = *n;
        if (v == 0.0) v = 0.0;   // -0 and +0 are one key
        if (!std::isnan(v)) {
            char buf[64];
            std::snprintf(buf, sizeof buf, "N:%.17g", v);
            number_key = buf;
        }
    }
}

// Bucket keys for a correlated subquery's composite `inner = outer` key: each
// part contributes its hash_join_keys text key and, when the value parses as a
// number, its number key too, and every combination is a key. Inner rows are
// filed under all their combinations and an outer row probes all of its own,
// so a bucket stays a SUPERSET of the true matches (as with one part); the
// full WHERE still decides every candidate.
void correlation_bucket_keys(const std::vector<std::string>& values,
                             const std::vector<std::size_t>& cells,
                             std::vector<std::string>& keys) {
    keys.assign(1, std::string());
    std::vector<std::string> next;
    for (const std::size_t pos : cells) {
        std::string text_key;
        std::optional<std::string> number_key;
        hash_join_keys(values[pos], text_key, number_key);
        next.clear();
        for (const auto& prefix : keys) {
            next.push_back(prefix + text_key + '\x1f');
            if (number_key) next.push_back(prefix + *number_key + '\x1f');
        }
        keys.swap(next);
    }
}

// ---- WHERE pushdown below INNER join stages (TPC-H-derived follow-up, 2026-12-10) ----
//
// The multi-join path joined EVERY source row and only then applied WHERE: in
// TPC-H Q5 all 60,175 lineitems went through five stages before
// `r.r_name = 'ASIA' AND o.o_orderdate >= ...` threw most of them away. When
// every stage is INNER (or CROSS), a top-level AND term of WHERE that reads
// columns of ONE source only is now applied to that source before the joins.
// THE FULL WHERE STILL DECIDES EVERY JOINED ROW, exactly as before, so a pushed
// term only drops rows the WHERE would have dropped anyway: AND is never TRUE
// while one of its terms is FALSE or UNKNOWN, and the term reads the same cells
// in the source row as in any joined row built from it. Not pushed: anything
// under an OUTER join (a WHERE on the optional side would change the result);
// a term whose field names do not all resolve to one source (ambiguous or
// unknown names stay with the full WHERE, which reports them as before); a
// term with an argument-less function such as RECNO() or DELETED(), which read
// row fragments that differ between a source row and a joined row; and a term
// that errors on a row -- that row is KEPT and judged by the full WHERE.
void collect_and_conjuncts(const dottalk::expr::Expr* node, std::vector<const dottalk::expr::Expr*>& out) {
    using namespace dottalk::expr;
    if (const auto* b = dynamic_cast<const BoolBin*>(node)) {
        if (b->op == BoolOp::AND) {
            collect_and_conjuncts(b->lhs.get(), out);
            collect_and_conjuncts(b->rhs.get(), out);
            return;
        }
    }
    if (node) out.push_back(node);
}

// Walks the node kinds collect_predicate_fields accepts (call it first).
bool has_argless_call(const dottalk::expr::Expr* node) {
    using namespace dottalk::expr;
    if (!node) return false;
    if (const auto* c = dynamic_cast<const FunctionCall*>(node)) {
        if (c->args.empty()) return true;
        for (const auto& a : c->args) if (has_argless_call(a.get())) return true;
        return false;
    }
    if (const auto* c = dynamic_cast<const Cmp*>(node)) return has_argless_call(c->lhs.get()) || has_argless_call(c->rhs.get());
    if (const auto* b = dynamic_cast<const BoolBin*>(node)) return has_argless_call(b->lhs.get()) || has_argless_call(b->rhs.get());
    if (const auto* n = dynamic_cast<const Not*>(node)) return has_argless_call(n->inner.get());
    if (const auto* a = dynamic_cast<const Arith*>(node)) return has_argless_call(a->lhs.get()) || has_argless_call(a->rhs.get());
    return false;
}

// ---- INDEX-DRIVEN WHERE (2026-12-11, owner go "Go, as planned") ----
//
// Measured before this round (TPC-C-derived W=1, Grimwood): New-Order 16.1 s
// and Delivery 51.4 s per transaction, nearly all of it point reads and
// writes that read every row of stock (100,000) or order_line (300,159) to
// find one or a few. A single-table SELECT, UPDATE or DELETE now asks a tag
// for its candidate rows when the WHERE allows it, and reads only those.
//
// Taken only when every condition holds, else the scan runs as before:
//   - a top-level AND term of the WHERE is `field = number` (either side),
//     the field belongs to this table (a qualifier must name it) and is
//     N, F, I, B or Y. Not C: SQLSEL `=` on text trims both sides and folds
//     case unless SET CASE is on, which a padded, upper-cased tag key cannot
//     answer exactly. Not D or L (later rounds);
//   - the number is not zero (a blank numeric cell reads as 0 but is not
//     filed under the 0 key) and prints exactly in at most 15 significant
//     digits, so its decimal text and the stored text key the same;
//   - the table has an attached LMDB-backed CDX that maintains itself on
//     every write, with a tag named after the field and keyed on it.
// The tag is switched to for the probe and the manager's previous tag is
// restored after it (the with_tag_switched_ pattern the write path uses);
// the work area's own order (SET ORDER) is not touched.
//
// THE INDEX ONLY NARROWS; THE FULL WHERE STILL DECIDES EVERY ROW. Candidates
// are read in record-number order, the order the scan reads them, so a
// result without ORDER BY comes out in the same order. Inside a SQL
// transaction the tag cannot see staged rows, so every record this
// transaction has staged a change to is added to the candidates, and staged
// inserts are folded in by overlay_staged_rows as before.
struct WhereSeek {
    std::string tag;                     // non-empty: a seek was used (first tag)
    std::string field;
    std::string value;
    std::string describe;                // "tag=GRP, key=2; tag=AMT, range=>9"
    std::vector<std::uint64_t> recnos;   // ascending, unique
    std::uint64_t record = 0;            // not 0: WHERE asks for RECNO() = this, and no tag is used
    // Plan report (DQ-0212, SET OPTIMIZE REPORT ON, CLI only): why a WHERE
    // term or tag was NOT used, in plain words. Filled only while the report
    // is on; never read by the seek itself.
    std::vector<std::string> declined;
};

// Plain decimal text that reads back as exactly v (the shared index probe's
// number_key_text, one copy for SQLSEL and the FOR commands). Empty = no seek.
std::string seek_number_text(double v) { return cli::index_assist::number_key_text(v); }

#if DOTTALK_HAS_XINDEX
// The C-tag leading-blank rule and the tag restore live in the shared index
// probe (cli/index_assist, index-assisted selection S1, 2026-12-20 PT), one
// copy for SQLSEL and, in later steps, the FOR commands and RelTalk hop.
using cli::index_assist::c_tag_holds_leading_space;
#endif

#if !defined(SQLSEL_CORE_ONLY) && DOTTALK_HAS_XINDEX
// Put the manager back on the tag it held before a statement switched tags
// to read one (WHERE seek, I1 MIN/MAX from tags, I2 switched ride; CLI only).
void restore_index_tag(xbase::DbArea& area, xindex::IndexManager& im, const std::string& saved_tag) {
    cli::index_assist::restore_tag(area, im, saved_tag);
}

#endif
// The seek over a list of AND terms (plan_where_seek splits a WHERE; the
// multi-join key read passes only the terms WHERE pushdown gave one source).
bool plan_where_seek_terms(QueryExecution& execution, const TableRef& table,
                           const std::vector<const dottalk::expr::Expr*>& terms, WhereSeek& out) {
#if DOTTALK_HAS_XINDEX
    using namespace dottalk::expr;
    if (terms.empty() || !table.area) return false;
    // Plan report (DQ-0212): reasons are noted only under SET OPTIMIZE REPORT
    // ON, and only in the CLI; they never change what is read.
    const bool note = execution.cli && cli::Settings::optimizeReportOn();
    static const bool or_seek_on = [] {
        const char* e = std::getenv("DOTTALK_SQLSEL_OR_SEEK");
        return !(e && e[0] == '0' && e[1] == '\0');
    }();
    const auto decline = [&](const std::string& why) { if (note) out.declined.push_back(why); };
    // A tag is only as good as the commits that kept it. The CLI's COMMIT
    // maintains CDX/LMDB tags only under SET INDEXTXN ON (default ON); with
    // it OFF a SQL write leaves the tags unmaintained, so the tag is not asked.
    // The ODBC driver (no CLI) always maintains every tag in its commit (WM-14).
    if (execution.cli && !cli::Settings::indexTxnOn()) {
        decline(sql_message(MessageId::SqlselSetIndextxnIsOffSoTheTags));
        return false;
    }
    std::vector<std::string> tags;
    xindex::IndexManager* im = cli::index_assist::self_maintaining_cdx(*table.area, &tags);
    if (!im) {
        decline(sql_message(MessageId::SqlselTheTableHasNoSelfMaintainingIndex));
        return false;
    }
    // MULTI-FIELD AND RANGE SEEKS (2026-12-11, owner card "Combine single-field
    // tags"). Every top-level AND term `field op number` (op = < <= = >= >, the
    // number on either side) on a tagged N/F/I/B/Y field of this table is
    // gathered per field: an equality gives one key; the range terms of one
    // field merge into one [low, high] scan of its tag (bounds inclusive, so
    // the candidates are a superset; the WHERE re-check drops the equal-to-
    // bound rows of a strict bound). Each field's record list is read, and the
    // lists are INTERSECTED. A range that holds 0 is not seeked (a blank
    // numeric cell reads 0 but is not filed under the 0 key), and neither is a
    // range whose candidates pass max(1000, a quarter of the table): reading
    // that many rows by number costs more than the scan.
    struct FieldWant {
        std::size_t index0 = 0;
        std::string tag;
        bool has_eq = false;
        double eq = 0.0;
        bool has_lo = false, has_hi = false;
        double lo = 0.0, hi = 0.0;
        bool lo_strict = false, hi_strict = false;
    };
    std::vector<FieldWant> wants;

    // TEXT, DATE AND IN-LIST SEEKS (2026-12-12, owner card "Go, as planned").
    // Each such AND term becomes one KeyProbe: a list of exact keys (= or IN)
    // or one [lo, hi] key range (D only); every probe's record list is
    // intersected with the others, like the numeric fields above.
    //   C   `field = 'text'` and `field IN ('a', 'b')`. SQLSEL `=` on text is
    //       numeric when both sides parse as numbers ('0012' = '12'), so a
    //       literal that parses as a number is never seeked; otherwise it is
    //       trimmed both sides and case-folded, and the tag key is the upper-
    //       cased value padded with spaces, so the trimmed literal is seeked.
    //       A stored value with LEADING whitespace ('  ABC' = 'ABC') sits
    //       under another key, so before a C tag is used, two range reads ask
    //       whether it holds any key starting with a space or a control
    //       character (other than the blank key); if it does, that term scans.
    //   D   `field op DATE 'yyyy-mm-dd'` (= < <= > >=) and IN (DATE ...). The
    //       key is YYYYMMDD text, so key order is date order. A range with no
    //       lower bound starts at the first key, so blank dates stay among the
    //       candidates and the WHERE decides them. An ISO text literal (not
    //       DATE '...') is not seeked (OI-080: it compares as text).
    //   N/F/I/B/Y  `field IN (n1, n2, ...)`, each number by the numeric rules
    //       above (no 0, no negative, plain decimal text).
    // NULL items never match and are skipped; NOT IN is never seeked.
    struct KeyProbe {
        std::size_t index0 = 0;
        std::string tag;
        char kind = 'N';                 // N numeric, C text, D date
        std::vector<std::string> keys;   // exact keys (= or IN), raw field text
        bool range = false, has_lo = false, has_hi = false;
        std::string lo, hi;              // D range bounds, YYYYMMDD
        std::string lo_sym, hi_sym;      // the comparison each bound came from
        std::string describe;
    };
    std::vector<KeyProbe> probes;
    const auto resolve_tagged = [&](const Expr* e, std::size_t& index0, std::string& tag,
                                    char& type) -> bool {
        const auto* field = dynamic_cast<const FieldRef*>(e);
        if (!field) return false;
        std::string name = field->name;
        const auto dot = name.rfind('.');
        if (dot != std::string::npos) {
            if (!qualifier_matches(table, name.substr(0, dot))) return false;
            name = name.substr(dot + 1);
        }
        const auto idx = field_index_ci(*table.area, name);
        if (!idx) return false;
        const std::string want = up(table.area->fields()[*idx].name);
        for (const auto& t : tags) {
            if (up(trim(t)) == want) { tag = up(trim(t)); break; }
        }
        if (tag.empty()) return false;
        index0 = *idx;
        type = static_cast<char>(std::toupper(static_cast<unsigned char>(
            table.area->fields()[*idx].type)));
        return true;
    };
    const auto text_key = [](const Expr* e, std::string& out) -> bool {
        const auto* lit = dynamic_cast<const LitString*>(e);
        if (!lit || dynamic_cast<const LitDate*>(e) || dynamic_cast<const LitDateTime*>(e)) return false;
        std::string v = lit->v;
        const auto sp = [](unsigned char c) { return std::isspace(c) != 0; };
        while (!v.empty() && sp(static_cast<unsigned char>(v.back()))) v.pop_back();
        std::size_t i = 0;
        while (i < v.size() && sp(static_cast<unsigned char>(v[i]))) ++i;
        v.erase(0, i);
        if (v.empty() || to_number(v).has_value()) return false;
        out = v;
        return true;
    };
    const auto date_key = [](const Expr* e, std::string& out) -> bool {
        const auto* lit = dynamic_cast<const LitDate*>(e);
        if (!lit || lit->v.size() != 8) return false;
        for (char c : lit->v) if (c < '0' || c > '9') return false;
        out = lit->v;
        return true;
    };
    const auto number_key = [](const Expr* e, std::string& out) -> bool {
        const auto* lit = dynamic_cast<const LitNumber*>(e);
        if (!lit || lit->v <= 0.0) return false;   // 0 = blank cells; negatives unmeasured
        out = seek_number_text(lit->v);
        return !out.empty();
    };
    for (const Expr* term : terms) {
        if (const auto* in = dynamic_cast<const InList*>(term)) {
            KeyProbe pr;
            char type = 0;
            if (in->negated || in->items.empty() || in->items.size() > 1000 ||
                !resolve_tagged(in->operand.get(), pr.index0, pr.tag, type)) continue;
            const bool numeric = (type == 'N' || type == 'F' || type == 'I' || type == 'B' || type == 'Y');
            if (!numeric && type != 'C' && type != 'D') continue;
            pr.kind = numeric ? 'N' : type;
            bool ok = true;
            for (const auto& item : in->items) {
                if (dynamic_cast<const LitNull*>(item.get())) continue;   // never matches
                std::string k;
                const bool got = numeric ? number_key(item.get(), k)
                               : type == 'C' ? text_key(item.get(), k) : date_key(item.get(), k);
                if (!got) { ok = false; break; }
                pr.keys.push_back(k);
            }
            if (!ok) continue;
            std::sort(pr.keys.begin(), pr.keys.end());
            pr.keys.erase(std::unique(pr.keys.begin(), pr.keys.end()), pr.keys.end());
            pr.describe = sql_message(MessageId::SqlselTagInKeyS, pr.tag, std::to_string(pr.keys.size()));
            probes.push_back(std::move(pr));
            continue;
        }
        if (const auto* cmp = dynamic_cast<const Cmp*>(term)) {
            CmpOp op = cmp->op;
            const Expr* fe = cmp->lhs.get();
            const Expr* le = cmp->rhs.get();
            KeyProbe pr;
            char type = 0;
            if (!resolve_tagged(fe, pr.index0, pr.tag, type)) {
                std::swap(fe, le);
                pr.tag.clear();
                if (!resolve_tagged(fe, pr.index0, pr.tag, type)) continue;
                if (op == CmpOp::LT) op = CmpOp::GT;
                else if (op == CmpOp::LE) op = CmpOp::GE;
                else if (op == CmpOp::GT) op = CmpOp::LT;
                else if (op == CmpOp::GE) op = CmpOp::LE;
            }
            std::string k;
            if (type == 'C' && op == CmpOp::EQ && text_key(le, k)) {
                pr.kind = 'C';
                pr.keys.push_back(k);
                pr.describe = sql_message(MessageId::SqlselTagKey, pr.tag, k);
                probes.push_back(std::move(pr));
            } else if (type == 'D' && date_key(le, k) && op != CmpOp::NE) {
                pr.kind = 'D';
                if (op == CmpOp::EQ) {
                    pr.keys.push_back(k);
                    pr.describe = sql_message(MessageId::SqlselTagKey2, pr.tag, k);
                } else {
                    // Bounds are scanned inclusive; the WHERE drops a strict bound's equal rows.
                    const char* sym = op == CmpOp::GT ? ">" : op == CmpOp::GE ? ">=" : op == CmpOp::LT ? "<" : "<=";
                    const bool lower = (op == CmpOp::GT || op == CmpOp::GE);
                    // DQ-0210 (2026-12-21 PT): the range terms of ONE date field
                    // merge into one [lo, hi] walk, as the numeric fields below
                    // do. Before, `D >= DATE '..' AND D <= DATE '..'` made two
                    // open-ended probes; each was costed alone, the wider one
                    // failed the cost rule and the seek read only one bound
                    // (S0, 1M rows: 23,856 candidates for 11,341 rows). The
                    // tighter bound wins; on equal keys a strict one is kept
                    // (the walk is inclusive either way).
                    KeyProbe* same = nullptr;
                    for (auto& q : probes)
                        if (q.kind == 'D' && q.range && q.index0 == pr.index0) { same = &q; break; }
                    KeyProbe* target = same ? same : &pr;
                    target->range = true;
                    if (lower) {
                        if (!target->has_lo || k > target->lo || (k == target->lo && op == CmpOp::GT)) {
                            target->has_lo = true; target->lo = k; target->lo_sym = sym;
                        }
                    } else {
                        if (!target->has_hi || k < target->hi || (k == target->hi && op == CmpOp::LT)) {
                            target->has_hi = true; target->hi = k; target->hi_sym = sym;
                        }
                    }
                    target->describe = sql_message(MessageId::SqlselTagRange,
                target->tag, (target->has_lo ? target->lo_sym + target->lo : std::string()), (target->has_lo && target->has_hi ? " and " : ""), (target->has_hi ? target->hi_sym + target->hi : std::string()));
                    if (same) continue;
                }
                probes.push_back(std::move(pr));
            }
        }
    }

    for (const Expr* term : terms) {
        const auto* cmp = dynamic_cast<const Cmp*>(term);
        if (!cmp) continue;
        CmpOp op = cmp->op;
        if (op != CmpOp::EQ && op != CmpOp::LT && op != CmpOp::LE &&
            op != CmpOp::GT && op != CmpOp::GE) continue;
        const auto* field = dynamic_cast<const FieldRef*>(cmp->lhs.get());
        const auto* number = dynamic_cast<const LitNumber*>(cmp->rhs.get());
        if (!field || !number) {
            field = dynamic_cast<const FieldRef*>(cmp->rhs.get());
            number = dynamic_cast<const LitNumber*>(cmp->lhs.get());
            // `5 < x` reads as `x > 5`.
            if (op == CmpOp::LT) op = CmpOp::GT;
            else if (op == CmpOp::LE) op = CmpOp::GE;
            else if (op == CmpOp::GT) op = CmpOp::LT;
            else if (op == CmpOp::GE) op = CmpOp::LE;
        }
        if (!field || !number) continue;
        std::string name = field->name;
        const auto dot = name.rfind('.');
        if (dot != std::string::npos) {
            if (!qualifier_matches(table, name.substr(0, dot))) continue;
            name = name.substr(dot + 1);
        }
        const auto index0 = field_index_ci(*table.area, name);
        if (!index0) continue;
        const char type = static_cast<char>(std::toupper(static_cast<unsigned char>(
            table.area->fields()[*index0].type)));
        if (type != 'N' && type != 'F' && type != 'I' && type != 'B' && type != 'Y') continue;
        const double v = number->v;
        // A negative bound is not seeked. Until constant folding (2026-12-11)
        // a negative was always unary minus, never a literal, so no seek has
        // been measured on negative keys; this keeps that behaviour.
        if (v < 0) continue;
        if (!std::isfinite(v) || seek_number_text(v).empty()) continue;
        const std::string want = up(table.area->fields()[*index0].name);
        std::string tag;
        for (const auto& t : tags) {
            if (up(trim(t)) == want) { tag = up(trim(t)); break; }
        }
        if (tag.empty()) continue;
        FieldWant* fw = nullptr;
        for (auto& w : wants) if (w.index0 == *index0) fw = &w;
        if (!fw) { wants.push_back(FieldWant{}); fw = &wants.back(); fw->index0 = *index0; fw->tag = tag; }
        if (op == CmpOp::EQ) {
            if (!fw->has_eq) { fw->has_eq = true; fw->eq = v; }
        } else if (op == CmpOp::GT || op == CmpOp::GE) {
            if (!fw->has_lo || v > fw->lo || (v == fw->lo && op == CmpOp::GT)) {
                fw->has_lo = true; fw->lo = v; fw->lo_strict = (op == CmpOp::GT);
            }
        } else {
            if (!fw->has_hi || v < fw->hi || (v == fw->hi && op == CmpOp::LT)) {
                fw->has_hi = true; fw->hi = v; fw->hi_strict = (op == CmpOp::LT);
            }
        }
    }
    if (note) {
        // Plan report: say, in plain words, why a term was never a seek
        // candidate. These rules restate the two loops above; a term that
        // gets no reason here was a candidate, and the reads below say why
        // a candidate was dropped.
        const auto field_label = [&](const Expr* e, std::string& name, std::string& tag, char& type) -> bool {
            const auto* f = dynamic_cast<const FieldRef*>(e);
            if (!f) return false;
            name = f->name;
            const auto dot = name.rfind('.');
            if (dot != std::string::npos) {
                if (!qualifier_matches(table, name.substr(0, dot))) return false;
                name = name.substr(dot + 1);
            }
            const auto idx = field_index_ci(*table.area, name);
            if (!idx) return false;
            name = up(table.area->fields()[*idx].name);
            type = static_cast<char>(std::toupper(static_cast<unsigned char>(table.area->fields()[*idx].type)));
            tag.clear();
            for (const auto& t : tags) if (up(trim(t)) == name) { tag = name; break; }
            return true;
        };
        const auto is_lit = [](const Expr* e) {
            return dynamic_cast<const LitNumber*>(e) || dynamic_cast<const LitString*>(e) ||
                   dynamic_cast<const LitBool*>(e) || dynamic_cast<const LitNull*>(e);
        };
        const auto no_tag = [](const std::string& f) { return sql_message(MessageId::SqlselHasNoTagNamedAfterIt, f); };
        for (const Expr* term : terms) {
            std::string name, tag;
            char type = 0;
            if (const auto* bb = dynamic_cast<const BoolBin*>(term)) {
                if (bb->op == BoolOp::OR && !or_seek_on) decline(sql_message(MessageId::SqlselAnOrIsNeverSplitIntoSeeks));
                continue;
            }
            if (dynamic_cast<const Not*>(term)) { decline(sql_message(MessageId::SqlselANotTermIsNeverSeeked)); continue; }
            if (const auto* b = dynamic_cast<const Between*>(term)) {
                decline(field_label(b->operand.get(), name, tag, type)
                            ? sql_message(MessageId::SqlselBetweenOnIsNeverSeekedTwoComparisons, name)
                            : std::string(sql_message(MessageId::SqlselBetweenIsNeverSeeked)));
                continue;
            }
            if (dynamic_cast<const Like*>(term)) { decline(sql_message(MessageId::SqlselLikeIsNeverSeeked)); continue; }
            if (const auto* in = dynamic_cast<const InList*>(term)) {
                if (in->negated) { decline(sql_message(MessageId::SqlselNotInIsNeverSeeked)); continue; }
                if (!field_label(in->operand.get(), name, tag, type)) { decline(sql_message(MessageId::SqlselInOnAnExpressionIsNeverSeeked)); continue; }
                if (tag.empty()) { decline(no_tag(name)); continue; }
                if (in->items.size() > 1000) decline(sql_message(MessageId::SqlselInOnHasMoreThan1000, name));
                continue;
            }
            const auto* cmp = dynamic_cast<const Cmp*>(term);
            if (!cmp) { decline(sql_message(MessageId::SqlselThisKindOfConditionIsNeverSeeked)); continue; }
            const Expr* val = cmp->rhs.get();
            if (!field_label(cmp->lhs.get(), name, tag, type)) {
                val = cmp->lhs.get();
                if (!field_label(cmp->rhs.get(), name, tag, type)) {
                    decline(sql_message(MessageId::SqlselOnlyAFieldComparedWithAConstant));
                    continue;
                }
            }
            if (!is_lit(val)) { decline(sql_message(MessageId::SqlselIsComparedWithAnExpressionNotA, name)); continue; }
            if (tag.empty()) { decline(no_tag(name)); continue; }
            if (cmp->op == CmpOp::NE) { decline(sql_message(MessageId::SqlselOnIsNeverSeeked, name)); continue; }
            const bool numeric = (type == 'N' || type == 'F' || type == 'I' || type == 'B' || type == 'Y');
            if (numeric) {
                const auto* n = dynamic_cast<const LitNumber*>(val);
                if (!n) decline(sql_message(MessageId::SqlselIsComparedWithAValueThatIs, name));
                else if (n->v < 0) decline(sql_message(MessageId::SqlselIsComparedWithANegativeNumberNegative, name));
            } else if (type == 'C') {
                const auto* t = dynamic_cast<const LitString*>(val);
                if (cmp->op != CmpOp::EQ) decline(sql_message(MessageId::SqlselOnlyIsSeekedOnTheTextField, name));
                else if (!t || dynamic_cast<const LitDate*>(val)) decline(sql_message(MessageId::SqlselIsComparedWithAValueThatIs2, name));
                else if (to_number(trim(t->v)).has_value() || trim(t->v).empty())
                    decline(sql_message(MessageId::SqlselABlankTextValueOrOneThat, name));
            } else if (type == 'D') {
                if (!dynamic_cast<const LitDate*>(val))
                    decline(sql_message(MessageId::SqlselIsComparedWithTextNotDateYyyy, name));
            } else {
                decline(sql_message(MessageId::SqlselIsAFieldOfTypeWhichIs, name, std::string(1, type)));
            }
        }
    }
    // Step 4b (DQ-0213, 2026-12-22 PT): an OR term is seeked when EVERY side
    // of it can be (each side is planned as its own AND list, so a side may
    // itself be `A = 1 AND B > 2` or hold a nested OR); the sides' record
    // lists are UNIONED, and that union is intersected with the other terms'
    // lists. One side that cannot be seeked leaves the whole OR to the
    // scan, since a row could pass through that side. The full WHERE still
    // decides every row. DOTTALK_SQLSEL_OR_SEEK=0 keeps the old rule (an OR
    // is never seeked).
    std::vector<const BoolBin*> or_terms;
    if (or_seek_on) {
        for (const Expr* term : terms)
            if (const auto* bb = dynamic_cast<const BoolBin*>(term))
                if (bb->op == BoolOp::OR) or_terms.push_back(bb);
    }
    if (wants.empty() && probes.empty() && or_terms.empty()) return false;

    const std::uint64_t rec_count = static_cast<std::uint64_t>(table.area->recCount64());
    const std::uint64_t range_limit = std::max<std::uint64_t>(1000, rec_count / 4);
    const std::string saved = im->activeTag();
    bool any = false;
    std::vector<std::uint64_t> result;
    std::string describe, first_tag, first_value;
    for (const auto& w : wants) {
        std::string part;
        bool usable = false;
        std::vector<std::uint64_t> recnos;
        try {
            const std::string fname = up(table.area->fields()[w.index0].name);
            if (!cli::index_assist::use_tag_for_field(*im, w.tag, static_cast<int>(w.index0) + 1)) {
                decline(sql_message(MessageId::SqlselCouldNotBeUsedFor, w.tag, fname));
                continue;
            }
            if (w.has_eq) {
                if (w.eq == 0.0) {
                    decline(sql_message(MessageId::Sqlsel0IsNeverSeekedABlankCell, fname));
                    continue;
                }
                const std::string text = seek_number_text(w.eq);
                if (!cli::index_assist::append_equal_key(*im, text, recnos)) {
                    decline(sql_message(MessageId::SqlselCouldNotBeReadFor, w.tag, fname, text));
                    continue;
                }
                usable = true;
                part = sql_message(MessageId::SqlselTagKey2, w.tag, text);
                if (first_tag.empty()) { first_tag = w.tag; first_value = text; }
            } else {
                // A range holding 0 would miss blank cells (they read 0).
                const bool below_zero_ok = w.has_hi && (w.hi < 0.0 || (w.hi == 0.0 && w.hi_strict));
                const bool above_zero_ok = w.has_lo && (w.lo > 0.0 || (w.lo == 0.0 && w.lo_strict));
                if (!below_zero_ok && !above_zero_ok) {
                    decline(sql_message(MessageId::SqlselTheRangeOnHolds0ABlank, fname));
                    continue;
                }
                if (w.has_lo && w.has_hi && w.lo > w.hi) { usable = true; }
                else {
                    const std::string lo_text = w.has_lo ? seek_number_text(w.lo) : std::string();
                    const std::string hi_text = w.has_hi ? seek_number_text(w.hi) : std::string();
                    const auto walk = cli::index_assist::append_key_range(*im, w.has_lo ? &lo_text : nullptr,
                                                                          w.has_hi ? &hi_text : nullptr, range_limit,
                                                                          recnos);
                    if (walk == cli::index_assist::RangeWalk::TooMany) {
                        decline(sql_message(MessageId::SqlselTheRangeOnMatchesMoreThanRows, fname, std::to_string(range_limit)));
                        continue;
                    }
                    if (walk != cli::index_assist::RangeWalk::Ok) {
                        decline(sql_message(MessageId::SqlselCouldNotBeReadForTheRange, w.tag, fname));
                        continue;
                    }
                    usable = true;
                }
                part = sql_message(MessageId::SqlselTagRange2, w.tag);
                if (w.has_lo) part += std::string(w.lo_strict ? ">" : ">=") + seek_number_text(w.lo);
                if (w.has_lo && w.has_hi) part += " ";
                if (w.has_hi) part += std::string(w.hi_strict ? "<" : "<=") + seek_number_text(w.hi);
                if (first_tag.empty()) { first_tag = w.tag; first_value = part; }
            }
        } catch (...) {
            usable = false;
        }
        if (!usable) continue;
        cli::index_assist::sort_unique(recnos);
        if (!any) {
            result = std::move(recnos);
            any = true;
        } else {
            std::vector<std::uint64_t> both;
            std::set_intersection(result.begin(), result.end(), recnos.begin(), recnos.end(),
                                  std::back_inserter(both));
            result = std::move(both);
        }
        describe += (describe.empty() ? "" : "; ") + part;
    }
    // The C tag safety probe: does the active tag hold a value key that starts
    // with whitespace or a control character, other than the blank key? Keys
    // are the field length, padded with spaces, so such keys sort in two
    // runs: between the all-NUL key and blank-with-0x1F-last (a control
    // character before the first non-space), and after the blank key up to
    // space-then-0xFF. Two range reads, normally both empty.
    const auto c_tag_has_leading_space = [&](std::size_t len) -> bool {
        return c_tag_holds_leading_space(im, len);
    };
    for (const auto& pr : probes) {
        bool usable = false;
        std::vector<std::uint64_t> recnos;
        try {
            const std::string fname = up(table.area->fields()[pr.index0].name);
            if (!cli::index_assist::use_tag_for_field(*im, pr.tag, static_cast<int>(pr.index0) + 1)) {
                decline(sql_message(MessageId::SqlselCouldNotBeUsedFor, pr.tag, fname));
                continue;
            }
            if (pr.kind == 'C') {
                const std::size_t len = static_cast<std::size_t>(table.area->fields()[pr.index0].length);
                if (c_tag_has_leading_space(len)) {
                    decline(sql_message(MessageId::SqlselHoldsAValueThatStartsWithA, pr.tag, fname));
                    continue;
                }
            }
            if (!pr.range) {
                bool bad = false;
                for (const std::string& text : pr.keys) {
                    if (!cli::index_assist::append_equal_key(*im, text, recnos)) { bad = true; break; }
                }
                if (bad) {
                    decline(sql_message(MessageId::SqlselCouldNotBeReadFor2, pr.tag, fname));
                    continue;
                }
                usable = true;
            } else {
                const auto walk = cli::index_assist::append_key_range(*im, pr.has_lo ? &pr.lo : nullptr,
                                                                      pr.has_hi ? &pr.hi : nullptr, range_limit,
                                                                      recnos);
                if (walk == cli::index_assist::RangeWalk::TooMany) {
                    decline(sql_message(MessageId::SqlselTheRangeOnMatchesMoreThanRows, fname, std::to_string(range_limit)));
                    continue;
                }
                if (walk != cli::index_assist::RangeWalk::Ok) {
                    decline(sql_message(MessageId::SqlselCouldNotBeReadForTheRange, pr.tag, fname));
                    continue;
                }
                usable = true;
            }
        } catch (...) {
            usable = false;
        }
        if (!usable) continue;
        cli::index_assist::sort_unique(recnos);
        if (first_tag.empty()) { first_tag = pr.tag; first_value = pr.describe; }
        if (!any) {
            result = std::move(recnos);
            any = true;
        } else {
            std::vector<std::uint64_t> both;
            std::set_intersection(result.begin(), result.end(), recnos.begin(), recnos.end(),
                                  std::back_inserter(both));
            result = std::move(both);
        }
        describe += (describe.empty() ? "" : "; ") + pr.describe;
    }
    // Under natural order saved is empty (no tag): reopen tagless, or STATUS
    // shows the tag the seek read and a later ride takes it as the order.
    cli::index_assist::restore_tag(*table.area, *im, saved);
    for (const BoolBin* orb : or_terms) {
        std::vector<const Expr*> sides;
        std::vector<const Expr*> stack{orb->rhs.get(), orb->lhs.get()};
        while (!stack.empty()) {
            const Expr* e = stack.back(); stack.pop_back();
            const auto* b = dynamic_cast<const BoolBin*>(e);
            if (b && b->op == BoolOp::OR) { stack.push_back(b->rhs.get()); stack.push_back(b->lhs.get()); }
            else sides.push_back(e);
        }
        std::vector<std::uint64_t> uni;
        std::string or_describe, or_tag, or_value;
        bool ok = !sides.empty();
        for (const Expr* side : sides) {
            std::vector<const Expr*> side_terms;
            collect_and_conjuncts(side, side_terms);
            WhereSeek sub;
            if (!plan_where_seek_terms(execution, table, side_terms, sub)) {
                decline(sql_message(MessageId::SqlselAnOrIsSeekedOnlyWhenEvery));
                ok = false;
                break;
            }
            std::vector<std::uint64_t> u;
            std::set_union(uni.begin(), uni.end(), sub.recnos.begin(), sub.recnos.end(), std::back_inserter(u));
            uni = std::move(u);
            if (uni.size() > range_limit) {
                decline(sql_message(MessageId::SqlselTheOrMatchesMoreThanRowsThe, std::to_string(range_limit)));
                ok = false;
                break;
            }
            or_describe += (or_describe.empty() ? "(" : " OR (") + sub.describe + ")";
            if (or_tag.empty()) { or_tag = sub.tag; or_value = sub.value; }
        }
        if (!ok) continue;
        if (first_tag.empty()) { first_tag = or_tag; first_value = or_value; }
        if (!any) {
            result = std::move(uni);
            any = true;
        } else {
            std::vector<std::uint64_t> both;
            std::set_intersection(result.begin(), result.end(), uni.begin(), uni.end(),
                                  std::back_inserter(both));
            result = std::move(both);
        }
        describe += (describe.empty() ? "" : "; ") + or_describe;
    }
    if (!any) return false;
    out.tag = first_tag;
    out.value = first_value;
    out.describe = describe;
    out.recnos = std::move(result);
    return true;
#else
    (void)execution; (void)table; (void)terms; (void)out;
    return false;
#endif
}

// RECNO() = <number>, either way round: that number. 0: something else.
std::uint64_t asked_record(const dottalk::expr::Expr* term) {
    using namespace dottalk::expr;
    const auto* compare = dynamic_cast<const Cmp*>(term);
    if (!compare || compare->op != CmpOp::EQ) return 0;
    const auto* call = dynamic_cast<const FunctionCall*>(compare->lhs.get());
    const auto* value = dynamic_cast<const LitNumber*>(compare->rhs.get());
    if (!call) { call = dynamic_cast<const FunctionCall*>(compare->rhs.get()); value = dynamic_cast<const LitNumber*>(compare->lhs.get()); }
    if (!call || !value || !call->args.empty() || up(call->name) != "RECNO") return 0;
    return value->v >= 1 && value->v < 9007199254740992.0 && value->v == std::floor(value->v) ? static_cast<std::uint64_t>(value->v) : 0;
}

bool plan_where_seek(QueryExecution& execution, const TableRef& table, const dottalk::expr::Expr* where,
                     WhereSeek& out) {
    if (!where) return false;
    std::vector<const dottalk::expr::Expr*> terms;
    collect_and_conjuncts(where, terms);
    for (const auto* term : terms) {
        if ((out.record = asked_record(term)) == 0) continue;
        if (out.record <= table.area->recCount64()) out.recnos = {out.record};
        return true;
    }
    return plan_where_seek_terms(execution, table, terms, out);
}

// INDEX-DRIVEN WHERE: materialize_join_source for one table under a WHERE.
// WHERE RECNO() = <number> reads that record alone. Else, when plan_where_seek finds a usable tag, only its candidate records and the
// records this transaction has staged a change to are read (ascending record
// number, deleted records skipped, as the scan does); staged rows are folded
// in exactly as materialize_join_source folds them. Otherwise the whole table
// is read. `seek` reports what was used (empty tag: the scan ran).
bool materialize_where_source(QueryExecution& execution, const TableRef& table,
                              const dottalk::TupleColumns& columns,
                              const dottalk::expr::Expr* where,
                              std::vector<dottalk::TupleRow>& rows,
                              std::string& error, WhereSeek& seek,
                              DmlRowFilter* filter = nullptr) {
    seek = WhereSeek{};
    if (!plan_where_seek(execution, table, where, seek)) {
        std::vector<std::string> declined = std::move(seek.declined);   // plan report (DQ-0212)
        seek = WhereSeek{};
        seek.declined = std::move(declined);
        return materialize_join_source(execution, table, columns, rows, error, filter);
    }
    std::vector<std::uint64_t> recnos = seek.recnos;
    const std::vector<std::uint64_t> staged = seek.record ? std::vector<std::uint64_t>{} : staged_recnos(table.area);
    recnos.insert(recnos.end(), staged.begin(), staged.end());
    std::sort(recnos.begin(), recnos.end());
    recnos.erase(std::unique(recnos.begin(), recnos.end()), recnos.end());
    const std::uint64_t count = static_cast<std::uint64_t>(table.area->recCount64());
    const auto focus = execution.cli ? execution.cli->focus_area(*table.area) : nullptr;
    SourceRowReader reader(execution, *table.area);
    for (const std::uint64_t recno : recnos) {
        if (recno < 1 || recno > count) continue;   // a staged insert: the overlay adds it
        std::vector<std::string> values;
        std::vector<bool> nulls;
        if (!reader.read_at(recno, values, &nulls) || table.area->isDeleted()) continue;
        dottalk::TupleRow row;
        row.columns = columns;
        row.values = std::move(values);
        row.cell_kinds = kinds_from_nulls(nulls, row.values.size());
        row.fragments.push_back({-1, recno, dottalk::TupleSourceKind::DBF,
                                 false, "SQLSEL:" + table.alias});
        if (filter && !filter->keep(row, recno)) continue;
        rows.push_back(std::move(row));
        if (filter && filter->stopped) break;
    }
    overlay_staged_rows(execution, table, columns, rows, seek.record);
    return true;
}

void report_where_seek(QueryExecution& execution, const WhereSeek& seek) {
    if (!seek.tag.empty()) {
        diagnostic(execution, DiagnosticCode::Information)
            << sql_message(MessageId::SqlselWhereAccessPathCdxSeekCandidates, seek.describe, seek.recnos.size());
    }
    // Plan report (DQ-0212, SET OPTIMIZE REPORT ON): what was not used and why.
    if (!execution.cli || !cli::Settings::optimizeReportOn()) return;
    std::string why;
    for (const auto& d : seek.declined) why += (why.empty() ? "" : "; ") + d;
    if (seek.tag.empty()) {
        diagnostic(execution, DiagnosticCode::Information)
            << sql_message(MessageId::SqlselOptimizeSqlselWhereNoIndexSeek, (why.empty() ? std::string() : ": " + why));
    } else if (!why.empty()) {
        diagnostic(execution, DiagnosticCode::Information)
            << sql_message(MessageId::SqlselOptimizeSqlselWhereNotUsed, why);
    }
}

// Which source a field name reads, resolved the way CiIndex resolves it over
// the joined layout (full "alias.field" first, then a short name that must be
// unique across every source). -1: unknown or ambiguous. Does not call
// CiIndex::find, which records ambiguity for later diagnostics.
int pushdown_owner(const std::string& name, const std::vector<std::vector<dottalk::TupleColumn>>& sources) {
    const auto upper = [](std::string v) {
        for (auto& c : v) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return v;
    };
    const std::string want = upper(name);
    for (std::size_t t = 0; t < sources.size(); ++t)
        for (const auto& c : sources[t]) if (upper(c.name) == want) return static_cast<int>(t);
    int owner = -1;
    for (std::size_t t = 0; t < sources.size(); ++t) {
        for (const auto& c : sources[t]) {
            const auto dot = c.name.rfind('.');
            const std::string short_name = dot == std::string::npos ? c.name : c.name.substr(dot + 1);
            if (upper(short_name) != want) continue;
            if (owner != -1) return -1;
            owner = static_cast<int>(t);
        }
    }
    return owner;
}

// SPEED ROUND 4 (2026-12-10, owner go): the pushdown plan, shared by the
// multi-join path and the two-table path.
//
// A PushFilter drops a source row only when EVERY one of its branches has a
// conjunct that is FALSE or UNKNOWN on that row. A plain top-level AND term
// owned by one source is a filter with one branch of one conjunct -- the rule
// the multi-join path has used since 2f5e7a0b2.
//
// NEW: a top-level OR term (TPC-H Q19: three OR'ed groups mixing both
// tables) yields an implied filter for a source when every OR branch has at
// least one AND conjunct owned by that source alone. Branch i is
// L_i AND R_i, where L_i is its conjuncts owned by the source; when every L_i
// is FALSE or UNKNOWN, every branch is FALSE or UNKNOWN, the OR is not TRUE,
// and the full WHERE (whose top-level AND contains this OR) drops every
// joined row built from that source row. So the filter only drops rows the
// WHERE would drop -- the same guarantee, in three-valued logic, as the AND
// rule. Terms common to every branch (Q19's ship mode and ship instruction)
// are covered automatically: they sit in every L_i. The full WHERE still
// decides every joined row.
struct PushFilter {
    std::vector<std::vector<const dottalk::expr::Expr*>> branches;
};

int pushdown_single_owner(const dottalk::expr::Expr* term,
                          const std::vector<std::vector<dottalk::TupleColumn>>& sources) {
    std::vector<std::string> fields;
    if (!collect_predicate_fields(term, fields) || fields.empty() || has_argless_call(term)) return -1;
    const int owner = pushdown_owner(fields.front(), sources);
    for (const auto& f : fields) {
        if (pushdown_owner(f, sources) != owner) return -1;
    }
    return owner;
}

void collect_or_branches(const dottalk::expr::Expr* node, std::vector<const dottalk::expr::Expr*>& out) {
    using namespace dottalk::expr;
    if (const auto* b = dynamic_cast<const BoolBin*>(node)) {
        if (b->op == BoolOp::OR) {
            collect_or_branches(b->lhs.get(), out);
            collect_or_branches(b->rhs.get(), out);
            return;
        }
    }
    if (node) out.push_back(node);
}

// Filters per source for a compiled WHERE (empty vectors: nothing to push).
std::vector<std::vector<PushFilter>> plan_where_pushdown(
        const dottalk::expr::Expr* where,
        const std::vector<std::vector<dottalk::TupleColumn>>& sources) {
    std::vector<std::vector<PushFilter>> per_source(sources.size());
    std::vector<const dottalk::expr::Expr*> terms;
    collect_and_conjuncts(where, terms);
    for (const auto* term : terms) {
        const int owner = pushdown_single_owner(term, sources);
        if (owner >= 0) {
            per_source[static_cast<std::size_t>(owner)].push_back(PushFilter{{{term}}});
            continue;
        }
        std::vector<const dottalk::expr::Expr*> branches;
        collect_or_branches(term, branches);
        if (branches.size() < 2) continue;
        std::vector<std::vector<const dottalk::expr::Expr*>> branch_conjuncts(branches.size());
        for (std::size_t b = 0; b < branches.size(); ++b) collect_and_conjuncts(branches[b], branch_conjuncts[b]);
        for (std::size_t t = 0; t < sources.size(); ++t) {
            PushFilter filter;
            for (const auto& conjuncts : branch_conjuncts) {
                std::vector<const dottalk::expr::Expr*> owned;
                for (const auto* c : conjuncts) {
                    if (pushdown_single_owner(c, sources) == static_cast<int>(t)) owned.push_back(c);
                }
                if (owned.empty()) { filter.branches.clear(); break; }
                filter.branches.push_back(std::move(owned));
            }
            if (!filter.branches.empty()) per_source[t].push_back(std::move(filter));
        }
    }
    return per_source;
}

// True: keep the row (some branch has no FALSE/UNKNOWN conjunct; an
// evaluation error never drops a row -- the full WHERE judges it).
bool push_filter_keeps(const PushFilter& filter, const dottalk::TupleRow& row,
                       dottalk::exprglue::TupleViewContext& ctx) {
    for (const auto& branch : filter.branches) {
        bool branch_alive = true;
        for (const auto* conjunct : branch) {
            const PredicateVerdict verdict = evaluate_tuple_predicate(conjunct, row, ctx);
            if (verdict.state == PredicateState::False || verdict.state == PredicateState::Unknown) {
                branch_alive = false;
                break;
            }
        }
        if (branch_alive) return true;
    }
    return false;
}

// ---- SPEED ROUND 5 (2026-12-10, owner go): lean multi-join stages ----
//
// Measured before this round (TPC-DS-derived Q25 at SF 0.01, cloud perf):
// most of the time went to malloc/free, because every joined candidate was a
// full TupleRow -- its own copy of every column descriptor and every value of
// every table joined so far. The stages now carry a candidate as one row id
// per table (JoinTuple) and evaluate predicates through ONE scratch row per
// stage whose values are refilled in place. Only rows that survive the full
// WHERE are built as TupleRows. Three more changes ride on that:
//
//  1. Columns. When the statement names its fields (no *, no macro, no
//     FIELD()/EVAL()), a source keeps only fields whose name appears as a word
//     in the SELECT list, WHERE, any ON text or ORDER BY. Every field with a
//     referenced SHORT name is kept in EVERY table, so a name that was
//     ambiguous before is still ambiguous, and the same names resolve to the
//     same cells.
//  2. Composite hash keys. A stage buckets on EVERY top-level `a = b` term
//     that pairs a joined column with a new-table column, not just the first.
//     As before, a bucket is only a SUPERSET: the full predicate still decides
//     every candidate.
//  3. Planned order (INNER chains of 3+ tables only). The ON conjuncts are
//     pooled; the chain starts at the smallest table WHERE pushdown reduced
//     (else the smallest) and adds the smallest table linked by an equality.
//     Each conjunct is evaluated at the first stage where all its tables are
//     present. A row passes iff every conjunct is TRUE -- the same rule as
//     every ON being TRUE -- and the output is sorted back to FROM order by
//     row ids, which is the order the FROM-order nested loop produced. Any
//     doubt (an unresolved or ambiguous name, a name a stage could not yet
//     see in FROM order, RECNO()-style calls, an evaluation error) runs the
//     FROM-order path instead, which reports exactly what it reported before.
struct JoinSource {
    std::vector<dottalk::TupleColumn> columns;   // kept layout
    std::vector<dottalk::TupleRow> rows;         // values/cell_kinds/fragments; columns left empty
};

constexpr std::uint32_t kAbsentRow = 0xFFFFFFFFu;

struct LeanKeyPart {
    std::size_t left_pos = 0;    // position within the left part of the scratch layout
    std::size_t right_pos = 0;   // position within the new table's columns
    std::string left_name;
    std::string right_name;
};

bool join_order_by_estimate();

std::vector<LeanKeyPart> plan_lean_hash(const std::vector<const dottalk::expr::Expr*>& predicates,
                                        const dottalk::TupleRow& layout, std::size_t width,
                                        const std::vector<dottalk::TupleColumn>& right_columns) {
    std::vector<std::pair<std::string, std::string>> equalities;
    for (const auto* p : predicates) collect_and_equalities(p, equalities);
    std::vector<LeanKeyPart> parts;
    if (equalities.empty()) return parts;
    const dottalk::exprglue::CiIndex index(layout);
    const auto is_logical = [](const dottalk::TupleColumn& c) {
        return std::toupper(static_cast<unsigned char>(c.ftype)) == 'L';
    };
    for (const auto& [a, b] : equalities) {
        const auto pa = index.find(a);
        const auto pb = index.find(b);
        if (!pa || !pb) continue;
        const bool a_left = *pa < width, b_left = *pb < width;
        if (a_left == b_left) continue;
        LeanKeyPart part;
        part.left_pos = a_left ? *pa : *pb;
        part.right_pos = (a_left ? *pb : *pa) - width;
        part.left_name = a_left ? a : b;
        part.right_name = a_left ? b : a;
        if (is_logical(layout.columns[part.left_pos]) || is_logical(right_columns[part.right_pos])) continue;
        bool dup = false;
        // J-1: one part per new-table column. A second equality on the same
        // column (an implied one, or a.x = l.k AND b.y = l.k) adds hashing
        // work on the new table but no selectivity worth it; the full
        // predicate still decides every candidate.
        const bool one_per_column = join_order_by_estimate();
        for (const auto& p : parts)
            dup = dup || (p.right_pos == part.right_pos && (one_per_column || p.left_pos == part.left_pos));
        if (dup) continue;
        parts.push_back(std::move(part));
        if (parts.size() == 4) break;   // 2^4 bucket keys per row at most
    }
    return parts;
}

// The composite bucket key a row is filed under / probed with. One key per
// part: the NUMBER key when the cell parses as a number, else the TEXT key.
// Cmp's `=` compares two cells numerically when BOTH parse and as text
// otherwise, and two cells whose texts match (trimmed, case-folded) either
// both parse or both do not, so a true `=` always lands both cells on the
// same key. (hash_join_keys builds both keys; the old one-key stage filed
// every row under both, which this keeps as a superset with one map entry
// per row instead of up to 2^parts.) False: a key cell is NULL or absent,
// so `=` is UNKNOWN and the row cannot match.
bool lean_bucket_keys(const std::vector<const std::string*>& cells, std::vector<std::string>& out) {
    out.clear();
    out.emplace_back();
    std::string text_key;
    std::optional<std::string> number_key;
    for (std::size_t i = 0; i < cells.size(); ++i) {
        if (!cells[i]) { out.clear(); return false; }
        hash_join_keys(*cells[i], text_key, number_key);
        out[0].push_back('\x1f');
        out[0] += number_key ? *number_key : text_key;
    }
    return true;
}

// Fills `scratch` positions [offset, offset + width) from one source row (or
// with ProducedAbsent cells when the id is kAbsentRow, as extend_join_row did).
void lean_fill(dottalk::TupleRow& scratch, std::size_t offset, const JoinSource& source, std::uint32_t id) {
    const std::size_t width = source.columns.size();
    if (id == kAbsentRow) {
        for (std::size_t c = 0; c < width; ++c) {
            scratch.values[offset + c].clear();
            scratch.cell_kinds[offset + c] = dottalk::TupleCellKind::ProducedAbsent;
        }
        return;
    }
    const auto& row = source.rows[id];
    for (std::size_t c = 0; c < width; ++c) {
        scratch.values[offset + c].assign(row.values[c]);
        scratch.cell_kinds[offset + c] = row.cell_kind(c);
    }
}

// Expression evaluation reads only the FRONT fragment (RECNO(), DELETED());
// in a scratch row that is the start table's, as it was in a combined row.
void lean_front_fragment(dottalk::TupleRow& scratch, const JoinSource& start, std::uint32_t id) {
    scratch.fragments.clear();
    if (id != kAbsentRow && !start.rows[id].fragments.empty())
        scratch.fragments.push_back(start.rows[id].fragments.front());
}

dottalk::TupleRow lean_layout(const std::vector<const JoinSource*>& sources, std::size_t count) {
    dottalk::TupleRow layout;
    for (std::size_t k = 0; k < count; ++k)
        layout.columns.insert(layout.columns.end(), sources[k]->columns.begin(), sources[k]->columns.end());
    layout.values.resize(layout.columns.size());
    layout.cell_kinds.assign(layout.columns.size(), dottalk::TupleCellKind::Present);
    return layout;
}

struct LeanStage {
    JoinKind kind = JoinKind::Inner;
    std::vector<const dottalk::expr::Expr*> predicates;   // all must be TRUE (CROSS: none)
};

struct LeanRun {
    bool ok = true;
    std::size_t error_stage = 0;
    std::string error;
    std::vector<std::uint32_t> tuples;   // flat, stride = sources.size(), in `sources` order
    std::vector<std::string> lines;      // stage diagnostics, printed by the caller on success
};

// Runs the stages over `sources` in the order given (sources[0] is the start).
LeanRun run_lean_stages(const std::vector<const JoinSource*>& sources, const std::vector<LeanStage>& stages) {
    LeanRun out;
    const std::size_t n = sources.size();
    std::vector<std::uint32_t> tuples;
    tuples.reserve(sources[0]->rows.size());
    for (std::size_t i = 0; i < sources[0]->rows.size(); ++i) tuples.push_back(static_cast<std::uint32_t>(i));
    std::size_t stride = 1;
    for (std::size_t s = 0; s + 1 < n; ++s) {
        const LeanStage& stage = stages[s];
        const JoinSource& right = *sources[s + 1];
        dottalk::TupleRow scratch = lean_layout(sources, s + 2);
        const std::size_t width = scratch.columns.size() - right.columns.size();
        std::vector<std::size_t> offsets(s + 1, 0);
        for (std::size_t k = 1; k <= s; ++k) offsets[k] = offsets[k - 1] + sources[k - 1]->columns.size();
        const std::size_t left_count = tuples.size() / stride;
        const std::vector<LeanKeyPart> parts =
            left_count == 0 ? std::vector<LeanKeyPart>{} : plan_lean_hash(stage.predicates, scratch, width, right.columns);
        std::unordered_map<std::string, std::vector<std::uint32_t>> buckets;
        std::vector<std::string> keys;
        std::vector<const std::string*> cells(parts.size());
        if (!parts.empty()) {
            for (std::size_t ri = 0; ri < right.rows.size(); ++ri) {
                const auto& row = right.rows[ri];
                for (std::size_t p = 0; p < parts.size(); ++p)
                    cells[p] = dottalk::is_null_cell(row.cell_kind(parts[p].right_pos)) ? nullptr : &row.values[parts[p].right_pos];
                if (!lean_bucket_keys(cells, keys)) continue;
                for (auto& k : keys) buckets[std::move(k)].push_back(static_cast<std::uint32_t>(ri));
            }
        }
        dottalk::exprglue::TupleViewContext ctx;
        std::vector<std::uint32_t> joined;
        std::vector<std::uint32_t> probe;
        std::vector<std::uint32_t> ids(s + 2);
        std::size_t candidates = 0;
        const bool keep_right = stage.kind == JoinKind::Right || stage.kind == JoinKind::Full;
        std::vector<bool> right_matched(keep_right ? right.rows.size() : 0, false);
        for (std::size_t li = 0; li < left_count; ++li) {
            if (sqlsel::interrupt::should_stop()) break;   // DQ-0051 check point
            const std::uint32_t* left_ids = &tuples[li * stride];
            for (std::size_t k = 0; k <= s; ++k) lean_fill(scratch, offsets[k], *sources[k], left_ids[k]);
            lean_front_fragment(scratch, *sources[0], left_ids[0]);
            probe.clear();
            if (!parts.empty()) {
                for (std::size_t p = 0; p < parts.size(); ++p)
                    cells[p] = dottalk::is_null_cell(scratch.cell_kinds[parts[p].left_pos]) ? nullptr : &scratch.values[parts[p].left_pos];
                if (lean_bucket_keys(cells, keys)) {
                    for (const auto& k : keys) {
                        if (auto it = buckets.find(k); it != buckets.end())
                            probe.insert(probe.end(), it->second.begin(), it->second.end());
                    }
                    if (keys.size() > 1) {
                        std::sort(probe.begin(), probe.end());
                        probe.erase(std::unique(probe.begin(), probe.end()), probe.end());
                    }
                }
            } else {
                probe.resize(right.rows.size());
                for (std::size_t ri = 0; ri < right.rows.size(); ++ri) probe[ri] = static_cast<std::uint32_t>(ri);
            }
            candidates += probe.size();
            bool matched = false;
            std::copy(left_ids, left_ids + stride, ids.begin());
            for (const std::uint32_t ri : probe) {
                lean_fill(scratch, width, right, ri);
                ids[s + 1] = ri;
                bool keep = true;
                for (const auto* pred : stage.predicates) {
                    const PredicateVerdict verdict = evaluate_tuple_predicate(pred, scratch, ctx);
                    if (verdict.state == PredicateState::Error) {
                        out.ok = false;
                        out.error_stage = s + 1;
                        out.error = verdict.error;
                        return out;
                    }
                    if (verdict.state != PredicateState::True) { keep = false; break; }
                }
                if (keep) {
                    matched = true;
                    if (keep_right) right_matched[ri] = true;
                    joined.insert(joined.end(), ids.begin(), ids.end());
                }
            }
            if (!matched && (stage.kind == JoinKind::Left || stage.kind == JoinKind::Full)) {
                ids[s + 1] = kAbsentRow;
                joined.insert(joined.end(), ids.begin(), ids.end());
            }
        }
        // RIGHT / FULL (one stage, s == 0): every right row no left row matched
        // joins an absent left row.
        if (keep_right) {
            for (std::size_t ri = 0; ri < right.rows.size(); ++ri) {
                if (right_matched[ri]) continue;
                for (std::size_t k = 0; k <= s; ++k) ids[k] = kAbsentRow;
                ids[s + 1] = static_cast<std::uint32_t>(ri);
                joined.insert(joined.end(), ids.begin(), ids.end());
            }
        }
        const std::size_t output = joined.size() / (s + 2);
        std::ostringstream line;
        line << sql_message(MessageId::SqlselJoinStageAccessPathNestedLoopScan, join_kind_name(stage.kind), (s + 1));
        if (!parts.empty()) {
            line << sql_message(MessageId::SqlselOverHashBucketsOn);
            for (std::size_t p = 0; p < parts.size(); ++p)
                line << (p ? " AND " : "") << parts[p].left_name << " = " << parts[p].right_name;
            line << sql_message(MessageId::SqlselOuterRowSInnerRowSCandidates,
                left_count, right.rows.size(), candidates, output);
        } else {
            line << sql_message(MessageId::SqlselOuterRowSInnerRowSOutput, left_count, right.rows.size(), output);
        }
        out.lines.push_back(line.str());
        tuples = std::move(joined);
        stride = s + 2;
    }
    out.tuples = std::move(tuples);
    return out;
}

// Reads one join source into the lean form, keeping only `keep` positions
// (empty `keep_all` false + empty keep: no fields at all).
bool materialize_lean_source(QueryExecution& execution, const TableRef& table,
                             const std::vector<dottalk::TupleColumn>& full_columns,
                             const std::vector<std::size_t>& keep,
                             JoinSource& out, std::string& error) {
    out.columns.clear();
    for (const std::size_t k : keep) out.columns.push_back(full_columns[k]);
    if (table.relation) {
        out.rows.reserve(table.relation->rows.size());
        for (const auto& row : table.relation->rows) {
            dottalk::TupleRow lean;
            lean.values.reserve(keep.size());
            lean.cell_kinds.reserve(keep.size());
            for (const std::size_t k : keep) {
                lean.values.push_back(k < row.values.size() ? row.values[k] : std::string{});
                lean.cell_kinds.push_back(row.cell_kind(k));
            }
            out.rows.push_back(std::move(lean));
        }
        return true;
    }
    if (table_has_staged_changes(table.area)) {
        std::vector<dottalk::TupleRow> rows;
        if (!materialize_join_source(execution, table, full_columns, rows, error)) return false;
        out.rows.reserve(rows.size());
        for (auto& row : rows) {
            dottalk::TupleRow lean;
            lean.values.reserve(keep.size());
            lean.cell_kinds.reserve(keep.size());
            for (const std::size_t k : keep) {
                lean.values.push_back(std::move(row.values[k]));
                lean.cell_kinds.push_back(row.cell_kind(k));
            }
            lean.fragments = std::move(row.fragments);
            out.rows.push_back(std::move(lean));
        }
        return true;
    }
    const std::uint64_t count = static_cast<std::uint64_t>(table.area->recCount64());
    const auto focus = execution.cli ? execution.cli->focus_area(*table.area) : nullptr;
    SourceRowReader reader(execution, *table.area);
    // Past 16 million rows the vector grows as it fills: a filter may keep few of them.
    out.rows.reserve(static_cast<std::size_t>(std::min<std::uint64_t>(count, 16'000'000)));
    std::vector<std::string> values;
    std::vector<bool> nulls;
    for (std::uint64_t recno = 1; recno <= count; ++recno) {
        values.clear();
        nulls.clear();
        if (!reader.read_sequential(recno, values, &nulls) || table.area->isDeleted()) continue;
        dottalk::TupleRow row;
        row.values.reserve(keep.size());
        row.cell_kinds.reserve(keep.size());
        for (const std::size_t k : keep) {
            row.values.push_back(k < values.size() ? std::move(values[k]) : std::string{});
            row.cell_kinds.push_back(k < nulls.size() && nulls[k] ? dottalk::TupleCellKind::Null
                                                                  : dottalk::TupleCellKind::Present);
        }
        row.fragments.push_back({-1, recno, dottalk::TupleSourceKind::DBF,
                                 false, "SQLSEL:" + table.alias});
        out.rows.push_back(std::move(row));
    }
    return true;
}

// Rows `recnos` (ascending, unique) of a stored table as a lean join source:
// deleted records skipped and record numbers past the end ignored, as the
// sequential read does.
void read_source_recnos(QueryExecution& execution, const TableRef& table,
                        const std::vector<dottalk::TupleColumn>& full_columns,
                        const std::vector<std::size_t>& keep,
                        const std::vector<std::uint64_t>& recnos, JoinSource& out) {
    out.columns.clear();
    out.rows.clear();
    for (const std::size_t k : keep) out.columns.push_back(full_columns[k]);
    const std::uint64_t count = static_cast<std::uint64_t>(table.area->recCount64());
    const auto focus = execution.cli ? execution.cli->focus_area(*table.area) : nullptr;
    SourceRowReader reader(execution, *table.area);
    out.rows.reserve(recnos.size());
    std::vector<std::string> values;
    std::vector<bool> nulls;
    for (const std::uint64_t recno : recnos) {
        if (recno < 1 || recno > count) continue;
        values.clear();
        nulls.clear();
        if (!reader.read_at(recno, values, &nulls) || table.area->isDeleted()) continue;
        dottalk::TupleRow row;
        row.values.reserve(keep.size());
        row.cell_kinds.reserve(keep.size());
        for (const std::size_t k : keep) {
            row.values.push_back(k < values.size() ? std::move(values[k]) : std::string{});
            row.cell_kinds.push_back(k < nulls.size() && nulls[k] ? dottalk::TupleCellKind::Null
                                                                  : dottalk::TupleCellKind::Present);
        }
        row.fragments.push_back({-1, recno, dottalk::TupleSourceKind::DBF,
                                 false, "SQLSEL:" + table.alias});
        out.rows.push_back(std::move(row));
    }
}

// JOIN KEY READ (2026-12-13, TPC-E round 4, owner card "Go, as planned").
// Reads only the rows of a stored table whose join column can equal one of
// `keys` (the distinct non-NULL values another, already read source holds in
// the column it is equated with), by seeking each key in the table's own
// single-field CDX/LMDB tag. The record numbers are read in ascending order,
// so the rows keep the relative order a full read gives them. The caller
// only asks when every output row needs such a partner (see the note in
// execute_multi_join); the full ON and WHERE still decide every joined row.
// False (the caller reads the whole table): no usable tag, a transaction
// with staged rows, SET INDEXTXN OFF, a field type other than N/F/I/B/Y/C,
// a numeric key that is not > 0, a character key that is blank or reads as
// a number, a tag holding a leading-space value, or more than half the table.
bool read_source_by_keys(QueryExecution& execution, const TableRef& table,
                         const std::vector<dottalk::TupleColumn>& full_columns,
                         const std::vector<std::size_t>& keep,
                         std::size_t field0, const std::vector<std::string>& keys,
                         JoinSource& out, std::string& tag_used, std::size_t& rows_read) {
#if DOTTALK_HAS_XINDEX
    if (table.relation || !table.area || keys.empty()) return false;
    if (execution.cli && !cli::Settings::indexTxnOn()) return false;
    if (table_has_staged_changes(table.area)) return false;
    const std::uint64_t count = static_cast<std::uint64_t>(table.area->recCount64());
    std::vector<std::string> tags;
    xindex::IndexManager* im = cli::index_assist::self_maintaining_cdx(*table.area, &tags);
    if (!im) return false;
    const auto& fd = table.area->fields()[field0];
    const char type = static_cast<char>(std::toupper(static_cast<unsigned char>(fd.type)));
    const bool numeric = (type == 'N' || type == 'F' || type == 'I' || type == 'B' || type == 'Y');
    if (!numeric && type != 'C') return false;
    std::string tag;
    const std::string want = up(fd.name);
    for (const auto& t : tags) if (up(trim(t)) == want) { tag = up(trim(t)); break; }
    if (tag.empty()) return false;
    std::vector<std::string> seek_texts;
    seek_texts.reserve(keys.size());
    for (const std::string& raw : keys) {
        const std::string v = trim(raw);
        const auto n = dottalk::expr::to_number(v);
        if (numeric) {
            if (!n || !(*n > 0.0) || !std::isfinite(*n)) return false;
            const std::string text = seek_number_text(*n);
            if (text.empty()) return false;
            seek_texts.push_back(text);
        } else {
            if (v.empty() || n) return false;
            seek_texts.push_back(v);
        }
    }
    std::sort(seek_texts.begin(), seek_texts.end());
    seek_texts.erase(std::unique(seek_texts.begin(), seek_texts.end()), seek_texts.end());
    const std::string saved = im->activeTag();
    std::vector<std::uint64_t> recnos;
    bool usable = true;
    try {
        if (!cli::index_assist::use_tag_for_field(*im, tag, static_cast<int>(field0) + 1)) usable = false;
        if (usable && !numeric && c_tag_holds_leading_space(im, static_cast<std::size_t>(fd.length)))
            usable = false;
        for (std::size_t i = 0; usable && i < seek_texts.size(); ++i) {
            if (!cli::index_assist::append_equal_key(*im, seek_texts[i], recnos)) { usable = false; break; }
            if (recnos.size() > count / 2) { usable = false; break; }
        }
    } catch (...) {
        usable = false;
    }
    // Under natural order saved is empty (no tag): reopen tagless, or STATUS
    // shows the tag the seek read and a later ride takes it as the order.
    cli::index_assist::restore_tag(*table.area, *im, saved);
    if (!usable) return false;
    cli::index_assist::sort_unique(recnos);
    read_source_recnos(execution, table, full_columns, keep, recnos, out);
    tag_used = tag;
    rows_read = static_cast<std::size_t>(count);
    return true;
#else
    (void)execution; (void)table; (void)full_columns; (void)keep; (void)field0; (void)keys;
    (void)out; (void)tag_used; (void)rows_read;
    return false;
#endif
}

// J-1 (faster joins plan, 2026-12-22 PT): the planned join order picks the
// next table by ESTIMATED stage output -- rows so far x the new table's rows
// / the larger distinct-key count of the linking equality (the textbook
// estimate, Selinger et al. 1979) -- instead of by the new table's size, and
// equalities that share a column imply one more (a = b and b = c give a = c,
// columns of one type only), so a table can join through the table it is
// really tied to. Both change only the order the stages run in and which rows
// a stage can drop early; the output is still sorted back to FROM order and
// the full ON and WHERE still decide every row, so answers do not change.
// DOTTALK_JOIN_ORDER=SIZE keeps the rule before J-1 (smallest linked table,
// no implied equalities).
bool join_order_by_estimate() {
    static const bool on = [] {
        const char* v = std::getenv("DOTTALK_JOIN_ORDER");
        return !(v && up(v) == "SIZE");
    }();
    return on;
}

// Distinct non-NULL values in one column of a join source (right-trimmed
// text, hashed to 64 bits; an estimate only, never an answer).
std::size_t join_column_distinct(const JoinSource& source, std::size_t pos) {
    std::vector<std::uint64_t> hashes;
    hashes.reserve(source.rows.size());
    const std::hash<std::string_view> h;
    for (const auto& row : source.rows) {
        if (pos >= row.values.size() || dottalk::is_null_cell(row.cell_kind(pos))) continue;
        std::string_view v(row.values[pos]);
        while (!v.empty() && (v.back() == ' ' || v.back() == '\0')) v.remove_suffix(1);
        hashes.push_back(static_cast<std::uint64_t>(h(v)));
    }
    std::sort(hashes.begin(), hashes.end());
    return static_cast<std::size_t>(std::unique(hashes.begin(), hashes.end()) - hashes.begin());
}

// Position of `name` in a source's kept columns (full name first, then a
// unique short name); -1 when absent or ambiguous.
int source_column_position(const std::vector<dottalk::TupleColumn>& columns, const std::string& name) {
    const std::string want = up(name);
    for (std::size_t i = 0; i < columns.size(); ++i) if (up(columns[i].name) == want) return static_cast<int>(i);
    int found = -1;
    for (std::size_t i = 0; i < columns.size(); ++i) {
        const auto dot = columns[i].name.rfind('.');
        const std::string short_name = dot == std::string::npos ? columns[i].name : columns[i].name.substr(dot + 1);
        if (up(short_name) != want) continue;
        if (found != -1) return -1;
        found = static_cast<int>(i);
    }
    return found;
}

bool execute_multi_join(QueryExecution& execution, const std::string& select_list,
                        const std::string& from_clause,
                        const std::string& where_text,
                        const std::string& order_token,
                        bool order_desc,
                        NullsOrder order_nulls,
                        long long limit_n,
                        QueryResult* result_out,
                        std::size_t min_joins = 2) {
    TableRef first;
    std::vector<MultiJoinStage> stages;
    std::string error;
    if (!parse_multi_join_clause(from_clause, first, stages, error, min_joins)) {
        diagnostic(execution, DiagnosticCode::Syntax) << "SQLSEL: " << error << ".\n";
        return true;
    }
    std::vector<TableRef> tables{first};
    for (auto& stage : stages) tables.push_back(stage.table);
    for (auto& table : tables) {
        if (execution.is_relation(table.name)) {   // round C
            if (!(table.relation = execution.relation(table.name))) return true;
            continue;
        }
        table.area = execution.resolve(table.name);
        if (!table.area) {
            diagnostic(execution, DiagnosticCode::UnknownTable) << sql_message(MessageId::SqlselTableNotOpen, table.name);
            return true;
        }
    }
    for (std::size_t i = 0; i < tables.size(); ++i) {
        for (std::size_t j = i + 1; j < tables.size(); ++j) {
            if (up(tables[i].alias) == up(tables[j].alias)) {
                diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselEveryTableInAMultiJoinNeeds);
                return true;
            }
        }
    }
    for (std::size_t i = 0; i < stages.size(); ++i) stages[i].table = tables[i + 1];

    std::vector<TableRef> stored_tables;   // round C: derived tables hold no lock
    for (const auto& table : tables) if (!table.relation) stored_tables.push_back(table);
    MultiJoinReadTransaction transaction(stored_tables, execution.context.lock_owner);
    if (!transaction.ready) {
        diagnostic(execution, transaction.failure == xbase::locks::ReadLockFailure::Conflict ? DiagnosticCode::LockConflict : DiagnosticCode::AccessDenied) << sql_message(MessageId::SqlselMultiJoinReadTransactionRefused, transaction.error);
        return true;
    }
    const auto restore = execution.cli ? execution.cli->restore_cursors() : nullptr;
    const auto keep_current_area = execution.cli ? execution.cli->keep_current_area() : nullptr;
    diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselMultiJoinReadTransactionTableFence, transaction.fence);

    // SPEED ROUND 5: lean stages (see the note above JoinSource).
    std::string compact_select;
    for (const char c : select_list) {
        if (!std::isspace(static_cast<unsigned char>(c))) compact_select.push_back(c);
    }
    const bool count_star = up(compact_select) == "COUNT(*)";
    const bool select_all = trim(select_list) == "*";
    std::unordered_set<std::string> referenced;
    bool prune = false;
    {
        std::string text = select_list + " " + where_text + " " + order_token;
        for (const auto& st : stages) text += " " + st.on_text;
        prune = !select_all && statement_field_references(text, referenced);
    }
    std::vector<JoinSource> sources(tables.size());
    std::vector<std::vector<dottalk::TupleColumn>> source_columns(tables.size());
    std::vector<std::vector<dottalk::TupleColumn>> full_columns_of(tables.size());
    std::vector<std::vector<std::size_t>> keep_of(tables.size());
    for (std::size_t i = 0; i < tables.size(); ++i) {
        full_columns_of[i] = join_source_columns(tables[i]);
        for (std::size_t j = 0; j < full_columns_of[i].size(); ++j) {
            if (!prune || referenced.count(up(full_columns_of[i][j].field))) keep_of[i].push_back(j);
        }
        for (const std::size_t k : keep_of[i]) source_columns[i].push_back(full_columns_of[i][k]);
    }
    // SPEED ROUND 5: a table on the OPTIONAL side of a LEFT stage is never
    // filtered (dropping one of its rows can turn a match into an extension
    // row). Every other table is preserved: each output row that holds one
    // of its rows holds that row's real cells, so a term false there drops
    // every such output row anyway. Until this round any LEFT stage turned
    // pushdown off for the whole statement.
    std::vector<bool> optional_side(tables.size(), false);
    for (std::size_t i = 0; i < stages.size(); ++i)
        optional_side[i + 1] = stages[i].kind == JoinKind::Left || stages[i].kind == JoinKind::Full;
    // TPC-DS round 3: the left side of a RIGHT / FULL stage (only ever the
    // first source, one stage) is optional too.
    const bool right_or_full = !stages.empty() &&
        (stages[0].kind == JoinKind::Right || stages[0].kind == JoinKind::Full);
    if (right_or_full) optional_side[0] = true;
    std::unique_ptr<dottalk::expr::Expr> where_for_plan;   // also feeds the planned order
    std::vector<std::vector<PushFilter>> per_source(tables.size());
    if (!where_text.empty()) {
        auto pushed_where = dottalk::expr::compile_where(where_text);
        if (pushed_where) {   // a WHERE that does not compile is reported by the full-WHERE step below
            per_source = plan_where_pushdown(pushed_where.program.get(), source_columns);
            where_for_plan = std::move(pushed_where.program);
        }
    }
    // JOIN KEY READ (2026-12-13, TPC-E round 4): `x.col = o.col` where o is
    // read BEFORE x (FROM order) lets x be read by key (read_source_by_keys)
    // when every output row must hold an x row and an o row that satisfy it:
    // the equality is a top-level AND term of the WHERE, or of the ON of an
    // INNER stage when no stage is RIGHT or FULL; x is not on an optional
    // side (dropping one of its rows could turn a match into an extension
    // row). Then an x row whose column equals no value o holds can never be
    // in the output, so leaving it unread changes nothing; the full ON and
    // WHERE still decide every joined row, and the planned order sorts by row
    // ids, whose relative order the ascending key read keeps. Only stored
    // tables of 2,000 rows or more, with at most 1,000 distinct keys and at
    // most a quarter of the table's rows in keys.
    struct KeyLink { std::size_t x = 0, o = 0; std::size_t x_pos = 0, o_pos = 0; };
    std::vector<KeyLink> key_links;
    {
        std::vector<std::pair<std::string, std::string>> equalities;
        if (where_for_plan) collect_and_equalities(where_for_plan.get(), equalities);
        std::vector<std::unique_ptr<dottalk::expr::Expr>> on_probe;
        if (!right_or_full) {
            for (const auto& st : stages) {
                if (st.kind != JoinKind::Inner) continue;
                auto compiled = dottalk::expr::compile_where(st.on_text);
                if (!compiled) continue;
                collect_and_equalities(compiled.program.get(), equalities);
                on_probe.push_back(std::move(compiled.program));
            }
        }
        for (const auto& [a, b] : equalities) {
            const int oa = pushdown_owner(a, source_columns);
            const int ob = pushdown_owner(b, source_columns);
            if (oa < 0 || ob < 0 || oa == ob) continue;
            KeyLink link;
            link.x = static_cast<std::size_t>(std::max(oa, ob));
            link.o = static_cast<std::size_t>(std::min(oa, ob));
            const std::string& x_name = oa > ob ? a : b;
            const std::string& o_name = oa > ob ? b : a;
            const int xp = source_column_position(source_columns[link.x], x_name);
            const int op = source_column_position(source_columns[link.o], o_name);
            if (xp < 0 || op < 0 || optional_side[link.x] || tables[link.x].relation) continue;
            link.x_pos = static_cast<std::size_t>(xp);
            link.o_pos = static_cast<std::size_t>(op);
            key_links.push_back(link);
        }
    }
    std::vector<std::size_t> unfiltered(tables.size());
    for (std::size_t t = 0; t < tables.size(); ++t) {
        bool read = false;
        // The source's own pushed-down AND terms first (`t.t_ca_id = 4300...`):
        // the single-table WHERE seek over just those terms. Pushdown would
        // drop every row the seek leaves unread, and still runs on the rest.
        if (tables[t].area && !tables[t].relation && !optional_side[t] && !per_source[t].empty() &&
            tables[t].area->recCount64() >= 2000 && !table_has_staged_changes(tables[t].area)) {
            std::vector<const dottalk::expr::Expr*> own_terms;
            for (const auto& filter : per_source[t])
                if (filter.branches.size() == 1)
                    own_terms.insert(own_terms.end(), filter.branches[0].begin(), filter.branches[0].end());
            WhereSeek own;
            const std::uint64_t rows_total = static_cast<std::uint64_t>(tables[t].area->recCount64());
            if (!own_terms.empty() && plan_where_seek_terms(execution, tables[t], own_terms, own) &&
                own.recnos.size() <= rows_total / 2) {
                read_source_recnos(execution, tables[t], full_columns_of[t], keep_of[t], own.recnos, sources[t]);
                read = true;
                diagnostic(execution, DiagnosticCode::Information)
                    << sql_message(MessageId::SqlselJoinSourceReadByWhereSeekOf,
                tables[t].alias, own.describe, sources[t].rows.size(), rows_total);
            }
        }
        if (!read && !key_links.empty() && tables[t].area && !tables[t].relation &&
            tables[t].area->recCount64() >= 2000) {
            const KeyLink* best = nullptr;
            std::vector<std::string> best_keys;
            for (const auto& link : key_links) {
                if (link.x != t) continue;
                std::unordered_set<std::string> seen;
                std::vector<std::string> keys;
                bool too_many = false;
                for (const auto& row : sources[link.o].rows) {
                    if (dottalk::is_null_cell(row.cell_kind(link.o_pos))) continue;
                    if (seen.insert(row.values[link.o_pos]).second) {
                        keys.push_back(row.values[link.o_pos]);
                        if (keys.size() > 1000) { too_many = true; break; }
                    }
                }
                if (too_many) continue;
                if (!best || keys.size() < best_keys.size()) { best = &link; best_keys = std::move(keys); }
            }
            const std::uint64_t rows_total = static_cast<std::uint64_t>(tables[t].area->recCount64());
            if (best && best_keys.size() * 4 <= rows_total) {
                const auto field0 = field_index_ci(*tables[t].area, source_columns[t][best->x_pos].field);
                std::string tag;
                std::size_t table_rows = 0;
                if (field0 && read_source_by_keys(execution, tables[t], full_columns_of[t], keep_of[t], *field0,
                                                  best_keys, sources[t], tag, table_rows)) {
                    read = true;
                    diagnostic(execution, DiagnosticCode::Information)
                        << sql_message(MessageId::SqlselJoinSourceReadByKeyTagKey,
                tables[t].alias, tag, best_keys.size(), tables[best->o].alias, sources[t].rows.size(), table_rows);
                }
            }
        }
        if (!read && !materialize_lean_source(execution, tables[t], full_columns_of[t], keep_of[t], sources[t], error)) {
            diagnostic(execution, DiagnosticCode::Syntax) << "SQLSEL: " << error << ".\n";
            return true;
        }
        // WHERE pushdown (see the note above collect_and_conjuncts), right
        // after the source is read, so a later key read sees its result.
        unfiltered[t] = sources[t].rows.size();
        if (per_source[t].empty() || optional_side[t]) continue;
        dottalk::exprglue::TupleViewContext push_ctx;
        dottalk::TupleRow probe_row;
        probe_row.columns = sources[t].columns;
        const std::size_t before = sources[t].rows.size();
        std::vector<dottalk::TupleRow> kept;
        kept.reserve(before);
        for (auto& row : sources[t].rows) {
            probe_row.values.swap(row.values);
            probe_row.cell_kinds.swap(row.cell_kinds);
            probe_row.fragments.swap(row.fragments);
            bool keep = true;
            for (const auto& filter : per_source[t]) {
                if (!push_filter_keeps(filter, probe_row, push_ctx)) { keep = false; break; }
            }
            probe_row.values.swap(row.values);
            probe_row.cell_kinds.swap(row.cell_kinds);
            probe_row.fragments.swap(row.fragments);
            if (keep) kept.push_back(std::move(row));
        }
        sources[t].rows = std::move(kept);
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselWherePushdownOfRowSKeptBefore,
                tables[t].alias, sources[t].rows.size(), before, per_source[t].size());
    }

    // Compile every ON. A stage that does not compile is reported after the
    // stages before it ran, as the stage-by-stage loop did.
    std::vector<std::unique_ptr<dottalk::expr::Expr>> on_programs(stages.size());
    std::size_t compiled_stages = stages.size();
    std::string compile_error;
    for (std::size_t i = 0; i < stages.size(); ++i) {
        if (stages[i].kind == JoinKind::Cross) continue;
        auto compiled = dottalk::expr::compile_where(stages[i].on_text);
        if (!compiled) { compiled_stages = i; compile_error = compiled.error; break; }
        on_programs[i] = std::move(compiled.program);
    }
    std::vector<const JoinSource*> from_sources;
    for (const auto& s : sources) from_sources.push_back(&s);
    std::vector<LeanStage> from_stages(stages.size());
    for (std::size_t i = 0; i < stages.size(); ++i) {
        from_stages[i].kind = stages[i].kind;
        if (on_programs[i]) from_stages[i].predicates.push_back(on_programs[i].get());
    }
    if (compiled_stages < stages.size()) {
        std::vector<const JoinSource*> prefix(from_sources.begin(), from_sources.begin() + static_cast<std::ptrdiff_t>(compiled_stages + 1));
        std::vector<LeanStage> prefix_stages(from_stages.begin(), from_stages.begin() + static_cast<std::ptrdiff_t>(compiled_stages));
        const LeanRun partial = run_lean_stages(prefix, prefix_stages);
        for (const auto& line : partial.lines) diagnostic(execution, DiagnosticCode::Information) << line;
        if (!partial.ok) {
            diagnostic(execution, DiagnosticCode::Evaluation) << sql_message(MessageId::SqlselJoinStageOnEvaluationFailed, partial.error_stage, partial.error);
            return true;
        }
        diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselCouldNotCompileJoinStageOnPredicate,
                (compiled_stages + 1), stages[compiled_stages].on_text, compile_error);
        return true;
    }

    // Planned order for the leading INNER stages (3+ tables). Stages after
    // the first LEFT or CROSS stage keep FROM order behind the planned prefix.
    const std::size_t n = tables.size();
    std::size_t prefix_stages = 0;
    while (prefix_stages < stages.size() && stages[prefix_stages].kind == JoinKind::Inner) ++prefix_stages;
    const std::size_t prefix_tables = prefix_stages + 1;
    std::vector<std::uint32_t> tuples;   // FROM order, stride n
    bool planned_done = false;
    if (prefix_tables >= 3 && n <= 64) {
        struct Conj { const dottalk::expr::Expr* expr; std::uint64_t mask; bool equality; };
        std::vector<Conj> pool;
        bool plannable = true;
        const auto conj_of = [&](const dottalk::expr::Expr* term, std::size_t max_owner, bool from_where) -> int {
            // 1 pooled, 0 skipped (WHERE term the prefix cannot use), -1 abort planning
            std::vector<std::string> fields;
            if (!collect_predicate_fields(term, fields) || has_argless_call(term)) return from_where ? 0 : -1;
            if (from_where && fields.empty()) return 0;
            std::uint64_t mask = 0;
            for (const auto& f : fields) {
                const int owner = pushdown_owner(f, source_columns);
                if (owner < 0 || static_cast<std::size_t>(owner) > max_owner) return from_where ? 0 : -1;
                mask |= std::uint64_t{1} << owner;
            }
            if (from_where && (mask & (mask - 1)) == 0) return 0;   // one table: pushdown already applied it
            bool equality = false;
            if (const auto* c = dynamic_cast<const dottalk::expr::Cmp*>(term)) {
                equality = c->op == dottalk::expr::CmpOp::EQ &&
                           dynamic_cast<const dottalk::expr::FieldRef*>(c->lhs.get()) &&
                           dynamic_cast<const dottalk::expr::FieldRef*>(c->rhs.get()) &&
                           (mask & (mask - 1)) != 0;
            }
            pool.push_back({term, mask, equality});
            return 1;
        };
        for (std::size_t i = 0; i < prefix_stages && plannable; ++i) {
            std::vector<const dottalk::expr::Expr*> terms;
            collect_and_conjuncts(on_programs[i].get(), terms);
            for (const auto* term : terms) {
                if (conj_of(term, i + 1, false) < 0) { plannable = false; break; }
            }
        }
        // A top-level WHERE term over two or more PRESERVED prefix tables
        // (TPC-DS Q72: d1.d_week_seq = d2.d_week_seq) may also bound a planned
        // stage: like a pushed term, it only drops rows the full WHERE drops,
        // and the full WHERE still decides every row.
        std::size_t where_terms_pooled = 0;
        if (plannable && where_for_plan) {
            std::vector<const dottalk::expr::Expr*> terms;
            collect_and_conjuncts(where_for_plan.get(), terms);
            for (const auto* term : terms) where_terms_pooled += conj_of(term, prefix_tables - 1, true) > 0 ? 1 : 0;
        }
        // J-1: one equality side = (table, kept-column position).
        struct EqSide { std::size_t t = 0; std::size_t pos = 0; std::string name; };
        const auto eq_sides = [&](const dottalk::expr::Expr* term, EqSide& a, EqSide& b) -> bool {
            const auto* c = dynamic_cast<const dottalk::expr::Cmp*>(term);
            if (!c || c->op != dottalk::expr::CmpOp::EQ) return false;
            const auto* l = dynamic_cast<const dottalk::expr::FieldRef*>(c->lhs.get());
            const auto* r = dynamic_cast<const dottalk::expr::FieldRef*>(c->rhs.get());
            if (!l || !r) return false;
            const int ol = pushdown_owner(l->name, source_columns);
            const int orr = pushdown_owner(r->name, source_columns);
            if (ol < 0 || orr < 0 || ol == orr) return false;
            const int pl = source_column_position(source_columns[static_cast<std::size_t>(ol)], l->name);
            const int pr = source_column_position(source_columns[static_cast<std::size_t>(orr)], r->name);
            if (pl < 0 || pr < 0) return false;
            a = {static_cast<std::size_t>(ol), static_cast<std::size_t>(pl), l->name};
            b = {static_cast<std::size_t>(orr), static_cast<std::size_t>(pr), r->name};
            return true;
        };
        const bool by_estimate = join_order_by_estimate();
        std::vector<std::unique_ptr<dottalk::expr::Expr>> implied_terms;   // owned for the run
        if (plannable && by_estimate) {
            // Equal-key classes over the pooled equalities (union-find on
            // table/column). A class whose columns are not all one field
            // type implies nothing (text vs number equality is not transitive
            // across types).
            std::vector<EqSide> cols;
            std::vector<std::size_t> parent;
            const auto col_id = [&](const EqSide& side) {
                for (std::size_t i = 0; i < cols.size(); ++i)
                    if (cols[i].t == side.t && cols[i].pos == side.pos) return i;
                cols.push_back(side);
                parent.push_back(parent.size());
                return cols.size() - 1;
            };
            const std::function<std::size_t(std::size_t)> find = [&](std::size_t i) {
                while (parent[i] != i) i = parent[i] = parent[parent[i]];
                return i;
            };
            std::set<std::pair<std::size_t, std::size_t>> direct;
            for (const auto& c : pool) {
                EqSide a, b;
                if (!c.equality || !eq_sides(c.expr, a, b)) continue;
                const std::size_t ia = col_id(a), ib = col_id(b);
                parent[find(ia)] = find(ib);
                direct.insert({std::min(ia, ib), std::max(ia, ib)});
            }
            for (std::size_t i = 0; i < cols.size(); ++i) {
                for (std::size_t j = i + 1; j < cols.size(); ++j) {
                    if (find(i) != find(j) || cols[i].t == cols[j].t || direct.count({i, j})) continue;
                    bool one_type = true;
                    for (std::size_t k = 0; k < cols.size(); ++k)
                        if (find(k) == find(i) && source_columns[cols[k].t][cols[k].pos].ftype !=
                                                  source_columns[cols[i].t][cols[i].pos].ftype) one_type = false;
                    if (!one_type || source_columns[cols[i].t][cols[i].pos].ftype == ' ') continue;
                    implied_terms.push_back(std::make_unique<dottalk::expr::Cmp>(
                        std::make_unique<dottalk::expr::FieldRef>(cols[i].name), dottalk::expr::CmpOp::EQ,
                        std::make_unique<dottalk::expr::FieldRef>(cols[j].name)));
                    pool.push_back({implied_terms.back().get(),
                                    (std::uint64_t{1} << cols[i].t) | (std::uint64_t{1} << cols[j].t), true});
                    direct.insert({i, j});
                }
            }
        }
        if (plannable) {
            std::vector<std::size_t> order;
            std::uint64_t joined = 0;
            const auto smaller = [&](std::size_t a, std::size_t b) {
                return sources[a].rows.size() < sources[b].rows.size() ||
                       (sources[a].rows.size() == sources[b].rows.size() && a < b);
            };
            std::map<std::pair<std::size_t, std::size_t>, std::size_t> distinct_cache;
            const auto distinct_of = [&](std::size_t t, std::size_t pos) {
                const auto key = std::make_pair(t, pos);
                auto it = distinct_cache.find(key);
                if (it == distinct_cache.end()) it = distinct_cache.emplace(key, join_column_distinct(sources[t], pos)).first;
                return std::max<std::size_t>(it->second, 1);
            };
            std::optional<std::size_t> start;
            for (std::size_t t = 0; t < prefix_tables; ++t) {   // a table WHERE pushdown reduced is the selective start
                if (sources[t].rows.size() < unfiltered[t] && (!start || smaller(t, *start))) start = t;
            }
            if (!start) {
                start = 0;
                for (std::size_t t = 1; t < prefix_tables; ++t) if (smaller(t, *start)) start = t;
            }
            order.push_back(*start);
            joined |= std::uint64_t{1} << *start;
            while (order.size() < prefix_tables) {
                std::optional<std::size_t> linked, any;
                for (std::size_t t = 0; t < prefix_tables; ++t) {
                    const std::uint64_t bit = std::uint64_t{1} << t;
                    if (joined & bit) continue;
                    if (!any || smaller(t, *any)) any = t;
                    for (const auto& c : pool) {
                        if (c.equality && (c.mask & bit) && (c.mask & joined) && (c.mask & ~(joined | bit)) == 0) {
                            if (!linked || smaller(t, *linked)) linked = t;
                            break;
                        }
                    }
                }
                const std::size_t next = linked ? *linked : *any;
                order.push_back(next);
                joined |= std::uint64_t{1} << next;
            }
            if (by_estimate && prefix_tables <= 12) {
                // J-1: the left-deep order with the smallest sum of estimated
                // intermediate rows, by dynamic programming over table subsets
                // (Selinger et al. 1979). A stage also costs its new table's
                // rows times the bucket key parts it is filed under. A table
                // joins a subset it is tied to by an equality when one exists;
                // otherwise it is a cross step.
                // Edges: per pair of tables, the most selective single
                // equality between them, 1 / max(distinct keys). A subset's
                // rows = its tables' rows x the edges of its most selective
                // spanning tree (Kruskal). Multiplying every equality would
                // assume independent keys and badly underestimate a composite
                // key such as (partkey, suppkey).
                const std::size_t m = prefix_tables;
                struct Edge { std::size_t a, b; double sel; };
                std::vector<Edge> edges;
                for (const auto& c : pool) {
                    EqSide a, b;
                    if (!c.equality || !eq_sides(c.expr, a, b) || a.t >= m || b.t >= m) continue;
                    const double sel = 1.0 / static_cast<double>(std::max(distinct_of(a.t, a.pos), distinct_of(b.t, b.pos)));
                    bool merged = false;
                    for (auto& e : edges) {
                        if ((e.a == a.t && e.b == b.t) || (e.a == b.t && e.b == a.t)) { e.sel = std::min(e.sel, sel); merged = true; }
                    }
                    if (!merged) edges.push_back({a.t, b.t, sel});
                }
                std::sort(edges.begin(), edges.end(), [](const Edge& x, const Edge& y) {
                    return x.sel < y.sel || (x.sel == y.sel && (x.a < y.a || (x.a == y.a && x.b < y.b)));
                });
                const std::size_t full = (std::size_t{1} << m) - 1;
                std::vector<double> rows_of(full + 1, 0), cost_of(full + 1, -1);
                std::vector<int> last_of(full + 1, -1);
                for (std::size_t set = 1; set <= full; ++set) {
                    double r = 1;
                    for (std::size_t t = 0; t < m; ++t) if (set & (std::size_t{1} << t)) r *= static_cast<double>(sources[t].rows.size());
                    std::vector<std::size_t> comp(m);
                    for (std::size_t t = 0; t < m; ++t) comp[t] = t;
                    const std::function<std::size_t(std::size_t)> root = [&](std::size_t q) {
                        while (comp[q] != q) q = comp[q] = comp[comp[q]];
                        return q;
                    };
                    for (const auto& e : edges) {
                        if (!(set & (std::size_t{1} << e.a)) || !(set & (std::size_t{1} << e.b))) continue;
                        const std::size_t ra = root(e.a), rb = root(e.b);
                        if (ra == rb) continue;
                        comp[ra] = rb;
                        r *= e.sel;
                    }
                    rows_of[set] = r;
                }
                const auto tied = [&](std::size_t t, std::size_t rest) {
                    for (const auto& c : pool)
                        if (c.equality && (c.mask & (std::uint64_t{1} << t)) && (c.mask & rest) &&
                            (c.mask & ~(rest | (std::uint64_t{1} << t))) == 0) return true;
                    return false;
                };
                for (std::size_t t = 0; t < m; ++t) cost_of[std::size_t{1} << t] = rows_of[std::size_t{1} << t];
                for (std::size_t set = 1; set <= full; ++set) {
                    if ((set & (set - 1)) == 0) continue;
                    bool any_tied = false;
                    for (std::size_t t = 0; t < m && !any_tied; ++t)
                        if ((set & (std::size_t{1} << t)) && tied(t, set & ~(std::size_t{1} << t))) any_tied = true;
                    for (std::size_t t = 0; t < m; ++t) {
                        const std::size_t bit = std::size_t{1} << t;
                        if (!(set & bit)) continue;
                        const std::size_t rest = set & ~bit;
                        if (cost_of[rest] < 0 || (any_tied && !tied(t, rest))) continue;
                        // Each stage also files every row of its new table under
                        // one bucket key part per linking column of that table.
                        std::set<std::size_t> key_cols;
                        for (const auto& pc : pool) {
                            EqSide a, b;
                            if (!pc.equality || !(pc.mask & bit) || (pc.mask & ~(rest | bit)) != 0 || !eq_sides(pc.expr, a, b)) continue;
                            key_cols.insert(a.t == t ? a.pos : b.pos);
                        }
                        const double c = cost_of[rest] + rows_of[set] +
                            static_cast<double>(sources[t].rows.size()) * static_cast<double>(std::min<std::size_t>(key_cols.size(), 4));
                        if (cost_of[set] < 0 || c < cost_of[set] ||
                            (c == cost_of[set] && smaller(t, static_cast<std::size_t>(last_of[set])))) {
                            cost_of[set] = c;
                            last_of[set] = static_cast<int>(t);
                        }
                    }
                }
                order.clear();
                for (std::size_t set = full; set; ) {
                    const std::size_t t = (set & (set - 1)) == 0 ? static_cast<std::size_t>(std::countr_zero(set))
                                                                 : static_cast<std::size_t>(last_of[set]);
                    order.push_back(t);
                    set &= ~(std::size_t{1} << t);
                }
                std::reverse(order.begin(), order.end());
                joined = full;
            }
            bool identity = true;
            for (std::size_t k = 0; k < prefix_tables; ++k) identity = identity && order[k] == k;
            if (!identity || where_terms_pooled > 0 || !implied_terms.empty()) {
                for (std::size_t t = prefix_tables; t < n; ++t) order.push_back(t);
                std::vector<const JoinSource*> planned_sources;
                for (const std::size_t t : order) planned_sources.push_back(&sources[t]);
                std::vector<LeanStage> planned_stages(n - 1);
                std::vector<bool> used(pool.size(), false);
                std::uint64_t have = std::uint64_t{1} << order[0];
                for (std::size_t k = 1; k < prefix_tables; ++k) {
                    have |= std::uint64_t{1} << order[k];
                    planned_stages[k - 1].kind = JoinKind::Inner;
                    for (std::size_t c = 0; c < pool.size(); ++c) {
                        if (used[c] || (pool[c].mask & ~have) != 0) continue;
                        used[c] = true;
                        planned_stages[k - 1].predicates.push_back(pool[c].expr);
                    }
                }
                for (std::size_t k = prefix_tables; k < n; ++k) planned_stages[k - 1] = from_stages[k - 1];
                LeanRun run = run_lean_stages(planned_sources, planned_stages);
                if (run.ok) {
                    if (!identity) {
                        std::ostringstream planned, original;
                        for (std::size_t k = 0; k < n; ++k) {
                            planned << (k ? ", " : "") << tables[order[k]].alias;
                            original << (k ? ", " : "") << tables[k].alias;
                        }
                        diagnostic(execution, DiagnosticCode::Information)
                            << sql_message(MessageId::SqlselJoinOrderPlannedBy,
                                           sql_message(by_estimate ? MessageId::SqlselEstimatedStageSize : MessageId::SqlselFilteredSize),
                                           planned.str(), original.str());
                    }
                    if (!implied_terms.empty()) {
                        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselEqualKeyTermSImpliedByThe, implied_terms.size());
                    }
                    if (where_terms_pooled > 0) {
                        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselWhereTermSOverTwoOrMore, where_terms_pooled);
                    }
                    for (const auto& line : run.lines) diagnostic(execution, DiagnosticCode::Information) << line;
                    const std::size_t count = run.tuples.size() / n;
                    std::vector<std::uint32_t> from_order(run.tuples.size());
                    for (std::size_t r = 0; r < count; ++r)
                        for (std::size_t k = 0; k < n; ++k) from_order[r * n + order[k]] = run.tuples[r * n + k];
                    std::vector<std::uint32_t> perm(count);
                    for (std::size_t r = 0; r < count; ++r) perm[r] = static_cast<std::uint32_t>(r);
                    std::sort(perm.begin(), perm.end(), [&](std::uint32_t a, std::uint32_t b) {
                        return std::lexicographical_compare(from_order.begin() + a * n, from_order.begin() + (a + 1) * n,
                                                            from_order.begin() + b * n, from_order.begin() + (b + 1) * n);
                    });
                    tuples.reserve(from_order.size());
                    for (const std::uint32_t r : perm)
                        tuples.insert(tuples.end(), from_order.begin() + r * n, from_order.begin() + (r + 1) * n);
                    planned_done = true;
                }
            }
        }
    }
    if (!planned_done) {
        LeanRun run = run_lean_stages(from_sources, from_stages);
        for (const auto& line : run.lines) diagnostic(execution, DiagnosticCode::Information) << line;
        if (!run.ok) {
            diagnostic(execution, DiagnosticCode::Evaluation) << sql_message(MessageId::SqlselJoinStageOnEvaluationFailed, run.error_stage, run.error);
            return true;
        }
        tuples = std::move(run.tuples);
    }

    // The full WHERE, over a scratch row in FROM order; only rows it keeps are built.
    dottalk::TupleRow layout = lean_layout(from_sources, n);
    std::vector<std::size_t> offsets(n, 0);
    for (std::size_t k = 1; k < n; ++k) offsets[k] = offsets[k - 1] + sources[k - 1].columns.size();
    std::size_t tuple_count = tuples.size() / n;
    if (!where_text.empty()) {
        auto compiled = dottalk::expr::compile_where(where_text);
        if (!compiled) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselCouldNotCompileTheWherePredicate, where_text, compiled.error);
            return true;
        }
        dottalk::exprglue::TupleViewContext where_view_ctx;
        std::vector<std::uint32_t> kept;
        for (std::size_t r = 0; r < tuple_count; ++r) {
            const std::uint32_t* ids = &tuples[r * n];
            for (std::size_t k = 0; k < n; ++k) lean_fill(layout, offsets[k], sources[k], ids[k]);
            lean_front_fragment(layout, sources[0], ids[0]);
            const PredicateVerdict verdict = evaluate_tuple_predicate(compiled.program.get(), layout, where_view_ctx);
            if (verdict.state == PredicateState::Error) {
                diagnostic(execution, DiagnosticCode::Evaluation) << sql_message(MessageId::SqlselPredicateEvaluationFailed, verdict.error);
                return true;
            }
            if (verdict.state == PredicateState::True) kept.insert(kept.end(), ids, ids + n);
        }
        tuples = std::move(kept);
        tuple_count = tuples.size() / n;
    }

    QueryResult full;
    full.ok = true;
    full.columns = layout.columns;
    if (!count_star) {
        full.rows.reserve(tuple_count);
        for (std::size_t r = 0; r < tuple_count; ++r) {
            const std::uint32_t* ids = &tuples[r * n];
            dottalk::TupleRow row;
            if (select_all) row.columns = layout.columns;
            row.values.reserve(layout.columns.size());
            row.cell_kinds.reserve(layout.columns.size());
            for (std::size_t k = 0; k < n; ++k) {
                const JoinSource& source = sources[k];
                if (ids[k] == kAbsentRow) {
                    row.values.insert(row.values.end(), source.columns.size(), std::string{});
                    row.cell_kinds.insert(row.cell_kinds.end(), source.columns.size(), dottalk::TupleCellKind::ProducedAbsent);
                    continue;
                }
                const auto& src = source.rows[ids[k]];
                row.values.insert(row.values.end(), src.values.begin(), src.values.end());
                for (std::size_t c = 0; c < source.columns.size(); ++c) row.cell_kinds.push_back(src.cell_kind(c));
                row.fragments.insert(row.fragments.end(), src.fragments.begin(), src.fragments.end());
            }
            full.rows.push_back(std::move(row));
        }
    }

    QueryResult result;
    if (count_star) {
        result.ok = true;
        result.columns.push_back({"COUNT(*)", -1, "COUNT(*)", 'N'});
        dottalk::TupleRow row;
        row.columns = result.columns;
        row.values.push_back(std::to_string(tuple_count));
        row.cell_kinds.push_back(dottalk::TupleCellKind::Present);
        result.rows.push_back(std::move(row));
    } else if (!project_multi_join_columns(select_list, full, result, error)) {
        diagnostic(execution, DiagnosticCode::UnknownColumn) << "SQLSEL: " << error << ".\n";
        return true;
    }

    if (!order_token.empty()) {
        std::size_t position = 0;
        if (!resolve_multi_result_column(result, order_token, position, error)) {
            diagnostic(execution, DiagnosticCode::UnknownColumn) << "SQLSEL: ORDER BY " << error << ".\n";
            return true;
        }
        std::stable_sort(result.rows.begin(), result.rows.end(), [&](const auto& left,
                                                                     const auto& right) {
            return sql_order_before(left.values[position], left.cell_kind(position),
                                    right.values[position], right.cell_kind(position),
                                    order_desc, order_nulls);
        });
    }
    const std::size_t before_limit = result.rows.size();
    if (limit_n >= 0 && result.rows.size() > static_cast<std::size_t>(limit_n)) {
        result.rows.resize(static_cast<std::size_t>(limit_n));
    }
    if (result_out) *result_out = std::move(result);
    else emit_query_result(execution, result);
    if (limit_n >= 0 && before_limit > static_cast<std::size_t>(limit_n)) {
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselLimitReachedMoreRowSAvailable,
                (before_limit - static_cast<std::size_t>(limit_n)));
    }
    return true;
}

// P4.1-P4.4 are deliberately independent of REL/SET RELATION
// (R17/R21/R27). Outer joins change row production, not source resolution,
// locking, ON equality, cursor restoration, or index selection. CROSS JOIN
// deliberately has no ON clause and always uses the correctness-first scan.
// The correctness-first nested loop remains the fallback. When the inner ON
// field is the active tag of an attached CDX/LMDB index, P4.2 probes that tag
// and still re-verifies every landed row against the ON comparison.
// "CDX/LMDB" is ONE backend: the CDX container whose tags live in an LMDB
// environment (xindex::CdxBackend), which is what isCdx() tests and what
// BUILDLMDB builds (OI-064, read 2026-12-15 PT: the TPC-H-derived Q12 at
// SF 0.1 probed lineitem's L_ORDERKEY tag this way). A CNX or another
// single-order container probes by the field's text, not lmdb_key bytes, so
// it takes the scan with hash buckets.
// Bucket keys for the two-table scan (see the note in execute_join). A value
// is filed under its trimmed text and, when value_equal() would read it as a
// number, under that number too; value_equal() is true only when both sides
// are numbers that compare equal or the trimmed texts are equal under the SET
// CASE rule (sql_text_key), so the matching row is always in at least one
// shared bucket.
void join_scan_keys(const std::string& raw, std::string& text_key, std::optional<std::string>& number_key) {
    const std::string t = trim(raw);
    text_key = "S:" + sql_text_key(t);   // value_equal's text rule (SET CASE)
    number_key.reset();
    if (!t.empty() && is_numeric_literal(t)) {
        try {
            double v = std::stod(t);
            if (v == 0.0) v = 0.0;
            if (!std::isnan(v)) {
                char buf[64];
                std::snprintf(buf, sizeof buf, "N:%.17g", v);
                number_key = buf;
            }
        } catch (...) {}
    }
}

bool execute_join(QueryExecution& execution, const std::string& select_list,
                  const std::string& from_clause,
                  const std::string& where_text,
                  const std::string& order_token,
                  bool order_desc,
                  NullsOrder order_nulls,
                  long long limit_n,
                  QueryResult* result_out) {
    if (result_out) *result_out = QueryResult{};
    const std::size_t join_pos = find_kw(from_clause, "JOIN");
    if (join_pos == std::string::npos) return false;
    if (find_kw(from_clause, "JOIN", join_pos + 4) != std::string::npos) {
        return execute_multi_join(execution, select_list, from_clause, where_text,
                                  order_token, order_desc, order_nulls, limit_n, result_out);
    }

    std::string left_text = trim(from_clause.substr(0, join_pos));
    JoinKind join_kind = JoinKind::Inner;
    bool saw_join_modifier = false;
    for (const auto& modifier : std::array<std::pair<const char*, JoinKind>, 5>{{
             {"INNER", JoinKind::Inner},
             {"LEFT", JoinKind::Left},
             {"RIGHT", JoinKind::Right},
             {"FULL", JoinKind::Full},
             {"CROSS", JoinKind::Cross},
         }}) {
        const std::size_t modifier_pos = find_kw(left_text, modifier.first);
        if (modifier_pos == std::string::npos) continue;
        if (saw_join_modifier) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselChooseOneJoinType);
            return true;
        }
        if (up(trim(left_text.substr(modifier_pos))) != modifier.first) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselExpectedJoin, modifier.first);
            return true;
        }
        saw_join_modifier = true;
        join_kind = modifier.second;
        left_text = trim(left_text.substr(0, modifier_pos));
    }
    const std::string join_name = join_kind_name(join_kind);

    const std::string after_join = trim(from_clause.substr(join_pos + 4));
    const std::size_t on_pos = find_kw(after_join, "ON");
    if (join_kind == JoinKind::Cross && on_pos != std::string::npos) {
        diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselCrossJoinDoesNotAcceptAnOn);
        return true;
    }
    if (join_kind != JoinKind::Cross && on_pos == std::string::npos) {
        diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselJoinRequiresOnLeftColumnRightColumn, join_name);
        return true;
    }
    const std::string right_text = join_kind == JoinKind::Cross
        ? after_join
        : trim(after_join.substr(0, on_pos));
    const std::string on_text = join_kind == JoinKind::Cross
        ? std::string{}
        : unwrap_parens(after_join.substr(on_pos + 2));

    TableRef left, right;
    std::string error;
    if (!parse_table_ref(left_text, left, error) || !parse_table_ref(right_text, right, error)) {
        diagnostic(execution, DiagnosticCode::Syntax) << "SQLSEL: " << error << ".\n";
        return true;
    }
    if (up(left.alias) == up(right.alias)) {
        diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselJoinedTableAliasesMustBeDistinct);
        return true;
    }
    // Round C: a derived table or WITH name on either side joins through the
    // multi-join executor, which reads every source as rows.
    if (execution.is_relation(left.name) || execution.is_relation(right.name)) {
        return execute_multi_join(execution, select_list, from_clause, where_text,
                                  order_token, order_desc, order_nulls, limit_n,
                                  result_out, 1);
    }
    left.area = execution.resolve(left.name);
    right.area = execution.resolve(right.name);
    if (!left.area || !right.area) {
        const std::string missing = !left.area ? left.name : right.name;
        diagnostic(execution, DiagnosticCode::UnknownTable) << sql_message(MessageId::SqlselTableNotOpen, missing);
        diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselOpenBothJoinedTablesFirstSqlselReads);
        return true;
    }
    // WM-5 (AIF-177, D3). This two-table executor reads each table straight
    // from its file. When either table holds rows staged by the current
    // transaction, the join runs through the multi-join executor instead,
    // which materializes each side with those rows folded in. RIGHT and FULL
    // exist only here, so over staged rows they are refused rather than
    // answered from the committed file.
    if (table_has_staged_changes(left.area) || table_has_staged_changes(right.area)) {
        if (join_kind == JoinKind::Right || join_kind == JoinKind::Full) {
            diagnostic(execution, DiagnosticCode::Unsupported) << sql_message(MessageId::SqlselJoinOverATableWithRowsStaged, join_name);
            return true;
        }
        return execute_multi_join(execution, select_list, from_clause, where_text,
                                  order_token, order_desc, order_nulls, limit_n,
                                  result_out, 1);
    }
    std::unique_ptr<dottalk::expr::Expr> where_program;
    if (!where_text.empty()) {
        // Qualified names and function calls are already part of the repaired
        // AST grammar. The legacy SQL normalizer predates both and erases '.'.
        auto compiled = dottalk::expr::compile_where(where_text);
        if (!compiled) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselCouldNotCompileTheWherePredicate, where_text, compiled.error);
            return true;
        }
        where_program = std::move(compiled.program);
    }

    ResolvedColumn on_left, on_right;
    bool simple_equi_on = false;
    bool bucket_on = false;   // ON has an equality conjunct to bucket on
    std::unique_ptr<dottalk::expr::Expr> on_program;
    if (join_kind != JoinKind::Cross) {
        const std::size_t eq = on_text.find('=');
        if (eq != std::string::npos && on_text.find('=', eq + 1) == std::string::npos &&
            is_bare_column(trim(on_text.substr(0, eq))) &&
            is_bare_column(trim(on_text.substr(eq + 1)))) {
            if (!resolve_join_column(trim(on_text.substr(0, eq)), left, right, true,
                                     on_left, error) ||
                !resolve_join_column(trim(on_text.substr(eq + 1)), left, right, true,
                                     on_right, error)) {
                diagnostic(execution, DiagnosticCode::UnknownColumn) << "SQLSEL: " << error << ".\n";
                return true;
            }
            if (on_left.side == on_right.side) {
                diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselJoinOnMustCompareOneColumnFrom);
                return true;
            }
            if (on_left.side == 1) std::swap(on_left, on_right);
            simple_equi_on = true;
        } else {
            auto compiled = dottalk::expr::compile_where(on_text);
            if (!compiled) {
                diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselCouldNotCompileJoinOnPredicate, on_text, compiled.error);
                return true;
            }
            on_program = std::move(compiled.program);
            // Round C (2026-12-11, TPC-H Q13): an ON that is `a = b AND <more>`
            // buckets the inner rows on a = b (a SUPERSET of the matches); the
            // whole ON still decides every candidate. An ON with a top-level OR
            // offers every row, as before.
            if (sqlsel::split_top_level_bool(on_text, "OR").size() == 1) {
                for (const std::string& raw_part : sqlsel::split_top_level_bool(on_text, "AND")) {
                    const std::string part = trim(raw_part);
                    const std::size_t peq = part.find('=');
                    if (peq == std::string::npos || part.find('=', peq + 1) != std::string::npos) continue;
                    const std::string lhs = trim(part.substr(0, peq));
                    const std::string rhs = trim(part.substr(peq + 1));
                    if (!is_bare_column(lhs) || !is_bare_column(rhs)) continue;
                    ResolvedColumn a, b;
                    std::string ignored;
                    // An unqualified name that only one table has is that
                    // table's (TPC-DS gaps round 2, Q05: `ON wr_item_sk =
                    // ws_item_sk AND ...` scanned 4.9 million pairs in 30 s).
                    if (!resolve_join_column(lhs, left, right, false, a, ignored) ||
                        !resolve_join_column(rhs, left, right, false, b, ignored) || a.side == b.side) continue;
                    if (a.side == 1) std::swap(a, b);
                    on_left = a;
                    on_right = b;
                    bucket_on = true;
                    break;
                }
            }
        }
    }

    std::vector<ResolvedColumn> projection;
    std::string count_norm;
    for (const char c : select_list) {
        if (!std::isspace(static_cast<unsigned char>(c))) count_norm.push_back(c);
    }
    const bool count_star = up(count_norm) == "COUNT(*)";
    if (!count_star) {
        if (trim(select_list) == "*") {
            for (std::size_t i = 0; i < left.area->fields().size(); ++i) {
                const auto& fd = left.area->fields()[i];
                projection.push_back({0, i, left.alias + "." + fd.name, fd.type});
            }
            for (std::size_t i = 0; i < right.area->fields().size(); ++i) {
                const auto& fd = right.area->fields()[i];
                projection.push_back({1, i, right.alias + "." + fd.name, fd.type});
            }
        } else {
            for (const auto& token : split_csv(select_list)) {
                ResolvedColumn col;
                if (!resolve_join_column(token, left, right, false, col, error)) {
                    diagnostic(execution, DiagnosticCode::UnknownColumn) << "SQLSEL: " << error << ".\n";
                    return true;
                }
                projection.push_back(std::move(col));
            }
        }
    }

    std::optional<ResolvedColumn> order_col;
    if (!order_token.empty()) {
        if (count_star) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselOrderByDoesNotApplyToCount);
            return true;
        }
        ResolvedColumn col;
        if (!resolve_join_column(order_token, left, right, false, col, error)) {
            diagnostic(execution, DiagnosticCode::UnknownColumn) << "SQLSEL: " << error << ".\n";
            return true;
        }
        order_col = std::move(col);
    }

    // AIF-169 P3a: `*_nulls` carry each side's STORED null bits (from
    // read_area_row); a Present side's cell becomes Null where its bit is set.
    const auto make_joined_row = [&](const std::vector<std::string>& left_values,
                                     const std::vector<std::string>& right_values,
                                     std::uint64_t left_recno,
                                     std::uint64_t right_recno,
                                     dottalk::TupleCellKind left_kind,
                                     dottalk::TupleCellKind right_kind,
                                     const std::vector<bool>& left_nulls,
                                     const std::vector<bool>& right_nulls) {
        const auto side_kind = [](dottalk::TupleCellKind side,
                                  const std::vector<bool>& nulls, std::size_t i) {
            if (side == dottalk::TupleCellKind::Present && i < nulls.size() && nulls[i]) {
                return dottalk::TupleCellKind::Null;
            }
            return side;
        };
        dottalk::TupleRow tuple;
        tuple.columns.reserve(left.area->fields().size() + right.area->fields().size());
        tuple.values.reserve(left.area->fields().size() + right.area->fields().size());
        tuple.cell_kinds.reserve(left.area->fields().size() + right.area->fields().size());
        for (std::size_t i = 0; i < left.area->fields().size(); ++i) {
            const auto& fd = left.area->fields()[i];
            tuple.columns.push_back({left.alias + "." + fd.name,
                                     -1, fd.name, fd.type,
                                     static_cast<int>(fd.length), static_cast<int>(fd.decimals),
                                     left.area->fieldIsNullable(static_cast<int>(i) + 1)});
            const auto kind = side_kind(left_kind, left_nulls, i);
            tuple.values.push_back(kind == dottalk::TupleCellKind::Present
                                       ? left_values[i]
                                       : std::string{});
            tuple.cell_kinds.push_back(kind);
        }
        for (std::size_t i = 0; i < right.area->fields().size(); ++i) {
            const auto& fd = right.area->fields()[i];
            tuple.columns.push_back({right.alias + "." + fd.name,
                                     -1, fd.name, fd.type,
                                     static_cast<int>(fd.length), static_cast<int>(fd.decimals),
                                     right.area->fieldIsNullable(static_cast<int>(i) + 1)});
            const auto kind = side_kind(right_kind, right_nulls, i);
            tuple.values.push_back(kind == dottalk::TupleCellKind::Present
                                       ? right_values[i]
                                       : std::string{});
            tuple.cell_kinds.push_back(kind);
        }
        tuple.fragments.push_back({-1, left_recno, dottalk::TupleSourceKind::DBF,
                                   false, "SQLSEL:" + left.alias});
        tuple.fragments.push_back({-1, right_recno, dottalk::TupleSourceKind::DBF,
                                   false, "SQLSEL:" + right.alias});
        return tuple;
    };
    std::vector<dottalk::TupleRow> rows;
    std::size_t left_extended_rows = 0;
    std::size_t right_extended_rows = 0;
    JoinReadTransaction read_transaction{*left.area, *right.area, execution.context.lock_owner};
    if (!read_transaction.ready) {
        diagnostic(execution, read_transaction.failure == xbase::locks::ReadLockFailure::Conflict ? DiagnosticCode::LockConflict : DiagnosticCode::AccessDenied) << sql_message(MessageId::SqlselJoinReadTransactionRefused, join_name, read_transaction.error);
        return true;
    }
    const auto restore = execution.cli ? execution.cli->restore_cursors() : nullptr;
    const auto keep_current_area = execution.cli ? execution.cli->keep_current_area() : nullptr;

    diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselJoinReadTransactionTableFence,
                join_name, read_transaction.first_name, read_transaction.second_name);

    const std::uint64_t left_count = static_cast<std::uint64_t>(left.area->recCount64());
    const std::uint64_t right_count = static_cast<std::uint64_t>(right.area->recCount64());
    std::vector<bool> right_matched(static_cast<std::size_t>(right_count) + 1, false);
#if DOTTALK_HAS_XINDEX
    xindex::IndexManager* inner_index = (execution.cli ? xindex::manager_if_attached(*right.area) : nullptr);
    bool index_candidate = join_kind != JoinKind::Cross && simple_equi_on &&
                                 inner_index != nullptr &&
                                 inner_index->isCdx() &&
                                 inner_index->activeTagMatchesField(
                                     static_cast<int>(on_right.field_index) + 1);
#else
    // Index mode NONE links no xindex, so the inner side is always scanned.
    // Before this guard the core presets (core-vcpkg, windows-core) failed to
    // LINK on these calls, which is why CI on main was red (2026-11-26).
    bool index_candidate = false;   // not const: the re-profile guard below assigns it
#endif
    std::size_t index_probes = 0;
    std::size_t index_candidates = 0;
    std::size_t scan_probes = 0;
    struct CachedRightRow {
        std::uint64_t ri = 0;
        std::vector<std::string> rv;
        std::vector<bool> rnull;
    };
    std::vector<CachedRightRow> right_cache;
    std::unordered_map<std::string, std::vector<std::size_t>> right_buckets;
    bool right_cache_ready = false;
    bool right_bucketed = false;
    std::size_t hashed_candidates = 0;
    std::string join_evaluation_error;
    // PERF-1a: hoisted out of the candidate loops; the joined-candidate
    // layout is constant for the whole statement.
    dottalk::exprglue::TupleViewContext on_view_ctx;
    // READ-PATH: one raw read per row, block reads for the scans (see
    // SourceRowReader). The focus scopes stay where they were.
    SourceRowReader left_reader(execution, *left.area);
    SourceRowReader right_reader(execution, *right.area);

    // SPEED ROUND 4 (2026-12-10, owner go): WHERE pushdown on the OUTER side
    // of an INNER or CROSS two-table join, before the inner side is probed or
    // scanned for it. Same plan and guarantee as the multi-join path
    // (plan_where_pushdown): a pushed filter drops only rows the full WHERE
    // would drop, and the full WHERE below still decides every joined row.
    // Outer joins are untouched (a dropped left row would lose its extension
    // row's count). The access-path line keeps its own counts: probes are
    // the probes actually made.
    std::vector<PushFilter> left_filters;
    std::vector<PushFilter> right_filters;
    dottalk::TupleRow right_probe_row;
    dottalk::exprglue::TupleViewContext right_push_ctx;
    std::size_t right_push_read = 0;
    dottalk::TupleRow left_probe_row;
    dottalk::exprglue::TupleViewContext left_push_ctx;
    std::size_t left_push_read = 0;
    std::size_t left_push_kept = 0;
    if (where_program && (join_kind == JoinKind::Inner || join_kind == JoinKind::Cross)) {
        std::vector<std::vector<dottalk::TupleColumn>> side_columns(2);
        for (std::size_t i = 0; i < left.area->fields().size(); ++i) {
            const auto& fd = left.area->fields()[i];
            side_columns[0].push_back({left.alias + "." + fd.name, -1, fd.name, fd.type,
                                       static_cast<int>(fd.length), static_cast<int>(fd.decimals),
                                       left.area->fieldIsNullable(static_cast<int>(i) + 1)});
            side_columns[0].back().source = dottalk::intern_column_source(left.area->filename(), fd.name);   // U5b
        }
        for (std::size_t i = 0; i < right.area->fields().size(); ++i) {
            const auto& fd = right.area->fields()[i];
            side_columns[1].push_back({right.alias + "." + fd.name, -1, fd.name, fd.type,
                                       static_cast<int>(fd.length), static_cast<int>(fd.decimals),
                                       right.area->fieldIsNullable(static_cast<int>(i) + 1)});
            side_columns[1].back().source = dottalk::intern_column_source(right.area->filename(), fd.name);   // U5b
        }
        auto per_side = plan_where_pushdown(where_program.get(), side_columns);
        left_filters = std::move(per_side[0]);
        left_probe_row.columns = side_columns[0];
        // SPEED ROUND 5: the INNER side's own terms filter the rows read once
        // for the scan (TPC-H Q12: every WHERE term is on lineitem, so all
        // 60,175 rows were offered to every matching order). Same guarantee:
        // a pushed filter drops only rows the full WHERE would drop. Index
        // probes are not filtered; the full WHERE decides those rows as before.
        right_filters = std::move(per_side[1]);
        right_probe_row.columns = side_columns[1];
    }
    // Re-profile round (2026-12-11): when the WHERE filters the inner side and
    // the outer side has more rows than the inner, one filtered read of the
    // inner side, bucketed on the ON key, beats a seek per outer row (TPC-H
    // Q17: 60,175 probes of part, whose WHERE keeps a handful of rows).
    // Comparison-readiness round 3 (2026-12-15 PT): also when the outer side
    // has no pushed filter of its own and is at least an eighth of the inner
    // side's size. Every outer row then probes, so the probes touch about the
    // whole inner table anyway, one random read per row (TPC-H Q12: 150,000
    // orders probed all 600,572 lineitem rows of SF 0.1 to keep 3,155); one
    // filtered sequential read, bucketed on the ON key, reads it once.
    // Below 2,000 inner rows (the WHERE-seek floor of the multi-join path)
    // either plan is instant, and the join specs pin the probe plan there.
    if (index_candidate && !right_filters.empty() &&
        (left_count > right_count ||
         (left_filters.empty() && right_count >= 2000 && left_count * 8 >= right_count)))
        index_candidate = false;

    const bool where_inline = where_program &&
                              (join_kind == JoinKind::Inner || join_kind == JoinKind::Cross);
    dottalk::exprglue::TupleViewContext where_inline_ctx;
    std::string where_inline_error;
    // Round 3: the inner side's pushed filters also drop index-probe
    // candidates before a joined row is built (they dropped only scanned rows).
    const auto right_side_keeps = [&](const std::vector<std::string>& rv,
                                      const std::vector<bool>& rnull) {
        if (right_filters.empty()) return true;
        right_probe_row.values = rv;
        right_probe_row.cell_kinds.assign(rv.size(), dottalk::TupleCellKind::Present);
        for (std::size_t i = 0; i < rnull.size() && i < rv.size(); ++i) {
            if (rnull[i]) {
                right_probe_row.cell_kinds[i] = dottalk::TupleCellKind::Null;
                right_probe_row.values[i].clear();
            }
        }
        for (const auto& filter : right_filters) {
            if (!push_filter_keeps(filter, right_probe_row, right_push_ctx)) return false;
        }
        return true;
    };

    for (std::uint64_t li = 1; li <= left_count; ++li) {
        if (sqlsel::interrupt::should_stop()) break;   // DQ-0051 check point
        std::vector<std::string> lv;
        std::vector<bool> lnull;
        {
        const auto focus = execution.cli ? execution.cli->focus_area(*left.area) : nullptr;
            if (!left_reader.read_sequential(li, lv, &lnull) || left.area->isDeleted()) continue;
        }
        if (!left_filters.empty()) {
            ++left_push_read;
            left_probe_row.values = lv;
            left_probe_row.cell_kinds.assign(lv.size(), dottalk::TupleCellKind::Present);
            for (std::size_t i = 0; i < lnull.size() && i < lv.size(); ++i) {
                if (lnull[i]) {
                    left_probe_row.cell_kinds[i] = dottalk::TupleCellKind::Null;
                    left_probe_row.values[i].clear();
                }
            }
            bool keep = true;
            for (const auto& filter : left_filters) {
                if (!push_filter_keeps(filter, left_probe_row, left_push_ctx)) { keep = false; break; }
            }
            if (!keep) continue;
            ++left_push_kept;
        }

        bool matched_outer = false;
        // Two table fields: only a B field's text is printed from a double.
        const bool equi_approximate = simple_equi_on &&
            (std::toupper(static_cast<unsigned char>(left.area->fields()[on_left.field_index].type)) == 'B' ||
             std::toupper(static_cast<unsigned char>(right.area->fields()[on_right.field_index].type)) == 'B');
        const auto append_match = [&](std::vector<std::string> rv,
                                      std::vector<bool> rnull,
                                      std::uint64_t ri,
                                      bool mark_right) {
            dottalk::TupleRow candidate = make_joined_row(
                lv, rv, li, ri, dottalk::TupleCellKind::Present,
                dottalk::TupleCellKind::Present, lnull, rnull);
            bool matches = join_kind == JoinKind::Cross;
            if (simple_equi_on) {
                // NULL = anything is UNKNOWN, never a match (AIF-169 P3a).
                const bool key_null = lnull[on_left.field_index] || rnull[on_right.field_index];
                matches = !key_null &&
                          value_equal(lv[on_left.field_index], rv[on_right.field_index], equi_approximate);
            } else if (on_program) {
                const PredicateVerdict verdict = evaluate_tuple_predicate(on_program.get(), candidate, on_view_ctx);
                if (verdict.state == PredicateState::Error) {
                    join_evaluation_error = verdict.error;
                    return;
                }
                matches = verdict.state == PredicateState::True;
            }
            if (matches) {
                matched_outer = true;
                if (mark_right &&
                    (join_kind == JoinKind::Right || join_kind == JoinKind::Full)) {
                    right_matched[static_cast<std::size_t>(ri)] = true;
                }
                if (where_inline) {
                    // Round 3 (2026-12-15 PT): an INNER or CROSS joined row the
                    // WHERE rejects is dropped here, not kept until every pair
                    // is built (TPC-H Q12 at SF1 held ~6 million joined rows,
                    // 21 GB, to keep about 30,000). Same rows, same order: the
                    // WHERE below ran over exactly these rows in this order.
                    const PredicateVerdict verdict =
                        evaluate_tuple_predicate(where_program.get(), candidate, where_inline_ctx);
                    if (verdict.state == PredicateState::Error) {
                        where_inline_error = verdict.error;
                        return;
                    }
                    if (verdict.state != PredicateState::True) return;
                }
                rows.push_back(std::move(candidate));
            }
        };

        const auto append_unmatched = [&]() {
            if ((join_kind == JoinKind::Left || join_kind == JoinKind::Full) &&
                !matched_outer) {
                rows.push_back(make_joined_row(lv, {}, li, 0,
                                               dottalk::TupleCellKind::Present,
                                               dottalk::TupleCellKind::ProducedAbsent,
                                               lnull, {}));
                ++left_extended_rows;
            }
        };

        bool used_index_for_outer = false;
        std::vector<std::uint64_t> probe_right_matches;
#if DOTTALK_HAS_XINDEX
        // A NULL outer key matches nothing; probing the index with its blank
        // value bytes would find blank keys. Fall to the scan, where the
        // equi check refuses it row by row (AIF-169 P3a).
        if (index_candidate && !lnull[on_left.field_index]) {
            const std::size_t rows_before_probe = rows.size();
            try {
                const xindex::Key key = inner_index->buildActiveTagBaseKeyFromString(
                    lv[on_left.field_index]);
                if (!key.empty()) {
                    used_index_for_outer = true;
                    ++index_probes;
                    auto cursor = inner_index->seek(key);
                    if (cursor) {
                        bool probe_usable = true;
                        xindex::Key landed_key;
                        xindex::RecNo ri = 0;
                        bool found = cursor->first(landed_key, ri);
                        while (found && landed_key == key) {
                            ++index_candidates;
                            std::vector<std::string> rv;
                            std::vector<bool> rnull;
                            {
        const auto focus = execution.cli ? execution.cli->focus_area(*right.area) : nullptr;
                                if (!right_reader.read_at(ri, rv, &rnull)) {
                                    probe_usable = false;
                                } else if (!right.area->isDeleted() &&
                                           right_side_keeps(rv, rnull)) {
                                    const std::size_t rows_before_candidate = rows.size();
                                    append_match(std::move(rv), std::move(rnull), ri, false);
                                    if (rows.size() != rows_before_candidate &&
                                        (join_kind == JoinKind::Right || join_kind == JoinKind::Full)) {
                                        probe_right_matches.push_back(ri);
                                    }
                                }
                            }
                            if (!probe_usable) break;
                            found = cursor->next(landed_key, ri);
                        }
                        if (!probe_usable) {
                            rows.resize(rows_before_probe);
                            matched_outer = false;
                            probe_right_matches.clear();
                            used_index_for_outer = false;
                        }
                    }
                }
            } catch (...) {
                // Correctness outranks acceleration. If a usable-looking index
                // cannot serve this probe, scan this outer row and report the
                // hybrid path rather than returning a partial answer silently.
                rows.resize(rows_before_probe);
                matched_outer = false;
                probe_right_matches.clear();
                used_index_for_outer = false;
            }
        }
#endif

        if (used_index_for_outer) {
            for (const auto ri : probe_right_matches) {
                right_matched[static_cast<std::size_t>(ri)] = true;
            }
            append_unmatched();
            continue;
        }

        ++scan_probes;
        // OI-077 follow-up (2026-12-09): the inner table is read ONCE, on the
        // first outer row that needs a scan, instead of once per outer row --
        // the S/4-style ACDOCA x CSKS join re-read CSKS 13,746 times. The read
        // transaction above fences both tables for the whole statement, so the
        // cached rows are the rows a re-read would return. For a simple
        // `left = right` ON the cached rows are also bucketed by a key that is
        // a SUPERSET of value_equal() (see join_scan_keys), so an outer row is
        // offered only its bucket; append_match() still applies value_equal()
        // to every candidate, exactly as the full scan did.
        if (!right_cache_ready) {
            right_cache_ready = true;
            for (std::uint64_t ri = 1; ri <= right_count; ++ri) {
                if (sqlsel::interrupt::should_stop()) break;   // DQ-0051 check point
                CachedRightRow cached;
                cached.ri = ri;
                {
        const auto focus = execution.cli ? execution.cli->focus_area(*right.area) : nullptr;
                    if (!right_reader.read_sequential(ri, cached.rv, &cached.rnull) || right.area->isDeleted()) continue;
                }
                if (!right_filters.empty()) {
                    ++right_push_read;
                    right_probe_row.values = cached.rv;
                    right_probe_row.cell_kinds.assign(cached.rv.size(), dottalk::TupleCellKind::Present);
                    for (std::size_t i = 0; i < cached.rnull.size() && i < cached.rv.size(); ++i) {
                        if (cached.rnull[i]) {
                            right_probe_row.cell_kinds[i] = dottalk::TupleCellKind::Null;
                            right_probe_row.values[i].clear();
                        }
                    }
                    bool keep = true;
                    for (const auto& filter : right_filters) {
                        if (!push_filter_keeps(filter, right_probe_row, right_push_ctx)) { keep = false; break; }
                    }
                    if (!keep) continue;
                }
                right_cache.push_back(std::move(cached));
            }
            if ((simple_equi_on || bucket_on) && join_kind != JoinKind::Cross) {
                std::string text_key;
                std::optional<std::string> number_key;
                for (std::size_t ci = 0; ci < right_cache.size(); ++ci) {
                    const auto& cached = right_cache[ci];
                    if (cached.rnull[on_right.field_index]) continue;   // NULL never matches
                    join_scan_keys(cached.rv[on_right.field_index], text_key, number_key);
                    right_buckets[text_key].push_back(ci);
                    if (number_key) right_buckets[*number_key].push_back(ci);
                }
                right_bucketed = true;
            }
        }
        std::vector<std::size_t> scan_rows;
        if (right_bucketed) {
            if (!lnull[on_left.field_index]) {
                std::string text_key;
                std::optional<std::string> number_key;
                join_scan_keys(lv[on_left.field_index], text_key, number_key);
                if (auto it = right_buckets.find(text_key); it != right_buckets.end())
                    scan_rows.insert(scan_rows.end(), it->second.begin(), it->second.end());
                if (number_key) {
                    if (auto it = right_buckets.find(*number_key); it != right_buckets.end())
                        scan_rows.insert(scan_rows.end(), it->second.begin(), it->second.end());
                }
                std::sort(scan_rows.begin(), scan_rows.end());
                scan_rows.erase(std::unique(scan_rows.begin(), scan_rows.end()), scan_rows.end());
            }
        } else {
            scan_rows.resize(right_cache.size());
            for (std::size_t ci = 0; ci < right_cache.size(); ++ci) scan_rows[ci] = ci;
        }
        hashed_candidates += scan_rows.size();
        for (const std::size_t ci : scan_rows) {
            if (sqlsel::interrupt::should_stop()) break;   // DQ-0051 check point
            const auto& cached = right_cache[ci];
            append_match(cached.rv, cached.rnull, cached.ri, true);
            if (!join_evaluation_error.empty() || !where_inline_error.empty()) break;
        }
        if (!join_evaluation_error.empty() || !where_inline_error.empty()) break;
        append_unmatched();
    }

    if (!where_inline_error.empty()) {
        diagnostic(execution, DiagnosticCode::Evaluation) << sql_message(MessageId::SqlselPredicateEvaluationFailed, where_inline_error);
        return true;
    }

    if (!join_evaluation_error.empty()) {
        diagnostic(execution, DiagnosticCode::Evaluation) << sql_message(MessageId::SqlselJoinOnEvaluationFailed, join_evaluation_error);
        return true;
    }

    if (join_kind == JoinKind::Right || join_kind == JoinKind::Full) {
        for (std::uint64_t ri = 1; ri <= right_count; ++ri) {
            if (right_matched[static_cast<std::size_t>(ri)]) continue;
            std::vector<std::string> rv;
            std::vector<bool> rnull;
            {
        const auto focus = execution.cli ? execution.cli->focus_area(*right.area) : nullptr;
                if (!right_reader.read_sequential(ri, rv, &rnull) || right.area->isDeleted()) continue;
            }
            rows.push_back(make_joined_row({}, rv, 0, ri,
                                           dottalk::TupleCellKind::ProducedAbsent,
                                           dottalk::TupleCellKind::Present, {}, rnull));
            ++right_extended_rows;
        }
    }

    if (where_program && !where_inline) {
        dottalk::exprglue::TupleViewContext where_view_ctx;   // PERF-1a
        std::vector<dottalk::TupleRow> filtered;
        filtered.reserve(rows.size());
        for (auto& tuple : rows) {
            const PredicateVerdict verdict = evaluate_tuple_predicate(where_program.get(), tuple, where_view_ctx);
            if (verdict.state == PredicateState::Error) {
                diagnostic(execution, DiagnosticCode::Evaluation) << sql_message(MessageId::SqlselPredicateEvaluationFailed, verdict.error);
                return true;
            }
            if (verdict.state == PredicateState::True) filtered.push_back(std::move(tuple));
        }
        rows = std::move(filtered);
    }

    struct CellView {
        std::string_view value;
        dottalk::TupleCellKind kind = dottalk::TupleCellKind::Present;
    };
    const std::size_t right_offset = left.area->fields().size();
    const auto cell = [right_offset](const dottalk::TupleRow& row,
                                     const ResolvedColumn& col) -> CellView {
        const std::size_t pos = col.side == 0 ? col.field_index : right_offset + col.field_index;
        return {row.values[pos], row.cell_kind(pos)};
    };
    const auto rendered_cell = [&](const dottalk::TupleRow& row, const ResolvedColumn& col) {
        const CellView one = cell(row, col);
        return trim(dottalk::render_tuple_cell(one.value, one.kind));
    };
    if (order_col) {
        // AIF-169 P3a: every NULL kind -- produced-absent included -- sorts
        // as the lowest value unless the item says NULLS FIRST/LAST. This
        // site used to order a produced-absent cell by its <UNMATCHED> text.
        std::stable_sort(rows.begin(), rows.end(), [&](const dottalk::TupleRow& a,
                                                       const dottalk::TupleRow& b) {
            const CellView ca = cell(a, *order_col);
            const CellView cb = cell(b, *order_col);
            return sql_order_before(trim(std::string(ca.value)), ca.kind,
                                    trim(std::string(cb.value)), cb.kind,
                                    order_desc, order_nulls);
        });
    }

#if DOTTALK_HAS_XINDEX
    const std::string inner_tag =
        (index_probes > 0 && inner_index != nullptr) ? inner_index->activeTag() : std::string();
#else
    const std::string inner_tag;
#endif
    if (index_probes > 0 && scan_probes == 0) {
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselJoinAccessPathCdxSeekInnerTag,
                join_name, right.name, inner_tag, index_probes, index_candidates);
    } else if (index_probes > 0) {
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselJoinAccessPathHybridCdxSeekNested,
                join_name, right.name, inner_tag, index_probes, scan_probes);
    } else {
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselJoinAccessPathNestedLoopScanOuter, join_name, left_count, right_count);
    }
    if (!left_filters.empty()) {
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselWherePushdownOfRowSKeptBefore2,
                left.alias, left_push_kept, left_push_read, left_filters.size());
    }
    if (!right_filters.empty() && right_cache_ready) {
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselWherePushdownOfRowSKeptWhen,
                right.alias, right_cache.size(), right_push_read, right_filters.size());
    }
    // The access-path line above is graded verbatim by the JOIN specs, so how
    // the scan side ran is its own line (OI-077 follow-up, 2026-12-09).
    if (scan_probes > 0) {
        diagnostic(execution, DiagnosticCode::Information)
            << sql_message(MessageId::SqlselJoinInnerRowsReadOnce, join_name, right_cache.size(),
                           sql_message(right_bucketed ? MessageId::SqlselScanOfferedOnlyTheOnKeyBucket
                                                      : MessageId::SqlselScanOfferedEveryRow),
                           hashed_candidates, scan_probes);
    }
    if (join_kind == JoinKind::Left) {
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselLeftJoinLeftExtendedRowSWith,
                left_extended_rows, dottalk::kProducedAbsentMarker);
    } else if (join_kind == JoinKind::Right) {
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselRightJoinRightExtendedRowSWith,
                right_extended_rows, dottalk::kProducedAbsentMarker);
    } else if (join_kind == JoinKind::Full) {
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselFullJoinLeftExtendedRowSWith,
                left_extended_rows, dottalk::kProducedAbsentMarker);
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselFullJoinRightExtendedRowSWith,
                right_extended_rows, dottalk::kProducedAbsentMarker);
    }
    QueryResult result;
    result.ok = true;
    if (count_star) {
        dottalk::TupleColumn count_column;
        count_column.name = "COUNT(*)";
        count_column.field = "COUNT(*)";
        count_column.ftype = 'N';
        result.columns.push_back(count_column);
        dottalk::TupleRow count_row;
        count_row.columns = result.columns;
        count_row.values.push_back(std::to_string(rows.size()));
        count_row.cell_kinds.push_back(dottalk::TupleCellKind::Present);
        result.rows.push_back(std::move(count_row));
    } else {
        for (const auto& col : projection) {
            const auto& fd = (col.side == 0 ? left.area : right.area)->fields()[col.field_index];
            result.columns.push_back({col.label, -1, fd.name, fd.type,
                                      static_cast<int>(fd.length), static_cast<int>(fd.decimals),
                                      (col.side == 0 ? left.area : right.area)
                                          ->fieldIsNullable(static_cast<int>(col.field_index) + 1)});
            result.columns.mut().back().source = dottalk::intern_column_source(
                (col.side == 0 ? left.area : right.area)->filename(), fd.name);   // U5b
        }
        const std::size_t shown = limit_n >= 0
            ? std::min<std::size_t>(rows.size(), static_cast<std::size_t>(limit_n))
            : rows.size();
        result.rows.reserve(shown);
        for (std::size_t r = 0; r < shown; ++r) {
            dottalk::TupleRow projected;
            projected.columns = result.columns;
            projected.fragments = rows[r].fragments;
            for (const auto& col : projection) {
                const std::size_t pos = col.side == 0
                    ? col.field_index
                    : right_offset + col.field_index;
                projected.values.push_back(rows[r].values[pos]);
                projected.cell_kinds.push_back(rows[r].cell_kind(pos));
            }
            result.rows.push_back(std::move(projected));
        }
    }
    const std::size_t result_row_count = result.rows.size();
    if (result_out) {
        *result_out = std::move(result);
    } else {
        emit_query_result(execution, result);
    }
    const std::size_t shown = count_star ? rows.size() : result_row_count;
    if (shown < rows.size()) {
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselLimitReachedMoreRowSAvailable, (rows.size() - shown));
    }
    return true;
}

} // namespace

namespace sqlsel {

// StddevSamp / VarSamp: TPC-DS gaps round 2 (Q17, Q39), sample statistics as
// DuckDB computes them (n - 1 denominator; NULL below two values).
enum class AggregateKind { None, CountStar, Count, Sum, Avg, Min, Max, StddevSamp, VarSamp };

bool numeric_aggregate(AggregateKind kind) {
    return kind == AggregateKind::Sum || kind == AggregateKind::Avg ||
           kind == AggregateKind::StddevSamp || kind == AggregateKind::VarSamp;
}

struct AggregateItem {
    AggregateKind kind = AggregateKind::None;
    std::string source;
    std::string label;
    std::size_t source_pos = 0;
    char source_type = ' ';
    int source_decimals = 0;
    // AIF-169 item 4.
    //   argument_expression: SUM(<expr>) -- `source` is an expression that is
    //     materialized per source row into a hidden __AGGX_n column, then
    //     aggregated like any column (blank and NULL still skipped).
    //   post_expression: a select item that is neither a bare column nor a
    //     plain aggregate -- COALESCE(SUM(x),0), SUM(a)-SUM(b), CASE ... END --
    //     evaluated per GROUP over the grouped columns and __AGG_k cells.
    bool argument_expression = false;
    bool post_expression = false;
    std::string rewritten;
    // TPC-H gaps round A (2026-12-11): COUNT(DISTINCT x), SUM(DISTINCT x),
    // AVG(DISTINCT x). Each distinct value of the group counts once; values
    // are equal by value_equal's rule (12.5 = 12.50; text trimmed).
    bool distinct = false;
};

// Index of the ')' matching the '(' at `open`, skipping quoted text; npos when
// unbalanced. Defined below with the subquery helpers.
std::size_t matching_paren(const std::string& text, std::size_t open);

bool has_top_level_comma(const std::string& text) {
    int depth = 0;
    char quote = 0;
    for (const char c : text) {
        if (quote) { if (c == quote) quote = 0; continue; }
        if (c == '\'' || c == '"') { quote = c; continue; }
        if (c == '(') ++depth;
        else if (c == ')') --depth;
        else if (c == ',' && depth == 0) return true;
    }
    return false;
}

struct AggregateCall { std::size_t begin = 0; std::size_t end = 0; };   // [begin, end]

// Aggregate calls (COUNT/SUM/AVG/MIN/MAX followed by '(') inside an
// expression, outermost first, skipping quoted text. A two-argument MIN/MAX is
// the scalar xBase function, not an aggregate, and is left alone.
std::vector<AggregateCall> find_aggregate_calls(const std::string& text) {
    std::vector<AggregateCall> calls;
    const std::string upper = up(text);
    char quote = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (quote) { if (c == quote) quote = 0; continue; }
        if (c == '\'' || c == '"') { quote = c; continue; }
        const bool word_start = (std::isalpha(static_cast<unsigned char>(c)) || c == '_') &&
            (i == 0 || !(std::isalnum(static_cast<unsigned char>(text[i - 1])) ||
                         text[i - 1] == '_' || text[i - 1] == '.'));
        if (!word_start) continue;
        std::size_t j = i;
        while (j < text.size() && (std::isalnum(static_cast<unsigned char>(text[j])) || text[j] == '_')) ++j;
        const std::string word = upper.substr(i, j - i);
        std::size_t k = j;
        while (k < text.size() && std::isspace(static_cast<unsigned char>(text[k]))) ++k;
        const bool aggregate_name = word == "COUNT" || word == "SUM" || word == "AVG" ||
                                    word == "MIN" || word == "MAX" || word == "STDDEV_SAMP" ||
                                    word == "STDDEV" || word == "VAR_SAMP" || word == "VARIANCE";
        if (aggregate_name && k < text.size() && text[k] == '(') {
            const std::size_t close = matching_paren(text, k);
            if (close != std::string::npos &&
                !has_top_level_comma(text.substr(k + 1, close - k - 1))) {
                calls.push_back({i, close});
                i = close;
                continue;
            }
        }
        i = j - 1;
    }
    return calls;
}

bool execute_select_term(QueryExecution& execution, const std::string& tail_in, QueryResult* result_out);
bool try_execute_select(QueryExecution& execution, const std::string& tail_in, QueryResult* result_out);

bool parse_aggregate_item(const std::string& raw,
                          AggregateItem& item,
                          std::string& error) {
    std::string text = trim(raw);
    std::string explicit_label;
    const std::size_t as_pos = find_kw(text, "AS");
    if (as_pos != std::string::npos) {
        explicit_label = trim(text.substr(as_pos + 2));
        text = trim(text.substr(0, as_pos));
        if (!accept_select_alias(explicit_label)) {
            error = sql_message(MessageId::SqlselAggregateAliasMustBeAnIdentifier, explicit_label);
            return false;
        }
        if (text.empty()) {
            error = sql_message(MessageId::SqlselAggregateAliasHasNoExpression, explicit_label);
            return false;
        }
    }
    const std::string upper = up(text);
    for (const auto& candidate : std::array<std::pair<const char*, AggregateKind>, 9>{{
             {"STDDEV_SAMP", AggregateKind::StddevSamp},
             {"STDDEV", AggregateKind::StddevSamp},
             {"VAR_SAMP", AggregateKind::VarSamp},
             {"VARIANCE", AggregateKind::VarSamp},
             {"COUNT", AggregateKind::Count},
             {"SUM", AggregateKind::Sum},
             {"AVG", AggregateKind::Avg},
             {"MIN", AggregateKind::Min},
             {"MAX", AggregateKind::Max},
         }}) {
        const std::string name = candidate.first;
        if (upper.rfind(name, 0) != 0) continue;
        // AIF-169 item 4: COUNTRY or SUMMARY is a column, not COUNT/SUM.
        if (text.size() > name.size() &&
            (std::isalnum(static_cast<unsigned char>(text[name.size()])) ||
             text[name.size()] == '_')) break;
        std::size_t open = name.size();
        while (open < text.size() &&
               std::isspace(static_cast<unsigned char>(text[open]))) ++open;
        if (open < text.size() && text[open] == '(' &&
            matching_paren(text, open) != text.size() - 1) break;   // SUM(a) * 2
        if (open >= text.size() || text[open] != '(' || text.back() != ')') {
            error = sql_message(MessageId::SqlselAggregateMustUseColumn, text, name);
            return false;
        }
        // AIF-169 item 4: SUM(a) - SUM(b) begins with an aggregate but is not
        // one; it is a select-list expression over two.
        if (matching_paren(text, open) != text.size() - 1) break;
        const std::string argument = trim(text.substr(open + 1, text.size() - open - 2));
        if (argument.empty()) {
            error = sql_message(MessageId::SqlselAggregateRequiresAnArgument, text);
            return false;
        }
        if (argument == "*") {
            if (candidate.second != AggregateKind::Count) {
                error = name + sql_message(MessageId::SqlselIsNotSupportedOnlyCountAccepts);
                return false;
            }
            item.kind = AggregateKind::CountStar;
        } else {
            if (has_top_level_comma(argument)) {
                error = sql_message(MessageId::SqlselAggregateArgumentMustBeOneColumnOr, argument);
                return false;
            }
            item.kind = candidate.second;
            std::string body = argument;
            const std::size_t distinct_at = find_kw(body, "DISTINCT");
            if (distinct_at == 0) {
                body = trim(body.substr(8));
                if (body.empty()) {
                    error = sql_message(MessageId::SqlselAggregateNeedsAnArgumentAfterDistinct, text);
                    return false;
                }
                if (candidate.second == AggregateKind::Min || candidate.second == AggregateKind::Max) {
                    // MIN/MAX over distinct values equals MIN/MAX over all of them.
                } else {
                    item.distinct = true;
                }
            }
            item.source = body;
            // AIF-169 item 4: SUM(QTY*PRICE), SUM(CASE ... END).
            item.argument_expression = !is_bare_column(body);
        }
        item.label = explicit_label.empty() ? name + "(" + argument + ")"
                                            : explicit_label;
        return true;
    }
    item.kind = AggregateKind::None;
    item.source = text;
    item.label = explicit_label.empty() ? text : explicit_label;
    return true;
}

bool resolve_result_column(const QueryResult& source,
                           const std::string& token,
                           std::size_t& position,
                           std::string& error,
                           const TableRef* single_table = nullptr,
                           bool* ambiguous = nullptr) {
    if (ambiguous) *ambiguous = false;
    const std::string want = up(token);
    std::optional<std::size_t> found;
    for (std::size_t i = 0; i < source.columns.size(); ++i) {
        const auto& column = source.columns[i];
        const std::string full = up(column.name);
        const std::string field = up(column.field);
        const std::size_t dot = full.rfind('.');
        const std::string short_name = dot == std::string::npos ? full : full.substr(dot + 1);
        const bool matches = token.find('.') == std::string::npos
            ? (want == field || want == short_name)
            : want == full;
        if (!matches) continue;
        if (found) {
            if (ambiguous) *ambiguous = true;
            error = sql_message(MessageId::SqlselColumnAmbiguous, token);
            return false;
        }
        found = i;
    }
    // TPC-H gaps round A (2026-12-11, TPC-H Q04): a single-table source
    // names its columns without the table alias, so `o.o_orderpriority`
    // found nothing when a subquery in WHERE sent the statement through that
    // path. When NO source column carries a qualifier, `alias.field` is the
    // field itself -- but ONLY when the qualifier names that one table (its
    // alias or its name, qualifier_matches). Qualifier fix (2026-12-12, ODBC
    // probe select.alias-qualified-wrong-table): round A accepted ANY
    // qualifier here, so `SELECT zzz.CUST_ID ... FROM customers Tbl1002` ran.
    // A caller that does not pass the table gets no fallback at all.
    const std::size_t token_dot = token.find('.');
    if (!found && token_dot != std::string::npos && single_table &&
        qualifier_matches(*single_table, token.substr(0, token_dot)) &&
        std::none_of(source.columns.begin(), source.columns.end(),
                     [](const dottalk::TupleColumn& c) { return c.name.find('.') != std::string::npos; })) {
        const std::string short_want = up(token.substr(token_dot + 1));
        for (std::size_t i = 0; i < source.columns.size(); ++i) {
            if (up(source.columns[i].name) != short_want && up(source.columns[i].field) != short_want) continue;
            if (found) {
                if (ambiguous) *ambiguous = true;
                error = sql_message(MessageId::SqlselColumnAmbiguous, token);
                return false;
            }
            found = i;
        }
    }
    if (!found) {
        error = sql_message(MessageId::SqlselColumnWasNotFoundInTheAggregate, token);
        return false;
    }
    position = *found;
    return true;
}

// Whitespace-free upper-case text, for matching an ORDER BY expression key
// to a select item's own text ("SUM( x )" names the item "SUM(x)").
std::string order_key_text(const std::string& s) {
    std::string out;
    bool in_single = false;
    for (const char c : s) {
        if (c == '\'') in_single = !in_single;
        if (!in_single && std::isspace(static_cast<unsigned char>(c))) continue;
        out.push_back(in_single ? c : static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    }
    return out;
}

// ORDER BY key -> result column. In order: an ordinal (1-based select-list
// position, the SQL-92 form), then a name (column, field, alias or
// table.column -- resolve_result_column's rule, unchanged), then a select
// item whose text matches the key ignoring spacing and case. A key that is
// none of these keeps resolve_result_column's refusal wording.
bool resolve_order_key(const QueryResult& result, const std::string& key,
                       std::size_t& position, std::string& error,
                       const TableRef* single_table = nullptr) {
    if (!key.empty() && std::all_of(key.begin(), key.end(),
                                    [](unsigned char c) { return std::isdigit(c); })) {
        std::size_t n = 0;
        try { n = static_cast<std::size_t>(std::stoull(key)); } catch (...) { n = 0; }
        if (n < 1 || n > result.columns.size()) {
            error = sql_message(MessageId::SqlselPositionIsOutOfRangeTheSelect, key, std::to_string(result.columns.size()));
            return false;
        }
        position = n - 1;
        return true;
    }
    std::string name_error;
    bool ambiguous = false;
    if (resolve_result_column(result, key, position, name_error, single_table, &ambiguous)) return true;
    if (ambiguous) { error = name_error; return false; }
    const std::string want = order_key_text(key);
    std::optional<std::size_t> found;
    for (std::size_t i = 0; i < result.columns.size(); ++i) {
        if (order_key_text(result.columns[i].name) != want) continue;
        if (found) { error = sql_message(MessageId::SqlselOrderByKeyMatchesMoreThanOne, key); return false; }
        found = i;
    }
    if (!found) { error = name_error; return false; }
    position = *found;
    return true;
}

// TPC-DS gaps round 2 (owner card "Go, as planned", 2026-12-11; Q41 Q64 Q71
// Q78): an ORDER BY key that the result does not name but that a select item
// computes (`ORDER BY ss_qty` over `ss_qty AS store_qty`, `ORDER BY x` over
// `DISTINCT(x)`) sorts by that item, as SQL resolves it. Each such key is
// rewritten to the item's 1-based position. Keys that already resolve, and
// lists holding `*`, are left alone.
std::string order_match_text(std::string s) {
    s = trim(s);
    const std::size_t as_pos = find_kw(s, "AS");
    if (as_pos != std::string::npos) s = trim(s.substr(0, as_pos));
    while (s.size() >= 2 && s.front() == '(' && s.back() == ')') {
        int depth = 0;
        bool wraps = true;
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '(') ++depth;
            else if (s[i] == ')' && --depth == 0 && i + 1 < s.size()) { wraps = false; break; }
        }
        if (!wraps) break;
        s = trim(s.substr(1, s.size() - 2));
    }
    return order_key_text(s);
}

void map_order_keys_to_select_items(const std::string& select_list, const QueryResult& result,
                                    std::vector<OrderItemText>& order,
                                    const TableRef* single_table = nullptr) {
    const auto items = split_csv(select_list);
    if (items.size() != result.columns.size()) return;
    for (const auto& item : items) {
        const std::string t = trim(item);
        if (t == "*" || (t.size() > 2 && t.compare(t.size() - 2, 2, ".*") == 0)) return;
    }
    for (auto& key : order) {
        std::size_t position = 0;
        std::string ignored;
        if (resolve_order_key(result, key.key, position, ignored, single_table)) continue;
        const std::string want = order_match_text(key.key);
        std::optional<std::size_t> found;
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (order_match_text(items[i]) != want) continue;
            if (!found) found = i;
        }
        if (found) key.key = std::to_string(*found + 1);
    }
}

// The comparison kind of one result column: its declared type, or for an
// unresolved column (' ') numbers only when every non-NULL, non-blank cell
// parses as one.
OrderCompare result_column_compare(const QueryResult& result, std::size_t position) {
    const char type = position < result.columns.size() ? result.columns[position].ftype : ' ';
    if (order_type_resolved(type)) return order_compare_for_type(type);
    bool any = false;
    for (const auto& row : result.rows) {
        if (position >= row.values.size() || dottalk::is_null_cell(row.cell_kind(position))) continue;
        const std::string t = trim(row.values[position]);
        if (t.empty()) continue;
        if (!is_numeric_literal(t)) return OrderCompare::Text;
        any = true;
    }
    return any ? OrderCompare::Number : OrderCompare::Text;
}

// Resolves every item and sorts result.rows (Top-N when top_n >= 0).
bool sort_query_result(QueryResult& result, const std::vector<OrderItemText>& items,
                       long long top_n, std::string& error,
                       const TableRef* single_table = nullptr) {
    std::vector<OrderKeySpec> keys;
    for (const OrderItemText& item : items) {
        OrderKeySpec spec;
        if (!resolve_order_key(result, item.key, spec.position, error, single_table)) return false;
        spec.descending = item.descending;
        spec.nulls = item.nulls;
        spec.compare = result_column_compare(result, spec.position);
        keys.push_back(spec);
    }
    const std::size_t n = result.rows.size();
    std::vector<OrderCell> cells;
    cells.reserve(n * keys.size());
    static const std::string empty;
    for (const auto& row : result.rows) {
        for (const OrderKeySpec& key : keys) {
            const bool present = key.position < row.values.size();
            cells.push_back(make_order_cell(present ? row.values[key.position] : empty,
                                            present && dottalk::is_null_cell(row.cell_kind(key.position)),
                                            key.compare));
        }
    }
    const auto index = order_indices(cells, keys, n, top_n);
    cells.clear();
    apply_order(result.rows, index);
    return true;
}

struct SubqueryRuntime {
    std::size_t correlated_evaluations = 0;
    std::size_t uncorrelated_evaluations = 0;
    // FINDING 7 FIX (AIF-167, 2026-09-21): std::deque, not std::vector -- the
    // cache now hands out POINTERS into itself (no per-row deep copy), and a
    // deque's elements stay put when a later subquery is appended. The old
    // vector cache deep-copied the whole materialized result on EVERY cache
    // hit (old :1589, `result = cached->second;`) -- ~1M copies of a
    // 5,500-row result in the run aborted after 7.2 h on 2026-09-21.
    std::deque<std::pair<std::string, QueryResult>> cache;
    // FINDING 3 FIX: one hash set per uncorrelated IN-subquery text, built
    // once, probed O(1) -- replaces the linear walk of the cached list (old
    // :1744) that misses paid in full (~5.5e9 compares in the aborted run).
    std::unordered_map<std::string, std::unordered_set<std::string>> in_sets;
    std::unordered_map<std::string, bool> in_set_null;   // built, and holds a NULL
    // Re-profile round (2026-12-11): the predicate text is the same for every
    // outer row, so its AND / OR split and its plain leaves' compiled programs
    // are made once per statement, not once per row (TPC-H Q04 spent about a
    // fifth of its time re-splitting and re-compiling the same text).
    std::unordered_map<std::string, std::vector<std::string>> bool_splits;
    std::unordered_map<std::string, std::unique_ptr<dottalk::expr::Expr>> plain_programs;
    std::unordered_map<std::string, dottalk::exprglue::TupleViewContext> plain_views;
    // context_is_referenced per subquery text and outer layout (the answer is
    // the same for every outer row; it upper-cased the whole text per row).
    std::unordered_map<std::string, bool> correlated_texts;
    // HASH SEMI-JOIN (2026-12-11, owner "go"): one plan per correlated
    // subquery text, built on its first outer row and reused for the rest.
    struct CorrelatedPlan {
        QueryResult local;                       // inner table, read ONCE
        std::vector<std::size_t> projection;
        std::vector<dottalk::TupleColumn> columns;
        std::string where_text;
        std::unique_ptr<dottalk::expr::Expr> compiled;   // null: WHERE holds a subquery
        bool hashed = false;
        // SEMI/ANTI-JOIN ROUND (2026-12-13, owner "Go, as planned"): the
        // bucket key is built from EVERY usable `inner = outer` AND term (up
        // to kMaxHashParts), not only the first, so a two-column foreign key
        // such as holding -> holding_summary gets one-row buckets.
        std::vector<std::size_t> inner_keys;     // positions in local
        std::vector<std::string> outer_keys;     // column names in the outer scope
        std::unordered_map<std::string, std::vector<std::size_t>> buckets;
        // Combined (inner + outer) rows share one layout for the statement, so
        // the case-insensitive name index is built once, not per candidate.
        dottalk::exprglue::TupleViewContext view_ctx;
        // outer_keys resolved to positions once per outer layout.
        std::vector<std::size_t> outer_positions;
        bool outer_resolved = false;
        bool outer_usable = false;
        std::size_t outer_count = 0;
        std::string outer_first, outer_last;
    };
    std::unordered_map<std::string, std::unique_ptr<CorrelatedPlan>> plans;
    // GROUPED PLAN for a correlated aggregate (round B, 2026-12-11): the
    // subquery runs ONCE, grouped by the inner side of its inner = outer
    // equalities; each outer row looks its value up. The standard
    // decorrelation of a scalar aggregate subquery.
    struct AggregatePlan {
        std::vector<std::size_t> outer_positions;       // in the outer row layout
        std::vector<char> approximate;                   // per key part, value_equal's flag
        dottalk::TupleColumn value_column;
        std::unordered_map<std::string, std::pair<std::string, dottalk::TupleCellKind>> values;
        bool count_only = false;                         // a missing group is 0, not NULL
    };
    std::unordered_map<std::string, std::unique_ptr<AggregatePlan>> aggregate_plans;
};

// FINDING 3 FIX: hash key that preserves value_equal's semantics EXACTLY --
// numeric literals compare by value ("007" == "7" == "7.0", by their digits
// since DQ-0250), everything else by trimmed text. Distinct namespaces so a
// stored string can never collide with a numeric's canonical form.
// `approximate` as in value_equal; both sides of a probe must pass the same.
std::string in_probe_key(const std::string& raw, bool approximate = false) {
    const std::string t = trim(raw);
    if (!t.empty() && is_numeric_literal(t)) {
        if (!approximate) {
            std::string key = "N:";
            dottalk::expr::append_plain_number_key(t, key);
            return key;
        }
        try {
            std::ostringstream os;
            os.precision(17);
            os << std::stod(t);
            return "N:" + os.str();
        } catch (...) {}
    }
    return "S:" + sql_text_key(t);   // value_equal's text rule (SET CASE)
}

std::size_t find_subquery_paren(const std::string& text) {
    bool in_single = false;
    bool in_double = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '\'' && !in_double) { in_single = !in_single; continue; }
        if (c == '"' && !in_single) { in_double = !in_double; continue; }
        if (in_single || in_double || c != '(') continue;
        std::size_t next = i + 1;
        while (next < text.size() &&
               std::isspace(static_cast<unsigned char>(text[next]))) ++next;
        if (up(text.substr(next, 6)) == "SELECT") return i;
    }
    return std::string::npos;
}

std::size_t matching_paren(const std::string& text, std::size_t open) {
    int depth = 0;
    bool in_single = false;
    bool in_double = false;
    for (std::size_t i = open; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '\'' && !in_double) { in_single = !in_single; continue; }
        if (c == '"' && !in_single) { in_double = !in_double; continue; }
        if (in_single || in_double) continue;
        if (c == '(') ++depth;
        else if (c == ')' && --depth == 0) return i;
    }
    return std::string::npos;
}

bool context_is_referenced(const std::string& sql, const dottalk::TupleRow& context) {
    const std::string upper_sql = up(sql);
    for (const auto& column : context.columns) {
        const std::size_t dot = column.name.find('.');
        if (dot == std::string::npos) continue;
        const std::string qualifier = up(column.name.substr(0, dot)) + ".";
        // Whole qualifier only (round B, 2026-12-11): outer alias S must not
        // match inside PS.PS_SUPPKEY, which made TPC-H Q20's uncorrelated
        // IN subquery look correlated.
        for (std::size_t at = upper_sql.find(qualifier); at != std::string::npos;
             at = upper_sql.find(qualifier, at + 1)) {
            if (at == 0) return true;
            const unsigned char before = static_cast<unsigned char>(upper_sql[at - 1]);
            if (!std::isalnum(before) && before != '_' && before != '.') return true;
        }
    }
    return false;
}

dottalk::TupleRow combine_scopes(const dottalk::TupleRow& local,
                                 const dottalk::TupleRow& outer) {
    dottalk::TupleRow combined = local;
    combined.columns.insert(combined.columns.end(), outer.columns.begin(), outer.columns.end());
    combined.values.insert(combined.values.end(), outer.values.begin(), outer.values.end());
    if (combined.cell_kinds.empty()) {
        combined.cell_kinds.assign(local.values.size(), dottalk::TupleCellKind::Present);
    }
    if (outer.cell_kinds.empty()) {
        combined.cell_kinds.insert(combined.cell_kinds.end(), outer.values.size(),
                                   dottalk::TupleCellKind::Present);
    } else {
        combined.cell_kinds.insert(combined.cell_kinds.end(), outer.cell_kinds.begin(),
                                   outer.cell_kinds.end());
    }
    combined.fragments.insert(combined.fragments.end(), outer.fragments.begin(), outer.fragments.end());
    return combined;
}

bool evaluate_sql_predicate(QueryExecution& execution, const std::string& text,
                            const dottalk::TupleRow& context,
                            SubqueryRuntime& runtime,
                            PredicateState& state,
                            std::string& error);

std::vector<std::string> split_top_level_bool(const std::string& text, const char* kw);

bool select_has_aggregate(const std::string& select_text) {
    for (const char* fn : {"SUM", "AVG", "MIN", "MAX", "COUNT", "STDDEV_SAMP", "STDDEV", "VAR_SAMP", "VARIANCE"}) {
        for (std::size_t at = find_kw(select_text, fn); at != std::string::npos;
             at = find_kw(select_text, fn, at + 1)) {
            std::size_t k = at + std::strlen(fn);
            while (k < select_text.size() && std::isspace(static_cast<unsigned char>(select_text[k]))) ++k;
            if (k < select_text.size() && select_text[k] == '(') return true;
        }
    }
    return false;
}

// The aliases a FROM clause binds: "a AS x JOIN b AS y ON ..." -> {X, Y}.
// Comma lists and derived tables are not read (they fail closed later).
std::vector<std::string> from_clause_aliases(const std::string& from_text) {
    std::vector<std::string> aliases;
    std::vector<std::string> segments;
    std::size_t start = 0;
    for (std::size_t at = find_kw(from_text, "JOIN"); at != std::string::npos;
         at = find_kw(from_text, "JOIN", at + 4)) {
        segments.push_back(from_text.substr(start, at - start));
        start = at + 4;
    }
    segments.push_back(from_text.substr(start));
    for (std::string segment : segments) {
        const std::size_t on = find_kw(segment, "ON");
        if (on != std::string::npos) segment = segment.substr(0, on);
        segment = trim(segment);
        for (const char* modifier : {"INNER", "LEFT", "RIGHT", "FULL", "CROSS", "OUTER"}) {
            const std::size_t m = find_kw(segment, modifier);
            if (m != std::string::npos && m > 0) segment = trim(segment.substr(0, m));
        }
        TableRef ref;
        std::string ignored;
        if (parse_table_ref(segment, ref, ignored)) aliases.push_back(up(ref.alias));
    }
    return aliases;
}

// True when `text` names `qualifier.` as a whole word (outside quotes).
bool text_names_qualifier(const std::string& text, const std::string& qualifier) {
    const std::string upper_text = up(text);
    const std::string q = up(qualifier) + ".";
    for (std::size_t at = upper_text.find(q); at != std::string::npos; at = upper_text.find(q, at + 1)) {
        if (at == 0) return true;
        const unsigned char before = static_cast<unsigned char>(upper_text[at - 1]);
        if (!std::isalnum(before) && before != '_' && before != '.') return true;
    }
    return false;
}

std::string correlation_key_part(const std::string& raw, bool approximate) {
    return in_probe_key(raw, approximate) + '\x1f';
}

// Builds the grouped plan, or returns false with `error` set when the
// subquery is not a scalar aggregate correlated only by inner = outer terms.
bool build_aggregate_plan(QueryExecution& execution, const std::string& sql, const dottalk::TupleRow& outer,
                          SubqueryRuntime::AggregatePlan& plan, std::string& error) {
    const std::string query = trim(sql);
    const std::size_t from_pos = find_kw(query, "FROM", 6);
    if (find_kw(query, "SELECT") != 0 || from_pos == std::string::npos) {
        error = sql_message(MessageId::SqlselCorrelatedAggregateSubqueryRequiresSelectAggregateFrom);
        return false;
    }
    for (const char* kw : {"GROUP", "HAVING", "ORDER", "LIMIT", "UNION", "EXCEPT", "INTERSECT"}) {
        if (find_kw(query, kw, from_pos + 4) != std::string::npos) {
            error = sql_message(MessageId::SqlselCorrelatedAggregateSubqueryWith, kw);
            return false;
        }
    }
    std::string value_text = trim(query.substr(6, from_pos - 6));
    if (split_csv(value_text).size() != 1) {
        error = sql_message(MessageId::SqlselScalarSubqueryMustSelectOneValue);
        return false;
    }
    const std::size_t as_pos = find_kw(value_text, "AS");
    if (as_pos != std::string::npos) value_text = trim(value_text.substr(0, as_pos));
    {
        std::string compact;
        for (const char c : value_text) if (!std::isspace(static_cast<unsigned char>(c))) compact.push_back(c);
        const std::string u = up(compact);
        plan.count_only = u.rfind("COUNT(", 0) == 0 && matching_paren(compact, 5) == compact.size() - 1;
    }
    const std::size_t where_pos = find_kw(query, "WHERE", from_pos + 4);
    const std::string from_text = trim(query.substr(from_pos + 4,
        (where_pos == std::string::npos ? query.size() : where_pos) - from_pos - 4));
    const std::string where_text = where_pos == std::string::npos ? "" : trim(query.substr(where_pos + 5));
    const std::vector<std::string> inner_aliases = from_clause_aliases(from_text);
    if (inner_aliases.empty()) {
        error = sql_message(MessageId::SqlselCorrelatedAggregateSubqueryCouldNotReadThe);
        return false;
    }

    // Outer qualifiers: those of the outer row's columns that the subquery
    // does not itself bind.
    std::vector<std::string> outer_qualifiers;
    for (const auto& column : outer.columns) {
        const std::size_t dot = column.name.find('.');
        if (dot == std::string::npos) continue;
        const std::string q = up(column.name.substr(0, dot));
        if (std::find(inner_aliases.begin(), inner_aliases.end(), q) != inner_aliases.end()) continue;
        if (std::find(outer_qualifiers.begin(), outer_qualifiers.end(), q) == outer_qualifiers.end())
            outer_qualifiers.push_back(q);
    }
    const auto names_outer = [&](const std::string& text) {
        for (const auto& q : outer_qualifiers) if (text_names_qualifier(text, q)) return true;
        return false;
    };

    QueryResult outer_scope;
    outer_scope.columns = outer.columns;
    std::vector<std::string> inner_keys;
    std::string rest;
    if (!where_text.empty()) {
        if (split_top_level_bool(where_text, "OR").size() >= 2) {
            error = sql_message(MessageId::SqlselCorrelatedAggregateSubqueryTheWhereMustBe);
            return false;
        }
        for (const std::string& part : split_top_level_bool(where_text, "AND")) {
            if (!names_outer(part)) {
                rest += (rest.empty() ? "" : " AND ") + part;
                continue;
            }
            // inner = outer (either order), both bare columns.
            const std::size_t eq = part.find('=');
            bool matched = false;
            if (eq != std::string::npos && part.find('=', eq + 1) == std::string::npos && eq > 0 &&
                part[eq - 1] != '<' && part[eq - 1] != '>' && part[eq - 1] != '!') {
                const std::string a = trim(part.substr(0, eq));
                const std::string b = trim(part.substr(eq + 1));
                for (int flip = 0; flip < 2 && !matched; ++flip) {
                    const std::string& inner_side = flip ? b : a;
                    const std::string& outer_side = flip ? a : b;
                    if (!is_bare_column(inner_side) || !is_bare_column(outer_side)) continue;
                    if (names_outer(inner_side) || !names_outer(outer_side)) continue;
                    std::size_t pos = 0;
                    std::string ignored;
                    if (!resolve_result_column(outer_scope, outer_side, pos, ignored)) continue;
                    inner_keys.push_back(inner_side);
                    plan.outer_positions.push_back(pos);
                    matched = true;
                }
            }
            if (!matched) {
                error = sql_message(MessageId::SqlselCorrelatedAggregateSubqueryRefersToTheOuter, part);
                return false;
            }
        }
    }
    if (inner_keys.empty()) {
        error = sql_message(MessageId::SqlselCorrelatedAggregateSubqueryHasNoInnerColumn);
        return false;
    }

    std::string grouped = "SELECT ";
    for (std::size_t i = 0; i < inner_keys.size(); ++i)
        grouped += inner_keys[i] + " AS __CK" + std::to_string(i + 1) + ", ";
    grouped += value_text + " AS __CV FROM " + from_text;
    if (!rest.empty()) grouped += " WHERE " + rest;
    grouped += " GROUP BY ";
    for (std::size_t i = 0; i < inner_keys.size(); ++i) grouped += (i ? ", " : "") + inner_keys[i];
    QueryResult groups;
    if (!execute_select_term(execution, grouped, &groups) || !groups.ok) {
        error = sql_message(MessageId::SqlselCorrelatedAggregateSubqueryTheGroupedFormFailed, grouped);
        return false;
    }
    if (groups.columns.size() != inner_keys.size() + 1) {
        error = sql_message(MessageId::SqlselCorrelatedAggregateSubqueryUnexpectedGroupedResultShape);
        return false;
    }
    const std::size_t value_pos = inner_keys.size();
    plan.value_column = groups.columns[value_pos];
    plan.approximate.clear();
    for (std::size_t i = 0; i < inner_keys.size(); ++i)
        plan.approximate.push_back(column_is_approximate(groups.columns[i]) ||
                                   column_is_approximate(outer.columns[plan.outer_positions[i]]));
    for (const auto& row : groups.rows) {
        std::string key;
        bool null_key = false;
        for (std::size_t i = 0; i < inner_keys.size(); ++i) {
            if (dottalk::is_null_cell(row.cell_kind(i))) { null_key = true; break; }
            key += correlation_key_part(row.values[i], plan.approximate[i] != 0);
        }
        if (null_key) continue;   // NULL never equals an outer value
        plan.values[key] = {row.values[value_pos], row.cell_kind(value_pos)};
    }
    diagnostic(execution, DiagnosticCode::Information)
        << sql_message(MessageId::SqlselCorrelatedAggregateSubqueryRunOnceGroupedBy,
                inner_keys.size(), plan.values.size());
    return true;
}

namespace { char from_column_kind(QueryExecution& execution, const std::string& from_text, const std::string& token); }

// True when every name in `term` is a column of an inner FROM item (an
// unqualified name some item has, or `alias.field` with an inner alias). SQL
// words and function names are skipped. Used to pick the WHERE terms that may
// join a correlated subquery's FROM items before any outer row is offered.
bool term_reads_only_inner(QueryExecution& execution, const std::string& term,
                           const std::vector<std::string>& inner_items,
                           const std::vector<std::string>& inner_aliases) {
    static const std::set<std::string> words = {
        "AND", "OR", "NOT", "IN", "IS", "NULL", "BETWEEN", "LIKE", "TRUE", "FALSE", "CASE", "WHEN",
        "THEN", "ELSE", "END", "DATE", "INTERVAL", "YEAR", "MONTH", "DAY", "AS"};
    bool in_s = false, in_d = false, any = false;
    for (std::size_t i = 0; i < term.size();) {
        const char c = term[i];
        if (c == '\'' && !in_d) { in_s = !in_s; ++i; continue; }
        if (c == '"' && !in_s) { in_d = !in_d; ++i; continue; }
        if (in_s || in_d || !(std::isalpha(static_cast<unsigned char>(c)) || c == '_')) {
            if (std::isdigit(static_cast<unsigned char>(c))) {
                while (i < term.size() && (std::isalnum(static_cast<unsigned char>(term[i])) || term[i] == '.')) ++i;
            } else {
                ++i;
            }
            continue;
        }
        std::size_t j = i;
        while (j < term.size() && (std::isalnum(static_cast<unsigned char>(term[j])) || term[j] == '_' || term[j] == '.')) ++j;
        const std::string name = term.substr(i, j - i);
        std::size_t k = j;
        while (k < term.size() && std::isspace(static_cast<unsigned char>(term[k]))) ++k;
        i = j;
        if (k < term.size() && term[k] == '(') continue;   // a function
        if (words.count(up(name))) continue;
        const std::size_t dot = name.find('.');
        if (dot != std::string::npos) {
            const std::string q = up(name.substr(0, dot));
            if (std::none_of(inner_aliases.begin(), inner_aliases.end(),
                             [&](const std::string& a) { return up(a) == q; })) return false;
            any = true;
            continue;
        }
        bool found = false;
        for (const auto& item : inner_items)
            if (from_column_kind(execution, item, name) != 0) { found = true; break; }
        if (!found) return false;
        any = true;
    }
    return any;
}

bool materialize_subquery(QueryExecution& execution, const std::string& sql,
                          const dottalk::TupleRow& outer,
                          SubqueryRuntime& runtime,
                          const QueryResult*& result_out,
                          QueryResult& correlated_scratch,
                          bool& from_cache,
                          std::string& error,
                          bool first_match_only) {
    std::string layout_key = sql;
    layout_key += '\x1f';
    layout_key += std::to_string(outer.columns.size());
    if (!outer.columns.empty()) {   // same layout test as TupleViewContext
        layout_key += '\x1f'; layout_key += outer.columns.front().name;
        layout_key += '\x1f'; layout_key += outer.columns.back().name;
    }
    auto correlated_it = runtime.correlated_texts.find(layout_key);
    if (correlated_it == runtime.correlated_texts.end())
        correlated_it = runtime.correlated_texts.emplace(layout_key, context_is_referenced(sql, outer)).first;
    const bool correlated = correlated_it->second;
    if (!correlated) {
        from_cache = true;
        const auto cached = std::find_if(runtime.cache.begin(), runtime.cache.end(),
            [&](const auto& entry) { return entry.first == sql; });
        if (cached != runtime.cache.end()) {
            // FINDING 7 FIX: a pointer into the deque-backed cache. The old
            // `result = cached->second;` deep-copied the ENTIRE materialized
            // result (columns, rows, every value string) on every single
            // outer row -- the dominant cost of the >7.2 h aborted run.
            result_out = &cached->second;
            return true;
        }
        ++runtime.uncorrelated_evaluations;
        runtime.cache.emplace_back(sql, QueryResult{});
        QueryResult& slot = runtime.cache.back().second;
        if (!execute_select_term(execution, sql, &slot) || !slot.ok) {
            runtime.cache.pop_back();
            error = sql_message(MessageId::SqlselUncorrelatedSubqueryFailed);
            return false;
        }
        result_out = &slot;
        return true;
    }
    from_cache = false;
    correlated_scratch = QueryResult{};
    QueryResult& result = correlated_scratch;
    ++runtime.correlated_evaluations;

    // HASH SEMI-JOIN (2026-12-11). This path used to re-read the whole inner
    // table and recompile the WHERE for EVERY outer row: TPC-H Q04 (15,000
    // orders x 60,000 lineitems) took 898 s on Grimwood. Now the inner table is
    // read once and the WHERE compiled once per statement; when the WHERE has
    // a top-level AND term `inner_col = outer_col`, inner rows are bucketed by
    // that column (hash_join_keys: the bucket is a SUPERSET of the true
    // matches) and each outer row is offered only its bucket. THE FULL WHERE
    // STILL DECIDES EVERY CANDIDATE, so rows and their order are unchanged.
    // A text that already has a row plan skips the aggregate-shape parse
    // (find_kw + select_has_aggregate ran on the whole text for every outer row).
    if (runtime.plans.find(sql) == runtime.plans.end()) {
        const std::string query = trim(sql);
        const std::size_t fp = runtime.aggregate_plans.count(sql) ? 0 : find_kw(query, "FROM", 6);
        if (runtime.aggregate_plans.count(sql) ||
            (find_kw(query, "SELECT") == 0 && fp != std::string::npos &&
             select_has_aggregate(query.substr(6, fp - 6)))) {
            auto& agg_slot = runtime.aggregate_plans[sql];
            if (!agg_slot) {
                auto plan = std::make_unique<SubqueryRuntime::AggregatePlan>();
                if (!build_aggregate_plan(execution, sql, outer, *plan, error)) {
                    runtime.aggregate_plans.erase(sql);
                    return false;
                }
                agg_slot = std::move(plan);
            }
            const SubqueryRuntime::AggregatePlan& plan = *agg_slot;
            result.columns = {plan.value_column};
            result.ok = true;
            dottalk::TupleRow row;
            row.columns = result.columns;
            std::string key;
            bool null_key = false;
            for (std::size_t k = 0; k < plan.outer_positions.size(); ++k) {
                const std::size_t pos = plan.outer_positions[k];
                if (dottalk::is_null_cell(outer.cell_kind(pos))) { null_key = true; break; }
                key += correlation_key_part(outer.values[pos], plan.approximate[k] != 0);
            }
            const auto hit = null_key ? plan.values.end() : plan.values.find(key);
            if (hit != plan.values.end()) {
                row.values.push_back(hit->second.first);
                row.cell_kinds.push_back(hit->second.second);
            } else if (plan.count_only) {
                row.values.push_back("0");
                row.cell_kinds.push_back(dottalk::TupleCellKind::Present);
            } else {
                row.values.push_back("");
                row.cell_kinds.push_back(dottalk::TupleCellKind::Null);
            }
            result.rows.push_back(std::move(row));
            result_out = &correlated_scratch;
            return true;
        }
    }
    auto& plan_slot = runtime.plans[sql];
    if (!plan_slot) {
        auto plan = std::make_unique<SubqueryRuntime::CorrelatedPlan>();
        const std::string query = trim(sql);
        const std::size_t select_pos = find_kw(query, "SELECT");
        const std::size_t from_pos = find_kw(query, "FROM", 6);
        if (select_pos != 0 || from_pos == std::string::npos) {
            error = sql_message(MessageId::SqlselCorrelatedSubqueryRequiresSelectColumnFromTable);
            return false;
        }
        const std::size_t where_pos = find_kw(query, "WHERE", from_pos + 4);
        if (find_kw(query, "GROUP", from_pos + 4) != std::string::npos ||
            find_kw(query, "HAVING", from_pos + 4) != std::string::npos ||
            find_kw(query, "ORDER", from_pos + 4) != std::string::npos ||
            find_kw(query, "LIMIT", from_pos + 4) != std::string::npos) {
            error = sql_message(MessageId::SqlselCorrelatedSubqueryP47AcceptsSelectFrom);
            return false;
        }
        const std::string select_text = trim(query.substr(6, from_pos - 6));
        // OI-086 (2026-12-15): EXISTS ignores its select list (SQL), so a
        // constant item such as `EXISTS (SELECT 1 ...)`, the most common
        // spelling, is neither read nor projected. Only EXISTS / NOT EXISTS
        // ask for the first match.
        const bool exists_only = first_match_only;
        const std::size_t from_end = where_pos == std::string::npos ? query.size() : where_pos;
        const std::string table_text = trim(query.substr(from_pos + 4, from_end - from_pos - 4));
        if (where_pos != std::string::npos) plan->where_text = trim(query.substr(where_pos + 5));

        QueryResult& local = plan->local;
        const std::vector<std::string> inner_items = split_csv(table_text);
        if (inner_items.size() > 1) {
            // TPC-DS gaps round 2 (Q10 Q35 Q69): `EXISTS (SELECT * FROM a, b
            // WHERE <outer> = a.x AND a.y = b.z ...)`. The inner FROM items are
            // joined once, through the comma-join rewrite, on the WHERE terms
            // that read only inner columns; the full WHERE still decides each
            // (inner row, outer row) pair below.
            const std::vector<std::string> inner_aliases = from_clause_aliases(table_text);
            std::string inner_where;
            if (!plan->where_text.empty() && find_subquery_paren(plan->where_text) == std::string::npos &&
                sqlsel::split_top_level_bool(plan->where_text, "OR").size() < 2) {
                for (const std::string& raw : sqlsel::split_top_level_bool(plan->where_text, "AND")) {
                    const std::string term = trim(raw);
                    if (term_reads_only_inner(execution, term, inner_items, inner_aliases))
                        inner_where += (inner_where.empty() ? "" : " AND ") + term;
                }
            }
            const std::string local_sql = "SELECT * FROM " + table_text +
                (inner_where.empty() ? std::string() : " WHERE " + inner_where);
            if (!execute_select_term(execution, local_sql, &local) || !local.ok) {
                error = sql_message(MessageId::SqlselCouldNotMaterializeCorrelatedSubqueryFrom, table_text);
                return false;
            }
        } else {
            TableRef table;
            if (!parse_table_ref(table_text, table, error)) return false;
            // SEMI/ANTI-JOIN ROUND (2026-12-13): read only the inner columns
            // the subquery names (its projection and the alias-qualified
            // names in its WHERE), not every column. Any unqualified name, a
            // '*' projection, a WHERE holding a subquery or one the compiler
            // refuses keeps the full read; a pruned read that fails falls
            // back to it too.
            std::string pruned_list;
            if (select_text != "*" && !plan->where_text.empty() &&
                find_subquery_paren(plan->where_text) == std::string::npos) {
                auto probe = dottalk::expr::compile_where(plan->where_text);
                std::vector<std::string> names;
                bool ok = probe && collect_predicate_fields(probe.program.get(), names);
                for (const std::string& token : split_csv(select_text)) {
                    if (exists_only && !is_bare_column(trim(token))) continue;
                    names.push_back(trim(token));
                }
                const std::string alias_up = up(table.alias);
                std::vector<std::string> fields;
                for (const std::string& name : names) {
                    if (!ok) break;
                    const std::size_t dot = name.find('.');
                    if (dot == std::string::npos || !is_bare_column(name)) { ok = false; break; }
                    if (up(name.substr(0, dot)) != alias_up) continue;   // an outer column
                    const std::string field = name.substr(dot + 1);
                    if (std::find_if(fields.begin(), fields.end(),
                                     [&](const std::string& f) { return up(f) == up(field); }) == fields.end())
                        fields.push_back(field);
                }
                if (ok && !fields.empty()) {
                    for (const std::string& f : fields) pruned_list += (pruned_list.empty() ? "" : ", ") + f;
                }
            }
            bool read = false;
            if (!pruned_list.empty()) {
                read = execute_select_term(execution, "SELECT " + pruned_list + " FROM " + table_text, &local) &&
                       local.ok;
                if (!read) local = QueryResult{};
            }
            if (!read && (!execute_select_term(execution, "SELECT * FROM " + table_text, &local) || !local.ok)) {
                error = sql_message(MessageId::SqlselCouldNotMaterializeCorrelatedSubqueryTable, table.name);
                return false;
            }
            for (auto& column : local.columns.mut()) column.name = table.alias + "." + column.field;
        }
        for (auto& row : local.rows) row.columns = local.columns;

        if (select_text != "*") {
            for (const std::string& token : split_csv(select_text)) {
                if (exists_only && !is_bare_column(token)) continue;
                if (!is_bare_column(token)) {
                    error = sql_message(MessageId::SqlselCorrelatedSubqueryProjectsBareColumnsOrOnly);
                    return false;
                }
                std::size_t position = 0;
                if (!resolve_result_column(local, token, position, error)) return false;
                plan->projection.push_back(position);
                plan->columns.push_back(local.columns[position]);
            }
        } else {
            plan->columns = local.columns;
            for (std::size_t i = 0; i < local.columns.size(); ++i) plan->projection.push_back(i);
        }

        if (!plan->where_text.empty() && find_subquery_paren(plan->where_text) == std::string::npos) {
            auto compiled = dottalk::expr::compile_where(plan->where_text);
            if (!compiled) {
                error = sql_message(MessageId::SqlselCouldNotCompilePredicate, plan->where_text, compiled.error);
                return false;
            }
            plan->compiled = std::move(compiled.program);
            std::vector<std::pair<std::string, std::string>> pairs;
            collect_and_equalities(plan->compiled.get(), pairs);
            QueryResult outer_scope;
            outer_scope.columns = outer.columns;
            constexpr std::size_t kMaxHashParts = 4;
            for (const auto& [a, b] : pairs) {
                if (plan->inner_keys.size() >= kMaxHashParts) break;
                bool taken = false;
                for (int flip = 0; flip < 2 && !taken; ++flip) {
                    const std::string& in_name = flip ? b : a;
                    const std::string& out_name = flip ? a : b;
                    std::size_t in_pos = 0, out_pos = 0, probe = 0;
                    std::string ignored;
                    // The inner name must resolve ONLY inside, the outer name ONLY outside.
                    if (!resolve_result_column(local, in_name, in_pos, ignored)) continue;
                    if (resolve_result_column(outer_scope, in_name, probe, ignored)) continue;
                    if (!resolve_result_column(outer_scope, out_name, out_pos, ignored)) continue;
                    if (resolve_result_column(local, out_name, probe, ignored)) continue;
                    if (std::toupper(static_cast<unsigned char>(local.columns[in_pos].ftype)) == 'L') continue;
                    taken = true;
                    plan->inner_keys.push_back(in_pos);
                    plan->outer_keys.push_back(out_name);
                }
            }
            plan->hashed = !plan->inner_keys.empty();
            if (plan->hashed) {
                std::vector<std::string> keys;
                for (std::size_t i = 0; i < local.rows.size(); ++i) {
                    const auto& row = local.rows[i];
                    std::vector<std::size_t> cells;
                    bool null_key = false;
                    for (const std::size_t pos : plan->inner_keys) {
                        if (dottalk::is_null_cell(row.cell_kind(pos))) { null_key = true; break; }
                        cells.push_back(pos);
                    }
                    // `=` with a NULL side is never TRUE, so such a row can never match.
                    if (null_key) continue;
                    correlation_bucket_keys(row.values, cells, keys);
                    for (const auto& key : keys) plan->buckets[key].push_back(i);
                }
            }
        }
        diagnostic(execution, DiagnosticCode::Information)
            << sql_message(MessageId::SqlselCorrelatedSubqueryReadOnce, local.rows.size(), local.columns.size(),
                           plan->hashed ? sql_message(MessageId::SqlselHashedOnKeyS, plan->inner_keys.size())
                                        : sql_message(MessageId::SqlselNotHashed),
                           first_match_only ? sql_message(MessageId::SqlselFirstMatch) : "");
        plan_slot = std::move(plan);
    }
    SubqueryRuntime::CorrelatedPlan& plan = *plan_slot;

    std::vector<std::size_t> candidates;
    const std::vector<std::size_t>* scan = nullptr;
    if (plan.hashed) {
        const bool same_layout = plan.outer_resolved && outer.columns.size() == plan.outer_count &&
            (plan.outer_count == 0 || (outer.columns.front().name == plan.outer_first &&
                                       outer.columns.back().name == plan.outer_last));
        if (!same_layout) {
            QueryResult outer_scope;
            outer_scope.columns = outer.columns;
            plan.outer_positions.clear();
            plan.outer_usable = true;
            for (const std::string& name : plan.outer_keys) {
                std::size_t out_pos = 0;
                std::string ignored;
                if (!resolve_result_column(outer_scope, name, out_pos, ignored)) { plan.outer_usable = false; break; }
                plan.outer_positions.push_back(out_pos);
            }
            plan.outer_resolved = true;
            plan.outer_count = outer.columns.size();
            plan.outer_first = plan.outer_count ? outer.columns.front().name : std::string();
            plan.outer_last = plan.outer_count ? outer.columns.back().name : std::string();
        }
        bool usable = plan.outer_usable;
        if (usable) {
            for (const std::size_t pos : plan.outer_positions)
                if (dottalk::is_null_cell(outer.cell_kind(pos))) { usable = false; break; }
        }
        if (usable) {
            std::vector<std::string> keys;
            correlation_bucket_keys(outer.values, plan.outer_positions, keys);
            for (const auto& key : keys) {
                if (auto it = plan.buckets.find(key); it != plan.buckets.end())
                    candidates.insert(candidates.end(), it->second.begin(), it->second.end());
            }
            if (keys.size() > 1) {
                std::sort(candidates.begin(), candidates.end());
                candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());
            }
        }
        scan = &candidates;
    }

    result.columns = plan.columns;
    result.ok = true;
    const std::size_t n = scan ? scan->size() : plan.local.rows.size();
    for (std::size_t k = 0; k < n; ++k) {
        const auto& local_row = plan.local.rows[scan ? (*scan)[k] : k];
        if (!plan.where_text.empty()) {
            dottalk::TupleRow combined = combine_scopes(local_row, outer);
            PredicateState keep = PredicateState::True;
            if (plan.compiled) {
                const PredicateVerdict verdict =
                    evaluate_tuple_predicate(plan.compiled.get(), combined, plan.view_ctx);
                if (verdict.state == PredicateState::Error) { error = verdict.error; return false; }
                keep = verdict.state;
            } else if (!evaluate_sql_predicate(execution, plan.where_text, combined, runtime, keep, error)) {
                return false;
            }
            if (keep != PredicateState::True) continue;
        }
        if (first_match_only) {
            // EXISTS / NOT EXISTS read only whether a row came back, so the
            // first match is returned unprojected and the scan stops.
            result.rows.emplace_back();
            break;
        }
        dottalk::TupleRow projected;
        projected.columns = result.columns;
        projected.fragments = local_row.fragments;
        for (const std::size_t position : plan.projection) {
            projected.values.push_back(local_row.values[position]);
            projected.cell_kinds.push_back(local_row.cell_kind(position));
        }
        result.rows.push_back(std::move(projected));
    }
    result_out = &correlated_scratch;
    return true;
}

bool same_column_family(char left_raw, char right_raw) {
    const auto family = [](char raw) {
        const char type = static_cast<char>(std::toupper(static_cast<unsigned char>(raw)));
        if (type == 'C' || type == 'M') return 1;
        if (type == 'N' || type == 'F' || type == 'B' || type == 'Y' || type == 'I') return 2;
        if (type == 'D' || type == 'T') return 3;
        if (type == 'L') return 4;
        return 0;
    };
    return family(left_raw) != 0 && family(left_raw) == family(right_raw);
}

// OI-078 (2026-12-11, owner go): a WHERE holding a subquery may now combine it
// with other conditions -- `A AND EXISTS (...)`, `EXISTS (...) AND NOT EXISTS
// (...)`, `X IN (SELECT ...) OR Y = 1`, parentheses and NOT ( ... ) around
// such groups. The text is split at top-level OR, then at top-level AND (the
// AND of BETWEEN x AND y is not a split point), outside quotes and parentheses;
// each leaf is one subquery predicate (evaluate_single_subquery_predicate, the
// path that used to take the whole WHERE) or a plain condition. Leaves combine
// with SQL three-valued logic; leaves with no subquery are evaluated first so a
// FALSE (AND) or TRUE (OR) skips materializing the subquery.
bool evaluate_single_subquery_predicate(QueryExecution& execution, const std::string& raw,
                                        const dottalk::TupleRow& context,
                                        SubqueryRuntime& runtime,
                                        PredicateState& state,
                                        std::string& error);

// Split at every top-level occurrence of `kw` (AND or OR). For AND, the AND
// that closes a top-level BETWEEN is skipped.
std::vector<std::string> split_top_level_bool(const std::string& text, const char* kw) {
    std::vector<std::string> parts;
    const bool is_and = std::string(kw) == "AND";
    std::size_t start = 0, from = 0;
    while (true) {
        const std::size_t hit = find_kw(text, kw, from);
        if (hit == std::string::npos) break;
        if (is_and) {
            // Count top-level BETWEENs and ANDs in the current part; an odd
            // surplus of BETWEEN means this AND belongs to it.
            const std::string part = text.substr(start, hit - start);
            std::size_t betweens = 0, ands = 0, at = 0;
            while ((at = find_kw(part, "BETWEEN", at)) != std::string::npos) { ++betweens; at += 7; }
            at = 0;
            while ((at = find_kw(part, "AND", at)) != std::string::npos) { ++ands; at += 3; }
            if (betweens > ands) { from = hit + 3; continue; }
        }
        parts.push_back(trim(text.substr(start, hit - start)));
        start = from = hit + std::strlen(kw);
    }
    parts.push_back(trim(text.substr(start)));
    return parts;
}

// True when `text` is one parenthesized group "( ... )" that is not itself a
// subquery "(SELECT ...)".
bool wrapped_in_group(const std::string& text) {
    if (text.size() < 2 || text.front() != '(') return false;
    if (matching_paren(text, 0) != text.size() - 1) return false;
    return find_subquery_paren(text) != 0;
}

bool evaluate_sql_predicate(QueryExecution& execution, const std::string& raw,
                            const dottalk::TupleRow& context,
                            SubqueryRuntime& runtime,
                            PredicateState& state,
                            std::string& error) {
    const std::string text = trim(raw);
    if (find_subquery_paren(text) == std::string::npos) {
        return evaluate_single_subquery_predicate(execution, text, context, runtime, state, error);
    }
    for (const char* kw : {"OR", "AND"}) {
        const std::string split_key = std::string(kw) + '\x1f' + text;
        auto split_it = runtime.bool_splits.find(split_key);
        if (split_it == runtime.bool_splits.end())
            split_it = runtime.bool_splits.emplace(split_key, split_top_level_bool(text, kw)).first;
        const std::vector<std::string>& parts = split_it->second;
        if (parts.size() < 2) continue;
        const bool is_or = std::string(kw) == "OR";
        for (const auto& part : parts) {
            if (part.empty()) {
                error = std::string(sql_message(MessageId::SqlselEmptyConditionBeside)) + kw + sql_message(MessageId::SqlselIn, text);
                return false;
            }
        }
        // Plain leaves first, then the subquery leaves, in written order.
        std::vector<const std::string*> order;
        for (const auto& part : parts) if (find_subquery_paren(part) == std::string::npos) order.push_back(&part);
        for (const auto& part : parts) if (find_subquery_paren(part) != std::string::npos) order.push_back(&part);
        bool unknown = false;
        for (const std::string* part : order) {
            PredicateState leaf = PredicateState::Error;
            if (!evaluate_sql_predicate(execution, *part, context, runtime, leaf, error)) return false;
            if (leaf == PredicateState::Unknown) { unknown = true; continue; }
            if (is_or && leaf == PredicateState::True) { state = PredicateState::True; return true; }
            if (!is_or && leaf == PredicateState::False) { state = PredicateState::False; return true; }
        }
        state = unknown ? PredicateState::Unknown
                        : (is_or ? PredicateState::False : PredicateState::True);
        return true;
    }
    if (wrapped_in_group(text)) {
        return evaluate_sql_predicate(execution, text.substr(1, text.size() - 2), context, runtime,
                                      state, error);
    }
    // Case-insensitive "NOT" prefix, without upper-casing the whole text per row.
    if (text.size() > 3 && std::toupper(static_cast<unsigned char>(text[0])) == 'N' &&
        std::toupper(static_cast<unsigned char>(text[1])) == 'O' &&
        std::toupper(static_cast<unsigned char>(text[2])) == 'T' &&
        !(std::isalnum(static_cast<unsigned char>(text[3])) || text[3] == '_')) {
        const std::string rest = trim(text.substr(3));
        if (wrapped_in_group(rest)) {
            PredicateState inner = PredicateState::Error;
            if (!evaluate_sql_predicate(execution, rest, context, runtime, inner, error)) return false;
            state = inner == PredicateState::True ? PredicateState::False
                  : inner == PredicateState::False ? PredicateState::True : inner;
            return true;
        }
    }
    return evaluate_single_subquery_predicate(execution, text, context, runtime, state, error);
}

bool evaluate_single_subquery_predicate(QueryExecution& execution, const std::string& raw,
                                        const dottalk::TupleRow& context,
                                        SubqueryRuntime& runtime,
                                        PredicateState& state,
                                        std::string& error) {
    const std::string text = trim(raw);
    const std::size_t sub_open = find_subquery_paren(text);
    if (sub_open == std::string::npos) {
        auto program_it = runtime.plain_programs.find(text);
        if (program_it == runtime.plain_programs.end()) {
            auto compiled = dottalk::expr::compile_where(text);
            if (!compiled) {
                error = sql_message(MessageId::SqlselCouldNotCompilePredicate, text, compiled.error);
                return false;
            }
            program_it = runtime.plain_programs.emplace(text, std::move(compiled.program)).first;
        }
        const PredicateVerdict verdict =
            evaluate_tuple_predicate(program_it->second.get(), context, runtime.plain_views[text]);
        if (verdict.state == PredicateState::Error) {
            error = verdict.error;
            return false;
        }
        state = verdict.state;
        return true;
    }
    const std::size_t sub_close = matching_paren(text, sub_open);
    if (sub_close == std::string::npos || !trim(text.substr(sub_close + 1)).empty()) {
        error = sql_message(MessageId::SqlselSubqueryPredicateHasTrailingOrUnbalancedInput);
        return false;
    }
    const std::string sub_sql = trim(text.substr(sub_open + 1, sub_close - sub_open - 1));

    // FINDING 6 FIX (AIF-167, 2026-09-21): classify and validate the predicate
    // shape BEFORE materializing the subquery. The old order materialized
    // first, so a malformed prefix paid a full inner-table pass just to be
    // refused -- measured 1146 s and 2348 s on the 5.5M fixture to say no.
    // A refusal must cost microseconds. (The AND-conjoined residue noted here
    // until 2026-12-11 is gone: evaluate_sql_predicate splits AND/OR first.)
    const std::string prefix = trim(text.substr(0, sub_open));
    const std::string upper_prefix = up(prefix);
    enum class SubqKind { Exists, NotExists, In, NotIn, Scalar };
    SubqKind kind = SubqKind::Scalar;
    std::string left_token;
    std::string op;
    if (upper_prefix == "EXISTS") kind = SubqKind::Exists;
    else if (upper_prefix == "NOT EXISTS") kind = SubqKind::NotExists;
    else {
        const std::size_t in_pos = find_kw(prefix, "IN");
        if (in_pos != std::string::npos && in_pos + 2 == prefix.size()) {
            kind = SubqKind::In;
            left_token = trim(prefix.substr(0, in_pos));
            const std::size_t not_pos = find_kw(left_token, "NOT");
            if (not_pos != std::string::npos && not_pos + 3 == left_token.size()) {
                kind = SubqKind::NotIn;
                left_token = trim(left_token.substr(0, not_pos));
            }
        } else {
            // The operator is the one the prefix ENDS with, two-character
            // operators first (round B, 2026-12-11: `x >= (SELECT ...)` was
            // read as `x >` `=`, because the '=' of '>=' is found later).
            std::size_t op_pos = std::string::npos;
            for (const char* candidate : {"<=", ">=", "<>", "!=", "=", "<", ">"}) {
                const std::size_t len = std::strlen(candidate);
                if (prefix.size() >= len && prefix.compare(prefix.size() - len, len, candidate) == 0) {
                    op = candidate;
                    op_pos = prefix.size() - len;
                    break;
                }
            }
            if (op_pos == std::string::npos) {
                error = sql_message(MessageId::SqlselSubqueryPredicateMustBeExistsInOr);
                return false;
            }
            kind = SubqKind::Scalar;
            left_token = trim(prefix.substr(0, op_pos));
        }
    }

    std::size_t left_pos = 0;
    if (kind != SubqKind::Exists && kind != SubqKind::NotExists) {
        QueryResult context_result;
        context_result.columns = context.columns;
        if (!resolve_result_column(context_result, left_token, left_pos, error)) return false;
    }

    // FINDING 7 FIX: the materialized result arrives BY POINTER; a cache hit
    // no longer deep-copies thousands of TupleRows per outer row.
    QueryResult correlated_scratch;
    const QueryResult* subquery = nullptr;
    bool from_cache = false;
    if (!materialize_subquery(execution, sub_sql, context, runtime, subquery, correlated_scratch,
                              from_cache, error,
                              kind == SubqKind::Exists || kind == SubqKind::NotExists)) return false;

    if (kind == SubqKind::Exists || kind == SubqKind::NotExists) {
        const bool exists = !subquery->rows.empty();
        state = (kind == SubqKind::NotExists ? !exists : exists)
            ? PredicateState::True : PredicateState::False;
        return true;
    }

    if (kind == SubqKind::In || kind == SubqKind::NotIn) {
        const bool negate = (kind == SubqKind::NotIn);
        if (subquery->columns.size() != 1) {
            error = sql_message(MessageId::SqlselInSubqueryMustReturnExactlyOneColumn);
            return false;
        }
        if (!same_column_family(context.columns[left_pos].ftype, subquery->columns[0].ftype)) {
            error = sql_message(MessageId::SqlselInSubqueryComparesIncompatibleTypedColumns);
            return false;
        }
        // SQL three-valued IN (round B, 2026-12-11; found by the JOIN_SUBQUERY
        // oracle): no match against an answer that holds a NULL is UNKNOWN,
        // not FALSE, so NOT IN is UNKNOWN too; a NULL left side is UNKNOWN
        // unless the answer is empty. Until this change NOT IN skipped the
        // NULL and answered TRUE.
        bool found = false;
        bool answer_has_null = false;
        const bool left_null = dottalk::is_null_cell(context.cell_kind(left_pos));
        const bool approximate = column_is_approximate(context.columns[left_pos]) ||
                                 column_is_approximate(subquery->columns[0]);
        if (from_cache) {
            // FINDING 3 FIX: uncorrelated IN membership is a hash probe,
            // built once per subquery text -- the old linear walk paid the
            // whole list per miss (~5.5e9 compares in the aborted run).
            // in_probe_key preserves value_equal semantics exactly.
            auto& probe_set = runtime.in_sets[sub_sql];
            if (!runtime.in_set_null.count(sub_sql)) {
                bool has_null = false;
                for (const auto& row : subquery->rows) {
                    if (dottalk::is_null_cell(row.cell_kind(0))) { has_null = true; continue; }
                    probe_set.insert(in_probe_key(row.values[0], approximate));
                }
                runtime.in_set_null[sub_sql] = has_null;
            }
            answer_has_null = runtime.in_set_null[sub_sql];
            if (!left_null) found = probe_set.count(in_probe_key(context.values[left_pos], approximate)) != 0;
        } else {
            // Correlated: the result differs per outer row, so one linear
            // pass is already optimal -- no set to amortize.
            for (const auto& row : subquery->rows) {
                if (dottalk::is_null_cell(row.cell_kind(0))) { answer_has_null = true; continue; }
                if (!left_null && value_equal(context.values[left_pos], row.values[0], approximate)) { found = true; break; }
            }
        }
        if (found) {
            state = negate ? PredicateState::False : PredicateState::True;
        } else if (subquery->rows.empty()) {
            state = negate ? PredicateState::True : PredicateState::False;
        } else if (left_null || answer_has_null) {
            state = PredicateState::Unknown;
        } else {
            state = negate ? PredicateState::True : PredicateState::False;
        }
        return true;
    }

    if (subquery->columns.size() != 1 || subquery->rows.size() != 1) {
        error = sql_message(MessageId::SqlselScalarSubqueryMustReturnExactlyOneRow,
                std::to_string(subquery->rows.size()), std::to_string(subquery->columns.size()));
        return false;
    }
    if (!same_column_family(context.columns[left_pos].ftype, subquery->columns[0].ftype)) {
        error = sql_message(MessageId::SqlselScalarSubqueryComparesIncompatibleTypedColumns);
        return false;
    }
    dottalk::TupleRow comparison;
    comparison.columns = {
        {"__SQ_LEFT", -1, "__SQ_LEFT", context.columns[left_pos].ftype},
        {"__SQ_RIGHT", -1, "__SQ_RIGHT", subquery->columns[0].ftype}
    };
    comparison.columns.mut()[0].exact_digits = !column_is_approximate(context.columns[left_pos]);   // DQ-0250
    comparison.columns.mut()[1].exact_digits = !column_is_approximate(subquery->columns[0]);
    comparison.values = {context.values[left_pos], subquery->rows[0].values[0]};
    comparison.cell_kinds = {context.cell_kind(left_pos), subquery->rows[0].cell_kind(0)};
    auto compiled = dottalk::expr::compile_where("__SQ_LEFT " + op + " __SQ_RIGHT");
    if (!compiled) {
        error = sql_message(MessageId::SqlselCouldNotCompileScalarSubqueryComparison);
        return false;
    }
    const PredicateVerdict verdict = evaluate_tuple_predicate(compiled.program.get(), comparison);
    if (verdict.state == PredicateState::Error) {
        error = verdict.error;
        return false;
    }
    state = verdict.state;
    return true;
}

// The column type a projected expression produces. `view` (any source row)
// answers field types; without it a field reference and a character `+` fall
// back to their pre-2026-11-28 static answers.
char projected_expression_type(const dottalk::expr::Expr* expression,
                               const dottalk::expr::RecordView* view = nullptr) {
    using namespace dottalk::expr;
    // DQ-0116: a date-time moved by an INTERVAL is still a date-time.
    if (view) {
        try {
            if (interval_yields_datetime(*view, expression)) return 'T';
        } catch (const std::exception&) {
        }
    }
    if (const auto* arith = dynamic_cast<const Arith*>(expression)) {
        if (view && arith->is_character(*view)) return 'C';   // AIF-169 F1
        if (view) {
            try {
                if (arith->date_kind(*view) == Arith::DateArith::Date) return 'D';   // Q-D1
            } catch (const std::exception&) {
                // a refused date combination is reported when the row is evaluated
            }
        }
        return 'N';
    }
    if (dynamic_cast<const LitNumber*>(expression)) return 'N';
    if (dynamic_cast<const LitBool*>(expression) ||
        dynamic_cast<const Cmp*>(expression) ||
        dynamic_cast<const BoolBin*>(expression) ||
        dynamic_cast<const Not*>(expression) ||
        dynamic_cast<const IsNullTest*>(expression) ||
        dynamic_cast<const InList*>(expression) ||
        dynamic_cast<const Between*>(expression) ||
        dynamic_cast<const Like*>(expression)) return 'L';
    if (dynamic_cast<const LitDate*>(expression)) return 'D';
    if (dynamic_cast<const LitDateTime*>(expression)) return 'T';
    if (const auto* field = dynamic_cast<const FieldRef*>(expression)) {
        if (view && view->get_field_type) {
            if (const auto type = view->get_field_type(field->name)) {
                if (*type != ' ') return *type;
            }
        }
        return 'C';
    }
    // AIF-169 item 4: CASE takes its first branch's type, COALESCE its first
    // argument's. A later branch of another type is not reconciled (SQL would
    // refuse or coerce); the oracle battery keeps branches one type.
    if (const auto* case_expr = dynamic_cast<const CaseExpr*>(expression)) {
        if (!case_expr->arms.empty())
            return projected_expression_type(case_expr->arms.front().second.get(), view);
        if (case_expr->otherwise) return projected_expression_type(case_expr->otherwise.get(), view);
        return 'C';
    }
    if (const auto* call = dynamic_cast<const FunctionCall*>(expression)) {
        std::string name = call->name;
        for (char& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (name == "CTOD" || name == "DATEADD" || name == "DATE" || name == "TODAY" ||
            name == "GOMONTH") return 'D';
        if (name == "DATEDIFF") return 'N';
        if (name == "EMPTY" || name == "DELETED" || name == "ISNULL") return 'L';
        if ((name == "COALESCE" || name == "NVL" || name == "IFNULL") && !call->args.empty())
            return projected_expression_type(call->args.front().get(), view);
        static const char* const numeric[] = {"ROUND", "ABS", "INT", "VAL", "LEN", "LENGTH", "OCTET_LENGTH", "AT",
                                              "RAT", "MOD", "CEILING", "FLOOR", "SQRT",
                                              "ASC", "RECNO", "RECCOUNT"};
        for (const char* n : numeric) if (name == n) return 'N';
    }
    return 'C';
}

bool project_query_expressions(const std::string& select_list,
                               const QueryResult& source,
                               QueryResult& result,
                               std::string& error,
                               const TableRef* single_table = nullptr) {
    struct Plan {
        std::string label;
        std::optional<std::size_t> direct;
        std::unique_ptr<dottalk::expr::Expr> expression;
        char type = 'C';
        bool exact = false;   // DQ-0235: the printed digits are the value
    };
    if (trim(select_list) == "*") {
        result = source;
        return true;
    }
    std::vector<Plan> plans;
    for (const std::string& raw_item : split_csv(select_list)) {
        std::string expression_text = trim(raw_item);
        // TPC-DS gaps round 2 (Q23 Q62 Q99): `*` beside other items, and
        // `alias.*`, stand for the source columns (of that alias), in order.
        if (expression_text == "*" ||
            (expression_text.size() > 2 && expression_text.compare(expression_text.size() - 2, 2, ".*") == 0 &&
             is_identifier(expression_text.substr(0, expression_text.size() - 2)))) {
            const std::string qualifier = expression_text == "*"
                ? std::string() : up(expression_text.substr(0, expression_text.size() - 2)) + ".";
            const bool any_qualified = std::any_of(source.columns.begin(), source.columns.end(),
                [](const dottalk::TupleColumn& c) { return c.name.find('.') != std::string::npos; });
            std::size_t added = 0;
            for (std::size_t i = 0; i < source.columns.size(); ++i) {
                const std::string name = up(source.columns[i].name);
                if (!qualifier.empty() && any_qualified && name.compare(0, qualifier.size(), qualifier) != 0) continue;
                Plan plan;
                plan.label = source.columns[i].name;
                plan.direct = i;
                plan.type = source.columns[i].ftype;
                plans.push_back(std::move(plan));
                ++added;
            }
            if (added == 0) {
                error = "'" + expression_text + sql_message(MessageId::SqlselNamesNoColumnOfTheSource);
                return false;
            }
            continue;
        }
        std::string label = expression_text;
        const std::size_t as_pos = find_kw(expression_text, "AS");
        if (as_pos != std::string::npos) {
            label = trim(expression_text.substr(as_pos + 2));
            expression_text = trim(expression_text.substr(0, as_pos));
            if (!accept_select_alias(label)) {
                error = sql_message(MessageId::SqlselProjectionAliasMustBeAnIdentifier, label);
                return false;
            }
        }
        Plan plan;
        plan.label = label;
        // AIF-177: over ONE table, whose result columns carry no alias prefix,
        // `<alias>.<field>` or `<table>.<field>` names that table's field, as
        // SQL Server writes it (`SELECT Tbl1002.ID Col1005 FROM t Tbl1002`).
        // Any other qualifier is left as written and fails as before.
        if (single_table && is_bare_column(expression_text)) {
            const std::size_t dot = expression_text.find('.');
            if (dot != std::string::npos) {
                const std::string qualifier = expression_text.substr(0, dot);
                if (up(qualifier) == up(single_table->alias) || up(qualifier) == up(single_table->name)) {
                    std::size_t probe = 0;
                    std::string ignored;
                    if (!resolve_result_column(source, expression_text, probe, ignored))
                        expression_text = expression_text.substr(dot + 1);
                }
            }
        }
        if (is_bare_column(expression_text)) {
            std::size_t position = 0;
            if (!resolve_result_column(source, expression_text, position, error, single_table)) return false;
            plan.direct = position;
            if (as_pos == std::string::npos) plan.label = source.columns[position].name;
            plan.type = source.columns[position].ftype;
        } else {
            auto compiled = dottalk::expr::compile_where(expression_text);
            if (!compiled) {
                error = sql_message(MessageId::SqlselCouldNotCompileProjectionExpression, expression_text, compiled.error);
                return false;
            }
            // Qualifier fix (2026-12-12): a qualified name inside an
            // expression must name a source column, as a bare one must
            // above. The numeric read of a missing field yields no value
            // rather than an error, so `zzz.CUST_ID + 1` printed 1 per row.
            std::vector<std::string> referenced;
            if (collect_predicate_fields(compiled.program.get(), referenced)) {
                for (const std::string& name : referenced) {
                    if (name.find('.') == std::string::npos) continue;
                    std::size_t probe = 0;
                    if (!resolve_result_column(source, name, probe, error, single_table)) return false;
                }
            }
            plan.type = projected_expression_type(compiled.program.get());
            plan.expression = std::move(compiled.program);
        }
        plans.push_back(std::move(plan));
    }
    if (plans.empty()) {
        error = sql_message(MessageId::SqlselTheSelectListIsEmpty);
        return false;
    }

    // AIF-169 F1 + item 4: an expression's column type can depend on field
    // types (character `+`, COALESCE(field, ...), CASE ... THEN field), which a
    // TupleRow view answers from the source columns; any row will do.
    // Round C (2026-12-11, TPC-H Q22): over ONE table the source columns carry
    // no alias, so `SUBSTR(c.c_phone, 1, 2)` found no `c.c_phone`. Expressions
    // are evaluated against a row whose columns answer to `alias.field` as
    // well as `field`, as the single-table WHERE scan already does.
    const bool requalify = single_table &&
        std::any_of(plans.begin(), plans.end(), [](const Plan& plan) { return !plan.direct; }) &&
        std::none_of(source.columns.begin(), source.columns.end(),
                     [](const dottalk::TupleColumn& c) { return c.name.find('.') != std::string::npos; });
    dottalk::TupleRow qualified_row;
    if (requalify) {
        qualified_row.columns = source.columns;
        for (auto& column : qualified_row.columns.mut()) {
            if (column.field.empty()) column.field = column.name;
            column.name = single_table->alias + "." + column.field;
        }
    }
    const auto view_row = [&](const dottalk::TupleRow& row) -> const dottalk::TupleRow& {
        if (!requalify) return row;
        qualified_row.values = row.values;
        qualified_row.cell_kinds = row.cell_kinds;
        qualified_row.fragments = row.fragments;
        return qualified_row;
    };
    // Unknown-name fix B: every name in an expression must be a source
    // column, as a bare one must above; `NOSUCH + 1` printed 1 per row.
    for (const Plan& plan : plans) {
        if (!plan.expression) continue;
        const auto unknown = unknown_name_in_layout(plan.expression.get(),
                                                    requalify ? qualified_row.columns.get() : source.columns.get());
        if (!unknown) continue;
        std::size_t probe = 0;
        if (single_table || resolve_result_column(source, *unknown, probe, error, single_table))
            error = single_table
                ? sql_message(MessageId::SqlselColumn, *unknown, single_table->name)
                : sql_message(MessageId::SqlselTheSource, *unknown);
        return false;
    }
    if (!source.rows.empty()) {
        dottalk::exprglue::TupleViewContext typing_view_ctx;
        const dottalk::expr::RecordView& typing_view = typing_view_ctx.view_for(view_row(source.rows.front()));
        for (Plan& plan : plans) {
            if (plan.expression) {
                plan.type = projected_expression_type(plan.expression.get(), &typing_view);
                plan.exact = plan.type == 'N' &&
                             dottalk::expr::exact_number_type(typing_view, plan.expression.get());
            }
        }
    }

    result.ok = true;
    for (const Plan& plan : plans) {
        if (plan.direct) {
            // TPC-DS gaps round 2 (Q45): a column passed through keeps its
            // width and decimals, so SUM over it (a joined query with a
            // subquery in WHERE) keeps 50.54 instead of printing 51.
            dottalk::TupleColumn column = source.columns[*plan.direct];
            column.name = plan.label;
            column.field = plan.label;
            column.area_slot = -1;
            result.columns.push_back(std::move(column));
            continue;
        }
        result.columns.push_back({plan.label, -1, plan.label, plan.type, 0, 0});
        result.columns.mut().back().exact_digits = plan.exact;
    }
    // PERF-1a: build the view only when some select-list item is an
    // expression -- an all-direct projection was paying three row copies per
    // row for a view nothing read. When needed, one context serves the loop.
    const bool needs_view = std::any_of(plans.begin(), plans.end(),
        [](const Plan& plan) { return !plan.direct; });
    dottalk::exprglue::TupleViewContext projection_view_ctx;
    for (const auto& source_row : source.rows) {
        if (sqlsel::interrupt::should_stop()) break;   // DQ-0051 check point
        dottalk::TupleRow projected;
        projected.columns = result.columns;
        projected.fragments = source_row.fragments;
        const dottalk::expr::RecordView* view =
            needs_view ? &projection_view_ctx.view_for(view_row(source_row)) : nullptr;
        for (const Plan& plan : plans) {
            if (plan.direct) {
                projected.values.push_back(source_row.values[*plan.direct]);
                projected.cell_kinds.push_back(source_row.cell_kind(*plan.direct));
                continue;
            }
            try {
                projected.values.push_back(trim(plan.expression->evalString(*view)));
                projected.cell_kinds.push_back(dottalk::TupleCellKind::Present);
            } catch (const dottalk::exprglue::ProducedAbsentCellAccess&) {
                projected.values.emplace_back();
                projected.cell_kinds.push_back(dottalk::TupleCellKind::ProducedAbsent);
            } catch (const dottalk::expr::SqlNull&) {   // AIF-169 item 4
                projected.values.emplace_back();
                projected.cell_kinds.push_back(dottalk::TupleCellKind::Null);
            } catch (const std::exception& ex) {
                error = sql_message(MessageId::SqlselProjectionEvaluationFailedFor, plan.label, ex.what());
                return false;
            }
        }
        result.rows.push_back(std::move(projected));
    }
    return true;
}

bool execute_expression_projection(QueryExecution& execution, const std::string& tail,
                                   const std::string& select_list,
                                   bool select_distinct,
                                   QueryResult* result_out) {
    const std::size_t from_pos = find_kw(tail, "FROM");
    const std::size_t order_pos = find_kw(tail, "ORDER", from_pos + 4);
    const std::size_t limit_pos = find_kw(tail, "LIMIT", from_pos + 4);
    std::size_t source_end = tail.size();
    if (order_pos != std::string::npos) source_end = std::min(source_end, order_pos);
    if (limit_pos != std::string::npos) source_end = std::min(source_end, limit_pos);
    const std::string source_query = "SELECT * " + tail.substr(from_pos, source_end - from_pos);
    QueryResult source;
    if (!execute_select_term(execution, source_query, &source) || !source.ok) return true;

    // AIF-177: the one FROM table (no JOIN, no comma), so a column qualified
    // by its alias or name resolves against the unprefixed single-table source.
    std::optional<TableRef> single_table;
    {
        std::size_t from_end = source_end;
        for (const char* kw : {"WHERE", "GROUP", "HAVING"}) {
            const std::size_t at = find_kw(tail, kw, from_pos + 4);
            if (at != std::string::npos) from_end = std::min(from_end, at);
        }
        const std::string from_text = trim(tail.substr(from_pos + 4, from_end - from_pos - 4));
        TableRef ref;
        std::string ref_error;
        if (find_kw(from_text, "JOIN") == std::string::npos && from_text.find(',') == std::string::npos &&
            parse_table_ref(from_text, ref, ref_error)) single_table = ref;
    }
    QueryResult result;
    std::string error;
    if (!project_query_expressions(select_list, source, result, error, single_table ? &*single_table : nullptr)) {
        diagnostic(execution, DiagnosticCode::Syntax) << "SQLSEL: " << error << ".\n";
        return true;
    }
    if (select_distinct) {
        const std::size_t before = result.rows.size();
        distinct_rows(result.rows);
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselDistinctReducedRowSToRowS, before, result.rows.size());
    }

    // ORDER BY items: typed multi-key sort through the shared sorter
    // (2026-12-10 round). LIMIT is read first so the sort can stop at Top-N.
    long long order_top_n = -1;
    if (limit_pos != std::string::npos && !select_distinct) {
        const std::string limit_text = trim(tail.substr(limit_pos + 5));
        try {
            std::size_t used = 0;
            const long long n = std::stoll(limit_text, &used);
            if (used == limit_text.size() && n >= 0) order_top_n = n;
        } catch (...) {}
    }
    if (order_pos != std::string::npos) {
        const std::size_t end = limit_pos != std::string::npos && limit_pos > order_pos
            ? limit_pos : tail.size();
        std::string text = trim(tail.substr(order_pos + 5, end - order_pos - 5));
        if (find_kw(text, "BY") != 0) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselExpectedOrderByResultColumnResultColumn);
            return true;
        }
        text = trim(text.substr(2));
        std::vector<OrderItemText> order;
        std::string failed_item, modifier_error;
        if (!parse_order_list(text, order, modifier_error, &failed_item)) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselInvalidOrderByItem2,
                failed_item, (modifier_error.empty() ? "" : " -- " + modifier_error));
            return true;
        }
        const TableRef* const order_table = single_table ? &*single_table : nullptr;
        map_order_keys_to_select_items(select_list, result, order, order_table);
        // TPC-DS gaps round 2 (Q65, Q73): a key the select list does not
        // carry at all is projected beside it as a hidden column, sorted on,
        // then dropped. Without DISTINCT every result row is one source row,
        // so the hidden value belongs to the row it sorts. With DISTINCT, SQL
        // requires the key in the select list, and the refusal stands.
        const std::size_t visible_columns = result.columns.size();
        if (!select_distinct) {
            std::string hidden_list;
            std::size_t hidden_count = 0;
            for (auto& key : order) {
                std::size_t position = 0;
                std::string ignored;
                if (resolve_order_key(result, key.key, position, ignored, order_table)) continue;
                const std::string name = "__ORD" + std::to_string(++hidden_count);
                hidden_list += ", " + key.key + " AS " + name;
                key.key = name;
            }
            if (hidden_count > 0) {
                QueryResult wide;
                std::string wide_error;
                if (!project_query_expressions(select_list + hidden_list, source, wide, wide_error,
                                               single_table ? &*single_table : nullptr)) {
                    diagnostic(execution, DiagnosticCode::UnknownColumn) << "SQLSEL: ORDER BY " << wide_error << ".\n";
                    return true;
                }
                result = std::move(wide);
            }
        }
        if (!sort_query_result(result, order, order_top_n, error, order_table)) {
            diagnostic(execution, DiagnosticCode::UnknownColumn) << "SQLSEL: ORDER BY " << error << ".\n";
            return true;
        }
        if (result.columns.size() > visible_columns) {
            result.columns.resize(visible_columns);
            for (auto& row : result.rows) {
                row.columns = result.columns;
                row.values.resize(visible_columns);
                row.cell_kinds.resize(visible_columns);
            }
        }
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselOrderByResultColumnSMaterializedSort, order.size(), result.rows.size());
    }

    long long limit_n = -1;
    if (limit_pos != std::string::npos) {
        const std::string limit_text = trim(tail.substr(limit_pos + 5));
        try {
            std::size_t used = 0;
            limit_n = std::stoll(limit_text, &used);
            if (used != limit_text.size() || limit_n < 0) throw std::invalid_argument("bad");
        } catch (...) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselLimitExpectsANonNegativeIntegerGot, limit_text);
            return true;
        }
    }
    const std::size_t before_limit = result.rows.size();
    if (limit_n >= 0 && result.rows.size() > static_cast<std::size_t>(limit_n)) {
        result.rows.resize(static_cast<std::size_t>(limit_n));
    }
    diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselExpressionProjectionEvaluatedTypedTuplerowSourceRow, source.rows.size());
    if (result_out) *result_out = std::move(result);
    else emit_query_result(execution, result);
    if (limit_n >= 0 && before_limit > static_cast<std::size_t>(limit_n)) {
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselLimitReachedMoreRowSAvailable,
                (before_limit - static_cast<std::size_t>(limit_n)));
    }
    return true;
}

// The most decimals any row of one column shows, at least `decimals` and at
// most `cap`. For a column whose declared decimals do not say: a computed
// value, or a B (double) field. A NULL or blank cell shows none.
int shown_decimals(const std::vector<dottalk::TupleRow>& rows, std::size_t position,
                   int decimals, std::size_t cap) {
    for (const auto& row : rows) {
        if (position >= row.values.size()) continue;
        const std::string& v = row.values[position];
        const std::size_t dot = v.find('.');
        if (dot == std::string::npos) continue;
        std::size_t end = v.size();
        while (end > dot + 1 && v[end - 1] == ' ') --end;
        decimals = std::max(decimals, static_cast<int>(std::min<std::size_t>(end - dot - 1, cap)));
    }
    return decimals;
}

// DQ-0233: a B (double) field declares 0 decimals, which says nothing about
// its values (field_codec.cpp prints a double with up to 10). SUM and AVG
// over it were rounded to a whole number and to 2 decimals.
constexpr std::size_t kDoubleTextDecimals = 10;

bool is_double_column(const dottalk::TupleColumn& column) {
    return column.ftype == 'B' || column.ftype == 'b';
}

// DQ-0235 step 2: SUM and AVG add this column's decimal digits. N, Y and I
// fields and exact expressions; F, B and numbers printed from a double add as
// doubles (rules 1 and 4).
bool column_sums_exactly(const dottalk::TupleColumn& column) {
    const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(column.ftype)));
    return (t == 'N' || t == 'Y' || t == 'I') && !dottalk::column_text_from_double(column);
}

// One value of such a column. A cell that is a number in another spelling
// (1e5) is read at 15 digits; one that is no number throws, as std::stod did.
dottalk::expr::ExactDecimal exact_cell(const std::string& raw) {
    dottalk::expr::ExactDecimal d;
    if (!dottalk::expr::parse_exact_decimal(raw, d) && !dottalk::expr::exact_from_double(std::stod(raw), d))
        throw dottalk::expr::ExactOverflow();
    return d;
}

// The decimals an aggregate over this column keeps: the declared ones, or for
// a B field the ones its values show (AVG at least 6, as AVG over a computed
// value and AVG(...) OVER print).
int aggregate_source_decimals(const QueryResult& source, std::size_t position, AggregateKind kind) {
    const auto& column = source.columns[position];
    if (!is_double_column(column) || (kind != AggregateKind::Sum && kind != AggregateKind::Avg)) {
        return column.fdec;
    }
    return shown_decimals(source.rows, position,
                          std::max(kind == AggregateKind::Avg ? 6 : 0, static_cast<int>(column.fdec)),
                          kDoubleTextDecimals);
}

std::string format_aggregate_number(double value, int decimals) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(std::max(0, decimals)) << value;
    return out.str();
}

bool replace_ci_all(std::string& text,
                    const std::string& needle,
                    const std::string& replacement) {
    if (needle.empty()) return false;
    bool changed = false;
    // Whole names only (round A, 2026-12-11): an alias `s` used to replace
    // the S of SUM(AMT) in HAVING SUM(AMT) > ..., leaving "unknown field".
    const auto ident = [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '.';
    };
    for (std::size_t pos = 0;;) {
        const std::string upper_text = up(text);
        const std::size_t hit = upper_text.find(up(needle), pos);
        if (hit == std::string::npos) break;
        const std::size_t after = hit + needle.size();
        const bool starts_word = !ident(needle.front()) || hit == 0 || !ident(text[hit - 1]);
        const bool ends_word = !ident(needle.back()) || after >= text.size() || !ident(text[after]);
        if (!starts_word || !ends_word) { pos = hit + 1; continue; }
        text.replace(hit, needle.size(), replacement);
        pos = hit + replacement.size();
        changed = true;
    }
    return changed;
}

std::string aggregate_source_list(QueryExecution& execution, const std::string& from_clause,
                                  const std::string& statement_text) {
    const std::string all = "*";
    if (!execution.relations.empty() || !execution.pending_relations.empty()) return all;   // round C
    if (from_clause.find(',') != std::string::npos ||
        from_clause.find('(') != std::string::npos) return all;
    std::unordered_set<std::string> names;
    if (!statement_field_references(statement_text, names)) return all;
    static const std::unordered_set<std::string> join_sql_words{
        "SELECT", "FROM", "WHERE", "GROUP", "ORDER", "BY", "HAVING", "LIMIT", "AS", "JOIN",
        "ON", "AND", "OR", "NOT", "DISTINCT", "ALL", "UNION", "INTERSECT", "EXCEPT", "IN",
        "IS", "NULL", "LIKE", "BETWEEN", "CASE", "WHEN", "THEN", "ELSE", "END", "EXISTS",
        "ASC", "DESC", "NULLS", "FIRST", "LAST", "INNER", "LEFT", "RIGHT", "FULL", "OUTER",
        "CROSS", "USING", "NATURAL", "TOP", "OFFSET", "WITH"};
    if (find_kw(from_clause, "JOIN") != std::string::npos) {
        // SPEED ROUND 5, step 3: a join source carries only the fields the
        // statement names, as `alias.field` in FROM order -- exactly the
        // columns (names and metadata) `*` would have produced for them.
        // Every field whose short name the statement uses is kept in EVERY
        // table, so a name that was ambiguous under `*` stays ambiguous.
        // Any doubt keeps `*`.
        TableRef first;
        std::vector<MultiJoinStage> stages;
        std::string parse_error;
        if (!parse_multi_join_clause(from_clause, first, stages, parse_error, 1)) return all;
        std::vector<TableRef> tables{first};
        for (const auto& st : stages) tables.push_back(st.table);
        std::string list;
        std::size_t kept = 0, total = 0;
        for (const auto& table : tables) {
            if (!is_bare_column(table.alias)) return all;
            xbase::DbArea* area = nullptr;
            try {
                area = execution.context.resolve_table ? execution.context.resolve_table(table.name) : nullptr;
            } catch (...) { return all; }
            if (!area || !area->isOpen()) return all;
            for (const auto& fd : area->fields()) {
                ++total;
                const std::string upname = up(fd.name);
                if (!names.count(upname)) continue;
                if (join_sql_words.count(upname) || !is_bare_column(fd.name)) return all;
                if (!list.empty()) list += ", ";
                list += table.alias + "." + fd.name;
                ++kept;
            }
        }
        if (kept == 0 || kept == total) return all;
        return list;
    }
    const std::string trimmed = trim(from_clause);
    const std::size_t sp = trimmed.find_first_of(" \t");
    const std::string table_word = sp == std::string::npos ? trimmed : trimmed.substr(0, sp);
    xbase::DbArea* area = nullptr;
    try {
        area = execution.context.resolve_table ? execution.context.resolve_table(table_word) : nullptr;
    } catch (...) { return all; }
    if (!area || !area->isOpen()) return all;
    static const std::unordered_set<std::string> sql_words{
        "SELECT", "FROM", "WHERE", "GROUP", "ORDER", "BY", "HAVING", "LIMIT", "AS", "JOIN",
        "ON", "AND", "OR", "NOT", "DISTINCT", "ALL", "UNION", "INTERSECT", "EXCEPT", "IN",
        "IS", "NULL", "LIKE", "BETWEEN", "CASE", "WHEN", "THEN", "ELSE", "END", "EXISTS",
        "ASC", "DESC", "NULLS", "FIRST", "LAST", "INNER", "LEFT", "RIGHT", "FULL", "OUTER",
        "CROSS", "USING", "NATURAL", "TOP", "OFFSET", "WITH"};
    std::string list;
    std::size_t kept = 0, total = 0;
    for (const auto& fd : area->fields()) {
        ++total;
        const std::string upname = up(fd.name);
        if (!names.count(upname)) continue;
        if (sql_words.count(upname) || !is_bare_column(fd.name)) return all;
        if (!list.empty()) list += ", ";
        list += fd.name;
        ++kept;
    }
    if (kept == 0 || kept == total) return all;
    return list;
}

// SPEED ROUND 5, step 4: a prepared numeric aggregate argument. When an
// argument is pure arithmetic (+ - * /) over numeric literals and fields of a
// numeric type (N F I B Y), the generic evaluator re-derives every operand's
// type on every row (date? character? logical?) before it multiplies two
// numbers. Those answers depend on the layout, not the row, so they are
// settled once here, and a row is computed directly: a field reads as
// to_number(trim(text)), blank or unparsable reads 0 (the generic path's
// value_or(0.0)), and the result is std::to_string of the value
// -- byte for byte what Arith::evalString returns for numeric operands. A row
// whose fields are not all present cells (NULL, outer-join absent), or that
// divides by 0 or a blank, goes to the generic evaluator, which owns those rules.
// DQ-0235 step 2: when every operand is exact (exact_number_type), the row is
// worked out in decimal digits instead, and its text is exact_number_text's:
// at least six decimals, more when the value has them.
struct PreparedNumeric {
    struct Node { int kind = 0; dottalk::expr::ExactDecimal digits; double literal = 0.0; std::size_t pos = 0; int lhs = -1, rhs = -1; dottalk::expr::ArithOp op{}; };
    // kind: 0 literal, 1 field, 2 arith
    std::vector<Node> nodes;
    std::vector<std::size_t> fields;
    int root = -1;

    int add(const dottalk::expr::Expr* e, const dottalk::TupleRow& layout, const dottalk::exprglue::CiIndex& index) {
        using namespace dottalk::expr;
        if (const auto* n = dynamic_cast<const LitNumber*>(e)) {
            Node node; node.kind = 0; node.literal = n->v;
            if (exact && !parse_exact_decimal(n->text, node.digits)) return -1;
            nodes.push_back(node);
            return static_cast<int>(nodes.size() - 1);
        }
        if (const auto* f = dynamic_cast<const FieldRef*>(e)) {
            const std::string& name = f->name;
            if (name.find('(') != std::string::npos || iequals(name, "RECNO") || iequals(name, "DELETED") ||
                iequals(name, "RECCOUNT")) return -1;
            const auto pos = index.find(name);
            if (!pos) return -1;
            const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(layout.columns[*pos].ftype)));
            if (t != 'N' && t != 'F' && t != 'I' && t != 'B' && t != 'Y') return -1;
            Node node; node.kind = 1; node.pos = *pos;
            nodes.push_back(node);
            fields.push_back(*pos);
            return static_cast<int>(nodes.size() - 1);
        }
        if (const auto* a = dynamic_cast<const Arith*>(e)) {
            const int l = add(a->lhs.get(), layout, index);
            if (l < 0) return -1;
            const int r = add(a->rhs.get(), layout, index);
            if (r < 0) return -1;
            Node node; node.kind = 2; node.lhs = l; node.rhs = r; node.op = a->op;
            nodes.push_back(node);
            return static_cast<int>(nodes.size() - 1);
        }
        return -1;
    }
    bool exact = false;
    bool prepare(const dottalk::expr::Expr* e, const dottalk::TupleRow& layout, bool exact_digits) {
        if (!dynamic_cast<const dottalk::expr::Arith*>(e)) return false;
        exact = exact_digits;
        const dottalk::exprglue::CiIndex index(layout);
        root = add(e, layout, index);
        return root >= 0;
    }
    double eval(int i, const dottalk::TupleRow& row) const {
        const Node& n = nodes[static_cast<std::size_t>(i)];
        if (n.kind == 0) return n.literal;
        if (n.kind == 1) {
            std::string_view v(row.values[n.pos]);
            while (!v.empty() && std::isspace(static_cast<unsigned char>(v.back()))) v.remove_suffix(1);
            return dottalk::expr::to_number(v).value_or(0.0);
        }
        const double L = eval(n.lhs, row), R = eval(n.rhs, row);
        switch (n.op) {
            case dottalk::expr::ArithOp::Add: return L + R;
            case dottalk::expr::ArithOp::Sub: return L - R;
            case dottalk::expr::ArithOp::Mul: return L * R;
            case dottalk::expr::ArithOp::Div:
                if (R != 0.0) return L / R;
                if (dottalk::expr::div0_gives_zero()) return 0.0;
                throw dottalk::expr::DivideByZero();
        }
        return 0.0;
    }
    // False: a field is neither a plain number nor blank (blank reads 0).
    bool eval_exact(int i, const dottalk::TupleRow& row, dottalk::expr::ExactDecimal& out) const {
        const Node& n = nodes[static_cast<std::size_t>(i)];
        if (n.kind == 0) { out = n.digits; return true; }
        if (n.kind == 1) {
            const std::string& v = row.values[n.pos];
            if (dottalk::expr::parse_exact_decimal(v, out)) return true;
            out = dottalk::expr::ExactDecimal{};
            return v.find_first_not_of(' ') == std::string::npos;
        }
        dottalk::expr::ExactDecimal l, r;
        if (!eval_exact(n.lhs, row, l) || !eval_exact(n.rhs, row, r)) return false;
        out = n.op == dottalk::expr::ArithOp::Add ? dottalk::expr::exact_add(l, r)
            : n.op == dottalk::expr::ArithOp::Sub ? dottalk::expr::exact_sub(l, r)
                                                  : dottalk::expr::exact_mul(l, r);
        return true;
    }
    // False: this row needs the generic evaluator.
    bool row_value(const dottalk::TupleRow& row, std::string& out) const {
        for (const std::size_t p : fields)
            if (row.cell_kind(p) != dottalk::TupleCellKind::Present) return false;
        if (exact) {
            dottalk::expr::ExactDecimal d;
            if (!eval_exact(root, row, d)) return false;
            out = dottalk::expr::exact_to_text(d, 6);
            return true;
        }
        try {
            out = std::to_string(eval(root, row));
        } catch (const dottalk::expr::DivideByZero&) { return false; }
        return true;
    }
};

// COLUMNAR C2b-2 (2026-12-19 PT, ruling C2b-a option B, second step): a plain
// aggregate statement -- COUNT(*), and COUNT / SUM / AVG / MIN / MAX of a
// bare N or F field (COUNT / MIN / MAX of a D field), one table, no GROUP BY,
// HAVING, ORDER BY, LIMIT or DISTINCT -- is answered from a FRESH column copy
// (.xcol) when the copy decides the WHERE for every block: a block whose
// min/max make the WHERE false for every row is passed over, one that makes
// it true for every row is read from the copy's values; any block left
// undecided sends the WHOLE statement to the row path (ruling C2b-d), as does
// anything else this does not cover. The answer is the row path's by
// construction (ruling C2b-d, identical answers):
//   - deleted rows never count (SQLSEL never reads them);
//   - NULL cells are counted apart, a blank cell is checked on its record
//     (a cell the copy holds as status 2 that is not blank -- '1e5' -- sends
//     the statement back to the row path);
//   - SUM / AVG of an N field (and of + - * over N fields and numbers) add
//     whole numbers at the field's scale, the row path's exact digits
//     (DQ-0235 step 3); of an F field they add the stored doubles in record
//     order, which are the doubles std::stod reads from the same text;
//   - MIN / MAX keep the FIRST record holding the extreme (value_less is a
//     numeric compare for these texts; D compares as its YYYYMMDD number) and
//     print that record's own text, as the row path does.
// CLI only (ruling C2b-e): the ODBC driver's build has no column copy reader.
struct XcolAggregateItem {
    std::size_t nulls = 0, blanks = 0, value_count = 0;
    double sum = 0.0;
    dottalk::expr::ExactDecimal total;   // SUM / AVG of exact values (DQ-0235)
    std::string chosen;   // MIN / MAX: the text of the chosen record
};
struct XcolAggregate {
    bool used = false;
    std::uint64_t rows = 0;
    std::uint32_t blocks = 0, skipped = 0, undecided = 0;
    std::uint32_t dirty = 0;      // C3b: blocks changed since the copy, read from the table
    std::uint64_t new_rows = 0;   // C3b: rows past the copy's end, read from the table
    std::vector<XcolAggregateItem> items;
    // CG-2 (DQ-0246): GROUP BY answered from the copy. One entry per group in
    // first-appearance (record) order, as the row path files them: the key
    // cells as the row path reads them from the group's first record, and
    // that group's counts and sums. Empty when there is no GROUP BY.
    struct Group {
        std::vector<std::string> key_values;
        std::vector<dottalk::TupleCellKind> key_kinds;
        std::uint64_t rows = 0;
        std::vector<XcolAggregateItem> items;
    };
    bool grouped = false;
    std::vector<Group> groups;
};

#ifndef SQLSEL_CORE_ONLY
// C2b-3 (2026-12-19 PT): DOTTALK_XCOL_UNDECIDED=0 restores the C2b-2 rule (an
// undecided block sends the whole statement to the rows), for measuring.
bool xcol_undecided_enabled() {
    static const bool on = [] {
        const char* v = std::getenv("DOTTALK_XCOL_UNDECIDED");
        return !(v && (std::string(v) == "0" || up(v) == "OFF"));
    }();
    return on;
}

// CG-2 (DQ-0246, 2026-12-22 PT): GROUP BY from the copy. Ruling CG-e: past
// 10,000 groups the statement goes to the rows. DOTTALK_XCOL_GROUP=0 sends
// every GROUP BY to the rows, as before CG-2.
constexpr std::size_t kXcolGroupLimit = 10000;
bool xcol_group_enabled() {
    static const bool on = [] {
        const char* v = std::getenv("DOTTALK_XCOL_GROUP");
        return !(v && (std::string(v) == "0" || up(v) == "OFF"));
    }();
    return on;
}

// The trace text for an aggregate the column copy answered, shared by the
// aggregate path and the lone COUNT(*) path (columnar demo round, 2026-12-20 PT).
std::string xcol_aggregate_used_text(const XcolAggregate& xagg) {
    std::string line = sql_message(MessageId::SqlselReadFromTheColumnCopyOfBlocks,
                std::to_string(xagg.skipped), std::to_string(xagg.blocks));
    if (xagg.undecided > 0)
        line += ", " + std::to_string(xagg.undecided) + sql_message(MessageId::SqlselDecidedRowByRow);
    if (xagg.grouped)   // CG-2
        line += ", " + std::to_string(xagg.groups.size()) + sql_message(MessageId::SqlselGroupS);
    if (xagg.dirty > 0 || xagg.new_rows > 0)   // C3b
        line += "; " + std::to_string(xagg.dirty) + sql_message(MessageId::SqlselChangedBlockSAndNewRowS, std::to_string(xagg.new_rows));
    if (xagg.blocks > 0 && static_cast<std::uint64_t>(xagg.dirty) * 4 > xagg.blocks)   // ruling C3-f
        line += sql_message(MessageId::SqlselMergecolSuggested);
    return line + ")";
}

bool try_xcol_aggregate(QueryExecution& execution, const std::string& from_clause,
                        const std::string& where_text, const std::vector<AggregateItem>& items,
                        XcolAggregate& out, QueryResult& source, std::string& why,
                        const std::string& group_text = std::string{}) {
    out = XcolAggregate{};
    if (!execution.cli) { why = sql_message(MessageId::SqlselNoCliSession); return false; }
    if (!cli::xcol::skip_enabled()) { why = "SET COLUMNAR OFF"; return false; }
    if (execution.parallel_workers >= 2) { why = sql_message(MessageId::SqlselSetParallelIsOn); return false; }
    if (from_clause.find_first_of(",()") != std::string::npos) { why = sql_message(MessageId::SqlselNotOneTable); return false; }
    TableRef table;
    std::string parse_error;
    if (!parse_table_ref(from_clause, table, parse_error)) { why = sql_message(MessageId::SqlselNotOneTable); return false; }
    if (execution.is_relation(table.name)) { why = sql_message(MessageId::SqlselADerivedTable); return false; }
    xbase::DbArea* area = execution.resolve(table.name);
    if (!area) { why = sql_message(MessageId::SqlselTableNotOpen2); return false; }
    table.area = area;
    if (table_has_staged_changes(area)) { why = sql_message(MessageId::SqlselThisTransactionHasStagedRows); return false; }

    // Each item: COUNT(*) or a plain aggregate of a bare N/F (D: COUNT/MIN/MAX) field.
    std::vector<int> fields;                 // distinct 1-based fields read from the copy
    std::vector<std::size_t> item_col(items.size(), 0);
    std::vector<char> col_type;
    std::vector<char> plain_field;           // CG-1: read by a plain item (counted per field)
    // CG-1 (DQ-0245, ruling CG-a): SUM / AVG of + - * / over N/F fields and
    // numbers, computed per block by the shared batch evaluator.
    std::vector<int> item_expr(items.size(), -1);
    std::vector<dottalk::expr::BatchNumeric> exprs;
    // CG-2 (DQ-0246, ruling CG-a): GROUP BY keys are bare fields of this
    // table (N, F, D or C), read from the copy. Anything else -- an
    // expression, a select alias, another type -- goes to the rows.
    std::vector<std::size_t> key_col;        // index into fields
    const auto add_field = [&](int f1, char t, char plain) {
        const auto at = std::find(fields.begin(), fields.end(), f1);
        if (at != fields.end()) {
            if (plain) plain_field[static_cast<std::size_t>(at - fields.begin())] = 1;
            return static_cast<std::size_t>(at - fields.begin());
        }
        fields.push_back(f1); col_type.push_back(t); plain_field.push_back(plain);
        return fields.size() - 1;
    };
    const auto bare_field = [&](std::string name) -> std::optional<std::size_t> {
        name = trim(name);
        if (!is_bare_column(name)) return std::nullopt;
        if (const std::size_t dot = name.find('.'); dot != std::string::npos) {
            if (!qualifier_matches(table, name.substr(0, dot))) return std::nullopt;
            name = name.substr(dot + 1);
        }
        return field_index_ci(*area, name);
    };
    if (!group_text.empty()) {
        if (!xcol_group_enabled()) { why = "GROUP BY (DOTTALK_XCOL_GROUP=0)"; return false; }
        out.grouped = true;
        for (const std::string& token : split_csv(group_text)) {
            const auto index = bare_field(token);
            if (!index) { why = sql_message(MessageId::SqlselAGroupByKeyTheCopyDoes, trim(token)); return false; }
            const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(area->fields()[*index].type)));
            if (t != 'N' && t != 'F' && t != 'D' && t != 'C') {
                why = sql_message(MessageId::SqlselAGroupByKeyTheCopyDoes2, trim(token), std::string(1, t));
                return false;
            }
            key_col.push_back(add_field(static_cast<int>(*index) + 1, t, 0));
        }
    }
    for (std::size_t i = 0; i < items.size(); ++i) {
        const AggregateItem& item = items[i];
        if (item.kind == AggregateKind::CountStar) continue;
        if (out.grouped && item.kind == AggregateKind::None) {
            // A grouped column: the row path prints the group key. One that is
            // not a key is the row path's own error to report.
            const auto index = item.post_expression || item.argument_expression
                ? std::optional<std::size_t>{} : bare_field(item.source);
            bool is_key = false;
            for (const std::size_t k : key_col)
                if (index && fields[k] == static_cast<int>(*index) + 1) is_key = true;
            if (!is_key) { why = sql_message(MessageId::SqlselAnItemTheCopyDoesNotAnswer, item.label); return false; }
            continue;
        }
        if (item.argument_expression && !item.distinct && !item.post_expression &&
            (item.kind == AggregateKind::Sum || item.kind == AggregateKind::Avg)) {
            auto compiled = dottalk::expr::compile_where(item.source);
            std::string expr_why;
            dottalk::expr::BatchNumeric prepared;
            // alias.field and table.field bind over this one table, as the
            // row path resolves them (DQ-0234; ruling CG-b: same answers).
            if (!compiled || !prepared.prepare(compiled.program.get(), *area, {table.alias, table.name}, &expr_why)) {
                why = sql_message(MessageId::SqlselAnItemTheCopyDoesNotAnswer2,
                item.label, (expr_why.empty() ? "" : ": " + expr_why));
                return false;
            }
            for (const int f1 : prepared.fields()) {
                if (std::find(fields.begin(), fields.end(), f1) != fields.end()) continue;
                fields.push_back(f1);
                col_type.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(
                    area->fields()[static_cast<std::size_t>(f1 - 1)].type))));
                plain_field.push_back(0);
            }
            item_expr[i] = static_cast<int>(exprs.size());
            exprs.push_back(std::move(prepared));
            continue;
        }
        const bool plain = item.kind == AggregateKind::Count || item.kind == AggregateKind::Sum ||
                           item.kind == AggregateKind::Avg || item.kind == AggregateKind::Min ||
                           item.kind == AggregateKind::Max;
        if (!plain || item.distinct || item.argument_expression || item.post_expression) {
            why = sql_message(MessageId::SqlselAnItemTheCopyDoesNotAnswer, item.label); return false;
        }
        std::string name = trim(item.source);
        if (!is_bare_column(name)) { why = sql_message(MessageId::SqlselAnItemTheCopyDoesNotAnswer, item.label); return false; }
        if (const std::size_t dot = name.find('.'); dot != std::string::npos) {
            // alias.field / table.field over this one table, as the row path resolves it.
            if (!qualifier_matches(table, name.substr(0, dot))) {
                why = sql_message(MessageId::SqlselAnItemTheCopyDoesNotAnswer, item.label); return false;
            }
            name = name.substr(dot + 1);
        }
        const auto index = field_index_ci(*area, name);
        if (!index) { why = sql_message(MessageId::SqlselUnknownColumn, name); return false; }
        const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(area->fields()[*index].type)));
        const bool number = t == 'N' || t == 'F';
        const bool date_ok = t == 'D' && (item.kind == AggregateKind::Count ||
                                          item.kind == AggregateKind::Min || item.kind == AggregateKind::Max);
        if (!number && !date_ok) { why = sql_message(MessageId::SqlselAnItemTheCopyDoesNotAnswer, item.label); return false; }
        item_col[i] = add_field(static_cast<int>(*index) + 1, t, 1);
    }

    // The WHERE must bind and be decided (True or False) for every block.
    std::unique_ptr<dottalk::expr::Expr> pred;
    std::shared_ptr<dottalk::expr::BoundPredicate> bound;
    if (!where_text.empty()) {
        if (find_subquery_paren(where_text) != std::string::npos) { why = sql_message(MessageId::SqlselASubqueryInWhere); return false; }
        auto compiled = dottalk::expr::compile_where(where_text);
        if (!compiled) { why = sql_message(MessageId::SqlselWhereDoesNotCompile); return false; }
        pred = std::move(compiled.program);
        std::vector<dottalk::TupleColumn> layout;
        for (const auto& fd : area->fields()) {
            dottalk::TupleColumn column;
            column.name = table.alias + "." + fd.name;
            column.field = fd.name;
            column.ftype = fd.type;
            column.area_slot = -1;
            layout.push_back(std::move(column));
        }
        if (unknown_name_in_layout(pred.get(), layout)) { why = sql_message(MessageId::SqlselAnUnknownNameInWhere); return false; }
        WhereSeek seek;
        if (plan_where_seek(execution, table, pred.get(), seek)) { why = sql_message(MessageId::SqlselAnIndexSeekAnswersWhere); return false; }
        bound = dottalk::expr::bind_expr_for_zones(pred.get(), *area, {table.alias, table.name});
        if (!bound) { why = sql_message(MessageId::SqlselNoWhereTermTheCopyCanDecide); return false; }
    }
    cli::xcol::ZoneMap zm;
    if (!cli::xcol::load_zone_map(*area, zm, &why)) return false;
    // 0 = false for every row (passed over), 1 = true for every row, 2 =
    // undecided: C2b-3 (2026-12-19 PT, owner "go all three") decides such a
    // block row by row from the copy's values of the WHERE fields.
    // C3b (2026-12-19 PT): a block changed since the copy was built (zm.dirty)
    // and the rows past the copy's end are read from the table, encoded as
    // BUILDCOL would (cli::xcol::encode_rows), and decided row by row like an
    // undecided block.
    std::vector<unsigned char> take(zm.blocks, 1);
    for (std::uint32_t b = 0; b < zm.blocks; ++b) {
        if (zm.dirty[b]) { take[b] = 3; ++out.dirty; continue; }
        if (!bound) continue;
        const auto verdict = dottalk::expr::zone_verdict(*bound, [&](int f1, double& mn, double& mx) {
            const cli::xcol::ZoneRange* z = zm.cell(b, f1);
            if (!z || !z->usable) return false;
            mn = z->mn; mx = z->mx;
            return true;
        });
        if (verdict == dottalk::expr::BoundVerdict::Defer) {
            if (!xcol_undecided_enabled()) {
                why = sql_message(MessageId::SqlselWhereIsUndecidedForBlockOf, std::to_string(b + 1), std::to_string(zm.blocks));
                return false;
            }
            take[b] = 2;
            ++out.undecided;
            continue;
        }
        take[b] = verdict == dottalk::expr::BoundVerdict::True ? 1 : 0;
        if (!take[b]) ++out.skipped;
    }
    cli::xcol::ColumnReader reader;
    if (!reader.open(*area, fields, &why)) return false;
    if (reader.blocks() != zm.blocks) { why = sql_message(MessageId::SqlselTheCopyChangedWhileItWasRead); return false; }
    // The WHERE fields, read only for undecided blocks.
    std::vector<int> wfields;
    std::vector<char> wtype;
    cli::xcol::ColumnReader wreader;
    out.new_rows = zm.new_rows();
    if (bound && (out.undecided > 0 || out.dirty > 0 || out.new_rows > 0)) {
        wfields = dottalk::expr::zone_fields(*bound);
        if (wfields.empty()) { why = sql_message(MessageId::SqlselNoWhereFieldTheCopyHolds); return false; }
        for (const int f1 : wfields)
            wtype.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(
                area->fields()[static_cast<std::size_t>(f1 - 1)].type))));
        if (!wreader.open(*area, wfields, &why)) return false;
        if (wreader.blocks() != zm.blocks) { why = sql_message(MessageId::SqlselTheCopyChangedWhileItWasRead); return false; }
    }

    MultiJoinReadTransaction read_lease({table}, execution.context.lock_owner);
    if (!read_lease.ready) { why = sql_message(MessageId::SqlselReadLeaseRefused); return false; }

    const int64_t saved_recno = static_cast<int64_t>(area->recno64());
    bool cursor_moved = false;
    // Blank test on the record itself: the row path skips a cell whose text
    // is all spaces; anything else the copy holds as status 2 is not ours.
    const auto cell_is_blank = [&](std::uint64_t recno, int f1) {
        cursor_moved = true;
        if (!area->gotoRec64Raw(recno)) return false;
        const std::string text = area->decodeFieldFromBuffer(f1);
        return std::all_of(text.begin(), text.end(),
                           [](char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; });
    };
    struct Col {
        std::size_t nulls = 0, blanks = 0, values = 0;
        double sum = 0.0;
        dottalk::expr::ExactTotal exact;   // N fields, at the field's scale (DQ-0235)
        bool have = false;
        double mn = 0.0, mx = 0.0;
        std::uint64_t mn_rec = 0, mx_rec = 0;
    };
    // One accumulator per group (CG-2); a statement without GROUP BY is
    // one group, summed exactly as before.
    struct Acc {
        std::uint64_t first = 0, rows = 0;
        std::vector<Col> cols;
        std::vector<double> expr_sums;
        std::vector<dottalk::expr::ExactTotal> expr_exact;     // DQ-0235: at exprs[e].scale()
        std::vector<dottalk::expr::ExactDecimal> expr_wide;    // values past 18 digits
        std::vector<std::size_t> expr_counts;
    };
    std::vector<Acc> accs;
    const auto new_acc = [&](std::uint64_t first) {
        Acc a;
        a.first = first;
        a.cols.resize(fields.size());
        a.expr_sums.assign(exprs.size(), 0.0);
        a.expr_exact.resize(exprs.size());
        a.expr_wide.resize(exprs.size());
        a.expr_counts.assign(exprs.size(), 0);
        accs.push_back(std::move(a));
    };
    if (!out.grouped) new_acc(0);
    std::unordered_map<std::string, std::uint32_t> group_of;
    std::string key_text;
    std::vector<std::uint32_t> row_group;          // CG-2: the group of each selected row
    cli::xcol::BlockValues bv, wbv;
    std::vector<std::uint32_t> selection;          // CG-1: rows of the block the WHERE takes
    std::vector<double> expr_values;
    std::vector<std::int64_t> expr_digits;
    std::vector<dottalk::expr::ExactDecimal> expr_wide;
    bool ok = true;
    // DQ-0250: the copy holds an N or F value as a double, which stands for
    // several long values. A group key or a MIN / MAX candidate that long
    // (more than 15 digits at the field's scale) goes to the rows, and since
    // DQ-0235 step 3 so does one a SUM or AVG of an N field would add. SUM and
    // AVG of an F field add the same doubles the row path adds.
    std::vector<double> exact_limit(fields.size(), std::numeric_limits<double>::infinity());
    std::vector<char> order_field(fields.size(), 0);
    std::vector<char> sum_field(fields.size(), 0);   // DQ-0235: added as whole numbers
    std::vector<double> sum_power(fields.size(), 1.0);
    for (std::size_t k = 0; k < fields.size(); ++k)
        sum_power[k] = dottalk::expr::scale_power(area->fields()[static_cast<std::size_t>(fields[k] - 1)].decimals);
    for (std::size_t k = 0; k < fields.size(); ++k) {
        const auto& fd = area->fields()[static_cast<std::size_t>(fields[k] - 1)];
        if (col_type[k] != 'N' && col_type[k] != 'F') continue;
        if (static_cast<int>(fd.length) <= static_cast<int>(dottalk::expr::kExactDoubleDigits)) continue;
        exact_limit[k] = std::pow(10.0, static_cast<int>(dottalk::expr::kExactDoubleDigits) - static_cast<int>(fd.decimals));
    }
    for (std::size_t i = 0; i < items.size(); ++i)
        if ((items[i].kind == AggregateKind::Min || items[i].kind == AggregateKind::Max) &&
            item_expr[i] < 0) order_field[item_col[i]] = 1;
        else if ((items[i].kind == AggregateKind::Sum || items[i].kind == AggregateKind::Avg) &&
                 item_expr[i] < 0 && col_type[item_col[i]] == 'N') sum_field[item_col[i]] = 1;
    const auto too_long = [&](std::size_t k, std::uint64_t recno) {
        return sql_message(MessageId::SqlselAValueOfMoreThan15Digits,
                area->fields()[static_cast<std::size_t>(fields[k] - 1)].name, std::to_string(recno));
    };
    const auto decode = [](const unsigned char* p, char type) {
        double v = 0.0;
        if (type == 'D') {
            for (int d = 0; d < 8; ++d) v = v * 10.0 + static_cast<double>(p[d] - '0');
        } else {
            std::memcpy(&v, p, 8);
        }
        return v;
    };
    // The copy's blocks, then the new rows past its end in block-sized units.
    const std::uint64_t tail_units = (out.new_rows + cli::xcol::kBlockRowsPublic - 1) / cli::xcol::kBlockRowsPublic;
    const std::uint64_t units = static_cast<std::uint64_t>(zm.blocks) + tail_units;
    for (std::uint64_t u = 0; ok && u < units; ++u) {
        const std::uint32_t b = static_cast<std::uint32_t>(std::min<std::uint64_t>(u, zm.blocks));
        const bool from_table = u >= zm.blocks || take[b] == 3;
        if (u < zm.blocks && !take[b]) continue;
        if (from_table) {
            const std::uint64_t first = u < zm.blocks ? zm.first[b]
                : zm.copy_rows + 1 + (u - zm.blocks) * cli::xcol::kBlockRowsPublic;
            const std::uint64_t end = u < zm.blocks ? zm.first[b] + zm.rows[b]
                : std::min<std::uint64_t>(first + cli::xcol::kBlockRowsPublic, zm.rows_now + 1);
            cursor_moved = true;
            if (!cli::xcol::encode_rows(*area, fields, first, static_cast<std::uint32_t>(end - first), bv, &why)) { ok = false; break; }
            if (bound && !cli::xcol::encode_rows(*area, wfields, first, static_cast<std::uint32_t>(end - first), wbv, &why)) { ok = false; break; }
        } else {
            if (!reader.read(b, bv, &why)) { ok = false; break; }
        }
        const bool by_row = from_table ? static_cast<bool>(bound) : take[b] == 2;
        if (by_row && !from_table && !wreader.read(b, wbv, &why)) { ok = false; break; }
        // CG-1 (DQ-0245): the block as typed batches, and the rows the WHERE
        // takes as a selection list from the shared batch evaluator. A row the
        // copy cannot decide (a WHERE field cell it does not hold as a number --
        // NULL, blank, '1e5' -- or a term the zone rules never judge) sends the
        // statement to the rows, after the rows before it, as before CG-1.
        const auto as_batch = [&](const cli::xcol::BlockValues& v, const std::vector<int>& f1s,
                                  const std::vector<char>& types, const cli::xcol::ColumnReader& rd) {
            dottalk::expr::TypedBatch tb;
            tb.first = v.first;
            tb.rows = v.rows;
            tb.deleted = bv.deleted.data();
            for (std::size_t k = 0; k < f1s.size(); ++k) {
                dottalk::expr::BatchColumn c;
                c.field1 = f1s[k];
                c.kind = types[k] == 'D' ? 'D' : 'N';
                c.width = rd.value_bytes(k);
                c.values = v.values[k].data();
                c.status = v.status[k].data();
                tb.columns.push_back(c);
            }
            return tb;
        };
        const dottalk::expr::TypedBatch tb = as_batch(bv, fields, col_type, reader);
        std::uint32_t deferred = 0;
        bool all_decided = true;
        if (by_row) {
            const dottalk::expr::TypedBatch wtb = as_batch(wbv, wfields, wtype, wreader);
            all_decided = dottalk::expr::select_batch(bound.get(), wtb, selection, &deferred);
        } else {
            dottalk::expr::select_batch(nullptr, tb, selection, nullptr);
        }
        row_group.clear();
        for (const std::uint32_t r : selection) {
            const std::uint64_t recno = bv.first + r;
            ++out.rows;
            std::uint32_t g = 0;
            if (out.grouped) {
                // The row path's group equality (row_in_group: value_equal,
                // NULL kinds equal), as one exact key per row. A key cell
                // whose equality the copy cannot reproduce goes to the rows.
                key_text.clear();
                for (const std::size_t k : key_col) {
                    const unsigned char st = bv.status[k][r];
                    if (st == 1) { key_text += "\x01"; continue; }
                    const std::string& name = area->fields()[static_cast<std::size_t>(fields[k] - 1)].name;
                    if (st != 0) {
                        why = sql_message(MessageId::SqlselAGroupByValueTheCopyDoes, name, std::to_string(recno));
                        ok = false;
                        break;
                    }
                    const unsigned char* p = bv.values[k].data() + static_cast<std::size_t>(r) * reader.value_bytes(k);
                    key_text += "\x02";
                    if (col_type[k] == 'N' || col_type[k] == 'F') {
                        double v = 0.0;
                        std::memcpy(&v, p, 8);
                        if (v == 0.0) v = 0.0;   // -0 equals 0
                        if (std::fabs(v) >= exact_limit[k]) { why = too_long(k, recno); ok = false; break; }
                        key_text.append(reinterpret_cast<const char*>(&v), 8);
                    } else if (col_type[k] == 'D') {
                        key_text.append(reinterpret_cast<const char*>(p), 8);
                    } else {
                        const std::uint32_t w = reader.value_bytes(k);
                        bool plain = true;
                        for (std::uint32_t i = 0; plain && i < w; ++i) plain = p[i] >= 0x20 && p[i] < 0x7f;
                        std::string text = plain ? trim(std::string(reinterpret_cast<const char*>(p), w)) : std::string{};
                        if (!plain || is_numeric_literal(text)) {
                            why = std::string(sql_message(MessageId::SqlselAGroupByTextTheCopyDoes)) +
                                  name + sql_message(MessageId::SqlselRecord, std::to_string(recno));
                            ok = false;
                            break;
                        }
                        text = sql_text_key(std::move(text));
                        const std::uint32_t n = static_cast<std::uint32_t>(text.size());
                        key_text.append(reinterpret_cast<const char*>(&n), 4);
                        key_text += text;
                    }
                }
                if (!ok) break;
                const auto [it, fresh] = group_of.try_emplace(key_text, static_cast<std::uint32_t>(accs.size()));
                if (fresh) {
                    if (accs.size() >= kXcolGroupLimit) {
                        why = sql_message(MessageId::SqlselMoreThanGroups, std::to_string(kXcolGroupLimit));
                        ok = false;
                        break;
                    }
                    new_acc(recno);
                }
                g = it->second;
            }
            row_group.push_back(g);
            Acc& acc = accs[g];
            ++acc.rows;
            for (std::size_t k = 0; k < fields.size(); ++k) {
                if (!plain_field[k]) continue;
                Col& c = acc.cols[k];
                const unsigned char st = bv.status[k][r];
                if (st == 1) { ++c.nulls; continue; }
                if (st != 0) {
                    if (cell_is_blank(recno, fields[k])) { ++c.blanks; continue; }
                    why = sql_message(MessageId::SqlselAValueTheCopyDoesNotHold,
                area->fields()[static_cast<std::size_t>(fields[k] - 1)].name, std::to_string(recno));
                    ok = false;
                    break;
                }
                const double v = decode(bv.values[k].data() + static_cast<std::size_t>(r) * reader.value_bytes(k),
                                        col_type[k]);
                if (order_field[k] && std::fabs(v) >= exact_limit[k]) { why = too_long(k, recno); ok = false; break; }
                ++c.values;
                if (sum_field[k]) {
                    std::int64_t digits = 0;
                    if (!dottalk::expr::whole_at_scale(v, sum_power[k], digits)) {
                        why = too_long(k, recno); ok = false; break;
                    }
                    c.exact.add(digits);
                } else {
                    c.sum += v;
                }
                if (!c.have || v < c.mn) { c.mn = v; c.mn_rec = recno; }
                if (!c.have || v > c.mx) { c.mx = v; c.mx_rec = recno; }
                c.have = true;
            }
            if (!ok) break;
        }
        // Expression arguments over the same selection, summed in record
        // order with the row path's per-row text rounding (ruling CG-c).
        for (std::size_t e = 0; ok && e < exprs.size(); ++e) {
            if (exprs[e].exact()) {   // DQ-0235 step 3
                try {
                    if (!exprs[e].compute_exact(tb, selection, cell_is_blank, expr_digits, expr_wide, &why)) { ok = false; break; }
                    for (std::size_t i = 0; i < expr_digits.size(); ++i) {
                        Acc& acc = accs[row_group[i]];
                        acc.expr_exact[e].add(expr_digits[i]);
                        ++acc.expr_counts[e];
                    }
                    for (std::size_t i = 0; i < expr_wide.size(); ++i) {
                        Acc& acc = accs[row_group[i]];
                        acc.expr_wide[e] = dottalk::expr::exact_add(acc.expr_wide[e], expr_wide[i]);
                        ++acc.expr_counts[e];
                    }
                } catch (const dottalk::expr::ExactOverflow&) {   // the rows refuse it, with the message
                    why = sql_message(MessageId::SqlselAValuePast38Digits);
                    ok = false;
                }
                continue;
            }
            expr_values.clear();
            if (!exprs[e].compute(tb, selection, cell_is_blank, true, expr_values, &why)) { ok = false; break; }
            for (std::size_t i = 0; i < expr_values.size(); ++i) {
                Acc& acc = accs[row_group[i]];
                acc.expr_sums[e] += expr_values[i];
                ++acc.expr_counts[e];
            }
        }
        if (ok && !all_decided) {
            why = sql_message(MessageId::SqlselWhereIsUndecidedForRecordBlockOf,
                std::to_string(bv.first + deferred), std::to_string(u + 1), std::to_string(units));
            ok = false;
        }
    }
    // The results of one group's accumulator, MIN / MAX read back as the
    // chosen record's own text.
    const auto finish = [&](const Acc& acc, std::vector<XcolAggregateItem>& xitems) {
        xitems.resize(items.size());
        for (std::size_t i = 0; i < items.size(); ++i) {
            const AggregateItem& item = items[i];
            if (item.kind == AggregateKind::CountStar || item.kind == AggregateKind::None) continue;
            XcolAggregateItem& x = xitems[i];
            if (item_expr[i] >= 0) {   // CG-1: never NULL or blank (NULL operands go to rows)
                x.value_count = acc.expr_counts[static_cast<std::size_t>(item_expr[i])];
                x.sum = acc.expr_sums[static_cast<std::size_t>(item_expr[i])];
                const auto& ex = exprs[static_cast<std::size_t>(item_expr[i])];
                try {
                    if (ex.exact())
                        x.total = dottalk::expr::exact_add(acc.expr_exact[static_cast<std::size_t>(item_expr[i])].decimal(ex.scale()),
                                                           acc.expr_wide[static_cast<std::size_t>(item_expr[i])]);
                } catch (const dottalk::expr::ExactOverflow&) { why = sql_message(MessageId::SqlselASumPast38Digits); return false; }
                continue;
            }
            const Col& c = acc.cols[item_col[i]];
            x.nulls = c.nulls;
            x.blanks = c.blanks;
            x.value_count = c.values;
            x.sum = c.sum;
            if (sum_field[item_col[i]])
                x.total = c.exact.decimal(area->fields()[static_cast<std::size_t>(fields[item_col[i]] - 1)].decimals);
            if ((item.kind == AggregateKind::Min || item.kind == AggregateKind::Max) && c.have) {
                cursor_moved = true;
                const std::uint64_t rec = item.kind == AggregateKind::Min ? c.mn_rec : c.mx_rec;
                if (!area->gotoRec64Raw(rec)) { why = sql_message(MessageId::SqlselCouldNotReadRecord, std::to_string(rec)); return false; }
                std::string text = area->decodeFieldFromBuffer(fields[item_col[i]]);
                while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.pop_back();
                x.chosen = trim(text);
            }
        }
        return true;
    };
    if (ok && !out.grouped) {
        ok = finish(accs.front(), out.items);
    } else if (ok) {
        // CG-2: each group's key cells as the row path reads them (rtrimmed
        // field text, Null where the bit is set) from its first record,
        // checked against the key the copy grouped by.
        out.groups.reserve(accs.size());
        for (const Acc& acc : accs) {
            XcolAggregate::Group grp;
            grp.rows = acc.rows;
            cursor_moved = true;
            if (!area->gotoRec64Raw(acc.first)) { why = sql_message(MessageId::SqlselCouldNotReadRecord, std::to_string(acc.first)); ok = false; break; }
            for (const std::size_t k : key_col) {
                const int f1 = fields[k];
                if (area->fieldIsNullable(f1) && area->fieldIsNullFromBuffer(f1)) {
                    grp.key_values.emplace_back();
                    grp.key_kinds.push_back(dottalk::TupleCellKind::Null);
                    continue;
                }
                std::string text = xfg::rtrim_copy(area->decodeFieldFromBuffer(f1));
                const std::string t = trim(text);
                const bool numeric = col_type[k] == 'N' || col_type[k] == 'F';
                if ((numeric && !is_numeric_literal(t)) || (col_type[k] == 'C' && is_numeric_literal(t))) {
                    why = sql_message(MessageId::SqlselAGroupByValueReadBackDifferently, std::to_string(acc.first));
                    ok = false;
                    break;
                }
                grp.key_values.push_back(std::move(text));
                grp.key_kinds.push_back(dottalk::TupleCellKind::Present);
            }
            if (!ok || !finish(acc, grp.items)) { ok = false; break; }
            out.groups.push_back(std::move(grp));
        }
    }
    if (cursor_moved) {
        try {
            if (saved_recno >= 1) {
                area->gotoRec64(static_cast<std::uint64_t>(saved_recno));
                area->readCurrent();
            }
        } catch (...) {}
    }
    if (!ok) { out = XcolAggregate{}; return false; }

    // The source layout the rest of the aggregate code resolves names in:
    // every field, as `SELECT *` would project it (no rows).
    source = QueryResult{};
    source.ok = true;
    int field1 = 0;
    for (const auto& fd : area->fields()) {
        ++field1;
        source.columns.push_back({fd.name, -1, fd.name, fd.type,
                                  static_cast<int>(fd.length), static_cast<int>(fd.decimals),
                                  area->fieldIsNullable(field1)});
        source.columns.mut().back().source = dottalk::intern_column_source(area->filename(), fd.name);
    }
    out.used = true;
    out.blocks = zm.blocks;
    return true;
}
#endif

#if !defined(SQLSEL_CORE_ONLY) && DOTTALK_HAS_XINDEX
// INDEX-ONLY MIN/MAX (2026-12-19 PT, columnar step 3 I1; owner "Accept all,
// start I1", rulings I-a..I-e). A statement whose items are MIN / MAX /
// COUNT of a bare (or alias.) N, F or D field that has a tag, plus COUNT(*),
// over one table, with no WHERE, GROUP BY, HAVING, ORDER BY, LIMIT or
// DISTINCT, is answered from the tags instead of reading every row:
//   - one pass over the deleted flags (block reads) gives the live rows
//     (SQLSEL never reads a deleted row; tags key deleted rows too, D1);
//   - a tag files NULL keys first, then blank keys, then values in value
//     order, duplicates in record order (null_key.hpp, lmdb_key.hpp), so
//     the live NULL and blank cells are counted from the low end of the tag
//     without reading a row;
//   - MIN is the first live entry after them; MAX the lowest record number
//     among the live entries of the highest key -- the row path's "first
//     record wins" on ties -- and the answer is that record's own text.
// Falls back to the rows (ruling I-b..I-e) unless the tag maintains itself
// on every write and SET INDEXTXN is ON, nothing is staged, the N/F field is
// at most 16 wide (15 digits: SQLSEL compares numbers as doubles), and the
// chosen record's text is a plain decimal (I-c). DOTTALK_INDEX_AGG=0 is off.
// I2 (columnar step 3): ORDER BY <field> LIMIT n may ride a tag on the field
// that is not the active order. DOTTALK_INDEX_RIDE_ANY=0 is off (only the
// active tag is ridden, as before).
bool index_ride_any_enabled() {
    static const bool on = [] {
        const char* v = std::getenv("DOTTALK_INDEX_RIDE_ANY");
        return !(v && (std::string(v) == "0" || up(v) == "OFF"));
    }();
    return on;
}

bool index_aggregate_enabled() {
    static const bool on = [] {
        const char* v = std::getenv("DOTTALK_INDEX_AGG");
        return !(v && (std::string(v) == "0" || up(v) == "OFF"));
    }();
    return on;
}

bool try_index_aggregate(QueryExecution& execution, const std::string& from_clause,
                         const std::string& where_text, const std::vector<AggregateItem>& items,
                         XcolAggregate& out, QueryResult& source, std::string& why) {
    out = XcolAggregate{};
    if (!execution.cli) { why = sql_message(MessageId::SqlselNoCliSession); return false; }
    if (!index_aggregate_enabled()) { why = "DOTTALK_INDEX_AGG=0"; return false; }
    if (!where_text.empty()) { why = sql_message(MessageId::SqlselAWhereClause); return false; }
    if (execution.parallel_workers >= 2) { why = sql_message(MessageId::SqlselSetParallelIsOn); return false; }
    if (!cli::Settings::indexTxnOn()) { why = "SET INDEXTXN OFF"; return false; }
    if (from_clause.find_first_of(",()") != std::string::npos) { why = sql_message(MessageId::SqlselNotOneTable); return false; }
    TableRef table;
    std::string parse_error;
    if (!parse_table_ref(from_clause, table, parse_error)) { why = sql_message(MessageId::SqlselNotOneTable); return false; }
    if (execution.is_relation(table.name)) { why = sql_message(MessageId::SqlselADerivedTable); return false; }
    xbase::DbArea* area = execution.resolve(table.name);
    if (!area) { why = sql_message(MessageId::SqlselTableNotOpen2); return false; }
    table.area = area;
    if (table_has_staged_changes(area)) { why = sql_message(MessageId::SqlselThisTransactionHasStagedRows); return false; }

    xindex::IndexManager* im = nullptr;
    std::vector<std::string> tags;
    try {
        im = xindex::manager_if_attached(*area);
        if (!im || !im->isCdx() || !im->maintainsIncrementally()) { why = sql_message(MessageId::SqlselNoSelfMaintainingTag); return false; }
        tags = im->listTags();
    } catch (...) { why = sql_message(MessageId::SqlselNoSelfMaintainingTag); return false; }

    std::vector<int> fields;
    std::vector<std::string> field_tag;
    std::vector<char> field_type;
    std::vector<std::size_t> item_col(items.size(), 0);
    bool any_extreme = false;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const AggregateItem& item = items[i];
        if (item.kind == AggregateKind::CountStar) continue;
        const bool ok_kind = item.kind == AggregateKind::Min || item.kind == AggregateKind::Max ||
                             item.kind == AggregateKind::Count;
        std::string name = trim(item.source);
        if (!ok_kind || item.distinct || item.argument_expression || item.post_expression || !is_bare_column(name)) {
            why = sql_message(MessageId::SqlselAnItemATagDoesNotAnswer, item.label); return false;
        }
        if (const std::size_t dot = name.find('.'); dot != std::string::npos) {
            if (!qualifier_matches(table, name.substr(0, dot))) { why = sql_message(MessageId::SqlselAnItemATagDoesNotAnswer, item.label); return false; }
            name = name.substr(dot + 1);
        }
        const auto index = field_index_ci(*area, name);
        if (!index) { why = sql_message(MessageId::SqlselUnknownColumn, name); return false; }
        const auto& fd = area->fields()[*index];
        const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(fd.type)));
        if (!(t == 'N' || t == 'F' || t == 'D')) { why = sql_message(MessageId::SqlselAnItemATagDoesNotAnswer, item.label); return false; }
        if (t != 'D' && fd.length > 16) { why = sql_message(MessageId::SqlselFieldIsWiderThan15Digits, fd.name); return false; }
        std::string tag;
        for (const auto& tg : tags) if (up(trim(tg)) == up(fd.name)) { tag = up(trim(tg)); break; }
        if (tag.empty()) { why = sql_message(MessageId::SqlselNoTagOn, fd.name); return false; }
        if (item.kind != AggregateKind::Count) any_extreme = true;
        const int f1 = static_cast<int>(*index) + 1;
        const auto at = std::find(fields.begin(), fields.end(), f1);
        item_col[i] = static_cast<std::size_t>(at - fields.begin());
        if (at == fields.end()) { fields.push_back(f1); field_tag.push_back(tag); field_type.push_back(t); }
    }
    if (!any_extreme) { why = sql_message(MessageId::SqlselNoMinOrMaxItem); return false; }

    MultiJoinReadTransaction read_lease({table}, execution.context.lock_owner);
    if (!read_lease.ready) { why = sql_message(MessageId::SqlselReadLeaseRefused); return false; }

    // Live rows: one pass over the deleted flags.
    const std::uint64_t total = static_cast<std::uint64_t>(area->recCount64());
    const std::size_t reclen = static_cast<std::size_t>(area->recLength64());
    std::vector<bool> live(static_cast<std::size_t>(total) + 1, false);
    std::uint64_t live_rows = 0;
    const int64_t saved_recno = static_cast<int64_t>(area->recno64());
    const std::string saved_tag = [&] { try { return im->activeTag(); } catch (...) { return std::string(); } }();
    bool ok = true;
    std::vector<char> raw;
    for (std::uint64_t first = 1; ok && first <= total; first += 8192) {
        const std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(8192, total - first + 1));
        raw.clear();
        if (area->readRecordBlock(first, n, raw) != n) { why = sql_message(MessageId::SqlselCouldNotReadTheDeletedFlags); ok = false; break; }
        for (std::size_t i = 0; i < n; ++i) {
            if (!area->loadRecordRaw(first + i, raw.data() + i * reclen, reclen)) { why = sql_message(MessageId::SqlselCouldNotReadTheDeletedFlags); ok = false; break; }
            if (!area->isDeleted()) { live[static_cast<std::size_t>(first + i)] = true; ++live_rows; }
        }
    }
    const auto is_live = [&](xindex::RecNo r) { return r >= 1 && r <= total && live[static_cast<std::size_t>(r)]; };

    struct Col { std::size_t nulls = 0, blanks = 0; bool have = false; xindex::RecNo mn = 0, mx = 0; std::uint64_t steps = 0; };
    std::vector<Col> cols(fields.size());
    constexpr std::uint64_t kMaxSkips = 100000;   // deleted entries passed over before giving up
    for (std::size_t k = 0; ok && k < fields.size(); ++k) {
        Col& c = cols[k];
        const bool carries_class = xindex::nullkey::field_keys_carry_class(*area, fields[k]);
        const auto key_kind = [&](const xindex::Key& key) {   // 0 NULL, 1 blank, 2 value
            std::size_t at = 0;
            if (carries_class) {
                if (key.empty() || key[0] == xindex::nullkey::kNullClass) return 0;
                at = 1;
            }
            for (std::size_t i = at; i < key.size(); ++i) if (key[i] != ' ') return 2;
            return 1;
        };
        try {
            if (!im->setTag(field_tag[k]) || !im->activeTagMatchesField(fields[k])) { why = sql_message(MessageId::SqlselIsNotUsable, field_tag[k]); ok = false; break; }
            auto cur = im->scan(xindex::Key{}, xindex::Key{});
            if (!cur) { why = sql_message(MessageId::SqlselGaveNoCursor, field_tag[k]); ok = false; break; }
            xindex::Key key;
            xindex::RecNo rec = 0;
            std::uint64_t indexed = 0, skipped = 0;
            bool have = cur->first(key, rec);
            while (have) {                       // the NULL and blank keys, then MIN
                ++indexed;
                const int kind = key_kind(key);
                if (kind == 2) {
                    if (is_live(rec)) { c.have = true; c.mn = rec; break; }
                    if (++skipped > kMaxSkips) { why = sql_message(MessageId::SqlselTooManyDeletedEntriesInTag, field_tag[k]); ok = false; break; }
                } else if (is_live(rec)) {
                    if (kind == 0) ++c.nulls; else ++c.blanks;
                }
                have = cur->next(key, rec);
            }
            if (!ok) break;
            if (c.have) {
                xindex::Key top;
                skipped = 0;
                bool found = false;
                have = cur->last(key, rec);
                while (have && key_kind(key) == 2) {   // MAX: lowest live record of the highest live key
                    if (found && key != top) break;
                    if (is_live(rec)) { found = true; top = key; c.mx = rec; }
                    else if (!found && ++skipped > kMaxSkips) { why = sql_message(MessageId::SqlselTooManyDeletedEntriesInTag, field_tag[k]); ok = false; break; }
                    have = cur->prev(key, rec);
                }
                if (ok && !found) { why = sql_message(MessageId::SqlselChangedWhileItWasRead, field_tag[k]); ok = false; }
            }
            c.steps = indexed;
        } catch (const std::exception& ex) {
            why = std::string(sql_message(MessageId::SqlselTagReadFailed)) + ex.what(); ok = false;
        } catch (...) {
            why = sql_message(MessageId::SqlselTagReadFailed2); ok = false;
        }
    }
    // Sanity: every live row is in each tag at most once, so the counts fit.
    for (std::size_t k = 0; ok && k < fields.size(); ++k)
        if (cols[k].nulls + cols[k].blanks > live_rows) { why = sql_message(MessageId::SqlselTagCountsDoNotFitTheTable); ok = false; }

    if (ok) {
        out.items.resize(items.size());
        for (std::size_t i = 0; ok && i < items.size(); ++i) {
            const AggregateItem& item = items[i];
            if (item.kind == AggregateKind::CountStar) continue;
            const std::size_t k = item_col[i];
            const Col& c = cols[k];
            XcolAggregateItem& x = out.items[i];
            x.nulls = c.nulls;
            x.blanks = c.blanks;
            x.value_count = static_cast<std::size_t>(live_rows) - c.nulls - c.blanks;
            if (item.kind == AggregateKind::Count) continue;
            if (!c.have) { x.value_count = 0; continue; }
            if (x.value_count == 0) { why = sql_message(MessageId::SqlselTagCountsDoNotFitTheTable); ok = false; break; }
            const xindex::RecNo rec = item.kind == AggregateKind::Min ? c.mn : c.mx;
            if (!area->gotoRec64Raw(rec)) { why = sql_message(MessageId::SqlselCouldNotReadRecord, std::to_string(rec)); ok = false; break; }
            std::string text = trim(area->decodeFieldFromBuffer(fields[k]));
            if (field_type[k] != 'D' && !is_numeric_literal(text)) {
                why = sql_message(MessageId::SqlselRecordHoldsNotAPlainNumber, std::to_string(rec), text); ok = false; break;
            }
            if (field_type[k] == 'D' && (text.size() != 8 || !std::all_of(text.begin(), text.end(),
                                         [](char ch) { return ch >= '0' && ch <= '9'; }))) {
                why = sql_message(MessageId::SqlselRecordHoldsADateTheTagCannot, std::to_string(rec)); ok = false; break;
            }
            x.chosen = text;
        }
    }
    restore_index_tag(*area, *im, saved_tag);   // leave the tag state as it was
    try {
        if (saved_recno >= 1) {
            area->gotoRec64(static_cast<std::uint64_t>(saved_recno));
            area->readCurrent();
        }
    } catch (...) {}
    if (!ok) { out = XcolAggregate{}; return false; }

    source = QueryResult{};
    source.ok = true;
    int field1 = 0;
    for (const auto& fd : area->fields()) {
        ++field1;
        source.columns.push_back({fd.name, -1, fd.name, fd.type,
                                  static_cast<int>(fd.length), static_cast<int>(fd.decimals),
                                  area->fieldIsNullable(field1)});
        source.columns.mut().back().source = dottalk::intern_column_source(area->filename(), fd.name);
    }
    out.used = true;
    out.rows = live_rows;
    out.blocks = static_cast<std::uint32_t>(fields.size());
    std::string list;
    for (const auto& t : field_tag) list += (list.empty() ? "" : ", ") + t;
    why = list;
    return true;
}
#endif

bool execute_aggregate_term(QueryExecution& execution, const std::string& tail,
                            const std::string& select_list,
                            bool select_distinct,
                            QueryResult* result_out) {
    if (result_out) *result_out = QueryResult{};
    const std::size_t from_pos = find_kw(tail, "FROM");
    const std::size_t where_pos = find_kw(tail, "WHERE", from_pos + 4);
    const std::size_t group_pos = find_kw(tail, "GROUP", from_pos + 4);
    const std::size_t having_pos = find_kw(tail, "HAVING", from_pos + 4);
    const std::size_t order_pos = find_kw(tail, "ORDER", from_pos + 4);
    const std::size_t limit_pos = find_kw(tail, "LIMIT", from_pos + 4);
    const auto clause_end = [&](std::size_t begin) {
        std::size_t end = tail.size();
        for (const std::size_t pos : {where_pos, group_pos, having_pos, order_pos, limit_pos}) {
            if (pos != std::string::npos && pos > begin) end = std::min(end, pos);
        }
        return end;
    };

    std::size_t from_end = tail.size();
    for (const std::size_t pos : {where_pos, group_pos, having_pos, order_pos, limit_pos}) {
        if (pos != std::string::npos) from_end = std::min(from_end, pos);
    }
    const std::string from_clause = trim(tail.substr(from_pos + 4, from_end - from_pos - 4));
    if (from_clause.empty()) {
        diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselExpectedATableAfterFrom);
        return true;
    }
    if (group_pos != std::string::npos &&
        up(trim(tail.substr(group_pos, 8))) != "GROUP BY") {
        diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselExpectedGroupByColumnColumn);
        return true;
    }

    std::string where_text;
    if (where_pos != std::string::npos) {
        where_text = trim(tail.substr(where_pos + 5, clause_end(where_pos) - where_pos - 5));
        if (where_text.empty()) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselWhereRequiresAPredicate);
            return true;
        }
    }
    std::string group_text;
    if (group_pos != std::string::npos) {
        group_text = trim(tail.substr(group_pos + 8, clause_end(group_pos) - group_pos - 8));
        if (group_text.empty()) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselGroupByRequiresAtLeastOneColumn);
            return true;
        }
    }
    std::string having_text;
    if (having_pos != std::string::npos) {
        having_text = trim(tail.substr(having_pos + 6, clause_end(having_pos) - having_pos - 6));
        if (having_text.empty()) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselHavingRequiresAPredicate);
            return true;
        }
        // TPC-H gaps round A (2026-12-11): an uncorrelated scalar subquery in
        // HAVING, e.g. HAVING SUM(x) > (SELECT SUM(x) * 0.0001 FROM ...), is
        // run once and its single value written into the predicate. A NULL or
        // empty result becomes NULL; more than one row or column refuses.
        char quote = 0;
        for (std::size_t i = 0; i < having_text.size(); ++i) {
            const char c = having_text[i];
            if (quote) { if (c == quote) quote = 0; continue; }
            if (c == '\'' || c == '"') { quote = c; continue; }
            if (c != '(') continue;
            std::size_t k = i + 1;
            while (k < having_text.size() && std::isspace(static_cast<unsigned char>(having_text[k]))) ++k;
            if (find_kw(having_text.substr(k), "SELECT") != 0) continue;
            const std::size_t close = matching_paren(having_text, i);
            if (close == std::string::npos) break;
            const std::string inner = trim(having_text.substr(k, close - k));
            QueryResult scalar;
            if (!execute_select_term(execution, inner, &scalar) || !scalar.ok) {
                diagnostic(execution, DiagnosticCode::Unsupported)
                    << sql_message(MessageId::SqlselTheHavingSubqueryFailedOnlyAnUncorrelated);
                return true;
            }
            if (scalar.columns.size() != 1 || scalar.rows.size() > 1) {
                diagnostic(execution, DiagnosticCode::Syntax)
                    << sql_message(MessageId::SqlselAHavingSubqueryMustReturnOneColumn, scalar.columns.size(), scalar.rows.size());
                return true;
            }
            std::string literal = "NULL";
            if (!scalar.rows.empty() && !dottalk::is_null_cell(scalar.rows.front().cell_kind(0))) {
                const std::string v = trim(scalar.rows.front().values[0]);
                if (!v.empty() && is_numeric_literal(v)) literal = v;
                else {
                    literal = "'";
                    for (const char ch : v) { literal.push_back(ch); if (ch == '\'') literal.push_back('\''); }
                    literal += "'";
                }
            }
            diagnostic(execution, DiagnosticCode::Information)
                << sql_message(MessageId::SqlselHavingSubqueryEvaluatedOnce, literal);
            having_text.replace(i, close - i + 1, literal);
            i += literal.size() - 1;
        }
    }

    // ORDER BY: one or more keys (2026-12-10 round). A key is a result
    // column, alias, table.column, 1-based ordinal or a select item's text.
    std::vector<OrderItemText> order_items;
    if (order_pos != std::string::npos) {
        std::string order_text = trim(tail.substr(order_pos + 5, clause_end(order_pos) - order_pos - 5));
        if (find_kw(order_text, "BY") != 0 || trim(order_text.substr(2)).empty()) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselExpectedOrderByResultColumnAscDesc);
            return true;
        }
        std::string modifier_error;
        if (!parse_order_list(trim(order_text.substr(2)), order_items, modifier_error)) {
            diagnostic(execution, DiagnosticCode::Syntax) << "SQLSEL: " << modifier_error << ".\n";
            return true;
        }
    }

    long long limit_n = -1;
    if (limit_pos != std::string::npos) {
        const std::string limit_text = trim(tail.substr(limit_pos + 5));
        try {
            std::size_t used = 0;
            limit_n = std::stoll(limit_text, &used);
            if (used != limit_text.size() || limit_n < 0) throw std::invalid_argument("bad");
        } catch (...) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselLimitExpectsANonNegativeIntegerGot, limit_text);
            return true;
        }
    }

    // Validate aggregate syntax before materializing the source. A malformed
    // item must not scan a large table before it can fail closed.
    std::vector<AggregateItem> items;
    std::string error;
    for (const std::string& token : split_csv(select_list)) {
        AggregateItem item;
        if (!parse_aggregate_item(token, item, error)) {
            diagnostic(execution, DiagnosticCode::Syntax) << "SQLSEL: " << error << ".\n";
            return true;
        }
        items.push_back(std::move(item));
    }
    if (items.empty()) {
        diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselTheSelectListIsEmpty2);
        return true;
    }

    // SINGLE-TABLE ROUND (2026-12-10, owner go), step 1: the source rows carry
    // only the fields the statement names. Every later step resolves source
    // columns BY NAME (resolve_result_column), so a field named nowhere in the
    // statement is never read; carrying it only cost a decode, a string and a
    // copy per row. The narrowed list keeps the table's own field order and
    // the stored field names, which is exactly what `*` would have produced
    // for those columns (same TupleColumn metadata, see the single-table
    // projection). Kept as `*`: joins, comma lists, derived tables, a
    // statement whose names cannot be listed (statement_field_references
    // false: `*`, alias.*, macros, FIELD()/EVAL()), no named field at all, a
    // field whose name is an SQL word, or when every field is named anyway.
    QueryResult source;
    XcolAggregate xagg;
#ifndef SQLSEL_CORE_ONLY
    // COLUMNAR C2b-2: a plain aggregate read from the column copy (see
    // try_xcol_aggregate). It leaves `source` with the table's columns and no
    // rows; the per-item hooks below take its counts, sums and extremes.
    if (execution.cli && cli::xcol::skip_enabled()) {
        std::string xagg_why;
        // CG-2: with GROUP BY, HAVING, ORDER BY, LIMIT and DISTINCT work on
        // the group rows, which the copy's groups reproduce, so they may ride.
        const bool shape_ok = !group_text.empty() ||
                              (having_text.empty() && order_items.empty() && limit_n < 0 && !select_distinct);
        if (!shape_ok) xagg_why = sql_message(MessageId::SqlselGroupByHavingOrderByLimitOr);
        const bool xagg_used = shape_ok &&
            try_xcol_aggregate(execution, from_clause, where_text, items, xagg, source, xagg_why, group_text);
        if (cli::xcol::report_line(xagg_used)) {
            std::string line = sql_message(MessageId::SqlselXcolSqlselAggregate);
            if (xagg_used) {
                line += xcol_aggregate_used_text(xagg);
            } else {
                line += sql_message(MessageId::SqlselNotReadFromTheColumnCopy, xagg_why);
            }
            diagnostic(execution, DiagnosticCode::Information) << line << "\n";
        }
    }
#endif
#if !defined(SQLSEL_CORE_ONLY) && DOTTALK_HAS_XINDEX
    // INDEX-ONLY MIN/MAX (columnar step 3 I1): when the column copy did not
    // answer, MIN / MAX of tagged fields come from the tags.
    if (!xagg.used && execution.cli && group_text.empty() && having_text.empty() &&
        order_items.empty() && limit_n < 0 && !select_distinct) {
        std::string ix_why;
        const bool ix_used = try_index_aggregate(execution, from_clause, where_text, items, xagg, source, ix_why);
        if (cli::xcol::trace_enabled()) {
            diagnostic(execution, DiagnosticCode::Information)
                << sql_message(ix_used ? MessageId::SqlselReadFromTagS : MessageId::SqlselNotReadFromATag, ix_why);
        }
    }
#endif
    if (!xagg.used) {
        const std::string source_list = aggregate_source_list(execution, from_clause, select_list + " " + tail);
        std::string source_query = "SELECT " + source_list + " FROM " + from_clause;
        if (!where_text.empty()) source_query += " WHERE " + where_text;
        if (!execute_select_term(execution, source_query, &source) || !source.ok) return true;
    }

    // Qualifier fix (2026-12-12): over ONE FROM item the source columns carry
    // no qualifier, and `alias.field` / `table.field` resolve only when the
    // qualifier names that item (resolve_result_column's round-A fallback).
    // A JOIN or comma list leaves this null: its columns are qualified.
    TableRef aggregate_single_table;
    std::string aggregate_single_error;
    const TableRef* const aggregate_table =
        parse_table_ref(from_clause, aggregate_single_table, aggregate_single_error)
            ? &aggregate_single_table : nullptr;

    // AIF-169 item 4: SUM(<expr>). The argument is evaluated once per source
    // row into a hidden __AGGX_n column, and the aggregate then reads that
    // column exactly as it reads a stored one -- so blank-skipping (R28) and
    // NULL-skipping stay in ONE place. A NULL argument row is a Null cell; a
    // produced-absent one stays produced-absent.
    std::size_t materialized_count = 0;
    dottalk::exprglue::TupleViewContext materialize_view_ctx;
    // SPEED ROUND 5, step 4: the argument is evaluated through ONE scratch row
    // that has the source layout; each source row's cells are swapped in and
    // back out. Before, every source row carried its own copy of the column
    // list and grew it by one TupleColumn per materialized argument. Nothing
    // after this point reads a source row's own column list (columns resolve
    // through source.columns), so the per-row lists are dropped once here.
    bool row_columns_dropped = false;
    // An exact expression keeps its exact digits, as a GROUP BY key (DQ-0235
    // step 1) and as an aggregate's argument (step 2).
    const auto materialize_argument = [&](AggregateItem& item) -> bool {
        auto compiled = dottalk::expr::compile_where(item.source);
        if (!compiled) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselCouldNotCompileAggregateArgument, item.source, compiled.error);
            return false;
        }
        // DQ-0234 (2026-12-21 PT): over one FROM item the source columns carry
        // no qualifier, so SUM(D.UnitPrice * D.Quantity) FROM OrderDetails AS D
        // found nothing, while SUM(D.Quantity) worked. A qualified name inside
        // the argument now settles by the bare column's own rule
        // (resolve_result_column): only when the qualifier names that one item
        // and it has the column. Any other name stays as written, so the check
        // below refuses it by the name the statement used.
        if (aggregate_table) {
            dottalk::expr::for_each_field_name(compiled.program.get(), [&](std::string& name) {
                if (name.find('.') == std::string::npos) return;
                std::size_t at = 0;
                std::string ignored;
                if (resolve_result_column(source, name, at, ignored, aggregate_table)) name = source.columns[at].name;
            });
        }
        // Unknown-name fix B: an aggregate argument names source columns only.
        if (const auto unknown = unknown_name_in_layout(compiled.program.get(), source.columns)) {
            std::size_t probe = 0;
            std::string name_error;
            if (aggregate_table || resolve_result_column(source, *unknown, probe, name_error, aggregate_table))
                name_error = aggregate_table
                    ? sql_message(MessageId::SqlselColumn, *unknown, aggregate_table->name)
                    : sql_message(MessageId::SqlselTheAggregateSource, *unknown);
            diagnostic(execution, DiagnosticCode::UnknownColumn) << "SQLSEL: " << name_error << ".\n";
            return false;
        }
        if (!row_columns_dropped) {
            for (auto& row : source.rows) row.columns.clear();
            row_columns_dropped = true;
        }
        dottalk::TupleRow scratch;
        scratch.columns = source.columns;
        const auto swap_in = [&](dottalk::TupleRow& row) {
            scratch.values.swap(row.values);
            scratch.cell_kinds.swap(row.cell_kinds);
            scratch.fragments.swap(row.fragments);
        };
        dottalk::TupleColumn column;
        column.name = "__AGGX_" + std::to_string(materialized_count++);
        column.area_slot = -1;
        column.field = column.name;
        column.ftype = 'C';
        if (!source.rows.empty()) {
            auto& first = source.rows.front();
            if (first.cell_kinds.empty()) first.cell_kinds.assign(first.values.size(), dottalk::TupleCellKind::Present);
            swap_in(first);
            const dottalk::expr::RecordView& typing_view = materialize_view_ctx.view_for(scratch);
            column.ftype = projected_expression_type(compiled.program.get(), &typing_view);
            column.exact_digits = column.ftype == 'N' &&
                                  dottalk::expr::exact_number_type(typing_view, compiled.program.get());
            swap_in(first);
        }
        // CG-1 (DQ-0245): the column copy answered this argument (pure + - * /
        // over N/F fields, so projected_expression_type gives 'N' on every
        // row), and `source` holds no rows to type it from. With rows the row
        // path would have typed it from the first one; with none it stays C.
        if (xagg.used && source.rows.empty() && xagg.rows > 0)
        {
            column.ftype = projected_expression_type(compiled.program.get());
            scratch.values.assign(source.columns.size(), std::string());
            scratch.cell_kinds.assign(source.columns.size(), dottalk::TupleCellKind::Present);
            column.exact_digits = column.ftype == 'N' && dottalk::expr::exact_number_type(
                materialize_view_ctx.view_for(scratch), compiled.program.get());
        }
        if (column.ftype == 'N') column.fdec = 6;   // computed values print %.6f
        PreparedNumeric prepared;
        const bool use_prepared = prepared.prepare(compiled.program.get(), scratch, column.exact_digits);
        for (auto& row : source.rows) {
            if (row.cell_kinds.empty()) {
                row.cell_kinds.assign(row.values.size(), dottalk::TupleCellKind::Present);
            }
            std::string value;
            dottalk::TupleCellKind kind = dottalk::TupleCellKind::Present;
            try {
                if (use_prepared && prepared.row_value(row, value)) {
                    row.values.push_back(std::move(value));
                    row.cell_kinds.push_back(kind);
                    continue;
                }
            } catch (const dottalk::expr::ArithmeticRefusal& ex) {
                diagnostic(execution, DiagnosticCode::Evaluation) << sql_message(MessageId::SqlselAggregateArgumentFailed, item.source, ex.what());
                return false;
            }
            swap_in(row);
            try {
                value = trim(compiled.program->evalString(materialize_view_ctx.view_for(scratch)));
            } catch (const dottalk::exprglue::ProducedAbsentCellAccess&) {
                kind = dottalk::TupleCellKind::ProducedAbsent;
            } catch (const dottalk::expr::SqlNull&) {
                kind = dottalk::TupleCellKind::Null;
            } catch (const std::exception& ex) {
                swap_in(row);
                diagnostic(execution, DiagnosticCode::Evaluation) << sql_message(MessageId::SqlselAggregateArgumentFailed, item.source, ex.what());
                return false;
            }
            swap_in(row);
            row.values.push_back(std::move(value));
            row.cell_kinds.push_back(kind);
        }
        source.columns.push_back(column);
        item.source = column.name;
        return true;
    };

    std::vector<std::size_t> group_positions;
    std::vector<std::string> group_tokens;
    if (!group_text.empty()) {
        group_tokens = split_csv(group_text);
        for (const std::string& raw_token : group_tokens) {
            const std::string token = trim(raw_token);
            // TPC-H gaps round A (2026-12-11): a GROUP BY key may be an
            // expression (EXTRACT(YEAR FROM d), SUBSTR(x,1,2)) or the alias of
            // a select item that is one. It is evaluated once per source row
            // into a hidden column, exactly as an aggregate argument is, and
            // the select item with the same expression then reads that column.
            std::string group_expression;
            if (!is_bare_column(token)) {
                group_expression = token;
            } else {
                std::size_t probe = 0;
                std::string probe_error;
                if (!resolve_result_column(source, token, probe, probe_error, aggregate_table)) {
                    for (const AggregateItem& item : items) {
                        if (item.kind == AggregateKind::None && !is_bare_column(item.source) &&
                            up(item.label) == up(token)) {
                            group_expression = item.source;
                            break;
                        }
                    }
                }
            }
            if (!group_expression.empty()) {
                if (!find_aggregate_calls(group_expression).empty()) {
                    diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselGroupByItemMayNotContainAn, token);
                    return true;
                }
                AggregateItem key_item;
                key_item.source = group_expression;
                if (!materialize_argument(key_item)) return true;
                std::size_t position = 0;
                if (!resolve_result_column(source, key_item.source, position, error, aggregate_table)) {
                    diagnostic(execution, DiagnosticCode::UnknownColumn) << "SQLSEL: " << error << ".\n";
                    return true;
                }
                // A whole-number key (a year, a month) prints as one.
                auto& key_column = source.columns.mut()[position];
                if (key_column.ftype == 'N') {
                    // Read by its digits (DQ-0235): as a double, a key past 15
                    // digits looked whole and lost its last ones.
                    const auto whole_text = [](const std::string& v, std::string& out) {
                        dottalk::expr::ExactDecimal d;
                        if (!dottalk::expr::parse_exact_decimal(v, d)) return false;
                        out = dottalk::expr::exact_to_text(d);
                        return out.find('.') == std::string::npos;
                    };
                    bool whole = true;
                    std::string text;
                    for (const auto& row : source.rows) {
                        if (trim(row.values[position]).empty()) continue;
                        if (!whole_text(row.values[position], text)) { whole = false; break; }
                    }
                    if (whole) {
                        key_column.fdec = 0;
                        for (auto& row : source.rows) {
                            if (!trim(row.values[position]).empty() && whole_text(row.values[position], text))
                                row.values[position] = text;
                        }
                    }
                }
                const std::string want = order_key_text(group_expression);
                for (AggregateItem& item : items) {
                    if (item.kind == AggregateKind::None && !is_bare_column(item.source) &&
                        order_key_text(item.source) == want) {
                        if (item.label == item.source) item.label = trim(item.source);
                        item.source = key_item.source;
                    }
                }
                group_positions.push_back(position);
                continue;
            }
            std::size_t position = 0;
            if (!resolve_result_column(source, token, position, error, aggregate_table)) {
                diagnostic(execution, DiagnosticCode::UnknownColumn) << "SQLSEL: " << error << ".\n";
                return true;
            }
            group_positions.push_back(position);
        }
    }

    for (AggregateItem& item : items) {
        if (item.kind == AggregateKind::None) {
            if (!is_bare_column(item.source)) {
                // AIF-169 item 4: an expression over grouped columns and
                // aggregates. Its aggregates are extracted after HAVING's, and
                // it is evaluated per group once every aggregate is computed.
                item.post_expression = true;
                continue;
            }
            if (!resolve_result_column(source, item.source, item.source_pos, error, aggregate_table)) {
                diagnostic(execution, DiagnosticCode::UnknownColumn) << "SQLSEL: " << error << ".\n";
                return true;
            }
            if (std::find(group_positions.begin(), group_positions.end(), item.source_pos) ==
                group_positions.end()) {
                diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselSelectedColumnMustAppearInGroupBy, item.source);
                return true;
            }
            if (up(item.label) == up(item.source)) {
                item.label = source.columns[item.source_pos].name;
            }
            item.source_type = source.columns[item.source_pos].ftype;
            item.source_decimals = source.columns[item.source_pos].fdec;
        } else if (item.kind != AggregateKind::CountStar) {
            if (item.argument_expression && !materialize_argument(item)) return true;
            if (!resolve_result_column(source, item.source, item.source_pos, error, aggregate_table)) {
                diagnostic(execution, DiagnosticCode::UnknownColumn) << "SQLSEL: " << error << ".\n";
                return true;
            }
            item.source_type = source.columns[item.source_pos].ftype;
            item.source_decimals = aggregate_source_decimals(source, item.source_pos, item.kind);
            const char aggregate_type = static_cast<char>(std::toupper(
                static_cast<unsigned char>(item.source_type)));
            const bool numeric_type = aggregate_type == 'N' || aggregate_type == 'F' ||
                                      aggregate_type == 'B' || aggregate_type == 'Y' ||
                                      aggregate_type == 'I';
            // TPC-DS round 2 (2026-12-11, Q23): a computed column of a relation with no rows has no
            // row to type it from and reads as C. SUM / AVG / ... over no rows is NULL whatever the
            // type, so the refusal applies only when there are rows to see the type in.
            if (numeric_aggregate(item.kind) &&
                !numeric_type && !source.rows.empty()) {
                diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselRequiresANumericColumnGotType, item.label, item.source_type);
                return true;
            }
        }
    }
    const std::size_t visible_item_count = items.size();

    // SQL HAVING may use an aggregate that is not projected. Materialize those
    // as hidden typed columns for predicate evaluation, then remove them before
    // ORDER BY/LIMIT/output. This keeps HAVING set-oriented without requiring a
    // second aggregate evaluator.
    if (!having_text.empty()) {
        const std::string upper_having = up(having_text);
        for (std::size_t cursor = 0; cursor < having_text.size();) {
            std::size_t hit = std::string::npos;
            for (const char* name : {"COUNT", "SUM", "AVG", "MIN", "MAX", "STDDEV_SAMP", "STDDEV", "VAR_SAMP", "VARIANCE"}) {
                const std::size_t candidate = upper_having.find(name, cursor);
                if (candidate != std::string::npos &&
                    (hit == std::string::npos || candidate < hit)) hit = candidate;
            }
            if (hit == std::string::npos) break;
            const std::size_t open = having_text.find('(', hit);
            const std::size_t close = open == std::string::npos
                ? std::string::npos : having_text.find(')', open + 1);
            if (open == std::string::npos || close == std::string::npos) break;
            const std::string expression = trim(having_text.substr(hit, close - hit + 1));
            AggregateItem hidden;
            if (!parse_aggregate_item(expression, hidden, error) ||
                hidden.kind == AggregateKind::None) {
                diagnostic(execution, DiagnosticCode::Unsupported) << sql_message(MessageId::SqlselUnsupportedHavingAggregate, expression);
                return true;
            }
            const bool already_present = std::any_of(items.begin(), items.end(),
                [&](const AggregateItem& item) { return up(item.label) == up(hidden.label); });
            if (!already_present && hidden.kind != AggregateKind::CountStar) {
                if (hidden.argument_expression && !materialize_argument(hidden)) return true;
                if (!resolve_result_column(source, hidden.source, hidden.source_pos, error, aggregate_table)) {
                    diagnostic(execution, DiagnosticCode::UnknownColumn) << "SQLSEL: " << error << ".\n";
                    return true;
                }
                hidden.source_type = source.columns[hidden.source_pos].ftype;
                hidden.source_decimals = aggregate_source_decimals(source, hidden.source_pos, hidden.kind);
                const char type = static_cast<char>(std::toupper(
                    static_cast<unsigned char>(hidden.source_type)));
                const bool numeric = type == 'N' || type == 'F' || type == 'B' ||
                                     type == 'Y' || type == 'I';
                if (numeric_aggregate(hidden.kind) &&
                    !numeric && !source.rows.empty()) {   // round 3: no rows, no type to see (Q49)
                    diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselRequiresANumericColumnGotType, hidden.label, hidden.source_type);
                    return true;
                }
            }
            if (!already_present) items.push_back(std::move(hidden));
            cursor = close + 1;
        }
    }

    // AIF-169 item 4: each aggregate call inside a post expression becomes a
    // hidden aggregate item (shared with an identical visible or HAVING one),
    // and the expression text is rewritten to read it as __AGG_k.
    for (std::size_t index = 0; index < visible_item_count; ++index) {
        if (!items[index].post_expression) continue;
        std::string rewritten = items[index].source;
        const auto calls = find_aggregate_calls(rewritten);
        for (auto call = calls.rbegin(); call != calls.rend(); ++call) {
            const std::string call_text = rewritten.substr(call->begin, call->end - call->begin + 1);
            AggregateItem hidden;
            if (!parse_aggregate_item(call_text, hidden, error) ||
                hidden.kind == AggregateKind::None) {
                diagnostic(execution, DiagnosticCode::Unsupported) << sql_message(MessageId::SqlselUnsupportedAggregateIn,
                call_text, items[index].label, (error.empty() ? std::string() : ": " + error));
                return true;
            }
            std::size_t target = items.size();
            for (std::size_t k = 0; k < items.size(); ++k) {
                if (items[k].kind != AggregateKind::None && up(items[k].label) == up(hidden.label)) {
                    target = k;
                    break;
                }
            }
            if (target == items.size()) {
                if (hidden.kind != AggregateKind::CountStar) {
                    if (hidden.argument_expression && !materialize_argument(hidden)) return true;
                    if (!resolve_result_column(source, hidden.source, hidden.source_pos, error, aggregate_table)) {
                        diagnostic(execution, DiagnosticCode::UnknownColumn) << "SQLSEL: " << error << ".\n";
                        return true;
                    }
                    hidden.source_type = source.columns[hidden.source_pos].ftype;
                    hidden.source_decimals = aggregate_source_decimals(source, hidden.source_pos, hidden.kind);
                    const char type = static_cast<char>(std::toupper(
                        static_cast<unsigned char>(hidden.source_type)));
                    const bool numeric = type == 'N' || type == 'F' || type == 'B' ||
                                         type == 'Y' || type == 'I';
                    if (numeric_aggregate(hidden.kind) &&
                        !numeric && !source.rows.empty()) {
                        diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselRequiresANumericColumnGotType, hidden.label, hidden.source_type);
                        return true;
                    }
                }
                items.push_back(std::move(hidden));
            }
            rewritten.replace(call->begin, call->end - call->begin + 1,
                              "__AGG_" + std::to_string(target));
        }
        items[index].rewritten = rewritten;
    }

    struct Group {
        dottalk::TupleRow key;
        std::vector<const dottalk::TupleRow*> rows;
    };
    std::vector<Group> groups;
    // SINGLE-TABLE ROUND (2026-12-10), step 3: a row is compared with each
    // group's key in place, by exactly tuple_value_equal's rule (same kinds,
    // NULL kinds equal by kind, values by value_equal with the group's value
    // first); the key row -- its columns, values and kinds -- is built only
    // when the row starts a new group, not once per source row.
    const auto row_in_group = [&](const Group& group, const dottalk::TupleRow& row) {
        if (group.key.values.size() != group_positions.size()) return false;
        for (std::size_t k = 0; k < group_positions.size(); ++k) {
            const std::size_t position = group_positions[k];
            const auto left_kind = group.key.cell_kind(k);
            const auto right_kind = row.cell_kind(position);
            if (left_kind != right_kind) return false;
            if (dottalk::is_null_cell(left_kind)) continue;
            if (!value_equal(group.key.values[k], row.values[position])) return false;
        }
        return true;
    };
    // SPEED ROUND 5, step 4: hash grouping. Each group is filed under every
    // combination of its key cells' text and number keys (join_scan_keys:
    // the same split value_equal makes), so a row that row_in_group would
    // match shares at least one bucket with that group. Among the groups the
    // row's buckets name, the LOWEST-numbered one that row_in_group accepts
    // wins -- exactly the group the linear find_if found first.
    std::unordered_map<std::string, std::vector<std::size_t>> group_buckets;
    std::vector<std::string> group_keys;
    std::vector<std::size_t> group_probe;
    const auto row_group_keys = [&](const dottalk::TupleRow& row) {
        group_keys.assign(1, std::string{});
        std::string text_key;
        std::optional<std::string> number_key;
        for (const std::size_t position : group_positions) {
            const auto kind = row.cell_kind(position);
            if (dottalk::is_null_cell(kind)) {
                text_key = "K:" + std::to_string(static_cast<int>(kind));
                number_key.reset();
            } else {
                join_scan_keys(row.values[position], text_key, number_key);
            }
            const std::size_t n = group_keys.size();
            if (number_key) {
                for (std::size_t k = 0; k < n; ++k) {
                    group_keys.push_back(group_keys[k]);
                    group_keys.back().push_back('\x1f');
                    group_keys.back() += *number_key;
                }
            }
            for (std::size_t k = 0; k < n; ++k) {
                group_keys[k].push_back('\x1f');
                group_keys[k] += text_key;
            }
        }
    };
    for (const auto& row : source.rows) {
        if (group_positions.empty()) break;
        row_group_keys(row);
        group_probe.clear();
        for (const auto& key : group_keys) {
            if (auto it = group_buckets.find(key); it != group_buckets.end())
                group_probe.insert(group_probe.end(), it->second.begin(), it->second.end());
        }
        std::sort(group_probe.begin(), group_probe.end());
        auto found = groups.end();
        for (const std::size_t g : group_probe) {
            if (row_in_group(groups[g], row)) { found = groups.begin() + static_cast<std::ptrdiff_t>(g); break; }
        }
        if (found == groups.end()) {
            for (const auto& key : group_keys) group_buckets[key].push_back(groups.size());
            dottalk::TupleRow key;
            for (const std::size_t position : group_positions) {
                key.columns.push_back(source.columns[position]);
                key.values.push_back(row.values[position]);
                key.cell_kinds.push_back(row.cell_kind(position));
            }
            groups.push_back({std::move(key), {&row}});
        } else {
            found->rows.push_back(&row);
        }
    }
    if (group_positions.empty()) {
        groups.clear();
        groups.push_back({{}, {}});
        for (const auto& row : source.rows) groups.front().rows.push_back(&row);
    }
    // CG-2 (DQ-0246): the groups the column copy filed, in the same order,
    // with the same key cells; their counts and sums come from xagg below.
    if (xagg.used && xagg.grouped) {
        if (xagg.groups.size() > 0 && xagg.groups.front().key_values.size() != group_positions.size()) {
            diagnostic(execution, DiagnosticCode::Evaluation)
                << sql_message(MessageId::SqlselInternalErrorTheColumnCopySGroup);
            return true;
        }
        groups.clear();
        for (const auto& xg : xagg.groups) {
            dottalk::TupleRow key;
            for (std::size_t k = 0; k < group_positions.size(); ++k) {
                key.columns.push_back(source.columns[group_positions[k]]);
                key.values.push_back(xg.key_values[k]);
                key.cell_kinds.push_back(xg.key_kinds[k]);
            }
            groups.push_back({std::move(key), {}});
        }
    }

    QueryResult result;
    result.ok = true;
    for (const auto& item : items) {
        dottalk::TupleColumn column;
        column.name = item.label;
        column.field = item.label;
        if (item.post_expression) {
            column.ftype = 'C';   // typed from the first group below
        } else if (item.kind == AggregateKind::None) {
            column = source.columns[item.source_pos];
            column.name = item.label;
            column.field = item.label;
        } else if (item.kind == AggregateKind::Min || item.kind == AggregateKind::Max) {
            column.ftype = item.source_type;
            column.fdec = item.source_decimals;
            column.exact_digits = item.source_pos < source.columns.size() &&   // DQ-0250: a stored value's own text
                                  !column_is_approximate(source.columns[item.source_pos]);
        } else {
            column.ftype = 'N';
            column.fdec = item.kind == AggregateKind::Avg
                ? std::max(2, item.source_decimals)
                : (item.kind == AggregateKind::StddevSamp || item.kind == AggregateKind::VarSamp)
                    ? 6 : item.source_decimals;
            column.exact_digits = item.kind == AggregateKind::Count || item.kind == AggregateKind::CountStar ||
                                  (item.kind == AggregateKind::Sum && item.source_pos < source.columns.size() &&
                                   column_sums_exactly(source.columns[item.source_pos]));   // DQ-0235
        }
        result.columns.push_back(std::move(column));
    }

    std::vector<std::size_t> contributed(items.size(), 0);
    std::vector<std::size_t> blanks(items.size(), 0);
    std::vector<std::size_t> nulls(items.size(), 0);   // AIF-169: reported apart from blanks
    for (const Group& group : groups) {
        dottalk::TupleRow output;
        output.columns = result.columns;
        // The copy's numbers for this group: the one statement-wide set
        // without GROUP BY (C2b-2), or this group's own (CG-2).
        const std::size_t group_index = static_cast<std::size_t>(&group - groups.data());
        const std::vector<XcolAggregateItem>& xitems =
            xagg.grouped && group_index < xagg.groups.size() ? xagg.groups[group_index].items : xagg.items;
        const std::uint64_t xrows =
            xagg.grouped && group_index < xagg.groups.size() ? xagg.groups[group_index].rows : xagg.rows;
        for (std::size_t item_index = 0; item_index < items.size(); ++item_index) {
            const AggregateItem& item = items[item_index];
            if (item.post_expression) {   // filled once every aggregate is known
                output.values.emplace_back();
                output.cell_kinds.push_back(dottalk::TupleCellKind::Present);
                continue;
            }
            if (item.kind == AggregateKind::None) {
                const auto key_it = std::find(group_positions.begin(), group_positions.end(),
                                              item.source_pos);
                const std::size_t key_pos = static_cast<std::size_t>(
                    std::distance(group_positions.begin(), key_it));
                output.values.push_back(group.key.values[key_pos]);
                output.cell_kinds.push_back(group.key.cell_kind(key_pos));
                continue;
            }
            if (item.kind == AggregateKind::CountStar) {
                output.values.push_back(std::to_string(xagg.used ? static_cast<std::size_t>(xrows)
                                                                 : group.rows.size()));
                output.cell_kinds.push_back(dottalk::TupleCellKind::Present);
                continue;
            }

            // SPEED ROUND 5, step 4: COUNT/SUM/AVG stream over the rows (no
            // vector of trimmed copies). std::stod skips leading blanks and
            // stops at trailing ones, so it reads the stored text exactly as
            // it read the trimmed copy.
            const bool streaming = item.kind == AggregateKind::Count ||
                                   item.kind == AggregateKind::Sum || item.kind == AggregateKind::Avg;
            std::vector<std::string> values;
            std::size_t value_count = 0;
            double stream_sum = 0.0;
            const bool exact_sum = (item.kind == AggregateKind::Sum || item.kind == AggregateKind::Avg) &&
                                   item.source_pos < source.columns.size() &&
                                   column_sums_exactly(source.columns[item.source_pos]);   // DQ-0235 step 2
            dottalk::expr::ExactDecimal exact_total;
            try {
                std::unordered_set<std::string> seen_distinct;
                for (const dottalk::TupleRow* row : group.rows) {
                    if (dottalk::is_null_cell(row->cell_kind(item.source_pos))) {
                        ++nulls[item_index];
                        continue;
                    }
                    const std::string& raw = row->values[item.source_pos];
                    // DQ-0084 B2b (ruling B-g): a BLOB's bytes are never "blank";
                    // the empty BLOB is a value, only NULL is not.
                    const bool blob_source = item.source_pos < source.columns.size() &&
                                             source.columns[item.source_pos].ftype == 'W';
                    if (!blob_source &&
                        std::all_of(raw.begin(), raw.end(), [](char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; })) {
                        ++blanks[item_index];
                        continue;
                    }
                    if (item.distinct) {
                        // A number is keyed by its value, anything else by its trimmed text.
                        if (!seen_distinct.insert(in_probe_key(raw)).second) continue;
                    }
                    ++value_count;
                    if (!streaming) values.push_back(trim(raw));
                    else if (exact_sum) exact_total = dottalk::expr::exact_add(exact_total, exact_cell(raw));
                    else if (item.kind != AggregateKind::Count) stream_sum += std::stod(raw);
                    ++contributed[item_index];
                }
            } catch (const dottalk::expr::ArithmeticRefusal& ex) {
                diagnostic(execution, DiagnosticCode::Evaluation) << sql_message(MessageId::SqlselFailed, item.label, ex.what());
                return true;
            }
            if (xagg.used && item_index < xitems.size()) {   // C2b-2 / CG-2: from the column copy
                const XcolAggregateItem& x = xitems[item_index];
                nulls[item_index] += x.nulls;
                blanks[item_index] += x.blanks;
                contributed[item_index] += x.value_count;
                value_count = x.value_count;
                stream_sum = x.sum;
                exact_total = x.total;
                if (!streaming && value_count > 0) values.assign(1, x.chosen);
            }
            // AIF-169 item 4: SUM/AVG/MIN/MAX over no contributing row is SQL
            // NULL. Since P3a it renders .NULL. (owner card 2026-11-29).
            dottalk::TupleCellKind aggregate_kind = dottalk::TupleCellKind::Present;
            if (item.kind == AggregateKind::Count) {
                output.values.push_back(std::to_string(value_count));
            } else if (value_count == 0) {
                output.values.emplace_back();
                aggregate_kind = dottalk::TupleCellKind::Null;
            } else if (item.kind == AggregateKind::StddevSamp || item.kind == AggregateKind::VarSamp) {
                if (value_count < 2) {
                    output.values.emplace_back();
                    aggregate_kind = dottalk::TupleCellKind::Null;
                } else {
                    double mean = 0.0;
                    for (const auto& v : values) mean += std::stod(v);
                    mean /= static_cast<double>(value_count);
                    double squares = 0.0;
                    for (const auto& v : values) { const double d = std::stod(v) - mean; squares += d * d; }
                    double variance = squares / static_cast<double>(value_count - 1);
                    output.values.push_back(format_aggregate_number(
                        item.kind == AggregateKind::VarSamp ? variance : std::sqrt(variance), 6));
                }
            } else if (item.kind == AggregateKind::Sum || item.kind == AggregateKind::Avg) {
                const int decimals = item.kind == AggregateKind::Avg
                    ? std::max(2, item.source_decimals) : item.source_decimals;
                if (exact_sum) {
                    if (item.kind == AggregateKind::Avg)
                        exact_total = dottalk::expr::exact_average(exact_total, value_count, decimals);
                    output.values.push_back(dottalk::expr::exact_to_text(exact_total, decimals));
                } else {
                    double sum = stream_sum;
                    if (item.kind == AggregateKind::Avg) sum /= static_cast<double>(value_count);
                    output.values.push_back(format_aggregate_number(sum, decimals));
                }
            } else {
                std::string chosen = values.front();
                for (std::size_t i = 1; i < values.size(); ++i) {
                    const bool less = value_less(values[i], chosen);
                    if ((item.kind == AggregateKind::Min && less) ||
                        (item.kind == AggregateKind::Max && value_less(chosen, values[i]))) {
                        chosen = values[i];
                    }
                }
                output.values.push_back(std::move(chosen));
            }
            output.cell_kinds.push_back(aggregate_kind);
        }
        result.rows.push_back(std::move(output));
    }

    // AIF-169 item 4: evaluate post expressions per group. The evaluation row
    // is the group key -- every GROUP BY column under its source name, so an
    // expression may use a grouped column it does not project -- plus one
    // __AGG_k cell per aggregate. An empty aggregate is a Null cell there,
    // which is what lets COALESCE(SUM(x), 0) see it.
    for (std::size_t index = 0; index < visible_item_count; ++index) {
        if (!items[index].post_expression) continue;
        auto compiled = dottalk::expr::compile_where(items[index].rewritten);
        if (!compiled) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselCouldNotCompileSelectItem, items[index].label, compiled.error);
            return true;
        }
        dottalk::exprglue::TupleViewContext post_view_ctx;
        for (std::size_t g = 0; g < result.rows.size() && g < groups.size(); ++g) {
            dottalk::TupleRow evaluation = groups[g].key;
            if (evaluation.cell_kinds.empty()) {
                evaluation.cell_kinds.assign(evaluation.values.size(),
                                             dottalk::TupleCellKind::Present);
            }
            for (std::size_t k = 0; k < items.size(); ++k) {
                if (items[k].kind == AggregateKind::None) continue;
                dottalk::TupleColumn column = result.columns[k];
                column.name = "__AGG_" + std::to_string(k);
                column.field = column.name;
                evaluation.columns.push_back(column);
                evaluation.values.push_back(result.rows[g].values[k]);
                evaluation.cell_kinds.push_back(result.rows[g].cell_kind(k));
            }
            const dottalk::expr::RecordView& view = post_view_ctx.view_for(evaluation);
            if (g == 0) {
                result.columns.mut()[index].ftype = projected_expression_type(compiled.program.get(), &view);
                result.columns.mut()[index].exact_digits = result.columns[index].ftype == 'N' &&   // DQ-0235
                    dottalk::expr::exact_number_type(view, compiled.program.get());
            }
            dottalk::TupleRow& out = result.rows[g];
            try {
                out.values[index] = trim(compiled.program->evalString(view));
                out.cell_kinds[index] = dottalk::TupleCellKind::Present;
            } catch (const dottalk::exprglue::ProducedAbsentCellAccess&) {
                out.values[index].clear();
                out.cell_kinds[index] = dottalk::TupleCellKind::ProducedAbsent;
            } catch (const dottalk::expr::SqlNull&) {
                out.values[index].clear();
                out.cell_kinds[index] = dottalk::TupleCellKind::Null;
            } catch (const dottalk::expr::ArithmeticRefusal& ex) {
                diagnostic(execution, DiagnosticCode::Evaluation) << sql_message(MessageId::SqlselSelectItemFailed, items[index].label, ex.what());
                return true;
            } catch (const std::exception& ex) {
                diagnostic(execution, DiagnosticCode::Evaluation) << sql_message(MessageId::SqlselSelectItemFailedAColumnUsedOutside, items[index].label, ex.what());
                return true;
            }
        }
        for (auto& row : result.rows) {
            row.columns.mut()[index].ftype = result.columns[index].ftype;
            row.columns.mut()[index].exact_digits = result.columns[index].exact_digits;
        }
    }

    if (!having_text.empty()) {
        std::string rewritten = having_text;
        // Longest label first, so SUM(AMT) is not cut short by a shorter one.
        std::vector<std::size_t> by_length;
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (items[i].kind != AggregateKind::None) by_length.push_back(i);
        }
        std::stable_sort(by_length.begin(), by_length.end(), [&](std::size_t a, std::size_t b) {
            return items[a].label.size() > items[b].label.size();
        });
        for (const std::size_t i : by_length) {
            replace_ci_all(rewritten, items[i].label, "__AGG_" + std::to_string(i));
        }
        auto compiled = dottalk::expr::compile_where(rewritten);
        if (!compiled) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselCouldNotCompileTheHavingPredicate, having_text, compiled.error);
            return true;
        }
        dottalk::exprglue::TupleViewContext having_view_ctx;   // PERF-1a
        std::vector<dottalk::TupleRow> retained;
        for (auto& row : result.rows) {
            dottalk::TupleRow evaluation = row;
            for (std::size_t i = 0; i < items.size(); ++i) {
                if (items[i].kind != AggregateKind::None) {
                    evaluation.columns.mut()[i].name = "__AGG_" + std::to_string(i);
                    evaluation.columns.mut()[i].field = evaluation.columns[i].name;
                }
            }
            const PredicateVerdict verdict = evaluate_tuple_predicate(compiled.program.get(), evaluation, having_view_ctx);
            if (verdict.state == PredicateState::Error) {
                diagnostic(execution, DiagnosticCode::Evaluation) << sql_message(MessageId::SqlselHavingEvaluationFailed, verdict.error);
                return true;
            }
            if (verdict.state == PredicateState::True) retained.push_back(std::move(row));
        }
        result.rows = std::move(retained);
    }

    if (items.size() > visible_item_count) {
        result.columns.resize(visible_item_count);
        for (auto& row : result.rows) {
            row.columns = result.columns;
            row.values.resize(visible_item_count);
            row.cell_kinds.resize(visible_item_count);
        }
        items.resize(visible_item_count);
        contributed.resize(visible_item_count);
        blanks.resize(visible_item_count);
        nulls.resize(visible_item_count);
    }

    if (select_distinct) {
        const std::size_t before = result.rows.size();
        distinct_rows(result.rows);
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselDistinctReducedRowSToRowS, before, result.rows.size());
    }
    if (!order_items.empty()) {
        const long long top_n = select_distinct ? -1 : limit_n;
        map_order_keys_to_select_items(select_list, result, order_items, aggregate_table);
        if (!sort_query_result(result, order_items, top_n, error, aggregate_table)) {
            diagnostic(execution, DiagnosticCode::UnknownColumn) << "SQLSEL: ORDER BY " << error << ".\n";
            return true;
        }
        // One key keeps the wording specs pin; several keys name the count.
        if (order_items.size() == 1) {
            const OrderItemText& one = order_items.front();
            diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselAggregateOrderByMaterializedSortOverGroup,
                one.key, (one.descending ? " DESC" : " ASC"), (one.nulls == NullsOrder::Default ? "" : nulls_order_label(one.descending, one.nulls)), result.rows.size());
        } else {
            diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselAggregateOrderByKeysMaterializedSortOver,
                order_items.size(), result.rows.size());
        }
    }
    const std::size_t before_limit = result.rows.size();
    if (limit_n >= 0 && result.rows.size() > static_cast<std::size_t>(limit_n)) {
        result.rows.resize(static_cast<std::size_t>(limit_n));
    }

    for (std::size_t i = 0; i < items.size(); ++i) {
        if (items[i].kind != AggregateKind::None &&
            items[i].kind != AggregateKind::CountStar && (blanks[i] + nulls[i]) > 0) {
            // AIF-169 (2026-11-29): a NULL is not a blank (R3), so the split
            // names them apart. With no NULL the line reads exactly as before.
            std::string skipped;
            if (blanks[i] > 0) skipped = std::to_string(blanks[i]) + sql_message(MessageId::SqlselBlank);
            if (nulls[i] > 0) {
                if (!skipped.empty()) skipped += ", ";
                skipped += std::to_string(nulls[i]) + " NULL";
            }
            diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselAggregateOfRowSCarriedAValue,
                items[i].label, contributed[i], (contributed[i] + blanks[i] + nulls[i]), skipped);
        }
    }
    diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselAggregationProducedGroupRowSFromSource,
                result.rows.size(), (xagg.used ? static_cast<std::size_t>(xagg.rows) : source.rows.size()));
    if (result_out) *result_out = std::move(result);
    else emit_query_result(execution, result);
    if (limit_n >= 0 && before_limit > static_cast<std::size_t>(limit_n)) {
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselLimitReachedMoreRowSAvailable,
                (before_limit - static_cast<std::size_t>(limit_n)));
    }
    return true;
}

void print_statement_usage() {
#ifndef SQLSEL_CORE_ONLY
    SqlCliMessages messages;
#endif
    std::cout
        << sql_message(MessageId::SqlselUsage, dottalk::kProducedAbsentMarker);
}

// TPC-H gaps round B (2026-12-11, owner card "Fix the slowdown first", then
// B): a subquery predicate over a JOINED outer query (Q02, Q16, Q17, Q18, Q20,
// Q21). The WHERE is split at top-level AND; the conditions with no subquery
// go to the join exactly as before (pushdown, planned order, hash keys), and
// the subquery conditions are then decided for each joined row by the same
// evaluator a single-table query uses (evaluate_sql_predicate: EXISTS, IN,
// scalar comparisons, the OI-078 AND/OR split, the PR 55 hash semi-join, and
// the grouped plan for a correlated aggregate). A WHERE with a top-level OR
// keeps every condition for the per-row pass. The kept rows are projected,
// made DISTINCT, ordered and limited as the join would have done.
bool execute_join_subquery_where(QueryExecution& execution, const std::string& select_list,
                                 const std::string& from_clause, const std::string& where_text,
                                 bool select_distinct, const std::string& order_field, bool order_desc,
                                 NullsOrder order_nulls, long long limit_n, QueryResult* result_out) {
    if (result_out) *result_out = QueryResult{};
    std::vector<std::string> plain;
    std::vector<std::string> post;
    if (split_top_level_bool(where_text, "OR").size() >= 2) {
        post.push_back(trim(where_text));
    } else {
        for (const std::string& part : split_top_level_bool(where_text, "AND")) {
            if (part.empty()) {
                diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselEmptyConditionBesideAndInTheWhere);
                return true;
            }
            (find_subquery_paren(part) == std::string::npos ? plain : post).push_back(part);
        }
    }
    // An UNCORRELATED `col [NOT] IN (SELECT ...)` with a short numeric answer
    // runs once here and becomes a literal list, so it joins the plain
    // conditions and filters a table BEFORE the join (TPC-H Q18: two order
    // keys instead of 60,000 joined rows tested one by one). Not done, and
    // left to the per-row pass, when the answer holds a NULL (NOT IN would
    // then be UNKNOWN), is not numeric, or has more than 256 values.
    {
        const std::vector<std::string> outer_aliases = from_clause_aliases(from_clause);
        std::vector<std::string> still_post;
        for (const std::string& part : post) {
            const std::size_t open = find_subquery_paren(part);
            const std::size_t close = open == std::string::npos ? open : matching_paren(part, open);
            bool rewritten = false;
            if (close != std::string::npos && trim(part.substr(close + 1)).empty()) {
                std::string prefix = trim(part.substr(0, open));
                const std::string sub_sql = trim(part.substr(open + 1, close - open - 1));
                bool negated = false;
                const std::size_t in_pos = find_kw(prefix, "IN");
                bool shape = in_pos != std::string::npos && in_pos + 2 == prefix.size();
                std::string left;
                if (shape) {
                    left = trim(prefix.substr(0, in_pos));
                    const std::size_t not_pos = find_kw(left, "NOT");
                    if (not_pos != std::string::npos && not_pos + 3 == left.size()) {
                        negated = true;
                        left = trim(left.substr(0, not_pos));
                    }
                    shape = is_bare_column(left);
                }
                bool correlated = false;
                for (const auto& alias : outer_aliases) if (text_names_qualifier(sub_sql, alias)) correlated = true;
                if (shape && !correlated) {
                    QueryResult answer;
                    if (!execute_select_term(execution, sub_sql, &answer) || !answer.ok) return true;
                    if (answer.columns.size() == 1) {
                        const char type = static_cast<char>(std::toupper(static_cast<unsigned char>(answer.columns[0].ftype)));
                        bool usable = (type == 'N' || type == 'F' || type == 'I' || type == 'B' || type == 'Y') &&
                                      answer.rows.size() <= 256;
                        std::string list;
                        for (const auto& row : answer.rows) {
                            if (!usable) break;
                            const std::string v = trim(row.values.empty() ? std::string() : row.values[0]);
                            if (dottalk::is_null_cell(row.cell_kind(0)) || !is_numeric_literal(v)) { usable = false; break; }
                            list += (list.empty() ? "" : ", ") + v;
                        }
                        if (usable) {
                            std::string literal;
                            if (answer.rows.empty()) literal = negated ? "1 = 1" : "1 = 0";
                            else literal = left + (negated ? " NOT IN (" : " IN (") + list + ")";
                            diagnostic(execution, DiagnosticCode::Information)
                                << sql_message(MessageId::SqlselInSubqueryRunOnceValueSFiltered, answer.rows.size());
                            plain.push_back(literal);
                            rewritten = true;
                        }
                    }
                }
            }
            if (!rewritten) still_post.push_back(part);
        }
        post.swap(still_post);
    }
    std::string plain_where;
    for (const std::string& part : plain) plain_where += (plain_where.empty() ? "" : " AND ") + part;
    if (post.empty() && !select_distinct) {
        return execute_join(execution, select_list, from_clause, plain_where, order_field, order_desc,
                            order_nulls, limit_n, result_out) || true;
    }
    std::string post_where;
    for (const std::string& part : post) post_where += (post_where.empty() ? "" : " AND ") + part;

    QueryResult joined;
    if (!execute_join(execution, "*", from_clause, plain_where, "", false, NullsOrder::Default, -1, &joined) ||
        !joined.ok) {
        return true;
    }

    SubqueryRuntime runtime;
    dottalk::TupleRow scratch;
    scratch.columns = joined.columns;
    std::vector<dottalk::TupleRow> kept;
    const std::size_t joined_rows = joined.rows.size();
    for (auto& row : joined.rows) {
        scratch.values.swap(row.values);
        scratch.cell_kinds.swap(row.cell_kinds);
        scratch.fragments.swap(row.fragments);
        PredicateState verdict = PredicateState::True;
        std::string error;
        const bool ok = post_where.empty() ||
                        evaluate_sql_predicate(execution, post_where, scratch, runtime, verdict, error);
        scratch.values.swap(row.values);
        scratch.cell_kinds.swap(row.cell_kinds);
        scratch.fragments.swap(row.fragments);
        if (!ok) {
            diagnostic(execution, DiagnosticCode::Unsupported) << sql_message(MessageId::SqlselSubqueryPredicateFailed, error);
            return true;
        }
        if (verdict == PredicateState::True) kept.push_back(std::move(row));
    }
    joined.rows = std::move(kept);
    for (auto& row : joined.rows) {
        if (row.columns.empty()) row.columns = joined.columns;
    }
    diagnostic(execution, DiagnosticCode::Information)
        << sql_message(MessageId::SqlselSubqueryPredicateOverAJoinedQueryJoined,
                joined_rows, joined.rows.size(), runtime.uncorrelated_evaluations, runtime.correlated_evaluations);

    QueryResult result;
    std::string error;
    std::string count_norm;
    for (const char c : select_list) if (!std::isspace(static_cast<unsigned char>(c))) count_norm.push_back(c);
    if (up(count_norm) == "COUNT(*)") {
        result.columns.push_back({"COUNT(*)", -1, "COUNT(*)", 'N', 10, 0});
        dottalk::TupleRow row;
        row.columns = result.columns;
        row.values.push_back(std::to_string(joined.rows.size()));
        result.rows.push_back(std::move(row));
        result.ok = true;
        if (result_out) *result_out = std::move(result);
        else emit_query_result(execution, result);
        return true;
    }
    if (!project_query_expressions(select_list, joined, result, error)) {
        diagnostic(execution, DiagnosticCode::Syntax) << "SQLSEL: " << error << ".\n";
        return true;
    }
    result.ok = true;
    if (select_distinct) distinct_rows(result.rows);
    if (!order_field.empty()) {
        OrderItemText item;
        item.key = order_field;
        item.descending = order_desc;
        item.nulls = order_nulls;
        if (!sort_query_result(result, {item}, select_distinct ? -1 : limit_n, error)) {
            diagnostic(execution, DiagnosticCode::Syntax) << "SQLSEL: " << error << ".\n";
            return true;
        }
    }
    if (limit_n >= 0 && result.rows.size() > static_cast<std::size_t>(limit_n)) {
        result.rows.resize(static_cast<std::size_t>(limit_n));
    }
    if (result_out) {
        *result_out = std::move(result);
    } else {
        emit_query_result(execution, result);
    }
    return true;
}

// TPC-H gaps round C (2026-12-11): register one materialized relation under
// `name`, renaming its columns when a column list was given. Returns false
// with `error` when the list does not match the relation's width.
bool register_relation(QueryExecution& execution, const std::string& name, QueryResult&& relation,
                       const std::vector<std::string>& column_names, std::string& error) {
    if (!column_names.empty()) {
        if (column_names.size() != relation.columns.size()) {
            error = "'" + name + sql_message(MessageId::SqlselNamesColumnSButItsQueryReturns,
                std::to_string(column_names.size()), std::to_string(relation.columns.size()));
            return false;
        }
        for (std::size_t i = 0; i < column_names.size(); ++i) {
            relation.columns.mut()[i].name = column_names[i];
            relation.columns.mut()[i].field = column_names[i];
        }
    }
    for (auto& column : relation.columns.mut()) {
        // A relation's columns answer to their label alone (no qualifier).
        const std::string field = relation_column_field(column);
        column.name = field;
        column.field = field;
        column.area_slot = -1;
    }
    // A computed numeric column (no declared width) carries the decimals its
    // values show, so SUM over it keeps them (TPC-H Q07/Q09 volume, amount).
    for (std::size_t i = 0; i < relation.columns.size(); ++i) {
        auto& column = relation.columns.mut()[i];
        const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(column.ftype)));
        if ((t != 'N' && t != 'F') || column.flen != 0) continue;
        column.fdec = shown_decimals(relation.rows, i, column.fdec, 15);
    }
    // TPC-DS round 3 (Q51): a relation holds values. An outer-join miss
    // inside it (printed <UNMATCHED> by the join itself) is SQL NULL once it
    // is a derived table, WITH result, ROLLUP or window relation.
    for (auto& row : relation.rows)
        for (auto& kind : row.cell_kinds)
            if (kind == dottalk::TupleCellKind::ProducedAbsent) kind = dottalk::TupleCellKind::Null;
    for (auto& row : relation.rows) row.columns.clear();   // the relation holds the layout once
    relation.ok = true;
    execution.relations[up(name)] = std::make_shared<QueryResult>(std::move(relation));
    return true;
}

bool register_view(QueryExecution& execution, const std::string& name, const std::string& key) {
    const std::string* text = execution.context.find_view(name);
    if (!text) return false;
    const xbase::DbArea* table =
        execution.context.resolve_table ? execution.context.resolve_table(name) : nullptr;
    if (table && table->isOpen()) {
        if (execution.views_hidden.insert(key).second)
            diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselIsAnOpenTableAndAlsoA, name);
        return false;
    }
    auto pending = std::make_shared<QueryExecution::PendingRelation>();
    pending->body = *text;
    pending->label = sql_message(MessageId::SqlselView, name);
    pending->view = true;
    execution.pending_relations[key] = std::move(pending);
    return true;
}

// A view's text means what it meant when it was added: it sees the open tables
// and the other views, never the WITH names or derived tables of the statement
// that reads it. Which fields to decode is worked out from the view's own text.
struct ViewScope {
    QueryExecution& execution;
    decltype(QueryExecution::relations) relations;
    decltype(QueryExecution::pending_relations) pending;
    bool all_fields;
    std::unordered_set<std::string> referenced_fields;
    ViewScope(QueryExecution& e, const std::string& key, const std::string& body)
        : execution(e), relations(std::move(e.relations)), pending(std::move(e.pending_relations)),
          all_fields(e.all_fields), referenced_fields(std::move(e.referenced_fields)) {
        e.relations.clear();
        e.pending_relations.clear();
        e.referenced_fields.clear();
        if (e.cli || e.context.decode_field)
            e.all_fields = !statement_field_references(body, e.referenced_fields);
        e.views_running.push_back(key);
    }
    ~ViewScope() {
        execution.views_running.pop_back();
        execution.relations = std::move(relations);
        execution.pending_relations = std::move(pending);
        execution.all_fields = all_fields;
        execution.referenced_fields = std::move(referenced_fields);
    }
    ViewScope(const ViewScope&) = delete;
    ViewScope& operator=(const ViewScope&) = delete;
};

const QueryResult* materialize_view(QueryExecution& execution, const std::string& key,
                                    const std::string& body, const std::string& label) {
    const auto done = execution.view_results.find(key);
    if (done == execution.view_results.end()) {
        const auto& chain = execution.views_running;
        if (std::find(chain.begin(), chain.end(), key) != chain.end()) {
            std::string path;
            for (const auto& name : chain) path += name + " -> ";
            diagnostic(execution, DiagnosticCode::Unsupported) << sql_message(MessageId::SqlselReadsItself, label, path, key);
            return nullptr;
        }
        QueryResult rows;
        bool ran = false;
        {
            const ViewScope scope(execution, key, body);
            ran = try_execute_select(execution, body, &rows) && rows.ok;
        }
        if (!ran) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselFailed2, label);
            return nullptr;
        }
        const std::size_t count = rows.rows.size();
        std::string error;
        if (!register_relation(execution, key, std::move(rows), {}, error)) {
            diagnostic(execution, DiagnosticCode::Syntax) << "SQLSEL: " << label << ": " << error << ".\n";
            return nullptr;
        }
        execution.view_results[key] = execution.relations[key];
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselRunOnceRowSKeptInMemory, label, count);
    }
    execution.relations[key] = execution.view_results[key];
    execution.pending_relations.erase(key);
    return execution.relations[key].get();
}

const QueryResult* materialize_pending_relation(QueryExecution& execution, const std::string& key) {
    const auto it = execution.pending_relations.find(key);
    if (it == execution.pending_relations.end()) return nullptr;
    const auto pending = it->second;   // keep it alive while it runs
    if (pending->view) return materialize_view(execution, key, pending->body, pending->label);
    if (pending->running) {
        diagnostic(execution, DiagnosticCode::Unsupported) << sql_message(MessageId::SqlselReadsItselfRecursiveWithIsNotSupported, pending->label);
        return nullptr;
    }
    pending->running = true;
    QueryResult relation;
    const bool ran = try_execute_select(execution, pending->body, &relation) && relation.ok;
    pending->running = false;
    if (!ran) {
        diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselFailed2, pending->label);
        return nullptr;
    }
    const std::size_t rows = relation.rows.size();
    std::string error;
    if (!register_relation(execution, key, std::move(relation), pending->columns, error)) {
        diagnostic(execution, DiagnosticCode::Syntax) << "SQLSEL: " << pending->label << ": " << error << ".\n";
        return nullptr;
    }
    execution.pending_relations.erase(key);
    diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselRunOnceRowSKeptInMemory, pending->label, rows);
    return execution.relations[key].get();
}

// `( a, b, c )` at `open` -> the names; false when it is not a plain list.
bool parse_column_name_list(const std::string& text, std::size_t open, std::size_t& close,
                            std::vector<std::string>& names) {
    names.clear();
    close = matching_paren(text, open);
    if (close == std::string::npos) return false;
    for (const auto& item : split_csv(text.substr(open + 1, close - open - 1))) {
        const std::string name = trim(item);
        if (name.empty() || !is_bare_column(name) || name.find('.') != std::string::npos) return false;
        names.push_back(name);
    }
    return !names.empty();
}

std::size_t skip_spaces(const std::string& text, std::size_t at) {
    while (at < text.size() && std::isspace(static_cast<unsigned char>(text[at]))) ++at;
    return at;
}

std::size_t read_identifier(const std::string& text, std::size_t at, std::string& out) {
    out.clear();
    while (at < text.size() &&
           (std::isalnum(static_cast<unsigned char>(text[at])) || text[at] == '_')) {
        out.push_back(text[at]);
        ++at;
    }
    return at;
}

// Restores the statement's relation names when a WITH scope ends.
struct RelationScope {
    QueryExecution& execution;
    std::unordered_map<std::string, std::shared_ptr<QueryResult>> saved;
    std::unordered_map<std::string, std::shared_ptr<QueryExecution::PendingRelation>> saved_pending;
    explicit RelationScope(QueryExecution& e)
        : execution(e), saved(e.relations), saved_pending(e.pending_relations) {}
    ~RelationScope() {
        execution.relations = std::move(saved);
        execution.pending_relations = std::move(saved_pending);
    }
};

// `WITH name [(cols)] AS (query) [, ...] <rest>`: materializes each named
// query in order (a later one may read an earlier one) and returns the rest.
// Returns false after reporting a refusal; `rest` empty means not a WITH.
bool materialize_with_clause(QueryExecution& execution, const std::string& text, std::string& rest) {
    rest.clear();
    if (find_kw(text, "WITH") != 0) return true;
    std::size_t at = skip_spaces(text, 4);
    std::string word;
    {
        std::string probe;
        read_identifier(text, at, probe);
        if (up(probe) == "RECURSIVE") {
            diagnostic(execution, DiagnosticCode::Unsupported)
                << sql_message(MessageId::SqlselWithRecursiveIsNotSupportedOnlyNon);
            return false;
        }
    }
    for (;;) {
        std::string name;
        at = read_identifier(text, skip_spaces(text, at), name);
        if (name.empty()) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselWithExpectsNameAsQuery);
            return false;
        }
        at = skip_spaces(text, at);
        std::vector<std::string> column_names;
        if (at < text.size() && text[at] == '(') {
            std::size_t close = 0;
            if (!parse_column_name_list(text, at, close, column_names)) {
                diagnostic(execution, DiagnosticCode::Syntax)
                    << sql_message(MessageId::SqlselWithHasAMalformedColumnList, name);
                return false;
            }
            at = skip_spaces(text, close + 1);
        }
        at = read_identifier(text, at, word);
        if (up(word) != "AS") {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselWithExpectsAsQuery, name);
            return false;
        }
        at = skip_spaces(text, at);
        if (at >= text.size() || text[at] != '(') {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselWithExpectsAsQuery, name);
            return false;
        }
        const std::size_t close = matching_paren(text, at);
        if (close == std::string::npos) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselWithHasAnUnbalanced, name);
            return false;
        }
        auto pending = std::make_shared<QueryExecution::PendingRelation>();
        pending->body = trim(text.substr(at + 1, close - at - 1));
        pending->columns = column_names;
        pending->label = "WITH " + name;
        const std::string key = up(name);
        execution.relations.erase(key);   // a WITH name shadows an earlier one
        execution.pending_relations[key] = std::move(pending);
        at = skip_spaces(text, close + 1);
        if (at < text.size() && text[at] == ',') { ++at; continue; }
        break;
    }
    rest = trim(text.substr(at));
    if (rest.empty()) {
        diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselWithMustBeFollowedByASelect);
        return false;
    }
    return true;
}

// Derived tables: every `(SELECT ...) [AS] alias [(cols)]` in the FROM clause
// at depth 0 (after FROM, JOIN or a comma) runs ONCE, is registered as
// __DT<n>, and is replaced in the text by `__DT<n> AS alias`. Inner derived
// tables are handled when the inner query itself runs. Returns false after
// reporting a refusal.
// TPC-DS round 3 (Q87): `(SELECT ...) EXCEPT (SELECT ...) EXCEPT (...)` --
// set-operation operands written in parentheses. An operand that is one plain
// SELECT (no set operation, ORDER BY or LIMIT of its own) loses its
// parentheses, which changes nothing; any other text is returned unchanged.
std::string unwrap_setop_operands(const std::string& text) {
    std::vector<std::string> pieces;   // operand, keyword, operand, ...
    std::size_t start = 0;
    for (std::size_t i = 0; i < text.size();) {
        std::size_t best = std::string::npos;
        std::string kw;
        for (const char* k : {"UNION", "EXCEPT", "INTERSECT"}) {
            const std::size_t at = find_kw(text, k, i);
            if (at < best) { best = at; kw = k; }
        }
        if (best == std::string::npos) break;
        std::size_t after = best + kw.size();
        std::size_t probe = after;
        while (probe < text.size() && std::isspace(static_cast<unsigned char>(text[probe]))) ++probe;
        if (find_kw(text, "ALL", probe) == probe) after = probe + 3;
        pieces.push_back(trim(text.substr(start, best - start)));
        pieces.push_back(trim(text.substr(best, after - best)));
        start = after;
        i = after;
    }
    if (pieces.empty()) return text;
    pieces.push_back(trim(text.substr(start)));
    std::string out;
    for (std::size_t p = 0; p < pieces.size(); ++p) {
        std::string piece = pieces[p];
        if (p % 2 == 0 && piece.size() >= 2 && piece.front() == '(' && matching_paren(piece, 0) == piece.size() - 1) {
            const std::string inner = trim(piece.substr(1, piece.size() - 2));
            bool plain = find_kw(inner, "SELECT") == 0;
            for (const char* k : {"UNION", "EXCEPT", "INTERSECT", "ORDER", "LIMIT"})
                if (find_kw(inner, k) != std::string::npos) plain = false;
            if (plain) piece = inner;
        }
        out += (out.empty() ? "" : " ") + piece;
    }
    return out;
}

// TPC-DS round 3 (Q06): `<number> * (SELECT <one item> ...)` -- a numeric
// factor outside a scalar subquery -- is written inside it,
// `(SELECT <number> * <item> ...)`. The answer is the same (a NULL or empty
// answer stays NULL), and the subquery predicate is then the plain scalar
// comparison the per-row and grouped plans read.
std::string fold_factor_into_subquery(std::string text) {
    for (std::size_t at = 0; (at = text.find('(', at)) != std::string::npos; ++at) {
        const std::size_t inner_start = skip_spaces(text, at + 1);
        if (find_kw(text.substr(inner_start, 6), "SELECT") != 0) continue;
        std::size_t back = at;
        while (back > 0 && std::isspace(static_cast<unsigned char>(text[back - 1]))) --back;
        if (back == 0 || text[back - 1] != '*') continue;
        std::size_t num_end = back - 1;
        while (num_end > 0 && std::isspace(static_cast<unsigned char>(text[num_end - 1]))) --num_end;
        std::size_t num_start = num_end;
        while (num_start > 0 && (std::isdigit(static_cast<unsigned char>(text[num_start - 1])) || text[num_start - 1] == '.'))
            --num_start;
        if (num_start == num_end) continue;
        if (num_start > 0 && (std::isalnum(static_cast<unsigned char>(text[num_start - 1])) || text[num_start - 1] == '_'))
            continue;
        const std::string number = text.substr(num_start, num_end - num_start);
        if (!is_numeric_literal(number)) continue;
        const std::size_t close = matching_paren(text, at);
        if (close == std::string::npos) break;
        const std::string body = text.substr(inner_start + 6, close - inner_start - 6);
        const std::size_t from = find_kw(body, "FROM");
        if (from == std::string::npos || has_top_level_comma(body.substr(0, from))) continue;
        for (const char* k : {"UNION", "EXCEPT", "INTERSECT"})
            if (find_kw(body, k) != std::string::npos) goto next;
        {
            std::string item = add_implicit_aliases(trim(body.substr(0, from)));
            std::string alias;
            if (const std::size_t as_pos = find_kw(item, "AS"); as_pos != std::string::npos) {
                alias = " AS " + trim(item.substr(as_pos + 2));
                item = trim(item.substr(0, as_pos));
            }
            const auto calls = find_aggregate_calls(item);
            const bool lone = is_bare_column(item) ||
                              (calls.size() == 1 && calls[0].begin == 0 && calls[0].end + 1 == item.size());
            const std::string rebuilt = "(SELECT " + number + " * " + (lone ? item : "(" + item + ")") + alias + " " +
                                        body.substr(from) + ")";
            text = text.substr(0, num_start) + rebuilt + text.substr(close + 1);
            at = num_start + rebuilt.size() - 1;
        }
        next:;
    }
    return text;
}

bool materialize_derived_tables(QueryExecution& execution, std::string& tail) {
    const std::size_t from_pos = find_kw(tail, "FROM");
    if (from_pos == std::string::npos) return true;
    std::size_t clause_end = tail.size();
    for (const char* kw : {"WHERE", "GROUP", "HAVING", "ORDER", "LIMIT"}) {
        const std::size_t at = find_kw(tail, kw, from_pos + 4);
        if (at != std::string::npos) clause_end = std::min(clause_end, at);
    }
    std::size_t i = from_pos + 4;
    bool in_single = false;
    while (i < clause_end) {
        const char c = tail[i];
        if (c == '\'') { in_single = !in_single; ++i; continue; }
        if (in_single) { ++i; continue; }
        if (c != '(') { ++i; continue; }
        const std::size_t close = matching_paren(tail, i);
        if (close == std::string::npos) return true;   // the parser reports it
        std::string inner = trim(tail.substr(i + 1, close - i - 1));
        if (!inner.empty() && inner.front() == '(') inner = unwrap_setop_operands(inner);
        // What precedes the paren: FROM, JOIN, LATERAL or ','.
        std::size_t back = i;
        while (back > 0 && std::isspace(static_cast<unsigned char>(tail[back - 1]))) --back;
        std::size_t word_start = back;
        while (word_start > 0 && (std::isalnum(static_cast<unsigned char>(tail[word_start - 1])) ||
                                  tail[word_start - 1] == '_')) --word_start;
        const std::string before = up(tail.substr(word_start, back - word_start));
        const bool after_comma = back > 0 && tail[back - 1] == ',' && word_start == back;
        const bool query_inside = find_kw(inner, "SELECT") == 0 || find_kw(inner, "WITH") == 0;
        if (!query_inside || !(before == "FROM" || before == "JOIN" || before == "LATERAL" || after_comma)) {
            i = close + 1;
            continue;
        }
        if (before == "LATERAL") {
            diagnostic(execution, DiagnosticCode::Unsupported)
                << sql_message(MessageId::SqlselLateralDerivedTablesAreNotSupportedA);
            return false;
        }
        std::size_t at = skip_spaces(tail, close + 1);
        std::string word;
        std::size_t next = read_identifier(tail, at, word);
        if (up(word) == "AS") {
            at = skip_spaces(tail, next);
            next = read_identifier(tail, at, word);
        }
        static const std::unordered_set<std::string> not_alias = {
            "", "JOIN", "INNER", "LEFT", "RIGHT", "FULL", "OUTER", "CROSS", "ON", "WHERE", "GROUP",
            "HAVING", "ORDER", "LIMIT", "UNION", "EXCEPT", "INTERSECT"};
        if (not_alias.count(up(word))) {
            diagnostic(execution, DiagnosticCode::Syntax)
                << sql_message(MessageId::SqlselADerivedTableNeedsAnAliasSelect);
            return false;
        }
        const std::string alias = word;
        std::size_t end = next;
        std::vector<std::string> column_names;
        const std::size_t after_alias = skip_spaces(tail, next);
        if (after_alias < tail.size() && tail[after_alias] == '(') {
            std::size_t list_close = 0;
            if (!parse_column_name_list(tail, after_alias, list_close, column_names)) {
                diagnostic(execution, DiagnosticCode::Syntax)
                    << sql_message(MessageId::SqlselDerivedTableHasAMalformedColumnList, alias);
                return false;
            }
            end = list_close + 1;
        }
        const std::string name = "__DT" + std::to_string(++execution.derived_counter);
        auto pending = std::make_shared<QueryExecution::PendingRelation>();
        pending->body = inner;
        pending->columns = column_names;
        pending->label = sql_message(MessageId::SqlselDerivedTable, alias);
        execution.pending_relations[up(name)] = std::move(pending);
        const std::string replacement = name + " AS " + alias;
        tail.replace(i, end - i, replacement);
        const std::ptrdiff_t delta = static_cast<std::ptrdiff_t>(replacement.size()) -
                                     static_cast<std::ptrdiff_t>(end - i);
        clause_end = static_cast<std::size_t>(static_cast<std::ptrdiff_t>(clause_end) + delta);
        i += replacement.size();
    }
    return true;
}

// TPC-DS round 1 (2026-12-11, owner card "Structural check, 2-round tag"):
// a comma join `FROM a, b, c WHERE ...` is rewritten as a join chain. Each
// later item becomes `INNER JOIN <item> ON <the WHERE equalities between its
// first table and the items before it>`, or `ON 1 = 1` when there are none.
// The WHERE itself is left whole, so it still decides every row; the ON only
// lets the hash join and the join-order planner (which also uses WHERE terms
// over two or more tables) avoid the cross product. A table no WHERE equality
// reaches IS a cross product, as SQL says; one line reports its size. Items
// that are themselves join chains (b LEFT JOIN c ON ...) keep their own ON
// and go after the plain tables (a comma product is commutative, and an ON
// may only name its own item's tables). Returns false after a refusal.
// TPC-DS round 1: LEFT / RIGHT / FULL OUTER JOIN is the same join as LEFT /
// RIGHT / FULL JOIN (OUTER is an optional noise word in SQL). Dropped outside
// quotes so every join parser sees the short spelling.
std::string drop_outer_noise_word(const std::string& text) {
    const std::string U = up(text);
    std::string out;
    out.reserve(text.size());
    bool in_s = false, in_d = false;
    const auto word_at = [&](std::size_t i, const char* w) {
        const std::size_t n = std::strlen(w);
        if (U.compare(i, n, w) != 0) return false;
        const bool left_ok = i == 0 || !(std::isalnum(static_cast<unsigned char>(U[i - 1])) || U[i - 1] == '_');
        const bool right_ok = i + n >= U.size() ||
                              !(std::isalnum(static_cast<unsigned char>(U[i + n])) || U[i + n] == '_');
        return left_ok && right_ok;
    };
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '\'' && !in_d) in_s = !in_s;
        else if (c == '"' && !in_s) in_d = !in_d;
        if (!in_s && !in_d && word_at(i, "OUTER")) {
            std::size_t back = out.size();
            while (back > 0 && std::isspace(static_cast<unsigned char>(out[back - 1]))) --back;
            const std::string before = up(out.substr(back >= 5 ? back - 5 : 0, back >= 5 ? 5 : back));
            std::size_t next = i + 5;
            while (next < text.size() && std::isspace(static_cast<unsigned char>(text[next]))) ++next;
            const bool after_side = (before.size() >= 4 && before.substr(before.size() - 4) == "LEFT") ||
                                    before == "RIGHT" ||
                                    (before.size() >= 4 && before.substr(before.size() - 4) == "FULL");
            if (after_side && word_at(next, "JOIN")) {
                i = next - 1;   // keep one space before JOIN
                out += ' ';
                continue;
            }
        }
        out += c;
    }
    return out;
}

bool statement_shape_ok(QueryExecution& execution, const std::string& tail) {
    const std::size_t from_pos = find_kw(tail, "FROM");
    if (from_pos == std::string::npos) return true;
    // GROUP BY ROLLUP / CUBE / GROUPING SETS: refused by name, before any
    // derived table under it runs (TPC-DS Q14 spent 8.7 s to reach this).
    const std::size_t group_pos = find_kw(tail, "GROUP", from_pos + 4);
    if (group_pos != std::string::npos) {
        const std::size_t by_pos = find_kw(tail, "BY", group_pos + 5);
        if (by_pos != std::string::npos) {
            std::size_t p = by_pos + 2;
            while (p < tail.size() && std::isspace(static_cast<unsigned char>(tail[p]))) ++p;
            // TPC-DS gaps round 2: ROLLUP runs (expand_group_by_rollup); CUBE
            // and GROUPING SETS are still refused here.
            for (const char* ext : {"CUBE", "GROUPING"}) {
                if (find_kw(tail, ext, p) != p) continue;
                std::size_t q = p + std::strlen(ext);
                while (q < tail.size() && std::isspace(static_cast<unsigned char>(tail[q]))) ++q;
                const bool shaped = std::string(ext) == "GROUPING" ? find_kw(tail, "SETS", q) == q
                                                                   : (q < tail.size() && tail[q] == '(');
                if (shaped) {
                    diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselGroupByIsNotSupportedGroupBy, ext);
                    return false;
                }
            }
        }
    }
    const std::size_t where_pos = find_kw(tail, "WHERE", from_pos + 4);
    if (where_pos == std::string::npos) return true;
    std::size_t where_end = tail.size();
    for (const char* kw : {"GROUP", "HAVING", "ORDER", "LIMIT"}) {
        const std::size_t at = find_kw(tail, kw, where_pos + 5);
        if (at != std::string::npos) where_end = std::min(where_end, at);
    }
    const std::string where_text = trim(tail.substr(where_pos + 5, where_end - where_pos - 5));
    if (where_text.empty() || find_subquery_paren(where_text) != std::string::npos) return true;
    auto compiled = dottalk::expr::compile_where(where_text);
    if (compiled) return true;
    diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselCouldNotCompileTheWherePredicate, where_text, compiled.error);
    return false;
}

// Re-profile round (2026-12-11, owner card "Go, as planned"): an
// UNCORRELATED subquery in a top-level AND term of the WHERE runs once, before
// the statement, and its answer is written into the WHERE as literals:
//   col [NOT] IN (SELECT ...)   ->  col [NOT] IN (v1, v2, ...)
//   col <op> (SELECT ...)       ->  col <op> v
//   ... (SELECT <number>) ...   ->  ... v ...   (numeric answer, any position)
// The plain compiled predicate, WHERE pushdown below the joins, constant
// folding and index seeks then all see the value (TPC-DS Q58/Q83: a date
// subquery was tested on 27,608 joined rows instead of filtering date_dim to
// 7 rows first). SQL's answer is kept: an IN answer holding NULL drops that
// NULL (UNKNOWN never keeps a row in a top-level AND term) and makes NOT IN
// false for every row; an empty IN answer is FALSE, an empty NOT IN TRUE; an
// empty or NULL scalar answer makes the term UNKNOWN (no row). Left to the
// per-row path unchanged: any correlated subquery (one naming an alias of
// this FROM), a WHERE with a top-level OR, a scalar answer of more than one
// row, an IN answer of more than 1,024 values, L answers, text holding both
// quote marks, and an IN or comparison whose two sides are not the same kind
// (number, text, date) -- those keep their refusals.
namespace {
char literal_kind(char ftype) {
    switch (static_cast<char>(std::toupper(static_cast<unsigned char>(ftype)))) {
        case 'N': case 'F': case 'I': case 'B': case 'Y': return 'N';
        case 'C': case 'V': case 'M': return 'C';
        case 'D': return 'D';
        default: return 0;
    }
}

// One answer cell as a WHERE literal; false when it cannot be written.
bool answer_literal(const std::string& raw, char kind, std::string& out) {
    if (kind == 'N') {
        const std::string v = trim(raw);
        if (!is_numeric_literal(v)) return false;
        out = v;
        return true;
    }
    if (kind == 'D') {
        const std::string v = trim(raw);
        if (v.size() != 8 || !std::all_of(v.begin(), v.end(), [](unsigned char c) { return std::isdigit(c); }))
            return false;
        out = "DATE '" + v.substr(0, 4) + "-" + v.substr(4, 2) + "-" + v.substr(6, 2) + "'";
        return true;
    }
    if (kind == 'C') {
        std::string v = raw;
        while (!v.empty() && v.back() == ' ') v.pop_back();
        if (v.find('\'') == std::string::npos) { out = "'" + v + "'"; return true; }
        if (v.find('"') == std::string::npos) { out = "\"" + v + "\""; return true; }
        return false;
    }
    return false;
}

// DQ-0250: a number worked out as a double (or a B field's) with more than 15
// digits is not written as a literal: a literal's digits are compared exactly,
// this one's last digits are the printing's. The per-statement subquery path,
// which knows the column, compares it as the double it is.
bool answer_is_long_double(const QueryResult& answer) {
    if (answer.columns.empty() || !column_is_approximate(answer.columns[0])) return false;
    for (const auto& row : answer.rows) {
        if (row.values.empty() || dottalk::is_null_cell(row.cell_kind(0))) continue;
        const std::string v = trim(row.values[0]);
        if (is_numeric_literal(v) && dottalk::expr::plain_number_exceeds_double(v)) return true;
    }
    return false;
}

// The kind (N, C, D) of a bare column named in the FROM clause, or 0.
char from_column_kind(QueryExecution& execution, const std::string& from_text, const std::string& token) {
    std::vector<TableRef> refs;
    std::size_t start = 0;
    std::vector<std::string> segments;
    for (std::size_t at = find_kw(from_text, "JOIN"); at != std::string::npos; at = find_kw(from_text, "JOIN", at + 4)) {
        segments.push_back(from_text.substr(start, at - start));
        start = at + 4;
    }
    segments.push_back(from_text.substr(start));
    for (std::string segment : segments) {
        const std::size_t on = find_kw(segment, "ON");
        if (on != std::string::npos) segment = segment.substr(0, on);
        segment = trim(segment);
        for (const char* modifier : {"INNER", "LEFT", "RIGHT", "FULL", "CROSS", "OUTER"}) {
            const std::size_t m = find_kw(segment, modifier);
            if (m != std::string::npos && m > 0) segment = trim(segment.substr(0, m));
        }
        TableRef ref;
        std::string ignored;
        if (parse_table_ref(segment, ref, ignored)) refs.push_back(ref);
    }
    const std::size_t dot = token.find('.');
    const std::string want_q = dot == std::string::npos ? std::string() : up(token.substr(0, dot));
    const std::string want_f = up(dot == std::string::npos ? token : token.substr(dot + 1));
    char found = 0;
    int hits = 0;
    for (const TableRef& ref : refs) {
        if (!want_q.empty() && want_q != up(ref.alias) && want_q != up(ref.name)) continue;
        if (execution.is_relation(ref.name)) {
            const QueryResult* relation = execution.relation(ref.name);
            if (!relation) return 0;
            for (const auto& c : relation->columns)
                if (up(relation_column_field(c)) == want_f) { found = literal_kind(c.ftype); ++hits; }
        } else if (xbase::DbArea* area = execution.resolve(ref.name)) {
            for (const auto& f : area->fields())
                if (up(f.name) == want_f) { found = literal_kind(f.type); ++hits; }
        }
    }
    return hits == 1 ? found : 0;
}
}  // namespace

// TPC-DS gaps round 2 (Q32, Q92): SQL resolves an unqualified name inside a
// subquery against the subquery's own FROM first and the outer query's next,
// so `WHERE cs_item_sk = i_item_sk` over FROM catalog_sales, date_dim reads
// the outer item. The run-once passes must not take such a subquery for an
// uncorrelated one. True when some unqualified name is a column of the outer
// FROM and of no inner FROM item (an inner item it cannot read counts as not
// having it, so the answer errs towards "correlated", which is always safe).
bool names_outer_column_unqualified(QueryExecution& execution, const std::string& sub_sql,
                                    const std::string& outer_from) {
    const std::size_t f = find_kw(sub_sql, "FROM");
    if (f == std::string::npos) return false;
    std::size_t end = sub_sql.size();
    for (const char* kw : {"WHERE", "GROUP", "HAVING", "ORDER", "LIMIT", "UNION", "EXCEPT", "INTERSECT"}) {
        const std::size_t at = find_kw(sub_sql, kw, f + 4);
        if (at != std::string::npos) end = std::min(end, at);
    }
    const std::vector<std::string> inner_items = split_csv(sub_sql.substr(f + 4, end - f - 4));
    std::set<std::string> seen;
    bool in_s = false, in_d = false;
    for (std::size_t i = 0; i < sub_sql.size();) {
        const char c = sub_sql[i];
        if (c == '\'' && !in_d) { in_s = !in_s; ++i; continue; }
        if (c == '"' && !in_s) { in_d = !in_d; ++i; continue; }
        if (in_s || in_d || !(std::isalpha(static_cast<unsigned char>(c)) || c == '_')) { ++i; continue; }
        std::size_t j = i;
        while (j < sub_sql.size() && (std::isalnum(static_cast<unsigned char>(sub_sql[j])) || sub_sql[j] == '_')) ++j;
        const bool qualified = (i > 0 && sub_sql[i - 1] == '.') || (j < sub_sql.size() && sub_sql[j] == '.');
        std::size_t k = j;
        while (k < sub_sql.size() && std::isspace(static_cast<unsigned char>(sub_sql[k]))) ++k;
        const bool call = k < sub_sql.size() && sub_sql[k] == '(';
        const std::string word = up(sub_sql.substr(i, j - i));
        i = j;
        if (qualified || call || !seen.insert(word).second) continue;
        if (from_column_kind(execution, outer_from, word) == 0) continue;
        bool inner = false;
        for (const auto& item : inner_items)
            if (from_column_kind(execution, item, word) != 0) { inner = true; break; }
        if (!inner) return true;
    }
    return false;
}

// TPC-DS gaps round 2 (Q09): an uncorrelated scalar subquery in the select
// list (`CASE WHEN (SELECT count(*) ...) > 74129 THEN (SELECT avg(...) ...)`)
// runs once and its value is written in, NULL when it returns no row. More
// than one row is refused, as SQL requires; anything else is left as written.
bool literalize_select_list_subqueries(QueryExecution& execution, std::string& tail, std::size_t from_pos) {
    std::size_t from_end = tail.size();
    for (const char* kw : {"WHERE", "GROUP", "HAVING", "ORDER", "LIMIT"}) {
        const std::size_t at = find_kw(tail, kw, from_pos + 4);
        if (at != std::string::npos) from_end = std::min(from_end, at);
    }
    const std::string from_text = tail.substr(from_pos + 4, from_end - from_pos - 4);
    const std::vector<std::string> outer_aliases = from_clause_aliases(from_text);
    std::string list = tail.substr(0, from_pos);
    if (find_subquery_paren(list) == std::string::npos) return true;
    std::size_t written = 0;
    std::size_t cursor = 0;
    while (true) {
        const std::size_t rel = find_subquery_paren(list.substr(cursor));
        if (rel == std::string::npos) break;
        const std::size_t open = cursor + rel;
        const std::size_t close = matching_paren(list, open);
        if (close == std::string::npos) break;
        const std::string sub_sql = trim(list.substr(open + 1, close - open - 1));
        bool correlated = false;
        for (const auto& alias : outer_aliases) if (text_names_qualifier(sub_sql, alias)) correlated = true;
        if (!correlated) correlated = names_outer_column_unqualified(execution, sub_sql, from_text);
        std::string before = trim(list.substr(0, open));
        std::size_t w = before.size();
        while (w > 0 && (std::isalnum(static_cast<unsigned char>(before[w - 1])) || before[w - 1] == '_')) --w;
        const std::string last_word = up(before.substr(w));
        if (correlated || last_word == "EXISTS" || last_word == "IN" || last_word == "ANY" ||
            last_word == "ALL" || last_word == "SOME") {
            cursor = close + 1;
            continue;
        }
        QueryResult answer;
        if (!execute_select_term(execution, sub_sql, &answer) || !answer.ok) return false;
        const char kind = answer.columns.size() == 1 ? literal_kind(answer.columns[0].ftype) : 0;
        if (kind == 0) { cursor = close + 1; continue; }
        if (answer.rows.size() > 1) {
            diagnostic(execution, DiagnosticCode::Syntax)
                << sql_message(MessageId::SqlselScalarSubqueryMustReturnExactlyOneRow2, answer.rows.size());
            return false;
        }
        std::string lit = "NULL";
        if (!answer.rows.empty() && !answer.rows[0].values.empty() &&
            !dottalk::is_null_cell(answer.rows[0].cell_kind(0)) &&
            !answer_literal(answer.rows[0].values[0], kind, lit)) {
            cursor = close + 1;
            continue;
        }
        list = list.substr(0, open) + lit + list.substr(close + 1);
        cursor = open + lit.size();
        ++written;
    }
    if (written == 0) return true;
    diagnostic(execution, DiagnosticCode::Information)
        << sql_message(MessageId::SqlselScalarSubqueryIesInTheSelectList, written);
    tail.replace(0, from_pos, list);
    return true;
}

bool literalize_uncorrelated_subqueries(QueryExecution& execution, std::string& tail) {
    std::size_t from_pos = find_kw(tail, "FROM");
    if (from_pos == std::string::npos) return true;
    if (!literalize_select_list_subqueries(execution, tail, from_pos)) return false;
    from_pos = find_kw(tail, "FROM");
    const std::size_t where_pos = find_kw(tail, "WHERE", from_pos + 4);
    if (where_pos == std::string::npos) return true;
    std::size_t where_end = tail.size();
    for (const char* kw : {"GROUP", "HAVING", "ORDER", "LIMIT"}) {
        const std::size_t at = find_kw(tail, kw, where_pos + 5);
        if (at != std::string::npos) where_end = std::min(where_end, at);
    }
    const std::string where_text = tail.substr(where_pos + 5, where_end - where_pos - 5);
    if (find_subquery_paren(where_text) == std::string::npos) return true;
    if (sqlsel::split_top_level_bool(where_text, "OR").size() >= 2) return true;
    const std::string from_text = tail.substr(from_pos + 4, where_pos - from_pos - 4);
    const std::vector<std::string> outer_aliases = from_clause_aliases(from_text);
    const bool joined = find_kw(from_text, "JOIN") != std::string::npos;

    std::vector<std::string> parts = sqlsel::split_top_level_bool(where_text, "AND");
    std::size_t written = 0;
    std::size_t in_lists = 0;
    for (std::string& part : parts) {
        std::string term = trim(part);
        if (find_subquery_paren(term) == std::string::npos) continue;
        bool keep_term = true;     // false: the term was replaced as a whole
        std::string rebuilt;
        std::size_t cursor = 0;
        bool changed = false;
        for (std::size_t open = find_subquery_paren(term); open != std::string::npos;
             open = find_subquery_paren(term.substr(cursor)) == std::string::npos
                        ? std::string::npos : cursor + find_subquery_paren(term.substr(cursor))) {
            const std::size_t close = matching_paren(term, open);
            if (close == std::string::npos) break;
            const std::string sub_sql = trim(term.substr(open + 1, close - open - 1));
            bool correlated = false;
            for (const auto& alias : outer_aliases) if (text_names_qualifier(sub_sql, alias)) correlated = true;
            if (!correlated) correlated = names_outer_column_unqualified(execution, sub_sql, from_text);
            // The words just before the subquery decide its role.
            std::string before = trim(term.substr(0, open));
            std::string last_word;
            {
                std::size_t w = before.size();
                while (w > 0 && (std::isalnum(static_cast<unsigned char>(before[w - 1])) || before[w - 1] == '_')) --w;
                last_word = up(before.substr(w));
            }
            if (correlated || last_word == "EXISTS" || last_word == "ANY" || last_word == "ALL" || last_word == "SOME") {
                cursor = close + 1;
                continue;
            }
            const bool is_in = last_word == "IN";
            QueryResult answer;
            if (!execute_select_term(execution, sub_sql, &answer) || !answer.ok) return false;
            if (answer.columns.size() != 1) { cursor = close + 1; continue; }
            const char kind = literal_kind(answer.columns[0].ftype);
            if (is_in) {
                // `left [NOT] IN (SELECT ...)` must be the whole term.
                std::string left = trim(before.substr(0, before.size() - 2));
                bool negated = false;
                const std::size_t not_pos = find_kw(left, "NOT");
                if (not_pos != std::string::npos && not_pos + 3 == left.size()) {
                    negated = true;
                    left = trim(left.substr(0, not_pos));
                }
                if (!trim(term.substr(close + 1)).empty() || !is_bare_column(left) || kind == 0 ||
                    from_column_kind(execution, from_text, left) != kind || answer.rows.size() > 1024 ||
                    answer_is_long_double(answer)) {
                    cursor = close + 1;
                    continue;
                }
                bool has_null = false;
                bool usable = true;
                std::vector<std::string> values;
                for (const auto& row : answer.rows) {
                    if (row.values.empty() || dottalk::is_null_cell(row.cell_kind(0))) { has_null = true; continue; }
                    std::string lit;
                    if (!answer_literal(row.values[0], kind, lit)) { usable = false; break; }
                    values.push_back(std::move(lit));
                }
                if (!usable) { cursor = close + 1; continue; }
                std::string replacement;
                if (negated && has_null) replacement = "1 = 0";            // never TRUE
                else if (values.empty()) replacement = negated ? "1 = 1" : "1 = 0";
                else {
                    replacement = left + (negated ? " NOT IN (" : " IN (");
                    for (std::size_t i = 0; i < values.size(); ++i) replacement += (i ? ", " : "") + values[i];
                    replacement += ")";
                }
                diagnostic(execution, DiagnosticCode::Information)
                    << sql_message(MessageId::SqlselInSubqueryRunOnce, answer.rows.size(),
                                   sql_message(joined ? MessageId::SqlselFilteredBeforeTheJoin
                                                      : MessageId::SqlselWrittenIntoTheWhereAsAList));
                ++in_lists;
                part = replacement;
                keep_term = false;
                ++written;
                break;
            }
            // Scalar: exactly one row (none = NULL), one column.
            if (answer.rows.size() > 1 || kind == 0) { cursor = close + 1; continue; }
            const bool null_answer = answer.rows.empty() || answer.rows[0].values.empty() ||
                                     dottalk::is_null_cell(answer.rows[0].cell_kind(0));
            // `col <op> (SELECT ...)` with matching kinds, or a numeric answer
            // inside arithmetic.
            std::string lhs = before;
            std::string op;
            for (const char* candidate : {"<=", ">=", "<>", "!=", "=", "<", ">"}) {
                const std::size_t n = std::strlen(candidate);
                if (lhs.size() >= n && lhs.compare(lhs.size() - n, n, candidate) == 0) { op = candidate; break; }
            }
            const std::string column = trim(lhs.substr(0, lhs.size() - op.size()));
            const bool comparison = !op.empty() && is_bare_column(column) && trim(term.substr(close + 1)).empty();
            if (comparison) {
                if (from_column_kind(execution, from_text, column) != kind || answer_is_long_double(answer)) {
                    cursor = close + 1;
                    continue;
                }
            } else if (kind != 'N') {
                cursor = close + 1;
                continue;
            }
            if (null_answer) {
                // NULL makes a comparison or arithmetic UNKNOWN; only a plain
                // comparison or arithmetic term is known to lose every row.
                const std::string U = up(term);
                if (!comparison && (U.find(" IS ") != std::string::npos || U.find("COALESCE") != std::string::npos ||
                                    U.find("NVL") != std::string::npos || U.find("CASE") != std::string::npos ||
                                    U.find("IFNULL") != std::string::npos ||
                                    U.find("NULLIF") != std::string::npos)) {
                    cursor = close + 1;
                    continue;
                }
                diagnostic(execution, DiagnosticCode::Information)
                    << sql_message(MessageId::SqlselScalarSubqueryRunOnceNullTheWhere);
                part = "1 = 0";
                keep_term = false;
                ++written;
                break;
            }
            std::string lit;
            if (!answer_literal(answer.rows[0].values[0], kind, lit)) { cursor = close + 1; continue; }
            diagnostic(execution, DiagnosticCode::Information)
                << sql_message(MessageId::SqlselScalarSubqueryRunOnceWrittenIntoThe, lit);
            term = term.substr(0, open) + lit + term.substr(close + 1);
            cursor = open + lit.size();
            changed = true;
            ++written;
        }
        if (keep_term && changed) part = term;
    }
    if (written == 0) return true;
    std::string rebuilt;
    for (const std::string& part : parts) rebuilt += (rebuilt.empty() ? "" : " AND ") + trim(part);
    tail.replace(where_pos + 5, where_end - where_pos - 5, " " + rebuilt + " ");
    if (!joined) {
        // The single-table subquery path printed this count; keep it truthful.
        diagnostic(execution, DiagnosticCode::Information)
            << sql_message(MessageId::SqlselSubqueryEvaluationCountCorrelated0Uncorrelated, written);
    }
    (void)in_lists;
    return true;
}

bool rewrite_comma_joins(QueryExecution& execution, std::string& tail) {
    const std::size_t from_pos = find_kw(tail, "FROM");
    if (from_pos == std::string::npos) return true;
    std::size_t clause_end = tail.size();
    for (const char* kw : {"WHERE", "GROUP", "HAVING", "ORDER", "LIMIT"}) {
        const std::size_t at = find_kw(tail, kw, from_pos + 4);
        if (at != std::string::npos) clause_end = std::min(clause_end, at);
    }
    const std::string from_text = tail.substr(from_pos + 4, clause_end - from_pos - 4);
    const std::vector<std::string> items = split_csv(from_text);
    if (items.size() < 2) return true;

    struct Item {
        std::string text;
        std::vector<TableRef> tables;      // first table, then any JOIN stages
        bool chain = false;
        std::size_t rows = 0;              // the first table's rows (for the cross-product line)
    };
    std::vector<Item> parsed;
    for (const std::string& raw : items) {
        Item item;
        item.text = trim(raw);
        std::string error;
        TableRef first;
        std::vector<MultiJoinStage> stages;
        if (find_kw(item.text, "JOIN") != std::string::npos) {
            // A RIGHT / FULL stage reads a single two-source join only (round 3);
            // inside a comma item it would join the other items, so it is refused.
            const bool outer_stage = !parse_multi_join_clause(item.text, first, stages, error, 1) ||
                std::any_of(stages.begin(), stages.end(), [](const MultiJoinStage& st) {
                    return st.kind == JoinKind::Right || st.kind == JoinKind::Full; });
            if (outer_stage && error.empty())
                error = sql_message(MessageId::SqlselMultiJoinChainsCurrentlyAcceptInnerLeft2);
            if (outer_stage) {
                diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselCommaJoinItem) << item.text
                    << "': " << (error.empty() ? sql_message(MessageId::SqlselExpectedTableAsAliasJoin) : error) << ".\n";
                return false;
            }
            item.chain = true;
            item.tables.push_back(first);
            for (const auto& stage : stages) item.tables.push_back(stage.table);
        } else {
            if (!parse_table_ref(item.text, first, error)) {
                diagnostic(execution, DiagnosticCode::Syntax) << "SQLSEL: " << error << ".\n";
                return false;
            }
            item.tables.push_back(first);
        }
        parsed.push_back(std::move(item));
    }

    // Field names of every table, to tell which table an unqualified name reads.
    std::vector<std::vector<std::string>> fields;   // per (item, table) flattened
    std::vector<std::pair<std::size_t, std::size_t>> owner_of;   // flat index -> (item, table)
    for (std::size_t i = 0; i < parsed.size(); ++i) {
        for (std::size_t t = 0; t < parsed[i].tables.size(); ++t) {
            const TableRef& ref = parsed[i].tables[t];
            std::vector<std::string> names;
            std::size_t rows = 0;
            if (execution.is_relation(ref.name)) {
                const QueryResult* relation = execution.relation(ref.name);
                if (!relation) return false;
                for (const auto& c : relation->columns) names.push_back(up(relation_column_field(c)));
                rows = relation->rows.size();
            } else if (xbase::DbArea* area = execution.resolve(ref.name)) {
                for (const auto& f : area->fields()) names.push_back(up(f.name));
                rows = static_cast<std::size_t>(area->recCount64());
            } else {
                diagnostic(execution, DiagnosticCode::UnknownTable) << sql_message(MessageId::SqlselTableNotOpen, ref.name);
                return false;
            }
            if (t == 0) parsed[i].rows = rows;
            fields.push_back(std::move(names));
            owner_of.emplace_back(i, t);
        }
    }
    // -> item index owning `token`, or -1 when unknown or ambiguous.
    const auto item_of = [&](const std::string& token, std::size_t& table_in_item) -> int {
        const std::size_t dot = token.find('.');
        int found = -1;
        for (std::size_t k = 0; k < owner_of.size(); ++k) {
            const TableRef& ref = parsed[owner_of[k].first].tables[owner_of[k].second];
            bool hit;
            if (dot != std::string::npos) {
                const std::string q = up(token.substr(0, dot));
                hit = (q == up(ref.alias) || q == up(ref.name)) &&
                      std::find(fields[k].begin(), fields[k].end(), up(token.substr(dot + 1))) != fields[k].end();
            } else {
                hit = std::find(fields[k].begin(), fields[k].end(), up(token)) != fields[k].end();
            }
            if (!hit) continue;
            if (found >= 0) return -1;
            found = static_cast<int>(k);
        }
        if (found < 0) return -1;
        table_in_item = owner_of[static_cast<std::size_t>(found)].second;
        return static_cast<int>(owner_of[static_cast<std::size_t>(found)].first);
    };

    // WHERE equalities `x = y` between two items.
    struct Edge { std::size_t a, b; std::size_t ta, tb; std::string text; };
    std::vector<Edge> edges;
    const std::size_t where_pos = find_kw(tail, "WHERE", from_pos + 4);
    if (where_pos != std::string::npos) {
        std::size_t where_end = tail.size();
        for (const char* kw : {"GROUP", "HAVING", "ORDER", "LIMIT"}) {
            const std::size_t at = find_kw(tail, kw, where_pos + 5);
            if (at != std::string::npos) where_end = std::min(where_end, at);
        }
        for (const std::string& raw : sqlsel::split_top_level_bool(tail.substr(where_pos + 5, where_end - where_pos - 5), "AND")) {
            std::string term = trim(raw);
            while (term.size() > 2 && term.front() == '(' && matching_paren(term, 0) == term.size() - 1)
                term = trim(term.substr(1, term.size() - 2));
            const std::size_t eq = term.find('=');
            if (eq == std::string::npos || eq == 0 || term.find('=', eq + 1) != std::string::npos) continue;
            if (std::strchr("<>!", term[eq - 1])) continue;
            const std::string lhs = trim(term.substr(0, eq));
            const std::string rhs = trim(term.substr(eq + 1));
            if (!is_bare_column(lhs) || !is_bare_column(rhs)) continue;
            std::size_t ta = 0, tb = 0;
            const int a = item_of(lhs, ta);
            const int b = item_of(rhs, tb);
            if (a < 0 || b < 0 || a == b) continue;
            // Qualified in the ON text: the two-table join needs `alias.field`
            // on both sides, and qualified names let it bucket on the equality.
            const auto qualify = [&](const std::string& token, int item, std::size_t table) {
                if (token.find('.') != std::string::npos) return token;
                return parsed[static_cast<std::size_t>(item)].tables[table].alias + "." + token;
            };
            edges.push_back({static_cast<std::size_t>(a), static_cast<std::size_t>(b), ta, tb,
                             qualify(lhs, a, ta) + " = " + qualify(rhs, b, tb)});
        }
    }

    // Plain tables first in FROM order, then chain items; each next item is
    // the first one an equality reaches from those already placed.
    std::vector<std::size_t> pending_items;
    for (std::size_t i = 0; i < parsed.size(); ++i) if (!parsed[i].chain) pending_items.push_back(i);
    for (std::size_t i = 0; i < parsed.size(); ++i) if (parsed[i].chain) pending_items.push_back(i);
    std::vector<std::size_t> order{pending_items.front()};
    pending_items.erase(pending_items.begin());
    std::vector<bool> placed(parsed.size(), false);
    placed[order[0]] = true;
    const auto linked = [&](std::size_t i) {
        for (const auto& e : edges) {
            if (e.a == i && e.ta == 0 && placed[e.b]) return true;
            if (e.b == i && e.tb == 0 && placed[e.a]) return true;
        }
        return false;
    };
    std::vector<std::size_t> crossed;
    while (!pending_items.empty()) {
        std::size_t pick = 0;
        bool found = false;
        for (std::size_t k = 0; k < pending_items.size() && !found; ++k) {
            if (linked(pending_items[k])) { pick = k; found = true; }
        }
        const std::size_t next = pending_items[pick];
        // No equality anywhere in the WHERE touches this item: a true cross product.
        const bool touched = std::any_of(edges.begin(), edges.end(),
            [&](const Edge& e) { return e.a == next || e.b == next; });
        if (!found && !touched) crossed.push_back(next);
        order.push_back(next);
        placed[next] = true;
        pending_items.erase(pending_items.begin() + static_cast<std::ptrdiff_t>(pick));
    }
    std::fill(placed.begin(), placed.end(), false);
    std::string rewritten = parsed[order[0]].text;
    placed[order[0]] = true;
    std::size_t on_terms = 0;
    for (std::size_t k = 1; k < order.size(); ++k) {
        const std::size_t i = order[k];
        std::string on;
        for (const auto& e : edges) {
            const bool fits = (e.a == i && e.ta == 0 && placed[e.b]) || (e.b == i && e.tb == 0 && placed[e.a]);
            if (!fits) continue;
            on += (on.empty() ? "" : " AND ") + e.text;
            ++on_terms;
        }
        if (on.empty()) on = "1 = 1";
        const Item& item = parsed[i];
        if (item.chain) {
            // `b AS y LEFT JOIN c ...` -> `INNER JOIN b AS y ON <on> LEFT JOIN c ...`
            std::size_t first_join = find_kw(item.text, "JOIN");
            std::size_t cut = first_join;
            while (cut > 0 && std::isspace(static_cast<unsigned char>(item.text[cut - 1]))) --cut;
            std::size_t word = cut;
            while (word > 0 && std::isalpha(static_cast<unsigned char>(item.text[word - 1]))) --word;
            const std::string modifier = up(item.text.substr(word, cut - word));
            if (modifier == "INNER" || modifier == "LEFT" || modifier == "CROSS" || modifier == "OUTER" ||
                modifier == "RIGHT" || modifier == "FULL") cut = word;
            if (modifier == "OUTER") {   // LEFT OUTER JOIN
                std::size_t w2 = cut;
                while (w2 > 0 && std::isspace(static_cast<unsigned char>(item.text[w2 - 1]))) --w2;
                std::size_t w1 = w2;
                while (w1 > 0 && std::isalpha(static_cast<unsigned char>(item.text[w1 - 1]))) --w1;
                cut = w1;
            }
            rewritten += " INNER JOIN " + trim(item.text.substr(0, cut)) + " ON " + on + " " +
                         trim(item.text.substr(cut));
        } else {
            rewritten += " INNER JOIN " + item.text + " ON " + on;
        }
        placed[i] = true;
    }
    tail.replace(from_pos + 4, clause_end - from_pos - 4, " " + rewritten + " ");
    diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselCommaJoinItemSJoinedOnWhere, parsed.size(), on_terms);
    for (const std::size_t i : crossed) {
        std::size_t combinations = 1;
        bool overflow = false;
        for (const Item& item : parsed) {
            if (item.rows && combinations > std::numeric_limits<std::size_t>::max() / item.rows) overflow = true;
            else combinations *= item.rows;
        }
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselCommaJoinFormedACrossProduct,
                         parsed[i].tables[0].alias, parsed[i].rows,
                         overflow ? sql_message(MessageId::SqlselVeryMany) : std::to_string(combinations));
    }
    return true;
}

// TPC-H gaps round C (2026-12-11): SELECT over ONE derived table or WITH
// name. The relation is already in memory; WHERE (with or without a
// subquery), COUNT(*), a bare column list, DISTINCT, single-key ORDER BY and
// LIMIT run over its rows. Columns answer to `alias.field` and to `field`,
// as a single table's do. Expression lists and aggregates reach here through
// execute_expression_projection / execute_aggregate_term, which read
// `SELECT * FROM <relation> ...` through this function.
bool execute_relation_select(QueryExecution& execution, const QueryResult& relation, const TableRef& table,
                             const std::string& select_list, const std::string& where_text,
                             bool select_distinct, const std::string& order_field, bool order_desc,
                             NullsOrder order_nulls, long long limit_n, QueryResult* result_out) {
    QueryResult source;
    source.ok = true;
    for (const auto& column : relation.columns) {
        dottalk::TupleColumn c = column;
        c.field = relation_column_field(column);
        c.name = table.alias + "." + c.field;
        c.area_slot = -1;
        source.columns.push_back(std::move(c));
    }
    std::unique_ptr<dottalk::expr::Expr> pred;
    const bool subquery_where = find_subquery_paren(where_text) != std::string::npos;
    if (!where_text.empty() && !subquery_where) {
        auto compiled = dottalk::expr::compile_where(where_text);
        if (!compiled) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselCouldNotCompileTheWherePredicate, where_text, compiled.error);
            return true;
        }
        pred = std::move(compiled.program);
        // Unknown-name fix B: refuse an unknown name before any row is read.
        if (const auto unknown = unknown_name_in_layout(pred.get(), source.columns)) {
            diagnostic(execution, DiagnosticCode::UnknownColumn) << sql_message(MessageId::SqlselColumnWasNotFoundIn, *unknown, table.alias);
            return true;
        }
    }
    SubqueryRuntime runtime;
    dottalk::exprglue::TupleViewContext view_ctx;
    dottalk::TupleRow scratch;
    scratch.columns = source.columns;
    for (const auto& row : relation.rows) {
        scratch.values = row.values;
        scratch.cell_kinds = row.cell_kinds;
        scratch.fragments = row.fragments;
        bool keep = true;
        if (subquery_where) {
            PredicateState verdict = PredicateState::Error;
            std::string predicate_error;
            if (!evaluate_sql_predicate(execution, where_text, scratch, runtime, verdict, predicate_error)) {
                diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselSubqueryPredicateFailed2, predicate_error);
                return true;
            }
            keep = verdict == PredicateState::True;
        } else if (pred) {
            const auto verdict = evaluate_tuple_predicate(pred.get(), scratch, view_ctx);
            if (verdict.state == PredicateState::Error) {
                diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselPredicateEvaluationFailed, verdict.error);
                return true;
            }
            keep = verdict.state == PredicateState::True;
        }
        if (keep) source.rows.push_back(scratch);
    }

    std::string count_norm;
    for (const char c : select_list) {
        if (!std::isspace(static_cast<unsigned char>(c))) count_norm.push_back(c);
    }
    QueryResult result;
    result.ok = true;
    if (up(count_norm) == "COUNT(*)") {
        dottalk::TupleColumn count_column;
        count_column.name = "COUNT(*)";
        count_column.field = "COUNT(*)";
        count_column.ftype = 'N';
        result.columns.push_back(count_column);
        dottalk::TupleRow row;
        row.columns = result.columns;
        row.values.push_back(std::to_string(source.rows.size()));
        row.cell_kinds.push_back(dottalk::TupleCellKind::Present);
        result.rows.push_back(std::move(row));
    } else {
        if (!order_field.empty()) {
            std::string order_error;
            OrderItemText item;
            item.key = order_field;
            item.descending = order_desc;
            item.nulls = order_nulls;
            if (!sort_query_result(source, {item}, select_distinct ? -1 : limit_n, order_error)) {
                diagnostic(execution, DiagnosticCode::UnknownColumn) << "SQLSEL: ORDER BY: " << order_error << ".\n";
                return true;
            }
        }
        std::vector<std::size_t> slots;
        if (trim(select_list) == "*") {
            for (std::size_t i = 0; i < source.columns.size(); ++i) slots.push_back(i);
        } else {
            for (const auto& token : split_csv(select_list)) {
                std::size_t position = 0;
                std::string error;
                if (!resolve_result_column(source, trim(token), position, error)) {
                    diagnostic(execution, DiagnosticCode::UnknownColumn) << sql_message(MessageId::SqlselColumnWasNotFoundIn2,
                trim(token), table.name, (error.empty() ? "" : " (" + error + ")"));
                    return true;
                }
                slots.push_back(position);
            }
        }
        for (const std::size_t slot : slots) {
            dottalk::TupleColumn c = source.columns[slot];
            c.name = c.field;
            result.columns.push_back(std::move(c));
        }
        for (const auto& row : source.rows) {
            dottalk::TupleRow projected;
            projected.columns = result.columns;
            for (const std::size_t slot : slots) {
                projected.values.push_back(row.values[slot]);
                projected.cell_kinds.push_back(row.cell_kind(slot));
            }
            projected.fragments = row.fragments;
            result.rows.push_back(std::move(projected));
        }
        if (select_distinct) distinct_rows(result.rows);
        if (limit_n >= 0 && result.rows.size() > static_cast<std::size_t>(limit_n)) {
            result.rows.resize(static_cast<std::size_t>(limit_n));
        }
    }
    if (result_out) {
        *result_out = std::move(result);
    } else {
        emit_query_result(execution, result);
    }
    return true;
}

// TPC-DS gaps round 3 (owner card "Go, as planned", 2026-12-12; Q12 Q20 Q36
// Q44 Q47 Q49 Q51 Q53 Q57 Q63 Q67 Q70 Q86 Q89 Q98): window functions.
// SQL evaluates a window after WHERE, GROUP BY and HAVING and before ORDER BY
// and LIMIT, and so does this rewrite, as ROLLUP does: each
// <func>(...) OVER (...) is cut out of the select list; its argument, PARTITION
// BY expressions and ORDER BY keys become hidden columns of an inner statement
// (so sum(sum(x)) OVER reads the grouped sum(x), and GROUPING() works under
// ROLLUP); the inner statement runs once into an in-memory relation; a pass
// per window writes its column; and the outer statement selects the visible
// items from that relation with the original ORDER BY and LIMIT. Supported:
// RANK, DENSE_RANK, ROW_NUMBER, and SUM / AVG / MIN / MAX / COUNT with the
// default frame or ROWS BETWEEN UNBOUNDED PRECEDING AND CURRENT ROW.
namespace {

struct WindowItemSpec {
    std::string func;                     // upper-case name
    std::string arg;                      // argument text ("" for rank(), "*" for COUNT(*))
    std::vector<std::string> partition;   // PARTITION BY expressions
    std::vector<OrderItemText> order;     // ORDER BY keys (key = expression text)
    bool rows_frame = false;              // ROWS ... CURRENT ROW (no peers)
};

std::size_t matching_paren_back(const std::string& text, std::size_t close) {
    int depth = 0;
    for (std::size_t i = close + 1; i-- > 0;) {
        if (text[i] == ')') ++depth;
        else if (text[i] == '(' && --depth == 0) return i;
    }
    return std::string::npos;
}

// Spans [begin, end] of every "<name>(...) OVER (...)" in `text`, outside quotes.
std::vector<std::pair<std::size_t, std::size_t>> find_window_calls(const std::string& text) {
    std::vector<std::pair<std::size_t, std::size_t>> spans;
    const std::string U = up(text);
    char quote = 0;
    for (std::size_t i = 0; i + 4 <= U.size(); ++i) {
        const char c = U[i];
        if (quote) { if (c == quote) quote = 0; continue; }
        if (c == '\'' || c == '"') { quote = c; continue; }
        if (U.compare(i, 4, "OVER") != 0) continue;
        if (i > 0 && (std::isalnum(static_cast<unsigned char>(U[i - 1])) || U[i - 1] == '_')) continue;
        std::size_t open = i + 4;
        while (open < U.size() && std::isspace(static_cast<unsigned char>(U[open]))) ++open;
        if (open >= U.size() || U[open] != '(') continue;
        std::size_t back = i;
        while (back > 0 && std::isspace(static_cast<unsigned char>(U[back - 1]))) --back;
        if (back == 0 || U[back - 1] != ')') continue;
        const std::size_t call_open = matching_paren_back(text, back - 1);
        if (call_open == std::string::npos) continue;
        std::size_t name_end = call_open;
        while (name_end > 0 && std::isspace(static_cast<unsigned char>(U[name_end - 1]))) --name_end;
        std::size_t name_begin = name_end;
        while (name_begin > 0 && (std::isalnum(static_cast<unsigned char>(U[name_begin - 1])) || U[name_begin - 1] == '_'))
            --name_begin;
        if (name_begin == name_end) continue;
        const std::size_t close = matching_paren(text, open);
        if (close == std::string::npos) continue;
        spans.emplace_back(name_begin, close);
        i = close;
    }
    return spans;
}

bool parse_window_call(const std::string& call, WindowItemSpec& out, std::string& error) {
    const std::size_t over = find_kw(call, "OVER");
    if (over == std::string::npos) { error = sql_message(MessageId::SqlselExpectedOver); return false; }
    const std::string head = trim(call.substr(0, over));
    const std::size_t open = head.find('(');
    if (open == std::string::npos || head.back() != ')') { error = sql_message(MessageId::SqlselMalformedWindowCall, head); return false; }
    out.func = up(trim(head.substr(0, open)));
    out.arg = trim(head.substr(open + 1, head.size() - open - 2));
    const std::string body = trim(call.substr(over + 4));
    if (body.size() < 2 || body.front() != '(' || body.back() != ')') { error = sql_message(MessageId::SqlselMalformedOverClause); return false; }
    const std::string spec = trim(body.substr(1, body.size() - 2));
    const bool ranking = out.func == "RANK" || out.func == "DENSE_RANK" || out.func == "ROW_NUMBER";
    const bool aggregate = out.func == "SUM" || out.func == "AVG" || out.func == "MIN" ||
                           out.func == "MAX" || out.func == "COUNT";
    if (!ranking && !aggregate) {
        error = sql_message(MessageId::SqlselWindowFunctionIsNotSupportedRankDense, out.func);
        return false;
    }
    if (ranking && !out.arg.empty()) { error = out.func + sql_message(MessageId::SqlselTakesNoArgument); return false; }
    if (aggregate && (out.arg.empty() || (out.arg == "*" && out.func != "COUNT") ||
                      find_kw(out.arg, "DISTINCT") == 0)) {
        error = sql_message(MessageId::SqlselWindowIsNotSupported, out.func, out.arg);
        return false;
    }
    const std::size_t part_pos = find_kw(spec, "PARTITION");
    const std::size_t order_pos = find_kw(spec, "ORDER");
    std::size_t frame_pos = find_kw(spec, "ROWS");
    const std::size_t range_pos = find_kw(spec, "RANGE");
    if (frame_pos == std::string::npos) frame_pos = range_pos;
    if (find_kw(spec, "WINDOW") != std::string::npos || (part_pos != std::string::npos && part_pos != 0) ||
        (part_pos == std::string::npos && order_pos != std::string::npos && order_pos != 0) ||
        (part_pos == std::string::npos && order_pos == std::string::npos && frame_pos == std::string::npos && !spec.empty())) {
        error = "OVER (" + spec + sql_message(MessageId::SqlselIsNotSupportedWriteOverPartitionBy);
        return false;
    }
    auto clause_end = [&](std::size_t from) {
        std::size_t end = spec.size();
        for (const std::size_t at : {order_pos, frame_pos})
            if (at != std::string::npos && at > from) end = std::min(end, at);
        return end;
    };
    if (part_pos != std::string::npos) {
        const std::size_t by = find_kw(spec, "BY", part_pos + 9);
        if (by == std::string::npos) { error = sql_message(MessageId::SqlselPartitionRequiresBy); return false; }
        for (const std::string& p : split_csv(spec.substr(by + 2, clause_end(by) - by - 2)))
            out.partition.push_back(trim(p));
        if (out.partition.empty()) { error = sql_message(MessageId::SqlselPartitionByRequiresAnExpression); return false; }
    }
    if (order_pos != std::string::npos) {
        const std::size_t by = find_kw(spec, "BY", order_pos + 5);
        if (by == std::string::npos) { error = sql_message(MessageId::SqlselOrderRequiresBy); return false; }
        std::size_t end = spec.size();
        if (frame_pos != std::string::npos && frame_pos > by) end = frame_pos;
        if (!parse_order_list(trim(spec.substr(by + 2, end - by - 2)), out.order, error)) return false;
    }
    if (frame_pos != std::string::npos) {
        std::string frame;
        for (std::istringstream words(up(spec.substr(frame_pos))); words;) {
            std::string w; if (!(words >> w)) break;
            frame += (frame.empty() ? "" : " ") + w;
        }
        const bool rows = frame.compare(0, 4, "ROWS") == 0;
        const std::string rest = frame.substr(rows ? 4 : 5);
        const bool to_current = rest == " BETWEEN UNBOUNDED PRECEDING AND CURRENT ROW" || rest == " UNBOUNDED PRECEDING";
        if (!to_current || out.order.empty() || ranking) {
            error = sql_message(MessageId::SqlselWindowFrameIsNotSupportedOnlyThe, trim(spec.substr(frame_pos)));
            return false;
        }
        out.rows_frame = rows;
    }
    if (ranking && out.order.empty()) { error = out.func + sql_message(MessageId::SqlselRequiresOverOrderBy); return false; }
    return true;
}

// True when `text` holds a window call that is not inside a parenthesized
// SELECT (a window inside a subquery belongs to that subquery, Q70).
bool window_outside_subquery(const std::string& text) {
    for (const auto& span : find_window_calls(text)) {
        bool nested = false;
        int depth = 0;
        for (std::size_t i = span.first; i-- > 0;) {
            if (text[i] == ')') ++depth;
            else if (text[i] == '(') {
                if (depth > 0) { --depth; continue; }
                if (find_kw(trim(text.substr(i + 1)), "SELECT") == 0) { nested = true; break; }
            }
        }
        if (!nested) return true;
    }
    return false;
}

}  // namespace

bool expand_window_functions(QueryExecution& execution, std::string& tail, bool& handled) {
    handled = false;
    const bool had_select = find_kw(tail, "SELECT") == 0;
    const std::size_t list_start = had_select ? 6 : 0;
    const std::size_t from_pos = find_kw(tail, "FROM", list_start);
    if (from_pos == std::string::npos) return true;
    std::string select_list = trim(tail.substr(list_start, from_pos - list_start));
    if (find_window_calls(select_list).empty()) return true;
    handled = true;
    std::string distinct;
    if (find_kw(select_list, "DISTINCT") == 0) { distinct = "DISTINCT "; select_list = trim(select_list.substr(8)); }
    select_list = add_implicit_aliases(select_list);
    const std::size_t order_pos = find_kw(tail, "ORDER", from_pos + 4);
    const std::size_t limit_pos = find_kw(tail, "LIMIT", from_pos + 4);
    std::size_t body_end = tail.size();
    for (const std::size_t at : {order_pos, limit_pos})
        if (at != std::string::npos) body_end = std::min(body_end, at);
    const std::string from_body = trim(tail.substr(from_pos, body_end - from_pos));
    std::string order_limit = trim(tail.substr(body_end));
    // GROUPING(col) in the ORDER BY (Q86, under ROLLUP) is computed by the
    // inner statement as a hidden column and read back by name.
    std::vector<std::string> grouping_calls;
    for (std::size_t at = find_kw(order_limit, "GROUPING"); at != std::string::npos;
         at = find_kw(order_limit, "GROUPING", at + 1)) {
        std::size_t open = at + 8;
        while (open < order_limit.size() && std::isspace(static_cast<unsigned char>(order_limit[open]))) ++open;
        if (open >= order_limit.size() || order_limit[open] != '(') continue;
        const std::size_t close = matching_paren(order_limit, open);
        if (close == std::string::npos) break;
        grouping_calls.push_back(order_limit.substr(at, close - at + 1));
        order_limit = order_limit.substr(0, at) + "__G" + std::to_string(grouping_calls.size()) +
                      order_limit.substr(close + 1);
    }
    for (const char* kw : {"WHERE", "HAVING"}) {
        const std::size_t at = find_kw(from_body, kw);
        if (at != std::string::npos && window_outside_subquery(from_body.substr(at))) {
            diagnostic(execution, DiagnosticCode::Unsupported) << sql_message(MessageId::SqlselAWindowFunctionMayNotStandIn, kw);
            return false;
        }
    }

    std::vector<WindowItemSpec> windows;
    std::vector<std::string> inner_items, outer_items, hidden_aggregates;
    std::size_t item_no = 0;
    for (const std::string& raw : split_csv(select_list)) {
        ++item_no;
        std::string expr = trim(raw), label;
        const std::size_t as_pos = find_kw(expr, "AS");
        if (as_pos != std::string::npos) { label = trim(expr.substr(as_pos + 2)); expr = trim(expr.substr(0, as_pos)); }
        auto spans = find_window_calls(expr);
        if (spans.empty()) {
            if (expr == "*" || (expr.size() > 2 && expr.compare(expr.size() - 2, 2, ".*") == 0)) {
                inner_items.push_back(expr);
                outer_items.push_back("*");
                continue;
            }
            if (label.empty()) {
                const std::size_t dot = expr.rfind('.');
                label = is_bare_column(expr) ? (dot == std::string::npos ? expr : expr.substr(dot + 1))
                                             : "col" + std::to_string(item_no);
            }
            inner_items.push_back(expr + " AS " + label);
            outer_items.push_back(label);
            continue;
        }
        // Cut each window out (right to left so offsets hold), then hoist the
        // aggregates left in the item (sum(x) * 100 / sum(sum(x)) OVER ...).
        std::string residual = expr;
        for (std::size_t s = spans.size(); s-- > 0;) {
            WindowItemSpec spec;
            std::string error;
            const std::string call = expr.substr(spans[s].first, spans[s].second - spans[s].first + 1);
            if (!parse_window_call(call, spec, error)) {
                diagnostic(execution, DiagnosticCode::Unsupported) << "SQLSEL: " << error << ".\n";
                return false;
            }
            windows.push_back(std::move(spec));
            residual = residual.substr(0, spans[s].first) + "__W" + std::to_string(windows.size()) +
                       residual.substr(spans[s].second + 1);
        }
        const auto calls = find_aggregate_calls(residual);
        for (std::size_t c = calls.size(); c-- > 0;) {
            hidden_aggregates.push_back(residual.substr(calls[c].begin, calls[c].end - calls[c].begin + 1));
            residual = residual.substr(0, calls[c].begin) + "__A" + std::to_string(hidden_aggregates.size()) +
                       residual.substr(calls[c].end + 1);
        }
        if (label.empty()) label = "col" + std::to_string(item_no);
        outer_items.push_back(residual + " AS " + label);
    }
    // An ORDER BY column the select list does not carry (ORDER BY st over
    // SELECT sid, rank() ...) is carried by the inner statement as a hidden
    // column __K<j>, and the key is rewritten to that name.
    std::vector<std::string> order_hidden;
    if (find_kw(order_limit, "ORDER") == 0 &&
        std::find(outer_items.begin(), outer_items.end(), "*") == outer_items.end()) {
        const std::size_t by = find_kw(order_limit, "BY", 5);
        const std::size_t lim = find_kw(order_limit, "LIMIT");
        std::vector<OrderItemText> keys;
        std::string ignored;
        if (by != std::string::npos &&
            parse_order_list(trim(order_limit.substr(by + 2, (lim == std::string::npos ? order_limit.size() : lim) - by - 2)),
                             keys, ignored)) {
            std::unordered_set<std::string> labels;
            for (const std::string& item : outer_items) {
                const std::size_t as_pos = find_kw(item, "AS");
                labels.insert(up(trim(as_pos == std::string::npos ? item : item.substr(as_pos + 2))));
            }
            bool changed = false;
            for (auto& key : keys) {
                if (!is_bare_column(key.key) || labels.count(up(key.key))) continue;
                const bool digits = std::all_of(key.key.begin(), key.key.end(),
                                                [](unsigned char c) { return std::isdigit(c) != 0; });
                if (digits) continue;
                const std::size_t dot = key.key.rfind('.');
                if (dot != std::string::npos && labels.count(up(key.key.substr(dot + 1)))) {
                    key.key = key.key.substr(dot + 1);
                    changed = true;
                    continue;
                }
                order_hidden.push_back(key.key);
                key.key = "__K" + std::to_string(order_hidden.size());
                changed = true;
            }
            if (changed) {
                std::string rebuilt = "ORDER BY ";
                for (std::size_t k = 0; k < keys.size(); ++k) {
                    rebuilt += (k ? ", " : "") + keys[k].key + (keys[k].descending ? " DESC" : "");
                    if (keys[k].nulls == NullsOrder::First) rebuilt += " NULLS FIRST";
                    else if (keys[k].nulls == NullsOrder::Last) rebuilt += " NULLS LAST";
                }
                if (lim != std::string::npos) rebuilt += " " + trim(order_limit.substr(lim));
                order_limit = rebuilt;
            }
        }
    }
    // Hidden columns of the inner statement.
    struct Hidden { std::size_t arg = std::string::npos; std::vector<std::size_t> part, order; };
    std::vector<Hidden> hidden(windows.size());
    std::vector<std::string> hidden_names;
    auto add_hidden = [&](const std::string& expr_text, const std::string& name) {
        inner_items.push_back(expr_text + " AS " + name);
        hidden_names.push_back(name);
        return hidden_names.size() - 1;
    };
    for (std::size_t w = 0; w < windows.size(); ++w) {
        const std::string base = "__W" + std::to_string(w + 1) + "_";
        if (!windows[w].arg.empty() && windows[w].arg != "*") hidden[w].arg = add_hidden(windows[w].arg, base + "A");
        for (std::size_t p = 0; p < windows[w].partition.size(); ++p)
            hidden[w].part.push_back(add_hidden(windows[w].partition[p], base + "P" + std::to_string(p + 1)));
        for (std::size_t o = 0; o < windows[w].order.size(); ++o)
            hidden[w].order.push_back(add_hidden(windows[w].order[o].key, base + "O" + std::to_string(o + 1)));
    }
    for (std::size_t a = 0; a < hidden_aggregates.size(); ++a)
        add_hidden(hidden_aggregates[a], "__A" + std::to_string(a + 1));
    for (std::size_t g = 0; g < grouping_calls.size(); ++g)
        add_hidden(grouping_calls[g], "__G" + std::to_string(g + 1));
    for (std::size_t k = 0; k < order_hidden.size(); ++k)
        add_hidden(order_hidden[k], "__K" + std::to_string(k + 1));

    std::string inner = "SELECT ";
    for (std::size_t i = 0; i < inner_items.size(); ++i) inner += (i ? ", " : "") + inner_items[i];
    inner += " " + from_body;
    QueryResult relation;
    if (!execute_select_term(execution, inner, &relation) || !relation.ok) return false;
    const std::size_t n = relation.rows.size();
    const std::size_t base_width = relation.columns.size();
    auto column_of = [&](std::size_t hidden_index) -> std::size_t {
        return base_width - hidden_names.size() + hidden_index;
    };
    for (auto& row : relation.rows)
        if (row.cell_kinds.empty()) row.cell_kinds.assign(row.values.size(), dottalk::TupleCellKind::Present);

    std::size_t partitions_total = 0;
    static const std::string empty_text;
    for (std::size_t w = 0; w < windows.size(); ++w) {
        const WindowItemSpec& spec = windows[w];
        std::vector<OrderKeySpec> keys;
        for (const std::size_t h : hidden[w].part) {
            OrderKeySpec k; k.position = column_of(h); k.compare = result_column_compare(relation, k.position);
            keys.push_back(k);
        }
        const std::size_t part_keys = keys.size();
        for (std::size_t o = 0; o < hidden[w].order.size(); ++o) {
            OrderKeySpec k; k.position = column_of(hidden[w].order[o]);
            k.descending = spec.order[o].descending; k.nulls = spec.order[o].nulls;
            k.compare = result_column_compare(relation, k.position);
            keys.push_back(k);
        }
        std::vector<OrderCell> cells;
        cells.reserve(n * keys.size());
        for (const auto& row : relation.rows)
            for (const auto& k : keys)
                cells.push_back(make_order_cell(row.values[k.position], dottalk::is_null_cell(row.cell_kind(k.position)), k.compare));
        const std::vector<std::size_t> index = keys.empty() ? [&] {
            std::vector<std::size_t> v(n); for (std::size_t i = 0; i < n; ++i) v[i] = i; return v; }()
            : order_indices(cells, keys, n, -1);
        auto same = [&](std::size_t a, std::size_t b, std::size_t from_key, std::size_t to_key) {
            for (std::size_t k = from_key; k < to_key; ++k) {
                const OrderCell& x = cells[a * keys.size() + k];
                const OrderCell& y = cells[b * keys.size() + k];
                if (x.null || y.null) { if (x.null && y.null) continue; return false; }
                if (order_cell_compare(x, y, keys[k].compare) != 0) return false;
            }
            return true;
        };
        const std::size_t arg_col = hidden[w].arg == std::string::npos ? std::string::npos : column_of(hidden[w].arg);
        const OrderCompare arg_compare = arg_col == std::string::npos ? OrderCompare::Text
                                                                      : result_column_compare(relation, arg_col);
        const bool ranking = spec.func == "RANK" || spec.func == "DENSE_RANK" || spec.func == "ROW_NUMBER";
        int decimals = 0;
        if (spec.func == "AVG") decimals = 6;
        else if (spec.func == "SUM" && arg_col != std::string::npos) {
            const auto& arg_column = relation.columns[arg_col];
            decimals = shown_decimals(relation.rows, arg_col, std::max(0, static_cast<int>(arg_column.fdec)),
                                      is_double_column(arg_column) ? kDoubleTextDecimals : 6);
        }
        const bool exact_sum = (spec.func == "SUM" || spec.func == "AVG") && arg_col != std::string::npos &&
                               column_sums_exactly(relation.columns[arg_col]);   // DQ-0235 step 2
        std::vector<std::string> out_value(n);
        std::vector<bool> out_null(n, false);
        std::size_t start = 0;
        while (start < n) {
            std::size_t end = start + 1;
            while (end < n && same(index[start], index[end], 0, part_keys)) ++end;
            ++partitions_total;
            // Peer groups inside [start, end).
            std::size_t dense = 0;
            double sum = 0; std::size_t count = 0; std::size_t rows_seen = 0;
            dottalk::expr::ExactDecimal exact_total;
            std::optional<std::size_t> best;   // row of MIN / MAX so far
            auto take = [&](std::size_t r) {
                ++rows_seen;
                if (arg_col == std::string::npos) { ++count; return; }
                const auto& row = relation.rows[r];
                if (dottalk::is_null_cell(row.cell_kind(arg_col))) return;
                const std::string v = trim(row.values[arg_col]);
                if (v.empty()) return;
                if (spec.func == "MIN" || spec.func == "MAX") {
                    if (!best) { best = r; ++count; return; }
                    const OrderCell a = make_order_cell(v, false, arg_compare);
                    const OrderCell b = make_order_cell(relation.rows[*best].values[arg_col], false, arg_compare);
                    const int c = order_cell_compare(a, b, arg_compare);
                    if ((spec.func == "MIN" && c < 0) || (spec.func == "MAX" && c > 0)) best = r;
                    ++count;
                    return;
                }
                ++count;
                if (exact_sum) exact_total = dottalk::expr::exact_add(exact_total, exact_cell(v));
                else sum += std::strtod(v.c_str(), nullptr);
            };
            auto current = [&](std::size_t r) {
                if (spec.func == "COUNT") { out_value[r] = std::to_string(count); return; }
                if (count == 0) { out_null[r] = true; return; }
                if (exact_sum)
                    out_value[r] = dottalk::expr::exact_to_text(
                        spec.func == "SUM" ? exact_total : dottalk::expr::exact_average(exact_total, count, decimals), decimals);
                else if (spec.func == "SUM") out_value[r] = format_aggregate_number(sum, decimals);
                else if (spec.func == "AVG") out_value[r] = format_aggregate_number(sum / static_cast<double>(count), 6);
                else out_value[r] = relation.rows[*best].values[arg_col];
            };
            if (!ranking && spec.order.empty()) {
                for (std::size_t i = start; i < end; ++i) take(index[i]);
                for (std::size_t i = start; i < end; ++i) current(index[i]);
            } else {
                std::size_t peer = start;
                while (peer < end) {
                    std::size_t peer_end = peer + 1;
                    while (peer_end < end && same(index[peer], index[peer_end], part_keys, keys.size())) ++peer_end;
                    ++dense;
                    for (std::size_t i = peer; i < peer_end; ++i) {
                        const std::size_t r = index[i];
                        if (spec.func == "ROW_NUMBER") out_value[r] = std::to_string(i - start + 1);
                        else if (spec.func == "RANK") out_value[r] = std::to_string(peer - start + 1);
                        else if (spec.func == "DENSE_RANK") out_value[r] = std::to_string(dense);
                        else if (spec.rows_frame) { take(r); current(r); }
                    }
                    if (!ranking && !spec.rows_frame) {
                        for (std::size_t i = peer; i < peer_end; ++i) take(index[i]);
                        for (std::size_t i = peer; i < peer_end; ++i) current(index[i]);
                    }
                    peer = peer_end;
                }
            }
            (void)rows_seen;
            start = end;
        }
        dottalk::TupleColumn column;
        column.name = "__W" + std::to_string(w + 1);
        column.field = column.name;
        column.area_slot = -1;
        if ((spec.func == "MIN" || spec.func == "MAX") && arg_col != std::string::npos) {
            const auto& src = relation.columns[arg_col];
            column.ftype = src.ftype; column.flen = src.flen; column.fdec = src.fdec;
            column.exact_digits = !column_is_approximate(src);
        } else {
            column.ftype = 'N';
            column.fdec = spec.func == "AVG" ? 6 : (spec.func == "SUM" ? decimals : 0);
            column.exact_digits = spec.func != "AVG" && (spec.func != "SUM" || exact_sum);
        }
        relation.columns.push_back(column);
        for (std::size_t r = 0; r < n; ++r) {
            relation.rows[r].values.push_back(out_null[r] ? std::string() : out_value[r]);
            relation.rows[r].cell_kinds.push_back(out_null[r] ? dottalk::TupleCellKind::Null
                                                              : dottalk::TupleCellKind::Present);
        }
    }
    static std::size_t window_serial = 0;
    const std::string name = "__WIN" + std::to_string(++window_serial);
    std::string error;
    if (!register_relation(execution, name, std::move(relation), {}, error)) {
        diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselWindowFunctions, error);
        return false;
    }
    diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselWindowFunctionsItemSOverRowS, windows.size(), n, partitions_total);
    std::string outer;
    for (std::size_t i = 0; i < outer_items.size(); ++i) outer += (i ? ", " : "") + outer_items[i];
    tail = "SELECT " + distinct + outer + " FROM " + name + (order_limit.empty() ? std::string() : " " + order_limit);
    return true;
}

// SPEED ROUND (2026-12-12, owner card "Go, as planned"): ROLLUP RUNS ITS
// SOURCE ONCE. Round 2 ran every grouping level as a whole statement, so the
// FROM / WHERE / joins ran once per level (Q67: 9 levels, 9 four-table joins).
// expand_group_by_rollup finds the column references the levels need (in the
// select items, GROUP BY columns, ROLLUP columns, HAVING and GROUPING() args),
// so the source runs once as `SELECT <refs> FROM ... WHERE ...` into an
// in-memory relation and each level groups that relation instead. It returns
// false -- and the caller keeps the per-level path -- whenever the text is not
// plain enough to be sure: a subquery, an EXTRACT/SUBSTRING ... FROM form, a
// `*` item, an unqualified name that two qualifiers also use, or a rename
// that would change an unlabeled expression's printed name.
struct RollupRef { std::string text; std::string name; };

bool rollup_keyword(const std::string& upper) {
    static const std::set<std::string> words = {
        "AND", "OR", "NOT", "NULL", "IS", "IN", "BETWEEN", "LIKE", "ESCAPE", "CASE", "WHEN", "THEN",
        "ELSE", "END", "AS", "DISTINCT", "ALL", "TRUE", "FALSE", "ASC", "DESC", "NULLS", "FIRST", "LAST",
        "INTEGER", "INT", "BIGINT", "SMALLINT", "DECIMAL", "NUMERIC", "DOUBLE", "PRECISION", "REAL",
        "FLOAT", "CHAR", "VARCHAR", "TEXT", "DATE", "INTERVAL", "DAY", "DAYS", "MONTH", "MONTHS", "YEAR",
        "YEARS", "STRING", "LOGICAL"};
    return words.count(upper) != 0;
}

// Calls `visit(start, length, token)` for every column reference in `text`
// (an identifier or qualifier.identifier outside quotes, not a function name,
// not a keyword, not part of a number). Returns false on a form it refuses.
template <class Visit>
bool scan_rollup_refs(const std::string& text, Visit visit) {
    const std::string upper = up(text);
    if (find_kw(upper, "SELECT") != std::string::npos || find_kw(upper, "FROM") != std::string::npos ||
        find_kw(upper, "OVER") != std::string::npos) return false;
    char quote = 0;
    for (std::size_t i = 0; i < text.size();) {
        const char c = text[i];
        if (quote) { if (c == quote) quote = 0; ++i; continue; }
        if (c == '\'' || c == '"') { quote = c; ++i; continue; }
        const unsigned char uc = static_cast<unsigned char>(c);
        if (std::isdigit(uc)) {
            while (i < text.size() && (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '.' || text[i] == '_')) ++i;
            continue;
        }
        if (!(std::isalpha(uc) || c == '_')) { ++i; continue; }
        const std::size_t start = i;
        auto word_end = [&](std::size_t k) {
            while (k < text.size() && (std::isalnum(static_cast<unsigned char>(text[k])) || text[k] == '_')) ++k;
            return k;
        };
        std::size_t end = word_end(i);
        if (end + 1 < text.size() && text[end] == '.' &&
            (std::isalpha(static_cast<unsigned char>(text[end + 1])) || text[end + 1] == '_'))
            end = word_end(end + 1);
        i = end;
        const std::string token = text.substr(start, end - start);
        std::size_t next = end;
        while (next < text.size() && std::isspace(static_cast<unsigned char>(text[next]))) ++next;
        if (next < text.size() && text[next] == '(') continue;            // function name
        if (token.find('.') == std::string::npos && rollup_keyword(up(token))) continue;
        visit(start, end - start, token);
    }
    return true;
}

bool rewrite_rollup_text(std::string& text, const std::map<std::string, std::string>& names) {
    std::vector<std::pair<std::size_t, std::size_t>> spans;
    std::vector<std::string> repl;
    const bool ok = scan_rollup_refs(text, [&](std::size_t at, std::size_t len, const std::string& token) {
        const auto it = names.find(up(token));
        if (it == names.end()) return;
        spans.emplace_back(at, len);
        repl.push_back(it->second);
    });
    if (!ok) return false;
    for (std::size_t k = spans.size(); k-- > 0;)
        text = text.substr(0, spans[k].first) + repl[k] + text.substr(spans[k].first + spans[k].second);
    return true;
}

// TPC-DS gaps round 2 (owner card "Go, as planned", 2026-12-11; Q05 Q14 Q18
// Q22 Q77 Q80): GROUP BY [cols,] ROLLUP (a, b, ...) is the standard expansion
// -- one grouping per prefix of the ROLLUP list, from all of it down to none,
// each run as an ordinary grouped statement with the columns it does not
// group written as NULL, and GROUPING(col) as 1 there and 0 elsewhere. The
// levels are joined as one in-memory relation (UNION ALL), and ORDER BY and
// LIMIT then apply to it as written. `handled` is false when the statement
// has no ROLLUP.
bool expand_group_by_rollup(QueryExecution& execution, std::string& tail, bool& handled) {
    handled = false;
    const std::size_t from_pos = find_kw(tail, "FROM");
    if (from_pos == std::string::npos) return true;
    const std::size_t group_pos = find_kw(tail, "GROUP", from_pos + 4);
    if (group_pos == std::string::npos) return true;
    const std::size_t by_pos = find_kw(tail, "BY", group_pos + 5);
    if (by_pos == std::string::npos) return true;
    if (find_kw(tail, "ROLLUP", by_pos + 2) == std::string::npos) return true;
    const std::size_t having_pos = find_kw(tail, "HAVING", by_pos + 2);
    const std::size_t order_pos = find_kw(tail, "ORDER", by_pos + 2);
    const std::size_t limit_pos = find_kw(tail, "LIMIT", by_pos + 2);
    std::size_t group_end = tail.size();
    for (const std::size_t at : {having_pos, order_pos, limit_pos})
        if (at != std::string::npos) group_end = std::min(group_end, at);
    std::vector<std::string> fixed, rollup;
    bool found = false;
    for (const std::string& raw : split_csv(tail.substr(by_pos + 2, group_end - by_pos - 2))) {
        const std::string item = trim(raw);
        if (find_kw(item, "ROLLUP") == 0) {
            const std::size_t open = item.find('(');
            if (open == std::string::npos || item.back() != ')' || matching_paren(item, open) != item.size() - 1 ||
                !trim(item.substr(6, open - 6)).empty() || found) return true;
            for (const std::string& c : split_csv(item.substr(open + 1, item.size() - open - 2)))
                rollup.push_back(trim(c));
            found = true;
        } else {
            fixed.push_back(item);
        }
    }
    if (!found || rollup.empty()) return true;
    handled = true;

    std::size_t list_start = 0;
    if (find_kw(tail, "SELECT") == 0) list_start = 6;
    std::string select_list = trim(tail.substr(list_start, from_pos - list_start));
    std::string distinct;
    if (find_kw(select_list, "DISTINCT") == 0) { distinct = "DISTINCT "; select_list = trim(select_list.substr(8)); }
    select_list = add_implicit_aliases(select_list);
    const std::string from_where = trim(tail.substr(from_pos, group_pos - from_pos));
    std::string having;
    if (having_pos != std::string::npos) {
        std::size_t end = tail.size();
        for (const std::size_t at : {order_pos, limit_pos})
            if (at != std::string::npos && at > having_pos) end = std::min(end, at);
        having = trim(tail.substr(having_pos + 6, end - having_pos - 6));
    }
    std::size_t tail_from = tail.size();
    for (const std::size_t at : {order_pos, limit_pos})
        if (at != std::string::npos) tail_from = std::min(tail_from, at);
    std::string order_limit = trim(tail.substr(tail_from));

    auto short_text = [](const std::string& t) {
        std::string m = order_match_text(t);
        const std::size_t dot = m.rfind('.');
        return dot == std::string::npos ? m : m.substr(dot + 1);
    };
    auto is_rolled = [&](const std::string& expr, std::size_t level) {
        for (std::size_t i = level; i < rollup.size(); ++i)
            if (order_match_text(expr) == order_match_text(rollup[i]) ||
                (is_bare_column(trim(expr)) && short_text(expr) == short_text(rollup[i]))) return true;
        return false;
    };
    // GROUPING(col) -> 1 when col is rolled up at this level, else 0.
    auto rewrite_grouping = [&](std::string text, std::size_t level) {
        for (std::size_t at = find_kw(text, "GROUPING"); at != std::string::npos; at = find_kw(text, "GROUPING", at + 1)) {
            std::size_t open = at + 8;
            while (open < text.size() && std::isspace(static_cast<unsigned char>(text[open]))) ++open;
            if (open >= text.size() || text[open] != '(') continue;
            const std::size_t close = matching_paren(text, open);
            if (close == std::string::npos) break;
            const std::string arg = text.substr(open + 1, close - open - 1);
            const std::string bit = is_rolled(arg, level) ? "1" : "0";
            text = text.substr(0, at) + bit + text.substr(close + 1);
        }
        return text;
    };

    // GROUPING(col) in ORDER BY (Q18): each level carries it as a hidden
    // column __GRPk, which the ORDER BY then reads by name.
    std::vector<std::string> grouping_args;
    for (std::size_t at = find_kw(order_limit, "GROUPING"); at != std::string::npos;
         at = find_kw(order_limit, "GROUPING", at + 1)) {
        std::size_t open = at + 8;
        while (open < order_limit.size() && std::isspace(static_cast<unsigned char>(order_limit[open]))) ++open;
        if (open >= order_limit.size() || order_limit[open] != '(') continue;
        const std::size_t close = matching_paren(order_limit, open);
        if (close == std::string::npos) break;
        const std::string arg = trim(order_limit.substr(open + 1, close - open - 1));
        std::size_t k = 0;
        while (k < grouping_args.size() && order_match_text(grouping_args[k]) != order_match_text(arg)) ++k;
        if (k == grouping_args.size()) grouping_args.push_back(arg);
        const std::string name = "__GRP" + std::to_string(k + 1);
        order_limit = order_limit.substr(0, at) + name + order_limit.substr(close + 1);
    }

    // Speed round: run the source once (see scan_rollup_refs above).
    std::string level_from = from_where;
    bool source_once = false;
    {
        std::vector<std::string> texts;
        bool plain = true;
        for (const std::string& raw : split_csv(select_list)) {
            std::string expr = trim(raw);
            const std::size_t as_pos = find_kw(expr, "AS");
            if (as_pos != std::string::npos) expr = trim(expr.substr(0, as_pos));
            if (expr == "*" || (expr.size() > 2 && expr.compare(expr.size() - 2, 2, ".*") == 0)) plain = false;
            texts.push_back(expr);
        }
        for (const auto& f : fixed) texts.push_back(f);
        for (const auto& r : rollup) texts.push_back(r);
        for (const auto& g : grouping_args) texts.push_back(g);
        if (!having.empty()) texts.push_back(having);
        // Collect references: upper-cased token -> spelling, grouped by field.
        std::map<std::string, std::string> spelled;            // UPPER token -> as written
        std::map<std::string, std::set<std::string>> by_field;  // UPPER field -> UPPER qualifiers ("" = bare)
        for (const auto& t : texts) {
            if (!plain) break;
            plain = scan_rollup_refs(t, [&](std::size_t, std::size_t, const std::string& token) {
                const std::string u = up(token);
                spelled.emplace(u, token);
                const std::size_t dot = u.find('.');
                by_field[dot == std::string::npos ? u : u.substr(dot + 1)].insert(dot == std::string::npos ? std::string() : u.substr(0, dot));
            });
        }
        std::map<std::string, std::string> names;   // UPPER token -> relation column name
        std::vector<std::pair<std::string, std::string>> source_items;   // spelling, name
        for (const auto& [field, quals] : by_field) {
            if (!plain) break;
            std::set<std::string> named(quals);
            named.erase(std::string());
            if (named.size() > 1 && quals.count(std::string())) { plain = false; break; }
            if (named.size() <= 1) {
                const std::string name = "__RS_" + field;
                const std::string source = named.empty() ? spelled[field] : spelled[*named.begin() + "." + field];
                source_items.emplace_back(source, name);
                for (const auto& q : quals) names[q.empty() ? field : q + "." + field] = name;
            } else {
                for (const auto& q : named) {
                    const std::string name = "__RS_" + q + "__" + field;
                    source_items.emplace_back(spelled[q + "." + field], name);
                    names[q + "." + field] = name;
                }
            }
        }
        if (plain) {
            // Rewrite every text; an unlabeled item keeps its printed name.
            std::string new_list;
            for (const std::string& raw : split_csv(select_list)) {
                std::string expr = trim(raw), label;
                const std::size_t as_pos = find_kw(expr, "AS");
                if (as_pos != std::string::npos) { label = trim(expr.substr(as_pos + 2)); expr = trim(expr.substr(0, as_pos)); }
                std::string out = expr;
                if (!rewrite_rollup_text(out, names)) { plain = false; break; }
                if (label.empty() && out != expr) {
                    if (!is_bare_column(expr)) { plain = false; break; }
                    label = short_text(expr);
                }
                new_list += (new_list.empty() ? "" : ", ") + out + (label.empty() ? std::string() : " AS " + label);
            }
            std::vector<std::string> new_fixed = fixed, new_rollup = rollup, new_grouping = grouping_args;
            std::string new_having = having;
            for (auto* list : {&new_fixed, &new_rollup, &new_grouping})
                for (auto& t : *list) if (plain && !rewrite_rollup_text(t, names)) plain = false;
            if (plain && !new_having.empty() && !rewrite_rollup_text(new_having, names)) plain = false;
            if (plain) {
                std::string items;
                for (const auto& [src, name] : source_items) items += (items.empty() ? "" : ", ") + src + " AS " + name;
                if (items.empty()) items = "1 AS __RS_ONE";
                QueryResult source;
                if (!execute_select_term(execution, "SELECT " + items + " " + from_where, &source) || !source.ok) return false;
                static std::size_t source_serial = 0;
                const std::string source_name = "__RSRC" + std::to_string(++source_serial);
                const std::size_t source_rows = source.rows.size();
                std::string error;
                if (!register_relation(execution, source_name, std::move(source), {}, error)) {
                    diagnostic(execution, DiagnosticCode::Syntax) << "SQLSEL: GROUP BY ROLLUP: " << error << ".\n";
                    return false;
                }
                diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselGroupByRollupSourceRunOnceRow, source_rows, source_items.size());
                select_list = new_list;
                fixed = std::move(new_fixed);
                rollup = std::move(new_rollup);
                grouping_args = std::move(new_grouping);
                having = new_having;
                level_from = "FROM " + source_name;
                source_once = true;
            }
        }
        if (!source_once)
            diagnostic(execution, DiagnosticCode::Information)
                << sql_message(MessageId::SqlselGroupByRollupSourceRunsPerLevel);
    }

    QueryResult combined;
    std::size_t levels = 0;
    for (std::size_t level = rollup.size() + 1; level-- > 0;) {
        std::string items;
        for (const std::string& raw : split_csv(select_list)) {
            std::string expr = trim(raw), label;
            const std::size_t as_pos = find_kw(expr, "AS");
            if (as_pos != std::string::npos) { label = trim(expr.substr(as_pos + 2)); expr = trim(expr.substr(0, as_pos)); }
            std::string out;
            if (is_rolled(expr, level)) {
                out = "NULL AS " + (label.empty() ? short_text(expr) : label);
            } else {
                out = rewrite_grouping(expr, level);
                if (!label.empty()) out += " AS " + label;
                else if (out != expr) out += " AS " + short_text(expr);
            }
            items += (items.empty() ? "" : ", ") + out;
        }
        for (std::size_t k = 0; k < grouping_args.size(); ++k)
            items += std::string(", ") + (is_rolled(grouping_args[k], level) ? "1" : "0") + " AS __GRP" + std::to_string(k + 1);
        std::string group_list;
        for (const auto& f : fixed) group_list += (group_list.empty() ? "" : ", ") + f;
        for (std::size_t i = 0; i < level; ++i) group_list += (group_list.empty() ? "" : ", ") + rollup[i];
        std::string sql = "SELECT " + distinct + items + " " + level_from;
        if (!group_list.empty()) sql += " GROUP BY " + group_list;
        if (!having.empty()) sql += " HAVING " + rewrite_grouping(having, level);
        QueryResult part;
        if (!execute_select_term(execution, sql, &part) || !part.ok) return false;
        ++levels;
        if (level == rollup.size()) {
            combined = std::move(part);
            continue;
        }
        if (part.columns.size() != combined.columns.size()) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselGroupByRollupLevelReturnedColumnS,
                level, part.columns.size(), combined.columns.size());
            return false;
        }
        for (auto& row : part.rows) {
            row.columns = combined.columns;
            combined.rows.push_back(std::move(row));
        }
    }
    static std::size_t rollup_serial = 0;
    const std::string name = "__ROLLUP" + std::to_string(++rollup_serial);
    const std::size_t total = combined.rows.size();
    std::string visible = "*";
    if (!grouping_args.empty()) {
        visible.clear();
        for (std::size_t i = 0; i + grouping_args.size() < combined.columns.size(); ++i)
            visible += (visible.empty() ? "" : ", ") + relation_column_field(combined.columns[i]);
    }
    std::string error;
    if (!register_relation(execution, name, std::move(combined), {}, error)) {
        diagnostic(execution, DiagnosticCode::Syntax) << "SQLSEL: GROUP BY ROLLUP: " << error << ".\n";
        return false;
    }
    diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselGroupByRollupGroupingLevelSRun, levels, total);
    tail = "SELECT " + visible + " FROM " + name + (order_limit.empty() ? std::string() : " " + order_limit);
    return true;
}

// TPC-DS round 3 (Q57): `v1. cc_name` -- spaces after the dot of a qualified
// name, as the published query text writes it -- reads as `v1.cc_name`.
// Outside quotes, and only after a word that starts with a letter or '_'
// (so a number such as `1. 5` is left alone).
std::string squeeze_qualifier_spaces(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    char quote = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        out.push_back(c);
        if (quote) { if (c == quote) quote = 0; continue; }
        if (c == '\'' || c == '"') { quote = c; continue; }
        if (c != '.' || i + 1 >= text.size() || !std::isspace(static_cast<unsigned char>(text[i + 1]))) continue;
        std::size_t w = i;
        while (w > 0 && (std::isalnum(static_cast<unsigned char>(text[w - 1])) || text[w - 1] == '_')) --w;
        if (w == i || !(std::isalpha(static_cast<unsigned char>(text[w])) || text[w] == '_')) continue;
        std::size_t j = i + 1;
        while (j < text.size() && std::isspace(static_cast<unsigned char>(text[j]))) ++j;
        if (j < text.size() && (std::isalpha(static_cast<unsigned char>(text[j])) || text[j] == '_')) i = j - 1;
    }
    return out;
}

template <typename Resolve>
std::string blob_guard(const std::string& statement, Resolve resolve);   // below, with the BLOB rules

std::unordered_set<std::string> column_names(const xbase::DbArea& area) {
    std::unordered_set<std::string> names;
    for (const auto& field : area.fields()) names.insert(up(trim(field.name)));
    return names;
}

// AIF-117 (owner card 2026-12-24 PT): a double-quoted word on its own is the
// column of that name, and text only where it can be no column. The rules are in
// cli/sqlsel_quoted_names.hpp. Runs once the derived tables of the FROM clause
// have names, and reads a WITH name, derived table or view only when a quoted
// word is there to look up. False after reporting a refusal.
bool read_quoted_names(QueryExecution& execution, std::string& tail) {
    if (tail.find('"') == std::string::npos) return true;
    const auto columns_of = [&](const std::string& table) -> std::optional<std::unordered_set<std::string>> {
        if (execution.is_relation(table)) {
            const QueryResult* rows = execution.relation(table);
            if (!rows) return std::nullopt;
            std::unordered_set<std::string> names;
            for (const auto& column : rows->columns) {
                const std::string name = up(trim(column.name));
                names.insert(name);
                if (const auto dot = name.rfind('.'); dot != std::string::npos) names.insert(name.substr(dot + 1));
            }
            return names;
        }
        xbase::DbArea* area = execution.context.resolve_table ? execution.context.resolve_table(table) : nullptr;
        if (!area || !area->isOpen()) return std::nullopt;   // refused by name later
        return column_names(*area);
    };
    quoted_names::Result read = quoted_names::resolve(tail, columns_of);
    if (!read.refusal.empty()) {
        diagnostic(execution, DiagnosticCode::UnknownColumn) << "SQLSEL: " << read.refusal << ".\n";
        return false;
    }
    tail = std::move(read.text);
    if (!read.columns.empty() && execution.context.resolve_table) {
        // The BLOB check ran on the statement as written, where these were text.
        const std::string why = blob_guard(tail, execution.context.resolve_table);
        if (!why.empty()) {
            diagnostic(execution, DiagnosticCode::Unsupported) << "SQLSEL: " << why << ".\n";
            return false;
        }
    }
    return true;
}

bool execute_select_term(QueryExecution& execution, const std::string& tail_in, QueryResult* result_out) {
    if (result_out) *result_out = QueryResult{};
    std::string tail = trim(tail_in);
    if (tail.empty()) return false;
    if (tail.find(". ") != std::string::npos) tail = squeeze_qualifier_spaces(tail);
    if (tail.front() == '(') tail = unwrap_setop_operands(tail);
    if (tail.find('*') != std::string::npos && find_kw(tail, "FROM") != std::string::npos)
        tail = fold_factor_into_subquery(tail);
    if (up(tail).find("OUTER") != std::string::npos) tail = drop_outer_noise_word(tail);
    // Round C: WITH names and derived tables become in-memory relations
    // before the statement is parsed; the text then names them as tables.
    if (find_kw(tail, "WITH") == 0) {
        RelationScope scope(execution);
        std::string rest;
        if (!materialize_with_clause(execution, tail, rest)) return true;
        return try_execute_select(execution, rest, result_out);
    }
    if (find_kw(tail, "FROM") != std::string::npos && tail.find('(') != std::string::npos &&
        !materialize_derived_tables(execution, tail)) {
        return true;
    }
    if (!read_quoted_names(execution, tail)) return true;
    // TPC-DS round 1 (owner card "Structural check", 2026-12-11): a WHERE the
    // expression compiler cannot parse is refused here, before any WITH body
    // or derived table runs for the comma join's column lists. Nothing is
    // evaluated; the message is the one the statement would print later.
    if (!statement_shape_ok(execution, tail)) return true;
    if (find_kw(tail, "FROM") != std::string::npos && tail.find(',') != std::string::npos &&
        !rewrite_comma_joins(execution, tail)) {
        return true;
    }
    if (!literalize_uncorrelated_subqueries(execution, tail)) return true;
    {
        bool windowed = false;
        try {
            if (!expand_window_functions(execution, tail, windowed)) return true;
        } catch (const dottalk::expr::ArithmeticRefusal& ex) {   // DQ-0235: a SUM or AVG past 38 digits
            diagnostic(execution, DiagnosticCode::Evaluation) << sql_message(MessageId::SqlselWindowFunctions, ex.what());
            return true;
        }
    }
    {
        bool rolled = false;
        if (!expand_group_by_rollup(execution, tail, rolled)) return true;
    }

    // OQ-14 (owner ruling, 2026-08-08): the inner SELECT is OPTIONAL. SQLSEL is itself the
    // select verb -- `SQLSEL <list> FROM ...` is canonical; `SQLSEL SELECT <list> FROM ...`
    // still parses. A SQL select is identified by a top-level FROM; a LEADING SELECT is
    // consumed if present. No FROM with a leading SELECT is a malformed select (reported);
    // no FROM and no SELECT is not our statement, so the caller keeps its legacy scan path.
    const bool had_select = (find_kw(tail, "SELECT") == 0);
    const std::size_t list_start = had_select ? 6 : 0;   // skip a leading "SELECT" (6 chars)

    const std::size_t from_pos = find_kw(tail, "FROM", list_start);
    if (from_pos == std::string::npos) {
        if (!had_select) return false;   // no SELECT, no FROM -> legacy predicate-scan path
        diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselExpectedFromAfterTheSelectList);
        if (execution.cli) print_statement_usage();
        return true;
    }

    std::string select_list = trim(tail.substr(list_start, from_pos - list_start));
    if (select_list.empty()) {
        diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselTheSelectListIsEmpty2);
        if (execution.cli) print_statement_usage();
        return true;
    }
    bool select_distinct = false;
    if (find_kw(select_list, "DISTINCT") == 0) {
        select_distinct = true;
        select_list = trim(select_list.substr(8));
        if (select_list.empty()) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselDistinctRequiresASelectList);
            return true;
        }
    }
    // AIF-177: `<expr> <name>` becomes `<expr> AS <name>` (SQL-92 optional AS),
    // after DISTINCT is taken off so `DISTINCT x y` cannot read as "DISTINCT x".
    select_list = add_implicit_aliases(select_list);

    const bool has_grouping_clause = find_kw(tail, "GROUP", from_pos + 4) != std::string::npos ||
                                     find_kw(tail, "HAVING", from_pos + 4) != std::string::npos;
    bool has_new_aggregate = false;
    const std::vector<std::string> select_items = split_csv(select_list);
    for (const std::string& token : select_items) {
        AggregateItem aggregate;
        std::string aggregate_error;
        if (!parse_aggregate_item(token, aggregate, aggregate_error)) {
            if (find_kw(up(token), "SUM") == 0 || find_kw(up(token), "AVG") == 0 ||
                find_kw(up(token), "MIN") == 0 || find_kw(up(token), "MAX") == 0 ||
                find_kw(up(token), "COUNT") == 0 || find_kw(up(token), "STDDEV") == 0 ||
                find_kw(up(token), "STDDEV_SAMP") == 0 || find_kw(up(token), "VAR_SAMP") == 0 ||
                find_kw(up(token), "VARIANCE") == 0) {
                return execute_aggregate_term(execution, tail, select_list, select_distinct, result_out);
            }
            continue;
        }
        if (aggregate.kind != AggregateKind::None &&
            (aggregate.kind != AggregateKind::CountStar ||
             select_items.size() > 1 ||   // DQ-0236: SELECT 'x', COUNT(*)
             find_kw(token, "AS") != std::string::npos)) {
            has_new_aggregate = true;
        } else if (aggregate.kind == AggregateKind::None &&
                   !find_aggregate_calls(aggregate.source).empty()) {
            has_new_aggregate = true;   // AIF-169 item 4: SUM(a) - SUM(b)
        }
    }
    if (has_grouping_clause || has_new_aggregate) {
        return execute_aggregate_term(execution, tail, select_list, select_distinct, result_out);
    }

    bool expression_projection = false;
    for (const std::string& raw : split_csv(select_list)) {
        std::string core = raw;
        const std::size_t as_pos = find_kw(core, "AS");
        if (as_pos != std::string::npos) {
            expression_projection = true;
            core = trim(core.substr(0, as_pos));
        }
        std::string compact;
        for (const char c : core) {
            if (!std::isspace(static_cast<unsigned char>(c))) compact.push_back(c);
        }
        if (core != "*" && up(compact) != "COUNT(*)" && !is_bare_column(core)) {
            expression_projection = true;
        }
    }
    const std::size_t projection_order_pos = find_kw(tail, "ORDER", from_pos + 4);
    bool multi_order = false;
    if (projection_order_pos != std::string::npos) {
        const std::size_t projection_limit_pos = find_kw(tail, "LIMIT", projection_order_pos + 5);
        const std::size_t order_end = projection_limit_pos == std::string::npos
            ? tail.size() : projection_limit_pos;
        const std::string order_text = tail.substr(projection_order_pos, order_end - projection_order_pos);
        multi_order = order_text.find(',') != std::string::npos;
        // TPC-DS round 3 (Q74): ORDER BY <position> is read by the expression
        // projection's ORDER BY, which takes ordinals; the plain path takes a name.
        std::istringstream words(order_text);
        std::string order_word, by_word, first_key;
        words >> order_word >> by_word >> first_key;
        if (!first_key.empty() &&
            std::all_of(first_key.begin(), first_key.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
            multi_order = true;
    }
    if (expression_projection || multi_order) {
        return execute_expression_projection(execution, tail, select_list, select_distinct, result_out);
    }

    // Optional trailing clauses, in grammar order.
    const std::size_t where_pos = find_kw(tail, "WHERE", from_pos + 4);
    const std::size_t order_pos = find_kw(tail, "ORDER", from_pos + 4);
    const std::size_t limit_pos = find_kw(tail, "LIMIT", from_pos + 4);

    std::size_t from_end = tail.size();
    if (where_pos != std::string::npos) from_end = std::min(from_end, where_pos);
    if (order_pos != std::string::npos) from_end = std::min(from_end, order_pos);
    if (limit_pos != std::string::npos) from_end = std::min(from_end, limit_pos);

    const std::string table_clause = trim(tail.substr(from_pos + 4, from_end - (from_pos + 4)));
    const bool has_join = find_kw(table_clause, "JOIN") != std::string::npos;
    std::string table_name;
    TableRef single_table;
    if (!has_join) {
        std::string table_error;
        if (!parse_table_ref(table_clause, single_table, table_error)) {
            diagnostic(execution, DiagnosticCode::Syntax) << "SQLSEL: " << table_error << ".\n";
            return true;
        }
        table_name = single_table.name;
    }

    std::string where_text;
    if (where_pos != std::string::npos) {
        std::size_t where_end = tail.size();
        if (order_pos != std::string::npos && order_pos > where_pos) where_end = std::min(where_end, order_pos);
        if (limit_pos != std::string::npos && limit_pos > where_pos) where_end = std::min(where_end, limit_pos);
        where_text = trim(tail.substr(where_pos + 5, where_end - (where_pos + 5)));
        if (where_text.empty()) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselWhereRequiresAPredicate);
            return true;
        }
    }

    // ORDER BY <field> [ASC|DESC]
    std::string order_field;
    bool order_desc = false;
    NullsOrder order_nulls = NullsOrder::Default;
    if (order_pos != std::string::npos) {
        std::size_t order_end = tail.size();
        if (limit_pos != std::string::npos && limit_pos > order_pos) order_end = limit_pos;
        std::string order_text = trim(tail.substr(order_pos + 5, order_end - (order_pos + 5)));
        std::istringstream os(order_text);
        std::string by_tok;
        os >> by_tok;
        if (up(by_tok) != "BY") {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselExpectedOrderByFieldAscDesc);
            return true;
        }
        os >> order_field;
        if (order_field.empty()) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselOrderByRequiresAFieldName);
            return true;
        }
        std::string modifier_error;
        if (!parse_order_modifiers(os, order_desc, order_nulls, modifier_error)) {
            diagnostic(execution, DiagnosticCode::Syntax) << "SQLSEL: " << modifier_error << ".\n";
            return true;
        }
        if (!is_bare_column(order_field)) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselOrderByAcceptsABareFieldName, order_field);
            return true;
        }
        // strip any TABLE. prefix for the field read
        if (!has_join) {
            const std::size_t dot = order_field.find('.');
            if (dot != std::string::npos) {
                const std::string qualifier = order_field.substr(0, dot);
                if (!qualifier_matches(single_table, qualifier)) {
                    diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselOrderByQualifierDoesNotNameTable, qualifier, single_table.alias);
                    return true;
                }
                order_field = order_field.substr(dot + 1);
            }
        }
    }

    long long limit_n = -1;
    if (limit_pos != std::string::npos) {
        const std::string limit_text = trim(tail.substr(limit_pos + 5));
        try {
            std::size_t used = 0;
            limit_n = std::stoll(limit_text, &used);
            if (used != limit_text.size() || limit_n < 0) throw std::invalid_argument("bad");
        } catch (...) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselLimitExpectsANonNegativeIntegerGot, limit_text);
            return true;
        }
    }

    // P4 JOIN owns the full FROM clause. Keep it out of the single-table
    // resolver below so no REL/session state can leak into matching.
    if (has_join) {
        if (find_subquery_paren(where_text) != std::string::npos) {
            return execute_join_subquery_where(execution, select_list, table_clause, where_text, select_distinct,
                                               order_field, order_desc, order_nulls, limit_n, result_out);
        }
        if (!select_distinct) {
            return execute_join(execution, select_list, table_clause, where_text,
                                order_field, order_desc, order_nulls, limit_n, result_out);
        }
        QueryResult result;
        if (!execute_join(execution, select_list, table_clause, where_text,
                          order_field, order_desc, order_nulls, -1, &result) || !result.ok) {
            return true;
        }
        const std::size_t input_rows = result.rows.size();
        distinct_rows(result.rows);
        const std::size_t distinct_count = result.rows.size();
        if (limit_n >= 0 && result.rows.size() > static_cast<std::size_t>(limit_n)) {
            result.rows.resize(static_cast<std::size_t>(limit_n));
        }
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselDistinctReducedRowSToRowS, input_rows, distinct_count);
        if (result_out) {
            *result_out = std::move(result);
        } else {
            emit_query_result(execution, result);
        }
        if (limit_n >= 0 && distinct_count > static_cast<std::size_t>(limit_n)) {
            diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselLimitReachedMoreRowSAvailable,
                (distinct_count - static_cast<std::size_t>(limit_n)));
        }
        return true;
    }

    if (execution.is_relation(table_name)) {
        const QueryResult* relation = execution.relation(table_name);
        if (!relation) return true;
        return execute_relation_select(execution, *relation, single_table, select_list, where_text,
                                       select_distinct, order_field, order_desc, order_nulls, limit_n,
                                       result_out);
    }

    // --- resolve FROM against OPEN work areas (statement-scoped) -------------
    xbase::DbArea* area = execution.resolve(table_name);
    if (!area) {
        diagnostic(execution, DiagnosticCode::UnknownTable) << sql_message(MessageId::SqlselTableNotOpen, table_name);
        diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselOpenItFirstUseSqlselReadsOpen, table_name);
        return true;
    }

    // WM-6 (AIF-177, OW4 option A, step 4; closes F6). A single-table SELECT
    // holds a reader lease for the statement, as a JOIN does, so it can never
    // read a commit half applied: a writer that has started to commit refuses
    // the lease (40001), and a lease held refuses the writer's commit. A
    // transaction that is only staging (a write-intent lock) admits it. Held to
    // the end of the statement; nothing is printed when it is granted.
    MultiJoinReadTransaction read_lease({TableRef{table_name, single_table.alias, area}},
                                        execution.context.lock_owner);
    if (!read_lease.ready) {
        diagnostic(execution, read_lease.failure == xbase::locks::ReadLockFailure::Conflict
                                  ? DiagnosticCode::LockConflict
                                  : DiagnosticCode::AccessDenied)
            << sql_message(MessageId::SqlselReadRefused, read_lease.error);
        return true;
    }

    // --- build the projection spec ------------------------------------------
    // The statement resolver has already selected the table inside the current
    // workspace. Feed that exact handle to the house tuple builder. Repeating a
    // logical-name lookup here would throw the workspace decision away and
    // become ambiguous when another workspace has the same table name.
    int resolved_slot = 0;
    if (execution.cli) resolved_slot = execution.cli->slot_of_area(area);
    if (resolved_slot < 0) {
        diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselCouldNotDetermineTheResolvedTableS);
        return true;
    }
    const std::string area_label = "#" + std::to_string(resolved_slot);
    std::string spec;

    // COUNT(*) -- an aggregate, not a projection: one row, one column.
    std::string count_norm;
    for (const char c : select_list) {
        if (!std::isspace(static_cast<unsigned char>(c))) count_norm.push_back(c);
    }
    const bool count_star = (up(count_norm) == "COUNT(*)");
    if (count_star && !order_field.empty()) {
        diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselOrderByDoesNotApplyToCount);
        return true;
    }

    const bool star = (trim(select_list) == "*");
    if (count_star) {
        spec.clear();   // no projection needed
    } else if (star) {
        spec = area_label + ".*";
    } else {
        const std::vector<std::string> cols = split_csv(select_list);
        if (cols.empty()) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselTheSelectListIsEmpty2);
            return true;
        }
        for (const auto& c : cols) {
            if (!is_bare_column(c)) {
                diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselIsNotABareColumnName, c);
                diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselV1ProjectsBareColumnsOnlyExpressionProjection);
                diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselIsNotYetSupportedItWouldReport);
                return true;
            }
            if (!spec.empty()) spec.push_back(',');
            const std::size_t dot = c.find('.');
            if (dot == std::string::npos) {
                spec += area_label + "." + c;
            } else {
                const std::string qualifier = c.substr(0, dot);
                if (!qualifier_matches(single_table, qualifier)) {
                    diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselSelectQualifierDoesNotNameTableAlias, qualifier, single_table.alias);
                    return true;
                }
                spec += area_label + "." + c.substr(dot + 1);
            }
        }
    }

    QueryResult result;
    if (count_star) {
        dottalk::TupleColumn count_column;
        count_column.name = "COUNT(*)";
        count_column.field = "COUNT(*)";
        count_column.ftype = 'N';
        result.columns.push_back(count_column);
    } else if (star) {
        int star_field1 = 0;
        for (const auto& fd : area->fields()) {
            ++star_field1;
            result.columns.push_back({fd.name, -1, fd.name, fd.type,
                                      static_cast<int>(fd.length), static_cast<int>(fd.decimals),
                                      area->fieldIsNullable(star_field1)});
            result.columns.mut().back().source = dottalk::intern_column_source(area->filename(), fd.name);   // U5b
        }
    } else {
        for (const auto& token : split_csv(select_list)) {
            const std::size_t dot = token.find('.');
            const std::string field = dot == std::string::npos ? token : token.substr(dot + 1);
            const auto index = field_index_ci(*area, field);
            if (!index) {
                diagnostic(execution, DiagnosticCode::UnknownColumn) << sql_message(MessageId::SqlselColumnWasNotFoundIn, token, table_name);
                return true;
            }
            const auto& fd = area->fields()[*index];
            result.columns.push_back({fd.name, -1, fd.name, fd.type,
                                      static_cast<int>(fd.length), static_cast<int>(fd.decimals),
                                      area->fieldIsNullable(static_cast<int>(*index) + 1)});
            result.columns.mut().back().source = dottalk::intern_column_source(area->filename(), fd.name);   // U5b
        }
    }

    // --- compile the predicate ONCE (not per row) ----------------------------
    std::unique_ptr<dottalk::expr::Expr> pred;
    const bool subquery_where = find_subquery_paren(where_text) != std::string::npos;
    SubqueryRuntime subquery_runtime;
    if (!where_text.empty() && !subquery_where) {
        auto compiled = dottalk::expr::compile_where(where_text);
        if (!compiled) {
            diagnostic(execution, DiagnosticCode::Syntax) << sql_message(MessageId::SqlselCouldNotCompileTheWherePredicate, where_text, compiled.error);
            return true;
        }
        pred = std::move(compiled.program);
        // Unknown-name fix B: the predicate row's layout is this table's
        // fields under `alias.field` (the prototype below); refuse an unknown
        // name before any row is read, so an empty table refuses too.
        {
            std::vector<dottalk::TupleColumn> layout;
            for (const auto& fd : area->fields()) {
                dottalk::TupleColumn column;
                column.name = single_table.alias + "." + fd.name;
                column.field = fd.name;
                column.ftype = fd.type;
                column.area_slot = -1;
                layout.push_back(std::move(column));
            }
            if (const auto unknown = unknown_name_in_layout(pred.get(), layout)) {
                diagnostic(execution, DiagnosticCode::UnknownColumn) << sql_message(MessageId::SqlselColumnWasNotFoundIn, *unknown, table_name);
                return true;
            }
        }
    }
    // PERF-1a: one view context for the whole scan; the predicate row's
    // layout (alias-prefixed columns of one table) is constant per statement.
    dottalk::exprglue::TupleViewContext scan_view_ctx;

    // --- scan, projecting each surviving row ---------------------------------
    // Cursor neutrality (R16b): remember where every cursor was and put it back.
    const auto keep_current_area = execution.cli ? execution.cli->keep_current_area() : nullptr;
    const int64_t saved_recno = static_cast<int64_t>(area->recno64());

    dottalk::TupleBuildOptions opts;
    opts.refresh_relations = false;   // a statement must not touch relation state
    opts.strict_fields     = true;    // missing field reports; never a silent blank
    opts.want_header       = false;
    opts.overlay_table_buffer = false; // SELECT projects the same committed truth WHERE scans
    opts.blob_bytes        = execution.cli != nullptr;   // DQ-0084 B2b: BLOB cells are bytes

    // Two passes. PASS 1 collects every matching recno (plus its sort key when
    // ORDER BY is present); PASS 2 projects. Collecting first is what makes
    // ORDER BY correct: LIMIT must cut the SORTED set, not the scan order.
    // key_null: the ORDER BY field's STORED null bit for this row (AIF-169 P3a).
    struct MatchRow { int64_t recno; std::string key; bool key_null = false; };
    std::vector<MatchRow> matches;
    // Matches past LIMIT that the serial walk counted and did not keep: without
    // ORDER BY or DISTINCT they are only a number in the closing line, and a
    // list of them outgrows memory on a table of two billion rows.
    std::size_t matches_past_limit = 0;
    // The index ride's report (set only by the file-scan branch below).
    bool ride_on = false;
    bool ride_stopped_early = false;
    std::size_t ride_rows_read = 0;
    std::string ride_tag;
    bool ride_switched = false;                 // I2: the ride switched to a non-active tag
    std::string ride_saved_tag;
    xindex::IndexManager* ride_im = nullptr;
    bool ride_switched_report = false;
    // Typed ORDER BY (2026-12-10): the key compares by the field's declared
    // type; an unknown field leaves Text (the R16d check reports it).
    const auto plain_order_compare = [&]() {
        try {
            const std::string want = up(order_field);
            for (const auto& fd : area->fields()) {
                if (up(fd.name) == want) return order_compare_for_type(fd.type);
            }
        } catch (...) {}
        return OrderCompare::Text;
    };
    long long matched_total = 0;
    std::string scan_error;

    // COLUMNAR demo round (2026-12-20 PT): a lone COUNT(*) is answered from a
    // usable column copy the way the aggregate path answers COUNT(*), SUM(x)
    // (try_xcol_aggregate, same rules: blocks the WHERE rules out are passed
    // over, the rest decided from the copy's values, changed blocks and new
    // rows read from the table). The count is the row path's by construction;
    // anything the copy does not decide takes the scan below unchanged, and
    // its own XCOL line reports why.
    bool xcount_used = false;
#ifndef SQLSEL_CORE_ONLY
    if (count_star && !subquery_where && !select_distinct && execution.cli && cli::xcol::skip_enabled()) {
        AggregateItem count_item;
        count_item.kind = AggregateKind::CountStar;
        count_item.label = "COUNT(*)";
        XcolAggregate xcount;
        QueryResult xcount_source;
        std::string xcount_why;
        xcount_used = try_xcol_aggregate(execution, table_clause, where_text, {count_item},
                                         xcount, xcount_source, xcount_why);
        if (xcount_used) {
            matched_total = static_cast<long long>(xcount.rows);
            if (cli::xcol::report_line(true)) {
                diagnostic(execution, DiagnosticCode::Information)
                    << "XCOL: SQLSEL COUNT(*) " << xcol_aggregate_used_text(xcount) << "\n";
            }
        }
    }
#endif

    // WM-5 (AIF-177, D3; owner ruling 2026-12-05, option 1: the CLI too).
    // A SELECT inside a SQL transaction sees that transaction's own staged
    // rows. The scan below reads the file record by record and re-reads each
    // match to project it, which cannot show a staged insert (it has no
    // record yet) and would show a staged update's old value. So a table this
    // transaction has written is read once, whole, with its staged rows
    // folded in (materialize_join_source), and the same WHERE, ORDER BY,
    // LIMIT, DISTINCT and COUNT(*) run over those rows. Everything after the
    // two branches -- the result, the LIMIT and ORDER BY lines -- is shared.
    // A table with nothing staged, which is every SELECT outside a
    // transaction, takes the file scan exactly as before.
    if (xcount_used) {
        // answered from the column copy above
    } else if (table_has_staged_changes(area)) {
        TableRef visible = single_table;
        visible.area = area;
        const auto visible_columns = join_source_columns(visible);
        std::vector<dottalk::TupleRow> visible_rows;
        {
            const auto focus = execution.cli ? execution.cli->focus_area(*area) : nullptr;
            WhereSeek seek;
            (void)materialize_where_source(execution, visible, visible_columns,
                                           subquery_where ? nullptr : pred.get(),
                                           visible_rows, scan_error, seek);
            report_where_seek(execution, seek);
        }
        const auto field_slot = [&](const std::string& name) -> long long {
            const std::string want = up(name);
            std::size_t i = 0;
            for (const auto& fd : area->fields()) {
                if (up(fd.name) == want) return static_cast<long long>(i);
                ++i;
            }
            return -1;
        };
        long long order_slot = -1;
        if (!count_star && !order_field.empty()) {
            order_slot = field_slot(order_field);
            if (order_slot < 0) {
                scan_error = sql_message(MessageId::SqlselOrderByFieldIsNotIn, order_field, table_name);
            }
        }
        for (std::size_t i = 0; scan_error.empty() && i < visible_rows.size(); ++i) {
            const dottalk::TupleRow& row = visible_rows[i];
            bool keep = true;
            if (subquery_where) {
                PredicateState verdict = PredicateState::Error;
                std::string predicate_error;
                if (!evaluate_sql_predicate(execution, where_text, row, subquery_runtime,
                                            verdict, predicate_error)) {
                    scan_error = sql_message(MessageId::SqlselSubqueryPredicateFailed3, predicate_error);
                    break;
                }
                keep = verdict == PredicateState::True;
            } else if (pred) {
                const auto verdict = evaluate_tuple_predicate(pred.get(), row, scan_view_ctx);
                if (verdict.state == PredicateState::Error) {
                    scan_error = sql_message(MessageId::SqlselPredicateEvaluationFailed2, verdict.error);
                    break;
                }
                keep = verdict.state == PredicateState::True;
            }
            if (!keep) continue;
            ++matched_total;
            if (count_star) continue;
            MatchRow m;
            m.recno = static_cast<int64_t>(i);   // an index into visible_rows here
            if (order_slot >= 0) {
                const auto slot = static_cast<std::size_t>(order_slot);
                m.key = trim(row.values[slot]);
                m.key_null = row.cell_kind(slot) == dottalk::TupleCellKind::Null;
            }
            matches.push_back(std::move(m));
        }
        if (scan_error.empty() && order_slot >= 0) {
            const auto kind_of = [](bool is_null) {
                return is_null ? dottalk::TupleCellKind::Null : dottalk::TupleCellKind::Present;
            };
            (void)kind_of;
            sort_single_key_rows(matches, plain_order_compare(), order_desc, order_nulls,
                                 select_distinct ? -1 : limit_n);
        }
        if (scan_error.empty() && !count_star) {
            std::vector<long long> slots;
            for (const auto& column : result.columns) slots.push_back(field_slot(column.field));
            const long long projection_limit = select_distinct ? -1 : limit_n;
            std::size_t shown = 0;
            for (const auto& m : matches) {
                if (projection_limit >= 0 && static_cast<long long>(shown) >= projection_limit) break;
                const dottalk::TupleRow& source = visible_rows[static_cast<std::size_t>(m.recno)];
                dottalk::TupleRow projected;
                projected.columns = result.columns;
                for (const long long slot : slots) {
                    if (slot < 0) {
                        projected.values.emplace_back();
                        projected.cell_kinds.push_back(dottalk::TupleCellKind::Present);
                        continue;
                    }
                    const auto s = static_cast<std::size_t>(slot);
                    projected.values.push_back(source.values[s]);
                    projected.cell_kinds.push_back(source.cell_kind(s));
                }
                projected.fragments = source.fragments;
                result.rows.push_back(std::move(projected));
                ++shown;
            }
        }
        try {
            if (saved_recno >= 1) {
                area->gotoRec64(static_cast<std::uint64_t>(saved_recno));
                area->readCurrent();
            }
        } catch (...) {}
    } else {
        const auto focus = execution.cli ? execution.cli->focus_area(*area) : nullptr;
        // PERF-1b (AIF-168): compile the predicate-row plan ONCE. The old
        // per-row build_tuple_from_spec call re-parsed the spec, re-resolved
        // the area, and resolved every field name three times per column on
        // every row; the alias rename loop then reconcatenated every column
        // name per row. The plan does all of that here, and the prototype
        // carries the alias-prefixed names.
        dottalk::TupleBuildPlan predicate_plan;
        if (pred || subquery_where) {
            predicate_plan = dottalk::compile_tuple_plan(area_label + ".*", opts, execution.cli ? nullptr : area);
            if (predicate_plan.ok) {
                for (auto& column : predicate_plan.prototype.columns.mut()) {
                    column.name = single_table.alias + "." + column.field;
                }
            } else {
                scan_error = sql_message(MessageId::SqlselPredicateRowBuildFailed, predicate_plan.error);
            }
        }

        // PERF-1c (AIF-168): thin the predicate row to the columns the AST
        // actually references. The prototype keeps the FULL column layout
        // (the CiIndex and unknown-field refusal semantics depend on it);
        // only the VALUE decode is skipped, via the same field1=0 mechanism
        // the threw-column edge already uses. Never applied under a subquery
        // predicate -- that path parses text per row and may read any column.
        if (pred && !subquery_where && scan_error.empty() && predicate_plan.ok) {
            std::vector<std::string> refs;
            if (collect_predicate_fields(pred.get(), refs)) {
                std::vector<char> needed(predicate_plan.items.size(), 0);
                for (const auto& rname : refs) {
                    const std::string R = up(rname);
                    for (std::size_t i = 0; i < predicate_plan.prototype.columns.size(); ++i) {
                        const auto& col = predicate_plan.prototype.columns[i];
                        if (up(col.name) == R || up(col.field) == R) needed[i] = 1;
                    }
                }
                for (std::size_t i = 0; i < predicate_plan.items.size(); ++i) {
                    if (!needed[i]) {
                        predicate_plan.items[i].field1 = 0;
                        predicate_plan.items[i].canonical.clear();
                    }
                }
            }
        }

        // ============================================================
        // PERF-2 (AIF-168): SET PARALLEL -- partitioned pass-1 scan.
        //
        // R21 law: workers NEVER share a DbArea. Each worker opens a PRIVATE
        // DbArea on the same file (own handle, own cursor, no index attach --
        // physical recno walk), compiles its OWN predicate program, owns its
        // own TupleViewContext, touches no workareas state, and prints
        // nothing. Partitions are contiguous recno ranges (dev-08: fixed-
        // width records make that exact arithmetic); merge is monoid --
        // counts add, match vectors concatenate in range order. ORDER BY
        // sorts the merged set exactly as the serial path does below.
        //
        // The pool serves only what it can serve HONESTLY. Declines (each
        // reported when PARALLEL is ON, silent when OFF): subquery
        // predicates (shared SubqueryRuntime), memo-bearing rows (memo
        // backend not audited for concurrent readers), tables too small to
        // partition, and any failure to open a private area -- every decline
        // falls back to the serial walk below, which is byte-identical to
        // yesterday's behavior. Writes never reach this code (DML has its
        // own executors).
        //
        // NOTE on row order: workers walk PHYSICAL recno ranges. The manual
        // disclaims result order without ORDER BY, and the serial loop's own
        // monotonic-recno guard (next <= prev breaks the walk) already binds
        // it to the same physical universe.
        // INDEX-DRIVEN WHERE (2026-12-11): decided before the parallel pass
        // and the index ride; when a tag gives the candidates, the serial
        // walk below visits only them (in record-number order) and neither
        // the parallel pass nor the ride runs.
        WhereSeek where_seek;
        bool seek_on = false;
        if (scan_error.empty() && pred && !subquery_where) {
            TableRef seek_table = single_table;
            seek_table.area = area;
            seek_on = plan_where_seek(execution, seek_table, pred.get(), where_seek);
            report_where_seek(execution, where_seek);   // off-seek: plan report reasons only (DQ-0212)
        }
        // COLUMNAR C2b-1 (2026-12-19 PT, rulings C2b-a..e): with a FRESH
        // column copy (.xcol) beside the table, the blocks whose min/max make
        // the WHERE false for EVERY row are passed over unread, in the serial
        // raw walk and in each SET PARALLEL worker's range. Every other row is
        // read and decided exactly as before, so the answer is the same by
        // construction; the leaves are bound by the same binder as FOR's
        // (bound_predicate.cpp), which follows compare_exprs. Not taken under
        // an index seek or ride, a subquery predicate, staged rows (the
        // branch above), or SET COLUMNAR OFF. CLI only (ruling C2b-e): the
        // ODBC driver's build (SQLSEL_CORE_ONLY) has no column copy reader.
        XcolSkip xcol;
        bool xcol_considered = false;
        if (scan_error.empty() && !seek_on && pred && !subquery_where) {
            xcol_considered = execution.cli != nullptr;
            xcol = xcol_skip_ranges(execution, *area, pred.get(), {single_table.alias, table_name});
        }
        const auto& xcol_skip = xcol.ranges;
        const std::uint32_t xcol_blocks = xcol.blocks;
        bool xcol_used = false;   // set by the walk that honours xcol_skip
        bool parallel_done = false;
        if (scan_error.empty() && !seek_on) {
            const int requested = execution.parallel_workers;
            if (requested >= 2) {
                const int64_t rec_count = static_cast<int64_t>(area->recCount64());
                std::string decline;
                bool memo_col = false;
                if (pred || subquery_where) {
                    for (const auto& column : predicate_plan.prototype.columns) {
                        if (column.ftype == 'M' || column.ftype == 'm') { memo_col = true; break; }
                    }
                }
                int workers = requested;
                if (rec_count < static_cast<int64_t>(workers) * 1000) {
                    workers = static_cast<int>(rec_count / 1000);
                }
                if (subquery_where) decline = sql_message(MessageId::SqlselSubqueryPredicateSharedSubqueryRuntime);
                else if (pred && memo_col) decline = sql_message(MessageId::SqlselMemoColumnInTheRowBackendNot);
                else if (workers < 2) decline = sql_message(MessageId::SqlselTableTooSmallToPartition2000Rows);

                std::string area_path;
                if (decline.empty()) {
                    // filename() is the absolute DBF path; name() is the
                    // LOGICAL table name and does not open (first diff run
                    // proved it -- every leg declined here).
                    try { area_path = area->filename(); } catch (...) { area_path.clear(); }
                    if (area_path.empty()) decline = sql_message(MessageId::SqlselSourcePathUnavailableForPrivateOpens);
                }
                if (decline.empty()) {
                    // Pre-flight the private open HERE so a failure is an
                    // honest decline to serial, not a failed statement --
                    // and carry the reason so the transcript diagnoses it.
                    try {
                        xbase::DbArea probe;
                        probe.open(area_path);
                        probe.close();
                    } catch (const std::exception& ex) {
                        decline = std::string(sql_message(MessageId::SqlselPrivateOpenFailedFor)) + area_path + "': " + ex.what();
                    } catch (...) {
                        decline = std::string(sql_message(MessageId::SqlselPrivateOpenFailedFor)) + area_path + "'";
                    }
                }

                std::vector<std::unique_ptr<dottalk::expr::Expr>> worker_programs;
                if (decline.empty() && pred) {
                    for (int w = 0; w < workers; ++w) {
                        auto compiled = dottalk::expr::compile_where(where_text);
                        if (!compiled) { decline = sql_message(MessageId::SqlselPerWorkerPredicateCompileFailed); break; }
                        worker_programs.push_back(std::move(compiled.program));
                    }
                }
                // PERF-1c: workers navigate RAW and decode from the buffer,
                // so the ORDER BY key needs its 1-based index up front (the
                // by-name getter reads the stale _fd under raw loads). An
                // unresolvable field leaves 0 -> keys stay empty, and the
                // post-scan R16d check reports the unknown field exactly as
                // the serial path does.
                int order_field1 = 0;
                if (decline.empty() && !order_field.empty()) {
                    try {
                        const int idx0 = xfg::resolve_field_index_std(*area, order_field);
                        if (idx0 >= 0) order_field1 = idx0 + 1;
                    } catch (...) { order_field1 = 0; }
                }

                if (!decline.empty()) {
                    diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselParallelDeclinedScanningSerial, decline);
                } else {
                    struct WorkerOut {
                        long long count = 0;
                        std::vector<MatchRow> found;
                        std::string error;
                    };
                    std::vector<WorkerOut> outs(static_cast<std::size_t>(workers));
                    std::vector<std::thread> pool;
                    pool.reserve(static_cast<std::size_t>(workers));

                    const int64_t base = rec_count / workers;
                    const int64_t rem  = rec_count % workers;

                    for (int w = 0; w < workers; ++w) {
                        const int64_t lo = 1 + w * base + std::min<int64_t>(w, rem);
                        const int64_t hi = lo + base - 1 + (w < rem ? 1 : 0);
                        dottalk::expr::Expr* program =
                            pred ? worker_programs[static_cast<std::size_t>(w)].get() : nullptr;
                        WorkerOut* out = &outs[static_cast<std::size_t>(w)];
                        const bool want_keys = !count_star && !order_field.empty();
                        const bool want_rows = !count_star;
                        pool.emplace_back([lo, hi, program, out, want_keys, want_rows,
                                           order_field1, &area_path, &predicate_plan, &xcol_skip]() {
                            try {
                                xbase::DbArea priv;
                                priv.open(area_path);
                                dottalk::exprglue::TupleViewContext view_ctx;
                                // PERF-4: one row per worker, refilled in
                                // place -- the per-row prototype copy and
                                // vector churn were the heap-lock contention
                                // that survived PERF-3 (the 8-worker cap).
                                dottalk::TupleBuildResult row_holder;
                                bool row_built = false;
                                std::size_t skip_at = 0;   // C2b-1: next skip range at or after r
                                for (int64_t r = lo; r <= hi; ++r) {
                                    // C2b-1: a block the zone map proved false is not read.
                                    while (skip_at < xcol_skip.size() &&
                                           xcol_skip[skip_at].second <= static_cast<std::uint64_t>(r)) ++skip_at;
                                    if (skip_at < xcol_skip.size() &&
                                        xcol_skip[skip_at].first <= static_cast<std::uint64_t>(r)) {
                                        r = static_cast<int64_t>(xcol_skip[skip_at].second) - 1;
                                        continue;
                                    }
                                    // PERF-1c: RAW navigation -- no eager
                                    // all-fields decode; the plan builder
                                    // decodes only what the row needs.
                                    if (sqlsel::interrupt::should_stop()) break;   // DQ-0051 check point (sticky; main thread reports)
                                    if (!priv.gotoRec64Raw(static_cast<std::uint64_t>(r))) break;
                                    bool keep = true;
                                    try {
                                        if (priv.isDeleted()) keep = false;
                                    } catch (...) { break; }
                                    if (keep && program) {
                                        if (!row_built) {
                                            row_holder =
                                                dottalk::build_tuple_for_area(predicate_plan, priv);
                                            if (!row_holder.ok) {
                                                out->error = sql_message(MessageId::SqlselPredicateRowBuildFailed, row_holder.error);
                                                return;
                                            }
                                            row_built = true;
                                        } else {
                                            dottalk::refill_tuple_for_area(predicate_plan, priv, row_holder.row);
                                        }
                                        const PredicateVerdict verdict =
                                            evaluate_tuple_predicate(program, row_holder.row, view_ctx);
                                        if (verdict.state == PredicateState::Error) {
                                            out->error = sql_message(MessageId::SqlselPredicateEvaluationFailed2, verdict.error);
                                            return;
                                        }
                                        keep = verdict.state == PredicateState::True;
                                    }
                                    if (keep) {
                                        ++out->count;
                                        if (want_rows) {
                                            MatchRow m;
                                            m.recno = r;
                                            if (want_keys && order_field1 > 0) {
                                                try { m.key = trim(priv.decodeFieldFromBuffer(order_field1)); }
                                                catch (...) { m.key.clear(); }
                                                m.key_null = priv.fieldIsNullable(order_field1) &&
                                                             priv.fieldIsNullFromBuffer(order_field1);
                                            }
                                            out->found.push_back(std::move(m));
                                        }
                                    }
                                }
                                priv.close();
                            } catch (const std::exception& ex) {
                                out->error = std::string(sql_message(MessageId::SqlselParallelWorkerFailed)) + ex.what();
                            } catch (...) {
                                out->error = sql_message(MessageId::SqlselParallelWorkerFailedUnknownError);
                            }
                        });
                    }
                    for (auto& t : pool) t.join();

                    for (int w = 0; w < workers && scan_error.empty(); ++w) {
                        const auto& o = outs[static_cast<std::size_t>(w)];
                        if (!o.error.empty()) { scan_error = o.error; break; }
                    }
                    if (scan_error.empty()) {
                        for (auto& o : outs) {
                            matched_total += o.count;
                            if (!count_star) {
                                matches.insert(matches.end(),
                                               std::make_move_iterator(o.found.begin()),
                                               std::make_move_iterator(o.found.end()));
                            }
                        }
                        xcol_used = xcol_blocks > 0;
                        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselSingleTableScanAccessPathParallelWorkers, workers, rec_count);
                    }
                    parallel_done = true;   // ran (or failed with a reported error)
                }
            }
        }

        // SINGLE-TABLE ROUND (2026-12-10), step 2: the serial walk reads RAW,
        // a block of records per disk read, instead of top()/skip(1) (one seek
        // and one full all-field decode per record). Everything the loop reads
        // comes from the record buffer: the predicate row (refill decodes
        // field1 > 0 items from the buffer; thinned items read nothing), the
        // deleted flag, the ORDER BY key and its null bit. Not taken -- the
        // walk stays exactly as before -- under a subquery predicate (it runs
        // other statements per row) or when a predicate item would be read by
        // name from the decoded fields instead of the buffer.
        bool raw_walk = !subquery_where;
        for (const auto& item : predicate_plan.items) {
            if (item.field1 <= 0 && !item.canonical.empty()) raw_walk = false;
        }
        // INDEX RIDE (2026-12-10 multi-key ORDER BY round, step 4; owner note:
        // "each of our index tags can be asc or desc individually and flipped
        // at will"). ORDER BY <field> [ASC|DESC] LIMIT n over one table reads
        // rows in the ACTIVE tag's order and stops at n matches, instead of
        // reading every row and sorting. Taken only when every condition holds,
        // else the materialized sort runs exactly as before:
        //   - the CLI engine (the ODBC context decodes keys its own way);
        //   - LIMIT given, no DISTINCT, no COUNT(*), no subquery predicate,
        //     no staged rows (this is the file-scan branch), no parallel pass;
        //   - the area's active order is a CDX/LMDB tag ON the ORDER BY field
        //     (SET ORDER TO TAG <field>; the ride never switches tags) and the
        //     backend maintains itself on every write;
        //   - the field is N, F, I, B, Y or D. Not C: a C tag's keys are
        //     upper-cased (xindex/lmdb_key.hpp), so its order is not SQL's
        //     case-sensitive order. Not L;
        //   - NULL placement is the default (NULL lowest): a tag over a
        //     nullable field files NULL keys first (xindex/null_key.hpp).
        // The tag's own ASCEND/DESCEND state does not matter: the ride walks
        // forward for ASC and backward for DESC.
        std::unique_ptr<xindex::Cursor> ride;
#if DOTTALK_HAS_XINDEX
        // Index mode NONE links no xindex: the ride stays empty and the
        // materialized sort runs (the core presets failed to LINK on these
        // calls until this guard, 2026-12-12; same shape as the join guard).
        if (!seek_on && !parallel_done && scan_error.empty() && execution.cli && !count_star &&
            !select_distinct && limit_n >= 0 && !order_field.empty() && !subquery_where) {
            try {
                const int field1 = xfg::resolve_field_index_std(*area, order_field) + 1;
                char type = ' ';
                if (field1 > 0) type = static_cast<char>(std::toupper(static_cast<unsigned char>(
                    area->fields()[static_cast<std::size_t>(field1 - 1)].type)));
                const bool ride_type = type == 'N' || type == 'F' || type == 'I' ||
                                       type == 'B' || type == 'Y' || type == 'D';
                const bool default_nulls = order_nulls == NullsOrder::Default ||
                    nulls_sort_first(order_desc, order_nulls) == nulls_sort_first(order_desc, NullsOrder::Default);
                xindex::IndexManager* im = xindex::manager_if_attached(*area);
                if (ride_type && default_nulls && im && im->isCdx() && im->maintainsIncrementally() &&
                    im->activeTagMatchesField(field1)) {
                    ride = im->scan(xindex::Key{}, xindex::Key{});
                    if (ride) { ride_on = true; ride_tag = im->activeTag(); }
                }
#ifndef SQLSEL_CORE_ONLY
                // I2 (columnar step 3, owner "Accept all, start I1" 2026-12-19
                // PT): when the active order is not on the field, ride a tag
                // NAMED after the field (as the WHERE seek finds its tags),
                // trusted as the seek trusts it: SET INDEXTXN ON (the file-scan
                // branch already means no staged rows). The tag is switched for
                // the walk only; ride_tag_guard puts the old state back.
                else if (ride_type && default_nulls && im && im->isCdx() && im->maintainsIncrementally() &&
                         index_ride_any_enabled() && cli::Settings::indexTxnOn()) {
                    const std::string want = up(area->fields()[static_cast<std::size_t>(field1 - 1)].name);
                    std::string tag;
                    for (const auto& t : im->listTags()) if (up(trim(t)) == want) { tag = up(trim(t)); break; }
                    if (!tag.empty()) {
                        ride_saved_tag = im->activeTag();
                        ride_im = im;
                        ride_switched = true;
                        if (im->setTag(tag) && im->activeTagMatchesField(field1)) {
                            ride = im->scan(xindex::Key{}, xindex::Key{});
                            if (ride) { ride_on = true; ride_tag = tag; ride_switched_report = true; }
                        }
                    }
                }
#endif
            } catch (...) { ride.reset(); ride_on = false; }
        }
#endif
#if !defined(SQLSEL_CORE_ONLY) && DOTTALK_HAS_XINDEX
        // Restores the tag a switched ride took, also when the walk below is
        // never entered; the cursor goes first (it belongs to that backend).
        struct RideTagGuard {
            std::unique_ptr<xindex::Cursor>& cursor;
            xbase::DbArea& area;
            xindex::IndexManager*& im;
            const std::string& saved;
            bool& switched;
            void release() {
                if (!switched || !im) return;
                cursor.reset();
                restore_index_tag(area, *im, saved);
                switched = false;
            }
            ~RideTagGuard() { release(); }
        } ride_tag_guard{ride, *area, ride_im, ride_saved_tag, ride_switched};
#endif
        std::optional<RawBlockCursor> raw_cursor;
        bool ok = false;
        if (ride_on) {
            ok = area->recCount64() > 0;
        } else if (seek_on) {
            ok = scan_error.empty() && area->recCount64() > 0;
        } else if (!parallel_done && scan_error.empty()) {
            if (raw_walk) {
                raw_cursor.emplace(*area);
                // C2b-1: the walk starts past any leading skipped blocks.
                std::uint64_t first = 1;
                xcol_used = xcol_blocks > 0;
                for (const auto& r : xcol_skip) if (r.first <= first && first < r.second) first = r.second;
                ok = area->recCount64() > 0 && first <= static_cast<std::uint64_t>(area->recCount64()) &&
                     raw_cursor->sequential(first);
            } else {
                try { ok = area->top(); } catch (...) { ok = false; }
            }
        }
        if (ok) {
            const int64_t rec_count = static_cast<int64_t>(area->recCount64());
            // PERF-4: one predicate row for the whole serial scan, refilled
            // in place per row (see tuple_builder.hpp for the contract).
            dottalk::TupleBuildResult serial_row_holder;
            bool serial_row_built = false;
            // The per-row work of the serial walk, shared by the index ride
            // below (2026-12-10 round, step 4). false = stop (scan_error set,
            // or the deleted flag could not be read).
            const auto visit_current = [&](int64_t cur) -> bool {
                if (sqlsel::interrupt::should_stop()) return false;   // DQ-0051 check point
                bool keep = true;
                try {
                    // PERF-1c: the explicit readCurrent here was REDUNDANT --
                    // top()/skip() call readCurrent internally, so every row
                    // paid TWO full all-field decodes. The buffer and deleted
                    // flag are already fresh from the navigation.
                    if (area->isDeleted()) keep = false;
                } catch (...) { return false; }

                if (keep && (pred || subquery_where)) {
                    if (!serial_row_built) {
                        serial_row_holder = execution_build(execution, predicate_plan, *area);
                        if (!serial_row_holder.ok) {
                            scan_error = sql_message(MessageId::SqlselPredicateRowBuildFailed, serial_row_holder.error);
                            return false;
                        }
                        serial_row_built = true;
                    } else {
                        if (execution.cli) execution.cli->refill_tuple(predicate_plan, serial_row_holder.row);
                        else
                        dottalk::refill_tuple_for_area(predicate_plan, *area, serial_row_holder.row);
                        execution_decode(execution,predicate_plan,*area,serial_row_holder.row);
                    }
                    const dottalk::TupleRow& predicate_row = serial_row_holder.row;
                    if (subquery_where) {
                        PredicateState verdict = PredicateState::Error;
                        std::string predicate_error;
                        if (!evaluate_sql_predicate(execution, where_text, predicate_row,
                                                    subquery_runtime, verdict,
                                                    predicate_error)) {
                            scan_error = sql_message(MessageId::SqlselSubqueryPredicateFailed3, predicate_error);
                            return false;
                        }
                        keep = verdict == PredicateState::True;
                    } else {
                        const auto verdict = evaluate_tuple_predicate(pred.get(), predicate_row, scan_view_ctx);
                        if (verdict.state == PredicateState::Error) {
                            scan_error = sql_message(MessageId::SqlselPredicateEvaluationFailed2, verdict.error);
                            return false;
                        }
                        keep = verdict.state == PredicateState::True;
                    }
                }

                if (keep) {
                    ++matched_total;
                    if (!count_star && !ride_on && order_field.empty() && !select_distinct && limit_n >= 0 &&
                        matches.size() >= static_cast<std::size_t>(limit_n)) {
                        ++matches_past_limit;
                    } else if (!count_star) {
                        MatchRow m;
                        m.recno = cur;
                        if (!order_field.empty()) {
                            try {
                                // From the record buffer (the raw walk leaves the
                                // decoded fields stale); the same value
                                // getFieldAsString gave: rtrim of the field the
                                // same name lookup finds, empty when none.
                                const int key_idx0 = xfg::resolve_field_index_std(*area, order_field);
                                m.key = key_idx0 < 0 ? std::string()
                                                     : xfg::rtrim_copy(area->decodeFieldFromBuffer(key_idx0 + 1));
                                if (execution.cli && key_idx0 >= 0 && stored_in_memo_file(*area, key_idx0 + 1))
                                    m.key = stored_cell_value(execution, *area, key_idx0 + 1, m.key);   // DQ-0466
                                if(!execution.cli && execution.context.decode_field) {
                                    const int f1=xfg::resolve_field_index_std(*area,order_field)+1;
                                    if(!area->fieldIsNullFromBuffer(f1))
                                        m.key=execution.context.decode_field(*area,f1,m.key);
                                }
                                m.key=trim(m.key);
                            } catch (...) { if(!execution.cli) throw; m.key.clear(); }
                            try {
                                const int f1 = xfg::resolve_field_index_std(*area, order_field) + 1;
                                m.key_null = f1 > 0 && area->fieldIsNullable(f1) &&
                                             area->fieldIsNullFromBuffer(f1);
                            } catch (...) { m.key_null = false; }
                        }
                        matches.push_back(std::move(m));
                    }
                }

                return true;
            };
            if (ride_on) {
                // INDEX RIDE: read rows in the active tag's order and stop once
                // LIMIT rows matched, finishing the run of equal keys at the
                // cut. Ties come from the tag in record-number order; under
                // DESC the walk is backward, so each run is reversed to keep
                // ties in record order -- the materialized stable sort's order.
                xindex::Key key, run_key;
                xindex::RecNo rec = 0;
                bool have = false;
                try { have = order_desc ? ride->last(key, rec) : ride->first(key, rec); }
                catch (...) { have = false; }
                std::size_t run_start = matches.size();
                bool first_entry = true;
                bool stopped = false;
                while (have) {
                    if (!first_entry && key != run_key) {
                        if (order_desc) std::reverse(matches.begin() + static_cast<std::ptrdiff_t>(run_start), matches.end());
                        if (matches.size() >= static_cast<std::size_t>(limit_n)) { stopped = true; break; }
                        run_start = matches.size();
                    }
                    first_entry = false;
                    run_key = key;
                    if (rec >= 1 && static_cast<int64_t>(rec) <= rec_count) {
                        bool positioned = false;
                        try {
                            positioned = raw_walk ? area->gotoRec64Raw(rec) : area->gotoRec64(rec);
                        } catch (...) { positioned = false; }
                        if (positioned) {
                            ++ride_rows_read;
                            if (!visit_current(static_cast<int64_t>(rec))) break;
                        }
                    }
                    try { have = order_desc ? ride->prev(key, rec) : ride->next(key, rec); }
                    catch (...) { have = false; }
                }
                if (!stopped && order_desc && scan_error.empty()) {
                    std::reverse(matches.begin() + static_cast<std::ptrdiff_t>(run_start), matches.end());
                }
                ride_stopped_early = stopped;
#if !defined(SQLSEL_CORE_ONLY) && DOTTALK_HAS_XINDEX
                ride_tag_guard.release();
#endif
                ok = false;   // the sequential walk below is not run
            }
            if (seek_on && ok) {
                // INDEX-DRIVEN WHERE: the tag's candidates, ascending record
                // number -- the order the sequential walk would meet them.
                for (const std::uint64_t rec : where_seek.recnos) {
                    if (rec < 1 || static_cast<int64_t>(rec) > rec_count) continue;
                    bool positioned = false;
                    try {
                        positioned = raw_walk ? area->gotoRec64Raw(rec) : area->gotoRec64(rec);
                    } catch (...) { positioned = false; }
                    if (positioned && !visit_current(static_cast<int64_t>(rec))) break;
                }
                ok = false;   // the sequential walk below is not run
            }
            std::size_t xcol_next = 0;   // C2b-1: next skip range at or after the walk
            for (;ok;) {
                const int64_t cur = static_cast<int64_t>(area->recno64());
                if (cur <= 0 || cur > rec_count) break;
                if (!visit_current(cur)) break;

                const int64_t prev = static_cast<int64_t>(area->recno64());
                bool moved = false;
                if (raw_cursor) {
                    std::uint64_t target = static_cast<std::uint64_t>(prev + 1);
                    // C2b-1: jump over a block the zone map proved false.
                    while (xcol_next < xcol_skip.size() && xcol_skip[xcol_next].second <= target) ++xcol_next;
                    if (xcol_next < xcol_skip.size() && xcol_skip[xcol_next].first <= target)
                        target = xcol_skip[xcol_next].second;
                    moved = static_cast<int64_t>(target) <= rec_count &&
                            raw_cursor->sequential(target);
                } else {
                    try { moved = area->skip(1); } catch (...) { moved = false; }
                }
                if (!moved) break;
                const int64_t next = static_cast<int64_t>(area->recno64());
                if (next <= prev || next > rec_count) break;
            }
        }

#ifndef SQLSEL_CORE_ONLY
        if (xcol_considered)
            report_xcol_skip(execution, table_name, xcol, xcol_used,
                             ride_on ? sql_message(MessageId::SqlselIndexRide) : sql_message(MessageId::SqlselRowAtATimeScan));
#endif
        if (scan_error.empty() && !count_star && !order_field.empty()) {
            // Field existence check: an unknown ORDER BY field must report, not
            // silently sort every row on an empty key (R16d).
            bool have_field = false;
            try {
                const std::string want = up(order_field);
                for (const auto& fd : area->fields()) {
                    if (up(fd.name) == want) { have_field = true; break; }
                }
            } catch (...) {}
            if (!have_field) {
                scan_error = sql_message(MessageId::SqlselOrderByFieldIsNotIn, order_field, table_name);
            } else if (!ride_on) {
                sort_single_key_rows(matches, plain_order_compare(), order_desc, order_nulls,
                                     select_distinct ? -1 : limit_n);
            }
        }

        // PASS 2: materialize typed TupleRows. DISTINCT is applied after
        // projection and before LIMIT, so it requests the complete match set.
        if (scan_error.empty() && !count_star) {
            // PERF-1b (AIF-168): same plan treatment for the projection pass.
            // Compiled at the exact execution point the per-row calls used, so
            // bare-field specs resolve against the same current area they
            // always did.
            const dottalk::TupleBuildPlan projection_plan =
                dottalk::compile_tuple_plan(spec, opts, execution.cli ? nullptr : area);
            if (!projection_plan.ok) {
                scan_error = sql_message(MessageId::SqlselProjectionFailed, projection_plan.error);
            }
            std::size_t shown = 0;
            const long long projection_limit = select_distinct ? -1 : limit_n;
            // SINGLE-TABLE ROUND (2026-12-10), step 2: unsorted matches are in
            // ascending recno order; when they are dense (at least one record
            // in eight) they are read a block at a time. Sparse or sorted
            // matches keep one raw read each, as before.
            std::optional<RawBlockCursor> projection_cursor;
            if (order_field.empty() &&
                (matches.size() + matches_past_limit) * 8 >= static_cast<std::size_t>(area->recCount64())) {
                projection_cursor.emplace(*area);
            }
            for (const auto& m : matches) {
                if (!scan_error.empty()) break;
                if (projection_limit >= 0 && static_cast<long long>(shown) >= projection_limit) break;
                try {
                    // PERF-1c: raw positioning -- the plan builder decodes
                    // only the selected columns from the buffer, so the
                    // eager all-fields decode (twice, before this slice) is
                    // gone from the projection loop entirely.
                    if (projection_cursor) {
                        if (!projection_cursor->sequential(static_cast<std::uint64_t>(m.recno))) break;
                    } else if (!area->gotoRec64Raw(static_cast<std::uint64_t>(m.recno))) break;
                } catch (...) { break; }

                dottalk::TupleBuildResult r = execution_build(execution, projection_plan, *area);
                if (!r.ok) { scan_error = sql_message(MessageId::SqlselProjectionFailed, r.error); break; }
                dottalk::TupleRow projected = std::move(r.row);   // step 3: no per-row copy
                projected.columns = result.columns;
                if (projected.cell_kinds.empty()) {
                    projected.cell_kinds.assign(projected.values.size(),
                                                dottalk::TupleCellKind::Present);
                }
                result.rows.push_back(std::move(projected));
                ++shown;
            }
        }

        // Restore this area's record pointer. gotoRec64 is the authoritative
        // RECNO64 positioning call; the 32-bit gotoRec() adapter must not be
        // used by new x64 code.
        try {
            if (saved_recno >= 1) {
                area->gotoRec64(static_cast<std::uint64_t>(saved_recno));
                area->readCurrent();
            }
        } catch (...) {}
    }

    if (!scan_error.empty()) {
        diagnostic(execution, DiagnosticCode::Evaluation) << "SQLSEL: " << scan_error << "\n";
        return true;
    }

    if (subquery_where) {
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselSubqueryEvaluationCountCorrelatedUncorrelated,
                subquery_runtime.correlated_evaluations, subquery_runtime.uncorrelated_evaluations);
    }

    if (count_star) {
        dottalk::TupleRow count_row;
        count_row.columns = result.columns;
        count_row.values.push_back(std::to_string(matched_total));
        count_row.cell_kinds.push_back(dottalk::TupleCellKind::Present);
        result.rows.push_back(std::move(count_row));
    }

    std::size_t pre_limit_count = count_star ? result.rows.size() : matches.size() + matches_past_limit;
    if (select_distinct && !count_star) {
        const std::size_t input_rows = result.rows.size();
        distinct_rows(result.rows);
        pre_limit_count = result.rows.size();
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselDistinctReducedRowSToRowS, input_rows, pre_limit_count);
        if (limit_n >= 0 && result.rows.size() > static_cast<std::size_t>(limit_n)) {
            result.rows.resize(static_cast<std::size_t>(limit_n));
        }
    }
    result.ok = true;
    if (result_out) {
        *result_out = std::move(result);
    } else {
        emit_query_result(execution, result);
    }
    if (ride_on) {
        // The ride read only as far as the limit needed, so the rows past it
        // were never counted: say so instead of a count.
        if (ride_stopped_early) {
            diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselLimitReachedRowsPastTheLimitWere);
        }
        diagnostic(execution, DiagnosticCode::Information) << sql_message(
            MessageId::SqlselIndexRideOnTag, order_field, order_desc ? "DESC" : "ASC", ride_tag,
            ride_switched_report ? sql_message(MessageId::SqlselNotTheActiveOrder) : "",
            sql_message(order_desc ? MessageId::SqlselBackward : MessageId::SqlselForward), ride_rows_read, limit_n);
        return true;
    }
    if (!count_star && limit_n >= 0 && pre_limit_count > static_cast<std::size_t>(limit_n)) {
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselLimitReachedMoreRowSAvailable,
                (pre_limit_count - static_cast<std::size_t>(limit_n)));
    }
    if (!order_field.empty()) {
        // Report the access path. A plan choice is never silent: the
        // materialized sort runs unless the index ride above was taken.
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselOrderByMaterializedSortOverMatchingRow,
                order_field, (order_desc ? " DESC" : " ASC"), (order_nulls == NullsOrder::Default ? "" : nulls_order_label(order_desc, order_nulls)), matched_total);
    }
    return true;
}

enum class SetOperation { UnionDistinct, UnionAll, Intersect, Except };

const char* set_operation_name(SetOperation op) {
    switch (op) {
        case SetOperation::UnionDistinct: return "UNION";
        case SetOperation::UnionAll: return "UNION ALL";
        case SetOperation::Intersect: return "INTERSECT";
        case SetOperation::Except: return "EXCEPT";
    }
    return "SET";
}

bool split_set_expression(const std::string& text,
                          std::vector<std::string>& terms,
                          std::vector<SetOperation>& operations,
                          std::string& error) {
    std::size_t cursor = 0;
    for (;;) {
        const std::size_t union_pos = find_kw(text, "UNION", cursor);
        const std::size_t intersect_pos = find_kw(text, "INTERSECT", cursor);
        const std::size_t except_pos = find_kw(text, "EXCEPT", cursor);
        std::size_t pos = std::string::npos;
        SetOperation op = SetOperation::UnionDistinct;
        std::size_t width = 0;
        const auto consider = [&](std::size_t candidate, SetOperation candidate_op,
                                  std::size_t candidate_width) {
            if (candidate != std::string::npos &&
                (pos == std::string::npos || candidate < pos)) {
                pos = candidate;
                op = candidate_op;
                width = candidate_width;
            }
        };
        consider(union_pos, SetOperation::UnionDistinct, 5);
        consider(intersect_pos, SetOperation::Intersect, 9);
        consider(except_pos, SetOperation::Except, 6);
        if (pos == std::string::npos) {
            terms.push_back(trim(text.substr(cursor)));
            break;
        }
        terms.push_back(trim(text.substr(cursor, pos - cursor)));
        cursor = pos + width;
        while (cursor < text.size() &&
               std::isspace(static_cast<unsigned char>(text[cursor]))) ++cursor;
        if (op == SetOperation::UnionDistinct &&
            find_kw(text, "ALL", cursor) == cursor) {
            op = SetOperation::UnionAll;
            cursor += 3;
        } else if (find_kw(text, "ALL", cursor) == cursor) {
            error = std::string(set_operation_name(op)) +
                    sql_message(MessageId::SqlselAllIsNotPartOfTheSqlsel);
            return false;
        } else if (op == SetOperation::UnionDistinct &&
                   find_kw(text, "DISTINCT", cursor) == cursor) {
            cursor += 8;
        }
        operations.push_back(op);
    }
    if (terms.size() != operations.size() + 1 ||
        std::any_of(terms.begin(), terms.end(), [](const auto& term) { return term.empty(); })) {
        error = sql_message(MessageId::SqlselEverySetOperatorRequiresASelectOperand);
        return false;
    }
    return true;
}

enum class ColumnFamily { Text, Numeric, Date, Logical, Unknown };

ColumnFamily column_family(char raw_type) {
    const char type = static_cast<char>(std::toupper(static_cast<unsigned char>(raw_type)));
    if (type == 'C' || type == 'M') return ColumnFamily::Text;
    if (type == 'N' || type == 'F' || type == 'B' || type == 'Y' || type == 'I') {
        return ColumnFamily::Numeric;
    }
    if (type == 'D' || type == 'T') return ColumnFamily::Date;
    if (type == 'L') return ColumnFamily::Logical;
    return ColumnFamily::Unknown;
}

bool set_columns_compatible(const QueryResult& left,
                            const QueryResult& right,
                            std::string& error) {
    if (left.columns.size() != right.columns.size()) {
        error = sql_message(MessageId::SqlselSetOperandsHaveAndColumnsCountsMust,
                std::to_string(left.columns.size()), std::to_string(right.columns.size()));
        return false;
    }
    for (std::size_t i = 0; i < left.columns.size(); ++i) {
        const ColumnFamily lf = column_family(left.columns[i].ftype);
        const ColumnFamily rf = column_family(right.columns[i].ftype);
        if (lf == ColumnFamily::Unknown || rf == ColumnFamily::Unknown || lf != rf) {
            error = sql_message(MessageId::SqlselSetOperandColumnHasIncompatibleTypesAnd,
                std::to_string(i + 1), left.columns[i].ftype, right.columns[i].ftype);
            return false;
        }
    }
    return true;
}

QueryResult apply_set_operation(QueryResult left,
                                QueryResult right,
                                SetOperation op) {
    // Speed round: hashed row keys (tuple_row_key), first-seen order kept, so
    // every operation returns the same rows in the same order as the old
    // pairwise walk did.
    QueryResult result;
    result.ok = true;
    result.columns = left.columns;
    // AIF-201 U5b: a UNION column holds both branches' values, so it keeps a
    // field origin only when both branches name the same one. INTERSECT and
    // EXCEPT return left rows only and keep the left origin.
    if (op == SetOperation::UnionAll || op == SetOperation::UnionDistinct) {
        for (std::size_t i = 0; i < result.columns.size(); ++i) {
            if (i >= right.columns.size() || right.columns[i].source != result.columns[i].source) {
                const bool exact = i < right.columns.size() && !column_is_approximate(left.columns[i]) &&
                                   !column_is_approximate(right.columns[i]);   // DQ-0250
                result.columns.mut()[i].source = 0;
                result.columns.mut()[i].exact_digits = exact;
            }
        }
    }
    auto append = [&](dottalk::TupleRow row) {
        row.columns = result.columns;
        result.rows.push_back(std::move(row));
    };

    if (op == SetOperation::UnionAll) {
        result.rows.reserve(left.rows.size() + right.rows.size());
        for (auto& row : left.rows) append(std::move(row));
        for (auto& row : right.rows) append(std::move(row));
        return result;
    }
    std::vector<char> approximate(left.columns.size(), 0);
    for (std::size_t i = 0; i < approximate.size() && i < right.columns.size(); ++i)
        approximate[i] = column_is_approximate(left.columns[i]) || column_is_approximate(right.columns[i]);
    std::unordered_set<std::string> emitted;
    emitted.reserve((left.rows.size() + right.rows.size()) * 2);
    if (op == SetOperation::UnionDistinct) {
        for (auto& row : left.rows) {
            if (emitted.insert(tuple_row_key(row, &approximate)).second) append(std::move(row));
        }
        for (auto& row : right.rows) {
            if (emitted.insert(tuple_row_key(row, &approximate)).second) append(std::move(row));
        }
        return result;
    }
    std::unordered_set<std::string> right_keys;
    right_keys.reserve(right.rows.size() * 2);
    for (const auto& row : right.rows) right_keys.insert(tuple_row_key(row, &approximate));
    const bool keep_matched = (op == SetOperation::Intersect);
    for (auto& row : left.rows) {
        std::string key = tuple_row_key(row, &approximate);
        if ((right_keys.count(key) != 0) != keep_matched) continue;
        if (emitted.insert(std::move(key)).second) append(std::move(row));
    }
    return result;
}

// ---------------------------------------------------------------------------
// P5: typed SQL DML over the house table-buffer / WAL / lock machinery.
// ---------------------------------------------------------------------------

// ONE ENLISTED TABLE. What used to be five loose fields on the transaction
// state, one set of them, which is why a SQL transaction could hold exactly one
// table (AIF-160, 2026-09-11).
//
// Every field here is PER TABLE and none of them is derivable from another.
// `lock_acquired_here` in particular: the transaction may have BORROWED a table
// lock this process already held, and releasing a borrowed lock would drop it
// out from under whatever took it.
std::string statement_without_semicolon(std::string text) {
    text = trim(std::move(text));
    if (!text.empty() && text.back() == ';') text = trim(text.substr(0, text.size() - 1));
    return text;
}

std::string leading_word(const std::string& text) {
    std::istringstream input(text);
    std::string word;
    input >> word;
    return up(word);
}

std::string after_leading_word(const std::string& text) {
    std::size_t pos = 0;
    while (pos < text.size() && std::isspace(static_cast<unsigned char>(text[pos]))) ++pos;
    while (pos < text.size() && !std::isspace(static_cast<unsigned char>(text[pos]))) ++pos;
    return trim(text.substr(pos));
}


// WM-3e-3 (AIF-177): THE DML AND TRANSACTION PATH IS SHARED. Until here this
// block was #ifndef SQLSEL_CORE_ONLY; the driver now compiles it too. What it
// reaches outside itself goes through the current DmlContext: the CLI's
// hook table and workspace resolver in the default context, the caller's
// resolver and sink in a context a connection creates.
// WM-2 (AIF-177): the DML statement result seam. Every SQLSEL line on the DML
// and transaction-control paths goes through dml_message: it prints exactly
// what std::cout printed before (same text, same moment, so transcripts stay
// byte-identical) and, while execute_dml_statement is running, also records
// it in the StatementResult with its category. Outside a run (a caller this
// seam does not know) it only prints, which is the old behaviour.
//
// The run pointer is process-global, like SqlTransactionState beside it.
// WM-3 moves both into a per-connection context.
StatementResult*& current_dml_result() noexcept {
    static StatementResult* result = nullptr;
    return result;
}

std::ostream& dml_out();   // WM-3e-3: the context's console, defined below

// dml_result: where the CLI's lines go instead of the screen, and the caller's question.
thread_local std::ostream* g_dml_sink = nullptr;
thread_local const std::function<std::string()>* g_dml_objection = nullptr;

class DmlMessage {
    DiagnosticCode code_;
    DiagnosticSeverity severity_;
    std::ostringstream text_;
public:
    DmlMessage(DiagnosticCode code, DiagnosticSeverity severity)
        : code_(code), severity_(severity) {}
    template<class T> DmlMessage& operator<<(const T& value) { text_ << value; return *this; }
    ~DmlMessage() {
        std::string text = text_.str();
        dml_out() << text;
        if (auto* result = current_dml_result()) {
            while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
            const DiagnosticCode code = refusal_code(code_, text);
            result->diagnostics.emplace_back(code, std::move(text), severity_);
        }
    }
};
DmlMessage dml_error(DiagnosticCode code) { return DmlMessage(code, DiagnosticSeverity::Error); }
DmlMessage dml_info() {
    return DmlMessage(DiagnosticCode::Information, DiagnosticSeverity::Information);
}
// 01000 with SQL_SUCCESS_WITH_INFO: the statement did what it said, with a caveat.
DmlMessage dml_warning() {
    return DmlMessage(DiagnosticCode::Information, DiagnosticSeverity::Warning);
}
// A diagnostic the CLI never printed on this line (the CLI already printed it
// elsewhere, e.g. the journal refusal reason from table_state). Recorded only.
void dml_record(DiagnosticCode code, const std::string& text) {
    if (auto* result = current_dml_result()) result->diagnostics.emplace_back(code, text);
}
void dml_note_affected(std::uint64_t affected) {
    if (auto* result = current_dml_result()) result->affected = affected;
}

struct SqlEnlistment {
    xbase::DbArea* area = nullptr;
    int area0 = -1;
    bool lock_acquired_here = false;
    bool lock_leaned_here = false;   // another work area's lock, borrowed
    // Record-level writers (DQ-0161, owner 2026-12-19 PT). `shared`: enlisted
    // with a shared writer intent and row locks instead of the table-wide
    // intent lock. `fence_here`: this commit took the per-commit table fence.
    bool shared = false;
    bool fence_here = false;
    // LOCK ESCALATION (owner 2026-12-21 PT card "Escalate past a measured N").
    // `rows_locked`: staged-row locks this member holds. `escalate_at`: the
    // count at which it next asks for the whole table (0 = never).
    // `escalated`: it holds the table-level write intent (WM-6) instead of row
    // locks; other writers are refused until it commits or rolls back.
    std::size_t rows_locked = 0;
    std::size_t escalate_at = 0;
    bool escalated = false;
    bool prior_buffer_enabled = false;
    bool prior_history_enabled = false;
    dottalk::table::BufferPersistenceMode prior_persistence =
        dottalk::table::BufferPersistenceMode::RamOnly;
};

struct SqlTransactionState {
    bool active = false;
    bool explicit_scope = false;
    std::string failed_line;   // the first line that failed; see script_depth

    // AIF-177: an AUTOCOMMIT statement's commit was refused and its work is
    // HELD. Retention is intentional (AIF-074/AIF-159: a refused commit never
    // discards work), but the scope it leaves open is an IMPLICIT one that no
    // caller asked for. Before this flag the next autocommit DML found
    // `active` true, took itself for part of a transaction, and reported
    // "staged N row(s)" while nothing reached disk -- silent staging into a
    // scope the user does not know exists.
    //
    // RECORDED, NOT INFERRED. `active && !explicit_scope` happens to mean the
    // same thing today, because every pre-commit failure rolls the implicit
    // scope back. That is the empty-buffer proxy of AIF-159 again: true by the
    // current shape of the callers, not by contract. finish_dml_statement sets
    // this at the one place the refusal is known; release_sql_transaction
    // clears it with the rest of the state (SQL COMMIT retries the held work,
    // SQL ROLLBACK discards it). While it is set, new DML and BEGIN refuse.
    bool held_after_failed_autocommit = false;

    // ENLISTMENT ORDER, and it is the acquisition order of the table locks.
    //
    // THE DESIGN ASKS FOR SORTED PATH ORDER AND THIS CANNOT PROVIDE IT.
    // AIF-160 1.2 rules that a group takes its table locks in sorted path
    // order, and GROUPCOMMIT can obey that because COMMIT ALL knows its members
    // before it starts. A SQL transaction does not: tables enlist LAZILY, as
    // statements arrive, and the second table is unknown while the first is
    // being locked. There is no order to sort.
    //
    // IT DOES NOT MATTER HERE, and that is worth writing down rather than
    // worrying about twice. Sorted order exists to prevent DEADLOCK, and
    // deadlock needs a blocking wait. xbase::locks::try_lock_table has no wait:
    // it stats the sidecar, finds a live foreign owner, and returns false
    // immediately. Two processes acquiring in opposite orders therefore produce
    // a REFUSAL, not a hang -- which is precisely the owner's contract for this
    // lane, "the first failure causes a refusal to continue and reports the
    // error".
    //
    // What is left is fairness: two transactions can refuse each other and both
    // retry forever. That is livelock, it is the caller's problem, and no
    // ordering rule available to a lazy enlister would fix it.
    std::vector<SqlEnlistment> members;
};

// WM-3a/3b (AIF-177): the transaction lives in a DmlContext, one per SQL
// connection, instead of one process-wide static. The CLI runs in the default
// context, whose owner is the process owner, so nothing it does changes.
class DmlContext {
public:
    explicit DmlContext(xbase::locks::Owner owner, bool own_store)
        : owner_(std::move(owner)),
          store_(own_store ? dottalk::table::create_table_state_store(owner_) : nullptr) {}
    SqlTransactionState transaction;

    // WM-3e-3 (AIF-177): what the shared DML path reaches outside itself.
    // The default context is the CLI's: `cli` is its hook table and `resolve`
    // names a table in the current workspace, exactly as before. A context a
    // caller creates has no CLI (`cli` null): it resolves table names with its
    // caller's resolver, and its SQLSEL lines -- the statement's own and the
    // commit's -- go to `out` (null: recorded in the StatementResult only).
    const detail::CliHooks* cli = nullptr;
    DmlTableResolver resolve;
    std::ostream* out = nullptr;

    // WM-4c (AIF-177; OW5, s4.3): what a commit that reaches no decision does.
    // Hold is the CLI rule (F11): the work stays staged and the transaction
    // open, because a refused commit must never throw away work the user
    // typed. RollBack is the ODBC rule: 40001 means "was rolled back, retry
    // from the start" to every client library, and an autocommit client never
    // calls SQLEndTran, so a held scope would strand it. RollBack also rolls a
    // manual transaction back when a later table's enlistment lock is refused
    // (ruling D2), so 40001 keeps one meaning. The default (CLI) context
    // holds; every created context rolls back.
    enum class CommitFailure { Hold, RollBack };
    CommitFailure on_commit_failure = CommitFailure::Hold;

    // WM-8b (AIF-177, s7.3): whether a commit maintains the indexes attached
    // to its areas record by record. The CLI context asks SET INDEXTXN, as it
    // always has. A created context has no such setting and its caller binds
    // the indexes it wants kept current, so it maintains them: an ODBC write
    // that left a bound CNX unmaintained would be F7.
    bool maintain_indexes = false;

    const xbase::locks::Owner& owner() const noexcept { return owner_; }
    // The CLI's context is made once, and USER LOGIN can come later (DQ-0198).
    // The member is attribution only; the id, which is the owner, never moves.
    void follow_member(const xbase::locks::Owner& process) {
        if (owner_ == process && owner_.member != process.member) owner_.member = process.member;
    }
    // WM-3d: null for the default context, which uses the CLI's store.
    dottalk::table::TableStateStore* store() const noexcept { return store_.get(); }

    // WM-3d: a created context numbers its own tables. A linear search, as
    // enlistment_for is: a connection enlists a handful of tables.
    int index_of(xbase::DbArea& area) {
        for (std::size_t i = 0; i < areas_.size(); ++i)
            if (areas_[i] == &area) return static_cast<int>(i);
        if (static_cast<int>(areas_.size()) >= xbase::MAX_AREA) return -1;
        areas_.push_back(&area);
        return static_cast<int>(areas_.size()) - 1;
    }

private:
    xbase::locks::Owner owner_;
    dottalk::table::TableStateStorePtr store_;
    std::vector<xbase::DbArea*> areas_;
};

void DmlContextDeleter::operator()(DmlContext* context) const noexcept { delete context; }

// A connection's own owner id, with the member this process is logged in as
// (DQ-0198), so LOCK WHO can name who staged a row. The SQL server logs in
// before it opens the session. A process nobody logged in to (the ODBC driver)
// has no member, and LOCK WHO keeps saying so.
static xbase::locks::Owner connection_owner() {
    return xbase::locks::new_owner(xbase::locks::current_owner().member);
}

DmlContextPtr create_dml_context() {
    DmlContextPtr context(new DmlContext(connection_owner(), true));
    context->on_commit_failure = DmlContext::CommitFailure::RollBack;   // WM-4c
    context->maintain_indexes = true;                                     // WM-8b
    return context;
}

DmlContextPtr create_dml_context(DmlTableResolver resolver, std::ostream* out) {
    DmlContextPtr context(new DmlContext(connection_owner(), true));
    context->on_commit_failure = DmlContext::CommitFailure::RollBack;   // WM-4c
    context->maintain_indexes = true;                                     // WM-8b
    context->resolve = std::move(resolver);
    context->out = out;
    return context;
}

DmlContext& default_dml_context() {
    static DmlContext context = [] {
        DmlContext c(xbase::locks::current_owner(), false);
#ifndef SQLSEL_CORE_ONLY
        c.cli = &detail::cli_hooks();
        c.resolve = &detail::resolve_sqlsel_area;
#endif
        return c;
    }();
    context.follow_member(xbase::locks::current_owner());
    return context;
}

// One current context per THREAD: two connections on two threads must not
// see each other's. Null means the default.
static thread_local DmlContext* t_current_dml_context = nullptr;

DmlContext& current_dml_context() {
    return t_current_dml_context ? *t_current_dml_context : default_dml_context();
}

const xbase::locks::Owner& dml_context_owner(const DmlContext& context) {
    return context.owner();
}

bool dml_context_transaction_active(const DmlContext& context) noexcept {
    return context.transaction.active;
}

int dml_context_area_index(xbase::DbArea& area) {
    DmlContext& context = current_dml_context();
    if (!context.store()) return context.cli ? context.cli->slot_of_area(&area) : -1;
    return context.index_of(area);
}

// The table store follows the context: entering a created context makes its
// buffers and journals current; entering the default context restores the
// CLI's, even inside a created one.
static thread_local dottalk::table::TableStateStore* t_dml_store = nullptr;

// WM-10b: the byte values of the statement running on this thread
// (dml_context.hpp, ByteValueScope). Empty prefix: none.
struct ByteValues {
    std::string prefix;
    std::vector<std::string> values;
};
thread_local const ByteValues* t_byte_values = nullptr;
std::string byte_value_token(const std::string& prefix, std::size_t index) {
    return prefix + std::to_string(index) + "\x1F";
}

ByteValueScope::ByteValueScope(std::string prefix, std::vector<std::string> values)
    : prior_(t_byte_values) {
    t_byte_values = new ByteValues{std::move(prefix), std::move(values)};
}

ByteValueScope::~ByteValueScope() {
    delete t_byte_values;
    t_byte_values = static_cast<const ByteValues*>(prior_);
}

// ODBC 0.3.8: the Unicode text values of the statement running on this thread
// (dml_context.hpp, WideTextScope). Empty prefix: none.
struct WideTextValues {
    std::string prefix;
    std::vector<WideTextValue> values;
};
thread_local const WideTextValues* t_wide_values = nullptr;
std::string wide_text_token(const std::string& prefix, std::size_t index) {
    return prefix + std::to_string(index) + "\x1F";
}

WideTextScope::WideTextScope(std::string prefix, std::vector<WideTextValue> values)
    : prior_(t_wide_values) {
    t_wide_values = new WideTextValues{std::move(prefix), std::move(values)};
}

WideTextScope::~WideTextScope() {
    delete t_wide_values;
    t_wide_values = static_cast<const WideTextValues*>(prior_);
}

DmlContextScope::DmlContextScope(DmlContext& context) noexcept
    : prior_(t_current_dml_context), prior_store_(t_dml_store),
      // WM-3e-3: a created context ACTS AS its owner on this thread, so the
      // commit's table fence and record locks are taken as the connection that
      // enlisted the tables. The default context acts as the process, as ever.
      prior_owner_(xbase::locks::set_acting_owner(
          context.store() ? &context.owner() : nullptr)) {
    t_current_dml_context = &context;
    t_dml_store = context.store();
    dottalk::table::set_current_table_state_store(t_dml_store);
}

DmlContextScope::~DmlContextScope() {
    t_current_dml_context = prior_;
    t_dml_store = prior_store_;
    dottalk::table::set_current_table_state_store(t_dml_store);
    (void)xbase::locks::set_acting_owner(prior_owner_);
}

SqlTransactionState& sql_transaction_state() {
    return current_dml_context().transaction;
}

// WM-3e-3: the four places the DML path used to reach the CLI directly.
std::ostream& dml_out() {
    DmlContext& context = current_dml_context();
    if (context.cli) return g_dml_sink ? *g_dml_sink : std::cout;
    if (context.out) return *context.out;
    static thread_local std::ostringstream discard;
    discard.str(std::string{});
    return discard;
}

xbase::DbArea* dml_resolve_table(const std::string& name) {
    DmlContext& context = current_dml_context();
    return context.resolve ? context.resolve(name) : nullptr;
}

// DQ-0263, choice V-g: a view is read-only.
bool dml_refuse_view(const std::string& name) {
    const DmlContext& context = current_dml_context();
    if (!context.cli || !context.cli->find_view(name)) return false;
    dml_error(DiagnosticCode::Unsupported) << sql_message(MessageId::SqlselIsAViewAndAViewIs, name);
    return true;
}

detail::CliScopePtr dml_restore_cursors() {
    DmlContext& context = current_dml_context();
    return context.cli ? context.cli->restore_cursors() : nullptr;
}

QueryExecution dml_execution() {
    DmlContext& context = current_dml_context();
    QueryExecution result;
#ifndef SQLSEL_CORE_ONLY
    if (context.cli) {
        result = cli_execution();
        result.writes = true;
        return result;
    }
#endif
    result.writes = true;
    result.context.resolve_table = context.resolve;
    result.context.lock_owner = context.owner();
    return result;
}

// AIF-177: the one refusal text for a scope held by a failed autocommit.
std::string held_autocommit_refusal() {
    return sql_message(MessageId::SqlselHeldAutocommit);
}

// The enlistment for one area, or null. THE AREA IS THE KEY, not the slot:
// slot_of_area is a search and this runs per staged row.
SqlEnlistment* enlistment_for(const xbase::DbArea* area) {
    if (!area) return nullptr;
    auto& state = sql_transaction_state();
    for (auto& m : state.members) if (m.area == area) return &m;
    return nullptr;
}

std::size_t top_level_equal(const std::string& text) {
    bool in_single = false, in_double = false;
    int depth = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '\'' && !in_double) { in_single = !in_single; continue; }
        if (c == '"' && !in_single) { in_double = !in_double; continue; }
        if (in_single || in_double) continue;
        if (c == '(') { ++depth; continue; }
        if (c == ')') { if (depth > 0) --depth; continue; }
        if (depth == 0 && c == '=') return i;
    }
    return std::string::npos;
}

bool split_value_groups(const std::string& text,
                        std::vector<std::string>& groups,
                        std::string& error) {
    groups.clear();
    std::size_t pos = 0;
    while (pos < text.size()) {
        while (pos < text.size() &&
               (std::isspace(static_cast<unsigned char>(text[pos])) || text[pos] == ',')) ++pos;
        if (pos >= text.size()) break;
        if (text[pos] != '(') {
            error = sql_message(MessageId::SqlselValuesExpectsOneOrMoreParenthesizedRows);
            return false;
        }
        const std::size_t start = ++pos;
        bool in_single = false, in_double = false;
        int depth = 1;
        for (; pos < text.size() && depth > 0; ++pos) {
            const char c = text[pos];
            if (c == '\'' && !in_double) { in_single = !in_single; continue; }
            if (c == '"' && !in_single) { in_double = !in_double; continue; }
            if (in_single || in_double) continue;
            if (c == '(') ++depth;
            else if (c == ')') --depth;
        }
        if (depth != 0) {
            error = sql_message(MessageId::SqlselValuesRowHasUnbalancedParentheses);
            return false;
        }
        groups.push_back(text.substr(start, pos - start - 1));
        while (pos < text.size() && std::isspace(static_cast<unsigned char>(text[pos]))) ++pos;
        if (pos < text.size() && text[pos] != ',') {
            error = sql_message(MessageId::SqlselUnexpectedInputAfterValuesRow);
            return false;
        }
    }
    if (groups.empty()) {
        error = sql_message(MessageId::SqlselValuesRequiresAtLeastOneRow);
        return false;
    }
    return true;
}

// THIS STILL CALLS journal_note_rollback ON EVERY MEMBER, and after AIF-160
// that is safe for a reason this function does not implement.
//
// A grouped transaction has a state a single-table one never had: DECIDED BUT
// NOT YET APPLIED. Such a member keeps its journal on purpose -- the decision
// row exists, the P record is there, and the next USE replays it -- so deleting
// it here would destroy the only copy of a committed transaction's redo.
//
// AN EARLIER DRAFT OF THIS CHANGE TOOK A `discard_journals` PARAMETER and the
// commit path passed false. It was withdrawn: a flag at the call site makes the
// deletion CONDITIONAL, correct only while every present and future caller
// passes the right value, with a silently lost commit as the price of one wrong
// one. journal_note_rollback now REFUSES a decided journal itself, so the
// deletion is impossible rather than conditional and this function needs to
// know nothing about groups. See BufferJournalInfo::decided.
void release_sql_transaction(bool restore_buffer_policy) noexcept {
    auto& state = sql_transaction_state();

    // AIF-156: enlist_sql_transaction OPENED the write-ahead journal, so this --
    // its only pair -- is what has to close it. Nothing on this path closed it.
    // cmd_ROLLBACK calls journal_note_rollback only inside `if (!tb.empty())`, and
    // a transaction the primary-key gate refuses never buffers a change, so the
    // buffer is empty ("ROLLBACK: discarded 0 change(s)") and the FILE* survived
    // for the life of the process. Measured 2026-09-07: PKPOLICY left a 56-byte
    // header-only PKPOL.dbf.tbj that ERASE could not remove -- the process's own
    // handle, which Windows reports as "used by another process".
    //
    // This MUST run BEFORE the persistence-mode restore below. The restore puts
    // the area back to its prior mode, and every journal_* entry point returns
    // early on !is_persistent_enabled, so after the restore nothing can clean up.
    //
    // Rollback and not commit: a journal that reached COMMIT was already closed
    // and deleted by journal_note_commit, which leaves path empty and fp null, so
    // the call is a no-op there. An uncommitted log carries no C marker and
    // recovery discards it on the next open anyway -- this just does it eagerly,
    // while the handle is still ours to close.
    // REVERSE ENLISTMENT ORDER. Nothing here requires it -- no member's
    // teardown touches another's -- but releasing in the mirror of acquisition
    // is the shape a reader expects of paired operations, and the day one of
    // these steps does start caring, it will already be right.
    for (std::size_t n = state.members.size(); n > 0; --n) {
        SqlEnlistment& m = state.members[n - 1];
        if (!m.area || m.area0 < 0) continue;

        // Refused, and correctly, for a member the group decided and whose
        // apply has not finished. See BufferJournalInfo::decided.
        (void)dottalk::table::journal_note_rollback(m.area0);

        if (restore_buffer_policy) {
            dottalk::table::set_history_enabled(m.area0, m.prior_history_enabled);
            dottalk::table::set_persistence_mode(m.area0, m.prior_persistence);
            if (!m.prior_buffer_enabled) dottalk::table::set_enabled(m.area0, false);
        }
        if (m.shared) {
            // Fence first (it is the table lock), then this transaction's rows,
            // then its shared intent. An escalated member's table lock is its
            // write intent; it goes first for the same reason.
            const auto& owner = current_dml_context().owner();
            std::string ignored;
            if (!dottalk::table::journal_rows_uncovered(m.area0)) {
                if (m.fence_here || m.escalated) (void)xbase::locks::unlock_table(*m.area, owner, &ignored);
                (void)xbase::locks::release_staged_records(*m.area, owner);
            }
            (void)xbase::locks::unlock_table_writer(*m.area, owner, &ignored);
        } else if (m.lock_acquired_here) {
            std::string ignored;
            (void)xbase::locks::unlock_table(
                *m.area, current_dml_context().owner(), &ignored);
        } else if (m.lock_leaned_here) {
            xbase::locks::forget_table_borrow(*m.area);
        }
    }
    state = SqlTransactionState{};
}

void rollback_sql_transaction(const char* reason = nullptr) {
    auto& state = sql_transaction_state();
    // EVERY MEMBER, not the first. A cross-table transaction that rolls back
    // must discard every buffer it opened; leaving one staged would let the
    // next statement commit half of a transaction the user abandoned.
    for (std::size_t n = state.members.size(); n > 0; --n) {
        SqlEnlistment& m = state.members[n - 1];
        if (!m.area || m.area0 < 0) continue;
        // AIF-159 s7.6: call the SHARED BODY, not cmd_ROLLBACK. The command now
        // refuses while a SQL transaction is active, and this is the SQL path --
        // it must reach the buffer, not be turned away by its own guard.
        //
        // WM-3e-3: by the enlistment's own slot, which is what rollback_area
        // looked up for the CLI and is the context's numbering for a
        // connection. The CLI still focuses the area first, as it always did.
        DmlContext& context = current_dml_context();
        const auto focus = context.cli ? context.cli->focus_area(*m.area) : nullptr;
        cli::rollback::Outcome discarded;
        cli::rollback::rollback_slot(m.area0, discarded, context.cli ? g_dml_sink : context.out);
        dottalk::table::settle_new_row(*m.area, m.area0);
    }
    release_sql_transaction(true);
    if (reason && *reason) dml_info() << sql_message(MessageId::SqlselTransactionRolledBack, reason);
}

// Kept outside transaction state so release/rollback cannot erase the cause.
// WM-2 will expose the diagnostic through the statement-result seam. CLI
// rendering continues to use message, preserving its existing transcripts.
struct DmlPreparationError {
    std::string message;
    // WM-2: the category of `message`. A journal refusal's own category is in
    // `diagnostic` and wins over this one.
    DiagnosticCode code = DiagnosticCode::Internal;
    dottalk::table::JournalOpenRefusal journal;
    std::optional<sqlsel::Diagnostic> diagnostic;
};

// DOTTALK_ROW_WRITE_LOCKS=1 turns record-level writers on (DQ-0161). Read on
// every enlistment, so a test can switch it within one process.
// Record-level writers (DQ-0161; DEFAULT ON since R4, owner 2026-12-19 7:39 PM PT
// "Default on after test update"). DOTTALK_ROW_WRITE_LOCKS=0 (or OFF / NO) keeps
// the table-level write intent (WM-6). Read at every enlistment, from the live
// process environment: on Windows through GetEnvironmentVariableA, because the
// CRT's getenv copy does not see a change made by the host process after the
// CRT started (the ODBC probe runner sets it per probe from PowerShell).
bool row_write_locks_enabled() {
    std::string v;
#ifdef _WIN32
    char buf[16] = {};
    const unsigned long n = ::GetEnvironmentVariableA("DOTTALK_ROW_WRITE_LOCKS", buf, sizeof buf);
    if (n > 0 && n < sizeof buf) v.assign(buf, n);
#else
    if (const char* e = std::getenv("DOTTALK_ROW_WRITE_LOCKS")) v = e;
#endif
    for (auto& c : v) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return !(v == "0" || v == "OFF" || v == "NO" || v == "FALSE");
}

bool enlist_sql_transaction(xbase::DbArea& area, DmlPreparationError& failure) {
    auto& error = failure.message;
    auto& state = sql_transaction_state();
    if (!state.active) {
        error = sql_message(MessageId::SqlselInternalTransactionStateWasNotStarted);
        return false;
    }
    if (enlistment_for(&area)) return true;
    // The same table through a second work area: two buffers would number their new
    // rows alike, and its journal is in use. Until 2027-01-01 the journal's refusal
    // ended the whole transaction here, and the next statement was saved by itself.
    for (const auto& m : state.members) {
        if (m.area->filename() != area.filename()) continue;
        failure.code = DiagnosticCode::TransactionState;
        error = sql_message(MessageId::SqlselThisTransactionChangesTheTableInAnotherWorkArea);
        return false;
    }

    // WHAT STOOD HERE, until 2026-09-11, was the refusal this whole lane
    // existed to remove:
    //
    //   "one SQL transaction may modify one table; cross-table atomic commit
    //    is not available"
    //
    // It was honest for as long as it was true. A second table meant a second
    // journal, and two journals meant two COMMIT markers, and a crash between
    // them left the transaction the user wrote torn in half with no record that
    // it had ever been one thing. The refusal was the only correct answer
    // available.
    //
    // cli::commit::commit_group is the answer that replaces it: N journals, one
    // decision row, and presumed abort for everything that does not reach it.
    // Enlisting a second table is now an APPEND.
    const int area0 = dml_context_area_index(area);   // WM-3d: the context's numbering
    if (area0 < 0) {
        error = sql_message(MessageId::SqlselCouldNotDetermineTheTargetWorkArea);
        return false;
    }
    if (!dottalk::table::get_tb_const(area0).empty() || dottalk::table::is_dirty(area0)) {
        failure.code = DiagnosticCode::TransactionState;
        error = sql_message(MessageId::SqlselTargetTableAlreadyHasBufferedChangesOutside);
        return false;
    }

    // WM-3b: "borrowed" means held by THIS context's owner (the CLI's default
    // context owns as the process). Another connection's lock is a refusal.
    const xbase::locks::Owner& owner = current_dml_context().owner();
    xbase::locks::LockHolder holder;
    const bool borrowed = xbase::locks::table_lock_holder(area, &holder) &&
                          holder.owner_id == owner.id;
    std::string lock_error;
    // RECORD-LEVEL WRITERS (DQ-0161; owner 2026-12-19 PT "record level locks",
    // RL-1). With DOTTALK_ROW_WRITE_LOCKS on, a transaction that does not
    // already hold the table takes a SHARED writer intent: other writers may
    // enlist beside it, each locking only the rows it stages (lock_dml_rows),
    // and each commit takes the table only for its apply (the fence). Off --
    // the default for now -- nothing below changes.
    const bool shared = !borrowed && row_write_locks_enabled();
    const bool leaned = borrowed && !xbase::locks::holds_table_lock(area);
    if (shared) {
        if (!xbase::locks::try_lock_table_writer(area, owner, &lock_error)) {
            failure.code = DiagnosticCode::LockConflict;   // owner ruling D2
            error = lock_error.empty() ? sql_message(MessageId::SqlselTableLockRefused) : lock_error;
            return false;
        }
    } else
    // WM-6 (AIF-177, OW4 option A): a WRITE-INTENT lock. To writers it is the
    // table lock it always was; readers may still take leases while the
    // transaction stages. commit_sql_transaction fences them out before the
    // first write-ahead marker (try_mark_commit_pending).
    if (!xbase::locks::try_lock_table_intent(area, owner, &lock_error)) {
        failure.code = DiagnosticCode::LockConflict;   // owner ruling D2
        error = lock_error.empty() ? sql_message(MessageId::SqlselTableLockRefused) : lock_error;
        return false;
    }

    // THE ENLISTMENT IS RECORDED BEFORE ITS SIDE EFFECTS, so that a failure
    // below is cleaned up by release_sql_transaction rather than by a second
    // copy of the teardown written here. The prior_* fields are read BEFORE
    // anything is changed, which is the only moment they are still true.
    SqlEnlistment m;
    m.area = &area;
    m.area0 = area0;
    m.lock_acquired_here = !borrowed && !shared;
    m.lock_leaned_here = leaned;
    m.shared = shared;
    m.escalate_at = shared ? xbase::locks::row_lock_escalation() : 0;   // SET LOCKESCALATE (R5)
    m.prior_buffer_enabled = dottalk::table::is_enabled(area0);
    dottalk::table::get_tb(area0).clear();   // empty (checked above), but savepoints may stand on it
    m.prior_history_enabled = dottalk::table::is_history_enabled(area0);
    m.prior_persistence = dottalk::table::persistence_mode(area0);
    state.members.push_back(m);

    if (!m.prior_buffer_enabled) dottalk::table::set_enabled(area0, true);
    // HISTORY ON, NOT OFF (WM-4b, AIF-177; OW13 option B). Each write keeps its
    // own entry with its own sequence number, so a statement that fails half
    // way can be cut back to where it began (stage_dml_rows) and the
    // transaction goes on. Last-edit-wins merged the statement's writes into
    // the earlier ones, and the only undo left was the whole transaction.
    // COMMIT folds history entries by sequence; reads here fold the same way
    // (TableBuffer::fold_record). The prior setting is restored on release.
    dottalk::table::set_history_enabled(area0, true);
    dottalk::table::set_persistence_mode(
        area0, dottalk::table::BufferPersistenceMode::RamJournal);
    // A shared writer may take a journal slot of its own (<dbf>.tbj<n>) when
    // another writer holds <dbf>.tbj.
    if (!dottalk::table::journal_note_buffer_on(area0, area.filename(), &failure.journal, shared)) {
        failure.diagnostic = sqlsel::journal_open_diagnostic(failure.journal);
        if (failure.diagnostic) failure.code = failure.diagnostic->code;
        // THE WHOLE TRANSACTION DIES, not just this member, and that is not a
        // change: a member that cannot open its journal can never be part of a
        // decision, so there is nothing to keep the others open for. What IS
        // new is that release now unwinds every member that got this far.
        error = sql_message(MessageId::SqlselCouldNotOpenTheTableBufferWrite);
        release_sql_transaction(true);
        return false;
    }
    return true;
}

bool commit_sql_transaction(std::string& error,
                            DiagnosticCode* failure_code = nullptr) {
    if (failure_code) *failure_code = DiagnosticCode::Internal;
    auto& state = sql_transaction_state();
    if (state.members.empty()) {
        release_sql_transaction(false);
        return true;
    }

    // ONE DECISION FOR EVERY ENLISTED TABLE (AIF-160). commit_group runs the
    // same three phases per member that commit_area ran for one -- prepare,
    // write-ahead marker, apply -- and replaces the N commit markers with N
    // prepare markers and a single decision row.
    //
    // N == 1 GOES DOWN THIS PATH TOO, deliberately, so every one-table SQLSEL
    // arm in the regression suite still runs commit_group's pass 1 and
    // apply. Inside it a group of one commits ONE-PHASE (owner ruling
    // 2026-12-15): the journal carries `C <count>`, as plain COMMIT writes,
    // and no members or decision row is written. The P record and decision
    // row are for two or more tables.
    std::vector<cli::commit::GroupMember> group;
    group.reserve(state.members.size());
    for (const auto& m : state.members) {
        cli::commit::GroupMember gm;
        gm.A = m.area;
        gm.area0 = m.area0;
        group.push_back(gm);
    }

    // WM-3e-3: SET INDEXTXN read through the context, as the CLI's
    // commit_group overload read it; a connection's lines go to its sink.
    DmlContext& context = current_dml_context();

    // WM-6 (AIF-177, OW4 option A, step 2). BEFORE the first prepare marker,
    // every member is marked commit-pending: from here no reader can take a
    // lease on it, and a reader that already holds one refuses the commit
    // (40001) -- no waiting, the house contract. Prepare, decision, apply and
    // sync then run with no reader present, so a reader sees each table whole,
    // before or after. The marks are cleared however this function leaves;
    // release_sql_transaction's unlock would clear them too, but a borrowed
    // table lock is not unlocked there.
    struct PendingMarks {
        const xbase::locks::Owner& owner;
        std::vector<xbase::DbArea*> marked;
        ~PendingMarks() {
            for (xbase::DbArea* area : marked) {
                std::string ignored;
                (void)xbase::locks::clear_commit_pending(*area, owner, &ignored);
            }
        }
    } pending{context.owner(), {}};

    // RECORD-LEVEL WRITERS (DQ-0161): a shared member takes the table only now,
    // for its apply -- the commit fence. Other writers' staged rows and shared
    // intent stay where they are (their rows are not this commit's rows); a
    // CLI REPLACE in flight or another writer's apply makes the fence wait a
    // moment (the write wait, SET REPROCESS, default 1 s), then the commit is
    // refused as contention. Then: a crashed writer's committed journal must
    // be replayed before anyone writes over its rows.
    // DQ-0197: what the user does next. The CLI's table is replayed by USE. A
    // connection reopens its tables between transactions, and that replays it
    // (Session::settle_journal), so it needs no reconnect.
    const std::string unrecovered =
        std::string(sql_message(MessageId::SqlselAnotherWriterSCommittedJournalHasNot)) +
        (context.cli ? sql_message(MessageId::SqlselCloseAndUseTheTableToReplay)
                     : sql_message(MessageId::SqlselThisConnectionSNextStatementOnThe)) + ")";
    for (auto& m : state.members) {
        if (!m.shared || m.fence_here) continue;
        if (m.escalated) {
            // Already holds the table (its write intent), as WM-6 does; only
            // the crashed-writer check of the fence path applies.
            if (!dottalk::table::other_journal_needs_recovery(
                    m.area->filename(), dottalk::table::journal_path(m.area0))) continue;
            if (failure_code) *failure_code = DiagnosticCode::AccessDenied;
            error = std::filesystem::path(m.area->filename()).stem().string() +
                    sql_message(MessageId::SqlselCommitRefused, unrecovered);
            if (context.on_commit_failure == DmlContext::CommitFailure::RollBack) {
                error += sql_message(MessageId::SqlselTheTransactionWasRolledBack);
                rollback_sql_transaction();
            } else {
                error += sql_message(MessageId::SqlselTransactionHeld);
            }
            return false;
        }
        std::string lock_error;
        xbase::locks::FenceFailure ff = xbase::locks::FenceFailure::None;
        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::milliseconds(xbase::locks::write_wait_ms());
        bool fenced = false;
        for (;;) {
            fenced = xbase::locks::try_lock_table_commit_fence(*m.area, context.owner(),
                                                              &lock_error, &ff);
            if (fenced || ff != xbase::locks::FenceFailure::Busy ||
                std::chrono::steady_clock::now() >= deadline) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        std::string why;
        DiagnosticCode code = DiagnosticCode::LockConflict;
        if (fenced) {
            m.fence_here = true;
            if (dottalk::table::other_journal_needs_recovery(
                    m.area->filename(), dottalk::table::journal_path(m.area0))) {
                why = unrecovered;
                code = DiagnosticCode::AccessDenied;
            }
        } else {
            why = lock_error.empty() ? std::string(sql_message(MessageId::SqlselAnotherTransactionIsCommitting)) : lock_error;
            if (ff == xbase::locks::FenceFailure::Access) code = DiagnosticCode::AccessDenied;
        }
        if (why.empty()) continue;
        if (failure_code) *failure_code = code;
        error = std::filesystem::path(m.area->filename()).stem().string() +
                sql_message(MessageId::SqlselCommitRefused, why);
        if (context.on_commit_failure == DmlContext::CommitFailure::RollBack) {
            error += sql_message(MessageId::SqlselTheTransactionWasRolledBack);
            rollback_sql_transaction();
        } else {
            if (m.fence_here) {
                std::string ignored;
                (void)xbase::locks::unlock_table(*m.area, context.owner(), &ignored);
                m.fence_here = false;
            }
            error += sql_message(MessageId::SqlselTransactionHeld);
        }
        return false;
    }

    for (const auto& m : state.members) {
        std::string lock_error;
        xbase::locks::ReadLockFailure lock_failure = xbase::locks::ReadLockFailure::None;
        if (xbase::locks::try_mark_commit_pending(*m.area, context.owner(), &lock_error,
                                                  &lock_failure)) {
            pending.marked.push_back(m.area);
            continue;
        }
        if (failure_code) {
            *failure_code = lock_failure == xbase::locks::ReadLockFailure::Conflict
                                ? DiagnosticCode::LockConflict
                                : DiagnosticCode::AccessDenied;
        }
        error = std::filesystem::path(m.area->filename()).stem().string() +
                sql_message(MessageId::SqlselCommitRefused2) +
                (lock_error.empty() ? std::string(sql_message(MessageId::SqlselReadersHoldTheTable)) : lock_error);
        if (context.on_commit_failure == DmlContext::CommitFailure::RollBack) {
            error += sql_message(MessageId::SqlselTheTransactionWasRolledBack);
            rollback_sql_transaction();
        } else {
            error += sql_message(MessageId::SqlselTransactionHeld);
        }
        return false;
    }
    cli::commit::CommitOptions options;
    options.index_txn = context.cli ? context.cli->index_txn() : context.maintain_indexes;
    options.out       = context.cli ? g_dml_sink : context.out;
    const cli::commit::GroupCommitResult result =
        cli::commit::commit_group(group, options);

    // AIF-159: READ the verdict, do not infer it.
    //
    // What stood here asked whether the table buffer was empty afterwards and
    // called that success. That proxy is true only while every failing arm of
    // COMMIT happens to retain the buffer -- which it does today, by policy
    // rather than by contract. It also named retention as the cause of every
    // refusal, so a BEFORE-trigger veto and an unresolvable work area both
    // reported themselves as a house path that "retained buffered changes".
    //
    // GroupCommitResult::committed IS that verdict, and it is narrower than
    // "everything worked": it means the decision row landed, and nothing else.
    if (!result.committed && failure_code && result.rule_refused)
        *failure_code = DiagnosticCode::ConstraintViolation;   // AIF-184 RD1
    if (!result.committed && context.on_commit_failure == DmlContext::CommitFailure::RollBack) {
        // WM-4c (OW5): roll back and report. Nothing is lost that the caller
        // does not still hold -- it has its statements -- and the transaction
        // is over, which is what 40001 promises.
        if (failure_code && result.contention) *failure_code = DiagnosticCode::LockConflict;
        error = (result.error.empty()
                     ? std::string(sql_message(MessageId::SqlselTheGroupDidNotReachADecision))
                     : result.error) +
                sql_message(MessageId::SqlselTheTransactionWasRolledBack);
        rollback_sql_transaction();
        return false;
    }
    if (!result.committed) {
        // Option (3) of the finding: name the exit. Only the SQL-mode forms
        // route through commit_sql_transaction / rollback_sql_transaction and
        // release the scope. "retry or rollback" alone sent people to a native
        // COMMIT, which applies the buffer and leaves the transaction open --
        // and every later autocommit DML then stages instead of committing.
        //
        // AIF-177 reworded it. "Retry the statement" was wrong for an
        // autocommit: re-issuing the DML is now refused while the scope is
        // held, and before that it silently staged. COMMIT is the retry for
        // both an explicit and an implicit scope. The native-COMMIT
        // parenthesis went too: AIF-159 s3/s7.6 made native COMMIT and
        // ROLLBACK refuse inside a live SQL transaction.
        error = (result.error.empty()
                     ? std::string(sql_message(MessageId::SqlselTheGroupDidNotReachADecision))
                     : result.error) +
                sql_message(MessageId::SqlselTransactionHeld);
        return false;
    }

    // COMMITTED, AND A MEMBER MAY STILL NOT HAVE FINISHED APPLYING. That is not
    // a failed commit and must not be reported as one: the decision row exists,
    // the member's journal still carries its P record, and the next USE of that
    // table replays it. Returning false here would tell the user to retry a
    // transaction that has already happened.
    if (!result.error.empty()) {
        dml_warning() << sql_message(MessageId::SqlselTheTransactionCommitted, result.error);
    }

    // THE DISCRIMINATOR, and it is a graded instrument rather than a courtesy.
    //
    // Before AIF-160 a second table was REFUSED, and SQLSEL P5 pinned that
    // refusal sentence as a required transcript fragment -- so the gate fired
    // the day the refusal went away, which is the gate working. But the
    // obvious repointing is useless: inside a transaction the second table's
    // statement prints "staged N row(s) in the active transaction", which is
    // WORD FOR WORD what the first table prints. Nothing in the transcript
    // says how many tables a transaction holds, so an arm repointed at that
    // line would read green whether cross-table worked or silently collapsed
    // back to one table.
    //
    // This line is the thing only a group can produce. It is SEPARATE rather
    // than appended to "transaction committed." because that sentence is
    // counted elsewhere by exact text.
    if (result.members > 1) {
        dml_info() << sql_message(MessageId::SqlselTablesCommittedAsOneDecisionGroupCommit, result.members);
    }

    release_sql_transaction(true);
    return true;
}

bool begin_dml_scope(bool explicit_scope, std::string& error) {
    auto& state = sql_transaction_state();
    if (state.active) {
        if (explicit_scope) {
            error = state.held_after_failed_autocommit
                        ? held_autocommit_refusal()
                        : sql_message(MessageId::SqlselASqlTransactionIsAlreadyActive);
        }
        return !explicit_scope;
    }
    state = SqlTransactionState{};
    state.active = true;
    state.explicit_scope = explicit_scope;
    return true;
}

// DQ-0084 B2: a native x64 BLOB W(8) is a memo OBJECT for these paths (its
// value is a DTX object, written copy-on-write like a text memo) and always a
// BINARY one (field_is_binary_memo): bytes only, never text.
bool field_is_memo(const xbase::DbArea& area, int field1) {
    if (field1 < 1 || field1 > area.fieldCount()) return false;
    if (xbase::is_x64_blob_field(area, field1)) return true;
    return std::toupper(static_cast<unsigned char>(
               area.fields()[static_cast<std::size_t>(field1 - 1)].type)) == 'M';
}

std::string trim_generated_numeric(std::string value) {
    const std::size_t dot = value.find('.');
    if (dot == std::string::npos) return value;
    while (!value.empty() && value.back() == '0') value.pop_back();
    if (!value.empty() && value.back() == '.') value.pop_back();
    return value.empty() ? "0" : value;
}

// AIF-169 P3b: NULL into a field. A field declared NULL at CREATE (x64 native
// bitmap or VFP _NullFlags) stores it; any other field refuses, naming itself.
bool store_null_into(xbase::DbArea& area, int field1, bool& is_null,
                     std::string& value, std::string& error) {
    bool nullable = false;
    try { nullable = area.fieldIsNullable(field1); } catch (...) { nullable = false; }
    if (!nullable) {
        error = area.fields()[static_cast<std::size_t>(field1 - 1)].name +
                sql_message(MessageId::SqlselNullCannotBeStoredInAField);
        return false;
    }
    is_null = true;
    value.clear();
    return true;
}

// iso_date_to_dtos() and iso_datetime_to_stamp() live in cli/iso_datetime.hpp
// since 2026-12-08 (shared with IMPORTSQL FILE); the rules are unchanged.

// ===================== WM-10: MEMO VALUES (AIF-177) ==========================
//
// COPY-ON-WRITE, ALWAYS. A memo value written by SQL becomes a NEW object in
// the table's DTX store, appended exactly as CLI REPLACE appends one, and the
// row is given the new object's id. No object is ever rewritten; the old one
// stays live (and is linked as the new one's previous version), so a ROLLBACK
// or a refused commit leaves an orphan, never a loss. That is the same
// residue a buffered REPLACE has always left (cmd_replace_multi.cpp).
//
// WHAT SQL MAY WRITE, ruled with the owner 2026-12-05:
//   - text into an x64 M(8) object-id memo: yes;
//   - a binary-flagged memo: not yet (bytes need a byte parameter path);
//   - an M(16) token memo -- the WORKSPACES catalog's kind -- no;
//   - a value that IS an engine container, or a row whose current object is
//     one (MiniDB, workspace snapshot): no. Those belong to the catalog that
//     wrote them, and a SQL write would detach them from it.
// Reading every one of these over SQL is unchanged.


bool value_names_bytes(const std::string& value) {
    return t_byte_values && !t_byte_values->prefix.empty() &&
           value.find(t_byte_values->prefix) != std::string::npos;
}

// The bytes `value` names, when it is exactly one token of this statement.
const std::string* resolve_byte_value(const std::string& value) {
    if (!t_byte_values || t_byte_values->prefix.empty()) return nullptr;
    const auto& b = *t_byte_values;
    for (std::size_t i = 0; i < b.values.size(); ++i)
        if (value == sqlsel::byte_value_token(b.prefix, i)) return &b.values[i];
    return nullptr;
}

// ODBC 0.3.8: as value_names_bytes / resolve_byte_value, for Unicode text.
bool value_names_wide_text(const std::string& value) {
    // Any piece of a token: the prefix starts with the unit separator 0x1F,
    // which an expression (UPPER, SUBSTR) keeps; the driver passes a token only
    // as a column's whole value, so this is the defence behind it.
    return t_wide_values && !t_wide_values->prefix.empty() &&
           value.find('\x1F') != std::string::npos;
}

const sqlsel::WideTextValue* resolve_wide_text(const std::string& value) {
    if (!t_wide_values || t_wide_values->prefix.empty()) return nullptr;
    const auto& w = *t_wide_values;
    for (std::size_t i = 0; i < w.values.size(); ++i)
        if (value == sqlsel::wide_text_token(w.prefix, i)) return &w.values[i];
    return nullptr;
}

bool field_is_binary_memo(const xbase::DbArea& area, int field1) {
    if (xbase::is_x64_blob_field(area, field1)) return true;   // DQ-0084 B2
    const auto& extras = area.fieldExtras();
    return field_is_memo(area, field1) &&
           field1 <= static_cast<int>(extras.size()) &&
           extras[static_cast<std::size_t>(field1 - 1)].binary;
}

bool memo_text_is_container(const std::string& text) {
    // The headers the engine writes: dottalk/minidb.hpp is_container,
    // workspace/schema_workspace.cpp DTWSSNAP, and a SESSION posture -- the
    // legacy "DTSHEMA 3" spelling, DTSCHEMA 3, or DTSCHEMA 4 / KIND SESSION
    // (dottalk/dtschema.hpp, owner 2026-12-13).
    return text.rfind("MINIDB 1\n", 0) == 0 ||
           text.rfind("DTWSSNAP 1", 0) == 0 ||
           dottalk::dtschema::is_session_posture(text);
}

bool memo_field_writable(const xbase::DbArea& area, int field1, std::string& error) {
    const auto& field = area.fields()[static_cast<std::size_t>(field1 - 1)];
    const auto slot = xbase::x64_memo_slot_kind(area, field1);
    if (slot == xbase::X64MemoSlotKind::BlobId8) return true;   // DQ-0084 B2: bytes, by value token
    if (slot != xbase::X64MemoSlotKind::ObjectId8) {
        error = field.name + (slot == xbase::X64MemoSlotKind::RefToken16
            ? sql_message(MessageId::SqlselATokenMemoM16TheWorkspace)
            : sql_message(MessageId::SqlselSqlWritesMemoFieldsOnlyOnX64));
        return false;
    }
    return true;
}

bool evaluate_store_expression(const std::string& expression,
                               const dottalk::TupleRow& row,
                               xbase::DbArea& area,
                               int field1,
                               std::string& value,
                               bool& is_null,
                               std::string& error,
                               DiagnosticCode* code = nullptr) {
    // WM-2: every refusal below names its category for the statement result.
    DiagnosticCode ignored_code = DiagnosticCode::Internal;
    DiagnosticCode& out_code = code ? *code : ignored_code;
    out_code = DiagnosticCode::ConstraintViolation;   // the two NULL refusals
    is_null = false;
    if (up(trim(expression)) == "NULL") {
        // Before P3b this refused for every field: the buffer could not say NULL.
        return store_null_into(area, field1, is_null, value, error);
    }
    const bool memo = field_is_memo(area, field1);
    if (memo && !memo_field_writable(area, field1, error)) {
        out_code = DiagnosticCode::Unsupported;
        return false;
    }
    auto compiled = dottalk::expr::compile_where(expression);
    if (!compiled) {
        out_code = DiagnosticCode::Syntax;
        error = sql_message(MessageId::SqlselCouldNotCompileValueExpression, expression, compiled.error);
        return false;
    }
    try {
        value = compiled.program->evalString(dottalk::exprglue::make_record_view(row));
    } catch (const dottalk::expr::SqlNull&) {
        // A computed NULL (CASE with no match, a NULL column, COALESCE of all
        // NULLs, an outer-join absence) stores NULL, as SQL does (R5). A NULL
        // satisfies every value constraint, so none is consulted.
        return store_null_into(area, field1, is_null, value, error);
    } catch (const std::exception& ex) {
        out_code = DiagnosticCode::Evaluation;
        error = sql_message(MessageId::SqlselValueExpressionFailed, expression, ex.what());
        return false;
    }
    // ODBC 0.3.8 (MW1): a Unicode parameter becomes the target's bytes here,
    // the first point that knows the target: UTF-8 for a text memo, the table's
    // code page for any other field (22018 when the code page cannot hold a
    // character). Only as a column's whole value; inside an expression the
    // token would be compared or concatenated as text, so that is refused.
    if (value_names_wide_text(value)) {
        const sqlsel::WideTextValue* wide = resolve_wide_text(value);
        const std::string& name = area.fields()[static_cast<std::size_t>(field1 - 1)].name;
        if (!wide) {
            out_code = DiagnosticCode::Unsupported;
            error = name + sql_message(MessageId::SqlselAUnicodeParameterIsStoredOnlyAs);
            return false;
        }
        if (memo && !field_is_binary_memo(area, field1)) {
            value = wide->utf8;
        } else if (!memo) {
            // DQ-0243: the bytes are the TABLE's code page, the one the field
            // is read back in, not the machine's. A page this build has no
            // table for (double-byte) keeps the machine's.
            const auto page = xbase::codepage::table_page(area.filename());
            std::string stored;
            const bool known = xbase::codepage::supported(page.page);
            if (known ? !xbase::codepage::encode(page.page, wide->utf8, stored) : !wide->ansi_ok) {
                out_code = DiagnosticCode::InvalidCharacterValue;
                error = name + sql_message(MessageId::SqlselTheValueHasACharacterTheTable, xbase::codepage::label(page.page));
                return false;
            }
            value = known ? std::move(stored) : wide->ansi;
        }
    }
    // WM-10b: a byte value goes into a binary memo column, whole, and nowhere
    // else; a binary memo takes nothing but a byte value.
    const bool names_bytes = value_names_bytes(value);
    if (memo && field_is_binary_memo(area, field1)) {
        if (!names_bytes || !resolve_byte_value(value)) {
            out_code = DiagnosticCode::Unsupported;
            error = area.fields()[static_cast<std::size_t>(field1 - 1)].name +
                    (xbase::is_x64_blob_field(area, field1)
                         ? std::string(sql_message(MessageId::SqlselIsABlobItIsWrittenFrom))
                         : std::string(sql_message(MessageId::SqlselABinaryMemoIsWrittenFromA)));
            return false;
        }
        return true;   // the token stays; append_memo_objects stores the bytes
    }
    if (names_bytes) {
        out_code = DiagnosticCode::Unsupported;
        error = area.fields()[static_cast<std::size_t>(field1 - 1)].name +
                sql_message(MessageId::SqlselABinaryParameterIsStoredOnlyAs);
        return false;
    }
    if (memo) {
        // WM-10: the value stays TEXT here. It becomes an object only in
        // append_memo_objects, after every value of the statement has been
        // accepted, so a statement refused on its fifth column leaves no
        // object behind for the first four.
        if (memo_text_is_container(value)) {
            out_code = DiagnosticCode::Unsupported;
            error = area.fields()[static_cast<std::size_t>(field1 - 1)].name +
                    sql_message(MessageId::SqlselTheValueIsAnEngineContainerMinidb);
            return false;
        }
        return true;
    }
    const auto& field = area.fields()[static_cast<std::size_t>(field1 - 1)];
    const char type = static_cast<char>(std::toupper(static_cast<unsigned char>(field.type)));
    if (type == 'N' || type == 'F' || type == 'I' || type == 'B' || type == 'Y') {
        value = trim_generated_numeric(value);
    }
    if (type == 'C' && value.size() > static_cast<std::size_t>(field.length)) {
        out_code = DiagnosticCode::StringTruncation;
        error = sql_message(MessageId::SqlselValueForExceedsItsDeclaredWidth, field.name, std::to_string(field.length));
        return false;
    }
    if (type == 'D') {
        // Owner rulings 2026-12-05 (AIF-177, s9 OW9): in SQL an empty or blank
        // value into a D field is refused 22007, the mirror of the ODBC read
        // side, where D1's default refuses a blank date 22007. First for ODBC,
        // then for CLI SQL too ("i would think we want them consistant"), so
        // SQL behaves the same everywhere. A blank date is written in SQL only
        // by omitting the column. Native xBase commands (REPLACE, CALCWRITE)
        // do not come through here and keep writing blank dates.
        if (value.find_first_not_of(' ') == std::string::npos) {
            out_code = DiagnosticCode::InvalidDatetimeFormat;
            error = field.name + sql_message(MessageId::SqlselAnEmptyValueIsNotADate);
            return false;
        }
        value = iso_date_to_dtos(value);
    } else if (type == 'T') {
        std::string why;
        if (iso_datetime_to_stamp(value, why) == IsoDatetime::Refused) {
            out_code = DiagnosticCode::InvalidDatetimeFormat;
            error = field.name + sql_message(MessageId::SqlselInvalidDatetimeForField, why);
            return false;
        }
    }
    // Owner ruling 2026-12-09: extra decimals ROUND, as the CLI does, and the
    // statement warns 01S07 naming the column (once per column per statement).
    // Recorded, never printed by the CLI unless SET VERBOSE is ON (Derald
    // ruling 2026-12-09: scripts must not change); see try_execute_statement.
    // A T field keeps milliseconds; finer digits round the same way (DQ-0250
    // ruling MS-c).
    bool rounds = (type == 'N' || type == 'F') &&
                  dottalk::fieldstore::numeric_text_rounds(value, static_cast<int>(field.decimals));
    if (type == 'T') {
        std::string stored;
        (void)xbase::fieldcodec::normalize_datetime_text(value, stored, &rounds);
    }
    dottalk::fieldstore::StoreRefusal refusal;
    if (!dottalk::fieldstore::validate_and_normalize(area, field1, value, error, &refusal)) {
        // WM-3e (AIF-177): the shared gate says why. A date or datetime the
        // gate cannot read is 22007; a number that does not fit is 22003;
        // anything else that is not a value of the field's type is 22018.
        using Reason = dottalk::fieldstore::StoreRefusal::Reason;
        if (refusal.type == 'D' || refusal.type == 'T')
            out_code = DiagnosticCode::InvalidDatetimeFormat;
        else if (refusal.reason == Reason::Range)
            out_code = DiagnosticCode::NumericOutOfRange;
        else
            out_code = DiagnosticCode::InvalidCharacterValue;
#ifndef SQLSEL_CORE_ONLY
        if (sql_cli_messages) cli::cmdout::localize_field_error(refusal, error);
#endif
        error = field.name + ": " + error;
        return false;
    }
    if (rounds) {
        if (auto* result = current_dml_result()) {
            const std::string note = sql_message(MessageId::SqlselFractionalTruncation, field.name,
                type == 'T' ? sql_message(MessageId::SqlselMilliseconds)
                            : std::to_string(static_cast<int>(field.decimals)) + sql_message(MessageId::SqlselDecimalPlaceS));
            bool seen = false;
            for (const auto& d : result->diagnostics)
                if (d.code == DiagnosticCode::FractionalTruncation && d.text == note) seen = true;
            if (!seen)
                result->diagnostics.emplace_back(DiagnosticCode::FractionalTruncation, note,
                                                 DiagnosticSeverity::Warning);
        }
    }
    std::string constraint_error;
    if (!dottalk::constraints::validate_field_constraint_for_store(
            area, field1, value, constraint_error)) {
        out_code = DiagnosticCode::ConstraintViolation;
        error = constraint_error;
        return false;
    }
    return true;
}

struct PendingDmlRow {
    std::uint64_t recno = 0;
    std::uint64_t flags = 0;
    std::vector<std::pair<int, std::string>> fields;
    std::set<int> nulls;   // AIF-169 P3b: fields staged as SQL NULL
};

// WM-10: turn every staged memo TEXT of the statement into a new object, and
// the staged value into that object's id. Runs once per statement, after
// every value was accepted and before anything is staged.
bool append_memo_objects(xbase::DbArea& area,
                         std::vector<PendingDmlRow>& rows,
                         std::string& error,
                         DiagnosticCode& code) {
    auto* store = dynamic_cast<dottalk::memo::MemoStore*>(cli_memo::memo_store_for(area));
    for (auto& row : rows) {
        for (auto& [field1, value] : row.fields) {
            if (!field_is_memo(area, field1) || row.nulls.count(field1)) continue;
            const std::string name =
                area.fields()[static_cast<std::size_t>(field1 - 1)].name;
            if (!store || !store->is_open()) {
                code = DiagnosticCode::Unsupported;
                error = name + sql_message(MessageId::SqlselTheTableSMemoStoreIsNot);
                return false;
            }
            // The object this row names now, for an UPDATE: refuse to replace
            // a container, and link the new object to it as its previous
            // version. The record decoder hands an M(8) slot over as the
            // decimal object id (xbase/record_view.cpp).
            std::uint64_t old_id = 0;
            if ((row.flags & dottalk::table::CHANGE_UPDATE) != 0 && row.recno > 0) {
                std::string native;
                try {
                    if (area.gotoRec64(row.recno)) native = area.get(field1);
                } catch (...) {
                    native.clear();
                }
                native = trim(native);
                if (!native.empty()) {
                    try { old_id = std::stoull(native); } catch (...) { old_id = 0; }
                }
                if (old_id != 0) {
                    std::string payload;
                    auto kind = dottalk::memo::MemoPayloadKind::Unknown;
                    if (store->get_payload_id(old_id, payload, &kind)) {
                        if (kind != dottalk::memo::MemoPayloadKind::TextUtf8 &&
                            !field_is_binary_memo(area, field1)) {
                            code = DiagnosticCode::Unsupported;
                            error = name + sql_message(MessageId::SqlselRecordHoldsABinaryMemoObjectSql, std::to_string(row.recno));
                            return false;
                        }
                        if (memo_text_is_container(payload)) {
                            code = DiagnosticCode::Unsupported;
                            error = name + sql_message(MessageId::SqlselRecordHoldsAnEngineContainerMinidbOr, std::to_string(row.recno));
                            return false;
                        }
                    }
                }
            }
            std::uint64_t new_id = 0;
            std::string store_error;
            bool stored = false;
            if (field_is_binary_memo(area, field1)) {
                // WM-10b: the token became bytes only here; a Binary object.
                const std::string* bytes = resolve_byte_value(value);
                if (bytes && xbase::is_x64_blob_field(area, field1)) {
                    // DQ-0084 B2: the BLOB size limit (SET BLOBMAX, B-f), and
                    // zero bytes is the EMPTY BLOB (id 0), not an object.
                    const std::uint64_t limit = xbase::x64_blob_max_bytes();
                    if (bytes->size() > limit) {
                        code = DiagnosticCode::ConstraintViolation;
                        error = name + sql_message(MessageId::SqlselTheBlobValueIsBytesOverThe,
                std::to_string(bytes->size()), std::to_string(limit));
                        return false;
                    }
                    if (bytes->empty()) {
                        value.clear();
                        continue;
                    }
                }
                stored = bytes && store->update_binary_id(old_id, *bytes, new_id, &store_error);
                if (!bytes) store_error = sql_message(MessageId::SqlselTheBinaryParameterIsNotAvailable);
            } else {
                stored = store->update_text_id(old_id, value, new_id, &store_error);
            }
            if (!stored || new_id == 0) {
                code = DiagnosticCode::Internal;
                error = name + sql_message(MessageId::SqlselTheMemoObjectCouldNotBeWritten,
                (store_error.empty() ? std::string() : " (" + store_error + ")"));
                return false;
            }
            value = std::to_string(new_id);
        }
    }
    return true;
}

bool stage_dml_rows_body(xbase::DbArea& area,
                         const std::vector<PendingDmlRow>& rows,
                         std::string& error) {
    // THE `area` PARAMETER IS THE ANSWER NOW, and until 2026-09-11 it was
    // `(void)area;` -- accepted, discarded, and every row staged into
    // state.area0 instead. That was invisible while a transaction could hold
    // exactly one table, because the parameter and the state could not disagree.
    // The moment a second table enlists they can, and the failure mode is rows
    // landing in whichever table enlisted FIRST, with no error anywhere.
    //
    // A caller that has not enlisted is a bug in the caller, not a row to stage
    // somewhere plausible.
    const SqlEnlistment* enlisted = enlistment_for(&area);
    if (!enlisted) {
        error = sql_message(MessageId::SqlselInternalStagedRowsForATableThat);
        return false;
    }
    const int area0 = enlisted->area0;
    auto& buffer = dottalk::table::get_tb(area0);
    // RECORDS, NOT WRITES (WM-4a): with history ON a record written twice holds
    // two entries and still one slot. Counted before anything stages, so this
    // refusal is a statement failure with nothing to undo (OW6).
    std::set<std::uint64_t> new_records;
    for (const auto& row : rows) {
        if (buffer.changes.find(row.recno) == buffer.changes.end()) new_records.insert(row.recno);
    }
    if (buffer.record_count() + new_records.size() > dottalk::table::TableBuffer::kMaxChanges) {
        error = sql_message(MessageId::SqlselTransactionWouldExceedBufferedChangesForCommit,
                std::to_string(dottalk::table::TableBuffer::kMaxChanges), area.filename());
        return false;
    }

    for (const auto& row : rows) {
        if (row.fields.empty()) {
            // Capacity for the whole batch was checked above (record_count +
            // new_records), so add_change skips its per-call re-count.
            const auto priority = buffer.add_change(row.recno, row.flags, nullptr, 0, "",
                                                    false, /*capacity_prechecked=*/true);
            if (priority == 0) { error = sql_message(MessageId::SqlselTableBufferRefusedAChange); return false; }
            dottalk::table::ChangeEntry journal;
            journal.recno = row.recno;
            journal.dirty_flags = row.flags;
            journal.priority = priority;
            if (!dottalk::table::journal_note_change(area0, journal)) {
                error = sql_message(MessageId::SqlselWriteAheadJournalRefusedAChange);
                return false;
            }
            dottalk::table::set_stale(area0, true);
            continue;
        }
        for (const auto& [field1, value] : row.fields) {
            std::uint64_t bits[dottalk::table::kWords]{};
            const int index0 = field1 - 1;
            bits[index0 / 64] |= (std::uint64_t{1} << (index0 % 64));
            const bool make_null = row.nulls.count(field1) != 0;
            const auto priority = buffer.add_change(
                row.recno, row.flags, bits, field1, value, make_null,
                /*capacity_prechecked=*/true);
            if (priority == 0) { error = sql_message(MessageId::SqlselTableBufferRefusedAChange); return false; }
            dottalk::table::ChangeEntry journal;
            journal.recno = row.recno;
            journal.dirty_flags = row.flags;
            journal.priority = priority;
            journal.new_values[field1] = make_null ? std::string{} : value;
            if (make_null) journal.null_fields.insert(field1);
            if (!dottalk::table::journal_note_change(area0, journal)) {
                error = sql_message(MessageId::SqlselWriteAheadJournalRefusedAChange);
                return false;
            }
            dottalk::table::mark_stale_field(area0, field1);
        }
    }
    if (!rows.empty()) dottalk::table::set_dirty(area0, true);
    return true;
}

// THE STATEMENT SAVEPOINT (WM-4b, AIF-177; OW6). Standard SQL: a statement
// that fails has no effect, and the transaction goes on. Before this, any
// staging failure rolled the whole transaction back, so a client that caught
// an error on its 40th INSERT found its 39 earlier rows gone.
//
// A statement stages into ONE table, its target, so the mark is that member's:
// the next write sequence and the redo log's length, read before the first
// write. On failure the buffer drops every entry from the mark on and the log
// is cut back to its length, then `undone` says the transaction is intact.
//
// `undone` stays false, and the caller rolls the transaction back as before,
// when the mark cannot be honoured: the member is not in history mode (its
// entries cannot be told apart), or the log gave no length or refused the cut.
bool stage_dml_rows(xbase::DbArea& area,
                    const std::vector<PendingDmlRow>& rows,
                    std::string& error,
                    bool& undone) {
    undone = false;
    const SqlEnlistment* enlisted = enlistment_for(&area);
    if (!enlisted || enlisted->area0 < 0) return stage_dml_rows_body(area, rows, error);
    const int area0 = enlisted->area0;
    auto& buffer = dottalk::table::get_tb(area0);
    const bool markable = buffer.history_enabled;
    const std::uint64_t mark = buffer.next_priority == 0 ? 1 : buffer.next_priority;
    const bool prior_dirty = dottalk::table::is_dirty(area0);
    const dottalk::table::JournalMark journal_mark = dottalk::table::journal_mark(area0);

    if (stage_dml_rows_body(area, rows, error)) return true;

    if (markable && journal_mark.valid &&
        dottalk::table::journal_truncate_to(area0, journal_mark)) {
        (void)buffer.drop_from(mark);
        dottalk::table::set_dirty(area0, prior_dirty);
        undone = true;
    }
    return false;
}

// RECORD-LEVEL WRITERS (DQ-0161, RL-1). Lock every existing row an UPDATE or
// DELETE is about to stage, BEFORE anything is staged, so a refusal is a
// statement with no effect: the transaction keeps its other work. A row this
// transaction inserted has no record yet and locks nothing (it is appended at
// commit, OI-043 option A). A row another writer holds is refused at once
// (D2, no wait); a row is only retried, briefly, while another writer's commit
// fence is up. Rows this statement newly locked are let go on refusal.
bool lock_dml_rows(xbase::DbArea& area, const std::vector<PendingDmlRow>& rows,
                   std::string& error) {
    SqlEnlistment* enlisted = enlistment_for(&area);
    if (!enlisted || !enlisted->shared || enlisted->area0 < 0) return true;
    if (enlisted->escalated) return true;   // the table is held: no row locks
    const auto& owner = current_dml_context().owner();
    const auto& buffer = dottalk::table::get_tb_const(enlisted->area0);
    std::vector<std::uint64_t> taken;
    auto inserted_here = [&](std::uint64_t rn) {
        for (auto it = buffer.changes.lower_bound(rn);
             it != buffer.changes.end() && it->first == rn; ++it)
            if (it->second.dirty_flags & dottalk::table::CHANGE_INSERT) return true;
        return false;
    };
    auto needs_lock = [&](const PendingDmlRow& row) {
        return row.recno != 0 && !(row.flags & dottalk::table::CHANGE_INSERT) &&
               !inserted_here(row.recno) &&
               !xbase::locks::holds_record_staged(area, row.recno, owner);
    };
    // Escalation is asked BEFORE this statement's rows are locked, so a big
    // statement never makes its row-lock files at all. Refused (another
    // writer holds rows or its intent, or is committing): carry on row by row
    // and ask again once the count has doubled.
    if (enlisted->escalate_at > 0) {
        std::size_t wanted = 0;
        for (const auto& row : rows) if (needs_lock(row)) ++wanted;
        const std::size_t total = enlisted->rows_locked + wanted;
        if (wanted > 0 && total >= enlisted->escalate_at) {
            std::string why;
            if (xbase::locks::try_lock_table_intent(area, owner, &why)) {
                (void)xbase::locks::release_staged_records(area, owner);
                enlisted->escalated = true;
                enlisted->rows_locked = 0;
                return true;
            }
            enlisted->escalate_at = total * 2;
        }
    }
    for (const auto& row : rows) {
        if (!needs_lock(row)) continue;
        std::string why;
        auto r = xbase::locks::try_lock_record_staged(area, row.recno, owner, &why);
        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::milliseconds(xbase::locks::write_wait_ms());
        while (r == xbase::locks::StageLockResult::Busy &&
               std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            r = xbase::locks::try_lock_record_staged(area, row.recno, owner, &why);
        }
        if (r == xbase::locks::StageLockResult::Locked) {
            taken.push_back(row.recno);
            ++enlisted->rows_locked;
            continue;
        }
        for (const auto rn : taken) {
            std::string ignored;
            if (xbase::locks::unlock_record_staged(area, rn, owner, &ignored) &&
                enlisted->rows_locked > 0) --enlisted->rows_locked;
        }
        error = sql_message(MessageId::SqlselRecordIsBeingChangedByAnotherTransaction,
                std::to_string(row.recno), (why.empty() ? std::string() : " (" + why + ")"));
        return false;
    }
    return true;
}

// The refusal for a row-lock clash (RL-1): this statement only.
void refuse_locked_statement(const char* verb, bool implicit_scope, const std::string& error) {
    if (implicit_scope) rollback_sql_transaction(error.c_str());
    dml_error(DiagnosticCode::RowLocked) << sql_message(MessageId::SqlselRefused, verb, error);
    if (!implicit_scope)
        dml_info() << sql_message(MessageId::SqlselTheStatementHadNoEffectTheTransaction);
}

// The refusal for a statement whose staging failed. In an explicit
// transaction whose savepoint held, the transaction stays open and says so;
// otherwise it is rolled back, which is the whole scope for an autocommit.
// DQ-0051 (owner 2026-12-17: writes are checked only before COMMIT applies
// anything). Asked once, after the statement has read its rows and before it
// writes a memo object or stages a row: a stopped statement has no effect.
// Its reads may have ended early (the flag is sticky), so it must not go on.
// An explicit transaction stays open, as for any refused statement.
bool refuse_if_stopped(const char* verb, bool implicit_scope) {
    if (!sqlsel::interrupt::check_now() && sqlsel::interrupt::stopped() == sqlsel::interrupt::Reason::None)
        return false;
    const std::string why = sqlsel::interrupt::message(sqlsel::interrupt::stopped());
    if (implicit_scope) rollback_sql_transaction(why.c_str());
    dml_error(DiagnosticCode::Canceled) << sql_message(MessageId::SqlselRefused, verb, why);
    if (!implicit_scope) dml_info() << sql_message(MessageId::SqlselTheStatementHadNoEffectTheTransaction);
    return true;
}

// dml_result's question, asked with the rows locked and nothing staged yet.
bool refuse_if_objected(const char* verb, bool implicit_scope, const std::vector<PendingDmlRow>& changes) {
    if (!g_dml_objection || !*g_dml_objection || changes.empty()) return false;
    const std::string why = (*g_dml_objection)();
    if (why.empty()) return false;
    refuse_locked_statement(verb, implicit_scope, why);
    return true;
}

void refuse_staged_statement(const char* verb, bool implicit_scope, bool undone,
                             DiagnosticCode code, const std::string& error) {
    if (implicit_scope || !undone) rollback_sql_transaction(error.c_str());
    dml_error(code) << sql_message(MessageId::SqlselRefused, verb, error);
    if (!implicit_scope && undone) {
        dml_info() << sql_message(MessageId::SqlselTheStatementWasUndoneTheTransactionIs);
    }
}

// Gives each row that WHERE keeps to `use`, with the memos that WHERE and SET name
// read (DQ-0466): those of SET only for a row that is kept. `use` returns false to
// stop. False with `error` and `code` set: WHERE failed, or a memo could not be read.
bool plan_dml_rows(const std::vector<dottalk::TupleRow>& rows, const DmlRowFilter& filter,
                   std::string& error, DiagnosticCode& code,
                   const std::function<bool(const dottalk::TupleRow&, std::uint64_t)>& use) {
    dottalk::exprglue::TupleViewContext view;   // PERF-1a
    std::set<int> only_set;
    std::set_difference(filter.set_memos.begin(), filter.set_memos.end(), filter.where_memos.begin(),
                        filter.where_memos.end(), std::inserter(only_set, only_set.end()));
    const bool memos = !filter.where_memos.empty() || !filter.set_memos.empty();
    dottalk::TupleRow read;
    for (const auto& stored : rows) {
        const std::uint64_t recno = stored.fragments.empty() ? 0 : stored.fragments.front().recno;
        const bool decided = filter.decided.count(recno) != 0;
        if (memos) read = stored;
        const dottalk::TupleRow& row = memos ? read : stored;
        try {
            if (!decided) {
                read_memos(*filter.area, filter.where_memos, read);
                const auto verdict = evaluate_tuple_predicate(filter.where, row, view);
                if (verdict.state == PredicateState::Error) {
                    error = verdict.error;
                    code = DiagnosticCode::Evaluation;
                    return false;
                }
                if (verdict.state != PredicateState::True) continue;
            }
            read_memos(*filter.area, decided ? filter.set_memos : only_set, read);
        } catch (const std::exception& ex) {
            error = ex.what();
            code = DiagnosticCode::Internal;
            return false;
        }
        if (!use(row, recno)) return false;
    }
    return true;
}

bool materialize_dml_source(const TableRef& table,
                            const dottalk::expr::Expr* where,
                            std::vector<dottalk::TupleRow>& rows,
                            std::string& error,
                            DmlRowFilter& filter) {
    const auto columns = join_source_columns(table);
    auto execution = dml_execution();
    // WM-5: materialize_join_source now folds this transaction's staged rows
    // in itself (overlay_staged_rows, below), for SELECT as well as for DML.
    // INDEX-DRIVEN WHERE (2026-12-11): a seekable WHERE reads only the tag's
    // candidates and this transaction's staged records; the caller's full
    // WHERE still decides every row.
    // B1: WHERE is decided while reading (DmlRowFilter, above).
    filter.where = where;
    filter.area = table.area;
    filter.staged = staged_recnos(table.area);
    std::sort(filter.staged.begin(), filter.staged.end());
    WhereSeek seek;
    bool ok = false;
    try {
        ok = materialize_where_source(execution, table, columns, where, rows, error, seek, &filter);
    } catch (const std::exception& ex) {   // a row or memo that cannot be read (DQ-0466)
        error = ex.what();
        return false;
    }
    report_where_seek(execution, seek);
    return ok;
}

// OI-101: with row locks an UPDATE or DELETE reads its rows BEFORE it holds
// them, so another connection can commit in between, and the statement would
// write values worked out from a row that is gone. Called once lock_dml_rows
// holds the rows: reads the same records again and folds in this transaction's
// staged rows. True when anything differs; `rows` then holds what stands now,
// without the records deleted meanwhile, and the caller decides WHERE and the
// values again. A record that matches only since then is not looked for: the
// statement did not lock it. Under a table lock the first read still stands.
// A statement that reads memos always decides again: the rows compared here hold
// object numbers, and an older memo file can change a text under its number.
// True with `error` set: a row or memo could not be read.
bool reread_locked_rows(const TableRef& table, std::vector<dottalk::TupleRow>& rows, const DmlRowFilter& filter,
                        std::string& error) try {
    const SqlEnlistment* enlisted = enlistment_for(table.area);
    if (!enlisted || !enlisted->shared || rows.empty()) return false;
    const auto recno_of = [](const dottalk::TupleRow& row) {
        return row.fragments.empty() ? std::uint64_t{0} : row.fragments.front().recno;
    };
    const auto columns = join_source_columns(table);
    auto execution = dml_execution();
    const std::uint64_t count = static_cast<std::uint64_t>(table.area->recCount64());
    std::unordered_set<std::uint64_t> wanted;
    std::vector<dottalk::TupleRow> now;
    now.reserve(rows.size());
    {
        SourceRowReader reader(execution, *table.area);
        for (const auto& before : rows) {
            const std::uint64_t recno = recno_of(before);
            wanted.insert(recno);
            if (recno < 1 || recno > count) continue;   // a staged insert: the overlay adds it
            std::vector<std::string> values;
            std::vector<bool> nulls;
            if (!reader.read_at(recno, values, &nulls) || table.area->isDeleted()) continue;
            dottalk::TupleRow row;
            row.columns = columns;
            row.values = std::move(values);
            row.cell_kinds = kinds_from_nulls(nulls, row.values.size());
            row.fragments = before.fragments;
            now.push_back(std::move(row));
        }
    }
    overlay_staged_rows(execution, table, columns, now, rows.size() == 1 ? recno_of(rows.front()) : 0);
    now.erase(std::remove_if(now.begin(), now.end(),
                             [&](const dottalk::TupleRow& row) { return wanted.count(recno_of(row)) == 0; }),
              now.end());
    const bool same = filter.where_memos.empty() && filter.set_memos.empty() && now.size() == rows.size() &&
        std::equal(now.begin(), now.end(), rows.begin(),
                   [&](const dottalk::TupleRow& a, const dottalk::TupleRow& b) {
                       return recno_of(a) == recno_of(b) && a.values == b.values && a.cell_kinds == b.cell_kinds;
                   });
    if (same) return false;
    rows = std::move(now);
    return true;
} catch (const std::exception& ex) {
    error = ex.what();
    return true;
}

std::vector<std::uint64_t> staged_recnos(const xbase::DbArea* area) {
    std::vector<std::uint64_t> out;
    const SqlEnlistment* enlisted = area ? enlistment_for(area) : nullptr;
    if (!enlisted || enlisted->area0 < 0) return out;
    const auto& changes = dottalk::table::get_tb_const(enlisted->area0).changes;
    for (auto it = changes.begin(); it != changes.end(); it = changes.upper_bound(it->first))
        out.push_back(it->first);
    return out;
}

bool transaction_adds(const xbase::DbArea& area, std::uint64_t recno) {
    const SqlEnlistment* enlisted = enlistment_for(&area);
    dottalk::table::ChangeEntry change;
    return enlisted && enlisted->area0 >= 0 && dottalk::table::get_tb_const(enlisted->area0).fold_record(recno, change) &&
           (change.dirty_flags & dottalk::table::CHANGE_INSERT);
}

std::uint64_t transaction_last_new_row(const xbase::DbArea& area) {
    const SqlEnlistment* enlisted = enlistment_for(&area);
    if (!enlisted || enlisted->area0 < 0) return 0;
    const auto& changes = dottalk::table::get_tb_const(enlisted->area0).changes;
    for (auto it = changes.rbegin(); it != changes.rend(); ++it)
        if (it->second.dirty_flags & dottalk::table::CHANGE_INSERT) return it->first;
    return 0;
}

std::vector<xbase::DbArea*> transaction_tables() {
    std::vector<xbase::DbArea*> out;
    for (const auto& m : sql_transaction_state().members) out.push_back(m.area);
    return out;
}

bool table_has_staged_changes(const xbase::DbArea* area) {
    const SqlEnlistment* enlisted = area ? enlistment_for(area) : nullptr;
    return enlisted && enlisted->area0 >= 0 &&
           !dottalk::table::get_tb_const(enlisted->area0).empty();
}

void overlay_staged_rows(QueryExecution& execution, const TableRef& table,
                         const dottalk::TupleColumns& columns,
                         std::vector<dottalk::TupleRow>& rows, std::uint64_t only) {
    // READ-YOUR-OWN-WRITES, PER TABLE. This used to ask whether the ONE
    // enlisted area was this one. With N enlisted it has to ask which -- and a
    // table that is not enlisted has no staged changes to fold in, which is the
    // same answer the single-table form gave.
    const SqlEnlistment* enlisted = enlistment_for(table.area);
    if (!enlisted || enlisted->area0 < 0) return;
    // A staged value is in stored form. A host that decodes what it reads
    // (the driver) decodes it the same way, so a staged cell and a read cell
    // in one result look alike.
    const auto decoded = [&](int field1, const std::string& value) {
        if (execution.writes) return value;   // read_memos()
        if (execution.cli)
            return stored_in_memo_file(*table.area, field1) ? stored_cell_value(execution, *table.area, field1, value) : value;
        if (!execution.context.decode_field) return value;
        return execution.context.decode_field(*table.area, field1, value);
    };

    // WM-4b: a record can hold several entries (history ON), so each is read
    // through fold_record, the merge COMMIT applies.
    const auto& buffer = dottalk::table::get_tb_const(enlisted->area0);
    const auto& changes = buffer.changes;
    std::vector<dottalk::TupleRow> visible;
    visible.reserve(rows.size() + changes.size());
    for (auto row : rows) {
        const std::uint64_t recno = row.fragments.empty() ? 0 : row.fragments.front().recno;
        dottalk::table::ChangeEntry change;
        if (buffer.fold_record(recno, change)) {
            if (change.dirty_flags & dottalk::table::CHANGE_DELETE) continue;
            for (const auto& [field1, value] : change.new_values) {
                if (field1 > 0 && static_cast<std::size_t>(field1) <= row.values.size()) {
                    row.values[static_cast<std::size_t>(field1 - 1)] =
                        change.is_null(field1) ? std::string{} : decoded(field1, value);
                    // A buffered write decides the cell's kind: a value replaces
                    // a stored NULL (P3a), a staged NULL makes it NULL (P3b).
                    if (static_cast<std::size_t>(field1) <= row.cell_kinds.size()) {
                        row.cell_kinds[static_cast<std::size_t>(field1 - 1)] =
                            change.is_null(field1) ? dottalk::TupleCellKind::Null
                                                   : dottalk::TupleCellKind::Present;
                    }
                }
            }
        }
        visible.push_back(std::move(row));
    }
    for (auto it = only ? changes.find(only) : changes.begin(); it != changes.end();
         it = only ? changes.end() : changes.upper_bound(it->first)) {
        const std::uint64_t recno = it->first;
        dottalk::table::ChangeEntry change;
        (void)buffer.fold_record(recno, change);
        if (!(change.dirty_flags & dottalk::table::CHANGE_INSERT) ||
            (change.dirty_flags & dottalk::table::CHANGE_DELETE)) continue;
        dottalk::TupleRow row;
        row.columns = columns;
        row.values.assign(columns.size(), std::string{});
        row.cell_kinds.assign(columns.size(), dottalk::TupleCellKind::Present);
        row.fragments.push_back({-1, recno, dottalk::TupleSourceKind::DBF,
                                 false, "SQLSEL:" + table.alias + ":buffer"});
        for (const auto& [field1, value] : change.new_values) {
            if (field1 > 0 && static_cast<std::size_t>(field1) <= row.values.size()) {
                row.values[static_cast<std::size_t>(field1 - 1)] =
                    change.is_null(field1) ? std::string{} : decoded(field1, value);
                if (change.is_null(field1)) {
                    row.cell_kinds[static_cast<std::size_t>(field1 - 1)] =
                        dottalk::TupleCellKind::Null;
                }
            }
        }
        visible.push_back(std::move(row));
    }
    rows = std::move(visible);
}

bool finish_dml_statement(bool implicit_scope,
                          const char* verb,
                          std::size_t affected) {
    if (!implicit_scope) {
        dml_note_affected(affected);
        dml_info() << sql_message(MessageId::SqlselStagedRowSInTheActiveTransaction, verb, affected);
        return true;
    }
    std::string error;
    DiagnosticCode commit_code = DiagnosticCode::Internal;
    if (!commit_sql_transaction(error, &commit_code)) {
        // DQ-0149 K3: a constraint refusal (a repeated key, a REQUIRED field)
        // ends an autocommit statement, as in SQL: the statement's changes are
        // rolled back and the next statement runs. Nothing was written.
        if (commit_code == DiagnosticCode::ConstraintViolation) {
            if (sql_transaction_state().active) rollback_sql_transaction();
            // The commit's own text offers COMMIT/ROLLBACK for a held
            // transaction; this one is gone, so that advice is cut.
            if (const auto held = error.find(sql_message(MessageId::SqlselTransactionHeld)); held != std::string::npos)
                error.erase(held);
            dml_error(commit_code) << sql_message(MessageId::SqlselRefusedTheStatementWasRolledBack, verb, error);
            return true;
        }
        dml_error(commit_code) << sql_message(MessageId::SqlselCommitFailed, verb, error);
        // AIF-177: name the held scope, so the refusal the NEXT DML meets is
        // not the first the user hears of it.
        auto& state = sql_transaction_state();
        if (state.active) {
            state.held_after_failed_autocommit = true;
            dml_info() << sql_message(MessageId::SqlselTheFailedAutocommitIsHeldOpenFurther);
        }
        return true;
    }
    dml_note_affected(affected);
    dml_info() << sql_message(MessageId::SqlselAffectedRowSCommittedThroughTableBuffer, verb, affected);
    return true;
}

bool prepare_dml_table(const TableRef& table,
                       bool& implicit_scope,
                       DmlPreparationError& failure) {
    failure = {};
    auto& error = failure.message;
    auto& state = sql_transaction_state();
    // AIF-177: never join a scope held open by a refused autocommit. Refusing
    // (not auto-retrying, not discarding) keeps the held work intact and puts
    // the decision with the user, who alone knows whether to retry it.
    if (state.active && state.held_after_failed_autocommit) {
        failure.code = DiagnosticCode::TransactionState;
        error = held_autocommit_refusal();
        return false;
    }
    implicit_scope = !state.active;
    if (implicit_scope && !begin_dml_scope(false, error)) return false;
    if (!enlist_sql_transaction(*table.area, failure)) {
        if (implicit_scope) {
            release_sql_transaction(false);
        } else if (failure.code == DiagnosticCode::LockConflict && state.active &&
                   current_dml_context().on_commit_failure ==
                       DmlContext::CommitFailure::RollBack) {
            // WM-4c (OW5, ruling D2): in a manual transaction a refused
            // enlistment lock is 40001, and 40001 means rolled back.
            rollback_sql_transaction();
            failure.message += sql_message(MessageId::SqlselTheTransactionWasRolledBack);
        }
        return false;
    }
    return true;
}

bool execute_insert_statement(const std::string& statement) {
    const std::string body0 = after_leading_word(statement);
    if (leading_word(body0) != "INTO") {
        dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselInsertRequiresIntoTableFieldsValues);
        return true;
    }
    const std::string body = after_leading_word(body0);
    const std::size_t values_pos = find_kw(body, "VALUES");
    if (values_pos == std::string::npos) {
        dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselInsertRequiresAValuesClause);
        return true;
    }
    const std::string target = trim(body.substr(0, values_pos));
    const std::size_t open = target.find('(');
    const std::size_t close = target.rfind(')');
    if (open == std::string::npos || close == std::string::npos || close < open ||
        !trim(target.substr(close + 1)).empty()) {
        dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselInsertRequiresAnExplicitParenthesizedFieldList);
        return true;
    }
    TableRef table;
    std::string error;
    DiagnosticCode error_code = DiagnosticCode::Internal;
    if (!parse_table_ref(trim(target.substr(0, open)), table, error) ||
        up(table.name) != up(table.alias)) {
        dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselInsertTargetMustBeOneUnaliasedTable);
        return true;
    }
    table.area = dml_resolve_table(table.name);
    if (!table.area) {
        if (dml_refuse_view(table.name)) return true;
        dml_error(DiagnosticCode::UnknownTable) << sql_message(MessageId::SqlselTableIsNotOpenInTheCurrent, table.name);
        return true;
    }

    const std::vector<std::string> names = split_csv(target.substr(open + 1, close - open - 1));
    if (names.empty()) {
        dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselInsertFieldListIsEmpty);
        return true;
    }
    std::vector<int> fields;
    for (const auto& name : names) {
        if (!is_identifier(name)) {
            dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselInsertFieldIsNotAnIdentifier, name);
            return true;
        }
        const auto index = field_index_ci(*table.area, name);
        if (!index) {
            dml_error(DiagnosticCode::UnknownColumn) << sql_message(MessageId::SqlselInsertColumnWasNotFound, name);
            return true;
        }
        const int field1 = static_cast<int>(*index) + 1;
        if (std::find(fields.begin(), fields.end(), field1) != fields.end()) {
            dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselInsertColumnAppearsMoreThanOnce, name);
            return true;
        }
        fields.push_back(field1);
    }
    std::vector<std::string> groups;
    if (!split_value_groups(trim(body.substr(values_pos + 6)), groups, error)) {
        dml_error(DiagnosticCode::Syntax) << "SQLSEL: " << error << ".\n";
        return true;
    }

    bool implicit_scope = false;
    DmlPreparationError preparation_error;
    if (!prepare_dml_table(table, implicit_scope, preparation_error)) {
        dml_error(preparation_error.code) << sql_message(MessageId::SqlselInsertRefused, preparation_error.message);
        if (preparation_error.diagnostic)
            dml_record(preparation_error.diagnostic->code, preparation_error.diagnostic->text);
        return true;
    }
    const auto restore = dml_restore_cursors();
    dottalk::TupleRow empty_row;
    std::vector<PendingDmlRow> changes;
    // THE KEY RULE MOVED, IT DID NOT CHANGE (OI-043, 2026-09-20). These four
    // lines were the only producer of a staged-insert buffer key until the
    // legacy bare INSERT verb became a buffered citizen. Two copies of the rule
    // that decides record identity is the shape this tree keeps consolidating,
    // so it is one function now and this call is the same arithmetic.
    std::uint64_t next_recno = dottalk::table::next_insert_key(
        dml_context_area_index(*table.area), table.area->recCount64());
    const auto new_row_rules = dottalk::newrow::Rules::load(*table.area);   // AIF-184 RD1
    for (const auto& group : groups) {
        const auto expressions = split_csv(group);
        if (expressions.size() != fields.size()) {
            error = sql_message(MessageId::SqlselInsertFieldValueCountsDiffer);
            error_code = DiagnosticCode::Syntax;
            break;
        }
        PendingDmlRow change;
        change.recno = next_recno++;
        change.flags = dottalk::table::CHANGE_INSERT;
        std::set<int> given;
        for (std::size_t i = 0; i < fields.size(); ++i) {
            // VALUES (..., DEFAULT, ...): as if the column were not named.
            if (up(trim(expressions[i])) == "DEFAULT") continue;
            given.insert(fields[i]);
            std::string value;
            bool is_null = false;
            if (!evaluate_store_expression(
                    expressions[i], empty_row, *table.area, fields[i], value, is_null,
                    error, &error_code)) break;
            if (is_null) change.nulls.insert(fields[i]);
            change.fields.push_back({fields[i], std::move(value)});
        }
        if (!error.empty()) break;
        // AIF-184 RD1: a column with no value gets its DEFAULT, then every
        // REQUIRED column must have a value. Asked here, not only at COMMIT, so
        // the refusal is this statement's and the transaction goes on.
        if (new_row_rules.any()) {
            dottalk::newrow::Row row;
            row.nulls = change.nulls;
            for (const auto& [field1, value] : change.fields)
                if (change.nulls.count(field1) == 0) row.values[field1] = value;
            std::vector<int> filled;
            if (!new_row_rules.complete(row, filled, error)) {
                error_code = DiagnosticCode::ConstraintViolation;
                break;
            }
            for (const int field1 : filled) {
                given.insert(field1);
                change.fields.push_back({field1, row.values[field1]});
            }
        }
        // R2 (owner 2026-11-28): a NULLABLE column the INSERT does not name is
        // NULL, as in SQL. A column not declared NULL stays blank, as before,
        // and native APPEND BLANK is untouched.
        for (int field1 = 1; field1 <= table.area->fieldCount(); ++field1) {
            if (given.count(field1) != 0) continue;
            bool nullable = false;
            try { nullable = table.area->fieldIsNullable(field1); } catch (...) {}
            if (!nullable) continue;
            change.nulls.insert(field1);
            change.fields.push_back({field1, std::string{}});
        }
        changes.push_back(std::move(change));
    }
    if (refuse_if_stopped("INSERT", implicit_scope)) return true;   // DQ-0051
    if (!error.empty()) {
        if (implicit_scope) rollback_sql_transaction(error.c_str());
        dml_error(error_code) << sql_message(MessageId::SqlselInsertRefused, error);
        return true;
    }
    // WM-10: memo texts become objects only now, after every value passed.
    if (!append_memo_objects(*table.area, changes, error, error_code)) {
        if (implicit_scope) rollback_sql_transaction(error.c_str());
        dml_error(error_code) << sql_message(MessageId::SqlselInsertRefused, error);
        return true;
    }
    bool undone = false;
    if (!stage_dml_rows(*table.area, changes, error, undone)) {
        refuse_staged_statement("INSERT", implicit_scope, undone, error_code, error);
        return true;
    }
    return finish_dml_statement(implicit_scope, "INSERT", changes.size());
}

struct UpdatePlan {
    int field1 = 0;
    std::string field_name;
    std::string expression;
};

bool execute_update_statement(const std::string& statement) {
    const std::string body = after_leading_word(statement);
    const std::size_t set_pos = find_kw(body, "SET");
    const std::size_t where_pos = find_kw(body, "WHERE");
    if (set_pos == std::string::npos || where_pos == std::string::npos || where_pos < set_pos) {
        dml_error(where_pos == std::string::npos ? DiagnosticCode::Unsupported : DiagnosticCode::Syntax)
            << sql_message(MessageId::SqlselUpdateRequiresSetAssignmentsAndAnExplicit);
        return true;
    }
    TableRef table;
    std::string error;
    DiagnosticCode error_code = DiagnosticCode::Internal;
    if (!parse_table_ref(trim(body.substr(0, set_pos)), table, error)) {
        dml_error(DiagnosticCode::Syntax) << "SQLSEL: UPDATE " << error << ".\n";
        return true;
    }
    table.area = dml_resolve_table(table.name);
    if (!table.area) {
        if (dml_refuse_view(table.name)) return true;
        dml_error(DiagnosticCode::UnknownTable) << sql_message(MessageId::SqlselTableIsNotOpenInTheCurrent, table.name);
        return true;
    }
    const std::string predicate_text = trim(body.substr(where_pos + 5));
    if (predicate_text.empty()) {
        dml_error(DiagnosticCode::Unsupported) << sql_message(MessageId::SqlselUpdateRequiresANonEmptyWherePredicate);
        return true;
    }
    auto predicate = dottalk::expr::compile_where(predicate_text);
    if (!predicate) {
        dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselCouldNotCompileUpdateWhere, predicate.error);
        return true;
    }
    std::vector<UpdatePlan> plans;
    for (const auto& assignment : split_csv(
             body.substr(set_pos + 3, where_pos - (set_pos + 3)))) {
        const std::size_t equals = top_level_equal(assignment);
        if (equals == std::string::npos) {
            dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselUpdateAssignmentNeeds, assignment);
            return true;
        }
        std::string name = trim(assignment.substr(0, equals));
        const std::size_t dot = name.find('.');
        if (dot != std::string::npos) {
            if (!qualifier_matches(table, name.substr(0, dot))) {
                dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselUpdateQualifierDoesNotNameTheTarget, name.substr(0, dot));
                return true;
            }
            name = name.substr(dot + 1);
        }
        const auto index = field_index_ci(*table.area, name);
        if (!index) {
            dml_error(DiagnosticCode::UnknownColumn) << sql_message(MessageId::SqlselUpdateColumnWasNotFound, name);
            return true;
        }
        const int field1 = static_cast<int>(*index) + 1;
        if (std::any_of(plans.begin(), plans.end(),
                        [field1](const UpdatePlan& p) { return p.field1 == field1; })) {
            dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselUpdateColumnAppearsMoreThanOnce, name);
            return true;
        }
        const std::string expression = trim(assignment.substr(equals + 1));
        if (expression.empty()) {
            dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselUpdateValueForIsEmpty, name);
            return true;
        }
        plans.push_back({field1, name, expression});
    }
    if (plans.empty()) {
        dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselUpdateAssignmentListIsEmpty);
        return true;
    }

    bool implicit_scope = false;
    DmlPreparationError preparation_error;
    if (!prepare_dml_table(table, implicit_scope, preparation_error)) {
        dml_error(preparation_error.code) << sql_message(MessageId::SqlselUpdateRefused, preparation_error.message);
        if (preparation_error.diagnostic)
            dml_record(preparation_error.diagnostic->code, preparation_error.diagnostic->text);
        return true;
    }
    const auto restore = dml_restore_cursors();
    std::vector<dottalk::TupleRow> rows;
    DmlRowFilter filter;   // B1: rows the WHERE cannot match are never kept
    filter.where_memos = memo_fields_of(*table.area, predicate.program.get());
    for (const auto& plan : plans)   // one that does not compile is refused below
        if (auto value = dottalk::expr::compile_where(plan.expression))
            filter.set_memos.merge(memo_fields_of(*table.area, value.program.get()));
    if (!materialize_dml_source(table, predicate.program.get(), rows, error, filter)) {
        if (implicit_scope) rollback_sql_transaction(error.c_str());
        dml_error(error_code) << sql_message(MessageId::SqlselUpdateRefused, error);
        return true;
    }
    std::vector<PendingDmlRow> changes;
    const auto plan_changes = [&] {
        plan_dml_rows(rows, filter, error, error_code, [&](const dottalk::TupleRow& row, std::uint64_t recno) {
            PendingDmlRow change;
            change.recno = recno;
            change.flags = dottalk::table::CHANGE_UPDATE;
            for (const auto& plan : plans) {
                std::string value;
                bool is_null = false;
                if (!evaluate_store_expression(
                        plan.expression, row, *table.area, plan.field1, value, is_null,
                        error, &error_code)) break;
                if (is_null) {
                    // AIF-184 RD2: a NULL is asked as an empty value, the question
                    // REPLACE <field> WITH NULL asks, so REQUIRED refuses it.
                    if (!dottalk::constraints::validate_field_constraint_for_store(
                            *table.area, plan.field1, std::string(), error)) {
                        error_code = DiagnosticCode::ConstraintViolation;
                        break;
                    }
                    change.nulls.insert(plan.field1);
                }
                change.fields.push_back({plan.field1, std::move(value)});
            }
            if (!error.empty()) return false;
            changes.push_back(std::move(change));
            return true;
        });
    };
    plan_changes();
    if (refuse_if_stopped("UPDATE", implicit_scope)) return true;   // DQ-0051
    if (!error.empty()) {
        if (implicit_scope) rollback_sql_transaction(error.c_str());
        dml_error(error_code) << sql_message(MessageId::SqlselUpdateRefused, error);
        return true;
    }
    if (!lock_dml_rows(*table.area, changes, error)) {   // DQ-0161, RL-1
        refuse_locked_statement("UPDATE", implicit_scope, error);
        return true;
    }
    if (reread_locked_rows(table, rows, filter, error)) {   // OI-101
        changes.clear();
        filter.decided.clear();
        if (error.empty()) plan_changes();
        if (refuse_if_stopped("UPDATE", implicit_scope)) return true;
        if (!error.empty()) {
            if (implicit_scope) rollback_sql_transaction(error.c_str());
            dml_error(error_code) << "SQLSEL: UPDATE refused -- " << error << ".\n";
            return true;
        }
    }
    if (refuse_if_objected("UPDATE", implicit_scope, changes)) return true;
    // WM-10: memo texts become objects only now, after every value passed.
    if (!append_memo_objects(*table.area, changes, error, error_code)) {
        if (implicit_scope) rollback_sql_transaction(error.c_str());
        dml_error(error_code) << sql_message(MessageId::SqlselUpdateRefused, error);
        return true;
    }
    bool undone = false;
    if (!stage_dml_rows(*table.area, changes, error, undone)) {
        refuse_staged_statement("UPDATE", implicit_scope, undone, error_code, error);
        return true;
    }
    return finish_dml_statement(implicit_scope, "UPDATE", changes.size());
}

bool execute_delete_statement(const std::string& statement) {
    const std::string body0 = after_leading_word(statement);
    if (leading_word(body0) != "FROM") {
        dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselDeleteRequiresFromTableWherePredicate);
        return true;
    }
    const std::string body = after_leading_word(body0);
    const std::size_t where_pos = find_kw(body, "WHERE");
    if (where_pos == std::string::npos) {
        dml_error(DiagnosticCode::Unsupported) << sql_message(MessageId::SqlselDeleteWithoutWhereIsRefused);
        return true;
    }
    TableRef table;
    std::string error;
    DiagnosticCode error_code = DiagnosticCode::Internal;
    if (!parse_table_ref(trim(body.substr(0, where_pos)), table, error)) {
        dml_error(DiagnosticCode::Syntax) << "SQLSEL: DELETE " << error << ".\n";
        return true;
    }
    table.area = dml_resolve_table(table.name);
    if (!table.area) {
        if (dml_refuse_view(table.name)) return true;
        dml_error(DiagnosticCode::UnknownTable) << sql_message(MessageId::SqlselTableIsNotOpenInTheCurrent, table.name);
        return true;
    }
    const std::string predicate_text = trim(body.substr(where_pos + 5));
    auto predicate = dottalk::expr::compile_where(predicate_text);
    if (!predicate) {
        dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselCouldNotCompileDeleteWhere, predicate.error);
        return true;
    }
    bool implicit_scope = false;
    DmlPreparationError preparation_error;
    if (!prepare_dml_table(table, implicit_scope, preparation_error)) {
        dml_error(preparation_error.code) << sql_message(MessageId::SqlselDeleteRefused, preparation_error.message);
        if (preparation_error.diagnostic)
            dml_record(preparation_error.diagnostic->code, preparation_error.diagnostic->text);
        return true;
    }
    const auto restore = dml_restore_cursors();
    std::vector<dottalk::TupleRow> rows;
    DmlRowFilter filter;   // B1: rows the WHERE cannot match are never kept
    filter.where_memos = memo_fields_of(*table.area, predicate.program.get());
    if (!materialize_dml_source(table, predicate.program.get(), rows, error, filter)) {
        if (implicit_scope) rollback_sql_transaction(error.c_str());
        dml_error(error_code) << sql_message(MessageId::SqlselDeleteRefused, error);
        return true;
    }
    std::vector<PendingDmlRow> changes;
    const auto plan_changes = [&] {
        plan_dml_rows(rows, filter, error, error_code, [&](const dottalk::TupleRow&, std::uint64_t recno) {
            changes.push_back({recno, dottalk::table::CHANGE_DELETE, {}, {}});
            return true;
        });
    };
    plan_changes();
    if (refuse_if_stopped("DELETE", implicit_scope)) return true;   // DQ-0051
    if (!error.empty()) {
        if (implicit_scope) rollback_sql_transaction(error.c_str());
        dml_error(error_code) << sql_message(MessageId::SqlselDeleteRefused, error);
        return true;
    }
    if (!lock_dml_rows(*table.area, changes, error)) {   // DQ-0161, RL-1
        refuse_locked_statement("DELETE", implicit_scope, error);
        return true;
    }
    if (reread_locked_rows(table, rows, filter, error)) {   // OI-101
        changes.clear();
        filter.decided.clear();
        if (error.empty()) plan_changes();
        if (refuse_if_stopped("DELETE", implicit_scope)) return true;
        if (!error.empty()) {
            if (implicit_scope) rollback_sql_transaction(error.c_str());
            dml_error(error_code) << "SQLSEL: DELETE refused -- " << error << ".\n";
            return true;
        }
    }
    if (refuse_if_objected("DELETE", implicit_scope, changes)) return true;
    bool undone = false;
    if (!stage_dml_rows(*table.area, changes, error, undone)) {
        refuse_staged_statement("DELETE", implicit_scope, undone, error_code, error);
        return true;
    }
    return finish_dml_statement(implicit_scope, "DELETE", changes.size());
}

// (end of the shared DML block)

// DQ-0084 B2 (ruling B-h): the upper-cased names of the BLOB (x64 W) fields
// of every table the statement names, then the refusal for a use SQL does not
// give a BLOB (compare, sort, group, DISTINCT, expression). "" = allowed.
// Known limit: a same-named non-BLOB column of another table in the same
// statement is refused too (the check is by name, before binding).
template <typename Resolve>
std::string blob_guard(const std::string& statement, Resolve resolve) {
    std::unordered_set<std::string> blob_names;
    for (const std::string& name : blobsql::statement_tables(statement)) {
        xbase::DbArea* area = nullptr;
        try { area = resolve(name); } catch (...) { area = nullptr; }
        if (!area) continue;
        const auto& fields = area->fields();
        for (std::size_t i = 0; i < fields.size(); ++i)
            if (xbase::is_blob_field(*area, static_cast<int>(i) + 1))
                blob_names.insert(up(fields[i].name));
    }
    return blobsql::blob_use_refusal(statement, blob_names);
}

// ISO datetime value functions (owner "yes to time/date", 2026-12-18 PT):
// CURRENT_DATE, CURRENT_TIME, CURRENT_TIMESTAMP, LOCALTIME, LOCALTIMESTAMP are
// written without parentheses in ISO SQL and were read as column names here.
// Each bare word (outside quotes, not a qualified name, not followed by '(')
// becomes the engine function that already means it, read once per statement
// by the C0e clock pin. ISO's split is kept: CURRENT_TIME / CURRENT_TIMESTAMP
// carry a time zone, so they are UTC here -- the zone x64 T fields are stored
// in -- and LOCALTIME / LOCALTIMESTAMP are local wall-clock; CURRENT_DATE is
// the local calendar date, as DATE() is. No column of these names exists in
// the tree (checked 2026-12-18 PT, Cascade / TPC / pseudo-SAP included); they
// are reserved words in ISO SQL.
static std::string rewrite_iso_datetime_words(const std::string& text) {
    static const std::array<std::pair<const char*, const char*>, 5> words{{
        {"CURRENT_TIMESTAMP", "UNOW()"}, {"CURRENT_DATE", "DATE()"},
        {"CURRENT_TIME", "UTIME()"}, {"LOCALTIMESTAMP", "NOW()"}, {"LOCALTIME", "TIME()"}}};
    // Cheap exit: most statements name none of them.
    const std::string upper = up(text);
    if (upper.find("CURRENT_") == std::string::npos && upper.find("LOCALTIME") == std::string::npos)
        return text;
    std::string out;
    out.reserve(text.size() + 8);
    bool in_s = false, in_d = false;
    for (std::size_t i = 0; i < text.size();) {
        const char c = text[i];
        if (c == '\'' && !in_d) { in_s = !in_s; out.push_back(c); ++i; continue; }
        if (c == '"' && !in_s) { in_d = !in_d; out.push_back(c); ++i; continue; }
        const bool word_start = !in_s && !in_d &&
            (std::isalpha(static_cast<unsigned char>(c)) || c == '_') &&
            (i == 0 || !(std::isalnum(static_cast<unsigned char>(text[i - 1])) ||
                         text[i - 1] == '_' || text[i - 1] == '.'));
        if (!word_start) { out.push_back(c); ++i; continue; }
        std::size_t j = i;
        while (j < text.size() && (std::isalnum(static_cast<unsigned char>(text[j])) || text[j] == '_')) ++j;
        const std::string w = upper.substr(i, j - i);
        std::size_t k = j;
        while (k < text.size() && std::isspace(static_cast<unsigned char>(text[k]))) ++k;
        const bool called = k < text.size() && text[k] == '(';
        const bool qualified = j < text.size() && text[j] == '.';
        // CURRENT_TIMESTAMP(p) is UNOW(p), p one digit (DQ-0250 step 4, ruling
        // MS-f). Any other argument stays as written and is refused as no function.
        if (called && !qualified && w == "CURRENT_TIMESTAMP") {
            const std::size_t d = text.find_first_not_of(" \t", k + 1);
            const std::size_t e = d == std::string::npos ? d : text.find_first_not_of(" \t", d + 1);
            if (e != std::string::npos && text[d] >= '0' && text[d] <= '9' && text[e] == ')') {
                out += "UNOW";
                i = j;
                continue;
            }
        }
        const char* repl = nullptr;
        if (!called && !qualified)
            for (const auto& [name, fn] : words) if (w == name) { repl = fn; break; }
        if (repl) out += repl; else out.append(text, i, j - i);
        i = j;
    }
    return out;
}

// DQ-0236 (2026-12-21 PT): SQL quotes a table name as "Orders" and a column as
// O."OrderID". In this dialect a double-quoted word is also a character
// literal ("ab" = 'ab'), so the quotes come off only where a literal cannot
// stand: a name or alias in a FROM clause, the target of UPDATE / INSERT INTO /
// DELETE FROM, and either side of a qualifying dot. The name must be an
// identifier and no reserved word; any other quoted text is left as written.
// A quoted word on its own is settled later, against the tables' columns
// (cli/sqlsel_quoted_names.hpp).
static std::string unquote_identifiers(const std::string& text) {
    if (text.find('"') == std::string::npos) return text;
    static const std::unordered_set<std::string> reserved{
        "SELECT", "FROM", "WHERE", "GROUP", "ORDER", "BY", "HAVING", "LIMIT", "UNION", "INTERSECT",
        "EXCEPT", "JOIN", "INNER", "LEFT", "RIGHT", "FULL", "CROSS", "OUTER", "NATURAL", "ON", "USING",
        "AS", "AND", "OR", "NOT", "IN", "IS", "NULL", "LIKE", "BETWEEN", "CASE", "WHEN", "THEN", "ELSE",
        "END", "EXISTS", "DISTINCT", "ALL", "SET", "VALUES", "INTO", "WITH", "OFFSET", "FETCH", "FOR"};
    static const std::unordered_set<std::string> ends_from{
        "ON", "USING", "WHERE", "GROUP", "HAVING", "ORDER", "LIMIT", "OFFSET", "FETCH", "UNION",
        "INTERSECT", "EXCEPT", "SET", "VALUES", "SELECT"};
    struct Level { bool select; bool in_from; };
    std::vector<Level> levels{{true, false}};
    const auto word_char = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
    std::string out, last_word;       // last_word: the word just before here, "" after anything else
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        const char c = text[i];
        if (std::isspace(static_cast<unsigned char>(c))) { out.push_back(c); ++i; continue; }
        if (c == '\'' || c == '"') {
            std::size_t j = text.find(c, i + 1);
            while (j != std::string::npos && j + 1 < text.size() && text[j + 1] == c) j = text.find(c, j + 2);
            if (j == std::string::npos) return out + text.substr(i);
            const std::string body = text.substr(i + 1, j - i - 1);
            bool name = false;
            if (c == '"' && is_identifier(body) && !reserved.count(up(body))) {
                name = levels.back().in_from || last_word == "UPDATE" || last_word == "INTO";
                // <quoted>.<name>, but not <quoted>.AND.
                if (!name && j + 2 < text.size() && text[j + 1] == '.' && (word_char(text[j + 2]) || text[j + 2] == '"')) {
                    std::size_t k = j + 2;
                    while (k < text.size() && word_char(text[k])) ++k;
                    name = text[j + 2] == '"' || k >= text.size() || text[k] != '.';
                }
                // <name>.<quoted>, but not .AND.<quoted>
                if (!name && out.size() >= 2 && out.back() == '.' && word_char(out[out.size() - 2])) {
                    std::size_t k = out.size() - 1;
                    while (k > 0 && word_char(out[k - 1])) --k;
                    name = k == 0 || out[k - 1] != '.';
                }
            }
            out += name ? body : text.substr(i, j - i + 1);
            last_word.clear();
            i = j + 1;
            continue;
        }
        if (word_char(c)) {
            std::size_t j = i;
            while (j < text.size() && word_char(text[j])) ++j;
            const std::string word = up(text.substr(i, j - i));
            Level& level = levels.back();
            if (word == "SELECT") level.select = true;
            if ((word == "FROM" && last_word != "DISTINCT") || word == "JOIN") level.in_from = level.select;
            else if (ends_from.count(word)) level.in_from = false;
            out.append(text, i, j - i);
            last_word = word;
            i = j;
            continue;
        }
        // Inside a FROM clause a parenthesis groups joins, until a SELECT.
        if (c == '(') levels.push_back({levels.back().in_from, levels.back().in_from});
        else if (c == ')' && levels.size() > 1) levels.pop_back();
        out.push_back(c);
        last_word.clear();
        ++i;
    }
    return out;
}

bool try_execute_select(QueryExecution& execution, const std::string& tail_raw, QueryResult* result_out) {
    // C0e: one clock read per statement, as ISO SQL reads CURRENT_DATE once
    // per statement; a subquery's nested pin keeps this instant.
    dottalk::date::ClockPin clock_pin;
    const std::string tail_in = unquote_identifiers(rewrite_iso_datetime_words(tail_raw));
    // DQ-0084 B2: a hex literal is a stored value only, and a BLOB is never
    // compared, sorted, grouped or computed with (ruling B-h).
    if (blobsql::has_hex_literal(tail_in)) {
        diagnostic(execution, DiagnosticCode::Unsupported)
            << sql_message(MessageId::SqlselTheHexLiteralXIsABlob);
        return true;
    }
    if (execution.context.resolve_table) {
        const std::string why = blob_guard(tail_in, execution.context.resolve_table);
        if (!why.empty()) {
            diagnostic(execution, DiagnosticCode::Unsupported) << "SQLSEL: " << why << ".\n";
            return true;
        }
    }
    if (find_kw(trim(tail_in), "WITH") == 0) {
        RelationScope scope(execution);
        std::string rest;
        if (!materialize_with_clause(execution, trim(tail_in), rest)) return true;
        return try_execute_select(execution, rest, result_out);
    }
    std::vector<std::string> terms;
    std::vector<SetOperation> operations;
    std::string error;
    if (!split_set_expression(trim(tail_in), terms, operations, error)) {
        diagnostic(execution, DiagnosticCode::Syntax) << "SQLSEL: " << error << ".\n";
        return true;
    }
    if (operations.empty()) return execute_select_term(execution, tail_in, result_out);

    for (const std::string& term : terms) {
        if (find_kw(term, "ORDER") != std::string::npos ||
            find_kw(term, "LIMIT") != std::string::npos) {
            diagnostic(execution, DiagnosticCode::Unsupported) << sql_message(MessageId::SqlselP45SetExpressionsDoNotAccept);
            return true;
        }
    }

    std::vector<QueryResult> results(terms.size());
    for (std::size_t i = 0; i < terms.size(); ++i) {
        if (!execute_select_term(execution, terms[i], &results[i]) || !results[i].ok) return true;
        if (i > 0 && !set_columns_compatible(results[0], results[i], error)) {
            diagnostic(execution, DiagnosticCode::Syntax) << "SQLSEL: " << error << ".\n";
            return true;
        }
    }

    // SQL precedence: INTERSECT binds more tightly than UNION and EXCEPT.
    for (std::size_t i = 0; i < operations.size();) {
        if (operations[i] != SetOperation::Intersect) {
            ++i;
            continue;
        }
        const std::size_t left_count = results[i].rows.size();
        const std::size_t right_count = results[i + 1].rows.size();
        results[i] = apply_set_operation(std::move(results[i]), std::move(results[i + 1]),
                                         operations[i]);
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselIntersectSetOperationLeftRightOutput,
                left_count, right_count, results[i].rows.size());
        results.erase(results.begin() + static_cast<std::ptrdiff_t>(i + 1));
        operations.erase(operations.begin() + static_cast<std::ptrdiff_t>(i));
    }

    QueryResult result = std::move(results.front());
    for (std::size_t i = 0; i < operations.size(); ++i) {
        const std::size_t left_count = result.rows.size();
        const std::size_t right_count = results[i + 1].rows.size();
        result = apply_set_operation(std::move(result), std::move(results[i + 1]), operations[i]);
        diagnostic(execution, DiagnosticCode::Information) << sql_message(MessageId::SqlselSetOperationLeftRightOutput,
                set_operation_name(operations[i]), left_count, right_count, result.rows.size());
    }
    if (result_out) *result_out = std::move(result); else emit_query_result(execution, result);
    return true;
}

SelectResult execute_select(const SelectContext& context, const std::string& statement) {
    QueryExecution execution;
    execution.context = context;
    if (context.decode_field)
        execution.all_fields = !statement_field_references(statement, execution.referenced_fields);
    SelectResult result;
    try {
        if (leading_word(statement) != "SELECT") {
            execution.diagnostics.emplace_back(DiagnosticCode::Unsupported, sql_message(MessageId::SqlselOnlySelectIsAcceptedByThisContext));
        } else {
            try_execute_select(execution, statement_without_semicolon(statement), &result.rows);
        }
    } catch (const UnsupportedSelect& e) {
        execution.diagnostics.emplace_back(DiagnosticCode::Unsupported, e.what());
        result.rows = {};
    } catch (const std::exception& e) {
        execution.diagnostics.emplace_back(DiagnosticCode::Internal, e.what());
        result.rows = {};
    } catch (...) {
        execution.diagnostics.emplace_back(DiagnosticCode::Internal, sql_message(MessageId::SqlselUnknownSelectFailure));
        result.rows = {};
    }
    // DQ-0051: a stopped statement is ONE error whatever its loops left behind
    // (the flag is sticky, so a loop that ended early looks like no more rows).
    if (const auto why = sqlsel::interrupt::stopped(); why != sqlsel::interrupt::Reason::None) {
        execution.diagnostics.clear();
        execution.diagnostics.emplace_back(DiagnosticCode::Canceled, sqlsel::interrupt::message(why));
        result.rows = {};
    }
    if (!result.rows.ok && execution.diagnostics.empty())
        execution.diagnostics.emplace_back(DiagnosticCode::Internal, sql_message(MessageId::SqlselSelectProducedNoResult));
    for (const auto& d : execution.diagnostics) if (d.is_error()) { result.rows = {}; break; }
    result.diagnostics = std::move(execution.diagnostics);
    return result;
}

#ifndef SQLSEL_CORE_ONLY
bool try_execute_select(const std::string& statement) {
    SqlCliMessages messages;
    auto execution = cli_execution();
    // READ-PATH: join sources decode only the fields the statement names.
    execution.all_fields = !statement_field_references(statement, execution.referenced_fields);
    const bool handled = try_execute_select(execution, statement, nullptr);
    // STOP_ON_ERROR sees a refused SELECT too. It changes nothing, so it does
    // not mark an open transaction.
    for (const auto& d : execution.diagnostics)
        if (d.is_error()) { xbase::error::set_last_error(xbase::error::e_sql_statement_refused()); break; }
    return handled;
}

bool select_rows(const std::string& statement, QueryResult& out) {
    struct Wanted { explicit Wanted(QueryResult* to) { g_rows_wanted = to; } ~Wanted() { g_rows_wanted = nullptr; } };
    out = {};
    const Wanted wanted(&out);
    return try_execute_select(statement) && out.ok;
}

SelectResult select_result(const std::string& statement) {
    SelectResult out;
    struct Quiet {
        QueryResult* wanted = g_rows_wanted;
        bool was = g_quiet_select;   // dml_result's question may itself read rows
        explicit Quiet(QueryResult* to) { g_rows_wanted = to; g_quiet_select = true; }
        ~Quiet() { g_rows_wanted = wanted; g_quiet_select = was; }
    };
    const Quiet quiet(&out.rows);
    const SqlCliMessages messages;
    auto execution = cli_execution();
    execution.all_fields = !statement_field_references(statement, execution.referenced_fields);
    try {
        if (!try_execute_select(execution, statement, nullptr) || (!out.rows.ok && execution.diagnostics.empty()))
            execution.diagnostics.emplace_back(DiagnosticCode::Syntax, sql_message(MessageId::SqlselSelectProducedNoResult));
    } catch (const std::exception& e) {
        out.rows = {};
        execution.diagnostics.emplace_back(DiagnosticCode::Internal, e.what());
    }
    out.diagnostics = std::move(execution.diagnostics);
    return out;
}
#endif

bool transaction_active() noexcept {
    return sql_transaction_state().active;
}

namespace {
bool run_dml_statement(const std::string& statement, const std::string& verb) {
    // ONE FIELD-RULE SNAPSHOT PER DML STATEMENT (OI-077 applied to SQLSEL,
    // 2026-12-15). Without it every staged value re-walked the schemas folder
    // chain and re-stamped every rule file: measured on cloud Linux, a
    // 2,000-row INSERT made about 200,000 file-system calls for that alone.
    // IMPORT and IMPORTSQL already hold one scope per command; a statement is
    // the same unit here. A writer in this process (invalidate_cache) still
    // drops the snapshot. See SnapshotScope in rule_catalog.hpp.
    dottalk::constraints::rules::SnapshotScope rule_snapshot;

    if (verb == "INSERT") return execute_insert_statement(statement);
    if (verb == "UPDATE") return execute_update_statement(statement);
    if (verb == "DELETE") return execute_delete_statement(statement);

    if (verb == "BEGIN") {
        // SET MODE SQL is a rule for the person at the prompt, not for dml_result.
        if (!g_dml_objection && current_dml_context().cli && !current_dml_context().cli->sql_mode()) {
            dml_error(DiagnosticCode::TransactionState) << sql_message(MessageId::SqlselBeginRequiresSetModeSqlSoNative);
            return true;
        }
        const std::string tail = after_leading_word(statement);
        if (!tail.empty() && up(tail) != "TRANSACTION") {
            dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselBeginAcceptsOnlyOptionalTransaction);
            return true;
        }
        std::string error;
        if (!begin_dml_scope(true, error)) {
            dml_error(DiagnosticCode::TransactionState) << sql_message(MessageId::SqlselBeginRefused, error);
            return true;
        }
        dml_info() << sql_message(MessageId::SqlselTransactionBegunTheFirstDmlStatementWill);
        return true;
    }

    if (verb == "COMMIT") {
        if (!after_leading_word(statement).empty()) {
            dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselCommitTakesNoTrailingInput);
            return true;
        }
        if (!sql_transaction_state().active) {
            dml_error(DiagnosticCode::TransactionState) << sql_message(MessageId::SqlselNoSqlTransactionIsActive);
            return true;
        }
        std::string error;
        DiagnosticCode commit_code = DiagnosticCode::Internal;
        if (!commit_sql_transaction(error, &commit_code)) {
            dml_error(commit_code) << sql_message(MessageId::SqlselCommitFailed2, error);
            return true;
        }
        dml_info() << sql_message(MessageId::SqlselTransactionCommitted);
        return true;
    }

    if (verb == "ROLLBACK") {
        if (!after_leading_word(statement).empty()) {
            dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselRollbackTakesNoTrailingInput);
            return true;
        }
        if (!sql_transaction_state().active) {
            dml_error(DiagnosticCode::TransactionState) << sql_message(MessageId::SqlselNoSqlTransactionIsActive);
            return true;
        }
        rollback_sql_transaction();
        dml_info() << sql_message(MessageId::SqlselTransactionRolledBack2);
        return true;
    }

    return false;
}

// Opt-in trace for the WM-2 seam test: one stderr block per statement. stderr,
// and only when the variable is set, so no graded transcript can change.
void trace_statement_result(const StatementResult& result) {
    static const bool enabled = [] {
        const char* v = std::getenv("X64BASE_SQLSEL_RESULT_TRACE");
        return v && *v && std::string(v) != "0";
    }();
    if (!enabled) return;
    static const char* const kinds[] = {"NotAStatement", "RowCount", "TransactionControl", "Refused"};
    std::cerr << "SQLSEL RESULT: kind=" << kinds[static_cast<int>(result.kind)]
              << " affected=" << result.affected << "\n";
    for (const auto& d : result.diagnostics) {
        const char* level = d.severity == DiagnosticSeverity::Error ? "error"
                          : d.severity == DiagnosticSeverity::Warning ? "warning" : "info";
        std::cerr << "SQLSEL RESULT:   " << d.sqlstate() << " " << level << " " << d.text << "\n";
    }
    std::cerr.flush();
}
} // namespace

StatementResult execute_dml_statement(const std::string& statement_in) {
    dottalk::date::ClockPin clock_pin;   // C0e: one clock read per statement
    std::string statement = unquote_identifiers(rewrite_iso_datetime_words(statement_without_semicolon(statement_in)));
    const std::string verb = leading_word(statement);
    StatementResult result;
    const bool dml = verb == "INSERT" || verb == "UPDATE" || verb == "DELETE";
    if (!dml && verb != "BEGIN" && verb != "COMMIT" && verb != "ROLLBACK") return result;

    struct Scope {
        StatementResult* prior;
        explicit Scope(StatementResult& r) : prior(current_dml_result()) { current_dml_result() = &r; }
        ~Scope() { current_dml_result() = prior; }
    } scope(result);

    // AIF-117 (owner card 2026-12-24 PT): "SAL" on its own is the column SAL.
    // It was text, so WHERE "SAL" > 250 was true for every row of an UPDATE or
    // DELETE. The statement says when it read a quoted word as a column.
    if (dml && statement.find('"') != std::string::npos) {
        quoted_names::Result read = quoted_names::resolve(statement,
            [](const std::string& table) -> std::optional<std::unordered_set<std::string>> {
                xbase::DbArea* area = dml_resolve_table(table);
                if (!area || !area->isOpen()) return std::nullopt;   // refused by name below
                return column_names(*area);
            });
        if (!read.refusal.empty()) {
            dml_error(DiagnosticCode::UnknownColumn) << sql_message(MessageId::SqlselRefused, verb, read.refusal);
        } else {
            statement = std::move(read.text);
            for (const auto& name : read.columns)
                dml_info() << sql_message(MessageId::SqlselReadAsTheColumn, name, name);
        }
    }

    // DQ-0084 B2: X'..' hex literals become byte values (the WM-10b route the
    // ODBC driver's SQL_C_BINARY parameters take), and a BLOB is refused in
    // any use but a stored value, an assignment target or IS [NOT] NULL.
    std::string run_sql = statement;
    std::optional<ByteValueScope> hex_scope;
    if (dml && !result.has_error() && blobsql::has_hex_literal(statement)) {
        std::string prefix;
        std::vector<std::string> values;
        if (t_byte_values && !t_byte_values->prefix.empty()) {
            prefix = t_byte_values->prefix;
            values = t_byte_values->values;
        } else {
            static std::atomic<unsigned long long> counter{0};
            const auto stamp = static_cast<unsigned long long>(
                std::chrono::steady_clock::now().time_since_epoch().count());
            prefix = "\x1Fx64bytes:hex" + std::to_string(stamp) + "." +
                     std::to_string(counter.fetch_add(1)) + ":";
        }
        std::string rewritten, error;
        std::vector<std::string> bytes;
        const std::size_t first = values.size();
        if (!blobsql::rewrite_hex_literals(statement, first,
                [&](std::size_t i) { return byte_value_token(prefix, i); },
                rewritten, bytes, error)) {
            dml_error(DiagnosticCode::Syntax) << sql_message(MessageId::SqlselRefused, verb, error);
        } else {
            for (auto& b : bytes) values.push_back(std::move(b));
            hex_scope.emplace(prefix, std::move(values));
            run_sql = std::move(rewritten);
        }
    }
    if (dml && !result.has_error()) {
        const std::string why = blob_guard(statement, [](const std::string& name) { return dml_resolve_table(name); });
        if (!why.empty())
            dml_error(DiagnosticCode::Unsupported) << sql_message(MessageId::SqlselRefused, verb, why);
    }
    if (!result.has_error()) (void)run_dml_statement(run_sql, verb);

    if (result.has_error()) {
        result.kind = StatementKind::Refused;
        result.affected = 0;
    } else {
        result.kind = dml ? StatementKind::RowCount : StatementKind::TransactionControl;
    }
    return result;
}

// WM-3e-3 (AIF-177): the same statement in a context the caller created --
// its own table resolver, its own buffers and journals, its own transaction.
StatementResult execute_dml_statement(DmlContext& context, const std::string& statement) {
    dottalk::date::ClockPin clock_pin;   // C0e: one clock read per statement
    const DmlContextScope scope(context);
    return execute_dml_statement(statement);
}

#ifndef SQLSEL_CORE_ONLY
StatementResult dml_result(const std::string& statement, const std::function<std::string()>& objection) {
    std::ostringstream discard;
    struct Scope {
        std::ostream* sink = g_dml_sink;
        const std::function<std::string()>* asked = g_dml_objection;
        bool quiet = g_quiet_select;
        DmlContext& context = current_dml_context();
        DmlContext::CommitFailure failure = context.on_commit_failure;
        ~Scope() { g_dml_sink = sink; g_dml_objection = asked; g_quiet_select = quiet; context.on_commit_failure = failure; }
    } before;
    // Nobody is at the keyboard to end a held autocommit, and the caller still has
    // its values: a statement of its own that cannot commit is rolled back. Inside
    // somebody's transaction the transaction stays theirs. A COMMIT that fails ends it.
    if (!transaction_active() || leading_word(statement) == "COMMIT") before.context.on_commit_failure = DmlContext::CommitFailure::RollBack;
    g_dml_sink = &discard;
    g_quiet_select = true;
    g_dml_objection = &objection;
    return execute_dml_statement(statement);
}

// SET VERBOSE (Derald ruling 2026-12-09): the CLI stays quiet about 01S07 by
// default, because a printed note would change every script's transcript.
// With SET VERBOSE ON it prints the notes the statement recorded, after its
// normal output. A refused statement stored nothing, so it reports nothing.
void note_failed_line(const std::string& why) {
    auto& state = sql_transaction_state();
    if (state.active && state.explicit_scope && state.failed_line.empty())
        state.failed_line = why.empty() ? std::string(sql_message(MessageId::SqlselALineFailed)) : why;
}

void abandon_script_transaction() {
    const auto& state = sql_transaction_state();
    if (state.active && state.explicit_scope) rollback_sql_transaction(sql_message(MessageId::SqlselTheScriptStopped).c_str());
}

// The script's COMMIT after a failed line: nothing is saved. True when refused.
static bool refuse_commit_after_failed_line() {
    const auto& state = sql_transaction_state();
    if (script_depth <= 0 || !state.active || state.failed_line.empty() ||
        !cli::Settings::instance().txn_abort_on.load()) return false;
    const std::string why = state.failed_line;
    rollback_sql_transaction();
    std::cout << sql_message(MessageId::SqlselCommitRefusedALineInThisTransaction, why);
    xbase::error::set_last_error(xbase::error::e_sql_statement_refused());
    return true;
}

bool try_execute_statement(const std::string& statement_in) {
    SqlCliMessages messages;
    const bool commit = leading_word(statement_without_semicolon(statement_in)) == "COMMIT";
    if (commit && refuse_commit_after_failed_line()) return true;
    StatementResult result = execute_dml_statement(statement_in);
    if (result.has_error()) {
        // Recorded, so STOP_ON_ERROR sees a refusal and not only its text.
        xbase::error::set_last_error(xbase::error::e_sql_statement_refused());
        // A refused COMMIT keeps its work for a retry; it is not a failed line.
        if (!commit) {
            for (const auto& d : result.diagnostics)
                if (d.is_error()) { note_failed_line(d.text); break; }
        }
    }
    if (result.kind == StatementKind::NotAStatement) return try_execute_select(statement_in);
    trace_statement_result(result);
    if (detail::verbose_on() && !result.has_error()) {
        for (const auto& d : result.diagnostics)
            if (d.code == DiagnosticCode::FractionalTruncation)
                std::cout << sql_message(MessageId::SqlselWarning, d.sqlstate(), d.text);
    }
    return true;
}
#endif


} // namespace sqlsel
