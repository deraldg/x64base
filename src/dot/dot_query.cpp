// @dottalk.file v1
// subsystem: dot
// layer: helper
// owns: QUERY results, their rows, and the workspaces of USING
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

#include "dot/dot_query.hpp"

#include "dot/dot_memo.hpp"
#include "dot/dot_minidb.hpp"

#include "dot/dot_transaction.hpp"

#include "cli/sqlsel_statement.hpp"
#include "sqlsel/tuple_types.hpp"
#include "xbase/workspace_membership.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <utility>

namespace dottalk::dot {

std::string upper(std::string s)
{
    for (char& c : s) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return s;
}

namespace {

std::string trimmed(const std::string& s)
{
    const auto from = s.find_first_not_of(" \t\r\n"), to = s.find_last_not_of(" \t\r\n");
    return from == std::string::npos ? std::string() : s.substr(from, to - from + 1);
}

// ---- values into SQL ---------------------------------------------------------------

// SQLSEL reads text and has no place for a bound value, so a value becomes a
// literal, as in the ODBC driver (bindings/odbc/src/driver.cpp, text_literal). The
// literal holds no quote, backslash or control character: those are written as
// CHR(n). So no value can end its literal and become part of the statement.
std::string text_literal(const std::string& s)
{
    std::string out = "(", run;
    const auto flush = [&] {
        if (run.empty()) return;
        if (out.size() > 1) out += " + ";
        out += "'" + run + "'";
        run.clear();
    };
    for (char c : s) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte >= 0x20 && byte != 0x7F && c != '\'' && c != '"' && c != '\\') { run += c; continue; }
        flush();
        if (out.size() > 1) out += " + ";
        out += "CHR(" + std::to_string(byte) + ")";
    }
    flush();
    return out.size() == 1 ? "('')" : out + ")";
}

} // namespace

std::string literal(const Value& v, const char* word)
{
    if (is_null(v)) return "NULL";
    if (auto* b = std::get_if<bool>(&v)) return *b ? "TRUE" : "FALSE";
    if (auto* n = std::get_if<Exact>(&v)) return "(" + dottalk::expr::exact_to_text(*n) + ")";
    if (auto* d = std::get_if<double>(&v)) {
        char text[400];   // SQLSEL reads no exponent
        const auto end = std::to_chars(text, text + sizeof text, *d, std::chars_format::fixed);
        return "(" + std::string(text, end.ptr) + ")";
    }
    if (auto* s = std::get_if<std::string>(&v)) return text_literal(*s);
    if (std::holds_alternative<Date>(v)) return "DATE '" + show(v) + "'";
    if (std::holds_alternative<DateTime>(v)) return "TIMESTAMP '" + show(v) + "'";
    wrong_kind(word, v);
}

Value cell(const dottalk::TupleColumn& column, const dottalk::TupleRow& row, std::size_t i)
{
    if (dottalk::is_null_cell(row.cell_kind(i))) return {};
    const std::string& stored = row.values[i];
    const std::string text = trimmed(stored);
    switch (column.ftype) {
    case 'C': case 'c': return stored.substr(0, stored.find_last_not_of(' ') + 1);   // without the padding (DL19)
    case 'L': case 'l':
        if (text.empty() || text == "?") return {};
        return std::string("TtYy1").find(text == ".T." ? 'T' : text[0]) != std::string::npos;
    case 'D': case 'd': case 'T': case 't': {
        Value v;
        if (from_date8(text, v) || parse_date(text, v)) return v;
        return {};
    }
    case 'N': case 'n': case 'F': case 'f': case 'I': case 'i': case 'Y': case 'y': case 'B': case 'b': {
        if (text.empty()) return {};
        // A number that was worked out as a double is exact only when it is whole.
        Exact exact;
        const bool floating = dottalk::column_text_from_double(column);
        if (dottalk::expr::parse_exact_decimal(text, exact)) {
            if (!floating) return exact;
            const double d = dottalk::expr::exact_to_double(exact);
            if (d == std::floor(d) && std::fabs(d) < 9007199254740992.0) return dottalk::expr::exact_round(exact, 0);
            return d;
        }
        char* end = nullptr;
        const double d = std::strtod(text.c_str(), &end);
        if (end == text.c_str()) return {};
        return d;
    }
    default: return stored;
    }
}

namespace {

// ---- results --------------------------------------------------------------------------

struct Column {
    std::string name;        // SID
    std::string qualified;   // E.SID, or empty
};

struct Answer {
    std::vector<Column> columns;
    sqlsel::QueryResult rows;
};

// The select list as written, when it names each column of the answer: a column
// that was asked for as E.SID keeps that name.
std::vector<std::string> written_columns(const std::string& sql)
{
    std::vector<std::string> out(1);
    int depth = 0;
    char quote = 0;
    std::size_t i = 6;   // after SELECT
    for (; i < sql.size(); ++i) {
        const char c = sql[i];
        if (quote) { if (c == quote) quote = 0; }
        else if (c == '\'' || c == '"') quote = c;
        else if (c == '(') ++depth;
        else if (c == ')') --depth;
        else if (depth == 0 && c == ',') { out.emplace_back(); continue; }
        else if (depth == 0 && c == ' ' && upper(sql.substr(i, 6)) == " FROM ") break;
        out.back() += c;
    }
    for (std::string& item : out) {
        item = upper(trimmed(item));
        if (item.rfind("DISTINCT ", 0) == 0) item = trimmed(item.substr(9));
    }
    return out;
}

bool is_qualified_name(const std::string& s)
{
    const auto letter = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; };
    return std::count(s.begin(), s.end(), '.') == 1 && s.front() != '.' && s.back() != '.' &&
           std::all_of(s.begin(), s.end(), [&](char c) { return c == '.' || letter(c); });
}

std::vector<Column> name_columns(const std::string& sql, const dottalk::TupleColumns& columns)
{
    std::vector<std::string> written;
    if (upper(sql.substr(0, 7)) == "SELECT ") written = written_columns(sql);
    std::vector<Column> out;
    for (std::size_t i = 0; i < columns.size(); ++i) {
        Column c;
        c.name = upper(columns[i].name);
        if (const auto dot = c.name.find('.'); is_qualified_name(c.name)) {
            c.qualified = c.name;
            c.name.erase(0, dot + 1);
        } else if (written.size() == columns.size() && is_qualified_name(written[i])) {
            c.qualified = written[i];
        } else if (const auto* source = dottalk::column_source(columns[i].source)) {   // SELECT *
            c.qualified = upper(std::filesystem::path(source->path).stem().string()) + "." + c.name;
        }
        out.push_back(std::move(c));
    }
    return out;
}

class Row final : public Object {
public:
    Row(std::shared_ptr<const Answer> answer, std::size_t index) : answer_(std::move(answer)), index_(index) {}
    std::string title() const override { return "Row"; }
    Value get(const std::string& name) const override
    {
        const std::size_t at = find(name);
        return at == npos ? Object::get(name) : value(at);
    }
    Value call(const std::string& name, const std::vector<Value>& args) override
    {
        if (name == "MEMO") {
            const std::string field = memo_field(args);
            const std::size_t at = find(field);
            return at == npos ? Object::get(field) : memo_object(field, answer_->rows.columns[at].ftype, value(at));
        }
        if (name != "VALUE" || args.size() != 1) return Object::call(name, args);
        auto* column = std::get_if<std::string>(&args[0]);
        if (!column) wrong_kind("VALUE", args[0]);
        return get(upper(*column));
    }
private:
    static constexpr std::size_t npos = static_cast<std::size_t>(-1);
    std::shared_ptr<const Answer> answer_;
    std::size_t index_;

    Value value(std::size_t at) const { return cell(answer_->rows.columns[at], answer_->rows.rows[index_], at); }
    std::size_t find(const std::string& name) const
    {
        std::size_t found = npos;
        const bool qualified = name.find('.') != std::string::npos;
        for (std::size_t i = 0; i < answer_->columns.size(); ++i) {
            if ((qualified ? answer_->columns[i].qualified : answer_->columns[i].name) != name) continue;
            if (found != npos) raise(Message::DotMemberAmbiguous, {{"name", name}});
            found = i;
        }
        return found;
    }
};

class Result final : public Object {
public:
    explicit Result(std::shared_ptr<const Answer> answer) : answer_(std::move(answer)) {}
    std::string title() const override { return "Result"; }
    Value get(const std::string& name) const override
    {
        if (name == "COUNT") return number(static_cast<long long>(answer_->rows.rows.size()));
        if (name != "COLUMNS") return Object::get(name);
        auto names = std::make_shared<Array>();
        for (const Column& c : answer_->columns) names->items.push_back(c.name);
        return names;
    }
    Value call(const std::string& name, const std::vector<Value>& args) override
    {
        if (name == "FIRST" && args.empty()) return answer_->rows.rows.empty() ? Value{} : at(0);
        if (name == "ROW" && args.size() == 1) return at(position(args[0], answer_->rows.rows.size()));
        return Object::call(name, args);
    }
    bool is_list() const override { return true; }
    bool item(std::size_t index, Value& out) const override
    {
        if (index >= answer_->rows.rows.size()) return false;
        out = at(index);
        return true;
    }
private:
    std::shared_ptr<const Answer> answer_;
    Value at(std::size_t index) const { return std::make_shared<Row>(answer_, index); }
};

} // namespace

void refuse(const std::vector<sqlsel::Diagnostic>& diagnostics, const std::string& sql)
{
    for (const auto& d : diagnostics) {
        if (!d.is_error()) continue;
        std::string text = d.text.rfind("SQLSEL: ", 0) == 0 ? d.text.substr(8) : d.text;
        throw Error{std::string("SQL_") + d.sqlstate(), trimmed(text.substr(0, text.find('\n'))), 0};
    }
    throw Error{"SQL_HY000", sql, 0};
}

sqlsel::QueryResult select_rows(const std::string& sql)
{
    sqlsel::SelectResult got = sqlsel::select_result(sql);
    if (!got.rows.ok) refuse(got.diagnostics, sql);
    return std::move(got.rows);
}

std::string put_together(const std::vector<std::string>& pieces, const std::vector<Value>& values)
{
    const std::string first = trimmed(pieces[0]);
    const std::string word = upper(first.substr(0, first.find(' ')));
    std::string sql = pieces[0];
    for (std::size_t i = 0; i < values.size(); ++i)
        sql += " " + literal(values[i], word == "INSERT" || word == "UPDATE" || word == "DELETE" ? word.c_str() : "QUERY") + " " + pieces[i + 1];
    return trimmed(sql);
}

ObjectRef run_query(const std::vector<std::string>& pieces, const std::vector<Value>& values)
{
    const std::string sql = put_together(pieces, values);
    auto answer = std::make_shared<Answer>();
    answer->rows = select_rows(sql);
    answer->columns = name_columns(sql, answer->rows.columns);
    return std::make_shared<Result>(std::move(answer));
}

// ---- workspaces ---------------------------------------------------------------------------

namespace {
// c.Tables("STUDENTS") (DL73).
class TableObject final : public Object {
public:
    TableObject(std::shared_ptr<const WorkspaceObject> workspace, std::string name) : workspace_(std::move(workspace)), name_(std::move(name)) {}
    std::string title() const override { return "Table"; }
    Value get(const std::string& name) const override
    {
        workspace_->need_open();
        return name == "NAME" ? Value{name_} : Object::get(name);
    }
    Value call(const std::string& name, const std::vector<Value>& args) override
    {
        workspace_->need_open();
        return Object::call(name, args);
    }
private:
    const std::shared_ptr<const WorkspaceObject> workspace_;
    const std::string name_;
};
}

WorkspaceObject::WorkspaceObject(std::string name, const WorkspaceObject* parent) : name_(std::move(name))
{
    if (parent) parent->need_open();
    if (!cli::temporary_workspace::enter(name_, parent ? parent->entered_.handle : 0, entered_))
        raise(Message::DotWorkspaceLimit, {{"limit", std::to_string(xbase::workspace::kMaxWorkspaceDepth)}});
    open_ = true;
}

void WorkspaceObject::need_open() const
{
    if (!open_ || !cli::temporary_workspace::exists(entered_.handle)) raise(Message::DotClosed, {{"name", name_}});
}

Value WorkspaceObject::get(const std::string& name) const
{
    need_open();
    return name == "NAME" ? Value{name_} : Object::get(name);
}

Value WorkspaceObject::call(const std::string& name, const std::vector<Value>& args)
{
    need_open();
    if (name == "SEAL" || name == "WRITEBACK") {
        cli::temporary_workspace::Entered back;
        struct Return {   // however it ends
            const cli::temporary_workspace::Entered* from;
            ~Return() { if (from) cli::temporary_workspace::go_back(*from); }
        } const way{visit(back) ? &back : nullptr};
        return name == "SEAL" ? seal(args) : write_back(args);
    }
    if (name != "TABLES") return Object::call(name, args);
    if (args.size() != 1) raise(Message::FuncParamCount, {{"name", name}, {"expected", "1"}, {"actual", std::to_string(args.size())}});
    const auto* table = std::get_if<std::string>(&args[0]);
    if (!table) wrong_kind("Tables( )", args[0]);
    std::string upper = *table;
    for (char& c : upper) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    if (!cli::temporary_workspace::has_table(entered_.handle, upper)) raise(Message::DotTableNotOpen, {{"table", upper}, {"name", name_}});
    return std::make_shared<TableObject>(shared_from_this(), std::move(upper));
}

bool WorkspaceObject::visit(cli::temporary_workspace::Entered& back) const
{
    need_open();
    if (cli::temporary_workspace::current() == entered_.handle) return false;
    if (!cli::temporary_workspace::visit(entered_.handle, back))
        raise(Message::DotWorkspaceLimit, {{"limit", std::to_string(xbase::workspace::kMaxWorkspaceDepth)}});
    return true;
}

void WorkspaceObject::close()
{
    if (!open_) return;
    if (transaction::holds_workspace(entered_.handle)) raise(Message::DotTxnWorkspace, {{"name", name_}});
    cli::temporary_workspace::leave(entered_);
    open_ = false;
}

void open_table(const std::string& name)
{
    using cli::temporary_workspace::Opened;
    std::string detail;
    switch (cli::temporary_workspace::open_table(name, detail)) {
    case Opened::Yes: return;
    case Opened::Missing: raise(Message::DotTableMissing, {{"table", name}, {"folder", detail}});
    case Opened::MemoOpenElsewhere: raise(Message::DotTableMemoTwice, {{"table", name}});
    case Opened::NoFreeArea: raise(Message::DotWorkspaceLimit, {{"limit", std::to_string(xbase::workspace::kMaxWorkspaceDepth)}});
    case Opened::Failed: raise(Message::DotOpenFailed, {{"table", name}, {"reason", detail}});
    }
}

} // namespace dottalk::dot
