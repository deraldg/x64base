// @dottalk.file v1
// subsystem: sqld
// layer: source
// owns: one x64base_sqld connection: the XWP 1.0 conversation over one x64odbc::Session
// project: project.x64base.jdbc
// lane: AIF-196
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_SQLD_SERVER_V1
//
// Contract S (docs/contracts/X64BASE_SQLD_SERVER_V1.md) and XWP 1.0
// (docs/contracts/X64BASE_XWP_V1.md). One worker process serves one connection for its
// whole life (S-a, process per connection), so the session, the identity principal and
// every engine global are this connection's alone.
#include "sqld_worker.hpp"
#include "sqld_memory.hpp"
#include "sqld_text.hpp"
#include "sqld_values.hpp"
#include "sqld_version.hpp"
#include "sqlsel/dml_context.hpp"
#include "sqlsel/interrupt.hpp"   // DQ-0051: the engine's stop flag
#include <sodium.h>

#include "common/path_state.hpp"
#include "identity/audit_event.hpp"
#include "identity/identity_admin.hpp"
#include "identity/identity_bootstrap.hpp"
#include "session/session.hpp"
#include "cli/table_index_locate.hpp"   // XWP 1.4 META kind 4 (M5a)
#include "xbase.hpp"
#include "cli/ddl_sidecar_relations.hpp"   // XWP 1.4 META kind 7 (M5a)
#include "cli/row_key_plan.hpp"   // XWP 1.3: the keys COMMIT minted (getGeneratedKeys)

#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <sstream>
#include <thread>

#ifdef _WIN32
#  include <process.h>
#  define SQLD_GETPID _getpid
#else
#  include <unistd.h>
#  define SQLD_GETPID getpid
#endif

namespace sqld {

namespace fs = std::filesystem;
using net::Socket;

void log_line(const Config& cfg, const std::string& fields) {
    const auto now = std::time(nullptr);
    std::tm tmv{};
#ifdef _WIN32
    localtime_s(&tmv, &now);
#else
    localtime_r(&now, &tmv);
#endif
    char ts[40];
    std::strftime(ts, sizeof ts, "%Y-%m-%dT%H:%M:%S%z", &tmv);
    std::string line = std::string(ts) + " pid=" + std::to_string(SQLD_GETPID()) + " " + fields + "\n";
    if (cfg.log.empty()) { std::fputs(line.c_str(), stderr); return; }
    // One append per line; every worker writes the same file.
    if (FILE* f = std::fopen(cfg.log.string().c_str(), "ab")) {
        std::fwrite(line.data(), 1, line.size(), f);
        std::fclose(f);
    }
}

namespace {

constexpr std::size_t kChunk = 64 * 1024;          // LONG_CHUNK payload size
constexpr std::size_t kFlushBytes = 4 * 1024 * 1024;   // start a new ROWS frame past this

std::string upper(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string leading_verb(const std::string& sql) {
    std::size_t i = 0;
    while (i < sql.size() && std::isspace(static_cast<unsigned char>(sql[i]))) ++i;
    std::string w;
    while (i < sql.size() && std::isalpha(static_cast<unsigned char>(sql[i])))
        w += static_cast<char>(std::toupper(static_cast<unsigned char>(sql[i++])));
    return w;
}

bool write_verb(const std::string& w) {
    return w == "INSERT" || w == "UPDATE" || w == "DELETE" || w == "MERGE" || w == "REPLACE" ||
           w == "CREATE" || w == "DROP" || w == "ALTER" || w == "TRUNCATE";
}
bool dml_verb(const std::string& w) { return w == "INSERT" || w == "UPDATE" || w == "DELETE"; }
bool transaction_verb(const std::string& w) {
    return w == "BEGIN" || w == "COMMIT" || w == "ROLLBACK" || w == "START" || w == "END" ||
           w == "SAVEPOINT" || w == "RELEASE";
}

// More than one statement in the text (the ODBC driver's rule): a ';' outside quotes
// followed by anything but blanks and ';'.
bool stacked(const std::string& sql) {
    bool in_s = false, in_d = false;
    for (std::size_t i = 0; i < sql.size(); ++i) {
        const char c = sql[i];
        if (c == '\'' && !in_d) { in_s = !in_s; continue; }
        if (c == '"' && !in_s) { in_d = !in_d; continue; }
        if (c == ';' && !in_s && !in_d) return sql.find_first_not_of(" \t\r\n;", i) != std::string::npos;
    }
    return false;
}

// The table a single-table DML statement writes: INSERT INTO t, UPDATE t, DELETE FROM t.
// A name may be quoted with "..." or [...]. Empty when the text does not have that shape;
// the engine then refuses the statement with its own diagnostic.
std::string dml_target(const std::string& sql, const std::string& verb) {
    std::size_t i = 0;
    auto skip_ws = [&] { while (i < sql.size() && std::isspace(static_cast<unsigned char>(sql[i]))) ++i; };
    auto word = [&] {
        skip_ws();
        std::string w;
        while (i < sql.size() && (std::isalnum(static_cast<unsigned char>(sql[i])) || sql[i] == '_')) w += sql[i++];
        return upper(w);
    };
    if (word() != verb) return {};
    if (verb == "INSERT" && word() != "INTO") return {};
    if (verb == "DELETE" && word() != "FROM") return {};
    skip_ws();
    if (i >= sql.size()) return {};
    if (sql[i] == '"' || sql[i] == '[') {
        const char close = sql[i] == '"' ? '"' : ']';
        const auto end = sql.find(close, i + 1);
        if (end == std::string::npos) return {};
        return sql.substr(i + 1, end - i - 1);
    }
    std::string name;
    while (i < sql.size() && (std::isalnum(static_cast<unsigned char>(sql[i])) || sql[i] == '_' || sql[i] == '.')) name += sql[i++];
    return name;
}

// SQL LIKE with % and _, case-insensitive (catalog names). Empty pattern = all.
bool like(const std::string& text, const std::string& pat) {
    if (pat.empty()) return true;
    const std::string t = upper(text), p = upper(pat);
    std::size_t ti = 0, pi = 0, star = std::string::npos, mark = 0;
    while (ti < t.size()) {
        if (pi < p.size() && (p[pi] == '_' || p[pi] == t[ti])) { ++ti; ++pi; }
        else if (pi < p.size() && p[pi] == '%') { star = pi++; mark = ti; }
        else if (star != std::string::npos) { pi = star + 1; ti = ++mark; }
        else return false;
    }
    while (pi < p.size() && p[pi] == '%') ++pi;
    return pi == p.size();
}

const char* session_sqlstate(x64odbc::Code c) {
    switch (c) {
        case x64odbc::Code::invalid_path: return "42S02";
        case x64odbc::Code::unsupported: return "0A000";
        case x64odbc::Code::conversion: return "22018";
        default: return "HY000";
    }
}

// DQ-0051 (owner 2026-12-17, "Check points in the engine"). CANCEL arrives on
// a NEW connection, so a different worker process receives it (7.9). The two
// meet in a folder only the server's own data root holds:
//   <data_root>/tmp/sqld_cancel/<port>/<session>-<hash of the cancel key>.live
// The target worker writes .live while it serves. A CANCEL worker that is
// given the right session and key computes the same name; only if that .live
// exists does it write .cancel beside it. The target's stop flag polls for
// .cancel about every 100 ms while a statement runs. A wrong key names a file
// that does not exist, so nothing happens and nothing is revealed (7.9: the
// CANCEL connection is closed without a reply either way). The key itself is
// never written: the name holds a BLAKE2b hash of it.
namespace {
fs::path cancel_dir(const Config& cfg) {
    return cfg.data_root / "tmp" / "sqld_cancel" / std::to_string(cfg.port);
}
std::string cancel_stem(std::uint32_t session, std::uint64_t key) {
    unsigned char in[8];
    for (int i = 0; i < 8; ++i) in[i] = static_cast<unsigned char>(key >> (8 * i));
    unsigned char out[16];
    crypto_generichash(out, sizeof out, in, sizeof in, nullptr, 0);
    static const char* hex = "0123456789abcdef";
    std::string h;
    for (unsigned char c : out) { h += hex[c >> 4]; h += hex[c & 15]; }
    return std::to_string(session) + "-" + h;
}
struct CancelWatch {
    fs::path live, cancel;
    CancelWatch(const Config& cfg, const WorkerOptions& opt) {
        std::error_code ec;
        const fs::path dir = cancel_dir(cfg);
        fs::create_directories(dir, ec);
        const std::string stem = cancel_stem(opt.session_id, opt.cancel_key);
        live = dir / (stem + ".live");
        cancel = dir / (stem + ".cancel");
        fs::remove(cancel, ec);
        std::ofstream(live) << "pid session marker\n";
        const fs::path c = cancel;
        sqlsel::interrupt::set_poll([c] {
            std::error_code e;
            if (!fs::exists(c, e)) return false;
            fs::remove(c, e);
            return true;
        });
    }
    ~CancelWatch() {
        sqlsel::interrupt::set_poll(nullptr);
        remove();
    }
    void remove() const {
        std::error_code ec;
        fs::remove(live, ec);
        fs::remove(cancel, ec);
    }
    // A cancel sent while no statement runs is dropped (as in PostgreSQL).
    void before_statement() const { std::error_code ec; fs::remove(cancel, ec); }
};
// The time limit's backstop (contract 9m). The engine looks at the clock between rows, so
// one row's work can run past the limit for as long as it likes. This thread ends the
// process when a statement is still running kPast after its limit. Only a login with a
// memory limit has one: it may only read, so no write is ever cut short.
class HardStop {
public:
    static constexpr std::chrono::seconds kPast{3};
    explicit HardStop(std::function<void()> last_words)
        : last_words_(std::move(last_words)), thread_([this] { watch(); }) {}
    ~HardStop() {
        { std::lock_guard<std::mutex> g(m_); quit_ = true; }
        cv_.notify_one();
        thread_.join();
    }
    void arm(int timeout_s) { set(Clock::now() + std::chrono::seconds(timeout_s) + kPast); }
    void disarm() { set(Clock::time_point::max()); }

private:
    using Clock = std::chrono::steady_clock;
    void set(Clock::time_point at) {
        { std::lock_guard<std::mutex> g(m_); at_ = at; }
        cv_.notify_one();
    }
    void watch() {
        std::unique_lock<std::mutex> g(m_);
        while (!quit_) {
            if (at_ == Clock::time_point::max()) { cv_.wait(g); continue; }
            if (Clock::now() < at_) { cv_.wait_until(g, at_); continue; }
            try { last_words_(); } catch (...) {}
            std::_Exit(kExitHardStop);   // no destructors: the other thread is still in the engine
        }
    }
    std::function<void()> last_words_;
    std::mutex m_;
    std::condition_variable cv_;
    Clock::time_point at_ = Clock::time_point::max();
    bool quit_ = false;
    std::thread thread_;   // last: it reads the members above
};
// Arms the stop flag for one statement and disarms it on every return path.
struct StatementArm {
    StatementArm(const CancelWatch* w, HardStop* hard, int timeout_s) : hard_(timeout_s > 0 ? hard : nullptr) {
        if (w) w->before_statement();
        sqlsel::interrupt::arm(static_cast<std::int64_t>(timeout_s) * 1000);
        if (hard_) hard_->arm(timeout_s);
    }
    ~StatementArm() {
        if (hard_) hard_->disarm();
        sqlsel::interrupt::disarm();
    }
    HardStop* hard_;
};
// How deep a statement nests: open brackets, CASEs and a run of NOT or signs, outside
// quotes. The parser calls itself once or more for each, and too many end the process on
// a full stack (measured 2026-12-28 PT: 20,000 ABS( on Linux). A deep statement is
// refused before the parser sees it.
constexpr int kDeepest = 250;
int nesting(const std::string& sql) {
    int open = 0, cases = 0, run = 0, deepest = 0;
    for (std::size_t i = 0; i < sql.size();) {
        const char c = sql[i];
        if (c == '\'' || c == '"') {
            const auto end = sql.find(c, i + 1);
            i = end == std::string::npos ? sql.size() : end + 1;
            run = 0;
            continue;
        }
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            std::string word;
            for (; i < sql.size() && (std::isalnum(static_cast<unsigned char>(sql[i])) || sql[i] == '_'); ++i)
                word += static_cast<char>(std::toupper(static_cast<unsigned char>(sql[i])));
            if (word == "CASE") ++cases;
            else if (word == "END" && cases > 0) --cases;
            run = word == "NOT" ? run + 1 : 0;
        } else {
            ++i;
            if (c == '(') ++open;
            else if (c == ')') { if (open > 0) --open; }
            if (c == '-' || c == '+' || c == '!') ++run;
            else if (!std::isspace(static_cast<unsigned char>(c)) && c != '(') run = 0;
        }
        deepest = std::max(deepest, open + cases + run);
    }
    return deepest;
}
}  // namespace

class Conversation {
public:
    Conversation(Socket s, const Config& cfg, const WorkerOptions& opt) : s_(s), cfg_(cfg), opt_(opt) {}
    int run();

private:
    struct Statement {
        bool open = false;
        std::uint32_t id = 0;
        std::vector<xwp::Column> cols;
        std::vector<values::SourceType> src;
        sqlsel::QueryResult result;
        std::size_t next = 0;
        std::size_t limit = 0;          // rows this statement may deliver in all
        std::uint32_t fetch_size = 0;
        bool notice_sent = false;
    };

    void log(const std::string& event, const std::string& detail = {}) {
        std::string f = "session=" + std::to_string(opt_.session_id) + " peer=" + opt_.peer;
        if (!member_.empty()) f += " member=" + member_;
        if (!db_key_.empty()) f += " db=" + db_key_;
        f += " event=" + event;
        if (!detail.empty()) f += " " + detail;
        log_line(cfg_, f);
    }
    void log_lost() {   // an audit log that cannot be written stops nothing, and is not kept quiet either
        if (const std::string why = dottalk::identity::audit::take_problem(); !why.empty()) log("audit_log_fail", "reason=\"" + why + "\"");
    }
    bool send_error(std::uint32_t stmt, const std::string& state, const std::string& msg, const std::string& detail = {}) {
        xwp::Error e; e.stmt_id = stmt; e.state = state; e.message = msg; e.detail = detail;
        return net::send_message(s_, e);
    }
    // 'T' while this connection has a transaction open (XWP 1.2, manual-commit mode).
    bool ready() {
        xwp::Ready r;
        r.state = session_ && session_->transaction_active() ? 'T' : 'I';
        return net::send_message(s_, r);
    }
    // Handshake-phase failure: ERROR, then close (rule 3 and section 4).
    int refuse(const std::string& state, const std::string& msg, const std::string& detail, int code) {
        send_error(0, state, msg, detail);
        return code;
    }
    int protocol_violation(const std::string& detail) {
        log("protocol", "detail=\"" + detail + "\"");
        send_error(0, "08P01", "protocol violation", detail);
        return kExitProtocol;
    }

    // A SELECT that needed more than member_limits.memory_mb (9l): 53200 in words, and a
    // fresh session, since the old one may hold what a failed step left behind.
    bool out_of_memory(std::uint32_t stmt);
    void open_session();
    int handshake();
    int serve();
    std::string table_text(const std::string& sql, const std::string& verb) const;
    bool on_query(const xwp::Query& q);
    bool on_fetch(const xwp::Fetch& f);
    bool on_meta(const xwp::Meta& m);
    void meta_keys(int kind, const std::vector<std::string>& tables,
                   std::vector<xwp::Column>& cols, std::vector<std::vector<xwp::Cell>>& rows);
    bool on_dml(const xwp::Query& q, const std::string& verb, const std::function<void(const std::string&)>& done_log);
    bool on_txn(const xwp::Txn& t);
    // Diagnostics of a DML statement or a transaction end: warnings as NOTICE, the first
    // error as ERROR. Returns false when the socket failed; `failed` says an ERROR went.
    bool send_diagnostics(std::uint32_t stmt, const sqlsel::StatementResult& r, bool& failed);
    // Sends up to `count` rows of the open statement, then COMPLETE (or ERROR) and READY.
    bool stream(std::uint32_t count);
    bool send_materialized(std::uint32_t stmt, const std::vector<xwp::Column>& cols,
                           const std::vector<std::vector<xwp::Cell>>& rows);
    bool send_long(std::uint32_t stmt, std::uint16_t column, const xwp::Cell& c);
    // XWP 1.3: the keys COMMIT minted for an INSERT's rows (getGeneratedKeys).
    bool send_generated_keys(std::uint32_t stmt, const std::string& table,
                             const std::vector<dottalk::rowkeys::MintedRow>& minted, std::uint64_t affected);

    Socket s_;
    const Config& cfg_;
    const WorkerOptions& opt_;
    std::string member_, db_key_;
    fs::path db_path_;
    bool blank_as_null_ = false;
    std::uint16_t minor_ = 0;   // the negotiated minor version (WELCOME)
    bool want_write_ = false;   // HELLO read_only=0 (XWP 1.2)
    int timeout_s_ = 0;         // this connection's statement time limit
    int memory_mb_ = 0;         // this connection's memory limit; 0 = none (9l)
    bool db_writable_ = false;  // the database's access is read_write in sqld.json
    std::uint32_t fetch_size_ = 500;
    std::unique_ptr<x64odbc::Session> session_;
    const CancelWatch* watch_ = nullptr;   // DQ-0051: this session's cancel marker
    std::unique_ptr<HardStop> hard_stop_;  // 9m: with a memory limit only
    Statement st_;
    std::uint64_t statements_ = 0;
};

int Conversation::run() {
    const int h = handshake();
    if (h != kExitOk) return h;
    if (!session_) return kExitOk;   // a CANCEL connection ends in the handshake
    CancelWatch watch(cfg_, opt_);
    watch_ = &watch;
    if (memory_mb_)
        hard_stop_ = std::make_unique<HardStop>([this, &watch] {
            watch.remove();
            log("hard_stop", "limit_s=" + std::to_string(timeout_s_));
        });
    const int r = serve();
    hard_stop_.reset();
    watch_ = nullptr;
    dottalk::identity::logout();
    log_lost();
    log("disconnect", "statements=" + std::to_string(statements_));
    return r;
}

int Conversation::handshake() {
    std::uint8_t pre[8];
    if (net::read_exact(s_, pre, 8, 30000) != net::ReadStatus::Ok) return kExitProtocol;
    const auto preamble = xwp::decode_preamble(pre, 8);
    if (!preamble) { log("refused", "reason=not_xwp"); return kExitProtocol; }   // 3.1: close, no reply

    net::ReadStatus st;
    std::optional<xwp::Frame> f;
    try { f = net::read_frame(s_, 30000, st); }
    catch (const xwp::ProtocolError& e) { return protocol_violation(e.what()); }
    if (!f) return kExitProtocol;

    if (f->type == xwp::Cancel::type) {
        // 7.9: closes without a reply whatever the key. DQ-0051: a matching session
        // and key leave a .cancel marker its worker's stop flag picks up.
        bool delivered = false;
        try {
            const auto k = xwp::Cancel::decode(f->payload);
            const fs::path base = cancel_dir(cfg_) / cancel_stem(k.session_id, k.cancel_key);
            std::error_code ec;
            if (fs::exists(fs::path(base.string() + ".live"), ec)) {
                std::ofstream(base.string() + ".cancel") << "cancel\n";
                delivered = true;
            }
        } catch (const xwp::ProtocolError&) {}
        log("cancel_request", std::string("delivered=") + (delivered ? "yes" : "no"));
        return kExitOk;
    }
    if (f->type != xwp::Hello::type) return protocol_violation(std::string("expected HELLO, got '") + f->type + "'");
    xwp::Hello hello;
    try { hello = xwp::Hello::decode(f->payload); }
    catch (const xwp::ProtocolError& e) { return protocol_violation(std::string("HELLO: ") + e.what()); }
    if (hello.major != preamble->major) return protocol_violation("HELLO version differs from the preamble");
    if (hello.major != xwp::kMajor)
        return refuse("08P01", "unsupported protocol version", "server speaks 1.0", kExitProtocol);
    if (opt_.at_capacity) {
        log("refused", "reason=capacity");
        return refuse("53300", "too many connections", "", kExitOk);
    }
    const auto db = cfg_.databases.find(hello.database);
    if (db == cfg_.databases.end()) {
        log("refused", "reason=unknown_database");
        return refuse("3D000", "unknown database '" + hello.database + "'", "", kExitOk);
    }
    db_key_ = db->first;
    db_path_ = db->second;
    {
        const auto a = cfg_.db_access.find(db_key_);
        db_writable_ = (a != cfg_.db_access.end() ? a->second : cfg_.access) == "read_write";
    }

    std::vector<std::string> accepted;
    std::string app;
    for (const auto& [k, v] : hello.options) {
        if (k == "blank_as_null") {
            if (v != "0" && v != "1") return refuse("08P01", "protocol violation", "blank_as_null must be 0 or 1", kExitProtocol);
            blank_as_null_ = v == "1"; accepted.push_back(k);
        } else if (k == "read_only") {
            if (v != "0" && v != "1") return refuse("08P01", "protocol violation", "read_only must be 0 or 1", kExitProtocol);
            if (v == "0" && hello.minor < 2)
                return refuse("0A000", "read_only=0 needs XWP 1.2", "writes are XWP 1.2 (J5)", kExitOk);
            want_write_ = v == "0";
            accepted.push_back(k);
        } else if (k == "fetch_size") {
            int n = 0;
            try { n = std::stoi(v); } catch (...) { n = 0; }
            if (n < 1 || n > 5000 || std::to_string(n) != v)
                return refuse("08P01", "protocol violation", "fetch_size must be 1..5000", kExitProtocol);
            fetch_size_ = static_cast<std::uint32_t>(n); accepted.push_back(k);
        } else if (k == "application_name") {
            app = v; accepted.push_back(k);
        }
    }

    xwp::Welcome w;
    w.minor = std::min<std::uint16_t>(hello.minor, xwp::kMinor);
    minor_ = w.minor;
    w.server_version = version_text();   // "alpha 1.a (1.0.0)", sqld_version.hpp
    w.session_id = opt_.session_id;
    w.cancel_key = opt_.cancel_key;
    w.capabilities = 1;
    std::string acc;
    for (std::size_t i = 0; i < accepted.size(); ++i) acc += (i ? "," : "") + accepted[i];
    w.params = {{"database", db_key_}, {"access", db_writable_ ? "read_write" : "read_only"}, {"max_frame", std::to_string(xwp::kMaxFrame)},
                {"max_batch_rows", std::to_string(cfg_.max_batch_rows)}, {"accepted", acc}};
    if (!net::send_message(s_, w)) return kExitError;

    try { f = net::read_frame(s_, 30000, st); }
    catch (const xwp::ProtocolError& e) { return protocol_violation(e.what()); }
    if (!f) return kExitProtocol;
    if (f->type != xwp::Auth::type) return protocol_violation(std::string("expected AUTH, got '") + f->type + "'");
    xwp::Auth auth;
    try { auth = xwp::Auth::decode(f->payload); }
    catch (const xwp::ProtocolError& e) { return protocol_violation(std::string("AUTH: ") + e.what()); }

    using namespace dottalk::identity;
    // 7.2: one answer for every cause; the cause goes to the log only. The token never
    // reaches the log.
    auto fail_auth = [&](const std::string& reason) {
        log_line(cfg_, "session=" + std::to_string(opt_.session_id) + " peer=" + opt_.peer + " db=" + db_key_ +
                           " event=auth_fail member_tried=" + auth.member + " reason=\"" + reason + "\"");
        send_error(0, "28000", "authentication failed");
        return kExitAuthFailed;
    };
    audit::set_address(opt_.peer);
    const CredentialCheck chk = verify_member_credential(auth.member, auth.token, LoginChannel::Socket);
    if (!chk.ok) {
        audit::told("SIGN_IN", "", "sign-in", AdminResult::fail(chk.reason), auth.member);
        log_lost();
        return fail_auth(chk.reason);
    }
    const AdminResult in = login(auth.member, auth.token, LoginChannel::Socket);
    if (!in.ok) return fail_auth(in.message);
    identity_refresh_clock();
    const Decision d = agent_permitted("data.sql.read");
    log_lost();
    if (!d.allowed()) return fail_auth("no data.sql.read: " + d.reason);
    member_ = auth.member;

    timeout_s_ = cfg_.statement_timeout_s;
    if (const auto lim = cfg_.member_limits.find(member_); lim != cfg_.member_limits.end()) {
        if (lim->second.statement_timeout_s) timeout_s_ = lim->second.statement_timeout_s;
        if (lim->second.memory_mb) {
            std::string why;
            if (!memory::limit_process(lim->second.memory_mb, why)) {
                // Never serve without a limit the owner asked for.
                log("limit_fail", "reason=\"" + why + "\"");
                return refuse("08006", "the connection could not be started", "", kExitError);
            }
            memory_mb_ = lim->second.memory_mb;
        }
    }

    try {
        open_session();
    } catch (const std::exception& e) {
        log("open_fail", std::string("reason=\"") + e.what() + "\"");
        return refuse("08006", "database could not be opened", e.what(), kExitError);
    }
    std::string display;
    if (const auto* m = find_member_by_key(identity_store(), member_); m && m->user_id) {
        for (const auto& u : identity_store().users)
            if (u.id == *m->user_id) { display = u.display_name; break; }
    }
    if (display.empty()) display = member_;
    std::string ok_detail = app.empty() ? std::string() : "app=\"" + app + "\"";
    if (want_write_) {
        ok_detail += std::string(ok_detail.empty() ? "" : " ") + "read_only=0";
        if (session_->read_write())
            ok_detail += " lmdb=\"" + session_->lmdb_root().string() + "\"" +
                         (cfg_.db_lmdb.count(db_key_) ? " lmdb_from=config" : " lmdb_from=derived");
    }
    if (timeout_s_ != cfg_.statement_timeout_s)
        ok_detail += std::string(ok_detail.empty() ? "" : " ") + "timeout_s=" + std::to_string(timeout_s_);
    if (memory_mb_) ok_detail += std::string(ok_detail.empty() ? "" : " ") + "memory_mb=" + std::to_string(memory_mb_);
    log("auth_ok", ok_detail);
    xwp::AuthOk ok; ok.member = member_; ok.display = display;
    if (!net::send_message(s_, ok) || !ready()) return kExitError;
    return kExitOk;
}

void Conversation::open_session() {
    // Writable only when both the client and the database ask for it; the
    // data.sql.write grant is checked per statement (contract S, section 5). A
    // connection with a memory limit never writes (9l).
    session_ = std::make_unique<x64odbc::Session>(db_path_, want_write_ && db_writable_ && !memory_mb_);
    // sqld.json "lmdb": where this database's index envs are. Without it the
    // session derives <data root>/lmdb, which for a copy below another data
    // root is that root's envs (measured on Grimwood 2026-12-17).
    if (const auto l = cfg_.db_lmdb.find(db_key_); l != cfg_.db_lmdb.end()) session_->set_lmdb_root(l->second);
}

bool Conversation::out_of_memory(std::uint32_t stmt) {
    st_ = Statement{};
    session_.reset();
    memory::release();
    memory::reset();
    log("statement_stopped", "reason=memory");
    try {
        open_session();
    } catch (const std::exception& e) {
        log("open_fail", std::string("reason=\"") + e.what() + "\"");
        send_error(stmt, "08006", "database could not be opened");
        return false;
    }
    return send_error(stmt, "53200", "This query needs more than the " + std::to_string(memory_mb_) +
                                         " MB of memory this login may use. Add a WHERE or a join condition.") && ready();
}

int Conversation::serve() {
    const auto idle = std::chrono::seconds(cfg_.idle_timeout_s);
    for (;;) {
        // Wait in one-second slices so a listener shutdown is seen while idle.
        auto waited = std::chrono::seconds(0);
        while (!net::wait_readable(s_, 1000)) {
            if (opt_.stopping && opt_.stopping()) {
                send_error(0, "57P01", "server shutting down");
                log("shutdown");
                return kExitOk;
            }
            waited += std::chrono::seconds(1);
            if (waited >= idle) { log("idle_timeout"); return kExitOk; }
        }
        net::ReadStatus st;
        std::optional<xwp::Frame> f;
        try { f = net::read_frame(s_, 1000, st); }
        catch (const xwp::ProtocolError& e) { return protocol_violation(e.what()); }
        if (!f) return kExitOk;   // peer closed (BYE is not required, 7.10)
        if (memory_mb_) memory::reset();   // what the last frame met is not this one's
        std::uint32_t stmt = 0;   // the statement a failed allocation is reported on
        try {
            bool ok = true;
            switch (f->type) {
                case xwp::Query::type: {
                    const auto q = xwp::Query::decode(f->payload);
                    stmt = q.stmt_id;
                    ok = on_query(q);
                    break;
                }
                case xwp::Fetch::type: {
                    const auto fetch = xwp::Fetch::decode(f->payload);
                    stmt = fetch.stmt_id;
                    ok = on_fetch(fetch);
                    break;
                }
                case xwp::Close::type: {
                    const auto c = xwp::Close::decode(f->payload);
                    if (st_.open && st_.id == c.stmt_id) st_ = Statement{};
                    ok = ready();
                    break;
                }
                case xwp::Meta::type: ok = on_meta(xwp::Meta::decode(f->payload)); break;
                case xwp::Txn::type:
                    if (minor_ < 2) return protocol_violation("TXN needs XWP 1.2");
                    ok = on_txn(xwp::Txn::decode(f->payload));
                    break;
                case xwp::Ping::type: {
                    xwp::Pong p; p.nonce = xwp::Ping::decode(f->payload).nonce;
                    ok = net::send_message(s_, p) && ready();
                    break;
                }
                case xwp::Bye::type: (void)xwp::Bye::decode(f->payload); return kExitOk;
                default:
                    return protocol_violation(std::string("frame type '") + f->type + "' not allowed here");
            }
            if (!ok) return kExitError;
        } catch (const xwp::ProtocolError& e) {
            return protocol_violation(std::string("frame '") + f->type + "': " + e.what());
        } catch (const std::bad_alloc&) {
            // Every frame is built whole before it is sent, so the client is between frames.
            if (!memory_mb_) throw;
            if (!out_of_memory(stmt)) return kExitError;
        }
    }
}

// The statement with the accented text it searches for as the tables' bytes
// (sqld_text.hpp). What an INSERT or a SET list stores is on_dml's.
std::string Conversation::table_text(const std::string& sql, const std::string& verb) const {
    if (verb == "INSERT" || std::none_of(sql.begin(), sql.end(), [](char c) { return static_cast<unsigned char>(c) > 0x7F; }))
        return sql;
    const auto page = session_->statement_page(sql).value_or(xbase::codepage::TablePage{});
    return text::for_tables(sql, page, verb == "UPDATE" ? text::where_at(sql) : 0);
}

bool Conversation::on_query(const xwp::Query& q) {
    ++statements_;
    st_ = Statement{};
    // DQ-0051: statement_timeout_s and CANCEL stop this statement at the engine's
    // next check point (57014); the flag is disarmed on every return.
    const StatementArm arm(watch_, hard_stop_.get(), timeout_s_);
    const std::string verb = leading_verb(q.sql);
    const auto t0 = std::chrono::steady_clock::now();
    auto done_log = [&](const std::string& outcome) {
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        std::string d = "class=" + (verb.empty() ? std::string("?") : verb) + " " + outcome + " ms=" + std::to_string(ms);
        if (opt_.log_sql) d += " sql=\"" + q.sql + "\"";
        log("statement", d);
    };
    if (nesting(q.sql) > kDeepest) {
        done_log("sqlstate=54001");
        return send_error(q.stmt_id, "54001", "This statement nests deeper than " + std::to_string(kDeepest) +
                                                  " levels of brackets, CASE or NOT. Write it with fewer.") && ready();
    }
    if (dml_verb(verb) && minor_ >= 2) return on_dml(q, verb, done_log);
    if (write_verb(verb)) {
        const bool ddl = !dml_verb(verb);
        done_log(ddl && minor_ >= 2 ? "sqlstate=0A000" : "sqlstate=25006");
        if (ddl && minor_ >= 2)
            return send_error(q.stmt_id, "0A000", verb + " is not served over XWP; XWP writes are INSERT, UPDATE and DELETE") && ready();
        return send_error(q.stmt_id, "25006", "The session is read-only; XWP 1.0 and 1.1 serve reads only") && ready();
    }
    if (transaction_verb(verb)) {
        done_log("sqlstate=0A000");
        return send_error(q.stmt_id, "0A000", "Transaction control is not accepted as SQL text; use TXN (XWP 1.2)") && ready();
    }
    sqlsel::SelectResult r;
    // Asked before any other outcome, and also after a success: see memory::ran_out.
    const auto no_memory = [&] {
        if (!memory_mb_ || !memory::ran_out()) return false;
        r = {};
        done_log("sqlstate=53200");
        return true;
    };
    try {
        r = session_->execute_select(table_text(q.sql, verb));
    } catch (const x64odbc::Error& e) {
        if (no_memory()) return out_of_memory(q.stmt_id);
        done_log(std::string("sqlstate=") + session_sqlstate(e.code));
        return send_error(q.stmt_id, session_sqlstate(e.code), e.what()) && ready();
    } catch (const std::exception& e) {
        if (no_memory()) return out_of_memory(q.stmt_id);
        done_log("sqlstate=HY000");
        return send_error(q.stmt_id, "HY000", e.what()) && ready();
    }
    if (no_memory()) return out_of_memory(q.stmt_id);
    for (const auto& d : r.diagnostics) {
        if (d.severity != sqlsel::DiagnosticSeverity::Warning) continue;
        xwp::Notice n; n.stmt_id = q.stmt_id; n.state = d.sqlstate(); n.message = d.text;
        if (!net::send_message(s_, n)) return false;
    }
    if (!r.rows.ok) {
        const sqlsel::Diagnostic* err = nullptr;
        for (const auto& d : r.diagnostics) if (d.is_error()) { err = &d; break; }
        const std::string state = err ? err->sqlstate() : "HY000";
        done_log("sqlstate=" + state);
        return send_error(q.stmt_id, state, err ? err->text : "Statement failed without diagnostics") && ready();
    }
    st_.open = true;
    st_.id = q.stmt_id;
    st_.fetch_size = q.fetch_size ? std::min<std::uint32_t>(q.fetch_size, 5000) : fetch_size_;
    st_.result = std::move(r.rows);
    x64odbc::fit_numeric_columns(st_.result);
    st_.limit = st_.result.rows.size();
    if (q.max_rows && q.max_rows < st_.limit) st_.limit = q.max_rows;
    const auto& tables = session_->last_select_base_tables();
    xwp::RowDesc desc; desc.stmt_id = q.stmt_id;
    for (std::size_t i = 0; i < st_.result.columns.size(); ++i) {
        const auto& c = st_.result.columns[i];
        values::SourceType t{c.ftype, c.flen, c.fdec};
        // DQ-0243: a plain column is read as its own table says, an expression
        // as the statement's first table does.
        const auto* origin = dottalk::column_source(c.source);
        const std::string& text_table = origin ? origin->path : session_->last_select_text_table();
        if (!text_table.empty()) t.page = xbase::codepage::table_page(text_table);
        t.computed = origin == nullptr;
        xwp::Column col = values::describe(t);
        col.name = x64odbc::result_label(c.name);
        col.table = i < tables.size() ? tables[i] : std::string();
        st_.src.push_back(t);
        st_.cols.push_back(col);
    }
    desc.columns = st_.cols;
    done_log("rows=" + std::to_string(st_.limit));
    if (!net::send_message(s_, desc)) return false;
    return stream(st_.fetch_size);
}

bool Conversation::send_diagnostics(std::uint32_t stmt, const sqlsel::StatementResult& r, bool& failed) {
    failed = false;
    for (const auto& d : r.diagnostics) {
        if (d.severity != sqlsel::DiagnosticSeverity::Warning) continue;
        xwp::Notice n; n.stmt_id = stmt; n.state = d.sqlstate(); n.message = d.text;
        if (!net::send_message(s_, n)) return false;
    }
    for (const auto& d : r.diagnostics)
        if (d.is_error()) { failed = true; return send_error(stmt, d.sqlstate(), d.text); }
    if (r.has_error()) { failed = true; return send_error(stmt, "HY000", "Statement failed without diagnostics"); }
    return true;
}

// XWP 1.2 (J5): INSERT, UPDATE, DELETE. Gates in order (contract S, section 8): the
// connection asked for writes, the database is served read_write, the member holds
// data.sql.write now (checked per statement, so an expired grant stops the next write),
// one statement, and the target table declares a primary key (7.7a: a keyless table is
// read-only over XWP). Then the ODBC driver's own write path (Session::execute_dml).
bool Conversation::on_dml(const xwp::Query& q, const std::string& verb,
                          const std::function<void(const std::string&)>& done_log) {
    auto refuse_stmt = [&](const std::string& state, const std::string& msg) {
        done_log("sqlstate=" + state);
        return send_error(q.stmt_id, state, msg) && ready();
    };
    if (!want_write_)
        return refuse_stmt("25006", "The connection is read-only; connect with read_only=0 to write");
    if (!db_writable_)
        return refuse_stmt("25006", "Database '" + db_key_ + "' is served read-only (sqld.json access)");
    if (memory_mb_)
        return refuse_stmt("25006", "This login has a memory limit (sqld.json member_limits) and may only read");
    {
        using namespace dottalk::identity;
        identity_refresh_clock();
        const Decision d = agent_permitted("data.sql.write");
        log_lost();
        if (!d.allowed()) {
            log("write_denied", "reason=\"" + d.reason + "\"");
            return refuse_stmt("42501", "Member " + member_ + " does not hold data.sql.write");
        }
    }
    if (stacked(q.sql)) return refuse_stmt("0A000", "One statement per QUERY");
    const std::string table = dml_target(q.sql, verb);
    if (table.empty())
        return refuse_stmt("42000", "Could not find the table this " + verb + " writes (" + verb +
                                        (verb == "INSERT" ? " INTO" : verb == "DELETE" ? " FROM" : "") + " <table>)");
    bool keyed = false;
    try {
        for (const auto& f : session_->describe_table(table)) if (f.primary) { keyed = true; break; }
    } catch (const x64odbc::Error& e) {
        return refuse_stmt(session_sqlstate(e.code), e.what());
    }
    if (!keyed)
        return refuse_stmt("55000", "Table " + table + " has no declared primary key; it is read-only over XWP");
    // XWP 1.3 (owner choice 2026-12-17 PT): an INSERT that commits answers with the
    // keys COMMIT minted, as a result set (JDBC getGeneratedKeys). Inside a
    // transaction the rows are only staged and have no key until COMMIT.
    const bool want_keys = verb == "INSERT" && minor_ >= 3;
    struct Disarm { bool on; ~Disarm() { if (on) (void)dottalk::rowkeys::minted_rows_take(); } } disarm{want_keys};
    if (want_keys) dottalk::rowkeys::minted_rows_arm();
    sqlsel::StatementResult r;
    try {
        // Accented text to store: the engine turns it into the column's bytes. The nonce
        // keeps a client from naming a token in its own SQL.
        unsigned char nonce[12];
        randombytes_buf(nonce, sizeof nonce);
        char hex[sizeof nonce * 2 + 1];
        const std::string prefix = std::string("\x1F" "x64wtext:") + sodium_bin2hex(hex, sizeof hex, nonce, sizeof nonce) + ":";
        std::vector<std::string> stored;
        std::string sql = table_text(q.sql, verb);
        if (verb != "DELETE") sql = text::for_storing(sql, verb, [&](std::size_t i) { return sqlsel::wide_text_token(prefix, i); }, stored);
        std::vector<sqlsel::WideTextValue> wide;
        for (auto& s : stored) wide.push_back({std::move(s), {}, false});
        const sqlsel::WideTextScope scope(stored.empty() ? std::string() : prefix, std::move(wide));
        r = session_->execute_dml(sql);
    } catch (const x64odbc::Error& e) {
        return refuse_stmt(session_sqlstate(e.code), e.what());
    } catch (const std::exception& e) {
        return refuse_stmt("HY000", e.what());
    }
    std::vector<dottalk::rowkeys::MintedRow> minted;
    if (want_keys) { minted = dottalk::rowkeys::minted_rows_take(); disarm.on = false; }
    bool failed = false;
    if (!send_diagnostics(q.stmt_id, r, failed)) return false;
    if (failed) { done_log("sqlstate=error"); return ready(); }
    if (want_keys && r.affected > 0) {
        if (session_->transaction_active()) {
            xwp::Notice n; n.stmt_id = q.stmt_id; n.state = "01000";
            n.message = "The new row's key is minted at COMMIT; it is not known inside the transaction";
            if (!net::send_message(s_, n)) return false;
        } else if (!send_generated_keys(q.stmt_id, table, minted, r.affected)) {
            return false;
        }
    }
    done_log("affected=" + std::to_string(r.affected) +
             (want_keys ? " keys=" + std::to_string(minted.size()) : std::string()));
    xwp::Complete c;
    c.stmt_id = q.stmt_id; c.rows_sent = r.affected; c.more = 0; c.command_tag = verb;
    return net::send_message(s_, c) && ready();
}

// XWP 1.3 section 7.12: ROW_DESC (the table's declared primary key fields, in field
// order) and ROWS, one row per inserted row in commit order. COMPLETE follows in
// on_dml. A key COMMIT did not mint (the statement gave it, which the engine refuses
// today) goes as NULL.
bool Conversation::send_generated_keys(std::uint32_t stmt, const std::string& table,
                                       const std::vector<dottalk::rowkeys::MintedRow>& minted,
                                       std::uint64_t affected) {
    std::vector<x64odbc::FieldInfo> keys;
    try {
        for (const auto& f : session_->describe_table(table)) if (f.primary) keys.push_back(f);
    } catch (...) { keys.clear(); }
    if (keys.empty()) return true;
    xbase::codepage::TablePage text_page;
    try { text_page = session_->text_page(table); } catch (...) {}
    std::vector<xwp::Column> cols;
    std::vector<values::SourceType> src;
    for (const auto& k : keys) {
        values::SourceType t{k.type, static_cast<int>(k.length), static_cast<int>(k.decimals)};
        t.page = text_page;
        xwp::Column c = values::describe(t);
        c.name = k.name; c.table = table;
        cols.push_back(c); src.push_back(t);
    }
    const auto same = [](const std::string& a, const std::string& b) {
        if (a.size() != b.size()) return false;
        for (std::size_t i = 0; i < a.size(); ++i)
            if (std::toupper(static_cast<unsigned char>(a[i])) != std::toupper(static_cast<unsigned char>(b[i]))) return false;
        return true;
    };
    std::vector<std::vector<xwp::Cell>> rows;
    for (const auto& m : minted) {
        if (!same(m.table, table)) continue;   // a trigger's row in another table
        std::vector<xwp::Cell> row;
        for (std::size_t i = 0; i < keys.size(); ++i) {
            xwp::Cell cell = xwp::Cell::null();
            for (const auto& [name, value] : m.keys) {
                if (!same(name, keys[i].name)) continue;
                if (values::convert(src[i], cols[i], true, value, false, cell) != values::CellOutcome::Value)
                    cell = xwp::Cell::null();
                break;
            }
            row.push_back(std::move(cell));
        }
        rows.push_back(std::move(row));
    }
    if (rows.size() != affected)
        log("generated_keys", "rows=" + std::to_string(rows.size()) + " affected=" + std::to_string(affected));
    xwp::RowDesc d; d.stmt_id = stmt; d.columns = cols;
    if (!net::send_message(s_, d)) return false;
    std::vector<std::int32_t> types;
    for (const auto& c : cols) types.push_back(c.jdbc_type);
    for (std::size_t at = 0; at < rows.size();) {
        xwp::Rows rs; rs.stmt_id = stmt;
        const std::size_t n = std::min<std::size_t>(rows.size() - at, static_cast<std::size_t>(cfg_.max_batch_rows));
        rs.rows.assign(rows.begin() + static_cast<std::ptrdiff_t>(at), rows.begin() + static_cast<std::ptrdiff_t>(at + n));
        if (!net::write_bytes(s_, xwp::encode_frame(xwp::Rows::type, rs.encode(types)))) return false;
        at += n;
    }
    return true;
}

bool Conversation::on_txn(const xwp::Txn& t) {
    using Op = xwp::Txn::Op;
    const char* name = t.op == Op::AutocommitOn ? "autocommit_on" : t.op == Op::AutocommitOff ? "autocommit_off"
                     : t.op == Op::Commit ? "commit" : "rollback";
    sqlsel::StatementResult r;
    try {
        switch (t.op) {
            case Op::AutocommitOff: session_->set_manual_commit(true); break;
            case Op::AutocommitOn:
                // JDBC setAutoCommit(true) commits an open transaction first.
                if (session_->transaction_active()) r = session_->end_transaction(true);
                if (!r.has_error()) session_->set_manual_commit(false);
                break;
            case Op::Commit: r = session_->end_transaction(true); break;
            default: r = session_->end_transaction(false); break;
        }
    } catch (const x64odbc::Error& e) {
        log("txn", std::string("op=") + name + " sqlstate=" + session_sqlstate(e.code));
        return send_error(0, session_sqlstate(e.code), e.what()) && ready();
    }
    bool failed = false;
    if (!send_diagnostics(0, r, failed)) return false;
    log("txn", std::string("op=") + name + (failed ? " outcome=error" : " outcome=ok"));
    return ready();
}

bool Conversation::on_fetch(const xwp::Fetch& f) {
    if (!st_.open || st_.id != f.stmt_id)
        return send_error(f.stmt_id, "24000", "no open statement with this id") && ready();
    return stream(f.count ? std::min<std::uint32_t>(f.count, 5000) : st_.fetch_size);
}

bool Conversation::send_long(std::uint32_t stmt, std::uint16_t column, const xwp::Cell& c) {
    const bool binary = !c.bin.empty();
    const std::size_t total = binary ? c.bin.size() : c.text.size();
    const auto* data = binary ? c.bin.data() : reinterpret_cast<const std::uint8_t*>(c.text.data());
    std::size_t off = 0;
    do {
        const std::size_t n = std::min(kChunk, total - off);
        xwp::LongChunk ch;
        ch.stmt_id = stmt; ch.column = column; ch.total_length = total;
        ch.last = off + n == total ? 1 : 0;
        ch.data.assign(data + off, data + off + n);
        if (!net::send_message(s_, ch)) return false;
        off += n;
    } while (off < total);
    return true;
}

bool Conversation::stream(std::uint32_t count) {
    const std::uint32_t batch = std::min<std::uint32_t>(count, static_cast<std::uint32_t>(cfg_.max_batch_rows));
    const auto types = [&] {
        std::vector<std::int32_t> t;
        for (const auto& c : st_.cols) t.push_back(c.jdbc_type);
        return t;
    }();
    xwp::Rows pending; pending.stmt_id = st_.id;
    std::size_t pending_bytes = 0;
    auto flush = [&]() -> bool {
        if (pending.rows.empty()) return true;
        const bool ok = net::write_bytes(s_, xwp::encode_frame(xwp::Rows::type, pending.encode(types)));
        pending.rows.clear(); pending_bytes = 0;
        return ok;
    };
    std::uint32_t sent = 0;
    while (sent < batch && st_.next < st_.limit) {
        if (memory_mb_ && memory::ran_out()) return out_of_memory(st_.id);
        if (sqlsel::interrupt::should_stop()) {   // DQ-0051: armed only inside on_query
            if (!flush()) return false;
            const auto why = sqlsel::interrupt::stopped();
            const std::uint32_t id = st_.id;
            st_ = Statement{};
            log("statement_stopped", std::string("reason=") + (why == sqlsel::interrupt::Reason::Timeout ? "timeout" : "cancel"));
            return send_error(id, "57014", sqlsel::interrupt::message(why)) && ready();
        }
        const auto& row = st_.result.rows[st_.next];
        std::vector<xwp::Cell> cells(st_.cols.size());
        std::vector<std::uint16_t> longs;
        for (std::size_t i = 0; i < st_.cols.size(); ++i) {
            const bool present = row.cell_kind(i) == dottalk::TupleCellKind::Present;
            const std::string& native = i < row.values.size() ? row.values[i] : std::string();
            const auto out = values::convert(st_.src[i], st_.cols[i], present, native, blank_as_null_, cells[i]);
            using values::CellOutcome;
            if (out == CellOutcome::BlankDate || out == CellOutcome::BlankLogical || out == CellOutcome::Bad) {
                // 10.3: rows before this one are delivered; the statement ends here.
                if (!flush()) return false;
                const bool date = st_.cols[i].jdbc_type == xwp::jdbc::DATE ||
                                  st_.cols[i].jdbc_type == xwp::jdbc::TIMESTAMP_WITH_TIMEZONE;
                const std::string state = date ? "22007" : "22018";
                const std::string msg = out == CellOutcome::Bad
                    ? "Stored value of column " + st_.cols[i].name + " is not a valid " + st_.cols[i].type_name
                    : "Blank date/logical is not NULL; explicit blank policy required";
                const std::uint32_t id = st_.id;
                st_ = Statement{};
                return send_error(id, state, msg) && ready();
            }
            if (out == CellOutcome::BlankAsNull && !st_.notice_sent) {
                st_.notice_sent = true;
                if (!flush()) return false;
                xwp::Notice n; n.stmt_id = st_.id; n.state = "01000";
                n.message = "Blank date/logical returned as NULL by connection policy";
                if (!net::send_message(s_, n)) return false;
            }
            if (cells[i].tag == xwp::kTagLong) longs.push_back(static_cast<std::uint16_t>(i));
            else pending_bytes += cells[i].text.size() + cells[i].bin.size() + 9;
        }
        ++st_.next; ++sent;
        if (longs.empty()) {
            pending.rows.push_back(std::move(cells));
            if (pending_bytes > kFlushBytes || pending.rows.size() == 65535) { if (!flush()) return false; }
            continue;
        }
        // 7.6: a ROWS frame with a tag-2 cell ends with that row; its chunks follow.
        std::vector<xwp::Cell> long_cells;
        for (auto i : longs) long_cells.push_back(cells[i]);
        for (auto i : longs) { cells[i].text.clear(); cells[i].bin.clear(); }
        pending.rows.push_back(std::move(cells));
        if (!flush()) return false;
        for (std::size_t k = 0; k < longs.size(); ++k)
            if (!send_long(st_.id, longs[k], long_cells[k])) return false;
    }
    if (!flush()) return false;
    xwp::Complete c;
    c.stmt_id = st_.id;
    c.rows_sent = st_.next;
    c.more = st_.next < st_.limit ? 1 : 0;
    c.command_tag = "SELECT";
    if (!c.more) st_ = Statement{};
    return net::send_message(s_, c) && ready();
}

bool Conversation::send_materialized(std::uint32_t stmt, const std::vector<xwp::Column>& cols,
                                     const std::vector<std::vector<xwp::Cell>>& rows) {
    xwp::RowDesc d; d.stmt_id = stmt; d.columns = cols;
    if (!net::send_message(s_, d)) return false;
    std::vector<std::int32_t> types;
    for (const auto& c : cols) types.push_back(c.jdbc_type);
    for (std::size_t at = 0; at < rows.size();) {
        xwp::Rows r; r.stmt_id = stmt;
        const std::size_t n = std::min<std::size_t>(rows.size() - at, static_cast<std::size_t>(cfg_.max_batch_rows));
        r.rows.assign(rows.begin() + static_cast<std::ptrdiff_t>(at), rows.begin() + static_cast<std::ptrdiff_t>(at + n));
        if (!net::write_bytes(s_, xwp::encode_frame(xwp::Rows::type, r.encode(types)))) return false;
        at += n;
    }
    xwp::Complete c; c.stmt_id = stmt; c.rows_sent = rows.size(); c.more = 0; c.command_tag = "SELECT";
    return net::send_message(s_, c) && ready();
}

// XWP 1.4 META kinds 4 (indexes, JDBC getIndexInfo) and 7 (imported keys,
// JDBC getImportedKeys), metadata viewer M5a (DQ-0095). Both answer from the
// readers DESCRIBE DATABASE uses (cli::tableidx::table_index,
// cli::ddlrel::read_table_relations), so a client over the server and
// DESCRIBE DATABASE over the folder see the same indexes and relations.
// The JDBC columns come first, in JDBC's order; X64_* columns follow.
// Paths are said relative to the database folder, never absolute (a client
// is not told where the server keeps its files).
void Conversation::meta_keys(int kind, const std::vector<std::string>& tables,
                             std::vector<xwp::Column>& cols, std::vector<std::vector<xwp::Cell>>& rows) {
    namespace J = xwp::jdbc;
    auto col = [](const char* name, std::int32_t t, const char* tn) {
        xwp::Column c; c.name = name; c.x64_type = '?'; c.jdbc_type = t; c.type_name = tn; return c; };
    auto s = [](const std::string& v) { return xwp::Cell::of_text(v); };
    auto opt = [](const std::string& v) { return v.empty() ? xwp::Cell::null() : xwp::Cell::of_text(v); };
    auto i = [](std::int64_t v) { return xwp::Cell::of_int(v); };
    const auto null = xwp::Cell::null();
    auto rel_path = [&](const fs::path& p) {
        std::error_code ec;
        const fs::path rel = fs::weakly_canonical(p, ec).lexically_relative(fs::weakly_canonical(db_path_, ec));
        if (!rel.empty() && rel.generic_string().rfind("..", 0) != 0) return rel.generic_string();
        return p.filename().string();
    };
    // The DBF behind each listed name, by the folder walk WORKSPACE OPEN uses.
    std::map<std::string, fs::path> dbf_of;
    for (const auto& p : cli::tableidx::list_dbfs(db_path_)) dbf_of[upper(p.stem().string())] = p;
    const std::vector<fs::path> extra = {db_path_.parent_path() / "indexes", db_path_ / "indexes"};

    if (kind == 4) {
        cols = {col("TABLE_CAT", J::VARCHAR, "VARCHAR"), col("TABLE_SCHEM", J::VARCHAR, "VARCHAR"),
                col("TABLE_NAME", J::VARCHAR, "VARCHAR"), col("NON_UNIQUE", J::BOOLEAN, "BOOLEAN"),
                col("INDEX_QUALIFIER", J::VARCHAR, "VARCHAR"), col("INDEX_NAME", J::VARCHAR, "VARCHAR"),
                col("TYPE", J::INTEGER, "INTEGER"), col("ORDINAL_POSITION", J::INTEGER, "INTEGER"),
                col("COLUMN_NAME", J::VARCHAR, "VARCHAR"), col("ASC_OR_DESC", J::VARCHAR, "VARCHAR"),
                col("CARDINALITY", J::BIGINT, "BIGINT"), col("PAGES", J::BIGINT, "BIGINT"),
                col("FILTER_CONDITION", J::VARCHAR, "VARCHAR"),
                col("X64_CONTAINER", J::VARCHAR, "VARCHAR"), col("X64_FORMAT", J::VARCHAR, "VARCHAR"),
                col("X64_KEY_LEN", J::INTEGER, "INTEGER"), col("X64_ERROR", J::VARCHAR, "VARCHAR")};
        for (const auto& t : tables) {
            const auto d = dbf_of.find(upper(t));
            if (d == dbf_of.end()) continue;
            xbase::DbArea a;
            try { a.open(d->second.string(), xbase::DbArea::OpenMode::ReadOnly); }
            catch (...) { throw x64odbc::Error(x64odbc::Code::io, "Native table open failed"); }
            const auto ix = cli::tableidx::table_index(a, d->second, extra);
            try { a.close(); } catch (...) {}
            if (!ix) continue;
            // JDBC order: NON_UNIQUE, TYPE, INDEX_NAME, ORDINAL_POSITION.
            auto tags = ix->tags;
            std::stable_sort(tags.begin(), tags.end(), [](const auto& x, const auto& y) {
                if (x.unique != y.unique) return x.unique;   // unique (NON_UNIQUE false) first
                return x.name < y.name;
            });
            // An INX holds one key and has no tag directory; a tag directory that
            // could not be read still says so on one row.
            if (tags.empty() && !ix->error.empty())
                rows.push_back({s(db_key_), null, s(t), null, null, null, i(3), null, null, null, null, null, null,
                                s(rel_path(ix->container)), s(ix->format), null, s(ix->error)});
            for (const auto& g : tags)
                rows.push_back({s(db_key_), null, s(t), i(g.unique ? 0 : 1), null, s(g.name), i(3), i(1),
                                opt(g.field), null, null, null, null,
                                s(rel_path(ix->container)), s(ix->format),
                                g.key_len ? i(g.key_len) : null, opt(ix->error)});
        }
        return;
    }

    // kind 7
    cols = {col("PKTABLE_CAT", J::VARCHAR, "VARCHAR"), col("PKTABLE_SCHEM", J::VARCHAR, "VARCHAR"),
            col("PKTABLE_NAME", J::VARCHAR, "VARCHAR"), col("PKCOLUMN_NAME", J::VARCHAR, "VARCHAR"),
            col("FKTABLE_CAT", J::VARCHAR, "VARCHAR"), col("FKTABLE_SCHEM", J::VARCHAR, "VARCHAR"),
            col("FKTABLE_NAME", J::VARCHAR, "VARCHAR"), col("FKCOLUMN_NAME", J::VARCHAR, "VARCHAR"),
            col("KEY_SEQ", J::INTEGER, "INTEGER"), col("UPDATE_RULE", J::INTEGER, "INTEGER"),
            col("DELETE_RULE", J::INTEGER, "INTEGER"), col("FK_NAME", J::VARCHAR, "VARCHAR"),
            col("PK_NAME", J::VARCHAR, "VARCHAR"), col("DEFERRABILITY", J::INTEGER, "INTEGER"),
            col("X64_PKTABLE_DECLARED", J::VARCHAR, "VARCHAR"), col("X64_FKTABLE_DECLARED", J::VARCHAR, "VARCHAR"),
            col("X64_CARDINALITY", J::VARCHAR, "VARCHAR"), col("X64_ENFORCE", J::VARCHAR, "VARCHAR"),
            col("X64_SIDECAR", J::VARCHAR, "VARCHAR")};
    // java.sql.DatabaseMetaData importedKey* values; anything unnamed is NO ACTION.
    auto rule = [](const std::string& r) -> std::int64_t {
        const std::string u = upper(r);
        if (u == "CASCADE") return 0;
        if (u == "RESTRICT") return 1;
        if (u == "SET NULL" || u == "SET_NULL" || u == "SETNULL") return 2;
        if (u == "SET DEFAULT" || u == "SET_DEFAULT" || u == "SETDEFAULT") return 4;
        return 3;
    };
    const auto all = session_->list_tables();
    std::map<std::string, bool> has_pk;
    auto pk_name = [&](const std::string& parent) -> xwp::Cell {
        if (parent.empty()) return xwp::Cell::null();
        auto it = has_pk.find(parent);
        if (it == has_pk.end()) {
            bool any = false;
            for (const auto& f : session_->describe_table(parent)) if (f.primary) { any = true; break; }
            it = has_pk.emplace(parent, any).first;
        }
        return it->second ? xwp::Cell::of_text("PK_" + upper(parent)) : xwp::Cell::null();
    };
    struct Out { std::string pk_table, fk_name; std::int64_t seq; std::vector<xwp::Cell> row; };
    std::vector<Out> out;
    for (const auto& t : tables) {
        const auto d = dbf_of.find(upper(t));
        if (d == dbf_of.end()) continue;
        const auto rels = cli::ddlrel::read_table_relations(db_path_, d->second.parent_path(), d->second.stem().string());
        if (!rels.error.empty()) throw x64odbc::Error(x64odbc::Code::io, rels.error);
        for (const auto& r : rels.items) {
            const std::string parent = cli::ddlrel::resolve_table_name(r.parent, all);
            std::string child = cli::ddlrel::resolve_table_name(r.child, all);
            if (child.empty()) child = t;   // a sidecar declares its own table's relations
            if (upper(child) != upper(t)) continue;
            std::int64_t seq = 0;
            for (const auto& p : r.on) {
                ++seq;
                out.push_back({parent.empty() ? r.parent : parent, r.name, seq,
                               {s(db_key_), null, s(parent.empty() ? r.parent : parent), s(p.parent),
                                s(db_key_), null, s(t), s(p.child), i(seq), i(rule(r.on_update)), i(rule(r.on_delete)),
                                opt(r.name), pk_name(parent), i(7),
                                s(r.parent), s(r.child), opt(r.cardinality), opt(r.enforce),
                                s(rel_path(rels.sidecar))}});
            }
        }
    }
    // JDBC order: PKTABLE_CAT, PKTABLE_SCHEM, PKTABLE_NAME, KEY_SEQ; one
    // relation's columns stay together (FK_NAME breaks the tie).
    std::stable_sort(out.begin(), out.end(), [](const Out& x, const Out& y) {
        if (x.pk_table != y.pk_table) return x.pk_table < y.pk_table;
        if (x.fk_name != y.fk_name) return x.fk_name < y.fk_name;
        return x.seq < y.seq;
    });
    for (auto& o : out) rows.push_back(std::move(o.row));
}

bool Conversation::on_meta(const xwp::Meta& m) {
    namespace J = xwp::jdbc;
    st_ = Statement{};
    auto text = [](const char* name) { xwp::Column c; c.name = name; c.x64_type = '?'; c.jdbc_type = J::VARCHAR; c.type_name = "VARCHAR"; return c; };
    auto integer = [](const char* name) { xwp::Column c; c.name = name; c.x64_type = '?'; c.jdbc_type = J::INTEGER; c.type_name = "INTEGER"; return c; };
    auto s = [](const std::string& v) { return xwp::Cell::of_text(v); };
    auto i = [](std::int64_t v) { return xwp::Cell::of_int(v); };
    const auto null = xwp::Cell::null();
    const int kind = static_cast<int>(m.kind);
    std::vector<std::string> tables;
    try {
        for (const auto& t : session_->list_tables()) if (like(t, m.table_pattern)) tables.push_back(t);
    } catch (const x64odbc::Error& e) {
        return send_error(m.stmt_id, session_sqlstate(e.code), e.what()) && ready();
    }
    std::vector<xwp::Column> cols;
    std::vector<std::vector<xwp::Cell>> rows;
    try {
        if (kind == 1) {   // getTables
            for (const char* n : {"TABLE_CAT", "TABLE_SCHEM", "TABLE_NAME", "TABLE_TYPE", "REMARKS", "TYPE_CAT",
                                  "TYPE_SCHEM", "TYPE_NAME", "SELF_REFERENCING_COL_NAME", "REF_GENERATION"})
                cols.push_back(text(n));
            for (const auto& t : tables)
                rows.push_back({s(db_key_), null, s(t), s("TABLE"), null, null, null, null, null, null});
        } else if (kind == 2) {   // getColumns
            const std::pair<const char*, bool> spec[] = {
                {"TABLE_CAT", false}, {"TABLE_SCHEM", false}, {"TABLE_NAME", false}, {"COLUMN_NAME", false},
                {"DATA_TYPE", true}, {"TYPE_NAME", false}, {"COLUMN_SIZE", true}, {"BUFFER_LENGTH", true},
                {"DECIMAL_DIGITS", true}, {"NUM_PREC_RADIX", true}, {"NULLABLE", true}, {"REMARKS", false},
                {"COLUMN_DEF", false}, {"SQL_DATA_TYPE", true}, {"SQL_DATETIME_SUB", true},
                {"CHAR_OCTET_LENGTH", true}, {"ORDINAL_POSITION", true}, {"IS_NULLABLE", false},
                {"SCOPE_CATALOG", false}, {"SCOPE_SCHEMA", false}, {"SCOPE_TABLE", false},
                {"SOURCE_DATA_TYPE", true}, {"IS_AUTOINCREMENT", false}, {"IS_GENERATEDCOLUMN", false}};
            for (const auto& [n, num] : spec) cols.push_back(num ? integer(n) : text(n));
            for (const auto& t : tables) {
                const auto fields = session_->describe_table(t);
                for (std::size_t k = 0; k < fields.size(); ++k) {
                    const auto& f = fields[k];
                    if (!like(f.name, m.column_pattern)) continue;
                    const auto c = values::describe({f.type, static_cast<int>(f.length), f.decimals});
                    const bool numeric = c.jdbc_type == J::BIGINT || c.jdbc_type == J::DECIMAL || c.jdbc_type == J::INTEGER || c.jdbc_type == J::DOUBLE;
                    const std::int64_t size = c.length ? c.length
                        : c.jdbc_type == J::INTEGER ? 10 : c.jdbc_type == J::DOUBLE ? 15 : c.jdbc_type == J::DATE ? 10
                        : c.jdbc_type == J::TIMESTAMP_WITH_TIMEZONE ? 23
                        : c.jdbc_type == J::BOOLEAN ? 1 : 2147483647;
                    rows.push_back({s(db_key_), null, s(t), s(f.name), i(c.jdbc_type), s(c.type_name), i(size), null,
                                    numeric || c.jdbc_type == J::TIMESTAMP_WITH_TIMEZONE ? i(c.scale) : null, numeric ? i(10) : null, i(1),
                                    f.help.empty() ? null : s(f.help),
                                    f.column_def.empty() ? null : s(f.column_def), i(c.jdbc_type), null,
                                    c.jdbc_type == J::CHAR ? i(c.length) : null, i(static_cast<std::int64_t>(k + 1)), s("YES"),
                                    null, null, null, null, s(f.autoinc ? "YES" : "NO"), s("NO")});
                }
            }
        } else if (kind == 3) {   // getPrimaryKeys (7.7a)
            for (const char* n : {"TABLE_CAT", "TABLE_SCHEM", "TABLE_NAME", "COLUMN_NAME"}) cols.push_back(text(n));
            cols.push_back(integer("KEY_SEQ"));
            cols.push_back(text("PK_NAME"));
            for (const auto& t : tables)
                for (const auto& f : session_->describe_table(t))
                    if (f.primary) rows.push_back({s(db_key_), null, s(t), s(f.name), i(1), s("PK_" + upper(t))});
        } else if (kind == 6 && minor_ >= 1) {   // display hints (XWP 1.1, AIF-201 DESCRIBE)
            const std::pair<const char*, bool> spec[] = {
                {"TABLE_CAT", false}, {"TABLE_SCHEM", false}, {"TABLE_NAME", false}, {"COLUMN_NAME", false},
                {"ORDINAL_POSITION", true}, {"X64_TYPE", false}, {"FIELD_LENGTH", true}, {"FIELD_DECIMALS", true}, {"CAPTION", false}, {"CAPTION_SOURCE", false}, {"CAPTION_MSGID", false},
                {"FORMAT", false}, {"FORMAT_SOURCE", false}, {"DISPLAY_WIDTH", true}, {"DISPLAY_WIDTH_SOURCE", false},
                {"ALIGN", false}, {"ALIGN_SOURCE", false}, {"HIDDEN", false}, {"HIDDEN_SOURCE", false},
                {"HELP", false}, {"HELP_SOURCE", false}, {"DOMAIN", false}};
            for (const auto& [n, num] : spec) cols.push_back(num ? integer(n) : text(n));
            const bool rules = minor_ >= 5;   // 1.5: what a new row must be given
            if (rules) { cols.push_back(text("REQUIRED")); cols.push_back(text("DEFAULT_VALUE")); }
            auto opt = [&](const std::string& v) { return v.empty() ? null : s(v); };
            for (const auto& t : tables)
                for (const auto& d : session_->describe_display(t)) {
                    if (!like(d.name, m.column_pattern)) continue;
                    rows.push_back({s(db_key_), null, s(t), s(d.name), i(d.ordinal), s(std::string(1, d.type)),
                                    i(d.length), i(d.decimals), s(d.caption), s(d.caption_prov),
                                    opt(d.caption_msgid), opt(d.format), s(d.format_prov), i(d.display_width),
                                    s(d.display_width_prov), s(d.align), s(d.align_prov), s(d.hidden ? "YES" : "NO"),
                                    s(d.hidden_prov), opt(d.help), s(d.help_prov), opt(d.domain)});
                    if (rules) {
                        rows.back().push_back(s(d.required ? "YES" : "NO"));
                        rows.back().push_back(opt(d.default_value));
                    }
                }
        } else if ((kind == 4 || kind == 7) && minor_ >= 4) {   // XWP 1.4: indexes, imported keys (M5a, DQ-0095)
            meta_keys(kind, tables, cols, rows);
        } else if (kind == 8 && minor_ >= 5) {   // XWP 1.5: the declared UNIQUE keys, in getPrimaryKeys' shape
            for (const char* n : {"TABLE_CAT", "TABLE_SCHEM", "TABLE_NAME", "COLUMN_NAME"}) cols.push_back(text(n));
            cols.push_back(integer("KEY_SEQ"));
            cols.push_back(text("KEY_NAME"));
            for (const auto& t : tables)
                for (const auto& key : session_->unique_keys(t)) {
                    if (key.name == "PRIMARY") continue;   // kind 3 answers that one
                    std::int64_t seq = 0;
                    for (const auto& f : key.fields) rows.push_back({s(db_key_), null, s(t), s(f), i(++seq), s(key.name)});
                }
        } else {
            std::string why = " yet (this server serves 1, 2, 3, from 1.1 6, from 1.4 4 and 7, and from 1.5 8)";
            if (kind == 6) why = " to a 1.0 client (it needs XWP 1.1)";
            else if (kind == 4 || kind == 7) why = " to a client below XWP 1.4";
            else if (kind == 8) why = " to a client below XWP 1.5";
            return send_error(m.stmt_id, "0A000", "META kind " + std::to_string(kind) + " is not served" + why) && ready();
        }
    } catch (const x64odbc::Error& e) {
        return send_error(m.stmt_id, session_sqlstate(e.code), e.what()) && ready();
    }
    log("meta", "kind=" + std::to_string(kind) + " rows=" + std::to_string(rows.size()));
    return send_materialized(m.stmt_id, cols, rows);
}

}  // namespace

int run_worker(Socket s, const Config& cfg, const WorkerOptions& opt) {
    // The identity store caches its home on first touch: set DATA first (bbsd does the same).
    dottalk::paths::set_slot(dottalk::paths::Slot::DATA, cfg.data_root);
    net::no_delay(s);
    Conversation c(s, cfg, opt);
    try {
        return c.run();
    } catch (const std::exception& e) {
        log_line(cfg, "session=" + std::to_string(opt.session_id) + " event=crash reason=\"" + std::string(e.what()) + "\"");
        return kExitError;
    }
}

}  // namespace sqld
