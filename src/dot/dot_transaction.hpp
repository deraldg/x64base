// @dottalk.file v1
// subsystem: dot
// layer: header
// owns: the transaction of a Dot program
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

// Rules DL85 to DL90 of the Dot language reference. The transaction itself is the
// one of SQLSEL: its locks, its write-ahead log, and one decision for all its
// tables. Here is what the language adds: who may end it, and what becomes of the
// row objects that were saved in it. There is at most one at a time, also when one
// program runs another.
#pragma once

#include "cli/row_key_plan.hpp"
#include "dot/dot_value.hpp"
#include "sqlsel/statement_result.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace dottalk::dot::transaction {

// Something that was changed in the transaction and must know how it ended.
class Member {
public:
    virtual ~Member() = default;
    virtual void committed(const std::vector<dottalk::rowkeys::MintedRow>& added) = 0;
    virtual void rolled_back() noexcept = 0;
};

bool open() noexcept;   // one that a Dot program started
void begin();
void commit();                       // when this throws, all was rolled back
void rollback() noexcept;
// Rolls back now, although its block goes on: every statement after this, and the
// end of the block, throw `why`. One that was begun at the prompt ends too.
void give_up(const Error& why) noexcept;

void join(const std::weak_ptr<Member>& member);

// One INSERT, UPDATE or DELETE, in the transaction or by itself. See sqlsel::dml_result.
sqlsel::StatementResult write(const std::string& sql, const std::function<std::string()>& objection = {});
// The same for a line of the program: `:name` values come between the pieces.
void run_line(const std::vector<std::string>& pieces, const std::vector<Value>& values);

bool holds_workspace(std::uint64_t handle);   // it writes to a table that is open there
// Closes a table now, or when the transaction that writes to it has ended. One that
// was begun at the prompt ends there, and the table stays open.
void close_table(std::uint64_t workspace, const std::string& table);

} // namespace dottalk::dot::transaction
