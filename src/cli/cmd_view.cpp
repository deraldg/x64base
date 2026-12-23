// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: VIEW -- add, list, show and drop the saved SELECTs of the current workspace
// project: project.x64base.runtime
// lane: AIF-120
// owner: member.derald
// status: experimental

// @dottalk.usage v1
// owner: DOT|VIEW
// command: VIEW
// category: workspace
// status: experimental
// noargs: list
// effect: mutates-session
// mutates: workspace-views
// usage-access: VIEW USAGE
// summary:
//   Save a SELECT under a name in the current workspace, and read it with SQLSEL
//   like a table. A view holds no rows: it runs each time it is read, over the
//   tables open in the workspace.
//
// usage:
//   VIEW USAGE
//   VIEW
//   VIEW LIST
//   VIEW ADD <name> AS SELECT <columns> FROM <table> ...
//   VIEW SHOW <name>
//   VIEW DROP <name>
//
// examples:
//   VIEW ADD HONORS AS SELECT SID, LNAME, GPA FROM STUDENTS WHERE GPA >= 3.5
//   SQLSEL SELECT LNAME FROM HONORS ORDER BY LNAME
//   VIEW LIST
//   VIEW DROP HONORS
//
// notes:
//   VIEW with no arguments lists the views of the current workspace.
//   A view belongs to one workspace, as a relation does. WORKSPACE CLOSE removes
//   it. WORKSPACE SAVE writes the views of the current workspace into the
//   workspace file, and WORKSPACE LOAD brings them back. An engine from before
//   2026-12-22 skips those lines, and loses the views if it saves the file again.
//   ADD does not run the SELECT. It warns when a table the SELECT names is not
//   open; open it before reading the view.
//   A view may read another view. A circle is refused.
//   ADD refuses the name of an open table. If a table of that name is opened
//   later, SQLSEL reads the table and says so.
//   A view is read-only: SQLSEL INSERT, UPDATE and DELETE refuse it.
//
// risk:
//   mutates_table_data: no
//   mutates_session: yes -- the workspace's list of views
//
// related:
//   SQLSEL
//   WORKSPACE
//   REL
//

#include "cli/output_router.hpp"
#include "cli/workspace_views.hpp"
#include "textio.hpp"
#include "workarea_util.hpp"
#include "xbase.hpp"
#include "xbase/workspace_membership.hpp"

#include <algorithm>
#include <cctype>
#include <ostream>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

namespace {

namespace views = cli::views;

std::ostream& out() { return cli::OutputRouter::instance().out(); }

void print_usage() {
    out()
        << "Usage:\n"
        << "  VIEW USAGE\n"
        << "  VIEW [LIST]\n"
        << "  VIEW ADD <name> AS SELECT <columns> FROM <table> ...\n"
        << "  VIEW SHOW <name>\n"
        << "  VIEW DROP <name>\n"
        << "Notes:\n"
        << "  - A view is a saved SELECT. Read it with SQLSEL, like a table.\n"
        << "  - It holds no rows: it runs each time, over the open tables.\n"
        << "  - It belongs to the current workspace, and it is read-only.\n"
        << "  - WORKSPACE SAVE writes it, and WORKSPACE LOAD brings it back.\n";
}

bool ident_start(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
bool ident_char(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

bool is_name(const std::string& s) {
    return !s.empty() && ident_start(s.front()) && std::all_of(s.begin(), s.end(), ident_char);
}

const std::unordered_set<std::string>& sql_words() {
    static const std::unordered_set<std::string> words{
        "SELECT", "FROM", "WHERE", "GROUP", "ORDER", "BY", "HAVING", "LIMIT", "AS", "JOIN", "ON",
        "AND", "OR", "NOT", "DISTINCT", "ALL", "UNION", "INTERSECT", "EXCEPT", "IN", "IS", "NULL",
        "LIKE", "BETWEEN", "CASE", "WHEN", "THEN", "ELSE", "END", "EXISTS", "INNER", "LEFT",
        "RIGHT", "FULL", "OUTER", "CROSS", "USING", "NATURAL", "WITH", "SET", "VALUES", "INTO"};
    return words;
}

// The text on one line: runs of white space outside quotes become one blank.
// False when a quote or parenthesis is left open, a quoted value holds a line
// break (the workspace file keeps a view on one line), or a ';' stands inside.
bool one_statement(const std::string& in, std::string& text, std::string& why) {
    text.clear();
    char quote = 0;
    int depth = 0;
    for (const char c : in) {
        if (quote) {
            if (c == '\n' || c == '\r') { why = "a quoted value holds a line break"; return false; }
            text.push_back(c);
            if (c == quote) quote = 0;
            continue;
        }
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!text.empty() && text.back() != ' ') text.push_back(' ');
            continue;
        }
        if (c == '\'' || c == '"') quote = c;
        if (c == '(') ++depth;
        if (c == ')' && --depth < 0) { why = "it has a ')' without its '('"; return false; }
        text.push_back(c);
    }
    if (quote) { why = "a quote is left open"; return false; }
    if (depth) { why = "a '(' is left open"; return false; }
    while (!text.empty() && (text.back() == ' ' || text.back() == ';')) text.pop_back();
    quote = 0;
    for (const char c : text) {
        if (quote) { if (c == quote) quote = 0; continue; }
        if (c == '\'' || c == '"') quote = c;
        if (c == ';') { why = "it holds more than one statement"; return false; }
    }
    return true;
}

// The names the SELECT reads as tables: the word after FROM or JOIN, and after
// a comma inside a FROM clause. Used for the warning and to find a circle, so
// SQLSEL stays the judge of what the text means.
std::vector<std::string> table_names(const std::string& text) {
    std::vector<std::string> tokens;
    char quote = 0;
    for (std::size_t i = 0; i < text.size();) {
        const char c = text[i];
        if (quote) { if (c == quote) quote = 0; ++i; continue; }
        if (c == '\'' || c == '"') { quote = c; ++i; continue; }
        if (ident_start(c)) {
            std::size_t j = i;
            while (j < text.size() && (ident_char(text[j]) || text[j] == '.')) ++j;
            tokens.push_back(text.substr(i, j - i));
            i = j;
            continue;
        }
        if (!std::isspace(static_cast<unsigned char>(c))) tokens.emplace_back(1, c);
        ++i;
    }
    std::vector<std::string> names;
    std::unordered_set<std::string> seen;
    std::vector<bool> in_from{false};   // one per open parenthesis
    bool expect = false;
    for (const std::string& token : tokens) {
        const std::string word = views::upper(token);
        if (token == "(") { in_from.push_back(false); expect = false; continue; }
        if (token == ")") { if (in_from.size() > 1) in_from.pop_back(); expect = false; continue; }
        if (word == "FROM" || word == "JOIN") { in_from.back() = true; expect = true; continue; }
        if (token == ",") { expect = in_from.back(); continue; }
        if (word == "WHERE" || word == "GROUP" || word == "ORDER" || word == "HAVING" ||
            word == "LIMIT" || word == "SELECT" || word == "UNION" || word == "INTERSECT" ||
            word == "EXCEPT") {
            in_from.back() = false;
            expect = false;
            continue;
        }
        if (expect && is_name(token) && seen.insert(word).second) names.push_back(token);
        expect = false;
    }
    return names;
}

bool table_open(std::uint64_t ws, const std::string& name) {
    const auto* area = cli::find_open_area_in_workspace_ci(name, ws, "VIEW");
    return area && area->isOpen();
}

// True when following views from `name` comes back to `target`; `path` names them.
bool leads_to(std::uint64_t ws, const std::string& name, const std::string& target,
              std::unordered_set<std::string>& seen, std::string& path) {
    if (views::upper(name) == views::upper(target)) { path = name; return true; }
    if (!seen.insert(views::upper(name)).second) return false;
    const auto* view = views::find(ws, name);
    if (!view) return false;
    for (const std::string& next : table_names(view->text)) {
        if (!leads_to(ws, next, target, seen, path)) continue;
        path = view->name + " -> " + path;
        return true;
    }
    return false;
}

void list_views(std::uint64_t ws) {
    const auto& all = views::list(ws);
    if (all.empty()) {
        out() << "VIEW: no views in workspace " << xbase::workspace::name_of(ws) << ".\n";
        return;
    }
    out() << "Views in workspace " << xbase::workspace::name_of(ws) << " (" << all.size() << "):\n";
    for (const auto& view : all) out() << "  " << view.name << " AS " << view.text << "\n";
}

void add_view(std::uint64_t ws, const std::string& rest) {
    views::View view;
    std::string why;
    if (!views::parse(rest, view, why)) {
        out() << "VIEW ADD: " << why << " Nothing was added.\n";
        return;
    }
    const std::string& name = view.name;
    const std::string& text = view.text;
    if (views::find(ws, name)) {
        out() << "VIEW ADD: view " << name << " already exists. VIEW DROP " << name << " first.\n";
        return;
    }
    if (table_open(ws, name)) {
        out() << "VIEW ADD: a table named " << name << " is open in this workspace. Pick another name.\n";
        return;
    }
    const std::vector<std::string> tables = table_names(text);
    for (const std::string& table : tables) {
        std::unordered_set<std::string> seen;
        std::string path;
        if (!table_open(ws, table) && leads_to(ws, table, name, seen, path)) {
            out() << "VIEW ADD: refused, the view would read itself (" << name << " -> " << path << ").\n";
            return;
        }
    }
    views::add(ws, view);
    out() << "VIEW ADD: " << name << " added to workspace " << xbase::workspace::name_of(ws) << ".\n";
    for (const std::string& table : tables)
        if (!table_open(ws, table) && !views::find(ws, table))
            out() << "  Note: " << table << " is not open. Open it before you read " << name << ".\n";
}

} // namespace

bool cli::views::parse(const std::string& body, View& view, std::string& why) {
    std::istringstream words(body);
    std::string as, raw;
    words >> view.name >> as;
    if (!is_name(view.name) || upper(as) != "AS") {
        why = "expected <name> AS SELECT ... "
              "A name is letters, digits and '_', and does not start with a digit.";
        return false;
    }
    if (sql_words().count(upper(view.name))) {
        why = "'" + view.name + "' is an SQL word. Pick another name.";
        return false;
    }
    std::getline(words, raw, '\0');
    std::string reason;
    if (!one_statement(raw, view.text, reason)) {
        why = "the SELECT is refused: " + reason + ".";
        return false;
    }
    if (upper(view.text.substr(0, view.text.find_first_of(" (*"))) != "SELECT") {
        why = "a view is a SELECT.";
        return false;
    }
    return true;
}

void cmd_VIEW(xbase::DbArea&, std::istringstream& in) {
    const std::uint64_t ws = xbase::workspace::current_handle();
    std::string verb, rest;
    in >> verb;
    std::getline(in, rest, '\0');
    rest = textio::trim(rest);
    verb = views::upper(verb);
    if (verb.empty() || (verb == "LIST" && rest.empty())) { list_views(ws); return; }
    if ((verb == "USAGE" || verb == "HELP" || verb == "?") && rest.empty()) { print_usage(); return; }
    if (verb == "ADD") { add_view(ws, rest); return; }
    if ((verb == "SHOW" || verb == "DROP") && is_name(rest)) {
        const auto* view = views::find(ws, rest);
        if (!view) {
            out() << "VIEW " << verb << ": no view named " << rest << " in workspace "
                      << xbase::workspace::name_of(ws) << ".\n";
            return;
        }
        const std::string name = view->name;
        if (verb == "SHOW") { out() << name << " AS " << view->text << "\n"; return; }
        views::drop(ws, name);
        out() << "VIEW DROP: " << name << " removed.\n";
        return;
    }
    print_usage();
}
