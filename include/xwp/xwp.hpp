// @dottalk.file v1
// subsystem: xwp
// layer: protocol
// owns: XWP v1 wire codec (framing, field encodings, every 1.0 message)
// project: project.x64base.odbc
// lane: AIF-196
// owner: member.derald
// status: candidate
//
// XWP v1 -- the x64base Wire Protocol (docs/contracts/X64BASE_XWP_V1.md, APPROVED
// 2026-12-17). Header-only, standard C++20, no engine includes: the server
// (x64base_sqld), the Cascade app's client provider and the vector test share it,
// and none of them should drag the engine in just to frame bytes.
//
// What it does: big-endian primitives (section 4), frames (3.2), the preamble (3.1),
// and a struct with encode()/decode() for every 1.0 message (sections 7 and 8).
// What it does not do: sockets, the conversation state machine (section 6), SQL.
//
// Decoding never trusts a length: every read checks the remaining payload and throws
// xwp::ProtocolError, which the caller turns into ERROR 08P01 and a close (section 9).
// A payload with bytes left over after its last field is also a protocol error.
//
// The golden frames in docs/contracts/X64BASE_XWP_V1_VECTORS.txt are normative; the
// CTest xwp_vectors_test decodes each one with this codec, re-encodes it and compares
// the bytes, so the spec, the Python generator and this header cannot drift apart.
#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace xwp {

inline constexpr std::uint16_t kMajor = 1;
inline constexpr std::uint16_t kMinor = 5;   // 1.1 META kind 6 (display hints); 1.2 writes (J5); 1.3 generated keys; 1.4 META kinds 4 + 7 (indexes, imported keys); 1.5 META kind 8 (unique keys), kind 6 with REQUIRED and DEFAULT_VALUE
inline constexpr std::uint32_t kMaxFrame = 16u * 1024u * 1024u;   // 3.2: 16 MiB, length included

struct ProtocolError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

using Bytes = std::vector<std::uint8_t>;
using KV = std::vector<std::pair<std::string, std::string>>;

// ---------------------------------------------------------------- primitives (4)

class Writer {
public:
    Bytes out;
    void u8(std::uint8_t v) { out.push_back(v); }
    void u16(std::uint16_t v) { be(v, 2); }
    void u32(std::uint32_t v) { be(v, 4); }
    void u64(std::uint64_t v) { be(v, 8); }
    void i32(std::int32_t v) { be(static_cast<std::uint32_t>(v), 4); }
    void i64(std::int64_t v) { be(static_cast<std::uint64_t>(v), 8); }
    void f64(double v) {
        std::uint64_t b = 0;
        static_assert(sizeof b == sizeof v);
        std::memcpy(&b, &v, sizeof b);
        be(b, 8);
    }
    void str(const std::string& s) {
        u32(static_cast<std::uint32_t>(s.size()));
        out.insert(out.end(), s.begin(), s.end());
    }
    void bytes(const Bytes& b) {
        u32(static_cast<std::uint32_t>(b.size()));
        out.insert(out.end(), b.begin(), b.end());
    }
    void kv(const KV& m) {
        u16(static_cast<std::uint16_t>(m.size()));
        for (const auto& [k, v] : m) { str(k); str(v); }
    }
    void sqlstate(const std::string& s) {
        if (s.size() != 5) throw ProtocolError("sqlstate must be 5 characters: '" + s + "'");
        out.insert(out.end(), s.begin(), s.end());
    }
private:
    void be(std::uint64_t v, int n) {
        for (int i = n - 1; i >= 0; --i) out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
    }
};

class Reader {
public:
    Reader(const std::uint8_t* p, std::size_t n) : p_(p), n_(n) {}
    explicit Reader(const Bytes& b) : p_(b.data()), n_(b.size()) {}

    std::size_t offset() const { return off_; }
    std::size_t remaining() const { return n_ - off_; }
    bool at_end() const { return off_ == n_; }
    void expect_end(const char* what) const {
        if (!at_end())
            throw ProtocolError(std::string(what) + ": " + std::to_string(remaining()) +
                                " byte(s) left over at offset " + std::to_string(off_));
    }

    std::uint8_t u8() { need(1); return p_[off_++]; }
    std::uint16_t u16() { return static_cast<std::uint16_t>(be(2)); }
    std::uint32_t u32() { return static_cast<std::uint32_t>(be(4)); }
    std::uint64_t u64() { return be(8); }
    std::int32_t i32() { return static_cast<std::int32_t>(static_cast<std::uint32_t>(be(4))); }
    std::int64_t i64() { return static_cast<std::int64_t>(be(8)); }
    double f64() {
        const std::uint64_t b = be(8);
        double v = 0;
        std::memcpy(&v, &b, sizeof v);
        return v;
    }
    std::string str() {
        const std::uint32_t len = u32();
        need(len);
        std::string s(reinterpret_cast<const char*>(p_ + off_), len);
        off_ += len;
        if (!valid_utf8(s)) throw ProtocolError("invalid UTF-8 in str ending at offset " + std::to_string(off_));
        return s;
    }
    Bytes bytes() {
        const std::uint32_t len = u32();
        need(len);
        Bytes b(p_ + off_, p_ + off_ + len);
        off_ += len;
        return b;
    }
    KV kv() {
        const std::uint16_t count = u16();
        KV m;
        m.reserve(count);
        for (std::uint16_t i = 0; i < count; ++i) {
            std::string k = str();
            std::string v = str();
            m.emplace_back(std::move(k), std::move(v));
        }
        return m;
    }
    std::string sqlstate() {
        need(5);
        std::string s(reinterpret_cast<const char*>(p_ + off_), 5);
        off_ += 5;
        return s;
    }

    static bool valid_utf8(const std::string& s) {
        std::size_t i = 0;
        const auto* b = reinterpret_cast<const unsigned char*>(s.data());
        while (i < s.size()) {
            const unsigned char c = b[i];
            std::size_t n = 0;
            std::uint32_t cp = 0;
            if (c < 0x80) { ++i; continue; }
            else if ((c & 0xE0) == 0xC0) { n = 1; cp = c & 0x1F; }
            else if ((c & 0xF0) == 0xE0) { n = 2; cp = c & 0x0F; }
            else if ((c & 0xF8) == 0xF0) { n = 3; cp = c & 0x07; }
            else return false;
            if (i + n >= s.size()) return false;
            for (std::size_t k = 1; k <= n; ++k) {
                if (i + k >= s.size() || (b[i + k] & 0xC0) != 0x80) return false;
                cp = (cp << 6) | (b[i + k] & 0x3F);
            }
            if ((n == 1 && cp < 0x80) || (n == 2 && cp < 0x800) || (n == 3 && cp < 0x10000) ||
                cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
                return false;
            i += n + 1;
        }
        return true;
    }

private:
    void need(std::size_t k) const {
        if (k > remaining())
            throw ProtocolError("field overrun at offset " + std::to_string(off_) + ": need " +
                                std::to_string(k) + ", have " + std::to_string(remaining()));
    }
    std::uint64_t be(int n) {
        need(static_cast<std::size_t>(n));
        std::uint64_t v = 0;
        for (int i = 0; i < n; ++i) v = (v << 8) | p_[off_++];
        return v;
    }
    const std::uint8_t* p_;
    std::size_t n_;
    std::size_t off_ = 0;
};

// ---------------------------------------------------------------- framing (3)

struct Preamble {
    std::uint16_t major = kMajor;
    std::uint16_t minor = kMinor;
};

inline Bytes encode_preamble(const Preamble& p) {
    Writer w;
    w.u8('X'); w.u8('W'); w.u8('P'); w.u8(0);
    w.u16(p.major); w.u16(p.minor);
    return w.out;
}

// Returns nullopt when the first four bytes are not XWP\0 (3.1: close without a reply).
inline std::optional<Preamble> decode_preamble(const std::uint8_t* p, std::size_t n) {
    if (n != 8 || p[0] != 'X' || p[1] != 'W' || p[2] != 'P' || p[3] != 0) return std::nullopt;
    Reader r(p + 4, 4);
    Preamble out;
    out.major = r.u16();
    out.minor = r.u16();
    return out;
}

struct Frame {
    char type = 0;
    Bytes payload;
};

inline Bytes encode_frame(char type, const Bytes& payload) {
    if (payload.size() + 4 > kMaxFrame) throw ProtocolError("frame larger than 16 MiB");
    Writer w;
    w.u8(static_cast<std::uint8_t>(type));
    w.u32(static_cast<std::uint32_t>(payload.size() + 4));
    w.out.insert(w.out.end(), payload.begin(), payload.end());
    return w.out;
}

// The 5-byte frame header, read before the payload. Throws on a length below 4 or above
// the maximum.
inline std::uint32_t frame_payload_length(const std::uint8_t header[5]) {
    Reader r(header + 1, 4);
    const std::uint32_t len = r.u32();
    if (len < 4) throw ProtocolError("frame length below 4");
    if (len > kMaxFrame) throw ProtocolError("frame length above 16 MiB");
    return len - 4;
}

// Splits one whole frame held in memory (tests, buffers). Throws when the bytes are not
// exactly one frame.
inline Frame decode_frame(const Bytes& b) {
    if (b.size() < 5) throw ProtocolError("short frame");
    const std::uint32_t plen = frame_payload_length(b.data());
    if (b.size() != 5 + static_cast<std::size_t>(plen)) throw ProtocolError("frame length does not match its bytes");
    return Frame{static_cast<char>(b[0]), Bytes(b.begin() + 5, b.end())};
}

// ---------------------------------------------------------------- values (10)

namespace jdbc {
inline constexpr std::int32_t CHAR = 1, VARCHAR = 12, LONGVARCHAR = -1, BIGINT = -5, DECIMAL = 3,
                              INTEGER = 4, DOUBLE = 8, BOOLEAN = 16, DATE = 91,
                              TIMESTAMP_WITH_TIMEZONE = 2014, LONGVARBINARY = -4;
}

enum : std::uint8_t { kTagNull = 0, kTagValue = 1, kTagLong = 2 };

// One cell. Which member holds the value depends on the column's jdbc_type (10.1):
// text and decimals in `text`, binary in `bin`, BIGINT/INTEGER/DATE/TIMESTAMP in `i`,
// DOUBLE in `d`, BOOLEAN in `i` (0 or 1).
struct Cell {
    std::uint8_t tag = kTagNull;
    std::string text;
    Bytes bin;
    std::int64_t i = 0;
    double d = 0;

    static Cell null() { return {}; }
    static Cell long_value() { Cell c; c.tag = kTagLong; return c; }
    static Cell of_text(std::string s) { Cell c; c.tag = kTagValue; c.text = std::move(s); return c; }
    static Cell of_int(std::int64_t v) { Cell c; c.tag = kTagValue; c.i = v; return c; }
    static Cell of_double(double v) { Cell c; c.tag = kTagValue; c.d = v; return c; }
    static Cell of_bytes(Bytes b) { Cell c; c.tag = kTagValue; c.bin = std::move(b); return c; }
};

inline void encode_value(Writer& w, std::int32_t jdbc_type, const Cell& c) {
    switch (jdbc_type) {
        case jdbc::CHAR: case jdbc::VARCHAR: case jdbc::LONGVARCHAR: case jdbc::DECIMAL:
            w.str(c.text); return;
        case jdbc::BIGINT: case jdbc::TIMESTAMP_WITH_TIMEZONE: w.i64(c.i); return;
        case jdbc::INTEGER: case jdbc::DATE: w.i32(static_cast<std::int32_t>(c.i)); return;
        case jdbc::DOUBLE: w.f64(c.d); return;
        case jdbc::BOOLEAN: w.u8(c.i ? 1 : 0); return;
        case jdbc::LONGVARBINARY: w.bytes(c.bin); return;
        default: throw ProtocolError("no XWP 1.0 encoding for jdbc_type " + std::to_string(jdbc_type));
    }
}

inline Cell decode_value(Reader& r, std::int32_t jdbc_type) {
    switch (jdbc_type) {
        case jdbc::CHAR: case jdbc::VARCHAR: case jdbc::LONGVARCHAR: case jdbc::DECIMAL:
            return Cell::of_text(r.str());
        case jdbc::BIGINT: case jdbc::TIMESTAMP_WITH_TIMEZONE: return Cell::of_int(r.i64());
        case jdbc::INTEGER: case jdbc::DATE: return Cell::of_int(r.i32());
        case jdbc::DOUBLE: return Cell::of_double(r.f64());
        case jdbc::BOOLEAN: {
            const std::uint8_t b = r.u8();
            if (b > 1) throw ProtocolError("BOOLEAN value " + std::to_string(b) + " is not 0 or 1");
            return Cell::of_int(b);
        }
        case jdbc::LONGVARBINARY: return Cell::of_bytes(r.bytes());
        default: throw ProtocolError("no XWP 1.0 encoding for jdbc_type " + std::to_string(jdbc_type));
    }
}

// ---------------------------------------------------------------- messages (7, 8)
//
// Each message: `type`, encode() -> payload, static decode(payload). Use
// encode_frame(M::type, m.encode()) to put one on the wire.

struct Hello {
    static constexpr char type = 'H';
    std::uint16_t major = kMajor, minor = kMinor;
    std::string client_name, client_version, database;
    KV options;
    Bytes encode() const {
        Writer w; w.u16(major); w.u16(minor); w.str(client_name); w.str(client_version);
        w.str(database); w.kv(options); return w.out;
    }
    static Hello decode(const Bytes& b) {
        Reader r(b); Hello m;
        m.major = r.u16(); m.minor = r.u16(); m.client_name = r.str(); m.client_version = r.str();
        m.database = r.str(); m.options = r.kv(); r.expect_end("HELLO"); return m;
    }
};

struct Welcome {
    static constexpr char type = 'w';
    std::uint16_t major = kMajor, minor = kMinor;
    std::string server_name = "x64base_sqld", server_version;
    std::uint32_t session_id = 0;
    std::uint64_t cancel_key = 0;
    std::uint32_t capabilities = 1;   // bit 0 = LONG_CHUNK
    KV params;
    Bytes encode() const {
        Writer w; w.u16(major); w.u16(minor); w.str(server_name); w.str(server_version);
        w.u32(session_id); w.u64(cancel_key); w.u32(capabilities); w.kv(params); return w.out;
    }
    static Welcome decode(const Bytes& b) {
        Reader r(b); Welcome m;
        m.major = r.u16(); m.minor = r.u16(); m.server_name = r.str(); m.server_version = r.str();
        m.session_id = r.u32(); m.cancel_key = r.u64(); m.capabilities = r.u32(); m.params = r.kv();
        r.expect_end("WELCOME"); return m;
    }
};

struct Auth {
    static constexpr char type = 'A';
    std::string member, token;   // token: never logged
    Bytes encode() const { Writer w; w.str(member); w.str(token); return w.out; }
    static Auth decode(const Bytes& b) {
        Reader r(b); Auth m; m.member = r.str(); m.token = r.str(); r.expect_end("AUTH"); return m;
    }
};

struct AuthOk {
    static constexpr char type = 'a';
    std::string member, display;
    Bytes encode() const { Writer w; w.str(member); w.str(display); return w.out; }
    static AuthOk decode(const Bytes& b) {
        Reader r(b); AuthOk m; m.member = r.str(); m.display = r.str(); r.expect_end("AUTH_OK"); return m;
    }
};

struct Query {
    static constexpr char type = 'Q';
    std::uint32_t stmt_id = 0;
    std::string sql;
    std::uint32_t fetch_size = 0, max_rows = 0;
    Bytes encode() const { Writer w; w.u32(stmt_id); w.str(sql); w.u32(fetch_size); w.u32(max_rows); return w.out; }
    static Query decode(const Bytes& b) {
        Reader r(b); Query m; m.stmt_id = r.u32(); m.sql = r.str(); m.fetch_size = r.u32();
        m.max_rows = r.u32(); r.expect_end("QUERY"); return m;
    }
};

struct Column {
    std::string name, table;
    char x64_type = '?';
    std::uint32_t length = 0;
    std::uint16_t scale = 0;
    std::uint8_t nullable = 1;
    std::int32_t jdbc_type = jdbc::CHAR;
    std::string type_name;
};

struct RowDesc {
    static constexpr char type = 'd';
    std::uint32_t stmt_id = 0;
    std::vector<Column> columns;
    Bytes encode() const {
        Writer w; w.u32(stmt_id); w.u16(static_cast<std::uint16_t>(columns.size()));
        for (const auto& c : columns) {
            w.str(c.name); w.str(c.table); w.u8(static_cast<std::uint8_t>(c.x64_type)); w.u32(c.length);
            w.u16(c.scale); w.u8(c.nullable); w.i32(c.jdbc_type); w.str(c.type_name);
        }
        return w.out;
    }
    static RowDesc decode(const Bytes& b) {
        Reader r(b); RowDesc m; m.stmt_id = r.u32();
        const std::uint16_t n = r.u16();
        m.columns.reserve(n);
        for (std::uint16_t i = 0; i < n; ++i) {
            Column c;
            c.name = r.str(); c.table = r.str(); c.x64_type = static_cast<char>(r.u8()); c.length = r.u32();
            c.scale = r.u16(); c.nullable = r.u8(); c.jdbc_type = r.i32(); c.type_name = r.str();
            m.columns.push_back(std::move(c));
        }
        r.expect_end("ROW_DESC"); return m;
    }
    std::vector<std::int32_t> jdbc_types() const {
        std::vector<std::int32_t> t;
        t.reserve(columns.size());
        for (const auto& c : columns) t.push_back(c.jdbc_type);
        return t;
    }
};

struct Rows {
    static constexpr char type = 'r';
    std::uint32_t stmt_id = 0;
    std::vector<std::vector<Cell>> rows;
    // The column types come from the statement's ROW_DESC; a ROWS frame cannot be read
    // without them.
    Bytes encode(const std::vector<std::int32_t>& types) const {
        Writer w; w.u32(stmt_id); w.u16(static_cast<std::uint16_t>(rows.size()));
        for (std::size_t ri = 0; ri < rows.size(); ++ri) {
            const auto& row = rows[ri];
            if (row.size() != types.size()) throw ProtocolError("ROWS row width differs from ROW_DESC");
            bool has_long = false;
            for (std::size_t ci = 0; ci < row.size(); ++ci) {
                w.u8(row[ci].tag);
                if (row[ci].tag == kTagValue) encode_value(w, types[ci], row[ci]);
                else if (row[ci].tag == kTagLong) has_long = true;
                else if (row[ci].tag != kTagNull) throw ProtocolError("bad cell tag");
            }
            if (has_long && ri + 1 != rows.size()) throw ProtocolError("a ROWS frame must end with its LONG row (7.6)");
        }
        return w.out;
    }
    static Rows decode(const Bytes& b, const std::vector<std::int32_t>& types) {
        Reader r(b); Rows m; m.stmt_id = r.u32();
        const std::uint16_t n = r.u16();
        m.rows.reserve(n);
        for (std::uint16_t ri = 0; ri < n; ++ri) {
            std::vector<Cell> row;
            row.reserve(types.size());
            bool has_long = false;
            for (std::size_t ci = 0; ci < types.size(); ++ci) {
                const std::uint8_t tag = r.u8();
                if (tag == kTagNull) row.push_back(Cell::null());
                else if (tag == kTagValue) row.push_back(decode_value(r, types[ci]));
                else if (tag == kTagLong) { row.push_back(Cell::long_value()); has_long = true; }
                else throw ProtocolError("bad cell tag " + std::to_string(tag) + " at offset " + std::to_string(r.offset()));
            }
            m.rows.push_back(std::move(row));
            if (has_long && ri + 1 != n) throw ProtocolError("a ROWS frame must end with its LONG row (7.6)");
        }
        r.expect_end("ROWS"); return m;
    }
};

struct LongChunk {
    static constexpr char type = 'l';
    static constexpr std::uint64_t kUnknownLength = 0xFFFFFFFFFFFFFFFFull;
    std::uint32_t stmt_id = 0;
    std::uint16_t column = 0;
    std::uint64_t total_length = kUnknownLength;
    std::uint8_t last = 0;
    Bytes data;
    Bytes encode() const {
        Writer w; w.u32(stmt_id); w.u16(column); w.u64(total_length); w.u8(last); w.bytes(data); return w.out;
    }
    static LongChunk decode(const Bytes& b) {
        Reader r(b); LongChunk m; m.stmt_id = r.u32(); m.column = r.u16(); m.total_length = r.u64();
        m.last = r.u8(); m.data = r.bytes(); r.expect_end("LONG_CHUNK"); return m;
    }
};

struct Complete {
    static constexpr char type = 'c';
    std::uint32_t stmt_id = 0;
    std::uint64_t rows_sent = 0;
    std::uint8_t more = 0;
    std::string command_tag = "SELECT";
    Bytes encode() const { Writer w; w.u32(stmt_id); w.u64(rows_sent); w.u8(more); w.str(command_tag); return w.out; }
    static Complete decode(const Bytes& b) {
        Reader r(b); Complete m; m.stmt_id = r.u32(); m.rows_sent = r.u64(); m.more = r.u8();
        m.command_tag = r.str(); r.expect_end("COMPLETE"); return m;
    }
};

struct Fetch {
    static constexpr char type = 'F';
    std::uint32_t stmt_id = 0, count = 0;
    Bytes encode() const { Writer w; w.u32(stmt_id); w.u32(count); return w.out; }
    static Fetch decode(const Bytes& b) {
        Reader r(b); Fetch m; m.stmt_id = r.u32(); m.count = r.u32(); r.expect_end("FETCH"); return m;
    }
};

struct Close {
    static constexpr char type = 'C';
    std::uint32_t stmt_id = 0;
    Bytes encode() const { Writer w; w.u32(stmt_id); return w.out; }
    static Close decode(const Bytes& b) {
        Reader r(b); Close m; m.stmt_id = r.u32(); r.expect_end("CLOSE"); return m;
    }
};

struct Meta {
    static constexpr char type = 'M';
    enum Kind : std::uint8_t { Tables = 1, Columns = 2, PrimaryKeys = 3, Indexes = 4, Types = 5, Display = 6, ImportedKeys = 7, UniqueKeys = 8 };
    std::uint32_t stmt_id = 0;
    std::uint8_t kind = Tables;
    std::string table_pattern, column_pattern;
    Bytes encode() const { Writer w; w.u32(stmt_id); w.u8(kind); w.str(table_pattern); w.str(column_pattern); return w.out; }
    static Meta decode(const Bytes& b) {
        Reader r(b); Meta m; m.stmt_id = r.u32(); m.kind = r.u8(); m.table_pattern = r.str();
        m.column_pattern = r.str(); r.expect_end("META"); return m;
    }
};

struct Ping {
    static constexpr char type = 'P';
    std::uint32_t nonce = 0;
    Bytes encode() const { Writer w; w.u32(nonce); return w.out; }
    static Ping decode(const Bytes& b) {
        Reader r(b); Ping m; m.nonce = r.u32(); r.expect_end("PING"); return m;
    }
};

struct Pong {
    static constexpr char type = 'p';
    std::uint32_t nonce = 0;
    Bytes encode() const { Writer w; w.u32(nonce); return w.out; }
    static Pong decode(const Bytes& b) {
        Reader r(b); Pong m; m.nonce = r.u32(); r.expect_end("PONG"); return m;
    }
};

struct Cancel {
    static constexpr char type = 'K';
    std::uint32_t session_id = 0;
    std::uint64_t cancel_key = 0;
    Bytes encode() const { Writer w; w.u32(session_id); w.u64(cancel_key); return w.out; }
    static Cancel decode(const Bytes& b) {
        Reader r(b); Cancel m; m.session_id = r.u32(); m.cancel_key = r.u64(); r.expect_end("CANCEL"); return m;
    }
};

// XWP 1.2 (J5): transaction control. JDBC setAutoCommit / commit / rollback, ODBC
// SQL_ATTR_AUTOCOMMIT / SQLEndTran. Answer: NOTICE..., READY (or ERROR, READY).
struct Txn {
    static constexpr char type = 'T';
    enum Op : std::uint8_t { AutocommitOn = 1, AutocommitOff = 2, Commit = 3, Rollback = 4 };
    std::uint8_t op = Commit;
    Bytes encode() const { Writer w; w.u8(op); return w.out; }
    static Txn decode(const Bytes& b) {
        Reader r(b); Txn m; m.op = r.u8(); r.expect_end("TXN");
        if (m.op < AutocommitOn || m.op > Rollback) throw ProtocolError("TXN op must be 1..4");
        return m;
    }
};

struct Bye {
    static constexpr char type = 'X';
    Bytes encode() const { return {}; }
    static Bye decode(const Bytes& b) { Reader r(b); r.expect_end("BYE"); return {}; }
};

struct Ready {
    static constexpr char type = 'z';
    std::uint8_t state = 'I';
    Bytes encode() const { Writer w; w.u8(state); return w.out; }
    static Ready decode(const Bytes& b) {
        Reader r(b); Ready m; m.state = r.u8(); r.expect_end("READY"); return m;
    }
};

struct Notice {
    static constexpr char type = 'n';
    std::uint32_t stmt_id = 0;
    std::string state = "01000", message, detail;
    Bytes encode() const { Writer w; w.u32(stmt_id); w.sqlstate(state); w.str(message); w.str(detail); return w.out; }
    static Notice decode(const Bytes& b) {
        Reader r(b); Notice m; m.stmt_id = r.u32(); m.state = r.sqlstate(); m.message = r.str();
        m.detail = r.str(); r.expect_end("NOTICE"); return m;
    }
};

struct Error {
    static constexpr char type = 'e';
    std::uint32_t stmt_id = 0;
    std::string state = "HY000";
    std::int32_t vendor_code = 0;
    std::string message, detail;
    Bytes encode() const {
        Writer w; w.u32(stmt_id); w.sqlstate(state); w.i32(vendor_code); w.str(message); w.str(detail); return w.out;
    }
    static Error decode(const Bytes& b) {
        Reader r(b); Error m; m.stmt_id = r.u32(); m.state = r.sqlstate(); m.vendor_code = r.i32();
        m.message = r.str(); m.detail = r.str(); r.expect_end("ERROR"); return m;
    }
    // Section 8 rule 3: these classes close the connection with no READY.
    bool closes_connection() const {
        return state.rfind("08", 0) == 0 || state.rfind("28", 0) == 0 || state == "57P01";
    }
};

// Reserved for later minor versions (section 5). 'T' became TXN in 1.2.
inline bool is_reserved_type(char t) {
    switch (t) {
        case 'B': case 'O': case 'R': case 'S': case 'U': case 'V': case 'b': case 'o': return true;
        default: return false;
    }
}

}  // namespace xwp
