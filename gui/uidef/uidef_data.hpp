// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: the data seam between a generated UIDEF frontend and its engine
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_data.hpp -- the ONLY way a generated wx frontend reaches data.
//
// Owner 2026-12-17: "we went from a client gui to a locked in gui?" ... "the gui
// can send a message to the engine to close the files" ... "definitely go client
// mode, I want a server someday anyway". Ruled the same morning: seam now, the
// in-process provider first; a client provider (engine in its own process,
// reached over a socket; x64base_sqld in the JDBC plan) comes later without the
// generated screens changing.
//
// Prior art: ADO.NET and JDBC providers (screens talk to an interface, the
// transport plugs in behind it); Firebird and H2 (one engine, embedded or
// server, same client API). In the tree: TupleStream (contract 4c) was already
// the row contract; this header widens it to everything a frame asks for.
//
// Every call is a MESSAGE in the sense a client needs: plain values in, plain
// values out (TupleRow, FieldDescription, strings). Nothing here hands out an
// engine, an area or a pointer into one, so a socket can carry each call as is.
//
// Implementations: uidef_data_local.cpp (in-process, over the host's engine) and
// uidef_data_server.cpp (client mode, over x64base_sqld; built into cascade_app).
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "uidef_words.hpp"

#include "tuple_stream.hpp"          // dottalk::TupleRow / TupleColumn (src/cli)
#include "cli/field_display.hpp"     // cli::fielddisp::FieldDescription

namespace uidef::data {

// One SOURCE relation: parent.on == child.on (the only shape SOURCE says today).
struct Relation {
    std::string parent, child, on;
};

// One grid's view of one table (or alias.* spec) in one work area.
class Cursor {
public:
    virtual ~Cursor() = default;
    virtual int slot() const = 0;
    virtual void set_order_physical() = 0;
    virtual void set_order_ordered() = 0;
    // A FOR expression; empty clears it.
    virtual void set_filter(const std::string& for_expr) = 0;
    // Make this cursor's table the current one (selection + relation anchor).
    virtual void focus() = 0;
    // From the top: at most max_rows rows (focuses first).
    virtual std::vector<dottalk::TupleRow> page(std::size_t max_rows) = 0;
    // Focus, move to recno (0 = stay), and return the status line.
    virtual std::string status(std::uint64_t recno) = 0;
    // A field of the current record, trimmed; type gets the field's type code.
    // Returns false when the table has no such field.
    virtual bool field_text(const std::string& field, std::string& value, char& type) = 0;

    // DQ-0134 (Workbench shared grids, phase 2). These have defaults, so a
    // provider that does not know them still works; it answers more slowly
    // (paging) or with less (state, current record).
    //
    // Rows skip+1 .. skip+max_rows of what page() would show (first, previous,
    // next page). Skipped rows count after the filter and SET DELETED, like
    // the rows shown.
    virtual std::vector<dottalk::TupleRow> page_from(std::size_t skip, std::size_t max_rows) {
        auto rows = page(skip + max_rows);
        rows.erase(rows.begin(), rows.begin() + static_cast<std::ptrdiff_t>(std::min(skip, rows.size())));
        return rows;
    }
    // What each record is right now, for a grid's State column: one call per
    // page, so a socket carries it as one message.
    enum class RowState { Current, Deleted, DeletePending, Buffered };
    virtual std::vector<RowState> states(const std::vector<std::uint64_t>& records) {
        return std::vector<RowState>(records.size(), RowState::Current);
    }
    // Would page() give the rows the last page() gave? Unknown: this cursor
    // cannot tell for certain, and the caller reads again. Same is a promise
    // that covers what other programs wrote too, so a list may keep its rows
    // when its tab comes back (owner "yes" 2026-12-25 PT) and still re-read by
    // itself when something changed (owner 2026-12-17: "shouldn't it be
    // automatic").
    enum class Since { Unknown, Same, Changed };
    virtual Since since_read() { return Since::Unknown; }
    // The table's current record (0 = none or not known).
    virtual std::uint64_t current_record() { return 0; }
    // How many rows of a table page_from() can reach (0 = all of them). Over
    // the server one read is capped, and SQLSEL has no OFFSET to go past it.
    virtual std::size_t reach() const { return 0; }
};

// A table opened by name, for a form no document describes (default form).
// error says why it could not be opened; spec is what cursor() takes.
struct OpenTable {
    std::string error;
    std::string table;      // the table's own spelling
    std::string spec;       // alias.*
    int slot = -1;
};

// One field of one record, read for editing. error or reason says why not.
struct EditField {
    std::string error;          // could not read it
    std::string reason;         // read, but not editable here
    bool editable = false;
    bool key = false;           // the primary key, which the engine makes
    std::string title, text, field_name;
    int field1 = 0;
    std::uint64_t handle = 0, record = 0;
};

// Changes staged and not yet written. here: through this slot. elsewhere: in
// other windows. Commit edits and Roll back take both, in every provider
// (owner 2026-12-25 PT): an app's staged changes are one transaction.
struct Staged { int here = 0, elsewhere = 0; };
// What edit_finish() says when nothing is staged; it then does nothing.
inline std::string nothing_to(bool commit) {
    return words::tr(commit ? "There is nothing to commit." : "There is nothing to roll back.");
}

// A new row's form (DQ-0047): the fields the user fills, in grid order, and the
// key the server mints. error or reason says why rows cannot be added here.
struct NewRow {
    std::string error, reason;
    std::string key;                       // the declared primary key field
    std::vector<std::string> fields;       // fields the form asks for (never the key)
    std::vector<std::string> captions;     // same order; the stored caption or the name
    std::vector<char> types;               // same order; x64 type letters
    std::vector<char> required;            // same order; 1 = a value must be typed (AIF-184: the
                                           // field's rule asks for one and it has no default)
    std::vector<std::string> defaults;     // same order; what a blank box gets, "" = nothing
};

class Provider {
public:
    virtual ~Provider() = default;

    // The document's relation graph; anchor is the document's first alias.
    virtual void attach(const std::vector<Relation>& relations, const std::string& anchor) = 0;
    // spec is the grid's BINDING (alias.* or a field list), slot its driving area.
    virtual std::unique_ptr<Cursor> cursor(const std::string& spec, int slot,
                                           const std::string& anchor) = 0;
    // The rows of a saved SELECT, run again at every page(), so a report
    // follows its tables. table, open in slot, only describes the columns
    // (captions, formats). Read-only: no filter and no edits. Null: this
    // provider cannot run a SELECT, and the caller says so.
    virtual std::unique_ptr<Cursor> view(const std::string& name, const std::string& select,
                                         const std::string& table, int slot) {
        (void)name; (void)select; (void)table; (void)slot;
        return nullptr;
    }
    // Back to the document's home: area 0, the document's anchor.
    virtual void home() = 0;
    // The tables this provider's database holds, by name, sorted; and one of
    // them opened for a form that is in no document (DESCRIBE step D5, the
    // default form). A table the app already has open answers with that area,
    // so its staged edits show and nothing is opened twice. Each open_table()
    // that worked is paid back with one close_table(), which closes only what
    // open_table() itself opened. Drop the table's cursors first.
    virtual std::vector<std::string> tables() { return {}; }
    virtual OpenTable open_table(const std::string& name) {
        OpenTable t;
        t.error = words::tr("This app cannot open {table}: its data source has no table list.", {{"table", name}});
        return t;
    }
    virtual void close_table(int slot) { (void)slot; }
    // DESCRIBE for the table in slot: captions, formats, widths, hidden.
    virtual std::vector<cli::fielddisp::FieldDescription> describe(int slot) = 0;

    // Staged editing (the Workbench path in-process). Strings are messages for
    // the user; empty means it worked.
    virtual EditField edit_begin(int slot, std::uint64_t record, const std::string& field) = 0;
    virtual std::string edit_stage(int slot, const EditField& field, const std::string& value) = 0;
    virtual std::string edit_finish(int slot, bool commit) = 0;
    // What edit_finish(slot, ...) would write or drop now.
    virtual Staged staged(int slot) { (void)slot; return {}; }

    // Rows (DQ-0047). A delete is staged like an edit (Commit edits writes it);
    // row_delete_begin's text is what the confirmation names. An add writes at
    // once, because a row's key is minted only when it is written (XWP 1.3);
    // `key` gets the minted key. row_of_key is the grid row (the fragment recno
    // the cursor gave it) holding that key after a refill; 0 when not shown.
    virtual EditField row_delete_begin(int slot, std::uint64_t record) = 0;
    virtual std::string row_delete(int slot, const EditField& row) = 0;
    virtual NewRow row_add_begin(int slot) = 0;
    virtual std::string row_add(int slot, const std::vector<std::pair<std::string, std::string>>& values,
                                std::string& key) = 0;
    virtual std::uint64_t row_of_key(int slot, const std::string& key) = 0;

    // Another program of the app is about to change the tables (uidef_work.hpp).
    // step_aside() closes them, and come_back() opens the same ones in the same
    // places, so what was added shows (a table held open keeps the row count it
    // had). Each says why it could not; empty means it did. No list is read in
    // between. Over a server there is nothing of the app's own to close, and
    // the tables are not where the app's program would look.
    virtual std::string step_aside() {
        return words::tr("This step works on the app's own copy of the tables, and this app reads them from a server.");
    }
    virtual std::string come_back() { return {}; }

    // Relation read-outs for summary and tree frames.
    virtual int match_count(const std::string& child) = 0;
    virtual std::vector<std::string> tree_lines(int max_depth) = 0;

    // The exit messages, in order: relations off, close the files, shut down.
    virtual void detach() = 0;
    virtual void close_all() = 0;
    virtual void shutdown() = 0;
};

// The host supplies the provider (gui/uidef/wx_host.cpp: in-process). A build
// with UIDEF_WITH_SERVER answers from server_provider() instead when the
// environment names a server (UIDEF_SERVER=host:port/database).
Provider& provider();
Provider& server_provider();
// A second, independent server provider (its own connection and transaction),
// reading UIDEF_SERVER* from the environment when it is made. The app uses the
// single server_provider(); this lets a test run two apps' data layers in one
// process (metadata viewer M5c, DQ-0095: two clients over one server).
std::unique_ptr<Provider> make_server_provider();

} // namespace uidef::data
