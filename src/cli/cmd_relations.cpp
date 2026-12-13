// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_relations.cpp
// @dottalk.usage v1
// owner: DOT|RELATIONS
// command: RELATIONS
// aliases: REL_LIST
// category: relation
// status: supported
// noargs: report
// effect: mixed
// mutates: relation-graph
// usage-access: RELATIONS USAGE; REL_LIST USAGE
// summary:
//   Inspect and manage active relation definitions, relation files, and relation
//   enumeration helpers.
//
// usage:
//   RELATIONS
//   RELATIONS USAGE
//   RELATIONS ALL
//   SET RELATIONS
//   SET RELATIONS USAGE
//   SET RELATIONS ADD <parent> <child> ON f1[,f2...] [TO child_f1[,child_f2...]]
//   SET RELATIONS CLEAR <parent|ALL>
//
// examples:
//   RELATIONS
//   RELATIONS ALL
//   SET RELATIONS ADD STUDENTS ENROLL ON SID
//   SET RELATIONS CLEAR ALL
//
// notes:
//   RELATIONS USAGE prints usage and does not inspect or mutate relation state.
//   SET RELATIONS USAGE prints usage and does not mutate the relation graph.
//   SET RELATIONS ADD/CLEAR mutate relation definitions.
//   RELATIONS ALL reports a recursive tree rooted at the current parent.
//
// risk:
//   mutates_relation_graph: SET RELATIONS ADD/CLEAR, REL_REFRESH
//   reads_workspace_state: RELATIONS/RELATIONS ALL
//   mutates_table_data: no
//
// related:
//   RBROWSE
//   TUPLE
//   WORKSPACE
//

#include "cmd_relations.hpp"

#include "cli/command_output.hpp"
#include "set_relations.hpp"
#include "rel_enum_engine.hpp"
#include "xbase.hpp"
#include "workareas.hpp"
#include "xbase_field_getters.hpp"
#include "textio.hpp"
#include "workarea_util.hpp"
#include "cli/command_registry.hpp"
#include "help/helpdata_messages.hpp"

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <direct.h>
#endif

extern "C" xbase::XBaseEngine* shell_engine();

namespace {

static std::string trim(std::string s) { return textio::trim(std::move(s)); }
static std::string up(std::string s) { return textio::up(std::move(s)); }

static std::vector<std::string> split_fields_csv(const std::string& csv) {
    std::vector<std::string> out;
    std::string tok;
    for (char c : csv) {
        if (c == ',') {
            tok = trim(tok);
            if (!tok.empty()) out.push_back(tok);
            tok.clear();
        } else {
            tok.push_back(c);
        }
    }
    tok = trim(tok);
    if (!tok.empty()) out.push_back(tok);
    return out;
}

static bool split_on_to_clause(const std::string& tail,
                               std::string& parent_csv,
                               std::string& child_csv) {
    parent_csv.clear();
    child_csv.clear();

    std::istringstream ss(tail);
    std::vector<std::string> before;
    std::vector<std::string> after;
    bool saw_to = false;
    std::string tok;
    while (ss >> tok) {
        if (up(tok) == "TO") {
            if (saw_to) return false;
            saw_to = true;
            continue;
        }
        if (saw_to) after.push_back(tok);
        else before.push_back(tok);
    }

    auto join_tokens = [](const std::vector<std::string>& parts) {
        std::string out;
        for (std::size_t i = 0; i < parts.size(); ++i) {
            if (i) out += " ";
            out += parts[i];
        }
        return trim(std::move(out));
    };

    parent_csv = join_tokens(before);
    child_csv = saw_to ? join_tokens(after) : parent_csv;
    return !parent_csv.empty() && !child_csv.empty();
}

// AIF-074 P0.2: slot_of_area, ScopedAreaSelect, ScopedEngineArea,
// find_open_area_by_name_ci, and split_tuple_expr_csv moved to the shared
// home in workarea_util.{hpp,cpp}; behavior unchanged.
using cli::ScopedAreaSelect;
using cli::ScopedEngineArea;
using cli::find_open_area_by_name_ci;
using cli::split_tuple_expr_csv;

static bool parse_field_ref(const std::string& term,
                            std::string& area_name_out,
                            std::string& field_name_out) {
    std::string t = trim(term);
    if (t.empty()) return false;

    for (char c : t) {
        if (c == '(' || c == ')' || c == '"' || c == '\'' || c == '+' || c == '-' ||
            c == '*' || c == '/' || c == '%' || c == '<' || c == '>' || c == '=' ||
            c == '&' || c == '|' || c == '!' ) {
            return false;
        }
    }

    std::size_t dot = t.find('.');
    if (dot == std::string::npos) {
        area_name_out.clear();
        field_name_out = trim(t);
        return !field_name_out.empty();
    }

    area_name_out = trim(t.substr(0, dot));
    field_name_out = trim(t.substr(dot + 1));
    return !area_name_out.empty() && !field_name_out.empty();
}

static bool build_distinct_key_from_fields(const std::string& tuple_expr,
                                          xbase::DbArea* home_area,
                                          std::string& key_out) {
    key_out.clear();
    const auto terms = split_tuple_expr_csv(tuple_expr);
    if (terms.empty()) return false;

    bool all_ok = true;
    std::string key;

    for (const auto& term : terms) {
        std::string area_name, field_name;
        if (!parse_field_ref(term, area_name, field_name)) {
            all_ok = false;
            break;
        }

        xbase::DbArea* db = nullptr;
        if (!area_name.empty()) db = find_open_area_by_name_ci(area_name);
        if (!db) db = home_area;
        if (!db) { all_ok = false; break; }

        std::string val;
        try {
            ScopedAreaSelect focus(db);
            db->readCurrent();
            val = xfg::getFieldAsString(*db, field_name);
        } catch (...) {
            all_ok = false;
            break;
        }

        if (!key.empty()) key.push_back('\x1f');
        key += trim(val);
    }

    if (!all_ok) return false;
    key_out = std::move(key);
    return true;
}

static std::string escape_json(std::string s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (char c : s) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"': out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

static std::string default_relations_path() { return ".relations/relations.json"; }
static std::string dataset_relations_path(const std::string& dataset) { return ".relations/" + dataset + ".json"; }

static bool ensure_dir_for(const std::string& path) {
    std::string dir = path;
    for (std::size_t i = dir.size(); i-- > 0;) {
        if (dir[i] == '/' || dir[i] == '\\') { dir.resize(i); break; }
    }
    if (dir.empty()) return true;

#ifdef _WIN32
    std::wstring wdir(dir.begin(), dir.end());
    _wmkdir(wdir.c_str());
#else
    ::system((std::string("mkdir -p \"") + dir + "\"").c_str());
#endif
    return true;
}

static std::string read_entire_file(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return {};
    std::ostringstream buf;
    buf << ifs.rdbuf();
    return buf.str();
}

static bool write_entire_file(const std::string& path, const std::string& data) {
    if (!ensure_dir_for(path)) return false;
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    ofs.write(data.data(), static_cast<std::streamsize>(data.size()));
    return true;
}

static std::vector<relations_api::RelationSpec> parse_relations_file(const std::string& content) {
    std::vector<relations_api::RelationSpec> specs;
    std::size_t pos = 0;

    auto skip_ws = [&]{
        while (pos < content.size() && std::isspace(static_cast<unsigned char>(content[pos]))) ++pos;
    };

    auto consume = [&](char ch) -> bool {
        skip_ws();
        if (pos < content.size() && content[pos] == ch) { ++pos; return true; }
        return false;
    };

    auto parse_string = [&]() -> std::string {
        skip_ws();
        if (pos >= content.size() || content[pos] != '"') return {};
        ++pos;
        std::string out;
        while (pos < content.size()) {
            char c = content[pos++];
            if (c == '"') break;
            if (c == '\\' && pos < content.size()) {
                const char n = content[pos++];
                switch (n) {
                    case 'n': out.push_back('\n'); break;
                    case 't': out.push_back('\t'); break;
                    case 'r': out.push_back('\r'); break;
                    case '\\': out.push_back('\\'); break;
                    case '"': out.push_back('"'); break;
                    default: out.push_back(n); break;
                }
                continue;
            }
            out.push_back(c);
        }
        return out;
    };

    auto parse_string_array = [&]() -> std::vector<std::string> {
        std::vector<std::string> out;
        if (!consume('[')) return out;
        for (;;) {
            skip_ws();
            if (consume(']')) break;
            const std::string s = parse_string();
            if (!s.empty()) out.push_back(s);
            skip_ws();
            if (consume(']')) break;
            consume(',');
        }
        return out;
    };

    skip_ws();
    if (!consume('[')) return specs;

    for (;;) {
        skip_ws();
        if (consume(']')) break;
        if (!consume('{')) break;

        relations_api::RelationSpec rs;

        for (;;) {
            skip_ws();
            if (consume('}')) break;

            const std::string key = parse_string();
            if (key.empty()) break;
            if (!consume(':')) break;

            if (key == "parent") rs.parent = parse_string();
            else if (key == "child") rs.child = parse_string();
            else if (key == "fields") rs.fields = parse_string_array();
            else if (key == "parent_fields") rs.parent_fields = parse_string_array();
            else if (key == "child_fields") rs.child_fields = parse_string_array();
            else {
                skip_ws();
                if (pos < content.size() && content[pos] == '"') (void)parse_string();
                else if (pos < content.size() && content[pos] == '[') (void)parse_string_array();
            }

            skip_ws();
            if (consume('}')) break;
            consume(',');
        }

        const bool has_legacy_fields = !rs.fields.empty();
        const bool has_asymmetric_fields = !rs.parent_fields.empty() && !rs.child_fields.empty();
        if (!rs.parent.empty() && !rs.child.empty() && (has_legacy_fields || has_asymmetric_fields)) {
            specs.push_back(std::move(rs));
        }

        skip_ws();
        if (consume(']')) break;
        consume(',');
    }

    return specs;
}

static void show_set_relations_usage() {
    cli::cmdout::print_message(dottalk::helpdata::MessageId::SetRelationsUsageText);
}


static void show_relations_usage() {
    cli::cmdout::print_message(dottalk::helpdata::MessageId::RelationsUsageText);
}

static void show_relations_file_usage() {
    cli::cmdout::print_message(dottalk::helpdata::MessageId::RelationsFileUsageText);
}

// AIF-074 P1.3 (RDB-06) / AIF-078 R-6: the scan-limit latch had NO POLLERS.
//
// relations_api::scan_truncated() is set inside the child scan when it reaches
// g_scan_limit, and that scan then RETURNS FALSE -- which is byte-for-byte what
// a genuine "no matching child" returns. note_scan_truncated() prints once per
// latch cycle at the MOMENT of truncation, which lands ABOVE the rows; by the
// time a reader reaches the result they have scrolled past it, and a result set
// that does not restate the fact reads as a complete answer.
//
// So every traversal verb now restates it AT THE RESULT, carrying the limit and
// the row count the reader is actually looking at.
//
// DELIBERATELY NOT DONE: the OK line still prints. Suppressing it would change
// what a script parsing this command sees, and that is a ruling (AIF-078 R-6),
// not a cleanup. This warning is ADDITIVE, so the registered SCAN-LIMIT HONESTY
// spec's read rule -- the truncating block MUST CONTAIN the warning and the
// clean block MUST NOT -- continues to hold.
// REL LIST's truncation is a DIFFERENT lie from REL ENUM's. ENUM loses rows;
// LIST reports match COUNTS (relations_api::match_count_for_child), and a
// truncated count is not a short list -- it is a WRONG NUMBER presented in the
// same shape as a right one. Said separately so the reader is told which.
static void note_counts_may_be_incomplete(const char* verb)
{
    if (!relations_api::scan_truncated()) return;

    std::ostringstream os;
    os << verb << ": scan limit (" << relations_api::scan_limit()
       << ") was reached while counting matches -- the counts above are LOWER "
          "BOUNDS, not totals. Raise it with REL SCANLIMIT <n> and re-run.";
    cli::cmdout::print_line(os.str());
}

static void note_result_may_be_incomplete(const char* verb, std::size_t rows)
{
    if (!relations_api::scan_truncated()) return;

    std::ostringstream os;
    os << verb << ": scan limit (" << relations_api::scan_limit()
       << ") was reached during this traversal -- " << rows
       << " row(s) shown, and any match beyond the limit was NOT considered. "
          "That limit is the relation engine's PER-HOP record budget, so a hop "
          "that exceeded it contributed FEWER MATCHES to the join; it is not a "
          "display cap (for that, see ERSATZ LIMIT). A missed match is "
          "indistinguishable from an absent one here. Raise it with "
          "REL SCANLIMIT <n> and re-run to compare.";
    cli::cmdout::print_line(os.str());
}

static std::string join_row_for_display(const rel_enum_engine::Row& row)
{
    std::string out;
    for (std::size_t i = 0; i < row.cells.size(); ++i) {
        if (i) out += " | ";
        out += row.cells[i];
    }
    return out;
}

} // namespace

void cmd_SET_RELATIONS(xbase::DbArea& /*A*/, std::istringstream& iss) {
    std::string rest;
    std::getline(iss, rest);
    rest = trim(rest);

    if (rest.empty()) {
        show_set_relations_usage();
        return;
    }

    std::istringstream ss(rest);
    std::string op;
    ss >> op;
    op = up(op);

    if (op == "USAGE" || op == "HELP" || op == "?") {
        show_set_relations_usage();
        return;
    }

    if (op == "ADD") {
        std::string parent, child;
        ss >> parent >> child;

        std::string on_kw;
        ss >> on_kw;
        if (up(on_kw) != "ON") {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetRelationsAddUsageText);
            return;
        }

        std::string fields_tail;
        std::getline(ss, fields_tail);
        fields_tail = trim(fields_tail);

        std::string parent_csv;
        std::string child_csv;
        if (parent.empty() || child.empty() || fields_tail.empty() ||
            !split_on_to_clause(fields_tail, parent_csv, child_csv)) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetRelationsAddUsageWithToText);
            return;
        }

        auto parent_fields = split_fields_csv(parent_csv);
        auto child_fields = split_fields_csv(child_csv);
        if (parent_fields.empty() || child_fields.empty()) {
            cli::cmdout::print_prefixed_message("SET RELATIONS", dottalk::helpdata::MessageId::SetRelationsNoFieldsText);
            return;
        }
        if (parent_fields.size() != child_fields.size()) {
            cli::cmdout::print_prefixed_message("SET RELATIONS", dottalk::helpdata::MessageId::SetRelationsFieldCountMismatchText);
            return;
        }

        if (!relations_api::add_relation(parent, child, parent_fields, child_fields)) return;

        relations_api::refresh_if_enabled();
        cli::cmdout::print_message(dottalk::helpdata::MessageId::SetRelationOkText);
        return;
    }

    if (op == "CLEAR") {
        std::string which;
        ss >> which;
        if (which.empty()) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetRelationsClearUsageText);
            return;
        }
        if (up(which) == "ALL") {
            relations_api::clear_all_relations();
            cli::cmdout::print_message(dottalk::helpdata::MessageId::SetRelationOkText);
            return;
        }
        relations_api::clear_relations(which);
        cli::cmdout::print_message(dottalk::helpdata::MessageId::SetRelationOkText);
        return;
    }

    cli::cmdout::print_prefixed_message("SET RELATIONS", dottalk::helpdata::MessageId::SetRelationsUnknownOpText);
}

static void relations_list_impl(xbase::DbArea& /*A*/, std::istringstream& iss) {
    std::streampos pos = iss.tellg();
    std::string maybe;
    if (iss >> maybe) {
        const std::string flag = up(trim(maybe));
        if (flag == "USAGE" || flag == "HELP" || flag == "?") {
            show_relations_usage();
            return;
        }
        if (flag == "ALL") {
            const std::string parent = relations_api::current_parent_name();
            if (parent.empty()) {
                cli::cmdout::print_prefixed_message("REL LIST", dottalk::helpdata::MessageId::RelListNoCurrentParentText);
                return;
            }

            auto rows = relations_api::list_tree_for_current_parent(/*recursive=*/true, /*max_depth=*/24);

            cli::cmdout::print_message(dottalk::helpdata::MessageId::RelListTreeRootedAtText, {{"parent", up(trim(parent))}});
            if (rows.empty()) {
                cli::cmdout::print_message(dottalk::helpdata::MessageId::RelListNoneText);
                return;
            }

            if (rows.size() == 1) {
                cli::cmdout::print_line(rows[0].line);
                cli::cmdout::print_message(dottalk::helpdata::MessageId::RelListNoneText);
                return;
            }

            for (const auto& r : rows) {
                cli::cmdout::print_line(r.line);
            }
            return;
        }
    }

    iss.clear();
    iss.seekg(pos);

    const std::string parent = relations_api::current_parent_name();
    if (parent.empty()) {
        cli::cmdout::print_prefixed_message("REL LIST", dottalk::helpdata::MessageId::RelListNoCurrentParentText);
        return;
    }

    cli::cmdout::print_message(dottalk::helpdata::MessageId::RelListParentHeaderText, {{"parent", parent}});
    const auto kids = relations_api::child_areas_for_current_parent();
    if (kids.empty()) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::RelListNoneText);
        return;
    }

    for (const auto& c : kids) {
        const int cnt = relations_api::match_count_for_child(c);
        cli::cmdout::print_message(dottalk::helpdata::MessageId::RelListMatchLineText, {{"child", c}, {"count", std::to_string(cnt)}});
    }
}

// Entry point. RELATIONS and REL_LIST are registered DIRECTLY
// (shell_commands.cpp:332-333) and therefore never pass through cmd_REL's
// per-command latch clear (cmd_rel.cpp:86) -- so this command reached by those
// names would inherit whatever the latch happened to hold, and could either
// warn about a truncation that belonged to an earlier command or, having
// already latched, stay silent about its own. It owns its cycle here.
//
// The body is unchanged and still returns from several branches; wrapping it
// rather than editing each return keeps the branch logic exactly as ruled.
void cmd_RELATIONS_LIST(xbase::DbArea& A, std::istringstream& iss) {
    relations_api::clear_scan_truncated();
    relations_list_impl(A, iss);
    note_counts_may_be_incomplete("REL LIST");
}

// @dottalk.usage v1
// owner: DOT|REL_REFRESH
// command: REL_REFRESH
// category: relation
// status: supported
// noargs: refresh
// effect: refresh
// mutates: relation-state
// usage-access: none
// summary:
//   Refresh active relations for the current parent area.
// usage:
//   REL_REFRESH
// notes:
//   This command currently has no usage-only branch; invoking it performs the refresh.
//   Use REL USAGE or RELATIONS USAGE for non-mutating documentation access.
// related:
//   REL, RELATIONS, SET RELATION
//
void cmd_RELATIONS_REFRESH(xbase::DbArea& /*A*/, std::istringstream& /*iss*/) {
    relations_api::refresh_for_current_parent();
    cli::cmdout::print_message(dottalk::helpdata::MessageId::SetRelationOkText);
}

void cmd_REL_SAVE(xbase::DbArea& /*A*/, std::istringstream& iss) {
    // The KEYWORD is matched case-insensitively; a PATH keeps its case. Until
    // 2026-12-08 the whole token was uppercased first, so `REL SAVE tmp/x.json`
    // wrote TMP/X.JSON -- harmless on Windows, a different file elsewhere.
    std::string token;
    iss >> token;
    token = trim(token);
    const std::string mode = up(token);

    std::string path;
    if (mode.empty() || mode == "DEFAULT") {
        path = default_relations_path();
    } else if (mode == "DATASET" || mode == "AS") {   // AS is the documented form
        std::string dataset;
        iss >> dataset;
        dataset = trim(dataset);
        if (dataset.empty()) { show_relations_file_usage(); return; }
        path = dataset_relations_path(dataset);
    } else {
        path = token;
    }

    const auto specs = relations_api::export_relations();

    std::ostringstream out;
    out << "[\n";
    for (std::size_t i = 0; i < specs.size(); ++i) {
        const auto& s = specs[i];
        auto write_array = [&](const char* key, const std::vector<std::string>& values) {
            out << ",\"" << key << "\":[";
            for (std::size_t j = 0; j < values.size(); ++j) {
                if (j) out << ",";
                out << "\"" << escape_json(values[j]) << "\"";
            }
            out << "]";
        };

        out << "  {\"parent\":\"" << escape_json(s.parent)
            << "\",\"child\":\"" << escape_json(s.child) << "\"";
        if (!s.fields.empty()) write_array("fields", s.fields);
        if (!s.parent_fields.empty() || !s.child_fields.empty()) {
            write_array("parent_fields", s.parent_fields);
            write_array("child_fields", s.child_fields);
        }
        out << "}";
        if (i + 1 < specs.size()) out << ",";
        out << "\n";
    }
    out << "]\n";

    if (!write_entire_file(path, out.str())) {
        cli::cmdout::print_prefixed_message("REL SAVE", dottalk::helpdata::MessageId::RelSaveCannotWriteText, {{"path", path}});
        return;
    }

    cli::cmdout::print_message(dottalk::helpdata::MessageId::RelSaveOkText, {{"count", std::to_string(specs.size())}, {"path", path}});
}

void cmd_REL_LOAD(xbase::DbArea& /*A*/, std::istringstream& iss) {
    // The KEYWORD is matched case-insensitively; a PATH keeps its case. Until
    // 2026-12-08 the whole token was uppercased first, so `REL SAVE tmp/x.json`
    // wrote TMP/X.JSON -- harmless on Windows, a different file elsewhere.
    std::string token;
    iss >> token;
    token = trim(token);
    const std::string mode = up(token);

    std::string path;
    if (mode.empty() || mode == "DEFAULT") {
        path = default_relations_path();
    } else if (mode == "DATASET" || mode == "AS") {   // AS is the documented form
        std::string dataset;
        iss >> dataset;
        dataset = trim(dataset);
        if (dataset.empty()) { show_relations_file_usage(); return; }
        path = dataset_relations_path(dataset);
    } else {
        path = token;
    }

    const std::string content = read_entire_file(path);
    if (content.empty()) {
        cli::cmdout::print_prefixed_message("REL LOAD", dottalk::helpdata::MessageId::RelLoadCannotReadText, {{"path", path}});
        return;
    }

    const auto specs = parse_relations_file(content);
    if (specs.empty()) {
        cli::cmdout::print_prefixed_message("REL LOAD", dottalk::helpdata::MessageId::RelLoadNoRelationsFoundText);
        return;
    }

    relations_api::import_relations(specs, /*clear_existing=*/true);
    relations_api::refresh_if_enabled();

    cli::cmdout::print_message(dottalk::helpdata::MessageId::RelLoadOkText, {{"count", std::to_string(specs.size())}, {"path", path}});
}

void cmd_REL_JOIN(xbase::DbArea& A, std::istringstream& iss) {
    std::string rest;
    std::getline(iss, rest);
    rest = trim(rest);

    if (rest.empty()) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::RelJoinUsageText);
        return;
    }

    xbase::DbArea* home = workareas::db(workareas::current_slot());

    std::istringstream ss(rest);
    std::size_t max_rows = 0;
    bool distinct = false;
    bool one = false;
    std::unordered_set<std::string> seen;

    std::vector<std::string> path;
    std::string tok;

    std::string tuple_tail;
    bool saw_tuple = false;

    while (ss >> tok) {
        const std::string U = up(tok);

        if (U == "ONE") { one = true; continue; }
        if (U == "DISTINCT") { distinct = true; continue; }
        if (U == "ALL") { distinct = false; continue; }

        if (U == "LIMIT") {
            std::string n;
            if (!(ss >> n)) { cli::cmdout::print_prefixed_message("REL JOIN", dottalk::helpdata::MessageId::RelJoinLimitRequiresNumberText); return; }
            try { max_rows = static_cast<std::size_t>(std::stoull(n)); }
            catch (...) { cli::cmdout::print_prefixed_message("REL JOIN", dottalk::helpdata::MessageId::RelJoinLimitRequiresNumberText); return; }
            continue;
        }

        if (U == "TUPLE") {
            saw_tuple = true;
            std::string tmp;
            std::getline(ss, tmp);
            tuple_tail = trim(tmp);
            break;
        }

        path.push_back(tok);
    }

    if (!saw_tuple) { cli::cmdout::print_prefixed_message("REL JOIN", dottalk::helpdata::MessageId::RelJoinMissingTupleText); return; }
    if (tuple_tail.empty()) { cli::cmdout::print_prefixed_message("REL JOIN", dottalk::helpdata::MessageId::RelJoinTupleRequiresExpressionText); return; }

    // AIF-147 sec 4 / R-c: ONE parses a child chain, ACCEPTS it, and discards
    // it. join_emit_one_for_current_parent takes the vector as
    // `const std::vector<std::string>& /*child_chain*/` (join_engine.cpp) and
    // its declaration says so plainly -- "Optional chain (currently ignored;
    // reserved for future)" (set_relations.hpp:100). The command then reported
    // SetRelationOkText either way: THE SAME ANSWER FOR APPLIED AND FOR
    // IGNORED, which is the AIF-118 shape.
    //
    // Refusing rather than warning follows cmd_list.cpp, which stopped printing
    // a predicate error and then listing every row. An argument a command
    // cannot honour is not a preference to be noted, it is a question the
    // command cannot answer.
    //
    // NARROW BY MEASUREMENT: only the form that SUPPLIES a chain is refused.
    // `REL JOIN ONE LIMIT 0 TUPLE ...` passes no aliases and is what both
    // existing fixtures use for the historical single-row behaviour
    // (data/scripts/main/rel_join_enum_regression.dts TEST 06 and its legacy
    // twin); that form is untouched.
    if (one && !path.empty()) {
        std::string names;
        for (std::size_t i = 0; i < path.size(); ++i) {
            if (i) names += ", ";
            names += path[i];
        }
        cli::cmdout::print_line(
            "REL JOIN ONE: a child chain was given (" + names + ") and ONE "
            "cannot use it. ONE emits a single row from the CURRENT relation "
            "pointers and ignores the chain entirely, so accepting it would "
            "report success for a traversal that never happened. Drop ONE to "
            "walk the chain, or drop the chain to keep the single-row form.");
        return;
    }

    std::size_t emitted = 0;
    const auto emit_row = [&]{
        ScopedEngineArea keep_area;

        if (!distinct) {
            std::istringstream t(tuple_tail);
            dli::registry().run(A, "TUPLE", t);
            return;
        }

        std::string key;
        const bool have_key = build_distinct_key_from_fields(tuple_tail, home, key);
        if (!have_key) {
            std::istringstream t(tuple_tail);
            dli::registry().run(A, "TUPLE", t);
            return;
        }

        if (seen.insert(key).second) {
            std::istringstream t(tuple_tail);
            dli::registry().run(A, "TUPLE", t);
        }
    };

    bool ok = false;
    if (one) {
        ok = relations_api::join_emit_one_for_current_parent(path, max_rows, emit_row, &emitted);
    } else {
        ok = relations_api::join_emit_for_current_parent(path, max_rows, emit_row, &emitted);
    }

    if (!ok) return;
    note_result_may_be_incomplete("REL JOIN", emitted);
    cli::cmdout::print_message(dottalk::helpdata::MessageId::SetRelationOkText);
}

void cmd_REL_ENUM(xbase::DbArea& A, std::istringstream& iss) {
    std::string rest;
    std::getline(iss, rest);
    rest = trim(rest);

    if (rest.empty()) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::RelEnumUsageText);
        return;
    }

    std::istringstream ss(rest);
    std::size_t max_rows = 0;
    bool distinct = false;

    std::vector<std::string> path;
    std::string tok;

    std::string tuple_tail;
    bool saw_tuple = false;

    while (ss >> tok) {
        const std::string U = up(tok);

        if (U == "DISTINCT") { distinct = true; continue; }
        if (U == "ALL") { distinct = false; continue; }

        if (U == "LIMIT") {
            std::string n;
            if (!(ss >> n)) { cli::cmdout::print_prefixed_message("REL ENUM", dottalk::helpdata::MessageId::RelEnumLimitRequiresNumberText); return; }
            try { max_rows = static_cast<std::size_t>(std::stoull(n)); }
            catch (...) { cli::cmdout::print_prefixed_message("REL ENUM", dottalk::helpdata::MessageId::RelEnumLimitRequiresNumberText); return; }
            continue;
        }

        if (U == "TUPLE") {
            saw_tuple = true;
            std::string tmp;
            std::getline(ss, tmp);
            tuple_tail = trim(tmp);
            break;
        }

        path.push_back(tok);
    }

    if (!saw_tuple) { cli::cmdout::print_prefixed_message("REL ENUM", dottalk::helpdata::MessageId::RelEnumMissingTupleText); return; }
    if (tuple_tail.empty()) { cli::cmdout::print_prefixed_message("REL ENUM", dottalk::helpdata::MessageId::RelEnumTupleRequiresExpressionText); return; }

    rel_enum_engine::Request req{};
    req.root_alias = "";
    req.path_aliases = path;
    req.tuple_exprs = split_tuple_expr_csv(tuple_tail);
    req.limit = max_rows;
    req.distinct = distinct;

    rel_enum_engine::Result res{};
    if (!rel_enum_engine::run(A, req, res)) {
        for (const auto& w : res.warnings)
            cli::cmdout::print_line(w);
        return;
    }

    for (const auto& row : res.rows)
        cli::cmdout::print_line(join_row_for_display(row));

    note_result_may_be_incomplete("REL ENUM", res.rows.size());
    cli::cmdout::print_message(dottalk::helpdata::MessageId::SetRelationOkText);
}
