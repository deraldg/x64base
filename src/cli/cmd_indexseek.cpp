// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_indexseek.cpp
//
// INDEXSEEK <value> [SOFT] [TAG <path-or-name>]
//
// Returns a record number without moving the current record pointer.
//
// Supported behavior:
// - Active CDX/LMDB order: use area-local IndexManager / CDX backend.
// - TAG <name>: if current area has a CDX attached, use that tag from the same container.
// - TAG <file.cdx|path\file.cdx|file.cdx.d>: open that CDX/LMDB container and use the
//   requested/current tag when possible.
// - Active CNX order (2026-12-08): keyed lookup over the CNX permutation on live
//   field values (IIndexBackend::walkValue); the active tag only.
// - Legacy INX fallback remains supported ("1INX" / "2INX").
//
// Output:
//   INDEXSEEK(): <recno>
//
// Behavior:
// - Exact hit => matching recno
// - Miss => 0, unless SOFT, where first >= key (by ordered scan) is returned.
//
// Notes:
// - For CDX/LMDB, this implementation uses the public cursor API actually present
//   in the tree: first/last/next/prev.
// - It does not move the caller's record pointer.

// @dottalk.usage v1
// owner: DOT|INDEXSEEK
// command: INDEXSEEK
// category: navigation
// status: supported
// noargs: report
// effect: seek
// mutates: cursor-temporary
// usage-access: INDEXSEEK USAGE
// summary:
//   Return the record number for a value using active CDX/LMDB order or legacy
//   INX fallback, restoring the caller's cursor.
//
// usage:
//   INDEXSEEK USAGE
//   INDEXSEEK <value>
//   INDEXSEEK <value> SOFT
//   INDEXSEEK <value> TAG <tag-or-path>
//   INDEXSEEK <value> SOFT TAG <tag-or-path>
//
// examples:
//   INDEXSEEK "TAYLOR"
//   INDEXSEEK "TAYLOR" SOFT
//   INDEXSEEK "TAYLOR" TAG students.cdx
//
// notes:
//   INDEXSEEK USAGE works without an open table.
//   INDEXSEEK prints INDEXSEEK(): <recno> and restores the cursor best-effort.
//   Active CDX/LMDB order is preferred when available; legacy INX fallback remains supported.
//   Under a CNX order the lookup is keyed (2026-12-08, DEV-43 s9): it
//   binary-searches the tag's permutation on live field values and confirms
//   the landing; before, CNX stored no keys and INDEXSEEK printed 0.
//   SOFT returns the first >= key when an exact match is not found.
//
// risk:
//   reads_index: yes
//   mutates_cursor: temporarily, restored best-effort
//   mutates_table_data: no
//   requires_open_table: yes except usage
//
// related:
//   SEEK
//   FIND
//   SET ORDER
//

#include "xbase.hpp"
#include "xindex/index_manager.hpp"
#include "xindex/attach.hpp"
#include "xindex/index_backend.hpp" // walkValue: the keyed lookup, any backend
#include "xindex/null_key.hpp"   // AIF-169 P4: a NULL row never matches
#include "cli/inx_null.hpp"       // AIF-169: NULL class byte on nullable INX keys
#include "cli/path_resolver.hpp"
#include "cli/settings.hpp"
#include "cli/order_state.hpp"
#include "textio.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "cli/command_output.hpp"

namespace fs = std::filesystem;

namespace {

struct CursorRestore {
    xbase::DbArea* a{nullptr};
    std::uint64_t saved{0};   // RECNO64
    bool active{false};

    explicit CursorRestore(xbase::DbArea& area) : a(&area) {
        try {
            saved = area.recno64();
            active = (saved >= 1 && saved <= area.recCount64());
        } catch (...) {
            active = false;
        }
    }

    ~CursorRestore() {
        if (!active || !a) return;
        try {
            if (a->gotoRec64(saved)) {
                (void)a->readCurrent();
            }
        } catch (...) {
        }
    }

    CursorRestore(const CursorRestore&) = delete;
    CursorRestore& operator=(const CursorRestore&) = delete;
};

static bool rd_u16(std::ifstream& in, uint16_t& v) {
    unsigned char b[2];
    if (!in.read(reinterpret_cast<char*>(b), 2)) return false;
    v = static_cast<uint16_t>(b[0] | (static_cast<uint16_t>(b[1]) << 8));
    return true;
}

static bool rd_u32(std::ifstream& in, uint32_t& v) {
    unsigned char b[4];
    if (!in.read(reinterpret_cast<char*>(b), 4)) return false;
    v = static_cast<uint32_t>(b[0]
        | (static_cast<uint32_t>(b[1]) << 8)
        | (static_cast<uint32_t>(b[2]) << 16)
        | (static_cast<uint32_t>(b[3]) << 24));
    return true;
}

static std::string trim_copy(const std::string& s) {
    return textio::trim(s);
}

static std::string upper_copy(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

static std::string strip_outer_quotes(std::string s) {
    s = trim_copy(s);
    if (s.size() >= 2) {
        const char a = s.front();
        const char b = s.back();
        if ((a == '"' && b == '"') || (a == '\'' && b == '\'')) {
            s = s.substr(1, s.size() - 2);
        }
    }
    return s;
}

static std::string norm_seek_text(std::string s) {
    return upper_copy(trim_copy(s));
}
static bool indexseek_usage_request(const std::string& raw)
{
    const std::string u = upper_copy(trim_copy(raw));
    return u == "USAGE" || u == "HELP" || u == "?";
}

static void print_indexseek_usage()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::IndexseekUsageText);
}

static bool ieq_char(char a, char b) {
    return std::tolower(static_cast<unsigned char>(a)) ==
           std::tolower(static_cast<unsigned char>(b));
}

static bool ieq(const std::string& a, const char* b) {
    if (!b) return false;
    size_t m = 0;
    while (b[m] != '\0') ++m;
    if (a.size() != m) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (!ieq_char(a[i], b[i])) return false;
    }
    return true;
}

static bool ends_with_ci(const std::string& s, const std::string& suf) {
    if (s.size() < suf.size()) return false;
    const size_t off = s.size() - suf.size();
    for (size_t i = 0; i < suf.size(); ++i) {
        if (!ieq_char(s[off + i], suf[i])) return false;
    }
    return true;
}

static int find_field_1based(const xbase::DbArea& a, const std::string& name_ci) {
    const auto& fds = a.fields();
    for (size_t i = 0; i < fds.size(); ++i) {
        if (ieq(fds[i].name, name_ci.c_str())) {
            return static_cast<int>(i) + 1;
        }
    }
    return 0;
}

static bool field_value_matches(xbase::DbArea& a, int fld, const std::string& needleU) {
    // AIF-169 P4: a NULL cell equals nothing, a blank included.
    if (xindex::nullkey::cell_is_null(a, fld)) return false;
    const std::string curU = norm_seek_text(a.get(fld));
    return curU == needleU;
}

struct ParsedArgs {
    std::string value;
    bool soft{false};
    fs::path tagArg;
};

static bool parse_value_and_flags(const std::string& rest, ParsedArgs& out) {
    out = ParsedArgs{};

    std::istringstream in(rest);
    in >> std::ws;
    if (!in.good()) return false;

    if (in.peek() == '"' || in.peek() == '\'') {
        const char q = static_cast<char>(in.get());
        std::getline(in, out.value, q);
    } else {
        if (!(in >> out.value)) return false;
    }

    std::string tok;
    while (in >> tok) {
        const std::string up = upper_copy(tok);
        if (up == "SOFT") {
            out.soft = true;
        } else if (up == "TAG") {
            std::string p;
            if (!(in >> p)) return false;
            out.tagArg = fs::path(p);
        }
    }
    return true;
}

// ------------------------------------------------------------
// Legacy INX support
// ------------------------------------------------------------

struct InxMeta {
    enum class Kind { Unknown, Inx1, Inx2 };
    Kind kind{Kind::Unknown};
    uint16_t version{0};
    uint16_t keylen{0};
    std::string exprTok;
    uint32_t count{0};
    uint32_t recCountDbf{0};
    std::uint64_t entries_off{0};
};

static bool read_meta(const fs::path& p, InxMeta& m) {
    m = InxMeta{};
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;

    char magic[4]{};
    if (!in.read(magic, 4)) return false;

    if (std::memcmp(magic, "2INX", 4) == 0) {
        m.kind = InxMeta::Kind::Inx2;
        if (!rd_u16(in, m.version)) return false;
        if (!rd_u16(in, m.keylen)) return false;
        uint16_t exprLen{};
        if (!rd_u16(in, exprLen)) return false;
        m.exprTok.resize(exprLen);
        if (!in.read(m.exprTok.data(), static_cast<std::streamsize>(exprLen))) return false;
        if (!rd_u32(in, m.count)) return false;
        if (!rd_u32(in, m.recCountDbf)) return false;
        m.entries_off = static_cast<std::uint64_t>(in.tellg());
        return true;
    }

    if (std::memcmp(magic, "1INX", 4) == 0) {
        m.kind = InxMeta::Kind::Inx1;
        if (!rd_u16(in, m.version)) return false;
        uint16_t exprLen{};
        if (!rd_u16(in, exprLen)) return false;
        m.exprTok.resize(exprLen);
        if (!in.read(m.exprTok.data(), static_cast<std::streamsize>(exprLen))) return false;
        if (!rd_u32(in, m.count)) return false;
        m.entries_off = static_cast<std::uint64_t>(in.tellg());
        return true;
    }

    return false;
}

static bool inx2_lower_bound_recno(const fs::path& p,
                                   const InxMeta& m,
                                   const std::string& needle_fixed,
                                   uint32_t& out_recno,
                                   bool& out_exact) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;

    const std::uint64_t entry_sz = static_cast<std::uint64_t>(m.keylen) + 4ULL;

    auto read_key_recno = [&](uint32_t pos, std::string& keyOut, uint32_t& rnOut) -> bool {
        const std::uint64_t off = m.entries_off + entry_sz * static_cast<std::uint64_t>(pos);
        in.seekg(static_cast<std::streamoff>(off), std::ios::beg);
        keyOut.resize(m.keylen);
        if (!in.read(keyOut.data(), static_cast<std::streamsize>(m.keylen))) return false;
        return rd_u32(in, rnOut);
    };

    uint32_t lo = 0, hi = m.count;
    std::string key;
    uint32_t rn{};

    while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2;
        if (!read_key_recno(mid, key, rn)) return false;
        if (key < needle_fixed) lo = mid + 1;
        else hi = mid;
    }

    out_exact = false;
    if (lo >= m.count) return false;
    if (!read_key_recno(lo, key, rn)) return false;

    out_recno = rn;
    if (key == needle_fixed) out_exact = true;
    return true;
}

static bool inx1_lower_bound_recno_stream(const fs::path& p,
                                          const InxMeta& m,
                                          const std::string& needle_norm,
                                          bool carries_class,
                                          uint32_t& out_recno,
                                          bool& out_exact) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;

    in.seekg(static_cast<std::streamoff>(m.entries_off), std::ios::beg);

    out_exact = false;
    out_recno = 0;

    for (uint32_t i = 0; i < m.count; ++i) {
        uint16_t klen{};
        if (!rd_u16(in, klen)) return false;

        std::string key;
        key.resize(klen);
        if (!in.read(key.data(), static_cast<std::streamsize>(klen))) return false;

        uint32_t rn{};
        if (!rd_u32(in, rn)) return false;

        // AIF-169: on a nullable field a NULL key (class 0x00) is below every
        // value and equals nothing, so a seek steps past it; a value key
        // drops its class byte before the text compare.
        if (carries_class) {
            if (key.empty() ||
                static_cast<unsigned char>(key[0]) == xindex::nullkey::kNullClass) continue;
            key.erase(0, 1);
        }
        const std::string k2 = upper_copy(trim_copy(key));
        if (k2 < needle_norm) continue;

        out_recno = rn;
        if (k2 == needle_norm) out_exact = true;
        return true;
    }

    return false;
}

static bool indexseek_via_inx(xbase::DbArea& A,
                              const fs::path& tagPath,
                              const std::string& value,
                              bool soft,
                              std::uint64_t& out_recno) {
    out_recno = 0;

    InxMeta m{};
    if (!read_meta(tagPath, m) || m.count == 0) {
        return false;
    }

    // AIF-169: a nullable field's INX carries a class byte; one written
    // before that cannot be read correctly, so refuse it by name.
    std::string fieldName;
    const auto check = dottalk::inxnull::check_inx_file(A, tagPath.string(), &fieldName);
    if (check == dottalk::inxnull::Check::OldFormat) {
        std::cout << "INDEXSEEK: refused -- " << tagPath.filename().string()
                  << " indexes nullable field " << fieldName
                  << " in the format before NULL keys; rebuild it with REINDEX or INDEX ON.\n";
        return false;
    }
    const bool carries_class = (check == dottalk::inxnull::Check::Ok);

    bool exact = false;
    uint32_t recno = 0;

    if (m.kind == InxMeta::Kind::Inx2) {
        const std::size_t textlen = carries_class && m.keylen > 0 ? m.keylen - 1u : m.keylen;
        std::string needle = upper_copy(trim_copy(value));
        // DQ-0083: build the probe with the writers' key builder, so a numeric
        // field probes in its order-preserving numeric form.
        const int fld = dottalk::inxnull::detail::field_of_token(A, m.exprTok);
        if (fld >= 1) {
            const auto& fd = A.fields()[static_cast<std::size_t>(fld - 1)];
            if (!dottalk::inxkey::version_keys_comparable(fd, m.version)) {
                std::cout << "INDEXSEEK: refused -- " << tagPath.filename().string()
                          << (dottalk::inxkey::is_datetime(fd.type)
                                  ? " indexes datetime field " + fd.name + " by date only (written before version 4)"
                                  : " indexes numeric field " + fd.name + " with text keys written before version 3")
                          << "; rebuild it with REINDEX or INDEX ON.\n";
                return false;
            }
            if (dottalk::inxkey::base_length(fd) == textlen) needle = dottalk::inxkey::base_key(fd, needle);
        }
        if (needle.size() > textlen) needle.resize(textlen);
        if (needle.size() < textlen) {
            needle.append(textlen - needle.size(), ' ');
        }
        // A probe starts with the value class byte, so it never equals a
        // NULL key (all 0x00) and a soft seek lands past every NULL.
        needle = xindex::nullkey::value_probe(needle, carries_class);

        if (!inx2_lower_bound_recno(tagPath, m, needle, recno, exact)) {
            return false;
        }
    } else if (m.kind == InxMeta::Kind::Inx1) {
        const std::string needle_norm = upper_copy(trim_copy(value));
        if (!inx1_lower_bound_recno_stream(tagPath, m, needle_norm, carries_class, recno, exact)) {
            return false;
        }
    } else {
        return false;
    }

    if (!exact && !soft) return false;

    out_recno = recno;
    return true;
}

// ------------------------------------------------------------
// CDX / LMDB support
// ------------------------------------------------------------

struct CdxResolve {
    std::string containerPath;
    std::string tagName;
    bool ok{false};
};

static CdxResolve resolve_cdx_target(xbase::DbArea& A, const fs::path& tagArg) {
    CdxResolve out{};

    const std::string activeContainer = orderstate::orderName(A);
    const std::string activeTag = orderstate::activeTag(A);

    if (tagArg.empty()) {
        if (orderstate::hasOrder(A) && orderstate::isCdx(A) &&
            !activeContainer.empty() && !activeTag.empty()) {
            out.containerPath = activeContainer;
            out.tagName = upper_copy(activeTag);
            out.ok = true;
        }
        return out;
    }

    const std::string raw = tagArg.string();
    const std::string rawU = upper_copy(raw);

    if (ends_with_ci(rawU, ".CDX") || ends_with_ci(rawU, ".CDX.D")) {
        fs::path p = tagArg;
        if (ends_with_ci(rawU, ".CDX.D")) {
            std::string s = p.string();
            s.resize(s.size() - 2); // drop trailing ".d"
            p = fs::path(s);
        }

        out.containerPath = dottalk::paths::resolve_index(p.string()).string();
        if (!activeTag.empty()) out.tagName = upper_copy(activeTag);
        out.ok = !out.containerPath.empty() && !out.tagName.empty();
        return out;
    }

    if (orderstate::hasOrder(A) && orderstate::isCdx(A) && !activeContainer.empty()) {
        out.containerPath = activeContainer;
        out.tagName = upper_copy(raw);
        out.ok = true;
        return out;
    }

    return out;
}

// Ruling D1 (owner 2026-12-17 PT, AIF-202): a deleted record stays in the
// order; SET DELETED decides whether INDEXSEEK may land on it.
static bool indexseek_hides(xbase::DbArea& A)
{
    return cli::Settings::deletedOn() && A.isDeleted();
}

// D2 A: INDEXSEEK's answer without an order, for a stale RAM CDX. Exact: the
// lowest live record whose field matches. SOFT with no exact match: the record
// with the smallest value at or above the needle (lowest recno on a tie), the
// one a fresh ascending order would land on.
static bool indexseek_scan_table(xbase::DbArea& A, int fld, const std::string& needleU,
                                 bool soft, std::uint64_t& out_recno)
{
    out_recno = 0;
    std::uint64_t soft_rec = 0;
    std::string soft_val;
    const std::uint64_t total = A.recCount64();
    for (std::uint64_t rn = 1; rn <= total; ++rn) {
        try {
            if (!A.gotoRec64(rn) || !A.readCurrent()) continue;
            if (indexseek_hides(A)) continue;
            if (field_value_matches(A, fld, needleU)) { out_recno = rn; return true; }
            if (soft && !xindex::nullkey::cell_is_null(A, fld)) {
                const std::string curU = norm_seek_text(A.get(fld));
                if (curU >= needleU && (soft_rec == 0 || curU < soft_val)) {
                    soft_rec = rn;
                    soft_val = curU;
                }
            }
        } catch (...) {
        }
    }
    if (soft && soft_rec != 0) { out_recno = soft_rec; return true; }
    return true;   // answered: no match
}

static bool indexseek_via_cdx(xbase::DbArea& A,
                              const std::string& value,
                              bool soft,
                              const fs::path& tagArg,
                              std::uint64_t& out_recno) {
    out_recno = 0;

    CdxResolve target = resolve_cdx_target(A, tagArg);
    if (!target.ok) return false;

    // Current dev contract: tag name == field name.
    const int fld = find_field_1based(A, target.tagName);
    if (fld <= 0) return false;

    const std::string needleU = norm_seek_text(strip_outer_quotes(value));

    auto& im = xindex::ensure_manager(A);
    std::string err;

    // Any CDX backend on this container: the disk (LMDB) CdxBackend or the
    // native CDX-V64 one that openCdx serves from the RAM disk. Until ruling
    // D2 A (2026-12-17 PT) only the disk form passed here, so INDEXSEEK under a
    // RAM CDX order printed 0 for keys that were there.
    if (!im.hasBackend() || im.containerPath() != target.containerPath) {
        if (!im.openCdx(target.containerPath, target.tagName, &err)) {
            return false;
        }
    } else {
        if (!im.setTag(target.tagName, &err)) {
            return false;
        }
    }

    if (!im.hasBackend() || im.containerPath() != target.containerPath || im.activeTag().empty()) {
        return false;
    }

    // D2 A: a RAM CDX does not maintain itself; once an edit has made it stale
    // (its stale mark survives a reopen) its order may miss or misplace rows,
    // and "a stale index that answers is wrong" (R136). Answer from the table.
    if (!im.isCdx() && im.backend()->wasStale()) {
        return indexseek_scan_table(A, fld, needleU, soft, out_recno);
    }

    // Keyed first (2026-12-14 PT, section 14): the backend's exact lookup,
    // confirmed against the live field. A deleted or unconfirmed landing, or
    // a backend that cannot walk, leaves it to the linear walk below.
    // Ascending only: the lookup lands on a duplicate's lowest recno, which
    // is the one an ascending walk meets first; a descending walk meets the
    // highest, and INDEXSEEK keeps answering that.
    const xindex::IIndexBackend* be = orderstate::isAscending(A) ? im.backend() : nullptr;
    if (be) {
        std::uint64_t hit = 0;
        const auto w = be->walkValue(needleU, false, [&](xindex::RecNo r) {
            const std::uint64_t rn = static_cast<std::uint64_t>(r);
            if (rn == 0 || rn > A.recCount64()) return false;
            try {
                if (!A.gotoRec64(rn) || !A.readCurrent()) return false;
                if (indexseek_hides(A)) return true;
                if (field_value_matches(A, fld, needleU)) hit = rn;
            } catch (...) {
            }
            return false;
        });
        if (w == xindex::IIndexBackend::ValueWalk::Walked && hit != 0) {
            out_recno = hit;
            return true;
        }
        if (w == xindex::IIndexBackend::ValueWalk::Absent && !soft) {
            return false;   // no key carries the value: same answer as the walk
        }
    }

    auto cur = im.scan(xindex::Key{}, xindex::Key{});
    if (!cur) return false;

    const bool asc = orderstate::isAscending(A);

    xindex::Key k;
    xindex::RecNo r;
    bool ok = asc ? cur->first(k, r) : cur->last(k, r);

    while (ok) {
        const std::int64_t rn = static_cast<std::int64_t>(r);
        if (rn > 0 && rn <= static_cast<std::int64_t>(A.recCount64())) {
            try {
                if (A.gotoRec64(static_cast<std::uint64_t>(rn)) && A.readCurrent()) {
                    if (!indexseek_hides(A)) {
                        // Confirm the candidate recno against the live DBF field.
                        // This keeps INDEXSEEK from trusting a stale or mismatched
                        // index entry without verification.
                        if (field_value_matches(A, fld, needleU)) {
                            out_recno = static_cast<std::uint64_t>(rn);
                            return true;
                        }

                        // AIF-169 P4: NULL is the lowest value, so it is never
                        // at or above the needle.
                        if (soft && !xindex::nullkey::cell_is_null(A, fld)) {
                            const std::string curU = norm_seek_text(A.get(fld));
                            if (curU >= needleU) {
                                out_recno = static_cast<std::uint64_t>(rn);
                                return true;
                            }
                        }
                    }
                }
            } catch (...) {
                return false;
            }
        }

        ok = asc ? cur->next(k, r) : cur->prev(k, r);
    }

    return false;
}

// ------------------------------------------------------------
// CNX support (2026-12-08, DEV-43 section 9)
// ------------------------------------------------------------
//
// Before this, INDEXSEEK under a CNX order fell through to the legacy INX
// fallback, looked for <table>.inx, and printed 0 for a value that was there.
// The active CNX tag is located by CnxBackend::lowerBoundLive -- a binary
// search over the permutation on live field values, the order's own rules --
// and every candidate is confirmed against the field here, as the CDX path
// does. Only the ACTIVE tag (tag == field), and only with no TAG argument or a
// TAG naming that same tag. False when the keyed route cannot answer; the
// caller then goes on to the fallback exactly as before.
static bool indexseek_via_cnx(xbase::DbArea& A,
                              const std::string& value,
                              bool soft,
                              const fs::path& tagArg,
                              std::uint64_t& out_recno,
                              bool& answered) {
    out_recno = 0;
    answered = false;

    if (!orderstate::hasOrder(A) || !orderstate::isCnx(A)) return false;
    const std::string tagU = upper_copy(orderstate::activeTag(A));
    if (tagU.empty()) return false;
    if (!tagArg.empty() && upper_copy(tagArg.string()) != tagU) return false;

    const int fld = find_field_1based(A, tagU);
    if (fld <= 0) return false;

    auto& im = xindex::ensure_manager(A);
    const xindex::IIndexBackend* be = im.backend();
    if (!be || upper_copy(im.activeTag()) != tagU) return false;

    const std::string needleU = norm_seek_text(strip_outer_quotes(value));
    // walkValue: tree-direct under BPTREE (2026-12-13), flat permutation under
    // SORTED; the walk below is the same either way.
    bool hit = false;
    const bool walked = be->walkValue(needleU, false, [&](xindex::RecNo r) {
        answered = true;   // the keyed route owns the answer from here, hit or miss
        const std::uint64_t rn = static_cast<std::uint64_t>(r);
        if (rn == 0 || rn > A.recCount64()) return false;
        try {
            if (!A.gotoRec64(rn) || !A.readCurrent()) return false;
            if (indexseek_hides(A)) return true;
            if (field_value_matches(A, fld, needleU) || soft) {
                out_recno = rn;     // exact hit, or SOFT: first at/after the value
                hit = true;
            }
            return false;           // first live record past the value: a miss
        } catch (...) {
            return false;
        }
    }) == xindex::IIndexBackend::ValueWalk::Walked;
    if (!walked) return false;
    answered = true;
    if (hit) return true;
    return false;
}

} // anonymous namespace

void cmd_INDEXSEEK(xbase::DbArea& A, std::istringstream& args) {
    std::string rest;
    std::getline(args, rest);
    rest = trim_copy(rest);

    if (indexseek_usage_request(rest)) {
        print_indexseek_usage();
        return;
    }

    if (!A.isOpen()) {
        std::cout << "INDEXSEEK(): 0\n";
        return;
    }

    CursorRestore restore(A);

    ParsedArgs parsed;
    if (!parse_value_and_flags(rest, parsed)) {
        std::cout << "INDEXSEEK(): 0\n";
        return;
    }

    // Prefer active CDX/LMDB path when appropriate.
    {
        const std::string tagRaw = parsed.tagArg.string();
        const std::string tagU = upper_copy(tagRaw);

        const bool tagLooksCdx =
            ends_with_ci(tagU, ".CDX") ||
            ends_with_ci(tagU, ".CDX.D");

        const bool preferCdx =
            (orderstate::hasOrder(A) && orderstate::isCdx(A)) ||
            (!parsed.tagArg.empty() && tagLooksCdx);

        if (preferCdx) {
            std::uint64_t recno = 0;
            if (indexseek_via_cdx(A, parsed.value, parsed.soft, parsed.tagArg, recno)) {
                std::cout << "INDEXSEEK(): " << recno << "\n";
                return;
            }
        }
    }

    // Active CNX order: keyed lookup over the permutation (DEV-43 section 9).
    if (orderstate::hasOrder(A) && orderstate::isCnx(A)) {
        std::uint64_t recno = 0;
        bool answered = false;
        const bool hit = indexseek_via_cnx(A, parsed.value, parsed.soft, parsed.tagArg, recno, answered);
        if (hit || answered) {
            std::cout << "INDEXSEEK(): " << recno << "\n";
            return;
        }
    }

    // Legacy INX fallback.
    {
        fs::path tagPath;
        if (!parsed.tagArg.empty()) {
            tagPath = dottalk::paths::resolve_index(parsed.tagArg.string());
        } else {
            fs::path base(A.name());
            std::string stem = base.stem().string();
            if (stem.empty()) stem = "table";
            tagPath = dottalk::paths::resolve_index(stem + ".inx");
        }
        if (!tagPath.has_extension()) tagPath.replace_extension(".inx");

        std::uint64_t recno = 0;
        if (indexseek_via_inx(A, tagPath, parsed.value, parsed.soft, recno)) {
            std::cout << "INDEXSEEK(): " << recno << "\n";
            return;
        }
    }

    std::cout << "INDEXSEEK(): 0\n";
}
