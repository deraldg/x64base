// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_seek.cpp
//
// SEEK
//
// Dev-tool contract:
// - FoxPro-style: if an active order exists, "SEEK <value>" uses the active tag.
// - If active order is CDX, prefer the area-local IndexManager / CDX backend.
// - Otherwise fall back to sequential scan on the requested field.
// - This file must NOT own raw LMDB state directly.
//
// Supported forms:
//   SEEK USAGE
//   SEEK <value>
//   SEEK <value> IN <field>
//   SEEK <field> = <value>
//   SEEK <field> <value>
//   SEEK TRACE ON|OFF
//
// Notes:
// - SEEK USAGE is a usage-contract probe and works without an open table.
// - Bare SEEK with no open table preserves current behavior: "(empty)".
// - Exact-match semantics by default.
// - SET NEAR ON allows active-order SEEK to land on the first near key
//   in the current index direction when no exact key exists.
// - Comparison is case-insensitive trimmed character comparison,
//   matching the previous dev-tool behavior.
// - When routed through CDX, iteration follows the current active direction
//   and returns the first exact record encountered in that order.

// @dottalk.usage v1
// owner: DOT|SEEK
// command: SEEK
// category: navigation
// status: supported
// noargs: usage
// effect: navigate
// mutates: cursor seek-trace-state
// usage-access: SEEK USAGE
// summary:
//   Seek a value through the active order/tag or by scanning a specified field.
//
// usage:
//   SEEK USAGE
//   SEEK <value> IN <field> [TRACE ON|OFF]
//   SEEK <field> = <value> [TRACE ON|OFF]
//   SEEK <field> <value> [TRACE ON|OFF]
//   SEEK <value>
//   SEEK TRACE ON
//   SEEK TRACE OFF
//
// notes:
//   A quoted value ('...', "..." or [...]) is one value, spaces included:
//   SEEK 'committed parent' seeks the two-word key, and '' is the empty key
//   (2026-12-15 PT). The keyed lookup goes through the index backend's walkValue
//   (one path for every backend) instead of CDX- and CNX-specific calls.
//   SEEK USAGE works without an open table.
//   On a datetime (T) field the value is digits: YYYYMMDD (midnight),
//   YYYYMMDDhhmmss, or with .mmm for the milliseconds (DQ-0250).
//   Bare SEEK with no open table preserves existing behavior and prints (empty).
//   SEEK <value> uses the active order/tag when one is set. Under a
//   single-order .inx (no tag name) it uses the field the INX header names.
//   SET NEAR affects near-match reporting policy.
//   SEEK may temporarily move the cursor while searching and leaves the cursor on a found/near match.
//   A miss parks at end of file (RECCOUNT()+1, EOF() .T., FOUND() .F.), as in
//   dBASE/VFP (2026-12-08); before, it left the cursor where the search began.
//   A SET NEAR landing positions on the nearest record with FOUND() .F.
//   Under a CNX order SEEK is keyed (2026-12-08, DEV-43 s9): it binary-searches
//   the tag's permutation on live field values, confirms the landing, and
//   falls back to a scan only when the keyed route cannot vouch for it.
//
// risk:
//   mutates_cursor: yes on match/near match
//   mutates_seek_trace_state: SEEK TRACE ON|OFF
//   mutates_table_data: no
//
// related:
//   FIND
//   INDEXSEEK
//   SET ORDER
//   SET NEAR
//

#include "xbase.hpp"
#include "xbase_field_getters.hpp"   // DQ-0050: the ONE field resolver
#include "xindex/index_manager.hpp"
#include "xindex/attach.hpp"
#include "xindex/index_backend.hpp" // walkValue: the keyed lookup, any backend
#include "xindex/lmdb_key.hpp"      // numeric fields compare as numbers
#include "xindex/null_key.hpp"      // AIF-169 P4: a NULL row never matches
#include "cli/inx_null.hpp"         // INX header: the field a single-order .inx indexes
#include "textio.hpp"
#include "cli/command_output.hpp"
#include "cli/order_state.hpp"
#include "cli/settings.hpp"
#include "../xbase/cursor_hook.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace dottalk::near {
bool get_near() noexcept;
}

namespace {

static bool g_seek_trace = false;

struct CursorRestore {
    xbase::DbArea* a{nullptr};
    std::uint64_t saved{0};
    bool active{false};

    explicit CursorRestore(xbase::DbArea& area) : a(&area) {
        try {
            saved = area.recno64();
            active = saved >= 1 && area.hasRecno(saved);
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
            // best-effort restore only
        }
    }

    void dismiss() noexcept {
        active = false;
    }

    CursorRestore(const CursorRestore&) = delete;
    CursorRestore& operator=(const CursorRestore&) = delete;
};

static inline std::string trim_copy(const std::string& s) {
    return textio::trim(s);
}

static inline std::string upper_copy(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

static inline std::string strip_outer_quotes(std::string s) {
    s = trim_copy(s);
    if (s.size() >= 2) {
        const char a = s.front();
        const char b = s.back();
        if ((a == '"' && b == '"') ||
            (a == '\'' && b == '\'') ||
            (a == '[' && b == ']')) {
            s = s.substr(1, s.size() - 2);
        }
    }
    return s;
}

// Split SEEK's arguments on whitespace, but keep a quoted value ('...',
// "..." or [...], the VFP string delimiters) as ONE token with its quotes, so
// SEEK 'committed parent' seeks the two-word key. Before 2026-12-15 a plain
// >> split it into 'committed and parent', and the two-token branch took the
// first half as a field name ("unknown field: 'committed"). Quotes stay on the
// token: strip_outer_quotes() removes them where the value is used, and ''
// stays a token (the empty key) instead of vanishing.
static std::vector<std::string> seek_tokens(std::istringstream& iss) {
    std::string rest((std::istreambuf_iterator<char>(iss)), std::istreambuf_iterator<char>());
    std::vector<std::string> toks;
    std::string cur;
    char close = 0;
    bool have = false;
    for (char c : rest) {
        if (close) {
            cur.push_back(c);
            if (c == close) close = 0;
            continue;
        }
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (have) { toks.push_back(cur); cur.clear(); have = false; }
            continue;
        }
        if (!have && (c == '\'' || c == '"' || c == '[')) close = (c == '[') ? ']' : c;
        cur.push_back(c);
        have = true;
    }
    if (have) toks.push_back(cur);
    return toks;
}

static inline std::string norm_seek_text(std::string s) {
    return upper_copy(trim_copy(s));
}

static inline bool ieq(const std::string& a, const char* b) {
    if (!b) return false;
    size_t m = 0;
    while (b[m] != '\0') ++m;
    if (a.size() != m) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        const unsigned char ca = static_cast<unsigned char>(a[i]);
        const unsigned char cb = static_cast<unsigned char>(b[i]);
        if (std::tolower(ca) != std::tolower(cb)) return false;
    }
    return true;
}

// DQ-0050 (2026-12-17 PT): through the ONE resolver (AIF-157), which also accepts an
// x64 field's 10-byte descriptor token. A tag on a long field is named by that token
// (CUSTOMER_C for Customer_Code), so a bare SEEK under that order used to stop with
// "unknown field: CUSTOMER_C". Exact names resolve as before.
static int find_field_1based(const xbase::DbArea& a, const std::string& name_ci) {
    try {
        const int idx0 = xfg::resolve_field_index_std(a, name_ci);
        if (idx0 >= 0) return idx0 + 1;
    } catch (...) {
    }
    const auto& fds = a.fields();
    for (size_t i = 0; i < fds.size(); ++i) {
        if (ieq(fds[i].name, name_ci.c_str())) {
            return static_cast<int>(i) + 1;
        }
    }
    return 0;
}

static void seek_usage() {
    cli::cmdout::print_message(dottalk::helpdata::MessageId::SeekUsageText);
}

static void emit_seek_trace_line(xbase::DbArea& a,
                                 const std::string& curU,
                                 const std::string& needleU)
{
    if (!g_seek_trace || !cli::Settings::devDiagnosticsEnabled()) {
        return;
    }

    cli::cmdout::print_line(
        "; SEEK TRACE: recno=" + std::to_string(a.recno64()) +
        " val='" + curU +
        "' needle='" + needleU + "'");
}

static int compare_field_value(xbase::DbArea& a, int fld, const std::string& needleU) {
    // AIF-169 P4: NULL is the lowest value and equals nothing, a blank seek
    // included. get() of a NULL is "", so without this a SEEK for blank landed
    // on a NULL row. Every SEEK path (keyed, ordered walk, sequential scan)
    // confirms its landing here.
    if (xindex::nullkey::cell_is_null(a, fld)) return -1;

    const std::string curU = norm_seek_text(a.get(fld));
    emit_seek_trace_line(a, curU, needleU);

    // A numeric field compares as a number (2026-12-06, with numeric LMDB
    // keys): 30 finds 30.00, and SET NEAR follows the index's numeric order
    // rather than the text order the walk used to assume. Text that is not a
    // number still compares as text.
    {
        const auto& defs = a.fields();
        if (fld > 0 && static_cast<std::size_t>(fld) <= defs.size() &&
            xindex::lmdbkey::is_numeric_type(defs[static_cast<std::size_t>(fld - 1)].type)) {
            bool n1 = false, n2 = false; std::string d1, d2; int e1 = 0, e2 = 0;
            if (xindex::lmdbkey::parse_decimal(curU, n1, d1, e1) &&
                xindex::lmdbkey::parse_decimal(needleU, n2, d2, e2)) {
                const std::string k1 = xindex::lmdbkey::numeric_key(curU);
                const std::string k2 = xindex::lmdbkey::numeric_key(needleU);
                if (k1 < k2) return -1;
                if (k1 > k2) return 1;
                return 0;
            }
        }
    }

    // A datetime field compares as a time (DQ-0250 step 2, with time-order T
    // keys): YYYYMMDD finds midnight, and a time between two milliseconds
    // equals nothing. Text that is not a datetime still compares as text.
    {
        const auto& defs = a.fields();
        if (fld > 0 && static_cast<std::size_t>(fld) <= defs.size() &&
            xindex::dtkey::is_datetime_type(defs[static_cast<std::size_t>(fld - 1)].type)) {
            std::int32_t d1 = 0, d2 = 0;
            std::uint32_t m1 = 0, m2 = 0;
            bool between1 = false, between2 = false;
            if (xindex::dtkey::parse(curU, d1, m1, between1) &&
                xindex::dtkey::parse(needleU, d2, m2, between2)) {
                if (d1 != d2) return d1 < d2 ? -1 : 1;
                if (m1 != m2) return m1 < m2 ? -1 : 1;
                return between2 ? -1 : 0;
            }
        }
    }

    if (curU < needleU) return -1;
    if (curU > needleU) return 1;
    return 0;
}

static bool field_value_matches(xbase::DbArea& a, int fld, const std::string& needleU) {
    return compare_field_value(a, fld, needleU) == 0;
}

// Ruling D1 (owner 2026-12-17 PT, AIF-202): a deleted record stays in the
// order, and SET DELETED decides whether SEEK may land on it -- stepped over
// under SET DELETED ON, a match like any other under SET DELETED OFF.
static bool seek_hides(xbase::DbArea& a)
{
    return cli::Settings::deletedOn() && a.isDeleted();
}

// SEEK under the active order, any index backend (2026-12-14 PT, scoping doc
// section 14). One route for CDX and CNX, and it talks to the backend only
// through IIndexBackend: no command casts to a concrete backend.
//
//   1. Keyed: IIndexBackend::walkValue visits records from where the needle
//      would sit (CNX: a binary search over the permutation, or the session
//      tree under BPTREE; CDX/LMDB: its exact MDB_SET_RANGE lookup). Every
//      landing is confirmed against the live field by compare_field_value.
//      Forward from the bound: equal values first (lowest recno first), then
//      the first greater value -- the ascending SET NEAR candidate. A deleted
//      record is stepped over under SET DELETED ON (seek_hides). Descending
//      SET NEAR walks backward from the
//      bound: the last value below the needle.
//   2. Absent: the backend knows the value is not in the index. With SET NEAR
//      OFF that is the answer, so no O(n) walk.
//   3. Otherwise (the backend cannot walk this, or a candidate sorts below
//      the needle -- the two compare rules disagreeing, which must never cost
//      a wrong answer): a linear walk of the whole order through
//      IIndexBackend::scan, exact first and the near candidate on the way.
//
// Duplicate keys land on the smallest recno in either direction (the keyed
// lookups both do). The specific duplicate is not part of SEEK's contract
// ("land on an exact match"). Returns false -- the caller scans the table --
// when there is no active order, SEEK names a field other than the active
// tag, or the order's backend cannot be attached.
static bool seek_via_active_order(xbase::DbArea& a,
                                  int fld,
                                  const std::string& fieldU,
                                  const std::string& needleU,
                                  bool allow_near,
                                  std::uint64_t& found_recno,
                                  std::uint64_t& near_recno) {
    found_recno = 0;
    near_recno = 0;

    if (!orderstate::hasOrder(a)) return false;
    const bool is_cdx = orderstate::isCdx(a);
    if (!is_cdx && !orderstate::isCnx(a)) return false;

    const std::string path = orderstate::orderName(a);
    const std::string tagU = upper_copy(orderstate::activeTag(a));
    if (tagU.empty()) return false;

    // Only when SEEK is targeting the active tag.
    if (fieldU != tagU) return false;

    auto& im = xindex::ensure_manager(a);

    if (is_cdx) {
        if (path.empty()) return false;
        std::string err;
        // Any CDX backend on this container: the disk (LMDB) CdxBackend or
        // the native CDX-V64 one openCdx serves from the RAM disk. Until
        // ruling D2 A (2026-12-17 PT) only the disk form passed, so a RAM CDX
        // order fell to the table scan, which has no SET NEAR.
        if (!im.hasBackend() || im.containerPath() != path) {
            if (!im.openCdx(path, tagU, &err)) return false;
        } else if (!im.setTag(tagU, &err)) {
            return false;
        }
        if (!im.hasBackend() || im.containerPath() != path || im.activeTag().empty()) {
            return false;
        }
        // D2 A: a RAM CDX that an edit made stale (its stale mark survives a
        // reopen) must not answer: the caller scans the table instead.
        if (!im.isCdx() && im.backend()->wasStale()) return false;
    }
    const xindex::IIndexBackend* be = im.backend();
    if (!be || upper_copy(im.activeTag()) != tagU) return false;

    const bool asc = orderstate::isAscending(a);
    using VW = xindex::IIndexBackend::ValueWalk;

    xbase::cursor_hook::Guard suppress_cursor;

    // 1. Keyed walk.
    {
        enum class Fwd { Miss, Hit, Bail };
        Fwd fwd = Fwd::Miss;
        const VW w = be->walkValue(needleU, false, [&](xindex::RecNo r) {
            const std::uint64_t rn = r;
            if (rn == 0 || rn > a.recCount64()) { fwd = Fwd::Bail; return false; }
            try {
                if (!a.gotoRec64(rn) || !a.readCurrent()) { fwd = Fwd::Bail; return false; }
                if (seek_hides(a)) return true;
                const int cmp = compare_field_value(a, fld, needleU);
                if (cmp == 0) { found_recno = rn; fwd = Fwd::Hit; return false; }
                if (cmp < 0) { fwd = Fwd::Bail; return false; }   // rules disagree: walk
                if (asc && allow_near) near_recno = rn;
                return false;
            } catch (...) {
                fwd = Fwd::Bail;
                return false;
            }
        });

        if (w == VW::Walked && fwd == Fwd::Hit) return true;

        if (w == VW::Walked && fwd == Fwd::Miss) {
            if (asc || !allow_near) return true;   // keyed answer: no exact match
            // Descending SET NEAR: the last value below the needle, which is
            // the next record a descending walk meets after the needle's place.
            std::uint64_t below = 0;
            const VW wb = be->walkValue(needleU, true, [&](xindex::RecNo r) {
                const std::uint64_t rn = r;
                if (rn == 0 || rn > a.recCount64()) return false;
                try {
                    if (!a.gotoRec64(rn) || !a.readCurrent()) return false;
                    if (seek_hides(a)) return true;
                    below = rn;
                    return false;
                } catch (...) {
                    return false;
                }
            });
            if (wb == VW::Walked) {
                near_recno = below;
                return true;
            }
            // The backend cannot walk backward: the linear walk answers.
        }

        // 2. Known absent: with SET NEAR OFF there is nothing to locate.
        if (w == VW::Absent && !allow_near) {
            found_recno = 0;
            near_recno = 0;
            return true;
        }
    }

    // 3. Linear walk of the whole order.
    found_recno = 0;
    near_recno = 0;

    auto cur = be->scan(xindex::Key{}, xindex::Key{});
    if (!cur) return false;

    xindex::Key k;
    xindex::RecNo r;

    bool ok = asc ? cur->first(k, r) : cur->last(k, r);

    while (ok) {
        const std::uint64_t rn = r;
        if (rn > 0 && rn <= a.recCount64()) {
            try {
                if (a.gotoRec64(rn) && a.readCurrent() && !seek_hides(a)) {
                    const int cmp = compare_field_value(a, fld, needleU);

                    if (cmp == 0) {
                        found_recno = rn;
                        return true;
                    }

                    // SET NEAR is an ordered-key policy.  In ascending
                    // order, the near candidate is the first key >= the
                    // requested key.  In descending order, it is the
                    // first key <= the requested key while walking the
                    // active descending order.
                    if (allow_near && near_recno == 0) {
                        if ((asc && cmp > 0) || (!asc && cmp < 0)) {
                            near_recno = rn;
                        }
                    }
                }
            } catch (...) {
                // keep scanning
            }
        }

        ok = asc ? cur->next(k, r) : cur->prev(k, r);
    }

    return true; // the order answered: no exact match
}

static bool seek_via_sequential_scan(xbase::DbArea& a,
                                     int fld,
                                     const std::string& needleU,
                                     std::uint64_t& found_recno) {
    found_recno = 0;

    const std::uint64_t total = a.recCount64();

    {
        xbase::cursor_hook::Guard suppress_cursor;

        for (std::uint64_t rn = 1; rn <= total; ++rn) {
            try {
                if (!a.gotoRec64(rn) || !a.readCurrent()) continue;
                if (seek_hides(a)) continue;
            } catch (...) {
                continue;
            }

            if (field_value_matches(a, fld, needleU)) {
                found_recno = rn;
                return true;
            }
        }
    }

    return true;
}

} // anonymous namespace

void cmd_SEEK(xbase::DbArea& a, std::istringstream& iss)
{
    // Usage contract probes must work without an open table.
    // Preserve bare SEEK no-open behavior: "(empty)".
    {
        std::string first;
        if (iss >> first) {
            if (ieq(first, "USAGE") || ieq(first, "HELP") || ieq(first, "?")) {
                seek_usage();
                return;
            }

            // Defensive compatibility for dispatchers/scripts that include
            // the command token in the argument stream.
            if (ieq(first, "SEEK")) {
                std::string second;
                if (iss >> second && (ieq(second, "USAGE") || ieq(second, "HELP") || ieq(second, "?"))) {
                    seek_usage();
                    return;
                }
            }

            iss.clear();
            iss.seekg(0);
        }
    }

    if (!a.isOpen()) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::SeekEmptyText);
        return;
    }

    CursorRestore restore(a);

    // Allow: SEEK TRACE ON|OFF
    {
        std::string first;
        if (iss >> first) {
            if (ieq(first, "TRACE")) {
                std::string onoff;
                iss >> onoff;
                if (ieq(onoff, "ON")) g_seek_trace = true;
                else if (ieq(onoff, "OFF")) g_seek_trace = false;
                cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::SeekTraceStatusText,
                    {{"state", g_seek_trace ? "ON" : "OFF"}});
                return;
            }
            iss.clear();
            iss.seekg(0);
        }
    }

    // Tokenize remaining args.
    std::vector<std::string> toks = seek_tokens(iss);

    if (toks.empty()) {
        seek_usage();
        return;
    }

    // Some shells re-inject the command name as the first token.
    if (!toks.empty() && ieq(toks[0], "SEEK")) {
        toks.erase(toks.begin());
        if (toks.empty()) {
            seek_usage();
            return;
        }
    }

    if (toks.size() == 2 && ieq(toks[0], "TRACE")) {
        if (ieq(toks[1], "ON")) g_seek_trace = true;
        else if (ieq(toks[1], "OFF")) g_seek_trace = false;
        else {
            seek_usage();
            return;
        }
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::SeekTraceStatusText,
            {{"state", g_seek_trace ? "ON" : "OFF"}});
        return;
    }

    // Optional trailing TRACE ON|OFF
    if (toks.size() >= 2 && ieq(toks[toks.size() - 2], "TRACE")) {
        const std::string onoff = toks.back();
        if (ieq(onoff, "ON")) g_seek_trace = true;
        else if (ieq(onoff, "OFF")) g_seek_trace = false;
        toks.resize(toks.size() - 2);
        if (toks.empty()) {
            seek_usage();
            return;
        }
    }

    std::string field;
    std::string value;

    // FoxPro-style: SEEK <value> uses current order/tag if present.
    if (toks.size() == 1) {
        value = toks[0];
        if (orderstate::hasOrder(a)) {
            field = orderstate::activeTag(a);
            // A single-order .inx carries no tag name: its header names the
            // indexed field (2026-12-21, model-test finding 3: bare SEEK under
            // SET INDEX TO SID.inx printed usage while SEEK SID = <v> worked).
            if (field.empty() && orderstate::isInx(a)) {
                (void)dottalk::inxnull::check_inx_file(a, orderstate::orderName(a), &field);
            }
        }
        if (field.empty()) {
            seek_usage();
            return;
        }
    } else if (toks.size() >= 3 && ieq(toks[1], "IN")) {
        // SEEK <value> IN <field>
        value = toks[0];
        field = toks[2];
    } else if (toks.size() >= 3 && toks[1] == "=") {
        // SEEK <field> = <value>
        field = toks[0];
        value = toks[2];
    } else if (toks.size() >= 2) {
        // SEEK <field> <value>
        field = toks[0];
        value = toks[1];
    } else {
        seek_usage();
        return;
    }

    if (field.empty() || value.empty()) {
        seek_usage();
        return;
    }

    const int fld = find_field_1based(a, field);
    if (fld <= 0) {
        cli::cmdout::print_prefixed_message(
            "SEEK",
            dottalk::helpdata::MessageId::SeekUnknownFieldText,
            {{"field", field}});
        return;
    }

    const std::string fieldU  = upper_copy(field);
    const std::string needleU = norm_seek_text(strip_outer_quotes(value));

    std::uint64_t found_recno = 0;
    std::uint64_t near_recno = 0;
    bool routed = false;
    const bool allow_near = dottalk::near::get_near();

    // Active CDX or CNX order targeting the active tag: the index answers.
    routed = seek_via_active_order(a, fld, fieldU, needleU, allow_near, found_recno, near_recno);

    // Fallback: sequential scan on field.
    if (!routed) {
        routed = seek_via_sequential_scan(a, fld, needleU, found_recno);
    }

    if (found_recno > 0) {
        try {
            if (a.gotoRec64(found_recno) && a.readCurrent()) {
                restore.dismiss(); // keep cursor on found record
                a.setFound(true);
                cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::SeekFoundAtText,
                    {{"recno", std::to_string(found_recno)}});
                return;
            }
        } catch (...) {
            // fall through
        }
    }

    if (allow_near && near_recno > 0) {
        try {
            if (a.gotoRec64(near_recno) && a.readCurrent()) {
                restore.dismiss(); // keep cursor on near record
                a.setFound(false);   // SET NEAR: positioned, but not FOUND() (VFP)
                cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::SeekNearMatchAtText,
                    {{"recno", std::to_string(near_recno)}});
                return;
            }
        } catch (...) {
            // fall through
        }
    }

    // A miss parks on the end-of-file position (dBASE/VFP), 2026-12-09.
    restore.dismiss();
    (void)a.gotoEof();
    a.setFound(false);
    cli::cmdout::print_message(dottalk::helpdata::MessageId::SeekNotFoundText);
}
