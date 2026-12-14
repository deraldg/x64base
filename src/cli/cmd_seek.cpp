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
//   SEEK USAGE works without an open table.
//   Bare SEEK with no open table preserves existing behavior and prints (empty).
//   SEEK <value> uses the active order/tag when one is set.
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
#include "xindex/index_manager.hpp"
#include "xindex/attach.hpp"
#include "xindex/cdx_backend.hpp"   // keyed range-seek fast path (seekRecnoUserKey)
#include "cnx/cnx_backend.hpp"      // keyed lookup on a keyless CNX order (lowerBoundLive)
#include "xindex/lmdb_key.hpp"      // numeric fields compare as numbers
#include "xindex/null_key.hpp"      // AIF-169 P4: a NULL row never matches
#include "textio.hpp"
#include "cli/command_output.hpp"
#include "cli/order_state.hpp"
#include "cli/settings.hpp"
#include "../xbase/cursor_hook.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <iostream>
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
    int32_t saved{0};
    bool active{false};

    explicit CursorRestore(xbase::DbArea& area) : a(&area) {
        try {
            saved = area.recno();
            active = (saved >= 1 && saved <= area.recCount());
        } catch (...) {
            active = false;
        }
    }

    ~CursorRestore() {
        if (!active || !a) return;
        try {
            if (a->gotoRec(saved)) {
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
            (a == '\'' && b == '\'')) {
            s = s.substr(1, s.size() - 2);
        }
    }
    return s;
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

static int find_field_1based(const xbase::DbArea& a, const std::string& name_ci) {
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
        "; SEEK TRACE: recno=" + std::to_string(a.recno()) +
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

    if (curU < needleU) return -1;
    if (curU > needleU) return 1;
    return 0;
}

static bool field_value_matches(xbase::DbArea& a, int fld, const std::string& needleU) {
    return compare_field_value(a, fld, needleU) == 0;
}

static bool seek_via_cdx_active_order(xbase::DbArea& a,
                                      int fld,
                                      const std::string& fieldU,
                                      const std::string& needleU,
                                      bool allow_near,
                                      int& found_recno,
                                      int& near_recno) {
    found_recno = 0;
    near_recno = 0;

    if (!orderstate::hasOrder(a)) return false;
    if (!orderstate::isCdx(a)) return false;

    const std::string path   = orderstate::orderName(a);
    const std::string tagRaw = orderstate::activeTag(a);
    const std::string tagU   = upper_copy(tagRaw);

    if (path.empty() || tagU.empty()) return false;

    // Only use active-order CDX path when SEEK is targeting the active tag.
    if (fieldU != tagU) return false;

    auto& im = xindex::ensure_manager(a);
    std::string err;

    if (!im.hasBackend() || !im.isCdx() || im.containerPath() != path) {
        if (!im.openCdx(path, tagU, &err)) {
            return false;
        }
    } else {
        if (!im.setTag(tagU, &err)) {
            return false;
        }
    }

    if (!im.hasBackend() || !im.isCdx() || im.containerPath() != path || im.activeTag().empty()) {
        return false;
    }

    const bool asc = orderstate::isAscending(a);

    // Fast path: keyed range-seek via LMDB MDB_SET_RANGE (O(log n)) instead of a
    // linear index walk (which was O(scan-distance) -- a near-last key on a 5.5M
    // row table walked ~the whole index). Direction-independent: it is a keyed
    // exact lookup. The landed record is re-verified against the DBF field, so a
    // prefix-only / deleted / unverified landing falls through to the exact+near
    // linear walk below.
    //
    // Duplicate-key note: this returns the smallest-recno match (LMDB key order).
    // The old ASCENDING walk also returned the smallest-recno match, so ascending
    // is unchanged. The old DESCENDING walk returned the LARGEST-recno match; a
    // duplicated-key descending SEEK now lands on the smallest recno instead. The
    // specific duplicate is not part of SEEK's contract ("land on an exact
    // match"); this makes the two directions consistent. Unique keys are
    // unaffected.
    {
        if (auto* cdx = dynamic_cast<xindex::CdxBackend*>(im.backend())) {
            std::uint64_t hit = 0;              // RECNO64: keyed-seek result is 64-bit
            std::string serr;
            if (cdx->seekRecnoUserKey(needleU, hit, serr)) {
                // NOTE(RECNO64 M4-5): SEEK positioning (gotoRec/recCount below) is
                // still int32 nav-consumer; explicit narrow until that slice lands.
                const int32_t rn = static_cast<int32_t>(hit);
                if (rn > 0 && rn <= a.recCount()) {
                    xbase::cursor_hook::Guard suppress_cursor;
                    try {
                        if (a.gotoRec(rn) && a.readCurrent() && !a.isDeleted() &&
                            compare_field_value(a, fld, needleU) == 0) {
                            found_recno = rn;
                            return true; // exact match located by keyed seek
                        }
                    } catch (...) {
                        // fall through to the linear walk
                    }
                }
                // prefix/deleted/unverified landing -> fall through to linear walk
            } else if (!allow_near && serr == "not found") {
                // The backend confirmed no index key carries this value (its
                // explicit "not found" -- MDB_NOTFOUND or exact-key mismatch,
                // NOT a config/encoding error). With SET NEAR OFF there is no
                // exact match and no near record to locate, so skip the O(n)
                // walk. (The "not found" literal is CdxBackend::seekRecnoUserKey's
                // own; any other error string falls through to the walk.)
                return true;
            }
            // unverified hit, or miss with NEAR on -> fall through to the exact+
            // near linear walk (preserves all near / error behavior).
        }
    }

    auto cur = im.scan(xindex::Key{}, xindex::Key{});
    if (!cur) return false;

    xindex::Key k;
    xindex::RecNo r;

    bool ok = asc ? cur->first(k, r) : cur->last(k, r);

    {
        xbase::cursor_hook::Guard suppress_cursor;

        while (ok) {
            const int32_t rn = static_cast<int32_t>(r);
            if (rn > 0 && rn <= a.recCount()) {
                try {
                    if (a.gotoRec(rn) && a.readCurrent()) {
                        if (a.isDeleted()) {
                            // skip deleted for this dev-tool behavior, same as old fallback
                        } else {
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
                    }
                } catch (...) {
                    // keep scanning
                }
            }

            ok = asc ? cur->next(k, r) : cur->prev(k, r);
        }
    }

    return true; // CDX path was used, but no exact match found
}

// SEEK under an active CNX order (2026-12-08, DEV-43 section 9). This used to
// fall through to seek_via_sequential_scan: CNX stores no keys, and its
// backend's seek could not locate a value. CnxBackend::lowerBoundLive now
// binary-searches the permutation on live field values with the rules the
// order itself was built by, so this lands in about log2(n) record reads.
// Every landing is still confirmed here by compare_field_value, like the CDX
// path. Returns false -- the caller scans -- whenever the keyed route cannot
// vouch for its answer: no CNX backend live for this order, SEEK names a field
// other than the active tag, a needle that does not derive under the field's
// type, or a candidate that sorts below the needle (the two compare rules
// disagreeing, which must never cost a wrong answer).
static bool seek_via_cnx_active_order(xbase::DbArea& a,
                                      int fld,
                                      const std::string& fieldU,
                                      const std::string& needleU,
                                      bool allow_near,
                                      int& found_recno,
                                      int& near_recno) {
    found_recno = 0;
    near_recno = 0;

    if (!orderstate::hasOrder(a) || !orderstate::isCnx(a)) return false;
    const std::string tagU = upper_copy(orderstate::activeTag(a));
    if (tagU.empty() || fieldU != tagU) return false;

    auto& im = xindex::ensure_manager(a);
    const auto* cnx = dynamic_cast<const xindex::CnxBackend*>(im.backend());
    if (!cnx || upper_copy(cnx->activeTag()) != tagU) return false;

    const bool asc = orderstate::isAscending(a);

    xbase::cursor_hook::Guard suppress_cursor;

    // From the bound forward: equal values first (lowest recno first, the same
    // record the scan found), then the first greater value -- the ascending
    // SET NEAR candidate. A deleted record can still be in the permutation (one
    // deleted before the last build); skip it. walkFrom answers from the
    // session tree under BPTREE (tree-direct SEEK, 2026-12-13), with no O(n)
    // refresh after edits and no record reads to find the bound.
    enum class Fwd { Miss, Hit, Bail };
    Fwd fwd = Fwd::Miss;
    if (!cnx->walkFrom(needleU, false, [&](xindex::RecNo r) {
            const int rn = static_cast<int>(r);
            if (rn <= 0 || rn > a.recCount()) { fwd = Fwd::Bail; return false; }
            try {
                if (!a.gotoRec(rn) || !a.readCurrent()) { fwd = Fwd::Bail; return false; }
                if (a.isDeleted()) return true;
                const int cmp = compare_field_value(a, fld, needleU);
                if (cmp == 0) { found_recno = rn; fwd = Fwd::Hit; return false; }
                if (cmp < 0) { fwd = Fwd::Bail; return false; }   // rules disagree: let the scan answer
                if (asc && allow_near) near_recno = rn;
                return false;
            } catch (...) {
                fwd = Fwd::Bail;
                return false;
            }
        })) {
        return false;
    }
    if (fwd == Fwd::Bail) { found_recno = 0; near_recno = 0; return false; }
    if (fwd == Fwd::Hit) return true;

    // Descending SET NEAR: the last value below the needle, which is the next
    // record a descending walk meets after where the needle would be.
    if (!asc && allow_near) {
        (void)cnx->walkFrom(needleU, true, [&](xindex::RecNo r) {
            const int rn = static_cast<int>(r);
            if (rn <= 0 || rn > a.recCount()) return false;
            try {
                if (!a.gotoRec(rn) || !a.readCurrent()) return false;
                if (a.isDeleted()) return true;
                near_recno = rn;
                return false;
            } catch (...) {
                return false;
            }
        });
    }

    return true;   // keyed answer: no exact match
}

static bool seek_via_sequential_scan(xbase::DbArea& a,
                                     int fld,
                                     const std::string& needleU,
                                     int& found_recno) {
    found_recno = 0;

    const int32_t total = a.recCount();

    {
        xbase::cursor_hook::Guard suppress_cursor;

        for (int32_t rn = 1; rn <= total; ++rn) {
            try {
                if (!a.gotoRec(rn) || !a.readCurrent()) continue;
                if (a.isDeleted()) continue;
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
    std::vector<std::string> toks;
    for (std::string t; iss >> t; ) {
        toks.push_back(t);
    }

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

    int found_recno = 0;
    int near_recno = 0;
    bool routed = false;
    const bool allow_near = dottalk::near::get_near();

    // Prefer active CDX order when SEEK targets the active tag.
    if (orderstate::hasOrder(a) && orderstate::isCdx(a)) {
        routed = seek_via_cdx_active_order(a, fld, fieldU, needleU, allow_near, found_recno, near_recno);
    }

    // Active CNX order: keyed lookup over the permutation (DEV-43 section 9).
    if (!routed && orderstate::hasOrder(a) && orderstate::isCnx(a)) {
        routed = seek_via_cnx_active_order(a, fld, fieldU, needleU, allow_near, found_recno, near_recno);
    }

    // Fallback: sequential scan on field.
    if (!routed) {
        routed = seek_via_sequential_scan(a, fld, needleU, found_recno);
    }

    if (found_recno > 0) {
        try {
            if (a.gotoRec(found_recno) && a.readCurrent()) {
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
            if (a.gotoRec(near_recno) && a.readCurrent()) {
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
