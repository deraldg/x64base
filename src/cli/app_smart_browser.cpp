// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/app_smart_browser.cpp
// @dottalk.usage v1
// owner: DOT|SMARTBROWSER
// command: SMARTBROWSER
// aliases: SM, SMART
// category: browser
// status: supported
// noargs: interactive
// effect: browse
// mutates: cursor
// usage-access: SMARTBROWSER USAGE
// summary:
//   Interactive tuple-stream smart browser with paging, relation child browsing,
//   schema/json display toggles, filtering, navigation, and breadcrumbs.
//
// usage:
//   SMARTBROWSER
//   SMARTBROWSER USAGE
//   SMARTBROWSER <spec>
//   SMARTBROWSER <spec> FOR <expr>
//   SMARTBROWSER <spec> PAGESIZE <n>
//   SMARTBROWSER <spec> SHOW SCHEMA
//   SMARTBROWSER <spec> SHOW JSON
//   SMARTBROWSER <spec> STATUS VERBOSE
//
// notes:
//   SMARTBROWSER with no arguments opens the interactive browser using default spec.
//   SM and SMART are shell shortcuts that resolve to SMARTBROWSER.
//   The browser is read-only for table data but traverses tuple streams and may move cursors.
//   Work-area cursors are restored best-effort when the browser exits.
//   Interactive pager commands include TOP, BOTTOM, SKIP, GOTO, FOR, CLEAR FOR, ORDER, SPEC, SHOW, OPEN CHILD, BACK, STATUS, HELP, and QUIT.
//   SHOW SCHEMA and SHOW JSON are bound to the AREA, not to the session: OPEN CHILD,
//   BACK and SPEC change the area and both panels are re-derived for it (R146).
//
// risk:
//   interactive_prompt: yes
//   mutates_cursor: temporary during browsing
//   cursor_restore: best effort
//   mutates_table_data: no
//
// related:
//   SMARTLIST
//   TUPLE
//   RBROWSE
//

#include <algorithm>
#include <cctype>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "area_bound_view.hpp"
#include "db_tuple_stream.hpp"
#include "schema_loader.hpp"
#include "relations_status.hpp"
#include "set_relations.hpp"
#include "workareas.hpp"
#include "expr_tuple_glue.hpp"
#include "cli/text_show.hpp"   // DQ-0243

namespace {

// Preserve/restore *all* open workarea cursors.
//
// Smart Browser is intended to be read-only. It drives a DbTupleStream that
// may move record pointers in various DbAreas as it reads/joins. We snapshot
// each open workarea's recno on entry and restore them on exit, then run a
// relations refresh (if enabled) to re-sync children to the restored parent.
struct WorkAreaCursorRestore {
    struct SlotState {
        // RECNO64 / AIF-120 R67.3. This was int32_t read through recno(), the
        // SIGNALLING 32-bit adapter. Past 2^31 recno() returns -1 by design, the
        // `<= 0` guard below fired, and the browser silently did not restore the
        // cursor it promises to preserve -- then relations refresh re-synced every
        // child to wherever the browse had left the parent. Nothing reported it.
        dottalk::RecordNo recno{0};
        bool open{false};
    };

    std::vector<SlotState> slots;

    WorkAreaCursorRestore() {
        const std::size_t n = workareas::count();
        slots.resize(n);
        for (std::size_t i = 0; i < n; ++i) {
            if (xbase::DbArea* a = workareas::db(i)) {
                try {
                    slots[i].open  = a->isOpen();
                    slots[i].recno = a->recno64();
                } catch (...) {
                    slots[i].open = false;
                    slots[i].recno = 0;
                }
            }
        }
    }

    ~WorkAreaCursorRestore() {
        for (std::size_t i = 0; i < slots.size(); ++i) {
            if (!slots[i].open) continue;
            // 0 is the engine's own "no current record" (bof() is _crn64 == 0).
            // It no longer doubles as the overflow signal.
            if (slots[i].recno == 0) continue;
            if (xbase::DbArea* a = workareas::db(i)) {
                try {
                    if (a->isOpen()) {
                        (void)a->gotoRec64(slots[i].recno);
                        (void)a->readCurrent();
                    }
                } catch (...) {}
            }
        }

        // Re-sync child areas to the restored parent cursor.
        try { relations_api::refresh_if_enabled(); } catch (...) {}
    }
};

static std::string trim(std::string s) {
    auto issp = [](unsigned char c){ return c==' '||c=='\t'||c=='\r'||c=='\n'; };
    while(!s.empty() && issp((unsigned char)s.front())) s.erase(s.begin());
    while(!s.empty() && issp((unsigned char)s.back())) s.pop_back();
    return s;
}
static std::string up(std::string s) { for (auto& c : s) c = (char)std::toupper((unsigned char)c); return s; }

static void print_smart_browser_usage()
{
    std::cout
        << "Usage:\n"
        << "  SMARTBROWSER\n"
        << "  SMARTBROWSER USAGE\n"
        << "  SMARTBROWSER <spec>\n"
        << "  SMARTBROWSER <spec> FOR <expr>\n"
        << "  SMARTBROWSER <spec> PAGESIZE <n>\n"
        << "  SMARTBROWSER <spec> SHOW SCHEMA\n"
        << "  SMARTBROWSER <spec> SHOW JSON\n"
        << "  SMARTBROWSER <spec> STATUS VERBOSE\n";
}

static bool is_smart_browser_usage_request(std::string raw)
{
    raw = up(trim(raw));
    if (raw.rfind("SMARTBROWSER ", 0) == 0) raw = up(trim(raw.substr(12)));
    return raw == "USAGE" || raw == "HELP" || raw == "?";
}

struct PagerState { bool show_schema=false, show_json=false, status_verbose=false; };
struct StreamCtx { std::string spec; std::string filter; };

static void print_tuple_row(const dottalk::TupleRow& r) {
    if (!r.fragments.empty() && r.fragments.front().recno > 0) {
        std::cout << "RECNO=" << r.fragments.front().recno << " | ";
    }
    for (size_t i = 0; i < r.columns.size() && i < r.values.size(); ++i) {
        if (i) std::cout << " | ";
        std::cout << r.columns[i].name << "=" << (r.values[i].empty() ? "\"\"" : cli::shown_cell(r.columns[i], r.values[i]));
    }
    std::cout << "\n";
}

static void show_breadcrumbs(const std::vector<StreamCtx>& stack, const StreamCtx& cur) {
    std::cout << "BREADCRUMBS:\n";
    if (stack.empty()) { std::cout << "  (root) " << (cur.spec.empty() ? "*" : cur.spec) << "\n"; return; }
    for (size_t i=0;i<stack.size();++i) std::cout << "  " << i+1 << ") " << (stack[i].spec.empty()?"*":stack[i].spec) << "\n";
    std::cout << "  > " << (cur.spec.empty()?"*":cur.spec) << "\n";
}

enum class PagerAction { NextPage, Quit, Repaint };
struct PromptResult { PagerAction action; bool nav_event; };

static PromptResult dispatch(dottalk::DbTupleStream& stream, PagerState& ps,
                             std::vector<StreamCtx>& crumbs, StreamCtx& cur) {
    std::cout
        << "-- More -- (Enter=next, Q=quit, TOP/BOTTOM/SKIP n/GOTO n, FOR <expr>, CLEAR FOR, ORDER PHYSICAL/INX/CNX, "
        << "SPEC <spec>, SHOW|HIDE SCHEMA|JSON, SHOW CHILDREN [LIMIT n], SHOW CHILDREN FOR <area> PREVIEW n, "
        << "OPEN CHILD <area>, BACK, SHOW BREADCRUMBS, STATUS VERBOSE|COMPACT, HELP) ";
    std::string line; if (!std::getline(std::cin, line)) return {PagerAction::Quit, false};
    const std::string raw = line;
    auto trim_copy = [](std::string s){ auto sp=[](unsigned char c){return c==' '||c=='\t'||c=='\r'||c=='\n';};
        while(!s.empty()&&sp((unsigned char)s.front())) s.erase(s.begin());
        while(!s.empty()&&sp((unsigned char)s.back())) s.pop_back(); return s; };
    std::string u = up(trim_copy(line));
    if (u.empty()) return {PagerAction::NextPage, false};
    if (u == "Q" || u == "QUIT") return {PagerAction::Quit, false};

    if (u == "HELP") {
        std::cout
          << "Smart Browser Help\n"
          << "  OPEN CHILD <area> / BACK / SHOW BREADCRUMBS\n"
          << "  SHOW CHILDREN [LIMIT n]\n"
          << "  SHOW CHILDREN FOR <area> PREVIEW n\n";
        return {PagerAction::Repaint, false};
    }

    if (u == "SHOW BREADCRUMBS") { show_breadcrumbs(crumbs, cur); return {PagerAction::Repaint, false}; }

    if (u.rfind("OPEN CHILD ", 0) == 0) {
        std::string area = trim_copy(raw.substr(11));
        if (area.empty()) { std::cout << "Usage: OPEN CHILD <area>\n"; return {PagerAction::Repaint, false}; }
        crumbs.push_back(cur);
        cur.spec = area + ".*";
        cur.filter.clear();
        stream.set_spec(cur.spec);
        stream.set_filter_for(cur.filter);
        stream.top();
        return {PagerAction::Repaint, true};
    }

    if (u == "BACK") {
        if (crumbs.empty()) { std::cout << "BACK: at root.\n"; return {PagerAction::Repaint, false}; }
        StreamCtx prev = crumbs.back(); crumbs.pop_back();
        cur = prev;
        stream.set_spec(cur.spec);
        stream.set_filter_for(cur.filter);
        stream.top();
        return {PagerAction::Repaint, true};
    }

    if (u.rfind("SPEC ", 0) == 0) {
        cur.spec = trim_copy(raw.substr(5));
        stream.set_spec(cur.spec);
        return {PagerAction::Repaint, true};
    }

    if (u == "CLEAR FOR" || u == "CLEARFOR") {
        cur.filter.clear();
        stream.set_filter_for("");
        stream.top();
        return {PagerAction::Repaint, true};
    }

    if (u.rfind("FOR ", 0) == 0) {
        cur.filter = trim_copy(raw.substr(4));
        stream.set_filter_for(cur.filter);
        stream.top();
        return {PagerAction::Repaint, true};
    }

    if (u.rfind("SHOW CHILDREN FOR ", 0) == 0) {
        std::string rest = trim_copy(raw.substr(18));
        auto pos_prev = up(rest).find("PREVIEW");
        if (pos_prev == std::string::npos) { std::cout << "Usage: SHOW CHILDREN FOR <area> PREVIEW n\n"; return {PagerAction::Repaint, false}; }
        std::string area = trim_copy(rest.substr(0, pos_prev));
        int limit = 5; try { std::string ns = trim_copy(rest.substr(pos_prev + 7)); limit = std::stoi(ns); } catch (...) {}
        if (limit < 1) limit = 1; if (limit > 100) limit = 100;
        try {
            auto rows = relations_api::preview_child(area, limit);
            if (rows.empty()) std::cout << "CHILDREN PREVIEW (" << area << "): (none)\n";
            else { std::cout << "CHILDREN PREVIEW (" << area << "):\n"; for (const auto& r : rows) std::cout << "  " << r.line << "\n"; }
        } catch (...) { std::cout << "CHILDREN PREVIEW: (unavailable)\n"; }
        return {PagerAction::Repaint, false};
    }

    if (u.rfind("SHOW CHILDREN", 0) == 0) {
        std::cout << "CHILDREN (by relation):\n";
        const auto stats = relations_status::relation_stats_for_current_parent();
        if (stats.empty()) std::cout << "  (none)\n";
        else for (const auto& s : stats) std::cout << "  " << s.child_area << " — matches: " << s.match_count << "\n";
        return {PagerAction::Repaint, false};
    }

    if (u == "TOP") { stream.top(); return {PagerAction::Repaint, true}; }
    if (u == "BOTTOM") { stream.bottom(); return {PagerAction::Repaint, true}; }
    // stoll, not stol: `long` is 32-bit under MSVC, so the pager's own GOTO
    // truncated a record number the stream can now hold.
    if (u.rfind("SKIP ", 0) == 0) { try { dottalk::RecordDelta n = std::stoll(trim_copy(raw.substr(5))); stream.skip(n); } catch (...) {} return {PagerAction::Repaint, true}; }
    if (u.rfind("GOTO ", 0) == 0) { try { long long v = std::stoll(trim_copy(raw.substr(5))); if (v >= 1) { const dottalk::RecordNo n = static_cast<dottalk::RecordNo>(v); (void)(stream.is_ordered() ? stream.goto_pos(n) : stream.goto_recno(n)); } } catch (...) {} return {PagerAction::Repaint, true}; }

    if (u.rfind("STATUS ", 0) == 0) {
        const std::string mode = up(trim_copy(u.substr(7)));
        ps.status_verbose = (mode == "VERBOSE");
        return {PagerAction::Repaint, false};
    }

    std::cout << "(hint: OPEN CHILD/BACK/SHOW BREADCRUMBS/SHOW CHILDREN/SHOW CHILDREN FOR ... PREVIEW n/FOR/CLEAR FOR/SPEC ... )\n";
    return {PagerAction::Repaint, false};
}

static void run_smart_browser(std::istringstream& iss) {
    std::string spec = "*"; int page_size = 20; std::string for_expr; PagerState ps;

    std::string rest; std::getline(iss, rest);
    auto upper = rest; for (auto& c : upper) c = (char)std::toupper((unsigned char)c);
    auto pos_for = upper.find(" FOR ");
    if (pos_for != std::string::npos) { for_expr = rest.substr(pos_for + 5); rest.erase(pos_for); upper.erase(pos_for); }
    std::istringstream ss(rest);
    std::string tok; bool spec_set=false;
    while (ss >> tok) {
        std::string U = tok; for (auto& c : U) c=(char)std::toupper((unsigned char)c);
        if (U == "PAGESIZE") { ss >> page_size; continue; }
        if (U == "SHOW") { std::string w; ss >> w; std::string W=w; for(auto& c:W)c=(char)std::toupper((unsigned char)c); if(W=="SCHEMA") ps.show_schema=true; else if(W=="JSON") ps.show_json=true; continue; }
        if (U == "STATUS") { std::string w; ss >> w; std::string W=w; for(auto& c:W)c=(char)std::toupper((unsigned char)c); ps.status_verbose=(W=="VERBOSE"); continue; }
        if (!spec_set) { spec_set=true; std::string tail; std::getline(ss, tail); spec = trim(tok + tail); break; }
    }
    if (page_size <= 0) page_size = 20; if (page_size > 200) page_size = 200;

    dottalk::DbTupleStream stream(spec, "");
    if (!for_expr.empty()) stream.set_filter_for(for_expr);
    stream.top();

    // R146 -- THESE ARE BOUND TO THE AREA, AND THE AREA CHANGES UNDER THEM.
    // OPEN CHILD, BACK and SPEC all re-point the stream through set_spec(), so
    // resolving once here (as this did until R146) printed the PARENT table's
    // field list and Source: line above the CHILD table's rows, silently. The
    // holder re-derives on an area-NAME change and on nothing else -- not on a
    // cursor move, which leaves a schema correct, and not on nav_event, which is
    // also set by TOP, SKIP, FOR and ORDER.
    dottalk::AreaBoundView<dottalk::LogicalSchema, std::optional<std::string>> view(
        [](const std::string& a) { return dottalk::SchemaResolver::resolve(a); },
        [](const std::string& a) { return dottalk::SidecarLoader::load_json_sidecar(a); });

    std::vector<StreamCtx> breadcrumbs;
    StreamCtx cur_ctx{spec, for_expr};

    for (;;) {
        auto page = stream.next_page(static_cast<std::size_t>(page_size));
        if (page.empty()) std::cout << "(end)\n";
        else for (const auto& r : page) print_tuple_row(r);

        // R146. AFTER next_page, so the panels describe the area the rows just
        // came from rather than the one the stream held a command ago.
        view.sync(stream.current_area_name());

        if (ps.show_schema) {
            const auto& schema = view.schema();
            std::cout << "Schema:\n";
            if (schema.fields.empty()) std::cout << "  (no logical schema)\n";
            else {
                std::cout << "  Source: " << schema.source << "\n  Order: ";
                for (size_t i=0;i<schema.fields.size();++i){ if(i) std::cout << " -> "; std::cout << schema.fields[i].name; }
                std::cout << "\n";
            }
        }
        if (ps.show_json) {
            const auto& sidecar = view.sidecar();
            std::cout << "JSON/sidecar:\n";
            if (!sidecar.has_value()) std::cout << "  (none)\n";
            else std::cout << "  " << *sidecar << "\n";
        }

        std::cout << stream.status_line() << "\n";
        auto pr = dispatch(stream, ps, breadcrumbs, cur_ctx);
        if (pr.action == PagerAction::Quit) break;
    }
}

} // namespace

void app_SMART_BROWSER(xbase::DbArea& /*A*/, std::istringstream& iss)
{
    const std::string raw_args = iss.str();
    if (is_smart_browser_usage_request(raw_args)) {
        print_smart_browser_usage();
        return;
    }

    WorkAreaCursorRestore __restore; // keep SMARTBROWSERR read-only w.r.t. workarea cursors
    run_smart_browser(iss);
}

// AIF-074: app_SMARTBROWSERR (double R) removed 2026-07-29. It was a wrapper
// delegating straight to app_SMART_BROWSER, declared in no header and called by
// nothing -- debris from the SMARTBROWSE -> SMARTBROWSER rename, where the new
// name picked up an extra R. Same rename left four dead shortcut targets, two
// mislabeled runtime messages, a stale prose header and a stale pager banner.

