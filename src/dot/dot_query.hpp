// @dottalk.file v1
// subsystem: dot
// layer: header
// owns: QUERY results, their rows, and the workspaces of USING
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

// Rules DL12 and DL65 to DL76 of the Dot language reference.
#pragma once

#include "cli/temporary_workspace.hpp"
#include "dot/dot_value.hpp"
#include "sqlsel/query_result.hpp"
#include "sqlsel/select_context.hpp"

#include <memory>
#include <string>
#include <vector>

namespace dottalk::dot {

// Runs one SELECT in the current workspace. `pieces` is the SQL text, cut where
// a :name stood; values[i] goes between pieces[i] and pieces[i + 1]. A refusal is
// an error whose code is "SQL_" and the SQLSTATE, as SQL_42S02.
ObjectRef run_query(const std::vector<std::string>& pieces, const std::vector<Value>& values);

// The parts of it that classes over a table use too (dot_table.cpp).
std::string upper(std::string s);
std::string literal(const Value& v, const char* word = "QUERY");   // a value as SQL; `word` is for the refusal
std::string put_together(const std::vector<std::string>& pieces, const std::vector<Value>& values);   // SQL that was cut at each :name
Value cell(const TupleColumn& column, const TupleRow& row, std::size_t i);
sqlsel::QueryResult select_rows(const std::string& sql);
[[noreturn]] void refuse(const std::vector<sqlsel::Diagnostic>& diagnostics, const std::string& sql);   // throws the first error

// The temporary workspace of one USING block. close() is called however the block
// is left; the object stays usable only for saying that it is closed.
class WorkspaceObject final : public Object, public std::enable_shared_from_this<WorkspaceObject> {
public:
    WorkspaceObject(std::string name, const WorkspaceObject* parent);
    std::string title() const override { return "Workspace"; }
    Value get(const std::string& name) const override;
    Value call(const std::string& name, const std::vector<Value>& args) override;
    static bool has(const std::string& member) { return member == "NAME" || member == "TABLES" || member == "SEAL" || member == "WRITEBACK"; }
    void close();
    void need_open() const;
    // For a method of a workspace class (DL74): goes there, unless it is the current
    // workspace already. True: go_back() must follow.
    bool visit(cli::temporary_workspace::Entered& back) const;
private:
    std::string name_;
    cli::temporary_workspace::Entered entered_;
    bool open_ = false;
};

void open_table(const std::string& name);

} // namespace dottalk::dot
