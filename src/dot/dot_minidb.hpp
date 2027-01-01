// @dottalk.file v1
// subsystem: dot
// layer: header
// owns: minidb objects of a Dot program
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

// Rules DL119 to DL124 of the Dot language reference.
#pragma once

#include "dot/dot_value.hpp"

#include <string>

namespace dottalk::dot {

// A sealed database: a value in memory, which nothing changes.
class MiniDb final : public Object {
public:
    MiniDb(std::string name, std::string payload);   // refuses bytes that are no minidb
    std::string title() const override { return "MiniDB"; }
    Value get(const std::string& name) const override;
    Value call(const std::string& name, const std::vector<Value>& args) override;
    const std::string& payload() const { return payload_; }
    void open() const;   // in the current workspace, which is new

private:
    const std::string name_;
    const std::string payload_;
    std::string definition_;
};

Value stored_minidb(const Value& name);   // MiniDB("campus_2026")

// Of the current workspace: c.Seal(), c.Seal("campus_2026") and c.WriteBack("folder").
Value seal(const std::vector<Value>& args);
Value write_back(const std::vector<Value>& args);

} // namespace dottalk::dot
