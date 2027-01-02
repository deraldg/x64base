// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: APPEND and IMPORT CSV on the shared bulk row writer (keys counted forward)
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/append_support.cpp
//
// Shared APPEND / APPEND BLANK implementation.
// Generates numeric unique keys and updates indexes.
//
// Raw append policy:
//   - RAW append still populates autokey / unique fields.
//   - RAW append does NOT update attached indexes inline.
//   - Rebuild is expected after RAW MANY bulk operations.
//
// Incremental indexing policy:
//   - Smart append uses the same snapshot-based multi-tag insert model as
//     DELETE/REPLACE/RECALL.
//   - Canonical key construction lives in IndexManager, not here.
//   - APPEND no longer uses the older active-tag/simple inline update path.

#include "cli/new_row.hpp"
#include "cli/table_state.hpp"
#include "workarea_util.hpp"
#include "cli/append_support.hpp"
#include "cli/key_index.hpp"
#include "cli/row_key_plan.hpp"   // WM-11: the key planners, shared with COMMIT
#include "cli/bulk_rows.hpp"
#include "cli/append_fence.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <iostream>
#include <cstdlib>
#include <iomanip>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "xbase.hpp"
#include "xbase_locks.hpp"
#include "cli/command_output.hpp"
#include "cli/settings.hpp"
#include "cli/unique_registry.hpp"
#include "xindex/index_manager.hpp"
#include "xindex/attach.hpp"

using dottalk::helpdata::MessageId;

extern "C" xbase::XBaseEngine* shell_engine(void);

using cli::Settings;

namespace
{
    static std::string up_copy(std::string s)
    {
        for (char& ch : s)
            ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        return s;
    }

    static std::string trim_copy(std::string s)
    {
        auto is_space = [](unsigned char ch){ return std::isspace(ch) != 0; };

        while (!s.empty() && is_space(static_cast<unsigned char>(s.front())))
            s.erase(s.begin());

        while (!s.empty() && is_space(static_cast<unsigned char>(s.back())))
            s.pop_back();

        return s;
    }

    static bool append_trace_enabled()
    {
        // Diagnostic, OFF by default (2026-12-06). It was on unless
        // DOTTALK_APPEND_TRACE=0, so the bare exe printed [APPEND TRACE] lines on
        // every APPEND and into every transcript; datarun.ps1 and wslbuild.sh
        // set it to 0 to hide that, which the user manual cannot rely on.
        // Set DOTTALK_APPEND_TRACE=1 (or ON/TRUE/YES) to turn it on.
        const char* v = std::getenv("DOTTALK_APPEND_TRACE");
        if (!v) return false;
        const std::string s = up_copy(trim_copy(v));
        return s == "1" || s == "ON" || s == "TRUE" || s == "YES";
    }

    static std::string key_preview(const xindex::Key& key)
    {
        std::ostringstream os;

        for (std::uint8_t b : key) {
            const unsigned char c = static_cast<unsigned char>(b);
            if (c >= 32 && c <= 126) {
                os << static_cast<char>(c);
            } else {
                os << "\\x"
                   << std::hex << std::uppercase << std::setw(2) << std::setfill('0')
                   << static_cast<int>(c)
                   << std::dec << std::nouppercase << std::setfill(' ');
            }
        }
        return cli::cmdout::message_text(MessageId::AppendTraceKey,
            {{"length", std::to_string(key.size())}, {"text", os.str()}});
    }

    static void append_trace_field_values(xbase::DbArea& A, std::uint64_t rn)
    {
        if (!append_trace_enabled()) return;

        std::ostringstream fields;
        const auto defs = A.fields();
        const int limit = static_cast<int>(std::min<std::size_t>(defs.size(), 6));
        for (int f1 = 1; f1 <= limit; ++f1) {
            std::string name;
            try { name = defs[static_cast<std::size_t>(f1 - 1)].name; } catch (...) { name = "?"; }
            std::string val;
            try { val = A.get(f1); } catch (...) {
                val = cli::cmdout::message_text(MessageId::AppendTraceReadError);
            }
            fields << " #" << f1 << "(" << name << ")=\"" << val << "\"";
        }
        cli::cmdout::print_message(MessageId::AppendTraceFields,
            {{"recno", std::to_string(rn)}, {"current", std::to_string(A.recno64())}, {"fields", fields.str()}});
    }

    static void append_trace_snapshot(const xindex::IndexManager::DeleteSnapshot& snap)
    {
        if (!append_trace_enabled()) return;

        cli::cmdout::print_message(MessageId::AppendTraceSnapshot,
            {{"count", std::to_string(snap.size())}});
        for (const auto& e : snap) {
            cli::cmdout::print_message(MessageId::AppendTraceTag,
                {{"tag", e.tag_upper}, {"key", key_preview(e.key)}});
        }
    }

    using Fills = std::vector<std::pair<int, std::string>>;   // field1 -> stored text

    static void set_new_field(xbase::DbArea& A, int field1, const std::string& value)
    {
        if (A.fieldIsNullable(field1)) (void)A.setFieldNull(field1, false);
        A.set(field1, value);
    }

    // The values a new row starts with: its defaults, then the numbers the file
    // mints for the fields no default filled.
    static Fills with_fills(const Fills& fills, Fills minted)
    {
        Fills out = fills;
        for (auto& m : minted) {
            const bool filled = std::any_of(fills.begin(), fills.end(), [&](const auto& f) {
                return f.first == m.first && f.second.find_first_not_of(' ') != std::string::npos;
            });
            if (!filled) out.push_back(std::move(m));
        }
        return out;
    }

    // With the lock held and before the row is added: no number is handed out
    // from a counter that cannot be moved past it.
    static bool counter_is_ready(xbase::DbArea& A)
    {
        std::string why;
        if (dottalk::rowkeys::counter_ready(A, why)) return true;
        cli::cmdout::print_line("APPEND: refused -- " + why + ".");
        return false;
    }

    // AIF-184 RD2. A blank row gives no field a value, so every DEFAULT applies
    // and a REQUIRED field without one refuses the row (ruling RD-d) before
    // anything is written. The refusal is printed here.
    static bool complete_blank_row(xbase::DbArea& A, Fills& fills)
    {
        const auto rules = dottalk::newrow::Rules::load(A);
        if (!rules.any()) return true;
        dottalk::newrow::Row row;
        std::vector<int> filled;
        std::string why;
        if (!rules.complete(row, filled, why)) {
            cli::cmdout::print_prefixed_message("APPEND", MessageId::AppendRuleRefusal,
                {{"detail", why}});
            cli::cmdout::print_message(MessageId::AppendRuleHint);
            return false;
        }
        for (const int f1 : filled) fills.emplace_back(f1, row.values[f1]);
        return true;
    }

    // DQ-0149 K3 third part: `count` blank rows (their DEFAULTs in `fills`)
    // may not repeat a key, against the stored rows or each other. A blank key
    // part is a value (owner card "Blank is a value"), so on a table with a
    // UNIQUE key a second blank row is refused; the fields the append numbers
    // (the primary key, an AUTOINC field) are not known yet and are not checked. The refusal
    // is printed here. `checks` holds the foreign key check's locks (a DEFAULT
    // may be a reference): the caller keeps it until its rows are in.
    static bool keys_allow_blank_rows(xbase::DbArea& A, const Fills& fills, std::size_t count,
                                      std::vector<dottalk::keys::KeyChange>& checks)
    {
        if (!dottalk::keys::has_write_checks(A)) return true;
        std::vector<dottalk::keys::RowWrite> rows;
        std::uint64_t next = A.recCount64();
        for (std::size_t i = 0; i < count; ++i) {
            dottalk::keys::RowWrite w;
            w.new_recno = ++next;
            for (const auto& f : fills) w.row.values[f.first] = f.second;
            w.row.from_current = false;
            dottalk::keys::mark_minted(A, w.row);
            rows.push_back(std::move(w));
        }
        dottalk::keys::KeyRefusal refusal;
        std::string err;
        if (dottalk::keys::check_writes(A, rows, checks, refusal, err)) return true;
        cli::cmdout::print_prefixed_message("APPEND",
            err.empty() ? MessageId::AppendKeyRefusal : MessageId::AppendKeyFailure,
            {{"detail", err.empty() ? refusal.message() : err}});
        cli::cmdout::print_message(MessageId::AppendKeyHint);
        return false;
    }

    // The area's slot when TABLE ON holds its changes for COMMIT, else -1.
    static int buffered_slot(xbase::DbArea& A)
    {
        const int area0 = cli::slot_of_area(&A);
        return area0 >= 0 && dottalk::table::is_enabled(area0) ? area0 : -1;
    }

    // APPEND under TABLE ON (AIF-184 RD2). The rows wait in the buffer: COMMIT
    // adds them, fills their defaults, checks REQUIRED and mints their numbers;
    // ROLLBACK drops them. No lock is taken here, as for any staged change. The
    // cursor stands on the last one, so REPLACE fills it.
    static bool append_buffered(xbase::DbArea& A, int area0, std::size_t count)
    {
        const std::size_t held = dottalk::table::get_tb(area0).record_count();
        if (count > dottalk::table::TableBuffer::kMaxChanges ||
            held + count > dottalk::table::TableBuffer::kMaxChanges) {
            cli::cmdout::print_prefixed_message("APPEND", MessageId::AppendBufferCapacity,
                {{"count", std::to_string(count)}, {"held", std::to_string(held)}, {"limit", std::to_string(dottalk::table::TableBuffer::kMaxChanges)}});
            return false;
        }
        std::uint64_t key = dottalk::table::next_insert_key(area0, A.recCount64());
        for (std::size_t i = 0; i < count; ++i, ++key) {
            std::string err;
            if (!dottalk::table::stage_new_row(area0, key, {}, err)) {
                cli::cmdout::print_prefixed_message("APPEND", MessageId::AppendBufferedStop,
                    {{"count", std::to_string(i)}, {"detail", err}});
                return false;
            }
        }
        (void)dottalk::table::goto_new_row(A, area0, key - 1);
        if (Settings::instance().talk_on.load())
            cli::cmdout::print_prefixed_message("APPEND", MessageId::AppendBuffered,
                {{"count", std::to_string(count)}, {"row", std::to_string(key - 1)}});
        return true;
    }

    // Shared post-append record initialization.
    // This keeps autokey generation in APPEND, not in rebuild.
    // `fills` are the DEFAULT values of the row's fields (complete_blank_row).
    static bool finalize_appended_record(xbase::DbArea& A, bool update_index_inline, std::uint64_t rn,
                                         const Fills& fills = {})
    {
        bool wrote = false;

        try
        {
            if (!A.readCurrent())
                return false;

            // PLAN FIRST, APPLY ONCE. Every compute_next_numeric() call inside
            // these planners reloads the record buffer from disk, so nothing
            // may be SET until the last scan has finished.
            const auto plan = with_fills(
                fills, dottalk::rowkeys::plan_new_row_keys(A, append_trace_enabled()));

            if (!plan.empty()) {
                // Re-read rather than trusting the buffer the last scan left
                // behind. A planner that returns early never scans at all, so
                // what the buffer holds here depends on which branch ran --
                // and depending on that is the defect this fix removes.
                if (!A.readCurrent())
                    return false;

                for (const auto& p : plan) {
                    set_new_field(A, p.first, p.second);
                }
                wrote = true;
            }

            if (wrote) {
                if (!A.writeCurrent())
                    return false;
            }

#if DOTTALK_HAS_XINDEX
            if (update_index_inline) {
                if (!A.gotoRec64(rn))
                    return false;
                if (!A.readCurrent())
                    return false;

                append_trace_field_values(A, rn);

                try {
                    auto& im = xindex::ensure_manager(A);

                    if (append_trace_enabled()) {
                        cli::cmdout::print_message(MessageId::AppendTraceBackend,
                            {{"backend", cli::cmdout::message_text(im.hasBackend() ? MessageId::AppendTraceYes : MessageId::AppendTraceNo)},
                             {"type", im.isCdx() ? "CDX" : (im.isCnx() ? "CNX" : cli::cmdout::message_text(MessageId::AppendTraceOther))},
                             {"container", im.containerPath()}, {"tag", im.activeTag()}});
                    }

                    // Snapshot the completed current row across all relevant tags,
                    // then insert those keys into the active backend.
                    auto snap = im.capture_delete_snapshot_for_current_record();
                    append_trace_snapshot(snap);

                    bool insert_ok = false;
                    if (!snap.empty()) {
                        insert_ok = im.apply_insert_snapshot(
                            snap,
                            static_cast<xindex::RecNo>(rn)
                        );
                    }

                    if (append_trace_enabled()) {
                        cli::cmdout::print_message(MessageId::AppendTraceResult,
                            {{"result", insert_ok ? "true" : "false"}});
                    }
                } catch (const std::exception& e) {
                    if (append_trace_enabled()) {
                        cli::cmdout::print_message(MessageId::AppendTraceException,
                            {{"detail", e.what()}});
                    }
                    // Best effort only. Data append succeeds even if inline
                    // index maintenance does not complete.
                } catch (...) {
                    if (append_trace_enabled()) {
                        cli::cmdout::print_message(MessageId::AppendTraceException,
                            {{"detail", cli::cmdout::message_text(MessageId::AppendTraceUnknown)}});
                    }
                    // Best effort only. Data append succeeds even if inline
                    // index maintenance does not complete.
                }
            }
#else
            (void)update_index_inline;
            (void)rn;
#endif

            return true;
        }
        catch (...)
        {
            return false;
        }
    }

} // namespace

bool dottalk_append_many_core(xbase::DbArea& A, std::size_t count)
{
    if (!A.isOpen())
    {
        cli::cmdout::print_prefixed_message("APPEND", dottalk::helpdata::MessageId::NoOpenTable);
        return false;
    }

    if (count == 0)
        return true;

    if (const int area0 = buffered_slot(A); area0 >= 0) return append_buffered(A, area0, count);
    Fills fills;
    if (!complete_blank_row(A, fills)) return false;
    std::vector<dottalk::keys::KeyChange> append_checks;
    if (!keys_allow_blank_rows(A, fills, count, append_checks)) return false;

    std::optional<cli::fence::TableFence> fence;
    fence.emplace(A, /*required=*/true, /*beside_waiting_rows=*/true);
    if (!fence->ready)
    {
        cli::cmdout::print_prefixed_message(
            "APPEND",
            dottalk::helpdata::MessageId::AppendTableLocked,
            {{"detail", A.isReadOnly() && !A.protectRule().on ? cli::cmdout::message_text(MessageId::TableReadOnlyReason) : fence->error}});
        return false;
    }
    if (!counter_is_ready(A)) return false;

    bool ok = true;
    std::size_t done = 0;
    std::uint64_t rn = 0;

    // BULK PATH (bulk-write lane PR 4, ruling B-d, 2026-12-14).
    //
    // The per-row loop below costs two flushes per row AND one full-table scan
    // per minted key field per row (compute_next_numeric in row_key_plan.cpp),
    // so APPEND n into a table of m rows is O(n*(m+n)). The first row always
    // goes through the per-row steps -- it plans and writes its keys exactly
    // as before. If the shared row writer then picks the bulk path (no index
    // attached, DOTTALK_BULK not 0), every later row is staged through
    // cli::bulk::RowSink with each minted key COUNTED FORWARD from the first
    // row's value: key(i) = key(1) + i (times the STEP of a VFP AUTOINC
    // field). That is the value the per-row scan
    // would find, because this process holds the table lock and every row it
    // adds is blank apart from those keys. Byte-identical to the per-row loop
    // (DOTTALK_BULK=0). With an index attached, or APPEND TRACE on, the
    // per-row loop runs for every row, as before.
    const std::uint64_t before_count = A.recCount64();
    bool handled = false;
    // DECIDED BEFORE THE FIRST ROW. finalize_appended_record() calls
    // xindex::ensure_manager(), which leaves an (empty) index manager on the
    // area; since 2026-12-30 such a manager no longer counts as an index. The
    // index check is made here, and the bulk branch writes its first row's
    // keys itself -- the same readCurrent / set / writeCurrent steps, without
    // the inline index step, which has nothing to update.
    bool indexed = true;
    try { indexed = static_cast<bool>(xbase::index_hooks::capture(A)); }
    catch (...) { indexed = true; }
    if (count >= 2 && !append_trace_enabled() && !indexed && cli::bulk::enabled())
    {
        try
        {
            struct Counted { int first; long long second; long long step; };   // field, first row's key, STEP
            std::vector<Counted> keys;
            if (!A.appendBlank())
            {
                ok = false;
                handled = true;
            }
            else
            {
                rn = A.recno64();
                const auto plan = dottalk::rowkeys::plan_new_row_keys(A, false);
                for (const auto& p : plan)
                    if (std::none_of(fills.begin(), fills.end(),
                                     [&](const auto& f) { return f.first == p.first; }))
                        keys.push_back({p.first, std::stoll(p.second),
                                        dottalk::rowkeys::identity_step(A, p.first)});
                bool first_ok = A.readCurrent();
                const Fills start = with_fills(fills, plan);
                for (const auto& p : start)
                    if (first_ok) set_new_field(A, p.first, p.second);   // as finalize_appended_record does
                if (first_ok && !start.empty()) first_ok = A.writeCurrent();
                if (!first_ok)
                {
                    ok = false;
                    handled = true;
                }
                else
                {
                    done = 1;
                    // A per-row sink starts nothing, so when the writer picks
                    // the per-row path the loop below simply carries on.
                    cli::bulk::RowSink sink(A, cli::bulk::Options{});
                    if (sink.ok() && sink.path() == cli::bulk::Path::Bulk)
                    {
                        handled = true;
                        for (; ok && done < count; ++done)
                        {
                            if (!sink.stage()) { ok = false; break; }
                            for (const auto& f : fills) set_new_field(A, f.first, f.second);
                            for (const auto& k : keys)
                            {
                                const long long v = k.second + k.step * static_cast<long long>(done);
                                if (!sink.set(k.first, std::to_string(v))) { ok = false; break; }
                            }
                            if (!ok || !sink.commit()) { ok = false; break; }
                        }
                        if (!sink.finish()) ok = false;
                        // Rows that reached the file, whatever the sink still held.
                        done = static_cast<std::size_t>(A.recCount64() - before_count);
                        // AUTOINC plan, x64 step: the counted-forward keys
                        // move the header counter past the last one written.
                        if (done >= 1)
                            for (const auto& k : keys)
                                dottalk::rowkeys::identity_written(
                                    A, k.first, k.second + k.step * (static_cast<long long>(done) - 1));
                    }
                }
            }
        }
        catch (...)
        {
            ok = false;
            handled = true;
            done = static_cast<std::size_t>(A.recCount64() - before_count);
        }
    }

    for (; !handled && ok && done < count; ++done)
    {
        try
        {
            if (!A.appendBlank())
            {
                ok = false;
                break;
            }

            rn = A.recno64();

            if (!finalize_appended_record(A, /*update_index_inline=*/true, rn, fills))
            {
                ok = false;
                break;
            }
        }
        catch (...)
        {
            ok = false;
            break;
        }
    }

    fence.reset();   // a lock the caller took with LOCK TABLE stays

    if (!ok)
    {
        cli::cmdout::print_prefixed_message(
            "APPEND",
            dottalk::helpdata::MessageId::AppendManyStopped,
            {{"count", std::to_string(done)}});
        return false;
    }

    if (Settings::instance().talk_on.load())
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::AppendManySuccess,
            {{"count", std::to_string(count)}});

    return true;
}

static bool append_raw_locked(xbase::DbArea& A, std::uint64_t& rn, const Fills& fills)
{
    rn = 0;

    try
    {
        if (!A.appendBlank())
            return false;

        rn = A.recno64();

        // RAW append still initializes autokey / unique fields.
        // It simply skips inline index maintenance.
        return finalize_appended_record(A, /*update_index_inline=*/false, rn, fills);
    }
    catch (...)
    {
        rn = 0;
        return false;
    }
}

// For a caller that completes the row itself (IMPORTSQL): no defaults and no
// REQUIRED check here.
bool dottalk_append_blank_raw_locked(xbase::DbArea& A, std::uint64_t& rn)
{
    return append_raw_locked(A, rn, {});
}

bool dottalk_append_blank_raw(xbase::DbArea& A, std::uint64_t& rn)
{
    rn = 0;

    if (!A.isOpen())
    {
        cli::cmdout::print_prefixed_message("APPEND", dottalk::helpdata::MessageId::NoOpenTable);
        return false;
    }

    if (const int area0 = buffered_slot(A); area0 >= 0) return append_buffered(A, area0, 1);
    Fills fills;
    if (!complete_blank_row(A, fills)) return false;
    std::vector<dottalk::keys::KeyChange> append_checks;
    if (!keys_allow_blank_rows(A, fills, 1, append_checks)) return false;

    std::optional<cli::fence::TableFence> fence;
    fence.emplace(A, /*required=*/true, /*beside_waiting_rows=*/true);
    if (!fence->ready)
    {
        cli::cmdout::print_prefixed_message(
            "APPEND",
            dottalk::helpdata::MessageId::AppendTableLocked,
            {{"detail", A.isReadOnly() && !A.protectRule().on ? cli::cmdout::message_text(MessageId::TableReadOnlyReason) : fence->error}});
        return false;
    }
    if (!counter_is_ready(A)) return false;

    const bool ok = append_raw_locked(A, rn, fills);

    fence.reset();   // a lock the caller took with LOCK TABLE stays

    if (!ok)
    {
        cli::cmdout::print_prefixed_message("APPEND", dottalk::helpdata::MessageId::AppendFailed);
        return false;
    }

    return true;
}

bool dottalk_append_many_raw(xbase::DbArea& A, std::size_t count)
{
    if (!A.isOpen())
    {
        cli::cmdout::print_prefixed_message("APPEND", dottalk::helpdata::MessageId::NoOpenTable);
        return false;
    }

    if (count == 0)
        return true;

    if (const int area0 = buffered_slot(A); area0 >= 0) return append_buffered(A, area0, count);
    Fills fills;
    if (!complete_blank_row(A, fills)) return false;
    std::vector<dottalk::keys::KeyChange> append_checks;
    if (!keys_allow_blank_rows(A, fills, count, append_checks)) return false;

    std::optional<cli::fence::TableFence> fence;
    fence.emplace(A, /*required=*/true, /*beside_waiting_rows=*/true);
    if (!fence->ready)
    {
        cli::cmdout::print_prefixed_message(
            "APPEND",
            dottalk::helpdata::MessageId::AppendTableLocked,
            {{"detail", A.isReadOnly() && !A.protectRule().on ? cli::cmdout::message_text(MessageId::TableReadOnlyReason) : fence->error}});
        return false;
    }
    if (!counter_is_ready(A)) return false;

    bool ok = true;
    std::uint64_t rn = 0;
    std::size_t done = 0;

    for (; done < count; ++done)
    {
        if (!append_raw_locked(A, rn, fills))
        {
            ok = false;
            break;
        }
    }

    fence.reset();   // a lock the caller took with LOCK TABLE stays

    if (!ok)
    {
        cli::cmdout::print_prefixed_message(
            "APPEND",
            dottalk::helpdata::MessageId::AppendRawManyStopped,
            {{"count", std::to_string(done)}});
        return false;
    }

    if (Settings::instance().talk_on.load())
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::AppendRawManySuccess,
            {{"count", std::to_string(count)}});

    return true;
}

bool dottalk_append_blank_core(xbase::DbArea& A, std::istringstream&)
{
    if (!A.isOpen())
    {
        cli::cmdout::print_prefixed_message("APPEND", dottalk::helpdata::MessageId::NoOpenTable);
        return false;
    }

    if (const int area0 = buffered_slot(A); area0 >= 0) return append_buffered(A, area0, 1);
    Fills fills;
    if (!complete_blank_row(A, fills)) return false;
    std::vector<dottalk::keys::KeyChange> append_checks;
    if (!keys_allow_blank_rows(A, fills, 1, append_checks)) return false;

    std::optional<cli::fence::TableFence> fence;
    fence.emplace(A, /*required=*/true, /*beside_waiting_rows=*/true);
    if (!fence->ready)
    {
        cli::cmdout::print_prefixed_message(
            "APPEND",
            dottalk::helpdata::MessageId::AppendTableLocked,
            {{"detail", A.isReadOnly() && !A.protectRule().on ? cli::cmdout::message_text(MessageId::TableReadOnlyReason) : fence->error}});
        return false;
    }
    if (!counter_is_ready(A)) return false;

    bool ok = false;
    std::uint64_t rn = 0;

    try
    {
        if (A.appendBlank())
        {
            rn = A.recno64();
            ok = finalize_appended_record(A, /*update_index_inline=*/true, rn, fills);
        }
    }
    catch (...)
    {
        ok = false;
    }

    fence.reset();   // a lock the caller took with LOCK TABLE stays

    if (!ok)
    {
        cli::cmdout::print_prefixed_message("APPEND", dottalk::helpdata::MessageId::AppendFailed);
        return false;
    }

    if (Settings::instance().talk_on.load())
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::AppendBlankSuccess,
            {{"recno", std::to_string(A.recno64())}});

    return true;
}
