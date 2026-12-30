// @dottalk.file v1
// subsystem: cli
// layer: source
// owns: xbase::cli field-write funnel
// project: project.x64base.runtime
// lane: AIF-156
// owner: member.derald
// status: supported

// xbase_cli_write.cpp
//
// THE FIRST DEFINITION OF A CONTRACT THAT WAS DECLARED ON 2026-07-30 AND NEVER
// BUILT. include/xbase_cli.hpp described the buffered/direct field-write
// wrapper and no translation unit ever defined it, included it, or called it.
// It was flagged the day it was written ("a link error waiting for its first
// caller") and again six weeks later by the header reachability gate, which
// listed it as unreachable and baselined it. Neither detection reached the
// write path, because an unreachable header looks like dead weight rather than
// like a missing floor.
//
// WHAT THE MISSING FLOOR COST. cmd_replace.cpp and cmd_calcwrite.cpp each
// hand-rolled the same TABLE ON / TABLE OFF fork, so one logical operation --
// "write a value into a field" -- became several separate doors. AIF-156 then
// needed a place to refuse a write to a PRIMARY key and found no such place:
// the SQL side had evaluate_store_expression and got both its arms green off
// one wiring, while the native side had a fork per command and would have
// needed an arm per command to prove anything.
//
// WHAT THIS FILE DOES NOT DO. It does not print. Message text and its prefix
// belong to the command -- REPLACE and CALCWRITE say different things about
// the same write -- so every outcome here is returned, never rendered.

#include "xbase_cli.hpp"
#include "xbase_locks.hpp"

#include <cctype>
#include <cstdint>
#include <exception>
#include <string>
#include <unordered_set>
#include <vector>

#include "cli/field_constraints.hpp"
#include "cli/key_index.hpp"
#include "xbase_field_getters.hpp"
#include "cli/table_state.hpp"
#include "cli/table_row_locks.hpp"
#include "workarea_util.hpp"

namespace xbase::cli {

int resolve_current_index(DbArea& area)
{
    try {
        return ::cli::slot_of_area(&area);
    } catch (...) {
        return -1;
    }
}

void mark_all_fields_stale_best_effort(DbArea& area, int area0)
{
    if (!dottalk::table::in_range(area0)) return;
    int n = 0;
    try { n = area.fieldCount(); } catch (...) { return; }
    for (int f = 1; f <= n; ++f) {
        try { dottalk::table::mark_stale_field(area0, f); } catch (...) { }
    }
}

namespace {

// The one gate. Both entry points below ask it before anything is staged or
// written, so a refusal costs nothing and leaves no partial state.
//
// A NULL IS PRESENTED TO THE GATE AS AN EMPTY STORED VALUE. That is honest for
// the question actually being asked: today the only constraint enforced here
// is PRIMARY, which refuses a write to the field REGARDLESS of the value, so
// the value is not consulted. If a future constraint does consult it, this is
// the line that has to grow a real null representation rather than pretending
// a null is a blank -- noted here because the next person will read the empty
// string as an oversight.
bool gate(const DbArea& area, int field1, const std::string& stored_value,
          std::string* err)
{
    std::string constraint_error;
    if (dottalk::constraints::validate_field_constraint_for_store(
            area, field1, stored_value, constraint_error)) {
        return true;
    }
    if (err) *err = constraint_error;
    return false;
}

// DQ-0149 K3: a direct (TABLE OFF) write of one field on the current record
// may not repeat a key. False with err when the key check refuses it.
bool key_gate(DbArea& area, int field1, const std::string* value, bool make_null,
              std::vector<dottalk::keys::KeyChange>& changes, std::string* err)
{
    std::uint64_t recno = 0;
    try { recno = area.recno64(); } catch (...) { recno = 0; }
    if (recno == 0) return true;   // the write itself refuses "no current record"
    dottalk::keys::RowWrite w;
    w.recno = recno;
    if (make_null) w.row.nulls.insert(field1);
    else if (value) w.row.values[field1] = *value;
    else w.row.values[field1] = std::string();
    dottalk::keys::KeyRefusal refusal;
    std::string kerr;
    if (dottalk::keys::check_writes(area, {w}, changes, refusal, kerr)) return true;
    if (err) *err = kerr.empty() ? refusal.message() : ("the key check could not run: " + kerr);
    return false;
}

} // namespace

bool lockForDirectWrite(DbArea& area, xbase::locks::RecordWriteLock& lock, std::string* err)
{
    const std::uint64_t recno = area.recno64();
    if (recno == 0 || area.isReadOnly()) return true;
    std::string why;
    if (!lock.acquire(area, recno, &why)) {
        if (err) *err = why.empty() ? "record is locked" : "record is locked (" + why + ")";
        return false;
    }
    if (area.refreshLockedRecord()) return true;
    if (err) *err = "write failed";
    return false;
}

bool gateFieldWrites(const DbArea& area,
                     const std::vector<std::pair<int, std::string>>& writes,
                     std::string* err,
                     int* refused_field1)
{
    if (err) err->clear();
    if (refused_field1) *refused_field1 = 0;

    // Ask about EVERY field before the caller writes ANY of them. The loop
    // stops at the first refusal because that is already the whole answer:
    // the caller must abandon the entire edit, so enumerating the rest would
    // cost work to produce a message nobody acts on differently.
    for (const auto& w : writes) {
        if (gate(area, w.first, w.second, err)) continue;
        if (refused_field1) *refused_field1 = w.first;
        return false;
    }
    return true;
}

bool replaceFieldStored(DbArea& area, int field1, const std::string& stored_value,
                        std::string* err)
{
    if (err) err->clear();

    if (!gate(area, field1, stored_value, err)) return false;

    const int area0 = resolve_current_index(area);

    // TABLE ON -- stage into the buffer, no physical write. The record is
    // locked until COMMIT or ROLLBACK (cli/table_row_locks.hpp).
    if (area0 >= 0 && dottalk::table::is_enabled(area0)) {
        std::uint64_t recno = 0;
        try { recno = area.recno64(); } catch (...) { recno = 0; }
        if (recno == 0) {
            if (err) *err = "no current record";
            return false;
        }
        if (!dottalk::table::may_stage_current(area, area0, err)) return false;
        dottalk::table::RowChange change(area, area0);
        if (!change.lock(err)) return false;

        auto& tb = dottalk::table::get_tb(area0);

        std::uint64_t field_mask[dottalk::table::kWords]{};
        const int fldIndex0 = field1 - 1;
        const int word = fldIndex0 / 64;
        const int bit  = fldIndex0 % 64;
        if (word < 0 || word >= dottalk::table::kWords) {
            if (err) *err = "field index out of range for the change mask";
            return false;
        }
        field_mask[word] |= (std::uint64_t{1} << bit);

        const auto je_priority = tb.add_change(
            recno, dottalk::table::CHANGE_UPDATE, field_mask, field1, stored_value);
        if (je_priority == 0) {
            if (err) *err = dottalk::table::TableBuffer::full_message();
            return false;
        }

        // Write-ahead redo log, only under TABLE BUFFER PERSISTENT. Journal the
        // exact buffered edit -- recno, the priority add_change assigned, and
        // the value -- so history mode keeps every retained edit per field
        // rather than a last-write-wins snapshot.
        if (dottalk::table::is_persistent_enabled(area0)) {
            dottalk::table::ChangeEntry je;
            je.recno = recno;
            je.dirty_flags = dottalk::table::CHANGE_UPDATE;
            je.priority = je_priority;
            je.new_values[field1] = stored_value;
            (void)dottalk::table::journal_note_change(area0, je);
        }

        if (!dottalk::table::is_dirty(area0)) dottalk::table::set_dirty(area0, true);
        dottalk::table::mark_stale_field(area0, field1);
        dottalk::table::note_new_row_field(area, field1, stored_value);
        return true;
    }

    // TABLE OFF -- the engine mutation funnel owns the record lock, the
    // physical write, and the CDX/LMDB replace-snapshot update.
    // DQ-0149 K3: first, the write may not repeat a key.
    xbase::locks::RecordWriteLock rec_lock;
    if (!lockForDirectWrite(area, rec_lock, err)) return false;
    std::vector<dottalk::keys::KeyChange> key_changes;
    if (!key_gate(area, field1, &stored_value, false, key_changes, err)) return false;

    std::string before;
    std::string after;
    try { before = area.get(field1); } catch (...) { before.clear(); }

    std::string write_err;
    bool ok = false;
    try {
        ok = area.replaceFieldStored(field1, stored_value, &write_err);
    } catch (const std::exception& e) {
        if (err) *err = e.what();
        return false;
    } catch (...) {
        if (err) *err = "write failed";
        return false;
    }

    if (!ok) {
        if (err) *err = write_err.empty() ? std::string("write failed") : write_err;
        return false;
    }

    try { after = area.get(field1); } catch (...) { after.clear(); }
    if (area0 >= 0 && before != after) dottalk::table::mark_stale_field(area0, field1);
    dottalk::keys::index_after_write(area, key_changes);

    // True with a non-empty err means the record IS on disk but index
    // maintenance afterwards failed. Pass it up unflattened and mark the field
    // stale, so the divergence is recorded rather than printed over.
    if (!write_err.empty()) {
        if (area0 >= 0) dottalk::table::mark_stale_field(area0, field1);
        if (err) *err = write_err;
    }
    return true;
}

bool replaceFieldNull(DbArea& area, int field1, bool make_null, std::string* err)
{
    if (err) err->clear();

    if (!gate(area, field1, std::string(), err)) return false;

    bool nullable = false;
    try { nullable = area.fieldIsNullable(field1); } catch (...) { nullable = false; }
    if (!nullable) {
        if (err) {
            *err = "field is not nullable; its descriptor carries no null flag, "
                   "so there is no bit to record NULL in. Nothing was written";
        }
        return false;
    }

    const int area0 = resolve_current_index(area);

    // TABLE ON -- stage into the buffer (AIF-169 P3b, owner card 2026-11-29
    // "lift the refusal"). Until P3b the buffer held one string per field and
    // could not say NULL, so this refused. It stages a NULL now (or, for
    // make_null == false, a not-null blank), journals it (`<field>:~`, TBJ3),
    // and COMMIT sets or clears the bit (the apply_staged_field rule). Native
    // FOR predicates read the PHYSICAL record under TABLE BUFFER, for NULL
    // exactly as for values; LIST/SmartList show the pending NULL.
    if (area0 >= 0 && dottalk::table::is_enabled(area0)) {
        std::uint64_t recno = 0;
        try { recno = area.recno64(); } catch (...) { recno = 0; }
        if (recno == 0) {
            if (err) *err = "no current record";
            return false;
        }
        if (!dottalk::table::may_stage_current(area, area0, err)) return false;
        dottalk::table::RowChange change(area, area0);
        if (!change.lock(err)) return false;
        const int fldIndex0 = field1 - 1;
        const int word = fldIndex0 / 64;
        if (word < 0 || word >= dottalk::table::kWords) {
            if (err) *err = "field index out of range for the change mask";
            return false;
        }
        std::uint64_t field_mask[dottalk::table::kWords]{};
        field_mask[word] |= (std::uint64_t{1} << (fldIndex0 % 64));

        auto& tb = dottalk::table::get_tb(area0);
        const auto je_priority = tb.add_change(
            recno, dottalk::table::CHANGE_UPDATE, field_mask, field1, std::string{},
            make_null);
        if (je_priority == 0) {
            if (err) *err = dottalk::table::TableBuffer::full_message();
            return false;
        }
        if (dottalk::table::is_persistent_enabled(area0)) {
            dottalk::table::ChangeEntry je;
            je.recno = recno;
            je.dirty_flags = dottalk::table::CHANGE_UPDATE;
            je.priority = je_priority;
            je.new_values[field1] = std::string{};
            if (make_null) je.null_fields.insert(field1);
            (void)dottalk::table::journal_note_change(area0, je);
        }
        if (!dottalk::table::is_dirty(area0)) dottalk::table::set_dirty(area0, true);
        dottalk::table::mark_stale_field(area0, field1);
        dottalk::table::note_new_row_field(area, field1, std::string{}, make_null);
        return true;
    }

    // DQ-0149 K3: a NULL leaves the row out of a key; NOT NULL makes it blank.
    xbase::locks::RecordWriteLock rec_lock;
    if (!lockForDirectWrite(area, rec_lock, err)) return false;
    std::vector<dottalk::keys::KeyChange> key_changes;
    if (!key_gate(area, field1, nullptr, make_null, key_changes, err)) return false;

    std::string write_err;
    bool ok = false;
    try {
        ok = area.replaceFieldNull(field1, make_null, &write_err);
    } catch (const std::exception& e) {
        if (err) *err = e.what();
        return false;
    } catch (...) {
        if (err) *err = "write failed";
        return false;
    }

    if (!ok) {
        if (err) *err = write_err.empty() ? std::string("write failed") : write_err;
        return false;
    }

    if (area0 >= 0) dottalk::table::mark_stale_field(area0, field1);
    dottalk::keys::index_after_write(area, key_changes);

    // Same three-state return as the value path: written, but index not
    // maintained.
    if (!write_err.empty() && err) *err = write_err;
    return true;
}


namespace {

// A BLANK IS NOT A VALUE A KEY CAN HOLD, and ONE blank is enough to block. A
// stamped column with a blank row is precisely the state
// FINDING_A_FRESH_PROCESS_ENFORCES_A_KEY_IT_WILL_NOT_MINT measured: the row
// cannot be completed by the engine, which will not mint it, nor by the
// operator, whom the funnel refuses. Refusing the stamp leaves a plain table,
// which is recoverable; allowing it leaves rows that are not.
bool blank_key_value(const std::string& v)
{
    for (const char c : v) {
        if (!std::isspace(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

// AUTOINC plan, VFP step. A VFP source's numbered fields keep their mark, their
// next number and their step in a VFP destination that has the field. Any other
// destination gets the numbers and no counter, and the caller is told.
KeyTravelResult carry_autoinc(const DbArea& src, DbArea& dst, KeyTravel choice)
{
    KeyTravelResult r;
    r.proceed = true;
    const std::uint8_t v = dst.versionByte();
    const bool vfp = v == 0x30 || v == 0x31 || v == 0x32;
    for (int f1 = 1; f1 <= static_cast<int>(src.fields().size()); ++f1) {
        if (!src.isAutoIncField(f1)) continue;
        const std::string name = src.fields()[static_cast<std::size_t>(f1) - 1].name;
        std::string said, why;
        long long next = 0;
        int step = 1;
        int df0 = -1;
        try { df0 = xfg::resolve_field_index_std(dst, name); } catch (...) { df0 = -1; }
        if (df0 < 0) continue;   // SORT ... FIELDS left it out
        if (choice == KeyTravel::Drop) {
            said = "AUTOINC " + name + " not carried (dropped by request)";
        } else if (!vfp) {
            said = "AUTOINC " + name + " not carried: this table format does not keep the counter; " + name +
                   " is an ordinary field in the copy";
        } else if (const_cast<DbArea&>(src).readAutoInc(f1, next, step) &&   // reads the header, moves nothing
                   dst.setAutoIncDurable(df0 + 1, next, step, &why)) {
            said = "AUTOINC " + name + " carried (next " + std::to_string(next) + ")";
        } else {
            said = "AUTOINC " + name + " not carried" + (why.empty() ? std::string() : ": " + why);
        }
        r.detail += (r.detail.empty() ? "" : "; ") + said;
    }
    return r;
}

} // namespace

KeyTravelResult carryPrimaryKey(const DbArea& src, DbArea& dst, KeyTravel choice)
{
    if (src.hasAutoIncField()) return carry_autoinc(src, dst, choice);   // VFP: it has no x64 key

    KeyTravelResult r;

    int sf1 = 0;
    try { sf1 = src.primaryFieldIndex(); } catch (...) { sf1 = 0; }
    if (sf1 < 1 || sf1 > static_cast<int>(src.fields().size())) {
        // The source designates nothing. There is nothing to carry and nothing
        // to report; a message here would be noise on every unkeyed COPY.
        r.proceed = true;
        return r;
    }

    const std::string key_name = src.fields()[static_cast<std::size_t>(sf1) - 1].name;

    if (choice == KeyTravel::Drop) {
        r.proceed = true;
        r.detail  = "primary key " + key_name + " not carried (dropped by request)";
        return r;
    }

    // BY NAME, NOT BY INDEX. SORT emits a caller-chosen column subset in a
    // caller-chosen order, so the source's field number means nothing at the
    // destination. Routed through the resolver AIF-157 consolidated ADDTAG and
    // SET UNIQUE ... PRIMARY onto, because a 10-byte descriptor token is not a
    // long logical name.
    int df0 = -1;
    try { df0 = xfg::resolve_field_index_std(dst, key_name); } catch (...) { df0 = -1; }
    if (df0 < 0) {
        r.detail = "primary key " + key_name +
                   " cannot travel: the destination has no field of that name";
        return r;
    }
    const int df1 = df0 + 1;

    // THE SCAN WALKS ALL PHYSICAL RECORDS INCLUDING DELETED ONES, on the same
    // argument compute_next_numeric already stands on: a deleted row can be
    // RECALLed and its key stays reserved until PACK, so a duplicate hiding
    // under a deletion flag is still a duplicate.
    //
    // 64-bit throughout. recCount()/gotoRec() are 32-bit compatibility
    // adapters and this tree's build vector allows more rows than they can
    // address; a truncating scan would report a clean column it never finished
    // reading.
    std::uint64_t saved = 0;
    try { saved = dst.recno64(); } catch (...) { saved = 0; }

    std::uint64_t n = 0;
    try { n = dst.recCount64(); } catch (...) { n = 0; }

    std::unordered_set<std::string> seen;

    for (std::uint64_t rn = 1; rn <= n; ++rn) {
        if (!dst.gotoRec64(rn) || !dst.readCurrent()) {
            r.detail = "primary key " + key_name +
                       " cannot travel: destination record " +
                       std::to_string(rn) + " could not be read";
            break;
        }

        const std::string v = dst.get(df1);

        if (blank_key_value(v)) {
            r.detail = "primary key " + key_name +
                       " cannot travel: destination record " +
                       std::to_string(rn) +
                       " has a blank key, and a stamped blank can never be filled";
            break;
        }

        if (!seen.insert(v).second) {
            r.detail = "primary key " + key_name +
                       " cannot travel: destination record " +
                       std::to_string(rn) + " duplicates an earlier value";
            break;
        }
    }

    if (r.detail.empty()) {
        // setFieldPrimaryDurable() is the metadata block's only writer and it
        // already refuses a destination that cannot record the flag -- a VFP or
        // classic header has nowhere to put one. Its wording is reused rather
        // than duplicated, so one refusal keeps one explanation.
        std::string stamp_err;
        if (dst.setFieldPrimaryDurable(df1, true, &stamp_err)) {
            r.proceed = true;
            r.stamped = true;
            r.detail  = "primary key " + key_name + " carried";
        } else {
            r.detail = "primary key " + key_name + " cannot travel: " + stamp_err;
        }
    }

    // The scan moved the cursor. Put it back: this function is a disposition,
    // not a navigation, and a caller that reads dst afterwards must not have to
    // know that.
    if (saved != 0) {
        try {
            (void)dst.gotoRec64(saved);
            (void)dst.readCurrent();
        } catch (...) { }
    }

    return r;
}

} // namespace xbase::cli
