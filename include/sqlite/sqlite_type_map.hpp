// @dottalk.file v1
// subsystem: sqlite
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: data_formats
// owner: member.derald
// status: experimental

#pragma once
// sqlite_type_map.hpp -- the ONE written rule that maps a SQLite column's
// DECLARED type to an x64 field type (data formats lane M3, ruling S-b: no
// type guessing from values; the declared-type rule or a refusal).
//
// It is the rule the Chinook mirror generator already used
// (systems/chinook/scripts/generate_chinook_mirror.py), widened with the
// type names SQLite's own affinity rules recognise (sqlite.org/datatype3.html,
// section 3.1). Differences from the Chinook script, on purpose:
//   * C(n) keeps n. The script clamped to 254; an x64 C field has no 254 cap,
//     so the clamp would only truncate.
//   * REAL / DOUBLE / FLOAT map to B (8-byte double); Chinook had none.
//
//   declared type (case-insensitive)                 x64 field
//   INTEGER INT SMALLINT TINYINT MEDIUMINT INT2      I
//   BIGINT INT8 "UNSIGNED BIG INT"                   N(20,0)
//   NUMERIC(p,s) DECIMAL(p,s)                        N(p+2,s)   (p+2 <= 255, s <= 15)
//   NUMERIC(p) DECIMAL(p)                            N(p+2,0)
//   REAL DOUBLE "DOUBLE PRECISION" FLOAT             B
//   CHAR(n) VARCHAR(n) NCHAR(n) NVARCHAR(n)
//     CHARACTER(n) "VARYING CHARACTER(n)"
//     "NATIVE CHARACTER(n)"                          C(n)
//   TEXT CLOB, and the CHAR family without (n)       M
//   DATE                                             D
//   DATETIME TIMESTAMP                               T
//   BOOLEAN BOOL                                     L
//   BLOB                                             W (DQ-0084 B3)
//   no declared type, NUMERIC/DECIMAL without
//   (p), and anything else                           refused, by name
//
// Header-only and free of sqlite3.h so the rule can be tested on its own.

#include <cctype>
#include <string>
#include <vector>

namespace dottalk::sqlite {

struct X64FieldType {
    char type{'C'};
    int length{0};     // C and N only
    int decimals{0};   // N only
};

struct TypeMapResult {
    bool ok{false};
    X64FieldType field;
    std::string reason;   // why it was refused (ok == false)
};

namespace type_map_detail {

inline std::string upper_squeezed(const std::string& s) {
    std::string out;
    bool space = false;
    for (unsigned char c : s) {
        if (std::isspace(c)) { space = !out.empty(); continue; }
        if (space) { out += ' '; space = false; }
        out += static_cast<char>(std::toupper(c));
    }
    return out;
}

inline bool parse_args(const std::string& inside, std::vector<int>& out) {
    out.clear();
    std::string cur;
    auto flush = [&]() -> bool {
        std::string t;
        for (char c : cur) if (c != ' ') t += c;
        if (t.empty() || t.size() > 6) return false;
        for (char c : t) if (!std::isdigit(static_cast<unsigned char>(c))) return false;
        out.push_back(std::stoi(t));
        cur.clear();
        return true;
    };
    for (char c : inside) {
        if (c == ',') { if (!flush()) return false; }
        else cur += c;
    }
    return flush();
}

inline bool one_of(const std::string& s, std::initializer_list<const char*> names) {
    for (const char* n : names) if (s == n) return true;
    return false;
}

} // namespace type_map_detail

inline TypeMapResult map_sqlite_declared_type(const std::string& declared) {
    using namespace type_map_detail;
    TypeMapResult r;
    const std::string d = upper_squeezed(declared);
    if (d.empty()) {
        r.reason = "no declared type (ruling S-b: no type guessing; declare one or pass a schema)";
        return r;
    }

    std::string base = d;
    std::vector<int> args;
    const auto lp = d.find('(');
    if (lp != std::string::npos) {
        const auto rp = d.find(')', lp);
        if (rp == std::string::npos || rp + 1 != d.size() ||
            !parse_args(d.substr(lp + 1, rp - lp - 1), args)) {
            r.reason = "declared type '" + declared + "' has arguments the rule cannot read";
            return r;
        }
        base = d.substr(0, lp);
        while (!base.empty() && base.back() == ' ') base.pop_back();
    }

    auto ok = [&](char t, int len = 0, int dec = 0) {
        r.ok = true; r.field = X64FieldType{t, len, dec}; return r;
    };

    if (one_of(base, {"INTEGER", "INT", "SMALLINT", "TINYINT", "MEDIUMINT", "INT2"}) && args.empty())
        return ok('I');
    if (one_of(base, {"BIGINT", "INT8", "UNSIGNED BIG INT"}) && args.empty())
        return ok('N', 20, 0);
    if (one_of(base, {"NUMERIC", "DECIMAL"})) {
        if (args.empty()) {
            r.reason = "declared type '" + declared + "' has no (precision, scale); the rule needs them";
            return r;
        }
        const int p = args[0];
        const int s = args.size() > 1 ? args[1] : 0;
        if (args.size() > 2 || p < 1 || s < 0 || s > 15 || s > p || p + 2 > 255) {
            r.reason = "declared type '" + declared + "' is outside N (width up to 255, scale up to 15)";
            return r;
        }
        return ok('N', p + 2, s);
    }
    if (one_of(base, {"REAL", "DOUBLE", "DOUBLE PRECISION", "FLOAT"}))
        return ok('B');
    if (one_of(base, {"CHAR", "VARCHAR", "NCHAR", "NVARCHAR", "CHARACTER",
                      "VARYING CHARACTER", "NATIVE CHARACTER"})) {
        if (args.empty()) return ok('M');
        if (args.size() != 1 || args[0] < 1) {
            r.reason = "declared type '" + declared + "' needs one positive length";
            return r;
        }
        return ok('C', args[0], 0);
    }
    if (one_of(base, {"TEXT", "CLOB"}) && args.empty()) return ok('M');
    if (base == "DATE" && args.empty()) return ok('D');
    if (one_of(base, {"DATETIME", "TIMESTAMP"}) && args.empty()) return ok('T');
    if (one_of(base, {"BOOLEAN", "BOOL"}) && args.empty()) return ok('L');
    // DQ-0084 B3 (ruling B-m): a BLOB column maps to the x64 BLOB field W
    // (an 8-byte object id; the bytes are a Binary object in the .dtx). This
    // lifts S-b for typed BLOB columns; an untyped column stays refused.
    if (base == "BLOB" && args.empty()) return ok('W', 8, 0);
    r.reason = "declared type '" + declared + "' is not in the SQLite type rule";
    return r;
}

// x64 field name for a SQLite column name: kept as is when it is already an
// identifier token ([A-Za-z_][A-Za-z0-9_]*, case kept, as the Chinook mirror
// does); otherwise the IMPORTSQL header rule (import_normalize.hpp
// normalize_field_name: upper case, other bytes to '_', F_ before a digit).
// The original name is always kept as the field's "source_name".
inline bool is_plain_identifier(const std::string& s) {
    if (s.empty() || std::isdigit(static_cast<unsigned char>(s[0]))) return false;
    for (unsigned char c : s)
        if (!std::isalnum(c) && c != '_') return false;
    return true;
}

} // namespace dottalk::sqlite
