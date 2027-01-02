// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: DOT|SORT
// command: SORT
// category: data
// status: supported
// noargs: usage
// effect: create
// mutates: filesystem dbf-output cursor
// usage-access: SORT USAGE
// summary:
//   Create a sorted DBF copy from the current table using expression keys,
//   optional filters, projection fields, deleted-record selection, and UNIQUE.
//
// usage:
//   SORT USAGE
//   SORT TO <outdbf> ON <expr>
//   SORT TO <outdbf> ON <expr> ASC
//   SORT TO <outdbf> ON <expr> DESC
//   SORT TO <outdbf> ON <expr>, <expr>
//   SORT ALL TO <outdbf> ON <expr>
//   SORT DELETED TO <outdbf> ON <expr>
//   SORT OVERWRITE TO <outdbf> ON <expr>
//   SORT TO <outdbf> ON <expr> FOR <expr>
//   SORT TO <outdbf> ON <expr> WHILE <expr>
//   SORT TO <outdbf> ON <expr> FIELDS <fieldlist>
//   SORT TO <outdbf> ON <expr> UNIQUE
//   SORT TO <outdbf> ON <expr> KEY DROP
//   SORT TO <outdbf> ON <expr> WITHOUT RULES
//
// notes:
//   A target table name longer than the build's table-name cap (192 bytes by
//   default, owner ruling 2026-12-15 PT) is refused before anything is written.
//   SORT requires an open table except for SORT USAGE.
//   SORT creates a DBF output file and refuses existing output unless OVERWRITE is supplied.
//   SET FILTER applies, and SET DELETED decides whether deleted records are
//     sorted (they keep their delete mark), as for COUNT, LIST and COPY
//     (DQ-0223, 2026-12-21). ALL is the whole table, as in COUNT ALL.
//   DELETED selects only deleted records, whatever SET DELETED says.
//   DOTTALK_SORT_SHARED_ROWS=0 restores the old rule (SET FILTER ignored,
//     deleted records left out unless ALL or DELETED).
//   ON accepts one or more key expressions.
//   ASC and DESC can be attached to key expressions.
//   FOR and WHILE filter selected records.
//   FIELDS projects selected fields into the output table.
//   FORMAT (AIF-169, 2026-11-29): a VFP or X64 source sorts into its own
//     format, through the same field rules as COPY TO ... AS, so NULLs, the
//     NULL declaration, x64 field lengths over 255 and long names travel.
//     Any other source writes a classic DBF, as before.
//   NULL: a classic output cannot store NULL, so SORT REFUSES while a
//     selected row holds NULL in an output field, naming field and count,
//     before the output file is touched. FIELDS can leave those columns out.
//   UNIQUE suppresses duplicate adjacent key sets after sorting.
//   KEY DROP accepts an output that cannot carry the source's primary key.
//     Without it SORT REFUSES rather than discarding the designation in
//     silence. FIELDS can project the key column away, and UNIQUE suppresses
//     duplicates on the SORT KEYS -- not on the key column -- so a sort keyed
//     elsewhere can leave duplicates beneath a key that claims there are none.
//   SORT scans the source table and writes a new DBF; it does not mutate source table records.
//   OUTPUT FOLDER (2026-12-08): a bare <outdbf> is written beside the open
//     source table, as COPY TO does; a name with a directory is used as given.
//   MEMOS (2026-12-08): the source's memo store (.dtx/.fpt/.dbt) is copied
//     beside the output, so memo fields keep their text.
//   FIELD RULES (AIF-184 P4, 2026-12-08): as COPY TO does, SORT TO carries the
//     source's rule bindings into the destination database's catalog and
//     reports it; an output in no database is REFUSED before it is written
//     unless WITHOUT RULES is given.
//   REQUIRED (AIF-184 RD-h, 2026-12-23): when the rules travel, SORT is refused
//     before anything is written while a row it would write is blank or NULL in
//     a REQUIRED field it keeps. FOR and FIELDS can leave such rows or fields out.
//
// risk:
//   reads_table_records: yes
//   writes_dbf_file: yes
//   overwrites_output_file: only with OVERWRITE
//   mutates_cursor: yes during scan
//   mutates_source_table_data: no
//
// related:
//   INDEX
//   REINDEX
//   COPY TO
//   EXPORT
//

#include "xbase/table_protect.hpp"
#include "cli/bulk_rows.hpp"
#include "cli/cmd_sort.hpp"
#include "common/disk_case.hpp"
#include "xbase/ramfs.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <new>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "xbase.hpp"
#include "xbase/code_page.hpp"
#include "xbase_vfp.hpp"
#include "cli/command_output.hpp"
#include "cli/memo_store_carry.hpp" // the memo store travels with the table
#include "cli/rule_catalog.hpp"       // AIF-184 P4: the rules travel with it too
#include "cli/rule_catalog_write.hpp"
#include "cli/rule_declare.hpp"
#include "cli/field_store_validation.hpp"
#include "xbase_cli.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase/null_carry.hpp"
#include "xbase/rewrite_specs.hpp"
#include "cli/expr/value_eval.hpp"
#include "cli/scan_selector.hpp"   // DQ-0208: the shared row test
#include "filters/filter_registry.hpp"   // DQ-0223: SET FILTER + SET DELETED
#include "cli/expr/glue_xbase.hpp"
#include "cli/expr/ast.hpp"

namespace {

// -------------------- tiny text helpers --------------------

static inline std::string ltrim(std::string s) {
    size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    return s.substr(i);
}
static inline std::string rtrim(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}
static inline std::string trim(std::string s) { return rtrim(ltrim(std::move(s))); }
static inline std::string up(std::string s) {
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}
static inline bool is_ident_start(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
}
static inline bool is_ident_char(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}
static inline bool is_simple_ident(const std::string& s) {
    if (s.empty()) return false;
    if (!is_ident_start(s[0])) return false;
    for (size_t i = 1; i < s.size(); ++i) if (!is_ident_char(s[i])) return false;
    return true;
}
static inline std::string rtrim_spaces(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

static std::string strip_outer_quotes(std::string s) {
    s = trim(std::move(s));
    if (s.size() >= 2) {
        const char q = s.front();
        if ((q == '"' || q == '\'') && s.back() == q) return s.substr(1, s.size() - 2);
    }
    return s;
}

// -------------------- ON list splitting (commas at top-level only) --------------------

static std::vector<std::string> split_commas_top_level(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;

    bool in_sq = false;
    bool in_dq = false;
    int  depth = 0;

    for (size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];

        if (c == '\'' && !in_dq) in_sq = !in_sq;
        else if (c == '"' && !in_sq) in_dq = !in_dq;

        if (!in_sq && !in_dq) {
            if (c == '(') depth++;
            else if (c == ')' && depth > 0) depth--;
            else if (c == ',' && depth == 0) {
                out.push_back(trim(cur));
                cur.clear();
                continue;
            }
        }
        cur.push_back(c);
    }
    if (!trim(cur).empty()) out.push_back(trim(cur));
    return out;
}

static std::pair<std::string, bool> strip_trailing_dir(const std::string& expr) {
    std::string s = trim(expr);

    bool in_sq = false, in_dq = false;
    size_t i = s.size();
    while (i > 0) {
        const char c = s[i - 1];
        if (c == '\'' && !in_dq) in_sq = !in_sq;
        else if (c == '"' && !in_sq) in_dq = !in_dq;

        if (!in_sq && !in_dq && std::isspace(static_cast<unsigned char>(c))) break;
        --i;
    }

    if (i == 0) return {s, false};
    const std::string last = up(trim(s.substr(i)));
    if (last == "ASC" || last == "DESC") {
        std::string base = trim(s.substr(0, i));
        return {base, (last == "DESC")};
    }
    return {s, false};
}

// -------------------- clause splitting (FOR/WHILE/FIELDS/UNIQUE) --------------------

struct ClauseSpans {
    std::string on_list;
    std::string for_expr;
    std::string while_expr;
    std::string fields_list;
    std::string key_clause;   // raw text after KEY; must be DROP
    bool unique{false};
};

static bool is_word_boundary(char c) {
    return std::isspace(static_cast<unsigned char>(c)) || c == '\0';
}

static size_t find_keyword_outside_quotes_ci(const std::string& hay,
                                            size_t start,
                                            const std::string& kw_upper) {
    bool in_sq = false;
    bool in_dq = false;

    for (size_t i = start; i < hay.size(); ++i) {
        const char c = hay[i];

        if (c == '\'' && !in_dq) in_sq = !in_sq;
        else if (c == '"' && !in_sq) in_dq = !in_dq;

        if (in_sq || in_dq) continue;

        if (i == 0 || std::isspace(static_cast<unsigned char>(hay[i - 1]))) {
            size_t j = 0;
            for (; j < kw_upper.size() && i + j < hay.size(); ++j) {
                const char a = static_cast<char>(std::toupper(static_cast<unsigned char>(hay[i + j])));
                if (a != kw_upper[j]) break;
            }
            if (j == kw_upper.size()) {
                const char after = (i + j < hay.size()) ? hay[i + j] : '\0';
                if (is_word_boundary(after)) return i;
            }
        }
    }
    return std::string::npos;
}

static ClauseSpans split_on_and_clauses(const std::string& tail_after_on) {
    ClauseSpans cs;
    const std::string s = trim(tail_after_on);

    size_t pos_for    = find_keyword_outside_quotes_ci(s, 0, "FOR");
    size_t pos_while  = find_keyword_outside_quotes_ci(s, 0, "WHILE");
    size_t pos_fields = find_keyword_outside_quotes_ci(s, 0, "FIELDS");
    size_t pos_unique = find_keyword_outside_quotes_ci(s, 0, "UNIQUE");
    size_t pos_key    = find_keyword_outside_quotes_ci(s, 0, "KEY");

    auto minpos = [](size_t a, size_t b) {
        if (a == std::string::npos) return b;
        if (b == std::string::npos) return a;
        return (a < b) ? a : b;
    };

    size_t first = std::string::npos;
    first = minpos(first, pos_for);
    first = minpos(first, pos_while);
    first = minpos(first, pos_fields);
    first = minpos(first, pos_unique);
    first = minpos(first, pos_key);

    if (first == std::string::npos) {
        cs.on_list = trim(s);
        return cs;
    }

    cs.on_list = trim(s.substr(0, first));

    size_t cur = first;
    while (cur != std::string::npos && cur < s.size()) {
        auto starts_kw = [&](const char* kw) {
            const std::string K = kw;
            if (cur + K.size() > s.size()) return false;
            for (size_t i = 0; i < K.size(); ++i) {
                if (std::toupper(static_cast<unsigned char>(s[cur + i])) != K[i]) return false;
            }
            const char after = (cur + K.size() < s.size()) ? s[cur + K.size()] : '\0';
            return is_word_boundary(after);
        };

        auto next_any = [&](size_t from) {
            size_t nf = find_keyword_outside_quotes_ci(s, from, "FOR");
            size_t nw = find_keyword_outside_quotes_ci(s, from, "WHILE");
            size_t nfi = find_keyword_outside_quotes_ci(s, from, "FIELDS");
            size_t nu = find_keyword_outside_quotes_ci(s, from, "UNIQUE");
            size_t nk = find_keyword_outside_quotes_ci(s, from, "KEY");
            size_t n = std::string::npos;
            n = minpos(n, nf);
            n = minpos(n, nw);
            n = minpos(n, nfi);
            n = minpos(n, nu);
            n = minpos(n, nk);
            return n;
        };

        if (starts_kw("KEY")) {
            // Span-taking, not boolean: the word after KEY is the disposition,
            // and it is captured raw so the CALLER can reject an unknown one
            // with a usage message. Swallowing it here would make a typo look
            // like a key that travelled.
            cur += 3;
            size_t next = next_any(cur);
            cs.key_clause = trim((next == std::string::npos) ? s.substr(cur) : s.substr(cur, next - cur));
            cur = next;
            continue;
        } else if (starts_kw("UNIQUE")) {
            cs.unique = true;
            cur += 6;
            cur = next_any(cur);
            continue;
        } else if (starts_kw("FOR")) {
            cur += 3;
            size_t next = next_any(cur);
            cs.for_expr = trim((next == std::string::npos) ? s.substr(cur) : s.substr(cur, next - cur));
            cur = next;
            continue;
        } else if (starts_kw("WHILE")) {
            cur += 5;
            size_t next = next_any(cur);
            cs.while_expr = trim((next == std::string::npos) ? s.substr(cur) : s.substr(cur, next - cur));
            cur = next;
            continue;
        } else if (starts_kw("FIELDS")) {
            cur += 6;
            size_t next = next_any(cur);
            cs.fields_list = trim((next == std::string::npos) ? s.substr(cur) : s.substr(cur, next - cur));
            cur = next;
            continue;
        } else {
            break;
        }
    }

    return cs;
}

// -------------------- field resolution / typed compare --------------------

static int resolve_field_ci(const std::vector<xbase::FieldDef>& F, const std::string& name_in) {
    const std::string want = up(trim(name_in));
    for (int i = 0; i < static_cast<int>(F.size()); ++i) {
        if (up(trim(F[static_cast<size_t>(i)].name)) == want) return i;
    }
    return -1;
}

static double parse_number_or0(std::string s) {
    s = trim(std::move(s));
    if (s.empty()) return 0.0;
    try {
        size_t pos = 0;
        double v = std::stod(s, &pos);
        (void)pos;
        return v;
    } catch (...) {
        return 0.0;
    }
}

static std::int64_t parse_date_yyyymmdd_or0(std::string s) {
    s = trim(std::move(s));
    if (s.size() != 8) return 0;
    std::int64_t v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return 0;
        v = (v * 10) + (c - '0');
    }
    return v;
}

static bool parse_logical(std::string s) {
    s = trim(up(std::move(s)));
    if (s.empty()) return false;
    if (s == ".T." || s == "T" || s == "Y" || s == "1") return true;
    return false;
}

static int cmp_string_ci(const std::string& a, const std::string& b) {
    const size_t na = a.size(), nb = b.size();
    const size_t n = (na < nb) ? na : nb;
    for (size_t i = 0; i < n; ++i) {
        const int ua = std::toupper(static_cast<unsigned char>(a[i]));
        const int ub = std::toupper(static_cast<unsigned char>(b[i]));
        if (ua < ub) return -1;
        if (ua > ub) return  1;
    }
    if (na < nb) return -1;
    if (na > nb) return  1;
    return 0;
}

enum class KeyKind { None, Number, String, Bool, Date };

struct KeyValue {
    KeyKind kind{KeyKind::None};
    std::variant<std::monostate, double, std::string, bool, std::int64_t> v;
};

static int cmp_keyvalue(const KeyValue& a, const KeyValue& b) {
    if (a.kind != b.kind) {
        // Deterministic ordering by kind
        return (static_cast<int>(a.kind) < static_cast<int>(b.kind)) ? -1 : 1;
    }

    switch (a.kind) {
        case KeyKind::None:   return 0;
        case KeyKind::Bool: {
            const bool ba = std::get<bool>(a.v);
            const bool bb = std::get<bool>(b.v);
            if (ba == bb) return 0;
            return ba ? 1 : -1;
        }
        case KeyKind::Number: {
            const double da = std::get<double>(a.v);
            const double db = std::get<double>(b.v);
            if (da < db) return -1;
            if (da > db) return  1;
            return 0;
        }
        case KeyKind::Date: {
            const auto ia = std::get<std::int64_t>(a.v);
            const auto ib = std::get<std::int64_t>(b.v);
            if (ia < ib) return -1;
            if (ia > ib) return  1;
            return 0;
        }
        case KeyKind::String: {
            const auto& sa = std::get<std::string>(a.v);
            const auto& sb = std::get<std::string>(b.v);
            return cmp_string_ci(sa, sb);
        }
    }
    return 0;
}

// -------------------- DBF writer helper --------------------

// AIF-169 (2026-11-29): which format SORT writes. A VFP or X64 source gets
// its own format back through dbf_create (the COPY TO ... AS path), so NULL,
// long x64 fields and long names survive. Every other source keeps the
// classic writer below, byte for byte as before.
static bool sort_keeps_source_format(const xbase::DbArea& A,
                                     xbase::dbf_create::Flavor& flavor_out) {
    switch (A.versionByte()) {
    case 0x30:
    case 0x31:
    case 0x32:
        flavor_out = xbase::dbf_create::Flavor::VFP;
        return true;
    case 0x64:
        flavor_out = xbase::dbf_create::Flavor::X64;
        return true;
    default:
        return false;
    }
}

static void create_empty_dbf_like(const std::filesystem::path& out_path,
                                  const std::vector<xbase::FieldDef>& fields) {
    using namespace xbase;

    std::uint32_t cpr_wide = 1; // delete flag
    for (const auto& f : fields) {
        if (f.length == 0) {
            throw std::runtime_error("SORT: output field has zero length: " + trim(f.name));
        }
        if (f.length > 255u) {
            throw std::runtime_error(
                "SORT: classic DBF output cannot write extended X64 field length > 255: " +
                trim(f.name));
        }
        cpr_wide += f.length;
    }

    if (cpr_wide > static_cast<std::uint32_t>(std::numeric_limits<std::int16_t>::max())) {
        throw std::runtime_error("SORT: output record length exceeds classic DBF header limit.");
    }

    const int16_t cpr = static_cast<int16_t>(cpr_wide);

    const std::uint32_t data_start_wide =
        static_cast<std::uint32_t>(sizeof(HeaderRec) + (fields.size() * sizeof(FieldRec)) + 1);

    if (data_start_wide > static_cast<std::uint32_t>(std::numeric_limits<std::int16_t>::max())) {
        throw std::runtime_error("SORT: output header length exceeds classic DBF header limit.");
    }

    const int16_t data_start = static_cast<int16_t>(data_start_wide);

    HeaderRec hdr{};
    hdr.version = 0x03; // dBase III
    {
        std::time_t t = std::time(nullptr);
        std::tm tm{};
#if defined(_WIN32)
        localtime_s(&tm, &t);
#else
        tm = *std::localtime(&t);
#endif
        hdr.last_updated[0] = static_cast<uint8_t>(tm.tm_year);
        hdr.last_updated[1] = static_cast<uint8_t>(tm.tm_mon + 1);
        hdr.last_updated[2] = static_cast<uint8_t>(tm.tm_mday);
    }

    hdr.num_of_recs = 0;
    hdr.data_start  = data_start;
    hdr.cpr         = cpr;

    std::vector<FieldRec> frecs(fields.size());
    std::memset(frecs.data(), 0, frecs.size() * sizeof(FieldRec));

    for (size_t i = 0; i < fields.size(); ++i) {
        FieldRec fr{};
        std::memset(&fr, 0, sizeof(fr));

        std::string nm = trim(fields[i].name);
        if (nm.size() > 10) nm.resize(10);
        std::memcpy(fr.field_name, nm.c_str(), nm.size());
        fr.field_name[nm.size()] = '\0';

        fr.field_type         = fields[i].type;
        fr.field_data_address = 0;
        fr.field_length       = static_cast<std::uint8_t>(fields[i].length);
        fr.decimal_places     = fields[i].decimals;

        frecs[i] = fr;
    }

    std::ofstream out(out_path, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("SORT: cannot create output file: " + out_path.string());

    // Generated little-endian codecs (AIF-186 M-b), not raw struct bytes.
    xbase::disk::write(out, hdr);
    for (const FieldRec& fr : frecs) xbase::disk::write(out, fr);

    const char term = static_cast<char>(HEADER_TERM_BYTE);
    out.write(&term, 1);

    const char eof = 0x1A;
    out.write(&eof, 1);

    out.flush();
    if (!out) throw std::runtime_error("SORT: failed writing DBF header: " + out_path.string());
}

static std::vector<int> parse_fields_list(const std::vector<xbase::FieldDef>& F, const std::string& fields_list) {
    std::vector<int> idx0;
    const auto parts = split_commas_top_level(fields_list);
    for (const auto& p0 : parts) {
        const std::string p = trim(p0);
        if (p.empty()) continue;
        const int i0 = resolve_field_ci(F, p);
        if (i0 < 0) throw std::runtime_error("SORT: unknown field in FIELDS list: " + p);
        idx0.push_back(i0);
    }
    return idx0;
}

struct KeySpec {
    std::string expr_text;
    bool desc{false};

    bool field_only{false};
    int  field_idx0{-1};
    char field_type{'C'};

    std::unique_ptr<dottalk::expr::Expr> compiled; // compile_where output (moved program)
};

static KeyValue eval_key(xbase::DbArea& A, [[maybe_unused]] const std::vector<xbase::FieldDef>& F, KeySpec& ks) {
    // Field-only => typed by DBF field type
    if (ks.field_only && ks.field_idx0 >= 0) {
        const std::string raw = rtrim_spaces(A.get(ks.field_idx0 + 1));
        switch (ks.field_type) {
            case 'N': case 'F': {
                return {KeyKind::Number, parse_number_or0(raw)};
            }
            case 'D': {
                return {KeyKind::Date, parse_date_yyyymmdd_or0(raw)};
            }
            case 'L': {
                return {KeyKind::Bool, parse_logical(raw)};
            }
            default: {
                return {KeyKind::String, raw};
            }
        }
    }

    // Compiled program => typed result
    if (ks.compiled) {
        auto rv = dottalk::expr::glue::make_record_view(A);
        const auto ev = dottalk::expr::eval_compiled_program(ks.compiled.get(), rv);
        if (ev.kind == dottalk::expr::EvalValue::K_Number) return {KeyKind::Number, ev.number};
        if (ev.kind == dottalk::expr::EvalValue::K_Bool)   return {KeyKind::Bool, ev.tf};
        if (ev.kind == dottalk::expr::EvalValue::K_String) return {KeyKind::String, ev.text};
        return {KeyKind::None, std::monostate{}};
    }

    // Fallback: string value-expr subset
    std::string out;
    if (dottalk::expr::eval_string_value_expr(A, ks.expr_text, out)) {
        return {KeyKind::String, out};
    }
    return {KeyKind::None, std::monostate{}};
}

struct RowKey {
    std::uint64_t recno{0};
    bool    deleted{false};
    std::vector<KeyValue> keys;
};

static bool keys_equal(const std::vector<KeyValue>& a, const std::vector<KeyValue>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (cmp_keyvalue(a[i], b[i]) != 0) return false;
    }
    return true;
}


static bool is_sort_usage_request(const std::string& raw)
{
    std::string t = up(trim(raw));
    if (t.rfind("SORT ", 0) == 0) {
        t = up(trim(t.substr(5)));
    }
    return t == "USAGE" || t == "HELP" || t == "?";
}

static void usage_sort() {
    ::cli::cmdout::print_message(dottalk::helpdata::MessageId::SortUsageText);
}

} // namespace

void cmd_SORT(xbase::DbArea& A, std::istringstream& in) {
    std::string rest;
    std::getline(in, rest);
    rest = trim(rest);

    if (is_sort_usage_request(rest)) {
        usage_sort();
        return;
    }

    if (!A.isOpen()) {
        ::cli::cmdout::print_prefixed_message("SORT", dottalk::helpdata::MessageId::SortNoTableOpenText);
        return;
    }

    if (rest.empty()) { usage_sort(); return; }

    bool include_deleted = false;
    bool only_deleted    = false;
    bool overwrite       = false;

    // WITHOUT RULES -- AIF-184 P4: accept that the field rules do not travel.
    // Taken out first, wherever it stands, so no clause parser sees it.
    bool without_rules   = false;
    for (std::size_t w = find_keyword_outside_quotes_ci(rest, 0, "WITHOUT"); w != std::string::npos;
         w = find_keyword_outside_quotes_ci(rest, w + 1, "WITHOUT")) {
        std::size_t r = w + 7;
        while (r < rest.size() && std::isspace(static_cast<unsigned char>(rest[r]))) ++r;
        if (find_keyword_outside_quotes_ci(rest, r, "RULES") == r) {
            rest = trim(rest.substr(0, w) + " " + rest.substr(r + 5));
            without_rules = true;
            break;
        }
    }

    // Front options
    {
        std::istringstream iss(rest);
        std::string t;
        std::vector<std::string> tokens;
        while (iss >> t) tokens.push_back(t);

        size_t i = 0;
        while (i < tokens.size()) {
            const std::string u = up(tokens[i]);
            if (u == "ALL") { include_deleted = true; only_deleted = false; ++i; continue; }
            if (u == "DELETED") { only_deleted = true; include_deleted = true; ++i; continue; }
            if (u == "OVERWRITE") { overwrite = true; ++i; continue; }
            break;
        }

        std::ostringstream oss;
        for (size_t j = i; j < tokens.size(); ++j) {
            if (j > i) oss << ' ';
            oss << tokens[j];
        }
        rest = trim(oss.str());
    }

    // Find TO and ON
    const size_t pos_to = find_keyword_outside_quotes_ci(rest, 0, "TO");
    const size_t pos_on = find_keyword_outside_quotes_ci(rest, 0, "ON");
    if (pos_to == std::string::npos || pos_on == std::string::npos) { usage_sort(); return; }

    std::string out_name;
    std::string on_and_tail;

    if (pos_to < pos_on) {
        out_name = trim(rest.substr(pos_to + 2, pos_on - (pos_to + 2)));
        on_and_tail = trim(rest.substr(pos_on + 2));
    } else {
        on_and_tail = trim(rest.substr(pos_on + 2, pos_to - (pos_on + 2)));
        out_name = trim(rest.substr(pos_to + 2));
    }

    out_name = trim(out_name);
    if (out_name.empty()) {
        ::cli::cmdout::print_prefixed_message("SORT", dottalk::helpdata::MessageId::SortMissingOutputText);
        return;
    }

    ClauseSpans clauses = split_on_and_clauses(on_and_tail);

    // KEY takes exactly one disposition and DROP is the only one spelled today.
    // An unknown word is a usage error rather than a silent no-op: "KEY DORP"
    // must not read as a key that travelled.
    bool key_drop = false;
    if (!clauses.key_clause.empty()) {
        std::string kd = up(trim(clauses.key_clause));
        if (kd != "DROP") {
            ::cli::cmdout::print_prefixed_message(
                "SORT", dottalk::helpdata::MessageId::SortErrorDetailText,
                {{"detail", "KEY expects DROP, got '" + clauses.key_clause + "'"}});
            return;
        }
        key_drop = true;
    }
    if (trim(clauses.on_list).empty()) {
        ::cli::cmdout::print_prefixed_message("SORT", dottalk::helpdata::MessageId::SortMissingOnKeysText);
        return;
    }

    const auto& F = A.fields();

    // Projection
    std::vector<int> proj_in_idx0;
    if (!clauses.fields_list.empty()) {
        try { proj_in_idx0 = parse_fields_list(F, clauses.fields_list); }
        catch (const std::exception& e) { ::cli::cmdout::print_message(dottalk::helpdata::MessageId::SortErrorDetailText, {{"detail", e.what()}}); return; }
    }

    // Parse key specs
    std::vector<KeySpec> keys;
    {
        const auto parts = split_commas_top_level(clauses.on_list);
        for (const auto& p0 : parts) {
            const auto [base0, is_desc] = strip_trailing_dir(p0);
            std::string expr = trim(strip_outer_quotes(base0));
            if (expr.empty()) continue;

            KeySpec ks{};
            ks.expr_text = expr;
            ks.desc = is_desc;

            if (is_simple_ident(expr)) {
                const int idx0 = resolve_field_ci(F, expr);
                if (idx0 >= 0) {
                    ks.field_only = true;
                    ks.field_idx0 = idx0;
                    ks.field_type = F[static_cast<size_t>(idx0)].type;
                }
            }

            // If not field-only, try compile_where once and hold the program
            if (!ks.field_only) {
                std::string err;
                if (dottalk::expr::compile_where_program(expr, ks.compiled, &err)) {
                    // ok
                } else {
                    // leave ks.compiled empty; fallback will be value-expr string
                }
            }

            keys.push_back(std::move(ks));
        }
    }

    if (keys.empty()) {
        ::cli::cmdout::print_prefixed_message("SORT", dottalk::helpdata::MessageId::SortNoUsableKeysText);
        return;
    }

    // FOR / WHILE: the shared row test (DQ-0208, 2026-12-21 PT, one selection
    // path). Compiled once, evaluated per record with the predicate COUNT uses
    // (the R5 NULL rule included).
    //
    // Row visibility (DQ-0223, owner card 2026-12-21 11:53 AM PT "Adopt the
    // shared rules"): SORT now uses the gate COUNT, LIST and COPY use
    // (filter::visible): SET FILTER applies, and without ALL or DELETED the
    // session's SET DELETED decides whether deleted rows are sorted (they keep
    // their delete mark in the output). ALL is a scope, as in COUNT ALL, so
    // SET DELETED still decides; DELETED (deleted rows only) is the explicit
    // clause that beats it. Before this, SORT ignored SET FILTER, always left
    // deleted rows out, and ALL meant "include deleted rows".
    // DOTTALK_SORT_SHARED_ROWS=0 keeps the old rule.
    const bool shared_rows = [] {
        const char* v = std::getenv("DOTTALK_SORT_SHARED_ROWS");
        return !(v && std::string(v) == "0");
    }();
    bool have_for = !trim(clauses.for_expr).empty();
    bool have_while = !trim(clauses.while_expr).empty();

    std::unique_ptr<cli::scan::RowMatcher> match_for;
    std::unique_ptr<cli::scan::RowMatcher> match_while;
    try {
        if (have_for) match_for = std::make_unique<cli::scan::RowMatcher>(A, clauses.for_expr);
        if (have_while) match_while = std::make_unique<cli::scan::RowMatcher>(A, clauses.while_expr);
    } catch (const std::exception&) {
        // A name the table does not have: no row could be evaluated, which
        // SORT has always reported as an evaluation failure.
        ::cli::cmdout::print_prefixed_message("SORT",
            have_for && !match_for ? dottalk::helpdata::MessageId::SortForEvalFailedText
                                   : dottalk::helpdata::MessageId::SortWhileEvalFailedText);
        return;
    }

    // SET OPTIMIZE REPORT (DQ-0212): one line after SORT's own output.
    cli::scan::PlanLineAtExit plan_line;
    if (match_for || match_while) {
        plan_line = cli::scan::PlanLineAtExit(
            std::string("SORT") + (match_for ? " FOR" : "") + (match_while ? " WHILE" : ""),
            "row-at-a-time (SORT reads the rows in physical order; WHILE stops the walk)",
            [&match_for, &match_while] {
                std::string t;
                if (match_for) t = "FOR " + match_for->plan_text();
                if (match_while) t += (t.empty() ? "" : "; ") + std::string("WHILE ") + match_while->plan_text();
                return t;
            });
    }

    auto eval_filter = [&](const std::unique_ptr<cli::scan::RowMatcher>& m, bool& ok) -> bool {
        ok = true;
        if (!m) return true;
        const std::uint64_t before = m->eval_error_rows();
        const bool r = m->test(A);
        if (m->eval_error_rows() != before) { ok = false; return false; }
        return r;
    };

    // Output schema: full or projection
    std::vector<xbase::FieldDef> out_fields;
    std::vector<int> in_idx0_for_out;

    if (proj_in_idx0.empty()) {
        out_fields = F;
        in_idx0_for_out.resize(static_cast<size_t>(F.size()));
        for (int i = 0; i < static_cast<int>(F.size()); ++i) in_idx0_for_out[static_cast<size_t>(i)] = i;
    } else {
        out_fields.reserve(proj_in_idx0.size());
        in_idx0_for_out.reserve(proj_in_idx0.size());
        for (int idx0 : proj_in_idx0) {
            out_fields.push_back(F[static_cast<size_t>(idx0)]);
            in_idx0_for_out.push_back(idx0);
        }
    }

    // Scan + build keys (before the output exists: AIF-169 P2 may refuse)
    const std::uint64_t total = A.recCount64();
    std::vector<RowKey> rows;
    // A guess, not a need: FOR and WHILE may keep a few rows of a huge table.
    rows.reserve(static_cast<size_t>(std::min<std::uint64_t>(total, 1u << 20)));

    std::uint64_t scanned = 0;
    std::uint64_t kept    = 0;
    std::vector<std::uint64_t> null_cells(in_idx0_for_out.size(), 0);
    // 2026-12-08: the first kept N/F cell the output field cannot hold.
    // Output widths equal input widths, so only a foreign bad cell trips it.
    std::string bad_numeric;

    for (std::uint64_t rec = 1; rec <= total; ++rec) {
        if (!A.gotoRec64(rec)) continue;
        (void)A.readCurrent();
        ++scanned;

        const bool del = A.isDeleted();
        if (shared_rows) {
            // ALL is a scope here, as in COUNT ALL and FoxPro: SET DELETED
            // still decides. Only DELETED (deleted rows only) is an explicit
            // clause that beats it.
            const auto policy = only_deleted ? filter::DeletedPolicy::CallerHandles
                                             : filter::DeletedPolicy::SessionDefault;
            if (!filter::visible(&A, nullptr, policy)) continue;
            if (only_deleted && !del) continue;
        } else {
            if (!include_deleted && del) continue;
            if (only_deleted && !del) continue;
        }

        bool ok = true;

        // WHILE: stop scanning at first false
        if (have_while) {
            const bool wb = eval_filter(match_while, ok);
            if (!ok) { ::cli::cmdout::print_prefixed_message("SORT", dottalk::helpdata::MessageId::SortWhileEvalFailedText); return; }
            if (!wb) break;
        }

        // FOR: include only when true
        if (have_for) {
            const bool fb = eval_filter(match_for, ok);
            if (!ok) { ::cli::cmdout::print_prefixed_message("SORT", dottalk::helpdata::MessageId::SortForEvalFailedText); return; }
            if (!fb) continue;
        }

        // The keys of every kept row stay in memory until the sort.
        try {
            RowKey rk{};
            rk.recno   = rec;
            rk.deleted = del;
            rk.keys.reserve(keys.size());

            for (auto& ks : keys) rk.keys.push_back(eval_key(A, F, ks));

            rows.push_back(std::move(rk));
        } catch (const std::bad_alloc&) {
            const std::uint64_t held = rows.size();
            std::vector<RowKey>().swap(rows);
            ::cli::cmdout::print_message(
                dottalk::helpdata::MessageId::SortErrorDetailText,
                {{"detail", "SORT refused -- not enough memory for the sort keys; it ran out after " +
                            std::to_string(held) + " rows. Nothing was written. Choose fewer rows with FOR."}});
            return;
        }
        ++kept;

        // AIF-169 P2: count the NULL cells this row would carry into the
        // output. SORT writes a classic DBF header, which cannot declare NULL.
        for (std::size_t k = 0; k < in_idx0_for_out.size(); ++k) {
            const int f1 = in_idx0_for_out[k] + 1;
            if (A.fieldIsNullable(f1) && A.fieldIsNullFromBuffer(f1)) ++null_cells[k];
        }

        if (bad_numeric.empty()) {
            for (int idx0 : in_idx0_for_out) {
                const auto& fd = F[static_cast<std::size_t>(idx0)];
                const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(fd.type)));
                if (t != 'N' && t != 'F') continue;
                if (A.fieldIsNullable(idx0 + 1) && A.fieldIsNullFromBuffer(idx0 + 1)) continue;
                const std::string v = A.get(idx0 + 1);
                std::string why;
                if (dottalk::fieldstore::numeric_cell_copyable(
                        v, t, static_cast<int>(fd.length), static_cast<int>(fd.decimals), why))
                    continue;
                bad_numeric = "record " + std::to_string(rec) + ", field " + trim(fd.name) +
                              ": " + why + ": \"" + v + "\"";
                break;
            }
        }
    }

    // 2026-12-08: a numeric cell the output cannot hold refuses the whole
    // SORT before the output is touched (VFP stops with a numeric overflow;
    // this stops before writing anything at all).
    if (!bad_numeric.empty()) {
        ::cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SortErrorDetailText,
            {{"detail", "SORT refused -- " + bad_numeric + ". Nothing was written."}});
        return;
    }

    // Output format. A VFP or X64 source keeps its format, so its NULLs
    // travel (AIF-169, 2026-11-29); any other source writes classic DBF.
    xbase::dbf_create::Flavor keep_flavor = xbase::dbf_create::Flavor::MSDOS;
    const bool keep_format = sort_keeps_source_format(A, keep_flavor);
    std::vector<xbase::dbf_create::FieldSpec> keep_specs;
    if (keep_format) {
        std::vector<int> fields1;
        fields1.reserve(in_idx0_for_out.size());
        for (int idx0 : in_idx0_for_out) fields1.push_back(idx0 + 1);
        std::vector<std::string> warnings;
        std::string err;
        if (!xbase::rewrite_specs::build_field_specs("SORT", A, fields1, keep_flavor,
                                                     keep_specs, warnings, err)) {
            ::cli::cmdout::print_message(dottalk::helpdata::MessageId::SortErrorDetailText,
                                         {{"detail", err}});
            return;
        }
        for (const auto& w : warnings) ::cli::cmdout::print_line(w);
    }

    // AIF-169 P2 (owner card 2026-11-29): a NULL the output cannot store
    // REFUSES, naming field and count, before the output is touched -- an
    // existing output file is not removed, even with OVERWRITE. Until this
    // SORT wrote every NULL as a blank and said nothing. Since SORT keeps a
    // VFP or X64 source's format, this only fires for an output that cannot
    // declare NULL.
    if (!keep_format) {
        std::string named;
        for (std::size_t k = 0; k < null_cells.size(); ++k) {
            if (null_cells[k] == 0) continue;
            if (!named.empty()) named += ", ";
            named += trim(out_fields[k].name) + " (" + std::to_string(null_cells[k]) +
                     (null_cells[k] == 1 ? " NULL cell)" : " NULL cells)");
        }
        if (!named.empty()) {
            ::cli::cmdout::print_message(
                dottalk::helpdata::MessageId::SortErrorDetailText,
                {{"detail", "SORT refused -- " + named +
                            ": the sorted output cannot store NULL. Nothing was "
                            "written. REPLACE the NULLs with a value, or leave "
                            "those fields out with FIELDS."}});
            return;
        }
    }


    // WHERE THE OUTPUT GOES (2026-12-08). A bare name goes BESIDE THE OPEN
    // SOURCE TABLE, the rule COPY TO follows (resolve_dst_for_copy_to in
    // cmd_copy.cpp); a name with a directory is honoured as written. Until
    // 2026-12-08 a bare name went to the process working directory -- the
    // data root, not the DBF folder -- so `SORT TO BOMS ON ID` reported
    // "-> BOMS.dbf" and the next `USE BOMS` could not find it (measured,
    // TABLE_FILE_SET_BOM_SCOPING_V1.md, M5).
    std::filesystem::path out_path = xbase::dbNameWithExt(out_name);
    {
        const std::filesystem::path given(out_name);
        const bool has_dir = given.has_parent_path() && !given.parent_path().empty() &&
                             given.parent_path().string() != ".";
        const std::filesystem::path src_dir = std::filesystem::path(A.filename()).parent_path();
        if (!has_dir && !src_dir.empty()) out_path = src_dir / out_path.filename();
    }
    // On-disk spelling before the exists/OVERWRITE check, so SORT TO a name
    // that differs only by case sees the table that is there (disk_case.hpp).
    if (!xbase::ramfs::is_virtual(out_path.string()))
        out_path = dottalk::diskcase::on_disk(out_path);
    // AIF-184 P4: an output out of every database would leave the field rules
    // behind -- refused before anything is written, unless WITHOUT RULES.
    if (!without_rules && dottalk::constraints::rules::write::copy_would_drop_rules(
            dottalk::constraints::rules::table_name_for_area(A),
            dottalk::constraints::rules::table_dir_for_area(A), out_path.parent_path().string())) {
        ::cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SortErrorDetailText,
            {{"detail", "SORT refused -- " + out_path.string() +
                        " sits in no database, so the table's field rules would not travel. "
                        "Nothing was written. Add WITHOUT RULES to sort the data alone."}});
        return;
    }
    // RD-h: the rules travel, so the rows must keep the REQUIRED ones.
    if (!without_rules) {
        std::vector<int> kept1;
        for (int idx0 : in_idx0_for_out) kept1.push_back(idx0 + 1);
        dottalk::constraints::rules::declare::CopyCheck check(A, out_path.parent_path().string(), kept1);
        if (check.any())
            for (const auto& rk : rows)
                if (A.gotoRec64(rk.recno) && A.readCurrent()) check.row(A, rk.recno);
        if (const std::string why = check.refusal(); !why.empty()) {
            ::cli::cmdout::print_message(
                dottalk::helpdata::MessageId::SortErrorDetailText,
                {{"detail", "SORT refused -- " + why +
                            ". Nothing was written. Give them a value first, leave them out with FOR, "
                            "or add WITHOUT RULES to sort the data alone."}});
            return;
        }
    }
    if (std::filesystem::exists(out_path)) {
        if (!overwrite) {
            ::cli::cmdout::print_prefixed_message("SORT", dottalk::helpdata::MessageId::SortOutputExistsText, {{"path", out_path.string()}});
            return;
        }
        if (std::string why; !xbase::protect::may_overwrite(out_path, why)) {
            ::cli::cmdout::print_line("SORT: refused -- " + why);
            return;
        }
        std::error_code ec;
        std::filesystem::remove(out_path, ec);
        if (ec) {
            ::cli::cmdout::print_prefixed_message("SORT", dottalk::helpdata::MessageId::SortCannotOverwriteText, {{"path", out_path.string()}});
            return;
        }
    }

    try {
        if (keep_format) {
            std::string err;
            if (!xbase::dbf_create::create_dbf(out_path.string(), keep_specs, keep_flavor, err)) {
                throw std::runtime_error(err.empty() ? "SORT: cannot create output file: " +
                                                           out_path.string()
                                                     : "SORT: " + err);
            }
        } else {
            create_empty_dbf_like(out_path, out_fields);
        }
        // The rows keep their stored bytes, so the output names the source's
        // code page (DQ-0243).
        std::string page_err;
        if (!xbase::codepage::carry(A.filename(), out_path.string(), page_err))
            throw std::runtime_error("SORT: " + page_err);
    } catch (const std::exception& e) {
        ::cli::cmdout::print_message(dottalk::helpdata::MessageId::SortErrorDetailText, {{"detail", e.what()}});
        return;
    }

    // Sort (stable)
    std::stable_sort(rows.begin(), rows.end(),
        [&](const RowKey& a, const RowKey& b) {
            for (size_t i = 0; i < keys.size(); ++i) {
                const int cmp = cmp_keyvalue(a.keys[i], b.keys[i]);
                if (cmp == 0) continue;
                return keys[i].desc ? (cmp > 0) : (cmp < 0);
            }
            return a.recno < b.recno;
        });

    // Write output, optionally UNIQUE
    try {
        xbase::DbArea out;
        out.open(out_path.string());

        const bool unique = clauses.unique;

        bool have_last = false;
        std::vector<KeyValue> last_keys;

        std::uint64_t written = 0;
        std::uint64_t skipped_dupes = 0;

        // BULK-WRITE LANE PR 3 (owner rulings B-a..B-g, 2026-12-14 PT): the
        // sorted rows go through the one row writer (cli/bulk_rows.hpp), bulk
        // 4 MiB chunks instead of appendBlank() + writeCurrent() (+
        // deleteCurrent()) per row, the same bytes either way. The output is a
        // new table, so no index is attached. DOTTALK_BULK=0 takes the per-row
        // path.
        cli::bulk::RowSink sink(out, cli::bulk::Options{});
        if (!sink.ok()) {
            throw std::runtime_error("SORT: could not start writing the output.");
        }

        for (const auto& rk : rows) {
            if (unique) {
                if (have_last && keys_equal(last_keys, rk.keys)) {
                    ++skipped_dupes;
                    continue;
                }
                last_keys = rk.keys;
                have_last = true;
            }

            if (!A.gotoRec64(rk.recno)) continue;
            (void)A.readCurrent();

            if (!sink.stage()) {
                throw std::runtime_error("SORT: appendBlank failed while writing output.");
            }

            for (int out_i = 0; out_i < static_cast<int>(in_idx0_for_out.size()); ++out_i) {
                const int in_idx0 = in_idx0_for_out[static_cast<size_t>(out_i)];
                // AIF-169: a NULL cell stays NULL where the output can hold
                // it (a VFP or X64 output; a classic one was refused above).
                if (xbase::null_carry::source_cell_is_null(A, in_idx0 + 1) &&
                    out.fieldIsNullable(out_i + 1)) {
                    if (!sink.set_null(out_i + 1)) {
                        throw std::runtime_error("SORT: failed setting a NULL in the output.");
                    }
                    continue;
                }
                const std::string v = A.get(in_idx0 + 1);
                (void)sink.set(out_i + 1, v);
            }
            // The deleted state travels in the same commit. The per-row code
            // this replaces ignored both results; a failed write now stops SORT.
            if (!sink.commit(rk.deleted)) {
                throw std::runtime_error("SORT: failed writing a row of the output.");
            }
            ++written;
        }
        if (!sink.finish()) {
            throw std::runtime_error("SORT: failed writing the last rows of the output.");
        }

        // R142. THE DESIGNATION TRAVELS LAST -- xbase_cli.hpp carries the
        // argument for why that order is load-bearing. SORT is the verb that
        // makes the scan earn its keep: FIELDS can project the key column away
        // entirely, and UNIQUE suppresses duplicates on the SORT KEYS rather
        // than on the key column, so a sort keyed on anything else can emit
        // duplicates beneath a stamp claiming there are none.
        const auto kt = xbase::cli::carryPrimaryKey(
            A, out,
            key_drop ? xbase::cli::KeyTravel::Drop
                     : xbase::cli::KeyTravel::RefuseIfBlocked);

        if (!kt.proceed) {
            ::cli::cmdout::print_message(
                dottalk::helpdata::MessageId::SortErrorDetailText,
                {{"detail", kt.detail + ". The output " + out_path.string() +
                            " was written and carries no key -- re-run with KEY DROP"
                            " to accept that, or sort without FIELDS or UNIQUE so the"
                            " key column travels intact."}});
            return;
        }

        // AUTOINC plan, VFP step: the copy keeps the counter; say so when not.
        if (kt.detail.find("not carried") != std::string::npos && A.hasAutoIncField())
            ::cli::cmdout::print_line("SORT: " + kt.detail);

        // THE MEMO STORE TRAVELS (2026-12-08). Every memo slot was copied
        // verbatim above, so the source's store is copied verbatim and every
        // id still resolves; rows FOR or UNIQUE left out leave dead objects
        // behind, never lost text. Until 2026-12-08 the output had no store,
        // USE auto-created an empty one, and every memo read blank.
        out.close();
        {
            std::string merr;
            if (!dottalk::tablefiles::carry_memo_store(A, out_path, merr)) {
                ::cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::SortErrorDetailText,
                    {{"detail", "SORT: " + merr + ". The output " + out_path.string() +
                                " was written; its memo fields would read empty."}});
                return;
            }
        }

        // AIF-184 P4 (R-o): the table's field rules travel too.
        {
            std::string st = out_path.stem().string();
            std::transform(st.begin(), st.end(), st.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
            dottalk::constraints::rules::write::carry_rules_and_report(
                "SORT", dottalk::constraints::rules::table_name_for_area(A),
                dottalk::constraints::rules::table_dir_for_area(A), st, out_path.parent_path().string(),
                without_rules);
        }

        // Silent on success. SORT has no neutral detail message to say "key
        // carried" through, and SortErrorDetailText must not be used to
        // announce good news -- a message channel that lies about its own
        // severity is how a warning becomes invisible. Noted as catalog debt.

        const std::string uniq = unique
            ? (" (UNIQUE skipped " + std::to_string(skipped_dupes) + ")")
            : std::string();
        ::cli::cmdout::print_prefixed_message("SORT", dottalk::helpdata::MessageId::SortSummaryText,
            {{"scanned", std::to_string(scanned)},
             {"kept", std::to_string(kept)},
             {"written", std::to_string(written)},
             {"unique", uniq},
             {"path", out_path.string()}});
    } catch (const std::exception& e) {
        ::cli::cmdout::print_message(dottalk::helpdata::MessageId::SortErrorDetailText, {{"detail", e.what()}});
        return;
    }
}
