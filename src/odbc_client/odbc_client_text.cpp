// @dottalk.file v1
// subsystem: odbc_client
// layer: adapter
// owns: odbc_client
// project: project.x64base.runtime
// lane: odbc_client
// owner: member.derald
// status: experimental
//
// The portable half of the ODBC client adapter: connection strings, the
// read-only statement check and the SQL -> x64 type map. No ODBC headers here
// (the type codes below are the ODBC 3.x values, which are fixed by the
// standard), so the unit test builds on any machine.

#include "odbc_client/odbc_client.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace odbc_client {

namespace {

std::string upper(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s)
{
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

bool contains(const std::string& hay, const char* needle)
{
    return hay.find(needle) != std::string::npos;
}

// ODBC 3.x SQL type codes (sql.h / sqlext.h / msodbcsql.h).
constexpr int kChar = 1, kNumeric = 2, kDecimal = 3, kInteger = 4, kSmallint = 5,
              kFloat = 6, kReal = 7, kDouble = 8, kDate = 9, kTime = 10, kTimestamp = 11,
              kVarchar = 12, kTypeDate = 91, kTypeTime = 92, kTypeTimestamp = 93,
              kLongvarchar = -1, kBinary = -2, kVarbinary = -3, kLongvarbinary = -4,
              kBigint = -5, kTinyint = -6, kBit = -7, kWchar = -8, kWvarchar = -9,
              kWlongvarchar = -10, kGuid = -11, kSsTime2 = -154, kSsTimestampOffset = -155;

constexpr int kMaxChar = 254;   // widest x64 C field
constexpr int kMaxNumeric = 20; // widest x64 N field

} // namespace

// --- connection strings ---------------------------------------------------------

bool parse_conn_string(const std::string& text, std::vector<ConnPair>& out, std::string& err)
{
    out.clear();
    std::size_t i = 0;
    const std::size_t n = text.size();
    while (i < n) {
        while (i < n && (text[i] == ';' || std::isspace(static_cast<unsigned char>(text[i])))) ++i;
        if (i >= n) break;
        const std::size_t eq = text.find('=', i);
        if (eq == std::string::npos) { err = "connection string part without '=': " + trim(text.substr(i)); return false; }
        ConnPair p;
        p.key = trim(text.substr(i, eq - i));
        if (p.key.empty()) { err = "connection string part with an empty key"; return false; }
        i = eq + 1;
        while (i < n && text[i] == ' ') ++i;
        if (i < n && text[i] == '{') {
            ++i;
            std::string v;
            bool closed = false;
            while (i < n) {
                if (text[i] == '}') {
                    if (i + 1 < n && text[i + 1] == '}') { v.push_back('}'); i += 2; continue; }
                    ++i; closed = true; break;
                }
                v.push_back(text[i++]);
            }
            if (!closed) { err = "unterminated '{' in the value of " + p.key; return false; }
            p.value = v;
            while (i < n && text[i] != ';') ++i;
        } else {
            const std::size_t semi = text.find(';', i);
            p.value = trim(text.substr(i, semi == std::string::npos ? std::string::npos : semi - i));
            i = semi == std::string::npos ? n : semi;
        }
        out.push_back(std::move(p));
    }
    return true;
}

std::string join_conn_string(const std::vector<ConnPair>& pairs)
{
    std::string s;
    for (const auto& p : pairs) {
        const bool brace = p.value.find_first_of(";{}") != std::string::npos ||
                           (!p.value.empty() && (std::isspace(static_cast<unsigned char>(p.value.front())) ||
                                                 std::isspace(static_cast<unsigned char>(p.value.back()))));
        s += p.key;
        s += '=';
        if (brace) {
            s += '{';
            for (char c : p.value) { s += c; if (c == '}') s += '}'; }
            s += '}';
        } else {
            s += p.value;
        }
        s += ';';
    }
    return s;
}

bool is_secret_key(const std::string& key)
{
    const std::string k = upper(trim(key));
    return k == "PWD" || contains(k, "PASSWORD") || contains(k, "SECRET") || contains(k, "TOKEN");
}

bool is_persisting_key(const std::string& key)
{
    const std::string k = upper(trim(key));
    return k == "SAVEFILE";
}

std::string mask_conn_string(const std::string& text)
{
    std::vector<ConnPair> pairs;
    std::string err;
    if (!parse_conn_string(text, pairs, err)) {
        // Unparseable: show only the keys we can see, never the text.
        return "(connection string not shown: " + err + ")";
    }
    for (auto& p : pairs)
        if (is_secret_key(p.key)) p.value = "***";
    return join_conn_string(pairs);
}

std::string conn_value(const std::vector<ConnPair>& pairs, const std::string& key)
{
    const std::string k = upper(key);
    for (const auto& p : pairs)
        if (upper(trim(p.key)) == k) return p.value;
    return {};
}

bool driver_reads_local_files(const std::string& driver_name)
{
    const std::string d = upper(driver_name);
    static const char* const kLocal[] = {
        "SQLITE", "MICROSOFT ACCESS", "MICROSOFT EXCEL", "MICROSOFT TEXT", "MICROSOFT DBASE",
        "MICROSOFT VISUAL FOXPRO", "MICROSOFT PARADOX", "MICROSOFT ACCESS DBASE",
        "MICROSOFT ACCESS TEXT", "X64BASE ODBC", "LIBSQLITE3ODBC", "LIBSQLITEODBC"};
    for (const char* k : kLocal)
        if (contains(d, k)) return true;
    return false;
}

// --- read-only statement check ------------------------------------------------------

bool read_only_statement(const std::string& sql, std::string& why)
{
    static const char* const kRefused[] = {
        "INSERT", "UPDATE", "DELETE", "MERGE", "UPSERT", "REPLACE", "INTO", "CREATE", "ALTER",
        "DROP", "TRUNCATE", "RENAME", "GRANT", "REVOKE", "DENY", "EXEC", "EXECUTE", "CALL", "DO",
        "LOCK", "COPY", "LOAD", "ATTACH", "DETACH", "PRAGMA", "SET", "COMMIT", "ROLLBACK", "BEGIN"};

    std::vector<std::string> words;   // upper-cased bare words outside quotes/comments
    bool second_statement = false;
    bool saw_semicolon = false;
    const std::size_t n = sql.size();
    std::size_t i = 0;
    while (i < n) {
        const char c = sql[i];
        if (c == '\'') {                      // '...' with '' as a quote
            bool closed = false;
            ++i;
            while (i < n) {
                if (sql[i] == '\'') {
                    if (i + 1 < n && sql[i + 1] == '\'') { i += 2; continue; }
                    ++i; closed = true; break;
                }
                ++i;
            }
            if (!closed) { why = "unterminated quote"; return false; }
            if (saw_semicolon) second_statement = true;
            continue;
        }
        if (c == '"' || c == '`' || c == '[') {   // quoted identifiers
            const char close = c == '[' ? ']' : c;
            const std::size_t end = sql.find(close, i + 1);
            if (end == std::string::npos) { why = std::string("unterminated ") + c; return false; }
            if (saw_semicolon) second_statement = true;
            i = end + 1;
            continue;
        }
        if (c == '-' && i + 1 < n && sql[i + 1] == '-') {
            const std::size_t end = sql.find('\n', i);
            i = end == std::string::npos ? n : end + 1;
            continue;
        }
        if (c == '/' && i + 1 < n && sql[i + 1] == '*') {
            const std::size_t end = sql.find("*/", i + 2);
            if (end == std::string::npos) { why = "unterminated /* comment"; return false; }
            i = end + 2;
            continue;
        }
        if (c == ';') {
            saw_semicolon = true;
            ++i;
            continue;
        }
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            std::size_t j = i;
            while (j < n && (std::isalnum(static_cast<unsigned char>(sql[j])) || sql[j] == '_' || sql[j] == '$' || sql[j] == '#')) ++j;
            if (saw_semicolon) second_statement = true;
            words.push_back(upper(sql.substr(i, j - i)));
            i = j;
            continue;
        }
        if (!std::isspace(static_cast<unsigned char>(c)) && saw_semicolon) second_statement = true;
        ++i;
    }
    if (words.empty()) { why = "no statement"; return false; }
    if (second_statement) { why = "more than one statement (a ';' followed by more text)"; return false; }
    const std::string& first = words.front();
    if (first != "SELECT" && first != "WITH" && first != "VALUES") {
        why = "only SELECT, WITH ... SELECT or VALUES is allowed; this starts with " + first;
        return false;
    }
    for (const std::string& w : words) {
        for (const char* r : kRefused) {
            if (w == r) {
                why = "the word " + w + " is not allowed in a read-only query";
                return false;
            }
        }
    }
    return true;
}

// --- SQL type -> x64 field ------------------------------------------------------------

std::string LandType::text() const
{
    if (!ok) return "refused";
    std::ostringstream os;
    os << type;
    if (type == 'C') os << "(" << len << ")";
    else if (type == 'N') os << "(" << len << "," << dec << ")";
    return os.str();
}

LandType land_type(int sql_type, long long column_size, int decimal_digits, const std::string& type_name)
{
    LandType t;
    const std::string tn = upper(trim(type_name));
    auto refuse = [&](const std::string& why) { t.ok = false; t.note = why; return t; };

    if (tn == "MONEY" || tn == "SMALLMONEY" || tn == "CURRENCY") { t.type = 'Y'; return t; }
    if (tn == "DATETIMEOFFSET" || sql_type == kSsTimestampOffset) {
        t.type = 'T'; t.note = "offset converted to UTC"; return t;
    }

    // A declared DECIMAL(p,s) / NUMERIC(p,s) in the type name wins over the
    // reported code: SQLite's ODBC driver reports NUMERIC(10,2) as SQL_DOUBLE
    // (measured on Chinook, 2026-12-15), and the declaration is what the
    // database's author meant.
    if (tn.rfind("DECIMAL(", 0) == 0 || tn.rfind("NUMERIC(", 0) == 0) {
        const std::size_t open = tn.find('('), comma = tn.find(',', open), close = tn.find(')', open);
        if (close != std::string::npos) {
            const std::string ps = tn.substr(open + 1, (comma != std::string::npos && comma < close ? comma : close) - open - 1);
            const std::string ss = comma != std::string::npos && comma < close ? tn.substr(comma + 1, close - comma - 1) : "0";
            char* e1 = nullptr; char* e2 = nullptr;
            const long p = std::strtol(ps.c_str(), &e1, 10);
            const long sc = std::strtol(ss.c_str(), &e2, 10);
            if (e1 && *e1 == 0 && e2 && *e2 == 0 && p > 0 && sc >= 0 && sc <= p)
                return land_type(kDecimal, p, static_cast<int>(sc), "");
        }
    }

    switch (sql_type) {
    case kChar: case kVarchar: case kWchar: case kWvarchar:
        if (column_size >= 1 && column_size <= kMaxChar) {
            t.type = 'C'; t.len = static_cast<int>(column_size);
            if (sql_type == kWchar || sql_type == kWvarchar) t.note = "ANSI code page; unencodable text refused";
        } else {
            t.type = 'M'; t.note = "wider than C(254) or unbounded: UTF-8 memo";
        }
        return t;
    case kLongvarchar: case kWlongvarchar:
        t.type = 'M'; t.note = "UTF-8 memo"; return t;
    case kBit:
        t.type = 'L'; return t;
    case kTinyint: case kSmallint:
        t.type = 'N'; t.len = 6; t.dec = 0; return t;
    case kInteger:
        t.type = 'I'; return t;
    case kBigint:
        t.type = 'N'; t.len = 20; t.dec = 0; return t;
    case kDecimal: case kNumeric: {
        const long long p = column_size > 0 ? column_size : 0;
        const int s = decimal_digits > 0 ? decimal_digits : 0;
        if (p <= 0) return refuse("DECIMAL with no precision; CAST it in a QUERY");
        // Width = digits + sign, + the point when there are decimals. Some
        // drivers report the field WIDTH as the precision (the x64base driver
        // reports N(20,6) as DECIMAL(20,6)), so a precision up to 20 lands in
        // N(20,s) and each value is checked when it is written (the import
        // refuses the whole table on the first value that does not fit).
        // Above 20 digits there is no N that could hold it: refused.
        if (p > kMaxNumeric)
            return refuse("DECIMAL(" + std::to_string(p) + "," + std::to_string(s) +
                          ") has more digits than N(20) holds; CAST it in a QUERY");
        long long w = p + (s > 0 ? 2 : 1);
        if (w > kMaxNumeric) {
            w = kMaxNumeric;
            t.note = "capped at N(20," + std::to_string(s) + "); each value is checked on import";
        }
        if (s > 0 && s > w - 2) return refuse("DECIMAL(" + std::to_string(p) + "," + std::to_string(s) + ") leaves no room for digits before the point in N(20)");
        t.type = 'N'; t.len = static_cast<int>(w); t.dec = s;
        return t;
    }
    case kReal: case kFloat: case kDouble:
        t.type = 'B'; return t;
    case kTypeDate: case kDate:
        t.type = 'D'; return t;
    case kTypeTimestamp: case kTimestamp:
        t.type = 'T'; t.note = "whole seconds, taken as UTC (OC-f)"; return t;
    case kTypeTime: case kTime: case kSsTime2:
        t.type = 'C'; t.len = 8; t.note = "time of day as HH:MM:SS"; return t;
    case kGuid:
        t.type = 'C'; t.len = 36; return t;
    case kBinary: case kVarbinary: case kLongvarbinary:
        t.type = 'W'; t.note = "BLOB (bytes unchanged)"; return t;
    default:
        return refuse("ODBC type " + std::to_string(sql_type) +
                      (tn.empty() ? std::string() : " (" + tn + ")") + " has no x64 field; CAST it in a QUERY");
    }
}

void wipe(std::string& s) noexcept
{
    volatile char* p = s.empty() ? nullptr : &s[0];
    for (std::size_t i = 0; i < s.size(); ++i) p[i] = 0;
    s.clear();
}

bool valid_cred_target(const std::string& target)
{
    if (target.empty() || target.size() > 64) return false;
    for (char c : target)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-')) return false;
    return true;
}

// --- numbers (step C1) -----------------------------------------------------------------

std::string tidy_number_text(const std::string& text)
{
    if (!text.empty() && text[0] == '.' && text.size() > 1 && std::isdigit(static_cast<unsigned char>(text[1])))
        return "0" + text;
    if (text.size() > 2 && (text[0] == '-' || text[0] == '+') && text[1] == '.' &&
        std::isdigit(static_cast<unsigned char>(text[2])))
        return text.substr(0, 1) + "0" + text.substr(1);
    return text;
}

bool is_numeric_sql_type(int t)
{
    // SQL_NUMERIC 2, SQL_DECIMAL 3, SQL_INTEGER 4, SQL_SMALLINT 5, SQL_FLOAT 6,
    // SQL_REAL 7, SQL_DOUBLE 8, SQL_BIGINT -5, SQL_TINYINT -6.
    return t == 2 || t == 3 || t == 4 || t == 5 || t == 6 || t == 7 || t == 8 || t == -5 || t == -6;
}

} // namespace odbc_client
