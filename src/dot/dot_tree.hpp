// @dottalk.file v1
// subsystem: dot
// layer: header
// owns: reading the tree behind TREE and WALK
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

// Rules DL77 to DL84 of the Dot language reference.
#pragma once

#include "dot/dot_table.hpp"

#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace dottalk::dot {

// TREE KEY key PARENT parent, or
// TREE KEY key LINK link PARENT parent CHILD child [QUANTITY quantity].
struct TreeShape { std::string key, parent, link, child, quantity; };

using TreeOrder = std::vector<std::pair<std::string, bool>>;   // columns; true: from high to low

// One row of the tree, however often it is used. `object` is made when the
// program needs it.
struct TreeNode {
    Value key;
    TableRowRef row;
    ObjectRef object = {};
};
using TreeNodeRef = std::shared_ptr<TreeNode>;

struct TreeChild { TreeNodeRef node; Value quantity; };

struct KeyBefore { bool operator()(const Value& a, const Value& b) const; };

// The rows below one row, as they were when it was read.
class Tree {
public:
    // Reads at most `levels` levels below `top`. The tables must be open.
    Tree(const std::string& table, const TreeShape& shape, const TreeOrder& order, const TreeNodeRef& top, std::size_t levels);

    const std::vector<TreeChild>& below(const Value& key) const;   // in the order that was asked for
    const std::vector<TreeNodeRef>& nodes() const { return nodes_; }

private:
    std::map<Value, std::vector<TreeChild>, KeyBefore> below_;
    std::vector<TreeNodeRef> nodes_;
};

TreeNodeRef tree_node(const TreeShape& shape, TableRowRef row);
bool same_key(const Value& a, const Value& b);

} // namespace dottalk::dot
