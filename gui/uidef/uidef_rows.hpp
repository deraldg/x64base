// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: reading a small table of plain text rows by path, for the GUI app harness
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_rows.hpp -- the menu table and the table of apps are read the
// same way: read-only, by path, closed again at once, so it works with no
// engine in the process (client mode). No toolkit here.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace uidef::rows {

using Row = std::map<std::string, std::string>;   // column in lower case -> its text (a memo's too), trimmed

struct Rows {
    std::vector<Row> rows;   // deleted records left out
    std::string error;       // why the table cannot be used; empty = it can
};

// what: the words for it in a message ("menu table"). need: columns it must have.
Rows read(const std::string& path, const std::string& what, const std::vector<std::string>& need);

} // namespace uidef::rows
