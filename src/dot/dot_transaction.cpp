// @dottalk.file v1
// subsystem: dot
// layer: source
// owns: the transaction of a Dot program
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

#include "dot/dot_transaction.hpp"

#include "cli/sqlsel_statement.hpp"
#include "cli/temporary_workspace.hpp"
#include "cli/workarea_util.hpp"
#include "dot/dot_query.hpp"
#include "xbase/workspace_membership.hpp"

#include <algorithm>
#include <optional>
#include <utility>

namespace dottalk::dot::transaction {
namespace {

struct State {
    bool open = false;
    std::optional<Error> lost;   // why the engine ended it before its block did
    std::vector<std::weak_ptr<Member>> members;
    std::vector<std::pair<std::uint64_t, std::string>> tables;   // to close afterwards
};
thread_local State now;

void finish()
{
    const State ended = std::exchange(now, State{});
    for (auto at = ended.tables.rbegin(); at != ended.tables.rend(); ++at) cli::temporary_workspace::close_table(at->first, at->second);
}

void undo() noexcept
{
    if (sqlsel::transaction_active()) (void)sqlsel::dml_result("ROLLBACK");
    for (const auto& member : std::exchange(now.members, {}))
        if (const auto m = member.lock()) m->rolled_back();
}

Error first_error(const sqlsel::StatementResult& result, const std::string& sql)
{
    try { refuse(result.diagnostics, sql); } catch (const Error& e) { return e; }
}

} // namespace

bool open() noexcept { return now.open; }

void begin()
{
    if (now.open || sqlsel::transaction_active()) raise(Message::DotTxnNested);
    const auto result = sqlsel::dml_result("BEGIN");
    if (result.has_error()) refuse(result.diagnostics, "BEGIN");
    now.open = true;
}

void commit()
{
    if (now.lost) {
        const Error why = *now.lost;
        rollback();
        throw why;
    }
    dottalk::rowkeys::minted_rows_arm();
    const auto result = sqlsel::dml_result("COMMIT");
    const auto added = dottalk::rowkeys::minted_rows_take();
    if (result.has_error()) {
        rollback();
        refuse(result.diagnostics, "COMMIT");
    }
    for (const auto& member : std::exchange(now.members, {}))
        if (const auto m = member.lock()) m->committed(added);
    finish();
}

void rollback() noexcept
{
    if (!now.open) return;
    undo();
    finish();
}

void give_up(const Error& why) noexcept
{
    undo();
    if (now.open && !now.lost) now.lost = why;
}

void join(const std::weak_ptr<Member>& member) { now.members.push_back(member); }

sqlsel::StatementResult write(const std::string& sql, const std::function<std::string()>& objection)
{
    if (now.lost) throw *now.lost;
    auto result = sqlsel::dml_result(sql, objection);
    // Some refusals end the whole transaction. What follows must not be saved by itself.
    if (now.open && !sqlsel::transaction_active()) give_up(first_error(result, sql));
    return result;
}

void run_line(const std::vector<std::string>& pieces, const std::vector<Value>& values)
{
    const std::string sql = put_together(pieces, values);
    const auto result = write(sql);
    if (result.has_error()) refuse(result.diagnostics, sql);
}

bool holds_workspace(std::uint64_t handle)
{
    const auto slots = xbase::workspace::members(handle);
    for (const xbase::DbArea* area : sqlsel::transaction_tables())
        if (std::find(slots.begin(), slots.end(), cli::slot_of_area(area)) != slots.end()) return true;
    return false;
}

void close_table(std::uint64_t workspace, const std::string& table)
{
    const auto held = sqlsel::transaction_tables();
    const auto* area = held.empty() ? nullptr : cli::temporary_workspace::find_table(workspace, table);
    if (area && std::find(held.begin(), held.end(), area) != held.end()) now.tables.emplace_back(workspace, table);
    else cli::temporary_workspace::close_table(workspace, table);
}

} // namespace dottalk::dot::transaction
