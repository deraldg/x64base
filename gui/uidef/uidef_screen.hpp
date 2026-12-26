// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: drawing a designed screen's window from its table when an app starts
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_screen.hpp -- GUI app harness step 5. The run-time half of
// uidef_wx.py: the same document gives the same window, made by the calls the
// generated C++ would make (uidef_screen_test.cpp draws both and compares
// them). What can be drawn, and what is left out, is uidef_document.hpp's.
#pragma once

#include <functional>
#include <string>

class wxFrame;

namespace uidef::data { class Provider; }
namespace uidef::document { struct Document; }

namespace uidef::screen {

// Draw the document's window and show it. Its tables are already open, in the
// order of Document::tables, and its relations attached (the host does both).
// Text boxes and lists can be edited where the document says so.
// press: what a button does, given its Action and Target (uidef::menu::run).
using Press = std::function<void(const std::string& action, const std::string& target)>;
wxFrame* open(const uidef::document::Document& doc, uidef::data::Provider& data, Press press = {});

// Drop the cursors of every list; after uidef::grid::clear() and before the
// provider shuts down.
void clear();

} // namespace uidef::screen
