// @dottalk.file v1
// subsystem: sqld
// layer: test
// owns: the x64base_sqld acceptance smoke (server over XWP, grants, writes, refusals)
// project: project.x64base.jdbc
// lane: AIF-196
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_SQLD_SERVER_V1
//
// AIF-196 J1 step 3: x64base_sqld acceptance 1 (docs/contracts/X64BASE_SQLD_SERVER_V1.md
// section 9), plus the value mapping of XWP section 10 checked without a socket.
//
// Builds a throwaway DATA root (identity catalog with two test members: one granted
// data.sql.read, one not) and a fixture database, writes a scratch sqld.json on a free
// loopback port, starts the server binary given on the command line, and talks XWP 1.0 to
// it with the codec in include/xwp/xwp.hpp: tables, primary keys, COUNT, typed values,
// FETCH paging, a memo larger than one chunk, 25006 on INSERT, 22007 on a blank date,
// XWP 1.2 writes (J5: the three gates, 42501, 55000 for a keyless table, autocommit,
// TXN commit and rollback, rollback on disconnect),
// quoted column names, division by zero and CAST refusals (AIF-117),
// PING, two connections at once (process per connection), 28000 for a bad token and for
// a member without the grant, 3D000 for an unknown database, and a log with no token.
//
// Usage: sqld_smoke <path to x64base_sqld>     Exit 0 = PASS.

// cdx.hpp first: xwp_net.hpp brings <windows.h>, whose STRICT macro breaks
// cdx.hpp's BindPolicy::STRICT under MSVC (measured on Grimwood 2026-12-19 PT).
#include "cdx/cdx.hpp"                  // XWP 1.4: a CDX tag directory for META kind 4
#include "xbase/formats/cdx.gen.hpp"
#include "xwp/xwp_net.hpp"
#include "sqld_config.hpp"
#include "sqld_text.hpp"
#include "sqld_values.hpp"
#include "dottalk/version.hpp"   // the server's version label, same rule as the engine's

#include "common/path_state.hpp"
#include "identity/identity_admin.hpp"
#include "identity/identity_bootstrap.hpp"
#include "memo/memostore.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "sqld_test_server.hpp"   // free_port, Server (shared test support)

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

#ifdef _WIN32
#  include <windows.h>
#else
#  include <csignal>
#  include <sys/wait.h>
#  include <unistd.h>
#endif

namespace fs = std::filesystem;
using namespace std::chrono_literals;
using xwp::net::Socket;

namespace {

int g_fail = 0, g_pass = 0;
void check(bool ok, const std::string& what) {
    if (ok) { ++g_pass; return; }
    ++g_fail;
    std::cout << "SQLD-SMOKE FAIL: " << what << "\n";
}

std::string slurp(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void table(const fs::path& path, const std::vector<xbase::dbf_create::FieldSpec>& fields,
           const std::vector<std::vector<std::string>>& rows) {
    std::string error;
    if (!xbase::dbf_create::create_dbf(path.string(), fields, xbase::dbf_create::Flavor::X64, error))
        throw std::runtime_error("create " + path.string() + ": " + error);
    xbase::DbArea area;
    area.open(path.string());
    for (const auto& row : rows) {
        if (!area.appendBlank()) throw std::runtime_error("append " + path.string());
        for (std::size_t i = 0; i < row.size(); ++i)
            if (!row[i].empty() && !area.set(static_cast<int>(i + 1), row[i])) throw std::runtime_error("set " + path.string());
        if (!area.writeCurrent()) throw std::runtime_error("write " + path.string());
    }
}

// A memo table whose row 1 holds `payload` (the ODBC fixture's recipe, fixture.hpp).
void memo_table(const fs::path& dir, const std::string& name, const std::string& payload) {
    std::string error;
    if (!xbase::dbf_create::create_dbf((dir / (name + ".dbf")).string(), {{"ID", 'N', 4, 0}, {"NOTES", 'M', 8, 0}},
                                       xbase::dbf_create::Flavor::X64, error))
        throw std::runtime_error(error);
    dottalk::memo::MemoStore store;
    if (!store.open((dir / (name + ".dtx")).string(), dottalk::memo::OpenMode::TruncateAndCreate).ok)
        throw std::runtime_error("memo open");
    const auto id = store.put_text_id(payload, &error);
    if (!id) throw std::runtime_error(error);
    xbase::DbArea area;
    area.open((dir / (name + ".dbf")).string());
    for (int row = 1; row <= 2; ++row) {
        if (!area.appendBlank() || !area.set(1, std::to_string(row))) throw std::runtime_error("memo append");
        if (!area.set(2, row == 1 ? std::to_string(id) : std::string())) throw std::runtime_error("memo link");
        if (!area.writeCurrent()) throw std::runtime_error("memo write");
    }
}

// free_port() and Server: src/tools/sqld_test_server.hpp (shared with the
// Workbench metadata server test, M5b).

// ------------------------------------------------------------------ client

struct Result {
    std::optional<xwp::Error> error;
    std::vector<xwp::Column> cols;
    std::vector<std::vector<xwp::Cell>> rows;
    std::vector<xwp::Notice> notices;
    std::optional<xwp::Complete> complete;
    bool ready = false;
    std::uint8_t ready_state = 0;   // 'I' idle, 'T' in a transaction (XWP 1.2)
};

struct Client {
    Socket s = xwp::net::kInvalid;
    std::uint32_t next_stmt = 1;
    std::vector<std::int32_t> types;
    std::optional<xwp::Welcome> welcome;
    std::optional<xwp::Error> error;   // handshake error

    ~Client() { xwp::net::close_socket(s); }

    std::optional<xwp::Frame> frame() {
        xwp::net::ReadStatus st;
        try { return xwp::net::read_frame(s, 20000, st); } catch (...) { return std::nullopt; }
    }
    bool closed_by_peer() {
        std::uint8_t b;
        return xwp::net::read_exact(s, &b, 1, 5000) == xwp::net::ReadStatus::Closed;
    }

    // Preamble + HELLO; true on WELCOME. On ERROR, `error` holds it.
    bool hello(std::uint16_t port, const std::string& db, const xwp::KV& options = {}, std::uint16_t minor = xwp::kMinor) {
        s = xwp::net::connect_tcp("127.0.0.1", port);
        if (s == xwp::net::kInvalid) return false;
        xwp::Hello h; h.client_name = "sqld_smoke"; h.client_version = "1"; h.database = db; h.options = options;
        h.minor = minor;
        xwp::Preamble pre; pre.minor = minor;
        if (!xwp::net::write_bytes(s, xwp::encode_preamble(pre)) || !xwp::net::send_message(s, h)) return false;
        const auto f = frame();
        if (!f) return false;
        if (f->type == xwp::Error::type) { error = xwp::Error::decode(f->payload); return false; }
        if (f->type != xwp::Welcome::type) return false;
        welcome = xwp::Welcome::decode(f->payload);
        return true;
    }
    // AUTH; true on AUTH_OK + READY.
    bool auth(const std::string& member, const std::string& token, std::string* display = nullptr) {
        xwp::Auth a; a.member = member; a.token = token;
        if (!xwp::net::send_message(s, a)) return false;
        auto f = frame();
        if (!f) return false;
        if (f->type == xwp::Error::type) { error = xwp::Error::decode(f->payload); return false; }
        if (f->type != xwp::AuthOk::type) return false;
        if (display) *display = xwp::AuthOk::decode(f->payload).display;
        f = frame();
        return f && f->type == xwp::Ready::type;
    }

    // Reads frames until READY; collects one statement's answer.
    Result answer() {
        Result r;
        for (;;) {
            auto f = frame();
            if (!f) return r;
            switch (f->type) {
                case xwp::RowDesc::type: {
                    const auto d = xwp::RowDesc::decode(f->payload);
                    r.cols = d.columns; types = d.jdbc_types();
                    break;
                }
                case xwp::Rows::type: {
                    auto rows = xwp::Rows::decode(f->payload, types);
                    for (auto& row : rows.rows) r.rows.push_back(std::move(row));
                    // LONG cells of the last row: their chunks come next, in column order.
                    if (!r.rows.empty()) {
                        auto& last = r.rows.back();
                        for (std::size_t c = 0; c < last.size(); ++c) {
                            if (last[c].tag != xwp::kTagLong) continue;
                            std::string joined;
                            for (;;) {
                                auto ch = frame();
                                if (!ch || ch->type != xwp::LongChunk::type) return r;
                                const auto lc = xwp::LongChunk::decode(ch->payload);
                                joined.append(lc.data.begin(), lc.data.end());
                                if (lc.last) break;
                            }
                            last[c].text = joined;
                        }
                    }
                    break;
                }
                case xwp::Notice::type: r.notices.push_back(xwp::Notice::decode(f->payload)); break;
                case xwp::Complete::type: r.complete = xwp::Complete::decode(f->payload); break;
                case xwp::Error::type: r.error = xwp::Error::decode(f->payload); break;
                case xwp::Pong::type: break;
                case xwp::Ready::type: r.ready = true; r.ready_state = xwp::Ready::decode(f->payload).state; return r;
                default: return r;
            }
        }
    }
    Result query(const std::string& sql, std::uint32_t fetch_size = 0) {
        xwp::Query q; q.stmt_id = next_stmt++; q.sql = sql; q.fetch_size = fetch_size;
        if (!xwp::net::send_message(s, q)) return {};
        return answer();
    }
    Result meta(std::uint8_t kind, const std::string& table = {}) {
        xwp::Meta m; m.stmt_id = next_stmt++; m.kind = kind; m.table_pattern = table;
        if (!xwp::net::send_message(s, m)) return {};
        return answer();
    }
    Result txn(std::uint8_t op) {
        xwp::Txn t; t.op = op;
        if (!xwp::net::send_message(s, t)) return {};
        return answer();
    }
    void bye() { xwp::net::send_message(s, xwp::Bye{}); }
};

bool has_state(const std::optional<xwp::Error>& e, const char* state) { return e && e->state == state; }

// ------------------------------------------------------------------ value mapping

// AIF-196: accented text in a statement, as the bytes of the tables it names.
void text_checks() {
    using namespace sqld::text;
    xbase::codepage::TablePage win;                        // 1252, no override
    xbase::codepage::TablePage dos; dos.page = 850; dos.source = xbase::codepage::Source::Header;
    xbase::codepage::TablePage forced; forced.page = 1250; forced.source = xbase::codepage::Source::Override;
    const std::string w = "'Zo\xEB'", d = "'Zo\x89'", u = "'Zo\xC3\xAB'";
    const auto is = [](const std::string& got, const std::string& want, const char* what) {
        check(got == want, std::string("accented text: ") + what + (got == want ? "" : " (got " + got + ")"));
    };
    const std::string q = "SELECT * FROM t WHERE ";
    is(for_tables(q + "N = 'Zoe'", win), q + "N = 'Zoe'", "plain ASCII is untouched");
    is(for_tables(q + "N = " + u, win), q + "N  IN (" + w + ", " + u + ")", "= asks for both forms");
    is(for_tables(q + "N = " + u, dos), q + "N  IN (" + d + ", " + u + ")", "= in a DOS 850 table");
    is(for_tables(q + "N <> " + u + " AND ID=1", win), q + "N  NOT IN (" + w + ", " + u + ") AND ID=1", "<> excludes both forms");
    is(for_tables(q + "N != " + u, win), q + "N  NOT IN (" + w + ", " + u + ")", "!= excludes both forms");
    is(for_tables(q + "N IN ('Ann', " + u + ")", win), q + "N IN ('Ann', " + w + ", " + u + ")", "an IN list gets both forms");
    is(for_tables(q + "N LIKE " + u, win), q + "(N LIKE " + w + " OR N LIKE " + u + ")", "LIKE");
    is(for_tables(q + "ID=1 AND t.N NOT LIKE " + u, win), q + "ID=1 AND (t.N NOT LIKE " + w + " AND t.N NOT LIKE " + u + ")", "NOT LIKE");
    is(for_tables(q + "N = ('O' + CHR(39) + " + u + ")", win),
       q + "N  IN (('O' + CHR(39) + " + w + "), ('O' + CHR(39) + " + u + "))", "a value a driver wrote in pieces");
    is(for_tables(q + "N >= " + u, dos), q + "N >= " + d, ">= takes the page's bytes");
    is(for_tables(q + "N >= " + u, win), q + "N >= " + u, ">= in a 1252 table stays as sent");
    is(for_tables(q + "N >= '\xC5\x81'", forced), q + "N >= '\xA3'", ">= under a .cpg override");
    is(for_tables(q + "N = '\xE6\x97\xA5'", win), q + "N = '\xE6\x97\xA5'", "a character the page does not have stays UTF-8");
    // What a statement stores: a token for each whole accented value.
    const auto stores = [&](const std::string& sql, const char* verb, const std::string& want, std::vector<std::string> texts, const char* what) {
        std::vector<std::string> got;
        const std::string out = for_storing(sql, verb, [](std::size_t i) { return "\x1Fp:" + std::to_string(i) + "\x1F"; }, got);
        is(out, want, what);
        check(got == texts, std::string("accented text: the values of ") + what);
    };
    const std::string zoe = "Zo\xC3\xAB", t0 = "(CHR(31) + 'p:0' + CHR(31))", t1 = "(CHR(31) + 'p:1' + CHR(31))";
    stores("INSERT INTO t (N, M) VALUES (" + u + ", ('O' + CHR(39) + " + u + ")), ('a', 'b')", "INSERT",
           "INSERT INTO t (N, M) VALUES (" + t0 + ", " + t1 + "), ('a', 'b')", {zoe, "O'" + zoe}, "an INSERT");
    stores("INSERT INTO t (N) VALUES (" + u + ")", "INSERT", "INSERT INTO t (N) VALUES (" + t0 + ")", {zoe}, "a one-column INSERT");
    stores("INSERT INTO t (N) VALUES ('O''" + zoe + "\\\\')", "INSERT", "INSERT INTO t (N) VALUES (" + t0 + ")", {"O'" + zoe + "\\"}, "doubled quotes and backslashes");
    stores("UPDATE t SET N = " + u + ", M = " + u + " WHERE N = " + u, "UPDATE",
           "UPDATE t SET N = " + t0 + ", M = " + t1 + " WHERE N = " + u, {zoe, zoe}, "an UPDATE");
    stores("UPDATE t SET N = " + u, "UPDATE", "UPDATE t SET N = " + t0, {zoe}, "an UPDATE without WHERE");
    for (const std::string& same : {"UPDATE t SET N = UPPER(" + u + ")", "UPDATE t SET N = " + u + " || N", "UPDATE t SET N = CASE WHEN M = " + u + " THEN 'a' END"})
        stores(same, "UPDATE", same, {}, "an expression, left as sent");
    const std::string copy = "INSERT INTO t (N) SELECT " + u + ", N FROM s";
    stores(copy, "INSERT", copy, {}, "an INSERT .. SELECT, left as sent");
    is(for_tables("SELECT N AS \"Pr\xC3\xA9nom\" FROM t", dos), "SELECT N AS \"Pr\xC3\xA9nom\" FROM t", "a quoted name is no value");
    is(for_tables("SELECT " + u + ", (" + u + ") FROM (SELECT " + u + " AS X FROM t WHERE N = " + u + ") s WHERE X >= " + u + " ORDER BY " + u, dos),
       "SELECT " + u + ", (" + u + ") FROM (SELECT " + u + " AS X FROM t WHERE N  IN (" + d + ", " + u + ")) s WHERE X >= " + d + " ORDER BY " + u,
       "column lists and ORDER BY stay as sent");
    is(for_tables(q + "N = 'Zo\xC3\xAB", win), q + "N = 'Zo\xC3\xAB", "an unclosed quote is left for the parser");
    const std::string up = "UPDATE t SET N = 'where " + u.substr(1) + " WHERE N = " + u;
    is(for_tables(up, win, where_at(up)), "UPDATE t SET N = 'where " + u.substr(1) + " WHERE N  IN (" + w + ", " + u + ")",
       "an UPDATE's stored value is left alone");
}

void value_checks() {
    using namespace sqld::values;
    std::string d;
    check(canonical_decimal("   12.50", 2, d) && d == "12.50", "decimal 12.50 (got " + d + ")");
    check(canonical_decimal("-0.00", 2, d) && d == "0.00", "decimal -0.00 is written 0.00 (got " + d + ")");
    check(canonical_decimal("  -3", 2, d) && d == "-3.00", "decimal -3 at scale 2 (got " + d + ")");
    check(canonical_decimal("0007", 0, d) && d == "7", "decimal leading zeros (got " + d + ")");
    check(!canonical_decimal("1.234", 2, d), "decimal with more stored digits than its scale is refused");
    check(!canonical_decimal("abc", 2, d), "non-number refused");
    std::int32_t days = 0;
    check(days_from_civil(1970, 1, 1, days) && days == 0, "1970-01-01 is day 0");
    check(days_from_civil(2026, 12, 17, days) && days == 20804, "2026-12-17 is day 20804");
    check(!days_from_civil(2026, 2, 29, days), "2026-02-29 refused");
    SourceType text{'C', 12, 0};
    check(shown_text(text, "Zo\xEB") == "Zo\xC3\xAB", "no code page named: 0xEB is the 1252 e-diaeresis");
    check(shown_text(text, "\x80") == "\xE2\x82\xAC", "no code page named: 0x80 is the euro sign");
    check(shown_text(text, "Ant\xC3\xB4nio") == "Ant\xC3\xB4nio", "text already UTF-8 stays (DQ-0243)");
    text.page.page = 850; text.page.source = xbase::codepage::Source::Header;
    check(shown_text(text, "Guaran\xA0") == "Guaran\xC3\xA1", "a DOS 850 table: 0xA0 is a-acute (DQ-0243)");
    text.page.source = xbase::codepage::Source::Override;
    check(shown_text(text, "\xC3\xA1") != "\xC3\xA1", "an override decides even over valid UTF-8");
    text.computed = true;
    check(shown_text(text, "\xC3\xA1") == "\xC3\xA1", "an expression that is UTF-8 stays");
    const auto n9 = describe({'N', 9, 0});
    check(n9.jdbc_type == xwp::jdbc::BIGINT, "N(9,0) is BIGINT (10.1)");
    check(describe({'N', 19, 0}).jdbc_type == xwp::jdbc::DECIMAL, "N(19,0) is DECIMAL");
    check(describe({'F', 10, 3}).jdbc_type == xwp::jdbc::DECIMAL, "F is DECIMAL (10.1)");
    check(describe({'M', 8, 0}).jdbc_type == xwp::jdbc::LONGVARCHAR, "M is LONGVARCHAR");
    xwp::Cell c;
    check(convert({'N', 9, 0}, n9, true, "         ", false, c) == CellOutcome::Null, "blank N is NULL (ruling 2026-12-05)");
    // DQ-0250 step 5: a T value is milliseconds since 1970-01-01T00:00:00Z.
    const auto tc = describe({'T', 8, 0});
    check(tc.jdbc_type == xwp::jdbc::TIMESTAMP_WITH_TIMEZONE && tc.scale == 3, "T is TIMESTAMP WITH TIME ZONE, scale 3");
    check(convert({'T', 8, 0}, tc, true, "20240115120000.250", false, c) == CellOutcome::Value && c.i == 1705320000250LL,
          "2024-01-15 12:00:00.250 UTC is 1705320000250");
    check(convert({'T', 8, 0}, tc, true, "19691231235959.999", false, c) == CellOutcome::Value && c.i == -1,
          "one millisecond before 1970 is -1");
    check(convert({'T', 8, 0}, tc, true, "19700101000000", false, c) == CellOutcome::Value && c.i == 0, "1970-01-01 is 0");
    check(convert({'T', 8, 0}, tc, true, "20240230120000", false, c) == CellOutcome::Bad, "2024-02-30 is refused");
    check(convert({'T', 8, 0}, tc, true, "", false, c) == CellOutcome::BlankDate, "blank T is refused by default");
    check(convert({'T', 8, 0}, tc, true, "", true, c) == CellOutcome::BlankAsNull, "blank T under blank_as_null is NULL");
    const auto dc = describe({'D', 8, 0});
    check(convert({'D', 8, 0}, dc, true, "        ", false, c) == CellOutcome::BlankDate, "blank D refused without the opt-in");
    check(convert({'D', 8, 0}, dc, true, "        ", true, c) == CellOutcome::BlankAsNull, "blank D NULL with the opt-in");
    const auto lc = describe({'L', 1, 0});
    check(convert({'L', 1, 0}, lc, true, "T", false, c) == CellOutcome::Value && c.i == 1, "L T is 1");
    check(convert({'L', 1, 0}, lc, true, " ", false, c) == CellOutcome::BlankLogical, "blank L refused without the opt-in");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) { std::cout << "usage: sqld_smoke <x64base_sqld>\n"; return 2; }
#ifdef _WIN32
    // Winsock stays started for the whole run. A Startup scoped to one helper
    // (free_port) ran WSACleanup on return, so every later connect failed on
    // Windows (measured on Grimwood MSVC, 2026-12-17: "server listens" FAIL).
    xwp::net::Startup wsa;
#endif
    const std::string exe = argv[1];
    value_checks();
    text_checks();

    std::random_device rd;
    const fs::path root = fs::temp_directory_path() / ("sqld_smoke_" + std::to_string(rd()) + std::to_string(rd()));
    std::error_code ec;
    fs::create_directories(root / "data", ec);
    fs::create_directories(root / "db", ec);
    fs::create_directories(root / "dbrw", ec);
    fs::create_directories(root / "lmdbrw", ec);   // sqld.json "lmdb" for the writable database

    // Identity: the owner bootstraps on the console (first run), admits two AI members
    // as students (no data.sql.read), grants one of them data.sql.read.
    using namespace dottalk::identity;
    dottalk::paths::set_slot(dottalk::paths::Slot::DATA, root / "data");
    std::string init_err;
    check(init_identity_store(init_err), "create the scratch member list: " + init_err);
    std::string tok_ok, tok_no, tok_rd, tok_quick, tok_small, tok_heavy;
    {
        check(login("member.derald", "", LoginChannel::Console).ok, "owner first-run login");
        check(admit_member("member.ai.sqldsmoke", MemberKind::AI, RoleId{5}).ok, "admit member.ai.sqldsmoke");
        check(admit_member("member.ai.sqldnogrant", MemberKind::AI, RoleId{5}).ok, "admit member.ai.sqldnogrant");
        check(admit_member("member.ai.sqldreader", MemberKind::AI, RoleId{5}).ok, "admit member.ai.sqldreader");
        check(issue_token("member.ai.sqldsmoke", tok_ok).ok && !tok_ok.empty(), "token for sqldsmoke");
        check(issue_token("member.ai.sqldnogrant", tok_no).ok && !tok_no.empty(), "token for sqldnogrant");
        const auto g = grant_permission_to("member.ai.sqldsmoke", "data.sql.read", 24);
        check(g.ok, "grant data.sql.read: " + g.message);
        const auto gw = grant_permission_to("member.ai.sqldsmoke", "data.sql.write", 24);
        check(gw.ok, "grant data.sql.write: " + gw.message);
        check(issue_token("member.ai.sqldreader", tok_rd).ok && !tok_rd.empty(), "token for sqldreader");
        check(grant_permission_to("member.ai.sqldreader", "data.sql.read", 24).ok, "grant sqldreader data.sql.read only");
        // AIF-215: three members with their own limits in sqld.json (member_limits).
        for (auto& [key, tok] : {std::pair<const char*, std::string&>{"member.ai.sqldquick", tok_quick}, {"member.ai.sqldsmall", tok_small}, {"member.ai.sqldheavy", tok_heavy}}) {
            check(admit_member(key, MemberKind::AI, RoleId{5}).ok && issue_token(key, tok).ok &&
                      grant_permission_to(key, "data.sql.read", 24).ok && grant_permission_to(key, "data.sql.write", 24).ok,
                  std::string("admit ") + key);
        }
        logout();
    }

    // Fixture database. CUST: a declared primary key, cp1252 text, a date, a logical,
    // a decimal. NOTES: a 200,000-byte memo (four LONG_CHUNKs). BLANKD: a blank date.
    const fs::path db = root / "db";
    try {
        table(db / "cust.dbf", {{"ID", 'N', 6, 0}, {"NAME", 'C', 12, 0}, {"BORN", 'D', 8, 0}, {"ACTIVE", 'L', 1, 0}, {"AMT", 'N', 8, 2}},
              {{"1", "Ann", "19700101", "T", "12.5"}, {"2", "Zo\xEB", "20261217", "F", "-3"}, {"3", "Bob", "20000229", "T", "0"}});
        {
            xbase::DbArea a; a.open((db / "cust.dbf").string());
            std::string err;
            check(a.setFieldPrimaryDurable(1, true, &err), "stamp CUST.ID primary: " + err);
        }
        // DQ-0243: a table whose header names DOS 850, one stamped 1252 that
        // holds UTF-8 (Chinook), and one whose .cpg corrects its header.
        const auto page = [&](const char* name, int header, const char* bytes, const char* cpg) {
            table(db / (std::string(name) + ".dbf"), {{"ID", 'N', 4, 0}, {"NAME", 'C', 12, 0}}, {{"1", bytes}});
            { std::fstream f(db / (std::string(name) + ".dbf"), std::ios::in | std::ios::out | std::ios::binary);
              f.seekp(29); f.put(static_cast<char>(header)); check(bool(f), "stamp a code page"); }
            if (cpg) std::ofstream(db / (std::string(name) + ".cpg"), std::ios::binary) << cpg;
        };
        page("dos", 0x02, "Guaran\xA0", nullptr);
        page("utf", 0x03, "Guaran\xC3\xA1", nullptr);
        page("forced", 0x03, "\xA3\xF3" "d\x9F", "1250");
        std::string big(200000, 'x');
        for (std::size_t i = 0; i < big.size(); i += 1000) big[i] = static_cast<char>('A' + (i / 1000) % 26);
        big.replace(0, 5, "caf\xC3\xA9");   // memo text is UTF-8 in every table
        memo_table(db, "notes", big);
        table(db / "blankd.dbf", {{"ID", 'N', 4, 0}, {"D", 'D', 8, 0}}, {{"1", "20260101"}, {"2", ""}});
        table(db / "moments.dbf", {{"ID", 'N', 4, 0}, {"MOMENT", 'T', 8, 0}},
              {{"1", "20240115120000.250"}, {"2", "20240115120000"}, {"3", ""}});
        // DQ-0051: BIG has 1,000 rows, so a three-way join over it is a billion
        // combinations -- a statement that runs far past the 2-second limit below.
        {
            std::vector<std::vector<std::string>> big_rows;
            for (int i = 1; i <= 1000; ++i) big_rows.push_back({std::to_string(i)});
            table(db / "big.dbf", {{"ID", 'N', 6, 0}}, big_rows);
        }
        // The database's display catalog (AIF-201 D2 layout, cli/display_catalog.cpp fld_fields):
        // stored hints for CUST.NAME and CUST.AMT, served by META kind 6 (XWP 1.1).
        fs::create_directories(db / "schemas");
        table(db / "schemas" / "SYSDISPFLD.dbf",
              {{"DISP_ID", 'N', 10, 0}, {"TABLE_NAME", 'C', 64, 0}, {"FIELD_NAME", 'C', 32, 0}, {"DOM_NAME", 'C', 32, 0},
               {"CAPTION", 'C', 64, 0}, {"MSGID", 'C', 64, 0}, {"FORMAT", 'C', 64, 0}, {"ALIGN", 'C', 8, 0},
               {"WIDTH", 'N', 5, 0}, {"HIDDEN", 'C', 1, 0}, {"HELP", 'C', 254, 0}, {"ACTIVE", 'C', 1, 0},
               {"VER_AT", 'C', 20, 0}, {"BY_MEMBER", 'C', 48, 0}},
              {{"1", "CUST", "NAME", "", "Customer name", "", "@!", "", "20", "", "The customer's full name", "T"},
               {"2", "CUST", "AMT", "", "Amount", "", "", "", "", "T", "", "T"}});

        // XWP 1.4 (metadata viewer M5a): CUST's index container and two tables
        // whose DDL sidecar declares relations. The CDX is only a tag directory
        // (header + entries, the generated disk writer): META kind 4 reads the
        // directory and never the keys. ID unique, NAME plain, UPNAME an
        // expression tag (named for no field).
        {
            std::ofstream out(db / "cust.cdx", std::ios::binary);
            cdxfile::CDXHeader h;
            h.tagdir_offset = cdxfile::disk::kCDXHeaderSize;
            h.tag_count = 3;
            check(cdxfile::disk::write(out, h), "write the CUST tag directory header");
            const std::pair<const char*, std::uint32_t> tags[] = {{"NAME", 0}, {"ID", 1}, {"UPNAME", 0}};
            std::uint32_t id = 0;
            for (const auto& [name, flags] : tags) {
                cdxfile::TagDirEntry e;
                std::snprintf(e.name, sizeof e.name, "%s", name);
                e.tag_id = ++id;
                e.flags = flags;
                e.key_len = 12;
                check(cdxfile::disk::write(out, e), std::string("write tag ") + name);
            }
        }
        table(db / "orders.dbf", {{"ID", 'N', 6, 0}, {"CUST_ID", 'N', 6, 0}, {"ITEM_ID", 'N', 6, 0}}, {{"1", "1", "1"}});
        table(db / "shop_items.dbf", {{"ID", 'N', 6, 0}}, {{"1"}});
        {
            // Logical names, as Cascade's sidecars write them: "Cust" is cust,
            // "Items" is shop_items (the shortest table ending in _ITEMS).
            std::ofstream out(db / "orders.ddl.json");
            out << "{ \"schema_version\": 1, \"table\": \"orders\", \"relations\": [\n"
                   "  { \"name\": \"fk_orders_cust\", \"parent_table\": \"Cust\", \"child_table\": \"Orders\",\n"
                   "    \"on\": [ { \"child\": \"CUST_ID\", \"parent\": \"ID\" } ], \"cardinality\": \"N:1\",\n"
                   "    \"enforce\": \"SOFT\", \"cascade\": { \"delete\": \"CASCADE\", \"update\": \"NONE\" } },\n"
                   "  { \"name\": \"fk_orders_item\", \"parent_table\": \"Items\", \"child_table\": \"Orders\",\n"
                   "    \"on\": [ { \"child\": \"ITEM_ID\", \"parent\": \"ID\" } ] } ] }\n";
        }

        // The writable database (XWP 1.2): CUST with a declared key, NOKEY without one.
        const fs::path dbrw = root / "dbrw";
        table(dbrw / "cust.dbf", {{"ID", 'N', 6, 0}, {"NAME", 'C', 12, 0}, {"BORN", 'D', 8, 0}, {"ACTIVE", 'L', 1, 0}, {"AMT", 'N', 8, 2}},
              {{"1", "Ann", "19700101", "T", "1"}, {"2", "Zoe", "19800101", "T", "2"}, {"3", "Bob", "19900101", "T", "3"}});
        {
            xbase::DbArea a; a.open((dbrw / "cust.dbf").string());
            std::string err;
            check(a.setFieldPrimaryDurable(1, true, &err), "stamp writable CUST.ID primary: " + err);
        }
        // AIF-117: quoted column names and division by zero. Row 2 has the divisor 0.
        table(dbrw / "pay.dbf", {{"ID", 'N', 6, 0}, {"NAME", 'C', 12, 0}, {"SAL", 'N', 8, 0}, {"DIV", 'N', 8, 0}},
              {{"1", "Ann", "100", "2"}, {"2", "Bob", "200", "0"}, {"3", "Carl", "300", "3"}, {"4", "Dee", "150", "5"}});
        {
            xbase::DbArea a; a.open((dbrw / "pay.dbf").string());
            std::string err;
            check(a.setFieldPrimaryDurable(1, true, &err), "stamp writable PAY.ID primary: " + err);
        }
        // AIF-196: what a write stores, by page and in a memo.
        for (const auto& [name, header, cpg] : {std::tuple<const char*, int, const char*>{"wdos", 0x02, nullptr}, {"wforced", 0x03, "1250"}}) {
            const fs::path p = dbrw / (std::string(name) + ".dbf");
            table(p, {{"ID", 'N', 6, 0}, {"NAME", 'C', 12, 0}}, {{"1", "Ann"}});
            { std::fstream f(p, std::ios::in | std::ios::out | std::ios::binary); f.seekp(29); f.put(static_cast<char>(header)); }
            if (cpg) std::ofstream(dbrw / (std::string(name) + ".cpg"), std::ios::binary) << cpg;
            xbase::DbArea a; a.open(p.string());
            std::string err;
            check(a.setFieldPrimaryDurable(1, true, &err), std::string("stamp ") + name + ".ID primary: " + err);
        }
        memo_table(dbrw, "wmemo", "first");
        {
            xbase::DbArea a; a.open((dbrw / "wmemo.dbf").string());
            std::string err;
            check(a.setFieldPrimaryDurable(1, true, &err), "stamp WMEMO.ID primary: " + err);
        }
        table(dbrw / "nokey.dbf", {{"ID", 'N', 6, 0}, {"NAME", 'C', 12, 0}}, {{"1", "Kim"}});

        const auto write_config = [&](const fs::path& cfg, const fs::path& log,
                                      std::uint16_t port, int timeout_s) {
            std::ofstream out(cfg);
            auto js = [](const fs::path& p) { std::string s = p.generic_string(); return "\"" + s + "\""; };
            out << "{\n  // scratch config written by sqld_smoke\n"
                << "  \"listen\": { \"host\": \"127.0.0.1\", \"port\": " << port << " },\n"
                << "  \"limits\": { \"max_connections\": 4, \"idle_timeout_s\": 60, \"statement_timeout_s\": " << timeout_s << " },\n"
                << "  \"member_limits\": { \"member.ai.sqldquick\": { \"statement_timeout_s\": 1 },\n"
                << "                     \"member.ai.sqldsmall\": { \"memory_mb\": 128 },\n"
                << "                     \"member.ai.sqldheavy\": { \"statement_timeout_s\": 1, \"memory_mb\": 128 } },\n"
                << "  \"databases\": { \"smoke\": " << js(db) << ",\n"
                << "                 \"rw\": { \"path\": " << js(dbrw) << ", \"access\": \"read_write\", \"lmdb\": " << js(root / "lmdbrw") << " } },\n"
                << "  \"access\": \"read_only\",\n"
                << "  \"data_root\": " << js(root / "data") << ",\n"
                << "  \"log\": " << js(log) << "\n}\n";
        };
        const auto wait_for_listener = [](std::uint16_t port) {
            for (int i = 0; i < 100; ++i) {
                std::this_thread::sleep_for(100ms);
                const Socket s = xwp::net::connect_tcp("127.0.0.1", port);
                if (s != xwp::net::kInvalid) {
                    xwp::net::close_socket(s);
                    return true;
                }
            }
            return false;
        };
        const std::uint16_t port = sqldtest::free_port();
        const fs::path log = root / "sqld.log";
        const fs::path cfg = root / "sqld.json";
        write_config(cfg, log, port, 2);
        sqldtest::Server server;
        const bool started = server.start(exe, cfg, root / "listener.out");
        check(started, "server process started");
        const bool up = started && wait_for_listener(port);
        check(up, "server listens on 127.0.0.1:" + std::to_string(port));

        if (up) {
            const auto said = [](const auto& a) { return a.error ? a.error->state + " " + a.error->message : std::string("no error"); };
            {
                Client c;
                check(c.hello(port, "smoke", {{"fetch_size", "2"}, {"application_name", "sqld_smoke"}}), "HELLO -> WELCOME");
                check(c.welcome && c.welcome->server_name == "x64base_sqld" && c.welcome->session_id != 0 &&
                          c.welcome->cancel_key != 0, "WELCOME names the server, a session id and a cancel key");
                std::string display;
                check(c.auth("member.ai.sqldsmoke", tok_ok, &display), "AUTH with a granted member -> AUTH_OK, READY");

                auto t = c.meta(1);
                bool cust = false, notes = false;
                for (const auto& r : t.rows) { cust |= r[2].text == "cust" || r[2].text == "CUST"; notes |= r[2].text == "notes" || r[2].text == "NOTES"; }
                check(t.ready && t.cols.size() == 10 && cust && notes, "META tables lists cust and notes (" + std::to_string(t.rows.size()) + " rows)");
                auto pk = c.meta(3, "cust");
                check(pk.ready && pk.rows.size() == 1 && pk.rows[0][3].text == "ID", "META primary keys: cust.ID (7.7a)");
                auto cols = c.meta(2, "cust");
                check(cols.ready && cols.cols.size() == 24 && cols.rows.size() == 5, "META columns: 24 JDBC columns, 5 fields");
                check(c.welcome->minor == 5, "WELCOME negotiates 1.5 with a 1.5 client");
                {   // XWP 1.4 META kind 4: getIndexInfo order (NON_UNIQUE, TYPE, INDEX_NAME), X64_* after.
                    auto ix = c.meta(xwp::Meta::Indexes, "cust");
                    const bool shape = ix.ready && !ix.error && ix.cols.size() == 17 && ix.rows.size() == 3 &&
                                       ix.cols[3].name == "NON_UNIQUE" && ix.cols[13].name == "X64_CONTAINER";
                    check(shape, "META indexes (kind 4): 17 columns, 3 tags of cust" +
                                     (ix.error ? " (" + ix.error->state + " " + ix.error->message + ")" : std::string()));
                    if (shape) {
                        const auto& r0 = ix.rows[0];
                        check(r0[5].text == "ID" && r0[3].i == 0 && r0[8].text == "ID" && r0[6].i == 3 && r0[7].i == 1,
                              "kind 4 row 1: the unique tag ID first, NON_UNIQUE false, column ID");
                        check(ix.rows[1][5].text == "NAME" && ix.rows[1][3].i == 1 && ix.rows[1][8].text == "NAME",
                              "kind 4 row 2: NAME, NON_UNIQUE true");
                        check(ix.rows[2][5].text == "UPNAME" && ix.rows[2][8].tag == xwp::kTagNull,
                              "kind 4 row 3: the expression tag UPNAME names no column");
                        check(r0[13].text == "cust.cdx" && r0[14].text == "CDX" && r0[15].i == 12,
                              "kind 4 X64 columns: container cust.cdx (relative), format CDX, key length 12");
                    }
                    auto none = c.meta(xwp::Meta::Indexes, "orders");
                    check(none.ready && !none.error && none.rows.empty(), "META indexes for a table with no container: 0 rows");
                }
                {   // XWP 1.4 META kind 7: getImportedKeys order (PKTABLE_NAME, KEY_SEQ), X64_* after.
                    auto fk = c.meta(xwp::Meta::ImportedKeys, "orders");
                    const bool shape = fk.ready && !fk.error && fk.cols.size() == 19 && fk.rows.size() == 2 &&
                                       fk.cols[2].name == "PKTABLE_NAME" && fk.cols[14].name == "X64_PKTABLE_DECLARED";
                    check(shape, "META imported keys (kind 7): 19 columns, 2 relations of orders" +
                                     (fk.error ? " (" + fk.error->state + " " + fk.error->message + ")" : std::string()));
                    if (shape) {
                        const auto& a = fk.rows[0];
                        check(a[2].text == "cust" && a[3].text == "ID" && a[6].text == "orders" && a[7].text == "CUST_ID" &&
                                  a[8].i == 1 && a[11].text == "fk_orders_cust",
                              "kind 7 row 1: orders.CUST_ID -> cust.ID (logical name Cust resolved)");
                        check(a[9].i == 3 && a[10].i == 0 && a[12].text == "PK_CUST" && a[13].i == 7,
                              "kind 7 row 1 rules: update NO ACTION 3, delete CASCADE 0, PK_NAME PK_CUST, not deferrable 7");
                        check(a[14].text == "Cust" && a[16].text == "N:1" && a[17].text == "SOFT" && a[18].text == "orders.ddl.json",
                              "kind 7 row 1 X64 columns: declared Cust, N:1, SOFT, sidecar orders.ddl.json");
                        const auto& b = fk.rows[1];
                        check(b[2].text == "shop_items" && b[7].text == "ITEM_ID" && b[12].tag == xwp::kTagNull,
                              "kind 7 row 2: orders.ITEM_ID -> shop_items.ID (Items resolved by suffix), no PK_NAME");
                    }
                    auto none = c.meta(xwp::Meta::ImportedKeys, "cust");
                    check(none.ready && !none.error && none.rows.empty(), "META imported keys for a table with no sidecar: 0 rows");
                }
#ifdef X64BASE_SQLD_VERSION
                {   // owner 2026-12-17: "we version it starting alpha"
                    const std::string want = dottalk::version::release_label_of(X64BASE_SQLD_VERSION, X64BASE_SQLD_MATURITY) +
                                             " (" X64BASE_SQLD_VERSION ")";
                    check(c.welcome->server_version == want,
                          "WELCOME server_version is '" + want + "' (got '" + c.welcome->server_version + "')");
                }
#endif
                {   // XWP 1.5 META kind 8: getPrimaryKeys' columns, the declared UNIQUE keys.
                    auto uk = c.meta(xwp::Meta::UniqueKeys, "cust");
                    check(uk.ready && !uk.error && uk.cols.size() == 6 && uk.cols[3].name == "COLUMN_NAME" && uk.rows.empty(),
                          "META unique keys (kind 8): 6 columns, none declared for cust" +
                              (uk.error ? " (" + uk.error->state + " " + uk.error->message + ")" : std::string()));
                }
                auto disp = c.meta(xwp::Meta::Display, "cust");
                check(disp.ready && !disp.error && disp.cols.size() == 24 && disp.rows.size() == 5 &&
                          disp.cols[22].name == "REQUIRED" && disp.cols[23].name == "DEFAULT_VALUE",
                      "META display (kind 6): 24 columns with REQUIRED and DEFAULT_VALUE, 5 fields" + (disp.error ? " (" + disp.error->state + " " + disp.error->message + ")" : std::string()));
                for (const auto& row : disp.rows) {
                    if (row.size() != 24) continue;
                    if (row[3].text == "ID")
                        check(row[8].text == "ID" && row[9].text == "default:name" && row[17].text == "NO",
                              "display ID: caption defaults to the name, shown (" + row[8].text + " / " + row[9].text + ")");
                    if (row[3].text == "AMT")
                        check(row[5].text == "N" && row[6].i == 8 && row[7].i == 2, "display AMT facts: N(8,2)");
                    if (row[3].text == "NAME")
                        check(row[8].text == "Customer name" && row[9].text != "default:name" && row[11].text == "@!" &&
                                  row[13].i == 20 && row[19].text == "The customer's full name",
                              "display NAME: stored caption, format @!, width 20, help (" + row[9].text + ")");
                    if (row[3].text == "AMT")
                        check(row[8].text == "Amount" && row[17].text == "YES", "display AMT: stored caption, hidden");
                }

                auto n = c.query("SELECT COUNT(*) FROM cust");
                check(n.ready && n.rows.size() == 1 && n.complete && !n.complete->more, "COUNT(*) answers one row");
                if (n.rows.size() == 1) {
                    const auto& v = n.rows[0][0];
                    check(v.text == "3" || v.i == 3, "COUNT(*) = 3 (text '" + v.text + "', int " + std::to_string(v.i) + ")");
                }

                // fetch_size 2 from HELLO: first answer stops at 2 rows with more=1.
                for (const char* t : {"dos", "utf"}) {
                    auto p = c.query(std::string("SELECT NAME, 'x' + NAME FROM ") + t);
                    check(p.rows.size() == 1 && p.rows[0][0].text == "Guaran\xC3\xA1" && p.rows[0][1].text == "xGuaran\xC3\xA1",
                          std::string("text in the table's own code page: ") + t);
                }
                auto forced = c.query("SELECT NAME FROM forced");
                check(forced.rows.size() == 1 && forced.rows[0][0].text == "\xC5\x81\xC3\xB3" "d\xC5\xBA", "text by the .cpg override");
                // AIF-196: a search finds the row whichever bytes the table holds.
                const auto found = [&](const std::string& from, const char* want) {
                    auto a = c.query("SELECT COUNT(*) FROM " + from);
                    const bool ok = a.rows.size() == 1 && (a.rows[0][0].text == want || std::to_string(a.rows[0][0].i) == want);
                    check(ok, "accented search: " + from + " counts " + want + (a.error ? " (" + a.error->state + " " + a.error->message + ")" : std::string()));
                };
                found("cust WHERE NAME = 'Zo\xC3\xAB'", "1");
                found("cust WHERE NAME = ('Zo' + '\xC3\xAB')", "1");
                found("cust WHERE NAME <> 'Zo\xC3\xAB'", "2");
                found("cust WHERE NAME IN ('Ann', 'Zo\xC3\xAB')", "2");
                found("cust WHERE NAME LIKE '%\xC3\xAB%'", "1");
                found("cust WHERE NAME NOT LIKE '%\xC3\xAB%'", "2");
                found("cust WHERE NAME = '\xE6\x97\xA5'", "0");
                for (const std::string t : {"dos", "utf"}) {
                    found(t + " WHERE NAME = 'Guaran\xC3\xA1'", "1");
                    found(t + " WHERE NAME <> 'Guaran\xC3\xA1'", "0");
                    found(t + " WHERE NAME LIKE 'Guaran\xC3\xA1%'", "1");
                }
                for (const char* t : {"cust WHERE ID = 2", "dos", "utf", "forced"}) {
                    auto a = c.query(std::string("SELECT 'Zo\xC3\xAB', NAME FROM ") + t);
                    check(a.rows.size() == 1 && a.rows[0][0].text == "Zo\xC3\xAB",
                          std::string("an accented constant comes back as sent: ") + t + (a.rows.empty() ? "" : " (got " + a.rows[0][0].text + ")"));
                }
                found("forced WHERE NAME = '\xC5\x81\xC3\xB3" "d\xC5\xBA'", "1");
                found("notes WHERE NOTES LIKE 'caf\xC3\xA9%'", "1");
                auto r = c.query("SELECT ID, NAME, BORN, ACTIVE, AMT FROM cust ORDER BY ID");
                check(r.ready && r.rows.size() == 2 && r.complete && r.complete->more == 1, "first batch is 2 rows, more=1");
                check(r.cols.size() == 5 && r.cols[0].jdbc_type == xwp::jdbc::BIGINT && r.cols[1].jdbc_type == xwp::jdbc::CHAR &&
                          r.cols[2].jdbc_type == xwp::jdbc::DATE && r.cols[3].jdbc_type == xwp::jdbc::BOOLEAN &&
                          r.cols[4].jdbc_type == xwp::jdbc::DECIMAL && r.cols[4].scale == 2,
                      "ROW_DESC types BIGINT CHAR DATE BOOLEAN DECIMAL(2)");
                check(!r.cols.empty() && (r.cols[0].table == "cust" || r.cols[0].table == "CUST"), "ROW_DESC names the source table");
                if (r.rows.size() == 2) {
                    check(r.rows[0][0].i == 1 && r.rows[0][1].text == "Ann" && r.rows[0][2].i == 0 && r.rows[0][3].i == 1 &&
                              r.rows[0][4].text == "12.50", "row 1 values: 1, Ann, day 0, true, 12.50");
                    check(r.rows[1][1].text == "Zo\xC3\xAB" && r.rows[1][2].i == 20804 && r.rows[1][3].i == 0 &&
                              r.rows[1][4].text == "-3.00", "row 2 values: Zoe (UTF-8), day 20804, false, -3.00");
                }
                xwp::Fetch f; f.stmt_id = c.next_stmt - 1; f.count = 0;
                xwp::net::send_message(c.s, f);
                auto r2 = c.answer();
                check(r2.ready && r2.rows.size() == 1 && r2.complete && r2.complete->more == 0 && r2.complete->rows_sent == 3,
                      "FETCH delivers the last row, more=0, rows_sent=3");
                if (r2.rows.size() == 1) check(r2.rows[0][2].i == 11016, "2000-02-29 is day 11016");

                auto m = c.query("SELECT ID, NOTES FROM notes ORDER BY ID", 10);
                check(m.ready && m.rows.size() == 2, "memo query answers 2 rows" + (m.error ? " (" + m.error->state + " " + m.error->message + ")" : std::string()));
                if (m.rows.size() == 2) {
                    check(m.rows[0][1].tag == xwp::kTagLong && m.rows[0][1].text == big, "memo of 200,000 bytes arrives whole in LONG_CHUNKs");
                    check(m.rows[1][1].tag != xwp::kTagLong, "an empty memo is not a LONG cell");
                }

                auto ins = c.query("INSERT INTO cust (ID, NAME) VALUES (9, 'X')");
                check(ins.ready && has_state(ins.error, "25006"), "INSERT -> 25006, then READY");
                auto bd = c.query("SELECT ID, D FROM blankd ORDER BY ID");
                check(bd.ready && bd.rows.size() == 1 && has_state(bd.error, "22007"), "blank date -> row 1 delivered, then 22007");
                auto mo = c.query("SELECT ID, MOMENT FROM moments WHERE ID < 3 ORDER BY ID", 10);
                check(mo.ready && !mo.error && mo.cols.size() == 2 && mo.cols[1].jdbc_type == xwp::jdbc::TIMESTAMP_WITH_TIMEZONE &&
                          mo.cols[1].scale == 3 && mo.rows.size() == 2 && mo.rows[0][1].i == 1705320000250LL && mo.rows[1][1].i == 1705320000000LL,
                      "a T column arrives as milliseconds since 1970 UTC" + (mo.error ? " (" + mo.error->state + " " + mo.error->message + ")" : std::string()));
                auto mb = c.query("SELECT MOMENT FROM moments WHERE ID = 3");
                check(mb.ready && has_state(mb.error, "22007"), "blank T -> 22007");
                auto bad = c.query("SELECT NOPE FROM cust");
                check(bad.ready && bad.error && bad.error->state != "00000", "bad column -> ERROR then READY (" + (bad.error ? bad.error->state : std::string("none")) + ")");
                auto miss = c.query("SELECT * FROM missing_table");
                check(miss.ready && miss.error.has_value(), "unknown table -> ERROR then READY (" + (miss.error ? miss.error->state : std::string("none")) + ")");

                xwp::Ping p; p.nonce = 0xBEEF;
                xwp::net::send_message(c.s, p);
                auto pf = c.frame();
                check(pf && pf->type == xwp::Pong::type && xwp::Pong::decode(pf->payload).nonce == 0xBEEF, "PING -> PONG same nonce");
                auto pr = c.frame();
                check(pr && pr->type == xwp::Ready::type, "PONG then READY");
                c.bye();
            }
            {
                // Process per connection: two sessions authenticated at once, each answers.
                Client a, b;
                const bool both = a.hello(port, "smoke") && b.hello(port, "smoke") &&
                                  a.auth("member.ai.sqldsmoke", tok_ok) && b.auth("member.ai.sqldsmoke", tok_ok);
                check(both, "two connections authenticated at the same time");
                if (both) {
                    check(a.welcome->session_id != b.welcome->session_id, "two connections have two session ids");
                    auto ra = a.query("SELECT COUNT(*) FROM cust");
                    auto rb = b.query("SELECT COUNT(*) FROM notes");
                    check(ra.ready && rb.ready && !ra.error && !rb.error, "both connections answer a query");
                }
                a.bye(); b.bye();
            }
            {
                Client c;
                check(c.hello(port, "smoke"), "HELLO for the bad-token case");
                check(!c.auth("member.ai.sqldsmoke", "not-the-token") && has_state(c.error, "28000"), "bad token -> 28000");
                check(c.closed_by_peer(), "28000 is followed by close, no READY");
            }
            {
                Client c;
                check(c.hello(port, "smoke"), "HELLO for the no-grant case");
                check(!c.auth("member.ai.sqldnogrant", tok_no) && has_state(c.error, "28000"),
                      "a member without data.sql.read -> 28000 (not distinguished on the wire)");
            }
            {
                // A 1.0 client is answered in 1.0: META kind 6 is not offered to it.
                Client c;
                check(c.hello(port, "smoke", {}, 0) && c.welcome->minor == 0, "a 1.0 client gets WELCOME 1.0");
                check(c.auth("member.ai.sqldsmoke", tok_ok), "AUTH for the 1.0 client");
                auto d = c.meta(xwp::Meta::Display, "cust");
                check(d.ready && has_state(d.error, "0A000"), "META kind 6 from a 1.0 client -> 0A000, then READY");
                auto k4 = c.meta(xwp::Meta::Indexes, "cust");
                check(k4.ready && has_state(k4.error, "0A000"), "META kind 4 from a 1.0 client -> 0A000 (it needs XWP 1.4)");
                c.bye();
            }
            {
                Client c;
                check(!c.hello(port, "nosuch") && has_state(c.error, "3D000"), "unknown database -> 3D000");
            }
            {
                Client c;
                check(!c.hello(port, "smoke", {{"read_only", "0"}}, 1) && has_state(c.error, "0A000"), "read_only=0 from a 1.1 client -> 0A000");
            }
            {
                // A 1.1 client still gets META kind 6 and its writes stay refused 25006.
                Client c;
                check(c.hello(port, "rw", {}, 1) && c.welcome->minor == 1, "a 1.1 client gets WELCOME 1.1");
                check(c.auth("member.ai.sqldsmoke", tok_ok), "AUTH for the 1.1 client");
                auto d = c.meta(xwp::Meta::Display, "cust");
                check(d.ready && !d.error && d.cols.size() == 22, "META kind 6 still served to a 1.1 client");
                auto k7 = c.meta(xwp::Meta::ImportedKeys, "cust");
                check(k7.ready && has_state(k7.error, "0A000"), "META kind 7 from a 1.1 client -> 0A000 (it needs XWP 1.4)");
                auto k8 = c.meta(xwp::Meta::UniqueKeys, "cust");
                check(k8.ready && has_state(k8.error, "0A000"), "META kind 8 from a 1.1 client -> 0A000 (it needs XWP 1.5)");
                auto u = c.query("UPDATE cust SET NAME = 'X' WHERE ID = 1");
                check(u.ready && has_state(u.error, "25006"), "UPDATE from a 1.1 client -> 25006");
                xwp::Txn t; t.op = xwp::Txn::Commit;
                xwp::net::send_message(c.s, t);
                auto e = c.answer();
                check(has_state(e.error, "08P01") && c.closed_by_peer(), "TXN from a 1.1 client -> 08P01, then close");
            }
            // ---------------------------------------------------------------- XWP 1.2 writes (J5)
            auto count_rw = [&](const std::string& where) -> long long {
                Client v;
                if (!v.hello(port, "rw") || !v.auth("member.ai.sqldsmoke", tok_ok)) return -1;
                auto r = v.query("SELECT COUNT(*) FROM cust" + (where.empty() ? std::string() : " WHERE " + where));
                v.bye();
                if (r.rows.size() != 1) return -1;
                return r.rows[0][0].text.empty() ? r.rows[0][0].i : std::stoll(r.rows[0][0].text);
            };
            auto name_of = [&](int id) -> std::string {
                Client v;
                if (!v.hello(port, "rw") || !v.auth("member.ai.sqldsmoke", tok_ok)) return "?";
                auto r = v.query("SELECT NAME FROM cust WHERE ID = " + std::to_string(id));
                v.bye();
                return r.rows.size() == 1 ? r.rows[0][0].text : std::string("?");
            };
            {
                // AIF-117 over the wire. "SAL" in double quotes is the column (it was the text
                // SAL, so a DELETE or UPDATE with a quoted WHERE hit every row); a quoted name
                // that is no column is refused; x/0 is 22012 (it was 0) and CAST of text that is
                // no number is 22018. A refused write changes nothing.
                auto text_of = [](const xwp::Cell& cell) { return cell.text.empty() ? std::to_string(cell.i) : cell.text; };
                auto why = [](const Result& r) { return r.error ? " (" + r.error->state + " " + r.error->message + ")" : std::string(" (no error)"); };
                auto pay = [&]() -> std::string {   // read by another connection: committed rows only
                    Client v;
                    if (!v.hello(port, "rw") || !v.auth("member.ai.sqldsmoke", tok_ok)) return "?";
                    auto r = v.query("SELECT ID, SAL FROM pay ORDER BY ID");
                    v.bye();
                    std::string got;
                    for (const auto& row : r.rows) got += (got.empty() ? "" : " ") + text_of(row[0]) + ":" + text_of(row[1]);
                    return got;
                };
                Client c;
                check(c.hello(port, "rw", {{"read_only", "0"}}) && c.auth("member.ai.sqldsmoke", tok_ok), "a writer connects for PAY");
                auto refused = [&](const std::string& sql, const char* state) {
                    auto r = c.query(sql);
                    check(r.ready && has_state(r.error, state), sql + " -> " + state + why(r));
                };
                auto one_row = [&](const std::string& sql) {
                    auto r = c.query(sql);
                    check(r.ready && !r.error && r.complete && r.complete->rows_sent == 1, sql + " -> 1 row" + why(r));
                };
                auto sel = c.query("SELECT \"NAME\" FROM pay WHERE \"SAL\" > 250");
                check(sel.ready && !sel.error && sel.rows.size() == 1 && sel.rows[0][0].text == "Carl",
                      "a quoted column in SELECT and WHERE is the column" + why(sel));
                auto quotient = c.query("SELECT SAL/DIV FROM pay WHERE ID = 1");
                check(quotient.ready && !quotient.error && quotient.rows.size() == 1, "an ordinary division answers" + why(quotient));
                // AIF-196: a computed value with a fraction ended the query with 22018,
                // because its column was described with no decimals (ODBC-015's fit).
                auto computed = c.query("SELECT ID, SAL / 7, SAL + 0.5 FROM pay WHERE ID = 1");
                check(computed.ready && !computed.error && computed.rows.size() == 1 && computed.rows[0][1].text == "14.285714" &&
                          computed.rows[0][2].text == "100.500000" && computed.cols[1].scale == 6,
                      "a computed value keeps its fraction, 14.285714 at scale 6" + why(computed));
                auto mean = c.query("SELECT AVG(SAL), SUM(SAL) / 7 FROM pay");
                check(mean.ready && !mean.error && mean.rows.size() == 1 && mean.rows[0][0].text == "187.50" &&
                          mean.rows[0][1].text == "107.142857",
                      "AVG and a computed SUM keep their fractions" + why(mean));
                auto joined = c.query("SELECT a.ID, b.NAME, a.SAL + 1 FROM pay a INNER JOIN pay b ON a.ID = b.ID WHERE a.ID = 1");
                check(joined.ready && !joined.error && joined.rows.size() == 1 && joined.cols.size() == 3 &&
                          joined.cols[0].name == "ID" && joined.cols[1].name == "NAME",
                      "a join's columns are named without their alias, as over ODBC" + why(joined));
                refused("UPDATE pay SET SAL = 1 WHERE \"SLA\" > 150", "42S22");
                refused("DELETE FROM pay WHERE \"SLA\" > 150", "42S22");
                refused("SELECT SAL/DIV FROM pay WHERE ID = 2", "22012");
                refused("UPDATE pay SET SAL = SAL/DIV WHERE ID > 0", "22012");   // rows 1, 3 and 4 divide
                refused("SELECT CAST(NAME AS INTEGER) FROM pay WHERE ID = 1", "22018");
                std::string now = pay();
                check(now == "1:100 2:200 3:300 4:150", "the refused writes changed nothing (got " + now + ")");
                one_row("UPDATE pay SET SAL = 1 WHERE \"SAL\" > 250");
                now = pay();
                check(now == "1:100 2:200 3:1 4:150", "UPDATE with a quoted WHERE changed row 3 only (got " + now + ")");
                one_row("DELETE FROM pay WHERE \"SAL\" > 150");
                now = pay();
                check(now == "1:100 3:1 4:150", "DELETE with a quoted WHERE deleted row 2 only (got " + now + ")");
                c.bye();
            }
            {
                // Gate 1: the database is served read_only.
                Client c;
                check(c.hello(port, "smoke", {{"read_only", "0"}}), "HELLO read_only=0 on a read-only database");
                check(c.welcome && c.welcome->params.size() > 1 && c.welcome->params[1].second == "read_only",
                      "WELCOME access=read_only for a read_only database");
                check(c.auth("member.ai.sqldsmoke", tok_ok), "AUTH (read-only database)");
                auto u = c.query("UPDATE cust SET NAME = 'X' WHERE ID = 1");
                check(u.ready && has_state(u.error, "25006"), "UPDATE on a read_only database -> 25006");
                c.bye();
            }
            {
                // Gate 2: the connection did not ask for writes.
                Client c;
                check(c.hello(port, "rw") && c.auth("member.ai.sqldsmoke", tok_ok), "connect rw with read_only=1 (default)");
                check(c.welcome && c.welcome->params.size() > 1 && c.welcome->params[1].second == "read_write",
                      "WELCOME access=read_write for a read_write database");
                auto u = c.query("UPDATE cust SET NAME = 'X' WHERE ID = 1");
                check(u.ready && has_state(u.error, "25006"), "UPDATE on a read_only=1 connection -> 25006");
                c.bye();
            }
            {
                // Gate 3: the member holds data.sql.read but not data.sql.write.
                Client c;
                check(c.hello(port, "rw", {{"read_only", "0"}}) && c.auth("member.ai.sqldreader", tok_rd),
                      "a reader connects read_only=0");
                auto u = c.query("UPDATE cust SET NAME = 'X' WHERE ID = 1");
                check(u.ready && has_state(u.error, "42501"), "UPDATE without data.sql.write -> 42501");
                c.bye();
            }
            {
                Client c;
                check(c.hello(port, "rw", {{"read_only", "0"}}) && c.auth("member.ai.sqldsmoke", tok_ok), "a writer connects read_only=0");
                auto u = c.query("UPDATE cust SET NAME = 'Anna' WHERE ID = 1");
                check(u.ready && !u.error && u.complete && u.complete->rows_sent == 1 && u.complete->command_tag == "UPDATE" &&
                          u.cols.empty() && u.ready_state == 'I',
                      "autocommit UPDATE by key -> COMPLETE 1 row, tag UPDATE, READY idle" +
                          (u.error ? " (" + u.error->state + " " + u.error->message + ")" : std::string()));
                check(name_of(1) == "Anna", "another connection sees the UPDATE (got " + name_of(1) + ")");
                auto nk = c.query("UPDATE nokey SET NAME = 'Lee' WHERE ID = 1");
                check(nk.ready && has_state(nk.error, "55000"), "UPDATE of a keyless table -> 55000 (7.7a)");
                auto nki = c.query("INSERT INTO nokey (ID, NAME) VALUES (2, 'Lee')");
                check(nki.ready && has_state(nki.error, "55000"), "INSERT into a keyless table -> 55000");
                // The literals cascade_app sends (uidef_data_server.cpp to_literal).
                auto lit = c.query("UPDATE cust SET NAME = 'O''Hara', BORN = DATE '2026-12-17', ACTIVE = FALSE, AMT = 12.5 WHERE ID = 1");
                check(lit.ready && !lit.error && lit.complete && lit.complete->rows_sent == 1,
                      "UPDATE with '' quote, DATE literal, FALSE and a decimal" + (lit.error ? " (" + lit.error->state + " " + lit.error->message + ")" : std::string()));
                auto nul = c.query("UPDATE cust SET AMT = NULL WHERE ID = 1");
                check(nul.ready && has_state(nul.error, "23000"), "NULL into a field not declared NULL -> 23000 (engine rule, x64 NULL R1-R5)");
                {
                    Client v;
                    if (v.hello(port, "rw", {{"blank_as_null", "1"}}) && v.auth("member.ai.sqldsmoke", tok_ok)) {
                        auto r = v.query("SELECT NAME, BORN, ACTIVE, AMT FROM cust WHERE ID = 1");
                        check(r.rows.size() == 1 && r.rows[0][0].text == "O'Hara" && r.rows[0][1].i == 20804 &&
                                  r.rows[0][2].i == 0 && r.rows[0][3].text == "12.50",
                              "the literals read back: O'Hara, day 20804, false, 12.50");
                        v.bye();
                    }
                }
                // AIF-196: UPDATE and DELETE reach the rows an accented search finds, and no other.
                c.query("UPDATE cust SET NAME = 'Zo\xC3\xAB' WHERE ID = 1");
                auto acc = c.query("UPDATE cust SET NAME = 'Anna' WHERE NAME = 'Zo\xC3\xAB' AND ID = 1");
                check(acc.ready && !acc.error && acc.complete && acc.complete->rows_sent == 1 && name_of(1) == "Anna",
                      "UPDATE .. WHERE an accented name changes its row" + (acc.error ? " (" + acc.error->state + " " + acc.error->message + ")" : std::string()));
                auto accd = c.query("DELETE FROM cust WHERE NAME = 'Zo\xC3\xAB' AND ID = 1");
                check(accd.ready && !accd.error && accd.complete && accd.complete->rows_sent == 0 && name_of(1) == "Anna",
                      "DELETE .. WHERE an accented name leaves other rows");
                // What is stored is the table's page, or UTF-8 in a memo.
                const auto holds = [&](const char* file, const std::string& bytes) {
                    std::ifstream f(dbrw / file, std::ios::binary);
                    const std::string all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                    return all.find(bytes) != std::string::npos;
                };
                const auto wrote = [&](const std::string& sql, const char* file, const std::string& bytes) {
                    auto w = c.query(sql);
                    check(w.ready && !w.error && w.complete && w.complete->rows_sent == 1 && holds(file, bytes),
                          std::string("stored in the table's own page: ") + file + (w.error ? " (" + w.error->state + " " + w.error->message + ")" : std::string()));
                };
                wrote("UPDATE cust SET NAME = 'Ren\xC3\xA9' WHERE ID = 1", "cust.dbf", "Ren\xE9 ");
                check(name_of(1) == "Ren\xC3\xA9", "the stored name reads back");
                wrote("UPDATE wdos SET NAME = ('O' + CHR(39) + 'Ren\xC3\xA9') WHERE ID = 1", "wdos.dbf", "O'Ren\x82 ");
                wrote("UPDATE wforced SET NAME = '\xC5\x81\xC3\xB3" "d\xC5\xBA' WHERE ID = 1", "wforced.dbf", "\xA3\xF3" "d\x9F ");
                wrote("INSERT INTO wdos (NAME) VALUES ('\xC3\x85sa')", "wdos.dbf", "\x8Fsa ");
                wrote("UPDATE wmemo SET NOTES = 'Ren\xC3\xA9 \xE6\x97\xA5' WHERE ID = 1", "wmemo.dtx", "Ren\xC3\xA9 \xE6\x97\xA5");
                auto lacks = c.query("UPDATE cust SET NAME = '\xE6\x97\xA5' WHERE ID = 1");
                check(lacks.ready && has_state(lacks.error, "22018") && name_of(1) == "Ren\xC3\xA9",
                      "a character the page lacks -> 22018, nothing written (" + (lacks.error ? lacks.error->state + " " + lacks.error->message : std::string("no error")) + ")");
                c.query("UPDATE cust SET NAME = 'Anna' WHERE ID = 1");
                auto pku = c.query("UPDATE cust SET ID = 7 WHERE ID = 1");
                check(pku.ready && pku.error.has_value(), "UPDATE of the primary key itself is refused (" +
                      (pku.error ? pku.error->state : std::string("none")) + ")");
                auto ddl = c.query("DROP TABLE cust");
                check(ddl.ready && has_state(ddl.error, "0A000"), "DROP TABLE -> 0A000 (XWP writes are DML only)");
                auto beg = c.query("BEGIN");
                check(beg.ready && has_state(beg.error, "0A000"), "BEGIN as SQL text -> 0A000 (use TXN)");
                auto two = c.query("DELETE FROM cust WHERE ID = 1; DELETE FROM cust WHERE ID = 2");
                check(two.ready && has_state(two.error, "0A000"), "two statements in one QUERY -> 0A000");
                // The engine mints a primary key when the row is created and never lets
                // it be written (SQLSEL 23000): INSERT names the other fields only.
                auto pkw = c.query("INSERT INTO cust (ID, NAME) VALUES (9, 'Dee')");
                check(pkw.ready && has_state(pkw.error, "23000"), "INSERT that writes the primary key -> 23000 (engine rule)");
                auto ins = c.query("INSERT INTO cust (NAME) VALUES ('Dee')");
                check(ins.ready && !ins.error && ins.complete && ins.complete->rows_sent == 1 && ins.complete->command_tag == "INSERT",
                      "INSERT -> COMPLETE 1 row, tag INSERT" + (ins.error ? " (" + ins.error->state + " " + ins.error->message + ")" : std::string()));
                check(count_rw("") == 4, "4 rows after the INSERT");
                auto minted = c.query("SELECT ID FROM cust WHERE NAME = 'Dee'");
                const std::int64_t new_id = minted.rows.size() == 1 ? minted.rows[0][0].i : -1;
                check(new_id > 3, "the INSERT minted key " + std::to_string(new_id));
                // XWP 1.3 (7.12): the INSERT's answer carries the key COMMIT minted.
                check(ins.cols.size() == 1 && ins.cols[0].name == "ID" && ins.cols[0].jdbc_type == xwp::jdbc::BIGINT &&
                          ins.rows.size() == 1 && ins.rows[0].size() == 1 && ins.rows[0][0].i == new_id,
                      "1.3 INSERT answers with the minted key ID " +
                          (ins.rows.size() == 1 && !ins.rows[0].empty() ? std::to_string(ins.rows[0][0].i) : std::string("(none)")));
                auto two_rows = c.query("INSERT INTO cust (NAME) VALUES ('Eve'), ('Flo')");
                check(two_rows.ready && !two_rows.error && two_rows.complete && two_rows.complete->rows_sent == 2 &&
                          two_rows.rows.size() == 2 && two_rows.rows[0][0].i == new_id + 1 && two_rows.rows[1][0].i == new_id + 2,
                      "a two-row INSERT answers with both keys, in order");
                auto drop2 = c.query("DELETE FROM cust WHERE NAME = 'Eve' OR NAME = 'Flo'");
                check(drop2.ready && !drop2.error && drop2.complete && drop2.complete->rows_sent == 2, "DELETE the two rows again");
                {
                    // A 1.2 client gets the 1.2 answer: COMPLETE only, no result set.
                    Client old12;
                    if (old12.hello(port, "rw", {{"read_only", "0"}}, 2) && old12.auth("member.ai.sqldsmoke", tok_ok)) {
                        auto i12 = old12.query("INSERT INTO cust (NAME) VALUES ('Old')");
                        check(i12.ready && !i12.error && i12.complete && i12.complete->rows_sent == 1 && i12.cols.empty() && i12.rows.empty(),
                              "a 1.2 client's INSERT gets COMPLETE only (no key rows)");
                        auto d12 = old12.query("DELETE FROM cust WHERE NAME = 'Old'");
                        check(d12.ready && !d12.error, "DELETE the 1.2 client's row");
                        old12.bye();
                    } else {
                        check(false, "a 1.2 writer connects");
                    }
                }
                // The app's optimistic edit (DQ-0047): WHERE key AND field = the value read.
                // One predicate per type the app sends, and a blank row's empty cells.
                {
                    const std::string k = std::to_string(new_id);
                    auto opt = [&](const std::string& where) {
                        auto u = c.query("UPDATE cust SET NAME = NAME WHERE ID = " + where);
                        return u.ready && !u.error && u.complete ? static_cast<long long>(u.complete->rows_sent) : -1LL;
                    };
                    check(opt("3 AND NAME = 'Bob'") == 1, "optimistic C: stored 'Bob' (padded) matches 'Bob'");
                    check(opt("3 AND NAME = 'Bobx'") == 0, "optimistic C: a changed value matches nothing (0 rows)");
                    check(opt("3 AND AMT = 3.00") == 1, "optimistic N(8,2): 3.00");
                    check(opt("3 AND BORN = DATE '1990-01-01'") == 1, "optimistic D: DATE literal");
                    check(opt("3 AND ACTIVE = TRUE") == 1, "optimistic L: TRUE");
                    // Measured 2026-12-17: a blank N or D reads NULL over the wire but is not
                    // IS NULL in SQLSEL; the app's predicate for an empty read is (f IS NULL OR EMPTY(f)).
                    check(opt(k + " AND (AMT IS NULL OR EMPTY(AMT))") == 1, "optimistic: a blank N matches (IS NULL OR EMPTY)");
                    check(opt(k + " AND (BORN IS NULL OR EMPTY(BORN))") == 1, "optimistic: a blank D matches (IS NULL OR EMPTY)");
                    check(opt("3 AND (AMT IS NULL OR EMPTY(AMT))") == 0, "optimistic: a filled N does not match the empty predicate");
                    check(opt(k + " AND (NAME IS NULL OR NAME = 'Dee')") == 1, "optimistic: C with IS NULL OR = value");
                }
                auto del = c.query("DELETE FROM cust WHERE ID = " + std::to_string(new_id));
                check(del.ready && !del.error && del.complete && del.complete->rows_sent == 1 && del.complete->command_tag == "DELETE",
                      "DELETE by key -> COMPLETE 1 row, tag DELETE");
                check(count_rw("") == 3, "3 rows after the DELETE");

                // Manual commit: the first DML opens a transaction; ROLLBACK undoes it.
                auto off = c.txn(xwp::Txn::AutocommitOff);
                check(off.ready && !off.error && off.ready_state == 'I', "TXN autocommit off -> READY idle");
                auto d3 = c.query("DELETE FROM cust WHERE ID = 3");
                check(d3.ready && !d3.error && d3.ready_state == 'T', "DELETE in manual mode -> READY 'T'" +
                      (d3.error ? " (" + d3.error->state + " " + d3.error->message + ")" : std::string()));
                auto ti = c.query("INSERT INTO cust (NAME) VALUES ('Staged')");
                bool minted_notice = false;
                for (const auto& n : ti.notices) minted_notice |= n.message.find("minted at COMMIT") != std::string::npos;
                check(ti.ready && !ti.error && ti.rows.empty() && minted_notice,
                      "INSERT inside a transaction: no key yet, NOTICE says it is minted at COMMIT");
                auto rb = c.txn(xwp::Txn::Rollback);
                check(rb.ready && !rb.error && rb.ready_state == 'I', "TXN rollback -> READY idle");
                check(count_rw("ID = 3") == 1, "the rolled-back DELETE left row 3");
                check(count_rw("NAME = 'Staged'") == 0, "the rolled-back INSERT left no row");
                auto u2 = c.query("UPDATE cust SET NAME = 'Zed' WHERE ID = 2");
                check(u2.ready && !u2.error && u2.ready_state == 'T', "UPDATE in manual mode -> READY 'T'");
                auto cm = c.txn(xwp::Txn::Commit);
                check(cm.ready && !cm.error && cm.ready_state == 'I', "TXN commit -> READY idle");
                check(name_of(2) == "Zed", "another connection sees the committed UPDATE");
                auto again = c.txn(xwp::Txn::Commit);
                check(again.ready && !again.error, "TXN commit with nothing open is a no-op");
                auto u3 = c.query("UPDATE cust SET NAME = 'Ghost' WHERE ID = 3");
                check(u3.ready && u3.ready_state == 'T', "an open transaction before disconnect");
                c.bye();
            }
            std::this_thread::sleep_for(300ms);
            check(name_of(3) == "Bob", "a connection that leaves with a transaction open rolls it back (got " + name_of(3) + ")");
            {
                // Autocommit back on commits what is open (JDBC setAutoCommit(true)).
                Client c;
                check(c.hello(port, "rw", {{"read_only", "0"}}) && c.auth("member.ai.sqldsmoke", tok_ok), "writer reconnects");
                c.txn(xwp::Txn::AutocommitOff);
                auto u = c.query("UPDATE cust SET NAME = 'Bo' WHERE ID = 3");
                check(u.ready && u.ready_state == 'T', "manual UPDATE before autocommit on");
                auto on = c.txn(xwp::Txn::AutocommitOn);
                check(on.ready && !on.error && on.ready_state == 'I', "TXN autocommit on -> READY idle");
                check(name_of(3) == "Bo", "autocommit on committed the open UPDATE");
                c.bye();
            }
            {
                // AIF-196: accented saves inside a transaction, as cascade_app's Commit and
                // Rollback send them. The files are read once the transaction has ended.
                const std::string rene = "Ren\xC3\xA9", zoe = "Zo\xC3\xAB";
                Client c;
                check(c.hello(port, "rw", {{"read_only", "0"}}) && c.auth("member.ai.sqldsmoke", tok_ok), "a writer connects for accented transactions");
                const auto bytes = [&](const char* file) {
                    std::ifstream f(dbrw / file, std::ios::binary);
                    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                };
                const auto holds = [&](const char* file, const std::string& b) { return bytes(file).find(b) != std::string::npos; };
                const auto staged = [&](const std::string& sql, const char* what) {
                    auto u = c.query(sql);
                    check(u.ready && !u.error && u.ready_state == 'T' && u.complete && u.complete->rows_sent == 1,
                          std::string("staged: ") + what + (u.error ? " (" + u.error->state + " " + u.error->message + ")" : std::string()));
                };
                const auto end = [&](std::uint8_t op, const char* what) {
                    auto e = c.txn(op);
                    check(e.ready && !e.error && e.ready_state == 'I', std::string(what) + (e.error ? " (" + e.error->state + " " + e.error->message + ")" : std::string()));
                };
                const std::string set1 = "UPDATE cust SET NAME = '" + rene + "' WHERE ID = 1";
                const std::string dos1 = "UPDATE wdos SET NAME = '" + zoe + "' WHERE ID = 1";
                const std::string memo1 = "UPDATE wmemo SET NOTES = 'tx " + zoe + "' WHERE ID = 1";
                const std::string ins = "INSERT INTO wdos (NAME) VALUES ('tx" + rene + "')";
                const auto memo_of = [&]() -> std::string {
                    Client v;
                    if (!v.hello(port, "rw") || !v.auth("member.ai.sqldsmoke", tok_ok)) return "?";
                    auto r = v.query("SELECT NOTES FROM wmemo WHERE ID = 1");
                    v.bye();
                    return r.rows.size() == 1 ? r.rows[0][0].text : std::string("?");
                };
                const std::string name_was = name_of(1), memo_was = memo_of(), cust_was = bytes("cust.dbf"), dos_was = bytes("wdos.dbf");
                c.txn(xwp::Txn::AutocommitOff);

                staged(set1, "Windows-1252 UPDATE"); staged(dos1, "DOS 850 UPDATE");
                staged(memo1, "memo UPDATE"); staged(ins, "DOS 850 INSERT");
                check(name_of(1) == name_was, "another connection does not see the staged name");
                end(xwp::Txn::Rollback, "rollback of accented saves");
                check(name_of(1) == name_was && memo_of() == memo_was && bytes("cust.dbf") == cust_was && bytes("wdos.dbf") == dos_was,
                      "a rollback leaves the tables byte for byte, and the memo, as they were");

                staged(set1, "Windows-1252 UPDATE"); staged(dos1, "DOS 850 UPDATE");
                staged(memo1, "memo UPDATE"); staged(ins, "DOS 850 INSERT");
                end(xwp::Txn::Commit, "commit of accented saves");
                check(name_of(1) == rene && holds("cust.dbf", "Ren\xE9 "), "committed in the Windows-1252 table's page");
                check(holds("wdos.dbf", "Zo\x89 ") && holds("wdos.dbf", "txRen\x82 "), "committed in the DOS 850 table's page, UPDATE and INSERT");
                check(memo_of() == "tx " + zoe, "committed in the memo as UTF-8");

                // A refused character stops its own statement; the edits around it stay staged.
                const std::string two_was = name_of(2);
                staged("UPDATE cust SET NAME = '" + zoe + "' WHERE ID = 1", "an edit before the refusal");
                auto no = c.query("UPDATE cust SET NAME = '\xE6\x97\xA5' WHERE ID = 2");
                check(no.ready && has_state(no.error, "22018") && no.ready_state == 'T',
                      std::string("a refused character inside a transaction -> 22018, still open (") + static_cast<char>(no.ready_state) + " " + (no.error ? no.error->state + " " + no.error->message : std::string("no error")) + ")");
                staged("UPDATE cust SET NAME = '" + rene + "' WHERE ID = 3", "an edit after the refusal");
                end(xwp::Txn::Commit, "commit after a refusal");
                check(name_of(1) == zoe && name_of(2) == two_was && name_of(3) == rene, "the commit saved the two good edits and not the refused one");

                staged("UPDATE cust SET NAME = 'Gone' WHERE ID = 1", "an edit before the refusal");
                auto no2 = c.query("UPDATE cust SET NAME = '\xE6\x97\xA5' WHERE ID = 2");
                check(has_state(no2.error, "22018"), "refused again");
                end(xwp::Txn::Rollback, "rollback after a refusal");
                check(name_of(1) == zoe && name_of(2) == two_was, "the rollback undid the edit before the refusal");

                // cascade_app finds the row again by its old values.
                staged("UPDATE cust SET NAME = 'Anna' WHERE ID = 1 AND NAME = '" + zoe + "'", "an edit that checks the old accented value");
                staged("UPDATE cust SET NAME = '" + rene + "' WHERE ID = 1 AND NAME = 'Anna'", "a second edit of the staged row");
                end(xwp::Txn::Commit, "commit of edits checked by old value");
                check(name_of(1) == rene, "the last edit won");
                c.query("UPDATE cust SET NAME = 'Bo' WHERE ID = 3");
                end(xwp::Txn::AutocommitOn, "autocommit back on");
                c.bye();
            }
            {
                // DQ-0051 (owner 2026-12-17, "Check points in the engine"): statement_timeout_s
                // and CANCEL stop a statement at the engine's next check point with 57014,
                // and the connection goes on.
                const std::string slow = "SELECT COUNT(*) FROM big A, big B, big C WHERE A.ID + B.ID + C.ID < 0";
                Client c;
                check(c.hello(port, "smoke") && c.auth("member.ai.sqldsmoke", tok_ok), "slow-query client connects");
                const auto t0 = std::chrono::steady_clock::now();
                auto t = c.query(slow);
                const auto secs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count() / 1000.0;
                check(has_state(t.error, "57014") && t.error->message.find("statement timeout") != std::string::npos,
                      "statement_timeout_s 2 stops a billion-row join with 57014 (got " +
                          (t.error ? t.error->state + " " + t.error->message : std::string("no error")) + ")");
                check(secs >= 1.5 && secs < 15, "the timeout came after about 2 s (took " + std::to_string(secs) + " s)");
                check(t.ready, "READY follows the timeout");
                auto after = c.query("SELECT ID FROM cust");
                check(!after.error && after.rows.size() == 3, "the same connection runs the next statement");

                // CANCEL from a second connection with the session's key.
                const std::uint32_t sid = c.welcome->session_id;
                const std::uint64_t key = c.welcome->cancel_key;
                auto cancel_with = [&](std::uint64_t k) {
                    Socket x = xwp::net::connect_tcp("127.0.0.1", port);
                    xwp::Preamble pre;
                    xwp::Cancel m; m.session_id = sid; m.cancel_key = k;
                    const bool sent = x != xwp::net::kInvalid && xwp::net::write_bytes(x, xwp::encode_preamble(pre)) &&
                                      xwp::net::send_message(x, m);
                    std::uint8_t b;
                    const bool closed = sent && xwp::net::read_exact(x, &b, 1, 5000) == xwp::net::ReadStatus::Closed;
                    xwp::net::close_socket(x);
                    return closed;
                };
                xwp::Query q; q.stmt_id = c.next_stmt++; q.sql = slow;
                const auto t1 = std::chrono::steady_clock::now();
                check(xwp::net::send_message(c.s, q), "slow query sent");
                std::this_thread::sleep_for(400ms);
                check(cancel_with(key), "CANCEL connection is closed without a reply");
                auto k = c.answer();
                const auto csecs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t1).count() / 1000.0;
                check(has_state(k.error, "57014") && k.error->message.find("user request") != std::string::npos,
                      "CANCEL stops the running statement with 57014 (got " +
                          (k.error ? k.error->state + " " + k.error->message : std::string("no error")) + ")");
                check(csecs < 1.9, "the cancel came before the 2 s limit (took " + std::to_string(csecs) + " s)");
                auto after2 = c.query("SELECT ID FROM cust");
                check(!after2.error && after2.rows.size() == 3, "the connection goes on after a cancel");

                // A wrong key is ignored: the statement runs on until its time limit.
                q.stmt_id = c.next_stmt++;
                check(xwp::net::send_message(c.s, q), "slow query sent again");
                std::this_thread::sleep_for(400ms);
                check(cancel_with(key ^ 0x5a5a5a5a5a5a5a5aull), "a wrong-key CANCEL is also closed without a reply");
                auto w = c.answer();
                check(has_state(w.error, "57014") && w.error->message.find("statement timeout") != std::string::npos,
                      "a wrong-key CANCEL does not stop the statement (it times out instead)");
                c.bye();
            }
            {
                // AIF-215 (contract 9l): member_limits. sqldquick has 1 second where the
                // server allows 2; sqldsmall has 128 MB.
                const std::string slow = "SELECT COUNT(*) FROM big A, big B, big C WHERE A.ID + B.ID + C.ID < 0";
                const auto run = [&](Client& c, const std::string& sql, double& secs) {
                    const auto t0 = std::chrono::steady_clock::now();
                    auto a = c.query(sql);
                    secs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count() / 1000.0;
                    return a;
                };
                double secs = 0;
                Client quick, writer, other;
                check(quick.hello(port, "smoke") && quick.auth("member.ai.sqldquick", tok_quick), "a member with its own time limit connects");
                auto t = run(quick, slow, secs);
                check(has_state(t.error, "57014") && secs >= 0.8 && secs < 1.9,
                      "its statement stops after 1 s, not the server's 2 (" + std::to_string(secs) + " s, " + said(t) + ")");
                quick.bye();

                check(writer.hello(port, "rw", {{"read_only", "0"}}) && writer.auth("member.ai.sqldsmall", tok_small), "a member with a memory limit connects");
                auto w = writer.query("UPDATE cust SET NAME = 'Gone' WHERE ID = 1");
                check(w.ready && has_state(w.error, "25006"), "a login with a memory limit may only read (" + said(w) + ")");
                writer.bye();
                check(other.hello(port, "smoke") && other.auth("member.ai.sqldsmoke", tok_ok), "an unlisted member connects");
                auto u = run(other, slow, secs);
                check(has_state(u.error, "57014") && secs >= 1.5, "an unlisted member keeps the server's 2 s (" + std::to_string(secs) + " s)");
                auto big = other.query("SELECT A.ID, B.ID FROM big A, big B WHERE A.ID <= 300");
                check(!has_state(big.error, "53200"), "and has no memory limit (" + said(big) + ")");
                other.bye();
            }
            {
                // What sqld.json may say in member_limits: a mistake stops the server at start.
                const auto refused = [&](const std::string& limits, const std::string& expect) {
                    const fs::path p = root / "limits.json";
                    { std::ofstream(p) << "{ \"limits\": { \"statement_timeout_s\": 60 }, \"member_limits\": " << limits << " }"; }
                    sqld::Config c;
                    std::string e;
                    check(!sqld::load_config(p, c, e) && e.find(expect) != std::string::npos, "member_limits " + limits + " -> " + e);
                };
                refused("[]", "must be an object");
                refused("{ \"sqlpage\": { \"memory_mb\": 512 } }", "starts with");
                refused("{ \"member.a\": {} }", "must be an object with");
                refused("{ \"member.a\": { \"memory\": 512 } }", "unknown key 'memory'");
                refused("{ \"member.a\": { \"memory_mb\": 16 } }", "must be 128..");
                refused("{ \"member.a\": { \"statement_timeout_s\": 61 } }", "must be 1..60");
                refused("{ \"member.a\": { \"statement_timeout_s\": 60, \"memory_mb\": 1024 } }", "databases must name");   // the limits are fine
            }
            {
                // Contract 9m: what a stranger's SELECT may not do. FILETOBLOB and BLOBTOFILE
                // are functions of the CLI; the SQL server must never have them.
                Client c;
                check(c.hello(port, "smoke") && c.auth("member.ai.sqldsmall", tok_small), "a limited login connects");
                const fs::path aim = root / "written_by_select.txt";
                const std::string in = log.generic_string(), out = aim.generic_string();
                for (const std::string& call : {"FILE('" + in + "')", "FILETOBLOB('" + in + "')", "BLOBTOFILE('x', '" + out + "')"}) {
                    const auto a = c.query("SELECT " + call + " AS A FROM cust");
                    check(a.ready && a.error && a.error->message.find("unknown function") != std::string::npos, call.substr(0, call.find('(')) + " is not a function here");
                }
                check(!fs::exists(aim), "and no file was written");

                const auto times = [](const std::string& what, int n) { std::string s; for (int i = 0; i < n; ++i) s += what; return s; };
                for (const auto& [name, sql] : std::vector<std::pair<std::string, std::string>>{
                         {"brackets", "SELECT ID FROM cust WHERE " + times("(", 40000) + "1=1" + times(")", 40000)},
                         {"calls", "SELECT " + times("ABS(", 20000) + "1" + times(")", 20000) + " AS A FROM cust"},
                         {"NOT", "SELECT ID FROM cust WHERE " + times("NOT ", 20000) + "1=1"},
                         {"signs", "SELECT " + times("- ", 20000) + "1 AS A FROM cust"},
                         {"CASE", "SELECT " + times("CASE WHEN 1=1 THEN ", 20000) + "1" + times(" ELSE 0 END", 20000) + " AS A FROM cust"}}) {
                    const auto a = c.query(sql);
                    check(a.ready && has_state(a.error, "54001"), "20,000 or more nested " + name + " -> 54001 (" + (a.error ? a.error->state : std::string("no error")) + ")");
                }
                const auto fine = c.query("SELECT ID FROM cust WHERE " + times("(", 200) + "1=1" + times(")", 200) + " AND NAME <> '" + times("(", 300) + "'");
                check(!fine.error && fine.rows.size() == 3, "200 brackets run, and those inside quotes do not count");
                c.bye();

                // One row's work can outlast the time limit: the engine looks at the clock
                // between rows. sqldheavy has 1 second and 128 MB.
                Client h;
                check(h.hello(port, "smoke") && h.auth("member.ai.sqldheavy", tok_heavy), "a login with both limits connects");
                std::string heavy = "SELECT ";
                for (int i = 0; i < 400; ++i) heavy += (i ? ", " : "") + std::string("LEN(SHA256(REPLICATE('x', 20000000))) AS A") + std::to_string(i);
                const auto t0 = std::chrono::steady_clock::now();
                const auto a = h.query(heavy + " FROM cust");
                const auto secs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count() / 1000.0;
                check(!a.ready && secs >= 3.5 && secs < 8, "work inside one row past the limit ends the connection (" + std::to_string(secs) + " s)");
                Client again;
                check(again.hello(port, "smoke") && again.auth("member.ai.sqldheavy", tok_heavy) && again.query("SELECT ID FROM cust").rows.size() == 3,
                      "and the server serves the next connection");
                again.bye();
            }
            std::this_thread::sleep_for(300ms);   // let the last workers write their exit lines
            server.stop();

            const std::string text = slurp(log);
            check(text.find("event=listen") != std::string::npos, "log: listen line");
            check(text.find("event=auth_ok") != std::string::npos, "log: auth_ok line");
            check(text.find("event=auth_fail") != std::string::npos, "log: auth_fail line");
            check(text.find("event=statement class=SELECT") != std::string::npos, "log: statement lines");
            check(text.find("event=stopped") != std::string::npos, "log: stopped line");
            check(text.find(tok_ok) == std::string::npos && text.find(tok_no) == std::string::npos &&
                      text.find("not-the-token") == std::string::npos, "log carries no token");
            check(text.find("SELECT ID, NAME") == std::string::npos, "log carries no SQL text without --log-sql");
            check(text.find("event=write_denied") != std::string::npos, "log: write_denied line");
            check(text.find("lmdb_from=config") != std::string::npos && text.find("lmdbrw") != std::string::npos,
                  "log: a writable session uses the configured lmdb folder");
            check(text.find("event=txn op=rollback outcome=ok") != std::string::npos, "log: txn rollback line");
            check(text.find("class=UPDATE affected=1") != std::string::npos, "log: UPDATE affected=1");
            check(text.find("affected=2 keys=2") != std::string::npos, "log: INSERT affected=2 keys=2");
            check(text.find("cancel_request delivered=yes") != std::string::npos &&
                      text.find("cancel_request delivered=no") != std::string::npos,
                  "log: one CANCEL delivered, the wrong-key one not");
            check(text.find("event=hard_stop limit_s=1") != std::string::npos, "log: hard_stop line");
            check(text.find("timeout_s=1") != std::string::npos && text.find("memory_mb=128") != std::string::npos, "log: a login's own limits");
            check(text.find("sqlstate=57014") != std::string::npos, "log: a statement ended 57014");
#ifdef X64BASE_SQLD_VERSION
            check(text.find("event=listen version=" X64BASE_SQLD_VERSION " maturity=" X64BASE_SQLD_MATURITY " ") != std::string::npos,
                  "log: the listener's first line names its version and maturity");
#endif
            if (g_fail) std::cout << "---- server log ----\n" << text << "--------------------\n";

            // AIF-215: on macOS the two-second timeout can fire before the
            // worker reaches 128 MB. Use a fresh listener and log so neither
            // a timeout nor another session's memory event can pass this test.
            const auto memory_port = sqldtest::free_port();
            const auto memory_cfg = root / "memory.json";
            const auto memory_log = root / "memory.log";
            write_config(memory_cfg, memory_log, memory_port, 60);
            sqldtest::Server memory_server;
            const bool launched = memory_server.start(exe, memory_cfg, root / "memory.out");
            const bool listening = launched && wait_for_listener(memory_port);
            check(listening, "memory test server listens");
            if (listening) {
                Client mem;
                check(mem.hello(memory_port, "smoke") && mem.auth("member.ai.sqldsmall", tok_small), "it connects to read");
                check(mem.query("SELECT ID FROM cust").rows.size() == 3, "a small query works under the limit");
                for (int i = 0; i < 2; ++i) {
                    auto m = mem.query("SELECT A.ID, B.ID, C.ID FROM big A, big B, big C");
                    check(m.ready && has_state(m.error, "53200") && m.error->message.find("128 MB") != std::string::npos,
                          "a query past 128 MB -> 53200 in words (" + said(m) + ")");
                    auto after = mem.query("SELECT ID, NAME FROM cust");
                    check(!after.error && after.rows.size() == 3 && after.rows[1][1].text == "Zo\xC3\xAB",
                          "the same connection answers the next query (" + said(after) + ")");
                }
                mem.bye();
            } else {
                std::cout << slurp(root / "memory.out");
            }
            if (launched) memory_server.stop();
            const auto memory_text = slurp(memory_log);
            check(memory_text.find("statement_stopped reason=memory") != std::string::npos,
                  "memory test log: a statement stopped for memory");
            if (g_fail) std::cout << "---- memory server log ----\n" << memory_text << "--------------------\n";
        } else {
            if (started) server.stop();
            std::cout << slurp(root / "listener.out");
        }
    } catch (const std::exception& e) {
        check(false, std::string("fixture: ") + e.what());
    }

    if (!g_fail) fs::remove_all(root, ec);
    else std::cout << "scratch kept at " << root.string() << "\n";
    std::cout << "SQLD-SMOKE: " << (g_fail ? "FAIL" : "PASS") << " (" << g_pass << " passed, " << g_fail << " failed)\n";
    return g_fail ? 1 : 0;
}
