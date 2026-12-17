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
//   describe()        META kind 6 (XWP 1.1): DESCRIBE's captions, formats,
//                     widths, hidden and help, read on the server
//   edit_*()          refused until J5 (writes by primary key)
//   close_all()       BYE; shutdown() closes the socket
//
// Values come back as xBase native text so the generated grid formats them the
// same way in both modes: DATE -> YYYYMMDD, BOOLEAN -> T/F, DECIMAL canonical
// text, integers as digits. Text arrives as UTF-8 (the server converts cp1252).

#include "uidef_data.hpp"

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

// SQL text literal.
std::string quoted(const std::string& v) {
    std::string out = "'";
    for (char ch : v) { if (ch == '\'') out += '\''; out += ch; }
    return out + "'";
}

class ServerProvider;

class ServerCursor final : public uidef::data::Cursor {
public:
    ServerCursor(ServerProvider& p, std::string table, std::vector<std::string> fields, int slot)
        : p_(p), table_(std::move(table)), fields_(std::move(fields)), slot_(slot) {}

    int slot() const override { return slot_; }
    void set_order_physical() override { ordered_ = false; }
    void set_order_ordered() override { ordered_ = true; }
    void set_filter(const std::string& for_expr) override;
    void focus() override;
    std::vector<dottalk::TupleRow> page(std::size_t max_rows) override;
    std::string status(std::uint64_t recno) override;
    bool field_text(const std::string& field, std::string& value, char& type) override;

    const std::string& table() const { return table_; }

private:
    std::string where_sql() const { return where_.empty() ? std::string() : " WHERE " + where_; }

    ServerProvider& p_;
    std::string table_;
    std::vector<std::string> fields_;   // empty = all
    int slot_;
    bool ordered_ = false;
    std::string where_;                 // translated FOR; empty = none
    std::string refused_;               // a FOR this client cannot send
    std::vector<xwp::Column> cols_;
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
        if (!client_.connect(host_, port_, db_, {{"blank_as_null", "1"}, {"application_name", "cascade_app"}},
                             "uidef-wx", err))
            return give_up("server " + where() + ": " + err);
        if (!client_.auth(member_, token, err, &display))
            return give_up("server " + where() + ": login as " + member_ + " refused (" + err + ")");
        if (client_.minor() < 1)
            say("server " + where() + " speaks XWP 1.0: no display hints (captions show field names)");
        say("connected to " + where() + " as " + (display.empty() ? member_ : display));
        return true;
    }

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

    void home() override { current_ = nullptr; }

    std::vector<cli::fielddisp::FieldDescription> describe(int slot) override {
        std::vector<cli::fielddisp::FieldDescription> out;
        const auto it = tables_.find(slot);
        if (it == tables_.end() || !ensure() || client_.minor() < 1) return out;
        const auto r = client_.meta(xwp::Meta::Display, actual_table(it->second));
        if (!r.ok()) { say("display hints for " + it->second + ": " + r.message()); return out; }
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
            out.push_back(std::move(d));
        }
        return out;
    }

    uidef::data::EditField edit_begin(int, std::uint64_t, const std::string&) override {
        uidef::data::EditField f;
        f.error = "Editing over the server comes with writes by primary key (J5). This window is read-only.";
        return f;
    }
    std::string edit_stage(int, const uidef::data::EditField&, const std::string&) override {
        return "Editing over the server comes with writes by primary key (J5).";
    }
    std::string edit_finish(int, bool) override {
        return "Nothing is staged: editing over the server comes with writes by primary key (J5).";
    }

    // Rows of `child` that match the current row of the focused table.
    int match_count(const std::string& child) override;

    std::vector<std::string> tree_lines(int) override { return {}; }

    void detach() override { relations_.clear(); current_ = nullptr; }
    void close_all() override { client_.bye(); }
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
    std::map<std::string, std::string> pk_;      // TABLE -> key field
    std::map<std::string, std::string> names_;   // TABLE -> the server's spelling
    std::vector<uidef::data::Relation> relations_;
    ServerCursor* current_ = nullptr;
};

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
    if (list.empty()) list = "*";
    const std::string table = p_.actual_table(table_);
    std::string sql = "SELECT " + list + " FROM " + table + where_sql();
    if (ordered_) {
        const std::string key = p_.primary_key(table_);
        if (!key.empty()) sql += " ORDER BY " + key;
    }
    const auto max = static_cast<std::uint32_t>(std::max<std::size_t>(1, std::min<std::size_t>(max_rows, 5000)));
    auto r = p_.client().query(sql, max);
    if (!r.ok()) { error_ = r.message(); p_.say(table_ + ": " + error_); return out; }
    cols_ = r.cols;
    total_ = r.rows.size();
    if (r.more) {
        const auto n = p_.client().query("SELECT COUNT(*) FROM " + table + where_sql());
        if (n.ok() && !n.rows.empty() && !n.rows[0].empty())
            total_ = static_cast<std::uint64_t>(n.rows[0][0].tag == xwp::kTagValue
                ? (n.rows[0][0].text.empty() ? n.rows[0][0].i : std::stoll(n.rows[0][0].text)) : 0);
    }
    std::vector<dottalk::TupleColumn> tcols;
    for (const auto& c : cols_) {
        dottalk::TupleColumn t;
        t.name = c.name; t.area_slot = slot_; t.field = c.name;
        t.ftype = c.x64_type; t.flen = static_cast<int>(c.length); t.fdec = c.scale;
        tcols.push_back(std::move(t));
    }
    std::uint64_t n = 0;
    for (const auto& row : r.rows) {
        ++n;
        std::vector<std::string> vals;
        for (std::size_t i = 0; i < row.size() && i < cols_.size(); ++i) vals.push_back(native_text(cols_[i], row[i]));
        dottalk::TupleRow t;
        t.columns = tcols;
        t.values = vals;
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
    const std::string where = "SERVER " + p_.where() + "  [" + p_.actual_table(table_) + "]";
    if (!error_.empty()) return where + "  " + error_;
    std::ostringstream o;
    o << where << "  row " << cur_ << " / " << total_;
    if (total_ > rows_.size()) o << " (" << rows_.size() << " shown)";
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
                                     (num ? (v.empty() ? std::string("0") : v) : quoted(v)));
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
}  // namespace uidef::data
