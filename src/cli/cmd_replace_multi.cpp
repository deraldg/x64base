// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_replace_multi.cpp -- multi-field replace with one record lock + one write
//
// Maintenance note, 2026-05-01:
//   MULTIREP must evaluate/dequote RHS values before validation/storage,
//   matching REPLACE behavior for string literals, TODAY, booleans, and
//   numeric values. Presentation formatting must not enter stored values.
//
// CLI usage:
//   MULTIREP <field> WITH <value>[, <field> WITH <value>]...
//
// Also provides a programmatic overload:
//   bool cmd_REPLACE_MULTI(xbase::DbArea& A,
//                          const std::vector<FieldUpdate>& updates,
//                          std::string* error)
//
// Rule (AIF-151, 2026-09-04 -- MULTIREP now honours TABLE ON):
//   - TABLE ON  => stages into the table buffer, marks DIRTY and marks each
//     assigned field STALE. The record stays locked until COMMIT or ROLLBACK
//     (AIF-162). Applied by COMMIT, discardable by
//     ROLLBACK, and journaled under RamJournal.
//   - TABLE OFF => unchanged: one record lock, one physical write, immediate
//     index maintenance through IndexManager simple-field tag logic, and
//     field-level STALE only if that maintenance fails.
//   - ONE PHYSICAL WRITE SURVIVES BUFFERING. add_change stages one field per
//     call, and COMMIT's aggregate_for_recno folds every entry for a recno back
//     into one set() loop and one writeCurrent().
//   - MEMO: buffering defers the POINTER, NOT THE PAYLOAD. The memo object is
//     written immediately and only its handle is buffered, so ROLLBACK leaves a
//     reclaimable orphan that MEMO GC finds and reports. Same as REPLACE.
//
// Notes:
//   - Compound/computed tags are deferred.
//   - Simple first-pass policy: field-name == tag-name via IndexManager.
//   - Still single-area, current-record, multi-field: no alias qualification,
//     so writing across tables is a separate upgrade (see AIF-151's row).

// @dottalk.usage v1
// owner: DOT|MULTIREP
// command: MULTIREP
// aliases:
// category: data
// status: supported
// noargs: usage
// effect: mutate
// mutates: table-data memo index stale-state
// usage-access: MULTIREP USAGE
// summary:
//   Replace multiple fields in the current record with one record lock and
//   one physical write, preserving RHS evaluation, validation, memo handling,
//   and direct index maintenance.
//
// usage:
//   MULTIREP <field> WITH <value>[, <field> WITH <value>]...
//
// examples:
//   MULTIREP LNAME WITH "Smith", FNAME WITH "John"
//   MULTIREP DOB WITH 20000101, ACTIVE WITH .T.
//
// notes:
//   MULTIREP requires an open table and a current record.
//   MULTIREP validates all assignments before applying the physical write.
//   MULTIREP takes each field by name, in any letter case, or by its number as
//   STRUCT shows it, with the same rule as REPLACE: a field whose name is a number
//   is found by name first, and a number the table does not have refuses the line.
//   RHS values are evaluated/dequoted before validation and storage.
//   Memo fields are written through the memo backend before storing the memo token.
//   With TABLE ON, MULTIREP stages its assignments in the table buffer, keeps
//   the record locked until COMMIT or ROLLBACK, marks the buffer DIRTY and marks each assigned field STALE.
//   COMMIT applies them as one physical write; ROLLBACK discards them.
//   With TABLE OFF, MULTIREP writes directly to the DBF with one record lock and
//   one physical write, captures before/after index snapshots and applies direct
//   index maintenance; if that fails, changed fields are marked STALE.
//   Buffered memo assignments write the memo payload immediately and buffer only
//   the stored handle, so a ROLLBACK leaves an orphan memo object that MEMO GC
//   can find and reclaim.
//   MULTIREP is a table-data mutation command; do not classify it as read-only.
//   cmd_REPLACE_MULTI is the internal handler name; REPLACE_MULTI is not a registered command.
//
// risk:
//   writes_dbf_record: yes
//   writes_memo: when replacing memo fields
//   one_record_lock: yes; until COMMIT or ROLLBACK when TABLE ON
//   one_physical_write: yes (buffered assignments are folded by COMMIT)
//   marks_dirty: yes when TABLE ON; no when TABLE OFF
//   buffered_when_table_on: yes (AIF-151)
//   rollback_discards: yes when TABLE ON, except a memo payload already written
//   marks_stale_field: only if index maintenance fails for changed fields
//   index_maintenance: direct before/after snapshot application
//   requires_current_record: yes
//   requires_open_table: yes
//
// related:
//   REPLACE
//   TABLE
//   COMMIT
//   ROLLBACK
//   STRUCT
//   FIELDS
//

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <iomanip>
#include <locale>
#include <sstream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "xbase.hpp"
#include "xbase_locks.hpp"

#include "cli/command_output.hpp"
#include "cli/table_state.hpp"
#include "cli/table_row_locks.hpp"
#include "xbase_field_getters.hpp"
#include "xbase_cli.hpp"   // AIF-156: the shared constraint gate
#include "workarea_util.hpp"          // AIF-151: cli::slot_of_area
#include "cli/cli_currency.hpp"
#include "cli/field_store_validation.hpp"   // WM-3e-2: the shared type gate
#include "cli/key_index.hpp"                // DQ-0149 K3: key check
#include "cli/expr/exact_decimal.hpp"
#include "cli/expr/exact_number.hpp"
#include "cli/expr/rhs_eval.hpp"
#include "cli/expr/value_eval.hpp"
#include "memo/memo_auto.hpp"

// Added: direct index maintenance seam
#include "xindex/index_manager.hpp"
#include "xindex/attach.hpp"

// Provided by the interactive shell.
extern "C" xbase::XBaseEngine* shell_engine(void);

// --------- If you already have FieldUpdate in a header, include it instead ----------
struct FieldUpdate {
    std::string name;   // field name OR numeric string index (e.g. "3")
    std::string value;  // raw value
};
// -----------------------------------------------------------------------------------

namespace {

static std::string up_copy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c){ return (char)std::toupper(c); });
    return s;
}

static void trim_inplace(std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace((unsigned char)s[a])) ++a;
    size_t b = s.size();
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    s = s.substr(a, b - a);
}

static std::string trim_copy(std::string s) {
    trim_inplace(s);
    return s;
}

static bool is_ident_start(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) || c == '_' || c == '$';
}

static bool is_ident_char(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '$';
}

// Resolve a field name (case-insensitive) to 1-based index.
static int resolve_field_index_by_name_ci(xbase::DbArea& A, const std::string& name) {
    try {
        const std::string want = up_copy(name);
        const auto defs = A.fields();
        for (std::size_t i = 0; i < defs.size(); ++i) {
            if (up_copy(defs[i].name) == want) return (int)i + 1;
        }
    } catch (...) {}
    return 0;
}

// The field by name, or by its position when the text is a number that no field
// is named: the same rule as REPLACE. 1-based; 0 when there is no such field.
static int resolve_multirep_field(xbase::DbArea& A, const std::string& name) {
    const int by_name = resolve_field_index_by_name_ci(A, name);
    return by_name > 0 ? by_name : xfg::field_index_from_number(A, name) + 1;
}

static std::string unknown_field_text(const xbase::DbArea& A, const std::string& name) {
    if (xfg::is_field_number(name)) return xfg::no_such_field_number(A, name);
    return cli::cmdout::message_text(
        dottalk::helpdata::MessageId::ReplaceMultiUnknownFieldText,
        {{"field", name}});
}

static bool values_equal_for_stale_check(const std::string& before, const std::string& after) {
    return before == after;
}

static char field_type_upper(xbase::DbArea& A, int fld1) {
    try {
        const auto defs = A.fields();
        const int idx0 = fld1 - 1;
        if (idx0 < 0 || idx0 >= (int)defs.size()) return '\0';
        return (char)std::toupper((unsigned char)defs[(std::size_t)idx0].type);
    } catch (...) {
        return '\0';
    }
}

static bool is_memo_field_type(xbase::DbArea& A, int fld1) {
    const char t = field_type_upper(A, fld1);
    return t == 'M';
}

static std::string format_number_for_internal_transfer(double value) {
    const double rounded = std::round(value);
    std::ostringstream os;
    os.imbue(std::locale::classic());

    if (std::fabs(value - rounded) < 1e-9) {
        os << static_cast<long long>(rounded);
        return os.str();
    }

    os << std::fixed << std::setprecision(10) << value;
    std::string out = os.str();
    while (!out.empty() && out.find('.') != std::string::npos && out.back() == '0') out.pop_back();
    if (!out.empty() && out.back() == '.') out.pop_back();
    return out.empty() ? "0" : out;
}

// No value means NULL; a calculation with no answer throws ArithmeticRefusal.
static std::optional<std::string> rhs_to_user_value(xbase::DbArea& A, const std::string& raw) {
    if (const auto digits = dottalk::expr::long_number_literal(raw); !digits.empty())
        return std::string(digits);
    std::string err;
    const dottalk::expr::EvalValue ev = dottalk::expr::eval_rhs(&A, raw, &err);

    switch (ev.kind) {
        case dottalk::expr::EvalValue::K_String:
            return ev.text;

        case dottalk::expr::EvalValue::K_Number:
            return ev.digits.empty() ? format_number_for_internal_transfer(ev.number) : ev.digits;

        case dottalk::expr::EvalValue::K_Bool:
            return ev.tf ? "T" : "F";

        case dottalk::expr::EvalValue::K_Date:
            return std::to_string(ev.date8);

        default:
            if (ev.refused) throw dottalk::expr::ArithmeticRefusal(ev.text);
            if (ev.is_null) return std::nullopt;
            return trim_copy(raw);
    }
}

static std::string multirep_refusal_text(const dottalk::fieldstore::StoreRefusal& refusal,
                                         const std::string& gate_error)
{
    using dottalk::helpdata::MessageId;
    switch (refusal.type) {
    case 'D': return cli::cmdout::message_text(MessageId::ReplaceMultiInvalidDateForFieldText);
    case 'L': return cli::cmdout::message_text(MessageId::ReplaceMultiInvalidLogicalForFieldText);
    case 'N': return cli::cmdout::message_text(MessageId::ReplaceMultiInvalidNumericForFieldText);
    case 'F': return cli::cmdout::message_text(MessageId::ReplaceMultiInvalidFloatForFieldText);
    case 'I': return cli::cmdout::message_text(MessageId::ReplaceMultiInvalidInt32ForFieldText);
    case 'B': return cli::cmdout::message_text(MessageId::ReplaceMultiInvalidDoubleForFieldText);
    case 'Y': return cli::cmdout::message_text(MessageId::ReplaceMultiInvalidCurrencyForFieldText);
    default:
        return cli::cmdout::message_text(MessageId::ReplaceMultiDetailText,
                                         {{"detail", gate_error + "."}});
    }
}

// One value of the list, up to the comma that ends it. A comma inside quotes or
// parentheses belongs to the value: ROUND(Q, 2) and "Smith, Jr" were cut there
// and the command refused (found by DQ-0235 step 4). An opening that never
// closes, as in O'Brien, keeps the plain comma rule.
static void read_value(std::istringstream& iss, std::string& value)
{
    const std::istringstream::pos_type start = iss.tellg();
    value.clear();
    char quote = 0;
    int depth = 0;
    for (char c; iss.get(c);) {
        if (quote) { if (c == quote) quote = 0; }
        else if (c == '"' || c == '\'') quote = c;
        else if (c == '(') ++depth;
        else if (c == ')') { if (depth > 0) --depth; }
        else if (c == ',' && depth == 0) return;
        value.push_back(c);
    }
    if (!quote && depth == 0) return;
    iss.clear();
    iss.seekg(start);
    std::getline(iss, value, ',');
}

// Parse: <field> WITH <value>[, <field> WITH <value>]...
static bool parse_assignments(std::istringstream& iss,
                              xbase::DbArea& A,
                              std::vector<FieldUpdate>& out,
                              std::string& err)
{
    out.clear();

    while (true) {
        iss >> std::ws;
        if (!iss.good()) break;

        std::string fieldTok;
        if (!(iss >> fieldTok)) break;

        if (up_copy(fieldTok) == "FIELD") {
            if (!(iss >> fieldTok)) {
                err = cli::cmdout::message_text(
                    dottalk::helpdata::MessageId::ReplaceMultiExpectedFieldAfterFieldText);
                return false;
            }
        }

        std::string withTok;
        if (!(iss >> withTok) || up_copy(withTok) != "WITH") {
            err = cli::cmdout::message_text(
                dottalk::helpdata::MessageId::ReplaceMultiExpectedWithAfterFieldText);
            return false;
        }

        std::string value;
        read_value(iss, value);
        trim_inplace(value);
        if (value.empty()) {
            err = cli::cmdout::message_text(
                dottalk::helpdata::MessageId::ReplaceMultiEmptyValueText);
            return false;
        }

        trim_inplace(fieldTok);

        if (!xfg::is_field_number(fieldTok)) {
            if (fieldTok.empty() || !is_ident_start(fieldTok[0])) {
                err = cli::cmdout::message_text(
                    dottalk::helpdata::MessageId::ReplaceMultiInvalidFieldTokenText,
                    {{"field", fieldTok}});
                return false;
            }
            for (char c : fieldTok) {
                if (!is_ident_char(c)) {
                    err = cli::cmdout::message_text(
                        dottalk::helpdata::MessageId::ReplaceMultiInvalidFieldTokenText,
                        {{"field", fieldTok}});
                    return false;
                }
            }
        }

        if (resolve_multirep_field(A, fieldTok) <= 0) {
            err = A.isOpen() ? unknown_field_text(A, fieldTok)
                             : cli::cmdout::message_text(
                                   dottalk::helpdata::MessageId::ReplaceMultiNoFileOpenText);
            return false;
        }

        out.push_back({fieldTok, value});

        if (!iss.good()) break;
    }

    if (out.empty()) {
        err = cli::cmdout::message_text(
            dottalk::helpdata::MessageId::ReplaceMultiNoAssignmentsText);
        return false;
    }
    return true;
}


static bool is_replace_multi_usage_request(const std::string& raw)
{
    std::string t = up_copy(trim_copy(raw));

    if (t == "MULTIREP") {
        return true;
    }

    // Dispatch normally passes only the tail ("USAGE"), but accept full raw
    // input too ("MULTIREP USAGE").
    if (t.rfind("MULTIREP ", 0) == 0) {
        t = trim_copy(t.substr(9));
    }

    return t == "USAGE" || t == "HELP" || t == "?";
}

static void print_replace_multi_usage()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::ReplaceMultiUsageText);
}

} // namespace

// AIF-151 -- structures and steps shared by the BUFFERED and DIRECT-WRITE paths.
//
// Hoisted out of cmd_REPLACE_MULTI so that adding buffering did not fork the
// validation or the memo write into a second copy. This file already carries
// the scar of the other kind: its index maintenance MIRRORS
// DbArea::replaceFieldStored rather than calling it, and when the trigger fire
// was later added to the original the mirror did not inherit it.
struct Resolved {
    int field1{};
    std::string value;       // raw user value
    std::string storeValue;  // normalized value actually written or buffered
    std::string before;
    bool isMemo{false};
    bool isNull{false};      // write NULL; storeValue is empty and isMemo is false
};

// Type, width and decimals validation plus canonicalisation. Memo fields are
// skipped here and handled by multirep_take_memo_handle.
static bool multirep_validate_and_normalize(xbase::DbArea& A,
                                            std::vector<Resolved>& resolved,
                                            std::string& local_error)
{
    for (auto& r : resolved) {
        if (r.isMemo) {
            r.storeValue = r.value;
            continue;
        }
        if (r.isNull) {
            if (A.fieldIsNullable(r.field1)) continue;
            local_error = cli::cmdout::message_text(
                dottalk::helpdata::MessageId::ReplaceMultiNullDeniedText,
                {{"field", A.fields()[static_cast<std::size_t>(r.field1 - 1)].name}});
            return false;
        }

        // WM-3e-2 (AIF-177): the shared type gate, REPLACE's rule (owner ruling
        // 2026-12-04), in place of this file's own validate-then-normalize pair.
        // Each refusal keeps MULTIREP's catalogue wording; a type the old copy
        // passed unchecked (T, registered custom types) words its refusal
        // through the detail line.
        r.storeValue = r.value;
        std::string gate_error;
        dottalk::fieldstore::StoreRefusal refusal;
        if (!dottalk::fieldstore::validate_and_normalize(
                A, r.field1, r.storeValue, gate_error, &refusal)) {
            local_error = multirep_refusal_text(refusal, gate_error);
            return false;
        }

        std::string normCur;
        std::string curErr;
        if (!cli_currency::validate_and_normalize_currency_pair_field(
                A, r.field1, r.storeValue, normCur, curErr)) {
            local_error = cli::cmdout::message_text(
                dottalk::helpdata::MessageId::ReplaceMultiDetailText,
                {{"detail", curErr + "."}});
            return false;
        }
        r.storeValue = normCur;
    }

    // THE CONSTRAINT GATE, ASKED ONCE FOR EVERY FIELD AND BEFORE ANY OF THEM IS
    // WRITTEN (AIF-156).
    //
    // It sits HERE, at the end of the validate-and-normalize pass, for two
    // reasons. It must see the value that will actually be STORED, so it has to
    // follow normalization. And this pass is the ONE place both write paths
    // agree on: the TABLE ON branch calls it, the TABLE OFF branch calls it, and
    // a gate placed in either branch alone would leave the other one open --
    // which is the several-doors shape this whole funnel was built to close.
    //
    // MULTIREP DELIBERATELY DOES NOT CALL replaceFieldStored() PER FIELD. It
    // holds ONE record lock, performs ONE writeCurrent() and takes ONE
    // before/after index snapshot pair, and looping the single-field funnel
    // would turn that into N of each and stop the edit being atomic. So it takes
    // the gate and keeps its own write. See gateFieldWrites() in xbase_cli.hpp.
    {
        std::vector<std::pair<int, std::string>> writes;
        writes.reserve(resolved.size());
        for (const auto& r : resolved) writes.emplace_back(r.field1, r.storeValue);

        // nullptr for refused_field1: the constraint error already NAMES the
        // field ("SID: is the PRIMARY key and cannot be written"), so capturing
        // the number to not use it would be decoration.
        std::string gate_err;
        if (!xbase::cli::gateFieldWrites(A, writes, &gate_err, nullptr)) {
            // No new message id: the help tables belong to another session, and
            // ReplaceMultiDetailText is the existing passthrough the currency
            // check above already uses for exactly this kind of detail.
            local_error = cli::cmdout::message_text(
                dottalk::helpdata::MessageId::ReplaceMultiDetailText,
                {{"detail", gate_err}});
            return false;
        }
    }

    return true;
}

// Write a memo field's PAYLOAD and hand back the HANDLE that goes in the record.
//
// BUFFERING DEFERS THE POINTER, NOT THE PAYLOAD. The memo object is written and
// durable the moment this runs; only the reference to it waits for COMMIT. So a
// ROLLBACK of a buffered memo edit leaves an orphan object -- named, detectable
// and reclaimable by MEMO GC, which reports reclaimable_bytes before touching
// anything, not silent loss.
//
// This matches REPLACE, which builds its stored memo value at
// cmd_replace.cpp:928, BEFORE its buffering branch at :946. Matching it is
// deliberate: two commands with different memo semantics under one TABLE ON
// would be worse than the orphan.
//
// KNOWN EDGE, not solved here and shared with REPLACE: old_ref is read from the
// CURRENT RECORD, so a second buffered edit to the same memo field before
// COMMIT updates the committed object rather than the one the first edit made.
static bool multirep_take_memo_handle(xbase::DbArea& A,
                                      Resolved& r,
                                      std::string& local_error)
{
    auto* store = cli_memo::memo_store_for(A);
    if (!store || !store->is_open()) {
        local_error = cli::cmdout::message_text(
            dottalk::helpdata::MessageId::ReplaceMultiMemoBackendNotAttachedText);
        return false;
    }

    dottalk::memo::MemoRef old_ref{};
    try {
        old_ref.token = A.get(r.field1);
    } catch (...) {
        old_ref.token.clear();
    }

    dottalk::memo::MemoPutResult mr =
        store->is_null_ref(old_ref)
            ? store->put_text(r.value)
            : store->update_text(old_ref, r.value);

    if (!mr.ok) {
        local_error = cli::cmdout::message_text(
            dottalk::helpdata::MessageId::ReplaceMultiMemoWriteFailedText,
            {{"detail", mr.error.empty() ? std::string() : " (" + mr.error + ")"}});
        return false;
    }

    r.storeValue = mr.ref.token;
    return true;
}

bool cmd_REPLACE_MULTI(xbase::DbArea& A,
                       const std::vector<FieldUpdate>& updates,
                       std::string* error)
{
    if (!A.isOpen()) {
        if (error) {
            *error = cli::cmdout::message_text(
                dottalk::helpdata::MessageId::ReplaceMultiNoFileOpenText);
        }
        return false;
    }

    const std::uint64_t rn = A.recno64();
    if (rn == 0 || A.eof()) {   // BOF of an empty table, or the end-of-file position
        if (error) {
            *error = cli::cmdout::message_text(
                dottalk::helpdata::MessageId::ReplaceMultiNoCurrentRecordText);
        }
        return false;
    }

    const int area0 = cli::slot_of_area(&A);
    const bool buffered = area0 >= 0 && dottalk::table::is_enabled(area0);

    // DQ-0075 (owner 2026-12-17 PT): keeps a record lock the caller already
    // holds, and makes no record lock file under the caller's table lock.
    // OI-102: taken before the values are worked out, and the record is read
    // again under it, so they come from what the file holds now. TABLE ON
    // does the same and keeps the lock until COMMIT or ROLLBACK (AIF-162).
    std::string lock_err;
    xbase::locks::RecordWriteLock rec_lock;
    dottalk::table::RowChange change(A, area0);
    const bool locked = buffered
        ? dottalk::table::may_stage_current(A, area0, &lock_err) && change.lock(&lock_err)
        : rec_lock.acquire(A, rn, &lock_err) && A.refreshLockedRecord();
    if (!locked) {
        if (error) {
            *error = cli::cmdout::message_text(
                dottalk::helpdata::MessageId::ReplaceMultiRecordLockedText,
                {{"detail", A.isReadOnly() && !A.protectRule().on ? cli::cmdout::message_text(
                                dottalk::helpdata::MessageId::TableReadOnlyReason)
                            : lock_err.empty() ? std::string("the record could not be read") : lock_err}});
        }
        return false;
    }

    std::vector<Resolved> resolved;
    resolved.reserve(updates.size());

    for (const auto& u : updates) {
        const int fld = resolve_multirep_field(A, u.name);
        if (fld <= 0) {
            if (error) *error = unknown_field_text(A, u.name);
            return false;
        }

        Resolved r;
        r.field1 = fld;
        try {
            const dottalk::table::WaitingValuesShown shown(A, area0);
            const std::optional<std::string> value = rhs_to_user_value(A, u.value);
            r.isNull = !value;
            r.value = value.value_or("");
        } catch (const dottalk::expr::ArithmeticRefusal& ex) {
            if (error) *error = ex.what();
            return false;
        }
        r.storeValue = r.value;
        r.isMemo = !r.isNull && is_memo_field_type(A, fld);
        try { r.before = A.get(fld); } catch (...) { r.before.clear(); }
        resolved.push_back(std::move(r));
    }

    // ---------------------------------------------------------------------
    // AIF-151 -- BUFFERED PATH: the edit stages, it does not reach the DBF.
    // MULTIREP used to ignore TABLE ON entirely and lock-and-write regardless,
    // so a MULTIREP inside a buffered session was durable before COMMIT ran and
    // ROLLBACK did not undo it.
    //
    // ONE PHYSICAL WRITE SURVIVES THE UPGRADE. add_change stages ONE FIELD per
    // call, so N fields become N entries -- and cmd_commit.cpp's
    // aggregate_for_recno folds every entry for a recno back into ONE set()
    // loop and ONE writeCurrent(). MULTIREP's defining property is preserved at
    // commit time rather than at statement time.
    //
    // And it is now visible to triggers. Staged edits arrive at commit entry,
    // where AIF-087's BEFORE phase asks once per record with the whole
    // changed-field set -- which is exactly why M2a made the fire unit the
    // physical write rather than the field.
    if (buffered) {
        std::string buf_error;
        if (!multirep_validate_and_normalize(A, resolved, buf_error)) {
            if (error) *error = buf_error;
            return false;
        }

        // Memo payloads are written NOW and only the handle is buffered; see
        // multirep_take_memo_handle for why, and for what ROLLBACK leaves behind.
        for (auto& r : resolved) {
            if (!r.isMemo) continue;
            if (!multirep_take_memo_handle(A, r, buf_error)) {
                if (error) *error = buf_error;
                return false;
            }
        }

        auto& tb = dottalk::table::get_tb(area0);
        for (const auto& r : resolved) {
            std::uint64_t field_mask[dottalk::table::kWords]{};
            const int fldIndex0 = r.field1 - 1;
            const int word = fldIndex0 / 64;
            const int bit  = fldIndex0 % 64;
            if (word >= 0 && word < dottalk::table::kWords) {
                field_mask[word] |= (std::uint64_t{1} << bit);
            }

            const auto je_priority = tb.add_change(
                rn, dottalk::table::CHANGE_UPDATE, field_mask, r.field1, r.storeValue, r.isNull);
            if (je_priority == 0) {
                // Capacity counts records, so only the first field of a new
                // record can be refused: nothing of this record is staged.
                if (error) *error = dottalk::table::TableBuffer::full_message();
                return false;
            }

            // Write-ahead redo, only under RamJournal. Journal the exact buffered
            // edit with the priority add_change assigned, so history mode keeps
            // every retained edit per field rather than a last-write-wins snapshot.
            if (dottalk::table::is_persistent_enabled(area0)) {
                dottalk::table::ChangeEntry je;
                je.recno = rn;
                je.dirty_flags = dottalk::table::CHANGE_UPDATE;
                je.priority = je_priority;
                je.new_values[r.field1] = r.storeValue;
                if (r.isNull) je.null_fields.insert(r.field1);
                (void)dottalk::table::journal_note_change(area0, je);
            }

            dottalk::table::mark_stale_field(area0, r.field1);
            dottalk::table::note_new_row_field(A, r.field1, r.storeValue, r.isNull);
        }

        if (!dottalk::table::is_dirty(area0)) dottalk::table::set_dirty(area0, true);
        return true;
    }
    // ---------------------------------------------------------------------

    // Canonical direct-write index mutation seam:
    // capture all currently active tag keys before the multi-field record edit,
    // perform one DBF write, then capture/apply the after snapshot once.
    // This preserves REPLACE_MULTI's one-lock / one-write design while avoiding
    // the older simple field-name == tag-name maintenance path.
#if DOTTALK_HAS_XINDEX
    xindex::IndexManager::DeleteSnapshot before_snap;
    bool before_snap_ok = false;
    try {
        before_snap = xindex::ensure_manager(A).capture_delete_snapshot_for_current_record();
        before_snap_ok = true;
    } catch (...) {
        before_snap_ok = false;
    }
#endif

    bool ok = true;
    std::string local_error;
    std::vector<dottalk::keys::KeyChange> key_changes;

    try {
        // Pass 1: validate everything and compute normalized store values.
        if (!multirep_validate_and_normalize(A, resolved, local_error)) ok = false;

        // DQ-0149 K3: the whole edit may not repeat a key. All the fields are
        // checked as one row, so a pair that changes together is judged on
        // its new value, and nothing is written when it is refused.
        if (ok) {
            dottalk::keys::RowWrite w;
            w.recno = rn;
            for (const auto& r : resolved) {
                if (r.isNull) w.row.nulls.insert(r.field1);
                else if (!r.isMemo) w.row.values[r.field1] = r.storeValue;
            }
            dottalk::keys::KeyRefusal refusal;
            std::string kerr;
            if (!dottalk::keys::check_writes(A, {w}, key_changes, refusal, kerr)) {
                local_error = kerr.empty() ? refusal.message()
                                           : cli::cmdout::message_text(
                                                 dottalk::helpdata::MessageId::ReplaceMultiKeyCheckText,
                                                 {{"detail", kerr}});
                ok = false;
            }
        }

        if (ok) {
            // Pass 2: apply all changes to the in-memory current record.
            for (auto& r : resolved) {
                if (r.isMemo) {
                    if (!multirep_take_memo_handle(A, r, local_error)) {
                        ok = false;
                        break;
                    }

                    if (!A.set(r.field1, r.storeValue)) {
                        local_error = cli::cmdout::message_text(
                            dottalk::helpdata::MessageId::ReplaceMultiStoreMemoTokenFailedText);
                        ok = false;
                        break;
                    }
                } else {
                    if (!(r.isNull ? A.setFieldNull(r.field1) : A.set(r.field1, r.storeValue))) {
                        local_error = cli::cmdout::message_text(
                            dottalk::helpdata::MessageId::ReplaceMultiFieldSetFailedText);
                        ok = false;
                        break;
                    }
                }
            }
        }

        if (ok) ok = A.writeCurrent();
    } catch (...) {
        ok = false;
        if (local_error.empty()) {
            local_error = cli::cmdout::message_text(
                dottalk::helpdata::MessageId::ReplaceMultiExceptionDuringWriteText);
        }
    }

    rec_lock.release();

    if (!ok) {
        if (error) {
            *error = local_error.empty()
                ? cli::cmdout::message_text(dottalk::helpdata::MessageId::ReplaceMultiWriteFailedText)
                : local_error;
        }
        return false;
    }

    // DQ-0149 K3: the key indexes follow the write.
    dottalk::keys::index_after_write(A, key_changes);

    // Direct-write CRUD index maintenance through the canonical multi-tag
    // snapshot path. This mirrors DbArea::replaceFieldStored(), but keeps
    // REPLACE_MULTI's single lock and single physical write.
    std::vector<int> changed_fields;
    changed_fields.reserve(resolved.size());

    for (const auto& r : resolved) {
        std::string after;
        try { after = A.get(r.field1); } catch (...) { after.clear(); }

        if (!values_equal_for_stale_check(r.before, after)) {
            changed_fields.push_back(r.field1);
        }
    }

    bool idx_ok = true;

    if (!changed_fields.empty()) {
#if DOTTALK_HAS_XINDEX
        xindex::IndexManager::DeleteSnapshot after_snap;
        bool after_snap_ok = false;

        try {
            after_snap = xindex::ensure_manager(A).capture_delete_snapshot_for_current_record();
            after_snap_ok = true;
        } catch (...) {
            after_snap_ok = false;
        }

        if (before_snap_ok && after_snap_ok) {
            if (!before_snap.empty() || !after_snap.empty()) {
                try {
                    idx_ok = xindex::ensure_manager(A).apply_replace_snapshot(
                        before_snap,
                        after_snap,
                        static_cast<xindex::RecNo>(rn));
                } catch (...) {
                    idx_ok = false;
                }
            }
        } else {
            idx_ok = false;
        }
#endif
    }

    if (!idx_ok) {
        // AIF-151: marks stale on THE AREA BEING WRITTEN, not on whatever area
        // happens to be current. This read `eng->currentArea()`, which is the
        // same slot only when A is the current area -- and the programmatic
        // overload above takes ANY DbArea&. On a non-current area that marked
        // the wrong area's field: the index that actually failed maintenance
        // read clean, and an untouched one read stale. Surfaced by a C4456
        // shadow warning when the buffered path introduced a second, correct
        // derivation of the same fact; there is now one.
        if (area0 >= 0) {
            for (const int field1 : changed_fields) {
                dottalk::table::mark_stale_field(area0, field1);
            }
        }
    }

    return true;
}

void cmd_REPLACE_MULTI(xbase::DbArea& A, std::istringstream& iss)
{
    const std::string raw_args = iss.str();
    if (trim_copy(raw_args).empty() || is_replace_multi_usage_request(raw_args)) {
        print_replace_multi_usage();
        return;
    }

    std::string err;
    std::vector<FieldUpdate> updates;

    if (!parse_assignments(iss, A, updates, err)) {
        cli::cmdout::print_line(err);
        print_replace_multi_usage();
        return;
    }

    if (!cmd_REPLACE_MULTI(A, updates, &err)) {
        cli::cmdout::print_prefixed_message(
            "MULTIREP",
            dottalk::helpdata::MessageId::ReplaceMultiDetailText,
            {{"detail", err}});
        return;
    }

    cli::cmdout::print_prefixed_message(
        "MULTIREP",
        dottalk::helpdata::MessageId::ReplaceMultiUpdatedFieldsText,
        {{"count", std::to_string(updates.size())}});
}
