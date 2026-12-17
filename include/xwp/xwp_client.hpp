// @dottalk.file v1
// subsystem: sqld
// layer: header
// owns: a blocking XWP client (connect, HELLO, AUTH, QUERY with FETCH/CLOSE, META, BYE)
// project: project.x64base.jdbc
// lane: AIF-196
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_SQLD_SERVER_V1
//
// The C++ side of a client of x64base_sqld, for in-tree tools and the generated
// UIDEF apps (the Cascade app's server provider, gui/uidef/uidef_data_server.cpp).
// Header only, over include/xwp/xwp.hpp (codec) and include/xwp/xwp_net.hpp
// (sockets). One request at a time: every call reads its answer up to READY.
//
// Prior art: libpq's blocking PQexec shape (send, read to ReadyForQuery) and the
// JDBC driver plan (tools/jdbc, AIF-196 J2), which speaks the same messages.
// sqld_smoke keeps its own small client on purpose, so the server is tested by
// code that does not share this file's mistakes.
#pragma once

#include "xwp/xwp.hpp"
#include "xwp/xwp_net.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace xwp::client {

// One statement's answer.
struct Result {
    std::vector<Column> cols;
    std::vector<std::vector<Cell>> rows;
    std::vector<Notice> notices;
    std::optional<Error> error;      // the server's ERROR, if any
    std::string transport;           // set when the connection failed under us
    bool more = false;               // rows were left on the server (and closed)
    std::uint64_t affected = 0;      // COMPLETE rows_sent: rows sent, or rows written (1.2 DML)
    std::string tag;                 // COMPLETE command_tag: SELECT, INSERT, UPDATE, DELETE
    bool in_transaction = false;     // READY 'T' (1.2): a transaction is open
    bool ok() const { return !error && transport.empty(); }
    std::string message() const {
        if (!transport.empty()) return transport;
        if (error) return error->state + " " + error->message + (error->detail.empty() ? "" : " (" + error->detail + ")");
        return {};
    }
};

class Client {
public:
    Client() = default;
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;
    ~Client() { close(); }

    bool connected() const { return s_ != net::kInvalid; }
    std::uint16_t minor() const { return welcome_ ? welcome_->minor : 0; }
    const std::optional<Welcome>& welcome() const { return welcome_; }

    // Preamble + HELLO. On failure `err` says why (the server's ERROR, or the socket).
    bool connect(const std::string& host, std::uint16_t port, const std::string& database,
                 const KV& options, const std::string& client_name, std::string& err) {
        close();
        s_ = net::connect_tcp(host, port);
        if (s_ == net::kInvalid) { err = "cannot connect to " + host + ":" + std::to_string(port); return false; }
        Hello h; h.client_name = client_name; h.client_version = "1"; h.database = database; h.options = options;
        if (!net::write_bytes(s_, encode_preamble({})) || !net::send_message(s_, h)) return fail("HELLO not sent", err);
        auto f = frame();
        if (!f) return fail("no answer to HELLO", err);
        if (f->type == Error::type) { const auto e = Error::decode(f->payload); return fail(e.state + " " + e.message + (e.detail.empty() ? "" : " (" + e.detail + ")"), err); }
        if (f->type != Welcome::type) return fail("unexpected answer to HELLO", err);
        welcome_ = Welcome::decode(f->payload);
        return true;
    }

    // AUTH. The token is sent once and never kept.
    bool auth(const std::string& member, const std::string& token, std::string& err, std::string* display = nullptr) {
        if (!connected()) { err = "not connected"; return false; }
        Auth a; a.member = member; a.token = token;
        if (!net::send_message(s_, a)) return fail("AUTH not sent", err);
        auto f = frame();
        if (!f) return fail("no answer to AUTH", err);
        if (f->type == Error::type) { const auto e = Error::decode(f->payload); return fail(e.state + " " + e.message, err); }
        if (f->type != AuthOk::type) return fail("unexpected answer to AUTH", err);
        if (display) *display = AuthOk::decode(f->payload).display;
        f = frame();
        if (!f || f->type != Ready::type) return fail("no READY after AUTH_OK", err);
        return true;
    }

    // XWP 1.2 TXN (Txn::AutocommitOn/Off, Commit, Rollback). Needs minor() >= 2.
    Result txn(std::uint8_t op) {
        if (minor() < 2) { Result r; r.transport = "TXN needs XWP 1.2"; return r; }
        Txn t; t.op = op;
        if (!connected() || !net::send_message(s_, t)) return lost("TXN not sent");
        return answer();
    }

    // At most max_rows rows (0 = all). Rows left on the server are CLOSEd.
    Result query(const std::string& sql, std::uint32_t max_rows = 0) {
        Query q; q.stmt_id = next_++; q.sql = sql;
        q.fetch_size = max_rows && max_rows < 5000 ? max_rows : 0;
        if (!connected() || !net::send_message(s_, q)) return lost("QUERY not sent");
        Result r = answer();
        while (r.ok() && r.more && (max_rows == 0 || r.rows.size() < max_rows)) {
            Fetch f; f.stmt_id = q.stmt_id;
            f.count = max_rows ? static_cast<std::uint32_t>(max_rows - r.rows.size()) : 0;
            if (!net::send_message(s_, f)) return lost("FETCH not sent");
            Result next = answer();
            for (auto& row : next.rows) r.rows.push_back(std::move(row));
            for (auto& n : next.notices) r.notices.push_back(std::move(n));
            r.error = next.error; r.transport = next.transport; r.more = next.more;
        }
        if (r.ok() && r.more) {
            Close c; c.stmt_id = q.stmt_id;
            if (!net::send_message(s_, c)) return lost("CLOSE not sent");
            Result done = answer();
            if (!done.transport.empty()) r.transport = done.transport;
        }
        return r;
    }

    Result meta(std::uint8_t kind, const std::string& table_pattern, const std::string& column_pattern = {}) {
        Meta m; m.stmt_id = next_++; m.kind = kind; m.table_pattern = table_pattern; m.column_pattern = column_pattern;
        if (!connected() || !net::send_message(s_, m)) return lost("META not sent");
        return answer();
    }

    void bye() {
        if (connected()) (void)net::send_message(s_, Bye{});
        close();
    }

    void close() {
        if (s_ != net::kInvalid) net::close_socket(s_);
        s_ = net::kInvalid;
        welcome_.reset();
    }

private:
    std::optional<Frame> frame() {
        net::ReadStatus st;
        try { return net::read_frame(s_, 60000, st); } catch (...) { return std::nullopt; }
    }
    bool fail(const std::string& why, std::string& err) { err = why; close(); return false; }
    Result lost(const std::string& why) { Result r; r.transport = why; close(); return r; }

    // Frames up to READY: ROW_DESC, ROWS (+ LONG_CHUNKs), NOTICE, COMPLETE or ERROR.
    Result answer() {
        Result r;
        for (;;) {
            auto f = frame();
            if (!f) { r.transport = "connection lost"; close(); return r; }
            switch (f->type) {
                case RowDesc::type: {
                    const auto d = RowDesc::decode(f->payload);
                    r.cols = d.columns; types_ = d.jdbc_types();
                    break;
                }
                case Rows::type: {
                    auto rows = Rows::decode(f->payload, types_);
                    for (auto& row : rows.rows) r.rows.push_back(std::move(row));
                    if (!r.rows.empty()) {
                        auto& last = r.rows.back();
                        for (auto& cell : last) {
                            if (cell.tag != kTagLong) continue;
                            std::string joined;
                            for (;;) {
                                auto ch = frame();
                                if (!ch || ch->type != LongChunk::type) { r.transport = "LONG value cut off"; close(); return r; }
                                const auto lc = LongChunk::decode(ch->payload);
                                joined.append(lc.data.begin(), lc.data.end());
                                if (lc.last) break;
                            }
                            cell.text = std::move(joined);
                        }
                    }
                    break;
                }
                case Notice::type: r.notices.push_back(Notice::decode(f->payload)); break;
                case Complete::type: {
                    const auto c = Complete::decode(f->payload);
                    r.more = c.more != 0; r.affected = c.rows_sent; r.tag = c.command_tag;
                    break;
                }
                case Error::type: {
                    r.error = Error::decode(f->payload);
                    if (r.error->closes_connection()) { close(); return r; }
                    break;
                }
                case Ready::type: r.in_transaction = Ready::decode(f->payload).state == 'T'; return r;
                default: r.transport = std::string("unexpected frame '") + f->type + "'"; close(); return r;
            }
        }
    }

    net::Socket s_ = net::kInvalid;
#ifdef _WIN32
    net::Startup startup_;
#endif
    std::optional<Welcome> welcome_;
    std::vector<std::int32_t> types_;
    std::uint32_t next_ = 1;
};

}  // namespace xwp::client
