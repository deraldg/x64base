// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: reading a designed screen (a UIDEF document) from its table when an app starts
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_document.hpp -- GUI app harness step 5 (owner "good"
// 2026-12-25 PT): a designed screen is read from its table when the app starts,
// with no generated C++ and no compiler. No toolkit here, so the checker reads
// a screen by the same code as the app; uidef_screen.hpp draws it.
//
// Prior art: wxWidgets' XRC and Qt's QUiLoader read a screen from a file at run
// time; FoxPro runs a form from its .SCX table. In the tree, uidef_wx.py turns
// the same rows into C++ and says what each property means. This is the .SCX
// way over our own table, with that meaning; uidef_screen_test.cpp holds the
// two together.
//
// The table's columns are uidef.py's: one DOC row (SOURCE: the tables, how they
// are related, saved SELECTs), FONT rows, and an OBJ row for each part of the
// screen. A FoxPro table with an .fpt and an x64 table with a .dtx both work;
// only the second can be changed with DotTalk++.
#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "uidef_data.hpp"
#include "uidef_menu_rules.hpp"
#include "uidef_rows.hpp"

namespace uidef::document {

using Props = std::map<std::string, std::string>;   // name in lower case -> value, without its quotes

struct Object {
    std::string id, parent, kind, flow, binding;
    int ordinal = 0, font = 0;
    Props props, origin;
    std::string prop(const std::string& name) const;
    bool on(const std::string& name) const;         // present and not .F., 0, no, off
    int number(const std::string& name, int otherwise = 0) const;
    int place(const std::string& name, int otherwise = 0) const;   // from ORIGIN
    bool placed() const;                            // ORIGIN says where
};
struct View { std::string name, select; };

struct Document {
    std::string error;                      // why it cannot be drawn; empty = it can
    std::vector<std::string> problems;      // parts left out, a sentence each; the rest is drawn
    std::string form;                       // the id of its window
    std::map<std::string, Object> objects;
    std::map<std::string, std::vector<std::string>> children;   // in order
    std::vector<Props> fonts;
    std::vector<std::string> aliases;       // the ones with a table, in work area order
    std::vector<std::string> tables;        // their tables, in the same order
    std::vector<uidef::data::Relation> relations;
    std::map<std::string, View> views;      // by name in lower case
    // The record its text boxes show: the alias, and the field of each box.
    std::string record_alias;
    std::map<std::string, std::string> record_fields;

    std::string anchor() const;                 // the first alias, in capitals
    int slot(const std::string& alias) const;   // -1: it is not one of aliases
    // Every tab, in document order, as a menu row can name it.
    std::vector<uidef::menu::Screen> screens() const;
    // What the screen says to a person: each part's Caption and Message. say(text)
    // gives what to show in its place; the checker uses it to collect them.
    void say(const std::function<std::string(const std::string&)>& say);
};

Document read(const std::string& path);
// The same from rows already read; path is for the messages.
Document from(const uidef::rows::Rows& table, const std::string& path);

} // namespace uidef::document
