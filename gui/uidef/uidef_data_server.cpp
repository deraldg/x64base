// @dottalk.file v1
// subsystem: gui
// layer: host
// owns: the client-mode uidef::data provider (engine in x64base_sqld, reached over XWP)
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_data_server.cpp -- uidef::data::Provider over x64base_sqld.
//
// Owner 2026-12-17: "definitely go client mode, I want a server someday anyway"
// and "If people want to bind their gui to the engine that is fine, but we want
// a server". This is the client half of that: the same generated screens, no
// engine in the app's process, every question asked over XWP
// (docs/contracts/X64BASE_XWP_V1.md) with include/xwp/xwp_client.hpp.
//
// Chosen by the environment (the launcher's -Server switch sets it):
//   UIDEF_SERVER             host:port/database   e.g. 127.0.0.1:8766/cascade
//   UIDEF_SERVER_MEMBER      the member to log in as (needs data.sql.read)
//   UIDEF_SERVER_TOKEN_FILE  a file holding that member's token. The token is
//                            never taken from the command line or the
//                            environment itself, and never logged.
//
// What each seam call becomes on the wire:
//   cursor page()     SELECT <fields> FROM <table> [WHERE ..] [ORDER BY <pk>]
//                     with fetch_size = the grid's row limit (more rows CLOSEd)
//   set_filter()      a FOR of the shape FIELD = value (what a drill-down sends)
//                     becomes WHERE FIELD = value; any other FOR is refused and
//                     the status bar says so, rather than showing unfiltered rows
//   set_order_*()     ordered = ORDER BY the declared primary key (META kind 3,
//                     XWP 7.7a); physical = the server's natural order
//   status()          "row N / M" of the rows the grid holds; no record number
//                     crosses the wire (7.7a: rows are named by key only)
//   tables()          META kind 1; open_table() gives a listed table a slot of
//                     its own, so a default form never takes over the slot (and
//                     the staged edits) of a designed grid on the same table
//   describe()        META kind 6 (XWP 1.1): DESCRIBE's captions, formats,
//                     widths, hidden and help, read on the server
//   edit_*()          XWP 1.2 (J5): edit_begin reads the cell and the row's
//                     declared primary key; edit_stage sends
//                     UPDATE <table> SET <field> = <value> WHERE <key> = <value>
//                     inside a server transaction (TXN autocommit off), so the
//                     grid shows the staged value; edit_finish is TXN commit or
//                     rollback. One connection = one transaction: Commit edits
//                     in any grid commits every staged change. A table with no
//                     declared key, the key field itself, and a database the
//                     server serves read-only are refused with the reason.
//   close_all()       BYE; shutdown() closes the socket
//
// Values come back as xBase native text so the generated grid formats them the
// same way in both modes: DATE -> YYYYMMDD, BOOLEAN -> T/F, DECIMAL canonical
// text, integers as digits. Text arrives as UTF-8 (the server converts cp1252).

#include "uidef_data.hpp"
#include "uidef_rules.hpp"
#include "uidef_sql_literal.hpp"

#include "xwp/xwp_client.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <regex>
#include <sstream>

void uidef_host_release();   // wx_host.cpp: harmless when no engine was made

namespace {

using uidef::sqllit::quoted;
using uidef::sqllit::to_literal;
using uidef::sqllit::still_holds;

std::string upper(std::string v) {
    for (char& ch : v) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return v;
}

std::string trim(std::string v) {
    const auto b = v.find_first_not_of(" \t\r\n");
    v.erase(0, b == std::string::npos ? v.size() : b);
    const auto e = v.find_last_not_of(" \t\r\n");
    v.erase(e == std::string::npos ? 0 : e + 1);
    return v;
}

// Days since 1970-01-01 -> YYYYMMDD (Hinnant's civil_from_days).
std::string yyyymmdd(std::int64_t z) {
    z += 719468;
    const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    std::int64_t y = static_cast<std::int64_t>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;
    const unsigned m = mp < 10 ? mp + 3 : mp - 9;
    if (m <= 2) ++y;
    char buf[16];
    std::snprintf(buf, sizeof buf, "%04lld%02u%02u", static_cast<long long>(y), m, d);
    return buf;
}

std::string native_text(const xwp::Column& c, const xwp::Cell& v) {
    namespace J = xwp::jdbc;
    if (v.tag == xwp::kTagNull) return {};
    switch (c.jdbc_type) {
        case J::BIGINT: case J::INTEGER: return std::to_string(v.i);
        case J::DOUBLE: { std::ostringstream o; o.precision(15); o << v.d; return o.str(); }
        case J::BOOLEAN: return v.i ? "T" : "F";
        case J::DATE: return yyyymmdd(v.i);
        case J::TIMESTAMP_WITH_TIMEZONE: {
            const std::int64_t ms = v.i, day = (ms >= 0 ? ms : ms - 86399999) / 86400000;
            const std::int64_t s = (ms - day * 86400000) / 1000;
            char buf[16];
            std::snprintf(buf, sizeof buf, "%02lld:%02lld:%02lld", static_cast<long long>(s / 3600),
                          static_cast<long long>(s / 60 % 60), static_cast<long long>(s % 60));
            return yyyymmdd(day) + " " + buf;
        }
        case J::LONGVARBINARY: return v.bin.empty() ? std::string() : "(binary)";
        default: return v.text;
    }
}


class ServerProvider;

// The most rows one page read asks for (the server's max_batch_rows default).
constexpr std::size_t kMaxFetch = 5000;
// Slots open_table() hands out: past every work area a document can name.
constexpr int kOpenedSlots = 100000;

class ServerCursor final : public uidef::data::Cursor {
public:
    // select: a view's SELECT, sent as it is instead of a SELECT of the table,
    // which then only describes the columns (Provider::view).
    ServerCursor(ServerProvider& p, std::string table, std::vector<std::string> fields, int slot,
                 std::string view = {}, std::string select = {});
    ~ServerCursor() override;

    int slot() const override { return slot_; }
    void set_order_physical() override { ordered_ = false; }
    void set_order_ordered() override { ordered_ = true; }
    void set_filter(const std::string& for_expr) override;
    void focus() override;
    std::vector<dottalk::TupleRow> page(std::size_t max_rows) override;
    std::string status(std::uint64_t recno) override;
    bool field_text(const std::string& field, std::string& value, char& type) override;
    std::size_t reach() const override { return kMaxFetch; }

    const std::string& table() const { return table_; }
    // Row `n` (1-based, as page() numbers fragments): the field's native text and
    // type, and the primary key's. False when the row or a column is not held.
    bool cell(std::uint64_t n, const std::string& field, std::string& value, char& type, std::string& name) const;
    std::size_t rows_held() const { return rows_.size(); }
    const std::vector<xwp::Column>& columns() const { return cols_; }
    std::size_t shown() const { return shown_; }
    // The 1-based row whose `field` reads `value` (trimmed native text); 0 when none.
    std::uint64_t find_row(const std::string& field, const std::string& value) const;

private:
    std::string where_sql() const { return where_.empty() ? std::string() : " WHERE " + where_; }

    ServerProvider& p_;
    std::string table_;
    std::vector<std::string> fields_;   // empty = all
    int slot_;
    std::string view_, select_;         // a view's name and SELECT; empty = the table's rows
    bool ordered_ = false;
    std::string where_;                 // translated FOR; empty = none
    std::string refused_;               // a FOR this client cannot send
    std::vector<xwp::Column> cols_;     // as selected; may end with the hidden key
    std::size_t shown_ = 0;             // leading columns the grid shows
    std::vector<std::vector<std::string>> rows_;
    std::uint64_t total_ = 0;
    std::uint64_t cur_ = 0;             // 1-based row in rows_
    std::string error_;
};

class ServerProvider final : public uidef::data::Provider {
public:
    // Reads the environment once; the connection is made on first use.
    ServerProvider() {
        const char* s = std::getenv("UIDEF_SERVER");
        const std::string spec = s ? s : "";
        const auto colon = spec.find(':'), slash = spec.find('/');
        if (colon == std::string::npos || slash == std::string::npos || slash < colon) {
            error_ = "UIDEF_SERVER must be host:port/database (got '" + spec + "')";
            return;
        }
        host_ = spec.substr(0, colon);
        try { port_ = static_cast<std::uint16_t>(std::stoi(spec.substr(colon + 1, slash - colon - 1))); }
        catch (...) { error_ = "UIDEF_SERVER port is not a number"; return; }
        db_ = spec.substr(slash + 1);
        if (const char* m = std::getenv("UIDEF_SERVER_MEMBER")) member_ = m;
        if (const char* f = std::getenv("UIDEF_SERVER_TOKEN_FILE")) token_file_ = f;
        if (member_.empty() || token_file_.empty())
            error_ = "UIDEF_SERVER_MEMBER and UIDEF_SERVER_TOKEN_FILE are both needed";
    }

    // True when connected and logged in; otherwise error() says why.
    bool ensure() {
        if (client_.connected()) return true;
        if (gave_up_) return false;
        if (!error_.empty()) { gave_up_ = true; say(error_); return false; }
        std::string token;
        {
            std::ifstream in(token_file_, std::ios::binary);
            if (!in) return give_up("cannot read the token file " + token_file_);
            std::getline(in, token);
            token = trim(token);
            if (token.empty()) return give_up("the token file " + token_file_ + " is empty");
        }
        std::string err, display;
        // Ask for writes (XWP 1.2). A server older than 1.2 refuses read_only=0
        // with 0A000: connect again read-only and say why editing is off.
        const xwp::KV base = {{"blank_as_null", "1"}, {"application_name", "cascade_app"}};
        xwp::KV rw = base; rw.push_back({"read_only", "0"});
        bool asked_write = true;
        if (!client_.connect(host_, port_, db_, rw, "uidef-wx", err)) {
            if (err.rfind("0A000", 0) != 0 || !client_.connect(host_, port_, db_, base, "uidef-wx", err))
                return give_up("server " + where() + ": " + err);
            asked_write = false;
        }
        std::string access;
        if (client_.welcome())
            std::cout << "uidef_data_server: " << client_.welcome()->server_name << " "
                      << client_.welcome()->server_version << ", XWP 1." << client_.minor() << std::endl;
        if (client_.welcome()) for (const auto& [k, v] : client_.welcome()->params) if (k == "access") access = v;
        // 1.5: the server says which codes are unique and which fields need a
        // value, so the rules of uidef_rules.hpp hold here too. Without them the
        // app does not edit at all, rather than edit by fewer rules.
        writable_ = asked_write && client_.minor() >= 5 && access == "read_write";
        read_only_reason_ = !asked_write || client_.minor() < 5
            ? uidef::words::tr("The server speaks XWP {version}; editing needs 1.5. Build the server again and restart it.", {{"version", "1." + std::to_string(client_.minor())}})
            : access != "read_write" ? uidef::words::tr("The server serves database {database} read-only (sqld.json access).", {{"database", db_}})
            : std::string();
        if (!client_.auth(member_, token, err, &display))
            return give_up("server " + where() + ": login as " + member_ + " refused (" + err + ")");
        if (client_.minor() < 1)
            say("server " + where() + " speaks XWP 1.0: no display hints (captions show field names)");
        say("connected to " + where() + " as " + (display.empty() ? member_ : display) +
            (writable_ ? " (edits allowed)" : " (read-only: " + read_only_reason_ + ")"));
        return true;
    }

    void enroll(int slot, ServerCursor* c) { cursors_[slot] = c; }
    void forget(int slot, ServerCursor* c) {
        if (auto it = cursors_.find(slot); it != cursors_.end() && it->second == c) cursors_.erase(it);
        if (current_ == c) current_ = nullptr;
    }
    int staged() const { return staged_; }

    xwp::client::Client& client() { return client_; }
    const std::string& error() const { return error_; }
    std::string where() const { return db_ + " @ " + host_ + ":" + std::to_string(port_); }
    void say(const std::string& line) { std::cout << "uidef_server: " << line << "\n"; }

    // The table's declared primary key (7.7a); empty when it has none.
    std::string primary_key(const std::string& table) {
        const std::string t = upper(table);
        if (auto it = pk_.find(t); it != pk_.end()) return it->second;
        std::string key;
        if (ensure()) {
            const auto r = client_.meta(xwp::Meta::PrimaryKeys, actual_table(table));
            if (r.ok() && !r.rows.empty() && r.rows[0].size() > 3) key = r.rows[0][3].text;
        }
        pk_[t] = key;
        return key;
    }

    // Why a field of a declared UNIQUE key (META kind 8) is locked on a saved
    // row (uidef_rules.hpp); empty when it is in none. A list that cannot be
    // read locks the field and says why.
    std::string unique_code(const std::string& table, const std::string& field) {
        auto it = unique_.find(table);
        if (it == unique_.end()) {
            const auto r = client_.meta(xwp::Meta::UniqueKeys, table);
            if (!r.ok()) return uidef::words::tr("The server did not say which codes are unique: {why}", {{"why", r.message()}});
            it = unique_.emplace(table, std::map<std::string, std::string>{}).first;
            const auto fields = describe_table(table);
            for (const auto& row : r.rows)
                if (row.size() > 3 && upper(row[2].text) == upper(table))
                    it->second[upper(row[3].text)] = uidef::rules::locked_code(uidef::rules::caption_of(fields, row[3].text));
        }
        const auto found = it->second.find(upper(field));
        return found == it->second.end() ? std::string() : found->second;
    }

    // uidef_rules.hpp's check that an ID exists in the table it points to. The
    // declared relations are META kind 7.
    std::string no_such_parent(const std::string& table, const std::string& field, const std::string& typed) {
        if (trim(typed).empty()) return {};
        auto it = links_.find(table);
        if (it == links_.end()) {
            const auto r = client_.meta(xwp::Meta::ImportedKeys, table);
            if (!r.ok()) return uidef::words::tr("could not be checked, the table's links are unreadable: {why}", {{"why", r.message()}});
            // One row per field pair; a second pair of a relation has KEY_SEQ 2
            // and follows its first (contract 9i).
            std::vector<uidef::rules::Link> links;
            for (const auto& row : r.rows) {
                if (row.size() < 18 || upper(row[17].text) != "HARD" || upper(row[6].text) != upper(table)) continue;
                if (row[8].i == 1) links.push_back({row[7].text, row[2].text, row[3].text});
                else if (row[8].i == 2 && !links.empty()) links.pop_back();
            }
            it = links_.emplace(table, std::move(links)).first;
        }
        return uidef::rules::no_such_parent(it->second, field, typed,
            [this](const uidef::rules::Link& link, const std::string& value) { return in_parent(link, value); });
    }

    uidef::rules::Parent in_parent(const uidef::rules::Link& link, const std::string& value) {
        uidef::rules::Parent p;
        p.table = actual_table(link.parent);
        if (!names_.count(upper(link.parent))) { p.error = uidef::words::tr("There is no table {table} in this database.", {{"table", link.parent}}); return p; }
        for (const auto& d : describe_table(p.table)) {
            if (upper(d.name) != upper(link.parent_field)) continue;
            std::string literal;
            if (!to_literal(d.type, value, literal, p.error)) return p;
            const auto r = client_.query(uidef::rules::parent_sql(p.table, d.name, literal), 1);
            if (r.ok()) p.found = !r.rows.empty(); else p.error = r.message();
            return p;
        }
        p.error = uidef::words::tr("{table} has no field {field}.", {{"table", p.table}, {"field", link.parent_field}});
        return p;
    }

    void set_current(ServerCursor* c) { current_ = c; }

    // The server's own spelling of a table (META kind 1). A document writes
    // aliases in lower case and the files are CASCADE_Customers.dbf; on a
    // case-sensitive file system the server answers 42S02 for any other
    // spelling (measured, cloud Linux, 2026-12-17).
    std::string actual_table(const std::string& name) {
        if (names_.empty() && ensure()) {
            const auto r = client_.meta(xwp::Meta::Tables, "");
            if (r.ok()) for (const auto& row : r.rows) if (row.size() > 2) names_[upper(row[2].text)] = row[2].text;
        }
        const auto it = names_.find(upper(name));
        return it == names_.end() ? name : it->second;
    }

    void attach(const std::vector<uidef::data::Relation>& relations, const std::string& anchor) override {
        relations_ = relations;
        (void)anchor;
    }

    std::unique_ptr<uidef::data::Cursor> cursor(const std::string& spec, int slot,
                                                const std::string& anchor) override {
        // alias.* or a field list (alias.f, alias.g); the alias is the table's
        // base name (finding 2026-12-16: SOURCE alias must equal it).
        std::string table;
        std::vector<std::string> fields;
        std::stringstream ss(spec);
        for (std::string part; std::getline(ss, part, ',');) {
            part = trim(part);
            const auto dot = part.find('.');
            const std::string alias = dot == std::string::npos ? std::string() : part.substr(0, dot);
            const std::string field = dot == std::string::npos ? part : part.substr(dot + 1);
            if (table.empty() && !alias.empty()) table = alias;
            if (field != "*" && !field.empty()) fields.push_back(field);
        }
        if (table.empty()) table = anchor;
        tables_[slot] = table;
        return std::make_unique<ServerCursor>(*this, table, fields, slot);
    }

    // The server knows no views (WORKSPACE_VIEWS_SCOPING_V1.md, V-i): it is sent
    // the view's SELECT, and the rows come back like any other query's.
    std::unique_ptr<uidef::data::Cursor> view(const std::string& name, const std::string& select,
                                              const std::string& table, int slot) override {
        tables_[slot] = table;
        return std::make_unique<ServerCursor>(*this, table, std::vector<std::string>(), slot, name, select);
    }

    void home() override { current_ = nullptr; }

    std::vector<std::string> tables() override {
        std::vector<std::string> out;
        (void)actual_table("");   // reads the list on first use
        for (const auto& [key, name] : names_) out.push_back(name);
        return out;
    }

    uidef::data::OpenTable open_table(const std::string& name) override {
        uidef::data::OpenTable t;
        (void)actual_table("");
        const auto it = names_.find(upper(trim(name)));
        if (it == names_.end()) {
            t.error = error_.empty() ? uidef::words::tr("The server's database {database} has no table {table}.", {{"database", db_}, {"table", name}}) : error_;
            return t;
        }
        t.table = it->second;
        t.spec = t.table + ".*";
        t.slot = opened_++;
        tables_[t.slot] = t.table;
        return t;
    }

    void close_table(int slot) override { if (slot >= kOpenedSlots) tables_.erase(slot); }

    std::vector<cli::fielddisp::FieldDescription> describe(int slot) override {
        std::vector<cli::fielddisp::FieldDescription> out;
        const auto it = tables_.find(slot);
        return it == tables_.end() ? out : describe_table(it->second);
    }

    std::vector<cli::fielddisp::FieldDescription> describe_table(const std::string& name) {
        std::vector<cli::fielddisp::FieldDescription> out;
        if (!ensure() || client_.minor() < 1) return out;
        // Display hints change only by DDL DISPLAY, so one read per table per
        // session (start-up measured 156 META 6 calls, one before each grid).
        const std::string table = actual_table(name);
        if (const auto c = described_.find(table); c != described_.end()) return c->second;
        const auto r = client_.meta(xwp::Meta::Display, table);
        if (!r.ok()) { say("display hints for " + name + ": " + r.message()); return out; }
        for (const auto& row : r.rows) {
            if (row.size() < 22) continue;
            cli::fielddisp::FieldDescription d;
            d.name = row[3].text;
            d.ordinal = static_cast<int>(row[4].i);
            d.type = row[5].text.empty() ? 'C' : row[5].text[0];
            d.length = static_cast<unsigned>(row[6].i);
            d.decimals = static_cast<unsigned>(row[7].i);
            d.caption = row[8].text;        d.caption_prov = row[9].text;
            d.caption_msgid = row[10].text;
            d.format = row[11].text;        d.format_prov = row[12].text;
            d.display_width = static_cast<int>(row[13].i); d.display_width_prov = row[14].text;
            d.align = row[15].text;         d.align_prov = row[16].text;
            d.hidden = row[17].text == "YES"; d.hidden_prov = row[18].text;
            d.help = row[19].text;          d.help_prov = row[20].text;
            d.domain = row[21].text;
            if (row.size() > 23) { d.required = row[22].text == "YES"; d.default_value = row[23].text; }   // 1.5
            out.push_back(std::move(d));
        }
        uidef::words::own_fields(out);
        described_[table] = out;
        return out;
    }

    uidef::data::EditField edit_begin(int slot, std::uint64_t record, const std::string& field) override;
    std::string edit_stage(int slot, const uidef::data::EditField& field, const std::string& value) override;
    std::string edit_finish(int slot, bool commit) override;
    uidef::data::Staged staged(int slot) override {
        const auto it = staged_by_.find(slot);
        const int here = it == staged_by_.end() ? 0 : it->second;
        return {here, staged_ - here};
    }
    uidef::data::EditField row_delete_begin(int slot, std::uint64_t record) override;
    std::string row_delete(int slot, const uidef::data::EditField& row) override;
    uidef::data::NewRow row_add_begin(int slot) override;
    std::string row_add(int slot, const std::vector<std::pair<std::string, std::string>>& values,
                        std::string& key) override;
    std::uint64_t row_of_key(int slot, const std::string& key) override;

    // Rows of `child` that match the current row of the focused table.
    int match_count(const std::string& child) override;

    std::vector<std::string> tree_lines(int) override { return {}; }

    void detach() override { relations_.clear(); current_ = nullptr; }
    // BYE with edits staged: the server rolls them back (XWP 7.10).
    void close_all() override {
        if (staged_) say(std::to_string(staged_) + " staged edit(s) not committed; the server rolls them back");
        staged_ = 0; staged_by_.clear();
        client_.bye();
    }
    void shutdown() override {
        client_.close();
        uidef_host_release();
    }

private:
    bool give_up(const std::string& why) { error_ = why; gave_up_ = true; say(why); return false; }

    std::string host_, db_, member_, token_file_, error_;
    std::uint16_t port_ = 0;
    bool gave_up_ = false;
    xwp::client::Client client_;
    std::map<int, std::string> tables_;          // slot -> table
    int opened_ = kOpenedSlots;                  // the next open_table() slot
    std::map<std::string, std::vector<cli::fielddisp::FieldDescription>> described_;   // table -> hints
    std::map<std::string, std::string> pk_;      // TABLE -> key field
    std::map<std::string, std::map<std::string, std::string>> unique_;   // table -> UNIQUE key field -> why it is locked
    std::map<std::string, std::vector<uidef::rules::Link>> links_;       // table -> its HARD relations
    std::map<std::string, std::string> names_;   // TABLE -> the server's spelling
    std::vector<uidef::data::Relation> relations_;
    ServerCursor* current_ = nullptr;
    std::map<int, ServerCursor*> cursors_;       // slot -> its grid's cursor
    bool writable_ = false;                      // read_only=0 accepted on a read_write database
    std::string read_only_reason_;
    int staged_ = 0;                             // UPDATEs and DELETEs in the open server transaction
    std::map<int, int> staged_by_;               // the same, by the slot that staged them
    // The cell edit_begin read. `check` is the optimistic test (DQ-0047): the
    // field still holds what the grid showed, so a change someone else
    // committed since is refused, not overwritten. Empty for B, M, T and G.
    struct Begun { int slot = -1; std::uint64_t record = 0; std::string field, table, where, check, shown; char type = 'C'; };
    std::map<int, Begun> begun_;                 // by slot: two windows can each have a cell open
    Begun doomed_;                               // the row row_delete_begin named
    std::string stage(int slot, const std::string& sql);   // opens the transaction on the first staged change
    static std::string busy(const xwp::client::Result& r);   // 40001 "lock exists" in words
    // Why an UPDATE/DELETE ... WHERE key AND check touched nothing: gone, or changed.
    std::string why_untouched(const Begun& b);
};

ServerCursor::ServerCursor(ServerProvider& p, std::string table, std::vector<std::string> fields, int slot,
                           std::string view, std::string select)
    : p_(p), table_(std::move(table)), fields_(std::move(fields)), slot_(slot),
      view_(std::move(view)), select_(std::move(select)) {
    p_.enroll(slot_, this);
}

ServerCursor::~ServerCursor() { p_.forget(slot_, this); }

bool ServerCursor::cell(std::uint64_t n, const std::string& field, std::string& value, char& type,
                        std::string& name) const {
    if (n == 0 || n > rows_.size()) return false;
    const std::string want = upper(field);
    for (std::size_t i = 0; i < cols_.size(); ++i) {
        if (upper(cols_[i].name) != want) continue;
        value = rows_[n - 1][i];
        type = cols_[i].x64_type;
        name = cols_[i].name;
        return true;
    }
    return false;
}



uidef::data::EditField ServerProvider::edit_begin(int slot, std::uint64_t record, const std::string& field) {
    uidef::data::EditField f;
    begun_.erase(slot);
    if (!ensure()) { f.error = error_; return f; }
    const auto it = cursors_.find(slot);
    if (it == cursors_.end()) { f.error = uidef::words::tr("No grid is open for this table."); return f; }
    const ServerCursor& c = *it->second;
    std::string value, name; char type = 'C';
    if (!c.cell(record, field, value, type, name)) { f.error = uidef::words::tr("That row is not loaded; refresh the grid."); return f; }
    f.field_name = name; f.record = record; f.text = trim(value); f.title = name;
    if (!writable_) { f.reason = read_only_reason_; return f; }
    const std::string table = actual_table(c.table());
    const std::string key = primary_key(c.table());
    if (key.empty()) {
        f.reason = uidef::words::tr("Table {table} has no declared primary key, so over the server it is read-only (rows are named by their key, never by position).", {{"table", table}});
        return f;
    }
    if (upper(key) == upper(name)) {
        f.key = true;
        f.reason = uidef::words::tr("Field {field} is the table's primary key. The engine mints it when a row is created and never changes it.", {{"field", name}});
        return f;
    }
    if (f.reason = unique_code(table, name); !f.reason.empty()) return f;
    std::string kv, kname, lit, err; char kt = 'N';
    if (!c.cell(record, key, kv, kt, kname) || !to_literal(kt, kv, lit, err) || lit == "NULL") {
        f.error = uidef::words::tr("The row's key {key} is not loaded; refresh the grid.", {{"key", key}});
        return f;
    }
    if (std::string probe, perr; !to_literal(type, f.text, probe, perr) && perr == uidef::sqllit::not_edited(type)) {
        f.reason = perr;
        return f;
    }
    f.editable = true;
    begun_[slot] = Begun{slot, record, name, table, kname + " = " + lit, still_holds(name, type, value), f.text, type};
    return f;
}

std::string ServerProvider::edit_stage(int slot, const uidef::data::EditField& field, const std::string& value) {
    const Begun begun = begun_[slot];
    if (begun.slot != slot || begun.record != field.record || upper(begun.field) != upper(field.field_name))
        return uidef::words::tr("Open the cell again before changing it.");
    std::string lit, err;
    if (!to_literal(begun.type, value, lit, err)) return err;
    if (!ensure()) return error_;
    if (const std::string none = no_such_parent(begun.table, begun.field, value); !none.empty()) return none;
    const std::string said = stage(slot, "UPDATE " + begun.table + " SET " + begun.field + " = " + lit +
                                   " WHERE " + begun.where + (begun.check.empty() ? "" : " AND " + begun.check));
    if (said == "0") return why_untouched(begun);
    return said;
}

// One staged statement. The first opens the server transaction (XWP 7.11).
// "" when it touched a row, "0" when it touched none, else the message.
std::string ServerProvider::stage(int slot, const std::string& sql) {
    if (staged_ == 0) {
        const auto off = client_.txn(xwp::Txn::AutocommitOff);
        if (!off.ok()) return uidef::words::tr("Could not start a transaction: {why}", {{"why", off.message()}});
    }
    const auto r = client_.query(sql);
    for (const auto& n : r.notices) say(n.state + " " + n.message);
    if (r.ok() && r.affected > 0) { staged_ += 1; staged_by_[slot] += 1; return {}; }
    // A refused statement can end the whole server transaction (40001 "lock
    // exists; the transaction was rolled back": another app holds the table
    // while its own edits are staged). READY then says no transaction is open,
    // so the earlier staged changes are gone too: say so and stop counting
    // them, or Commit edits would report changes the server never wrote
    // (measured by uidef_two_client_test S2c, metadata viewer M5c).
    if (!r.ok() && r.transport.empty() && staged_ > 0 && !r.in_transaction) {
        const int lost = staged_;
        staged_ = 0; staged_by_.clear();
        const auto on = client_.txn(xwp::Txn::AutocommitOn);
        if (!on.ok()) say("autocommit on: " + on.message());
        return busy(r) + " " + uidef::words::tr("The server rolled back this connection's transaction, so the {n} change(s) staged before it were not written either. Refresh the grids and make them again.",
                                                {{"n", std::to_string(lost)}});
    }
    // Nothing staged: with nothing else staged either, leave manual mode, so the
    // connection is as it was (an Add row must not land in an open transaction).
    if (staged_ == 0) {
        const auto on = client_.txn(xwp::Txn::AutocommitOn);
        if (!on.ok()) say("autocommit on: " + on.message());
    }
    return r.ok() ? std::string("0") : busy(r);
}

// A lock refusal in words a person can act on, with the server's own text after it.
std::string ServerProvider::busy(const xwp::client::Result& r) {
    const std::string m = r.message();
    // Record-level writers (DQ-0161, RL-1): HYT00 means another app holds this
    // ROW; this connection's other staged edits are untouched.
    if (m.find("HYT00") != std::string::npos)
        return uidef::words::tr("Another user is changing this row and has not committed yet. Nothing staged for this cell; your other staged edits are kept. Try again after they commit or roll back.") + " (" + m + ")";
    if (m.find("lock exists") == std::string::npos) return m;
    return uidef::words::tr("Another user is changing this table and has not committed yet, so it is locked until they commit or roll back. Nothing staged; try again after that.") + " (" + m + ")";
}

std::string ServerProvider::why_untouched(const Begun& b) {
    // b.where is "KEY = literal"; with no field (a delete) the key itself is read.
    const std::string what = b.field.empty() ? b.where.substr(0, b.where.find(' ')) : b.field;
    const auto now = client_.query("SELECT " + what + " FROM " + b.table + " WHERE " + b.where);
    if (now.ok() && now.rows.empty())
        return uidef::words::tr("No row has {key} any more; someone deleted it. Nothing staged; refresh the grid.", {{"key", b.where}});
    const std::string blank = uidef::words::tr("(blank)"), was = b.shown.empty() ? blank : b.shown;
    std::string is;
    if (now.ok() && !now.rows.empty() && !now.rows[0].empty() && !now.cols.empty())
        is = trim(native_text(now.cols[0], now.rows[0][0]));
    if (b.field.empty()) return uidef::words::tr("Someone changed this row since the grid read it. Nothing staged; refresh the grid and try again.");
    return uidef::words::tr("Someone changed this row since the grid read it: {field} was {before}, now {after}. Nothing staged; refresh the grid and try again.",
                            {{"field", b.field}, {"before", was}, {"after", is.empty() ? blank : is}});
}

std::string ServerProvider::edit_finish(int, bool commit) {
    if (!ensure()) return error_;
    if (staged_ == 0) return uidef::data::nothing_to(commit);
    const int n = staged_;
    const auto r = client_.txn(commit ? xwp::Txn::Commit : xwp::Txn::Rollback);
    staged_ = 0; staged_by_.clear();
    const auto on = client_.txn(xwp::Txn::AutocommitOn);
    if (!r.ok()) return uidef::words::tr(commit ? "Commit failed: {why}" : "Rollback failed: {why}", {{"why", r.message()}});
    if (!on.ok()) say("autocommit on: " + on.message());
    return uidef::rules::finished(commit, n);
}

// ---- rows (DQ-0047) --------------------------------------------------------

uidef::data::EditField ServerProvider::row_delete_begin(int slot, std::uint64_t record) {
    uidef::data::EditField f;
    doomed_ = Begun{};
    if (!ensure()) { f.error = error_; return f; }
    const auto it = cursors_.find(slot);
    if (it == cursors_.end()) { f.error = uidef::words::tr("No grid is open for this table."); return f; }
    const ServerCursor& c = *it->second;
    f.record = record;
    const std::string table = actual_table(c.table());
    if (!writable_) { f.reason = read_only_reason_; return f; }
    const std::string key = primary_key(c.table());
    if (key.empty()) {
        f.reason = uidef::words::tr("Table {table} has no declared primary key, so over the server it is read-only.", {{"table", table}});
        return f;
    }
    std::string kv, kname, lit, err; char kt = 'N';
    if (!c.cell(record, key, kv, kt, kname) || !to_literal(kt, kv, lit, err) || lit == "NULL") {
        f.error = uidef::words::tr("That row is not loaded; refresh the grid.");
        return f;
    }
    // The confirmation names the row by its key and the first shown fields.
    std::string text = kname + " " + trim(kv);
    std::string check;
    std::size_t named = 0;
    for (std::size_t i = 0; i < c.shown() && i < c.columns().size(); ++i) {
        const auto& col = c.columns()[i];
        if (upper(col.name) == upper(key)) continue;
        std::string v, n; char t = 'C';
        if (!c.cell(record, col.name, v, t, n)) continue;
        if (named < 3 && !trim(v).empty()) { text += ", " + trim(v); ++named; }
        // Every shown field still reads what the grid showed (optimistic, as edits).
        const std::string h = still_holds(n, t, v);
        if (!h.empty()) check += (check.empty() ? "" : " AND ") + h;
    }
    f.title = uidef::words::tr("Delete row");
    f.text = text;
    f.field_name = kname;
    f.editable = true;
    doomed_ = Begun{slot, record, std::string(), table, kname + " = " + lit, check, text, kt};
    return f;
}

std::string ServerProvider::row_delete(int slot, const uidef::data::EditField& row) {
    if (doomed_.slot != slot || doomed_.record != row.record) return uidef::words::tr("Select the row again before deleting it.");
    if (!ensure()) return error_;
    const Begun b = doomed_;
    doomed_ = Begun{};
    const std::string said = stage(slot, "DELETE FROM " + b.table + " WHERE " + b.where +
                                   (b.check.empty() ? "" : " AND " + b.check));
    if (said == "0") return why_untouched(b);
    return said;
}

uidef::data::NewRow ServerProvider::row_add_begin(int slot) {
    uidef::data::NewRow r;
    if (!ensure()) { r.error = error_; return r; }
    const auto it = cursors_.find(slot);
    if (it == cursors_.end()) { r.error = uidef::words::tr("No grid is open for this table."); return r; }
    const ServerCursor& c = *it->second;
    if (!writable_) { r.reason = read_only_reason_; return r; }
    const std::string table = actual_table(c.table());
    r.key = primary_key(c.table());
    if (r.key.empty()) {
        r.reason = uidef::words::tr("Table {table} has no declared primary key, so over the server it is read-only.", {{"table", table}});
        return r;
    }
    if (staged_ > 0) {
        r.reason = uidef::rules::finish_first(staged_);
        return r;
    }
    uidef::rules::add_form(r, describe(slot));
    return r;
}

std::string ServerProvider::row_add(int slot, const std::vector<std::pair<std::string, std::string>>& values,
                                    std::string& key) {
    key.clear();
    const auto nr = row_add_begin(slot);
    if (!nr.error.empty()) return nr.error;
    if (!nr.reason.empty()) return nr.reason;
    std::string names, lits;
    const std::string table = actual_table(cursors_.at(slot)->table());
    if (const std::string wrong = uidef::rules::insert_lists(nr, values,
            [&](const std::string& f, const std::string& v) { return no_such_parent(table, f, v); }, names, lits);
        !wrong.empty()) return wrong;
    const auto r = client_.query("INSERT INTO " + table + " (" + names + ") VALUES (" + lits + ")");
    for (const auto& n : r.notices) say(n.state + " " + n.message);
    if (!r.ok()) return uidef::sqllit::plain_refusal(r.message(), nr.fields, nr.captions);
    if (r.affected != 1) return uidef::words::tr("The server added {n} rows; expected 1.", {{"n", std::to_string(r.affected)}});
    // XWP 1.3 7.12: the key COMMIT minted comes back as a one-column result.
    if (!r.rows.empty() && !r.rows[0].empty() && !r.cols.empty()) key = trim(native_text(r.cols[0], r.rows[0][0]));
    if (key.empty()) say("INSERT into " + table + ": the server returned no key");
    return {};
}

std::uint64_t ServerProvider::row_of_key(int slot, const std::string& key) {
    const auto it = cursors_.find(slot);
    if (it == cursors_.end() || key.empty()) return 0;
    const std::string k = primary_key(it->second->table());
    return k.empty() ? 0 : it->second->find_row(k, key);
}

std::uint64_t ServerCursor::find_row(const std::string& field, const std::string& value) const {
    const std::string want = upper(field);
    for (std::size_t i = 0; i < cols_.size(); ++i) {
        if (upper(cols_[i].name) != want) continue;
        for (std::size_t n = 0; n < rows_.size(); ++n)
            if (i < rows_[n].size() && trim(rows_[n][i]) == trim(value)) return n + 1;
        return 0;
    }
    return 0;
}

void ServerCursor::set_filter(const std::string& for_expr) {
    refused_.clear();
    where_.clear();
    const std::string e = trim(for_expr);
    if (e.empty()) return;
    // The drill-down's shape (uidef_wx.py uidef_drill): FIELD = number, or FIELD = "text".
    static const std::regex shape(R"re(^([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(-?[0-9]+(\.[0-9]+)?|"([^"]*)"|'([^']*)')$)re");
    std::smatch m;
    if (!std::regex_match(e, m, shape)) { refused_ = e; return; }
    const std::string value = m[4].matched ? quoted(m[4].str()) : m[5].matched ? quoted(m[5].str()) : m[2].str();
    where_ = m[1].str() + " = " + value;
}

void ServerCursor::focus() { p_.set_current(this); }

std::vector<dottalk::TupleRow> ServerCursor::page(std::size_t max_rows) {
    focus();
    rows_.clear(); cols_.clear(); total_ = 0; cur_ = 0; error_.clear();
    std::vector<dottalk::TupleRow> out;
    if (!refused_.empty()) {
        error_ = "filter not sent to the server (only FIELD = value is): " + refused_;
        p_.say(table_ + ": " + error_);
        return out;
    }
    if (!p_.ensure()) { error_ = p_.error(); return out; }
    std::string list;
    for (std::size_t i = 0; i < fields_.size(); ++i) list += (i ? ", " : "") + fields_[i];
    // XWP 7.7a: keep the key in every row even when the grid does not show it,
    // so an edit can name the row. It is selected last and not shown.
    bool key_added = false;
    if (!fields_.empty()) {
        const std::string key = p_.primary_key(table_);
        bool listed = key.empty();
        for (const auto& f : fields_) listed |= upper(f) == upper(key);
        if (!listed) { list += ", " + key; key_added = true; }
    }
    if (list.empty()) list = "*";
    const std::string table = p_.actual_table(table_);
    std::string sql = "SELECT " + list + " FROM " + table + where_sql();
    if (ordered_) {
        const std::string key = p_.primary_key(table_);
        if (!key.empty()) sql += " ORDER BY " + key;
    }
    if (!select_.empty()) {
        if (!where_.empty()) { error_ = "a view takes no filter: " + where_; return out; }
        sql = select_;
    }
    // A view is read whole, up to the cap, so its rows are counted here.
    const auto max = static_cast<std::uint32_t>(!select_.empty() ? kMaxFetch
        : std::max<std::size_t>(1, std::min(max_rows, kMaxFetch)));
    auto r = p_.client().query(sql, max);
    if (!r.ok()) { error_ = r.message(); p_.say(table_ + ": " + error_); return out; }
    cols_ = r.cols;
    // A view's "so.Status" is the describing table's field Status.
    if (!select_.empty())
        for (auto& c : cols_)
            if (const auto dot = c.name.rfind('.'); dot != std::string::npos) c.name.erase(0, dot + 1);
    shown_ = cols_.size() - (key_added && !cols_.empty() ? 1 : 0);
    total_ = r.rows.size();
    if (!select_.empty() && r.rows.size() > max_rows) r.rows.resize(max_rows);
    if (r.more && select_.empty()) {
        const auto n = p_.client().query("SELECT COUNT(*) FROM " + table + where_sql());
        if (n.ok() && !n.rows.empty() && !n.rows[0].empty())
            total_ = static_cast<std::uint64_t>(n.rows[0][0].tag == xwp::kTagValue
                ? (n.rows[0][0].text.empty() ? n.rows[0][0].i : std::stoll(n.rows[0][0].text)) : 0);
    }
    std::vector<dottalk::TupleColumn> tcols;
    for (std::size_t ci = 0; ci < shown_; ++ci) {
        const auto& c = cols_[ci];
        dottalk::TupleColumn t;
        t.name = c.name; t.area_slot = slot_; t.field = c.name;
        t.ftype = c.x64_type; t.flen = static_cast<int>(c.length); t.fdec = c.scale;
        tcols.push_back(std::move(t));
    }
    const dottalk::TupleColumns shared_cols(std::move(tcols));   // B2: one header for the page
    std::uint64_t n = 0;
    for (const auto& row : r.rows) {
        ++n;
        std::vector<std::string> vals;
        for (std::size_t i = 0; i < row.size() && i < cols_.size(); ++i) vals.push_back(native_text(cols_[i], row[i]));
        dottalk::TupleRow t;
        t.columns = shared_cols;
        t.values.assign(vals.begin(), vals.begin() + static_cast<std::ptrdiff_t>(std::min(shown_, vals.size())));
        dottalk::TupleFragment f;
        f.area_slot = slot_;
        f.recno = n;   // the row's place in this result, not a record number
        t.fragments.push_back(f);
        out.push_back(std::move(t));
        rows_.push_back(std::move(vals));
    }
    if (!rows_.empty()) cur_ = 1;
    return out;
}

std::string ServerCursor::status(std::uint64_t recno) {
    focus();
    if (recno > 0 && recno <= rows_.size()) cur_ = recno;
    const std::string where = "SERVER " + p_.where() +
        (view_.empty() ? "  [" + p_.actual_table(table_) + "]" : "  LIVE  [" + view_ + "]");
    if (!error_.empty()) return where + "  " + error_;
    std::ostringstream o;
    o << where << "  " << uidef::words::tr("row {n} / {all}", {{"n", std::to_string(cur_)}, {"all", std::to_string(total_)}});
    if (total_ > rows_.size()) o << " " << uidef::words::tr("({n} shown)", {{"n", std::to_string(rows_.size())}});
    if (p_.staged()) o << "  " << uidef::words::tr("[{n} staged, not committed]", {{"n", std::to_string(p_.staged())}});
    return o.str();
}

bool ServerCursor::field_text(const std::string& field, std::string& value, char& type) {
    if (cur_ == 0 || cur_ > rows_.size()) return false;
    const std::string want = upper(field);
    for (std::size_t i = 0; i < cols_.size(); ++i) {
        if (upper(cols_[i].name) != want) continue;
        type = cols_[i].x64_type;
        value = trim(rows_[cur_ - 1][i]);
        return true;
    }
    return false;
}

int ServerProvider::match_count(const std::string& child) {
    if (!current_) return 0;
    for (const auto& r : relations_) {
        if (upper(r.child) != upper(child) || upper(r.parent) != upper(current_->table())) continue;
        std::string v; char t = 'C';
        if (!current_->field_text(r.on, v, t) || !ensure()) return 0;
        const bool num = t == 'N' || t == 'F' || t == 'I' || t == 'B' || t == 'Y';
        const auto n = client_.query("SELECT COUNT(*) FROM " + actual_table(child) + " WHERE " + r.on + " = " +
                                     (num ? (v.empty() ? std::string("0") : v) : uidef::sqllit::quoted(v)));
        if (!n.ok() || n.rows.empty() || n.rows[0].empty()) return 0;
        const auto& c = n.rows[0][0];
        return static_cast<int>(c.text.empty() ? c.i : std::stoll(c.text));
    }
    return 0;
}

}  // namespace

namespace uidef::data {
// Called by provider() (uidef_data_local.cpp) when UIDEF_SERVER is set.
Provider& server_provider() {
    static ServerProvider p;
    return p;
}
std::unique_ptr<Provider> make_server_provider() { return std::make_unique<ServerProvider>(); }
}  // namespace uidef::data
