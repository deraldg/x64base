// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_calcwrite.cpp
// @dottalk.usage v1
// owner: DOT|CALCWRITE
// command: CALCWRITE
// category: data
// status: supported
// noargs: usage
// effect: mutate
// mutates: table-data table-buffer memo stale-state index
// usage-access: CALCWRITE USAGE
// summary:
//   Evaluate an expression and write the result into a field in the current
//   record, preserving type normalization, validation, memo conversion,
//   table-buffer semantics, and direct-write index maintenance.
//
// usage:
//   CALCWRITE USAGE
//   CALCWRITE <field> = <expr>
//
// examples:
//   CALCWRITE BALANCE = BALANCE + 10
//   CALCWRITE LNAME = UPPER(LNAME)
//   CALCWRITE POSTED = TODAY
//
// notes:
//   CALCWRITE requires an open table and a current record.
//   CALCWRITE requires assignment syntax using '='.
//   RHS expressions are evaluated with xexpr against the current area.
//   Result values are normalized for the target field type before storage.
//   Currency pair fields are validated and normalized through currency helpers.
//   X64 memo fields update memo payloads and store memo object-id text.
//   When TABLE buffering is ON, CALCWRITE buffers the change and marks the field stale/dirty.
//   When TABLE buffering is OFF, CALCWRITE writes through DbArea::replaceFieldStored.
//   Direct-write mode uses the engine mutation funnel so active indexes stay consistent.
//   CALCWRITE is a table-data mutation command; do not classify it as read-only.
//
// risk:
//   writes_dbf_record: when TABLE buffering is OFF
//   writes_table_buffer: when TABLE buffering is ON
//   writes_memo: when assigning x64 memo fields
//   marks_dirty: when TABLE buffering is ON
//   marks_stale_field: yes
//   index_maintenance: direct-write path via DbArea::replaceFieldStored
//   requires_current_record: yes
//   requires_open_table: yes
//
// related:
//   CALC
//   REPLACE
//   MULTIREP
//   TABLE
//   COMMIT
//

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <iomanip>
#include <locale>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <stdexcept>
#include <utility>
#include <vector>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <cerrno>
#include <cstdio>
#include <ctime>

#include "xbase.hpp"
#include "xbase_cli.hpp"
#include "xbase_64.hpp"
#include "xbase/x64_memo_slot.hpp"
#include "xbase_locks.hpp"

#include "xexpr.hpp"

#include "value_normalize.hpp"

#include "cli/expr/exact_decimal.hpp"
#include "cli/expr/exact_number.hpp"
#include "cli/settings.hpp"
#include "cli/table_state.hpp"
#include "cli/table_row_locks.hpp"
#include "cli/cli_currency.hpp"
#include "cli/field_store_validation.hpp"   // WM-3e-2: the shared type gate
#include "cli/command_output.hpp"

#include "memo/memo_auto.hpp"
#include "memo/memostore.hpp"

#include "workarea_util.hpp"
// Provided by the interactive shell.
extern "C" xbase::XBaseEngine* shell_engine(void);

using cli::Settings;

namespace {
using dottalk::helpdata::MessageId;

// Both validation passes use the same field types and wording as MULTIREP.
// Keep a custom field's own diagnostic when there is no built-in translation.
static std::string calcwrite_field_error(char type, const std::string& detail)
{
    switch (type) {
    case 'D': return cli::cmdout::message_text(MessageId::ReplaceMultiInvalidDateForFieldText);
    case 'L': return cli::cmdout::message_text(MessageId::ReplaceMultiInvalidLogicalForFieldText);
    case 'N': return cli::cmdout::message_text(MessageId::ReplaceMultiInvalidNumericForFieldText);
    case 'F': return cli::cmdout::message_text(MessageId::ReplaceMultiInvalidFloatForFieldText);
    case 'I': return cli::cmdout::message_text(MessageId::ReplaceMultiInvalidInt32ForFieldText);
    case 'B': return cli::cmdout::message_text(MessageId::ReplaceMultiInvalidDoubleForFieldText);
    case 'Y': return cli::cmdout::message_text(MessageId::ReplaceMultiInvalidCurrencyForFieldText);
    case 'T': return cli::cmdout::message_text(MessageId::CalcWriteInvalidDateTime);
    default: return detail + ".";
    }
}


static inline std::string ltrim(std::string s) {
    size_t i = 0;
    while (i < s.size() && std::isspace((unsigned char)s[i])) ++i;
    return s.substr(i);
}
static inline std::string rtrim(std::string s) {
    if (s.empty()) return s;
    size_t i = s.size();
    while (i > 0 && std::isspace((unsigned char)s[i - 1])) --i;
    s.resize(i);
    return s;
}
static inline std::string trim(std::string s) { return rtrim(ltrim(std::move(s))); }

static inline std::string upper(std::string s) {
    std::transform(
        s.begin(), s.end(), s.begin(),
        [](unsigned char c) { return (char)std::toupper(c); });
    return s;
}


static bool is_calcwrite_usage_request(std::string raw)
{
    std::string t = upper(trim(std::move(raw)));

    // Dispatch normally passes only the tail ("USAGE"), but accept full raw
    // input too ("CALCWRITE USAGE") for robustness.
    if (t.rfind("CALCWRITE ", 0) == 0) {
        t = trim(t.substr(10));
    }

    return t == "USAGE" || t == "HELP" || t == "?";
}

static void print_calcwrite_usage()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::CalcWriteUsageText);
}


static bool parse_assignment(const std::string& line, std::string& out_field, std::string& out_expr) {
    bool in_s = false, in_d = false;
    int depth = 0;

    for (size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];

        if (c == '"' && !in_s) { in_d = !in_d; continue; }
        if (c == '\'' && !in_d) { in_s = !in_s; continue; }
        if (in_s || in_d) continue;

        if (c == '(') { ++depth; continue; }
        if (c == ')') { if (depth > 0) --depth; continue; }

        if (depth == 0 && c == '=') {
            const char prev = (i > 0) ? line[i - 1] : ' ';
            const char next = (i + 1 < line.size()) ? line[i + 1] : ' ';
            if (prev == '<' || prev == '>' || prev == '!' || prev == '=' || next == '=') continue;

            out_field = trim(line.substr(0, i));
            out_expr  = trim(line.substr(i + 1));

            if (out_field.empty() || out_expr.empty()) return false;

            for (char fc : out_field) {
                if (!(std::isalnum((unsigned char)fc) || fc == '_' || fc == '$')) return false;
            }
            return true;
        }
    }

    return false;
}

static int field_index_ci(const xbase::DbArea& a, std::string_view name) {
    const auto& Fs = a.fields();
    std::string U  = upper(std::string(name));
    for (int i = 0; i < (int)Fs.size(); ++i) {
        std::string H = Fs[(size_t)i].name;
        if (upper(H) == U) return i + 1;
    }
    return 0;
}

// ------------------------------
// X64 memo helpers
// ------------------------------
// THE PREDICATE AND THE PARSER HAVE ONE OWNER -- xbase/x64_memo_slot.hpp (R149).
// What stood here were two of ten identical private bodies. Deleting them is
// the point: this predicate decides what a field READ returns, whether a value
// may be treated as an object id, and whether a WRITE lays down raw bytes --
// three layers that must not be able to disagree.
using xbase::is_x64_memo_field;
using xbase::parse_u64_or_zero;

static dottalk::memo::MemoStore* memo_store_for_area(xbase::DbArea& A) noexcept {
    auto* backend = cli_memo::memo_backend_for(A);
    if (!backend) return nullptr;
    return dynamic_cast<dottalk::memo::MemoStore*>(backend);
}

static std::string get_logical_field_text(xbase::DbArea& area, int field1) {
    if (field1 <= 0) return {};
    try {
        if (!is_x64_memo_field(area, field1)) {
            return area.get(field1);
        }

        const std::uint64_t oid = parse_u64_or_zero(area.get(field1));
        if (!oid) return {};

        auto* store = memo_store_for_area(area);
        if (!store) return {};

        std::string txt;
        if (!store->get_text_id(oid, txt, nullptr)) return {};
        return txt;
    } catch (...) {
        return {};
    }
}

static bool build_x64_memo_stored_value(xbase::DbArea& A,
                                        int field1,
                                        const std::string& user_value,
                                        std::string& stored_value_out,
                                        std::string& err_out)
{
    stored_value_out.clear();
    err_out.clear();

    if (!is_x64_memo_field(A, field1)) {
        stored_value_out = user_value;
        return true;
    }

    auto* store = memo_store_for_area(A);
    if (!store) {
        err_out = cli::cmdout::message_text(MessageId::ReplaceMultiMemoBackendNotAttachedText);
        return false;
    }

    std::uint64_t old_object_id = 0;
    try {
        old_object_id = parse_u64_or_zero(A.get(field1));
    } catch (...) {
        old_object_id = 0;
    }

    if (user_value.empty()) {
        stored_value_out.clear();
        return true;
    }

    std::uint64_t new_object_id = 0;
    if (!store->update_text_id(old_object_id,
                               std::string_view(user_value),
                               new_object_id,
                               nullptr))
    {
        err_out = cli::cmdout::message_text(MessageId::CalcWriteMemoUpdateFailed);
        return false;
    }

    if (new_object_id == 0) stored_value_out.clear();
    else stored_value_out = std::to_string(new_object_id);

    return true;
}

struct EvalResult {
    enum Kind { K_None, K_Number, K_String, K_Bool } kind = K_None;
    double number = 0.0;
    std::string digits;   // DQ-0235: the exact value of a K_Number, or empty
    std::string text;
    bool tf = false;
};

static std::string format_date8_from_number(double dv) {
    long long iv = static_cast<long long>(dv + (dv >= 0 ? 0.5 : -0.5));
    std::string s = std::to_string(iv);

    if (s.size() < 8) s = std::string(8 - s.size(), '0') + s;
    if (s.size() > 8) s.resize(8);
    return s;
}

static std::string to_string_trim(const EvalResult& er, int fdec) {
    dottalk::expr::ExactDecimal exact;
    if (!er.digits.empty() && dottalk::expr::parse_exact_decimal(er.digits, exact))
        return dottalk::expr::exact_to_text(dottalk::expr::exact_round(exact, std::max(0, fdec)));
    const double dv = er.number;
    std::ostringstream os;
    os.imbue(std::locale::classic());   // AIF-031: no thousands grouping in stored values
    os << std::fixed << std::setprecision(std::max(0, fdec)) << dv;
    std::string s = trim(os.str());
    while (!s.empty() && s.find('.') != std::string::npos && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s.empty() ? "0" : s;
}

// Less coercive candidate builder for CALCWRITE.
// This creates a candidate string, then normalization/validation decides final legality.
static std::string build_candidate_for_field(char ftype, int flen, int fdec, const EvalResult& er) {
    std::string out;

    switch ((char)std::toupper((unsigned char)ftype)) {
    case 'D':
        if (er.kind == EvalResult::K_Number)
            out = format_date8_from_number(er.number);
        else if (er.kind == EvalResult::K_String)
            out = er.text;
        else if (er.kind == EvalResult::K_Bool)
            out = er.tf ? "T" : "F";
        break;

    case 'L':
        if (er.kind == EvalResult::K_Bool)
            out = er.tf ? "T" : "F";
        else if (er.kind == EvalResult::K_Number)
            out = (er.number != 0.0) ? "1" : "0";
        else if (er.kind == EvalResult::K_String)
            out = er.text;
        break;

    case 'N':
        if (er.kind == EvalResult::K_Number)
            out = to_string_trim(er, fdec);
        else if (er.kind == EvalResult::K_Bool)
            out = er.tf ? "1" : "0";
        else if (er.kind == EvalResult::K_String)
            out = er.text;
        break;

    case 'F':
        if (er.kind == EvalResult::K_Number)
            out = to_string_trim(er, fdec);
        else if (er.kind == EvalResult::K_Bool)
            out = er.tf ? "1" : "0";
        else if (er.kind == EvalResult::K_String)
            out = er.text;
        break;

    case 'I':
        if (er.kind == EvalResult::K_Number) {
            if (!er.digits.empty()) {
                out = to_string_trim(er, 0);
            } else {
                long long iv = static_cast<long long>(er.number + (er.number >= 0 ? 0.5 : -0.5));
                out = std::to_string(iv);
            }
        } else if (er.kind == EvalResult::K_Bool) {
            out = er.tf ? "1" : "0";
        } else if (er.kind == EvalResult::K_String) {
            out = trim(er.text);
        } else {
            out = "0";
        }
        break;

    case 'B':
        if (er.kind == EvalResult::K_Number)
            out = to_string_trim(er, 10);
        else if (er.kind == EvalResult::K_Bool)
            out = er.tf ? "1" : "0";
        else if (er.kind == EvalResult::K_String)
            out = trim(er.text);
        break;

    case 'Y':
        if (er.kind == EvalResult::K_Number)
            out = to_string_trim(er, 4);
        else if (er.kind == EvalResult::K_Bool)
            out = er.tf ? "1.0000" : "0.0000";
        else if (er.kind == EvalResult::K_String)
            out = trim(er.text);
        break;

    default:
        if (er.kind == EvalResult::K_String)
            out = er.text;
        else if (er.kind == EvalResult::K_Number)
            out = to_string_trim(er, fdec);
        else if (er.kind == EvalResult::K_Bool)
            out = er.tf ? "T" : "F";
        else
            out.clear();
        break;
    }

    // Cut to the field width only where cutting is the field's own rule
    // (character text). A number, date or logical that does not fit is the
    // type gate's to refuse: cutting it first turned 12.3 into "12." for an
    // N(3,1) field and stored a different number (fixed 2026-12-04, AIF-177).
    const char cut_type = (char)std::toupper((unsigned char)ftype);
    const bool gate_decides = cut_type == 'N' || cut_type == 'F' || cut_type == 'I' ||
                              cut_type == 'B' || cut_type == 'Y' || cut_type == 'D' ||
                              cut_type == 'L' || cut_type == 'T';
    if (!gate_decides && flen >= 0 && (int)out.size() > flen) out.resize((size_t)flen);
    return out;
}

struct RecordLockGuard {
    xbase::DbArea& A;
    std::uint64_t rn = 0;
    bool locked = false;

    RecordLockGuard(xbase::DbArea& area, std::uint64_t recno, bool acquire) : A(area), rn(recno) {
        if (!acquire) return;
        std::string err;
        locked = xbase::locks::try_lock_record(A, rn, &err);
        if (!locked) throw std::runtime_error(err.empty() ? cli::cmdout::message_text(MessageId::ReplaceLockFailed) : err);
    }

    ~RecordLockGuard() {
        if (locked) xbase::locks::unlock_record(A, rn);
    }

    RecordLockGuard(const RecordLockGuard&) = delete;
    RecordLockGuard& operator=(const RecordLockGuard&) = delete;
};

} // namespace

void cmd_CALCWRITE(xbase::DbArea& area, std::istringstream& in) {
    std::string line;
    std::getline(in, line);
    line = trim(line);

    if (is_calcwrite_usage_request(line)) {
        print_calcwrite_usage();
        return;
    }

    if (!area.isOpen()) {
        cli::cmdout::print_prefixed_message(
            "CALCWRITE", dottalk::helpdata::MessageId::CalcWriteNoFileOpenText);
        return;
    }

    if (line.empty()) {
        print_calcwrite_usage();
        return;
    }

    std::string lhs, rhs;
    if (!parse_assignment(line, lhs, rhs)) {
        print_calcwrite_usage();
        return;
    }

    const int field1 = field_index_ci(area, lhs);
    if (field1 <= 0) {
        cli::cmdout::print_prefixed_message(
            "CALCWRITE",
            dottalk::helpdata::MessageId::CalcWriteUnknownFieldText,
            {{"field", lhs}});
        return;
    }

    const std::uint64_t rn = area.recno64();
    if (rn == 0 || area.eof()) {   // BOF of an empty table, or the end-of-file position
        cli::cmdout::print_prefixed_message(
            "CALCWRITE", dottalk::helpdata::MessageId::CalcWriteNoCurrentRecordText);
        return;
    }

    const int area0 = cli::slot_of_area(&area);
    if (area0 < 0) {
        cli::cmdout::print_prefixed_message(
            "CALCWRITE",
            dottalk::helpdata::MessageId::CalcWriteCannotDetermineCurrentAreaText);
        return;
    }

    // OI-102: as REPLACE does -- lock, read again, then work out the value.
    // Under TABLE ON the lock is kept until COMMIT or ROLLBACK (AIF-162).
    xbase::locks::RecordWriteLock rec_lock;
    dottalk::table::RowChange change(area, area0);
    {
        std::string lock_err;
        const bool locked = dottalk::table::is_enabled(area0)
            ? dottalk::table::may_stage_current(area, area0, &lock_err) && change.lock(&lock_err)
            : xbase::cli::lockForDirectWrite(area, rec_lock, &lock_err);
        if (!locked) {
            cli::cmdout::print_prefixed_message(
                "CALCWRITE", dottalk::helpdata::MessageId::CalcWriteDetailText,
                {{"detail", lock_err + "."}});
            return;
        }
    }

    const auto& f = area.fields()[(size_t)(field1 - 1)];
    const char ftype = (char)std::toupper((unsigned char)f.type);
    const int  flen  = (int)f.length;
    const int  fdec  = (int)f.decimals;

    xexpr::EvalContext ctx;
    ctx.area = &area;

    const xexpr::Value ev = [&] {
        const dottalk::table::WaitingValuesShown shown(area, area0);
        return xexpr::evaluate_expression(rhs, ctx);
    }();
    if (ev.is_null()) {   // AIF-117: as REPLACE stores it
        std::string null_err;
        const bool stored = xbase::cli::replaceFieldNull(area, field1, true, &null_err);
        if (!stored || !null_err.empty()) {
            if (!stored) {
                cli::cmdout::print_prefixed_message(
                    "CALCWRITE", MessageId::CalcWriteNullFailed,
                    {{"field", lhs}, {"detail", null_err.empty()
                        ? cli::cmdout::message_text(MessageId::ReplaceWriteReason) : null_err}});
            } else {
                cli::cmdout::print_prefixed_message(
                    "CALCWRITE", MessageId::ReplaceNullWarning, {{"detail", null_err}});
            }
        }
        return;
    }
    if (ev.is_none() || ev.is_error()) {
        const std::string detail =
            (ev.is_error() && !ev.error_message().empty())
                ? ev.error_message()
                : cli::cmdout::message_text(dottalk::helpdata::MessageId::CalcWriteEvaluationFailedText);
        cli::cmdout::print_prefixed_message(
            "CALCWRITE",
            dottalk::helpdata::MessageId::CalcWriteDetailText,
            {{"detail", detail}});
        return;
    }

    EvalResult er;
    switch (ev.kind()) {
        case xexpr::ValueKind::Number:
            er.kind = EvalResult::K_Number;
            er.number = ev.as_number();
            er.digits = ev.exact_digits();
            break;

        case xexpr::ValueKind::String:
            er.kind = EvalResult::K_String;
            er.text = ev.as_string();
            break;

        case xexpr::ValueKind::Bool:
            er.kind = EvalResult::K_Bool;
            er.tf = ev.as_bool();
            break;

        case xexpr::ValueKind::Date:
            er.kind = EvalResult::K_Number;
            er.number = static_cast<double>(ev.as_date8());
            break;

        default:
            er.kind = EvalResult::K_None;
            break;
    }

    if (const auto digits = dottalk::expr::long_number_literal(rhs); !digits.empty()) {
        er.kind = EvalResult::K_String;
        er.text = std::string(digits);
    }

    const std::string candidate_value = build_candidate_for_field(ftype, flen, fdec, er);

    std::string user_value = candidate_value;
    std::string normalize_err;
    dottalk::fieldstore::StoreRefusal refusal;
    // WM-3e-2 (AIF-177): the shared type gate, REPLACE's rule (owner ruling
    // 2026-12-04), in place of this file's own D/L/N/F copy.
    if (!dottalk::fieldstore::validate_and_normalize(area, field1, user_value, normalize_err, &refusal)) {
        cli::cmdout::print_prefixed_message(
            "CALCWRITE",
            dottalk::helpdata::MessageId::CalcWriteDetailText,
            {{"detail", calcwrite_field_error(refusal.type, normalize_err)}});
        return;
    }

    std::string currency_norm;
    std::string currency_err;
    if (!cli_currency::validate_and_normalize_currency_pair_field(area, field1, user_value, currency_norm, currency_err)) {
        cli::cmdout::print_prefixed_message(
            "CALCWRITE",
            dottalk::helpdata::MessageId::CalcWriteDetailText,
            {{"detail", currency_err + "."}});
        return;
    }
    user_value = currency_norm;

    // Capture the visible pre-write value before memo conversion/update.
    // For x64 memo fields, build_x64_memo_stored_value() may update the
    // existing memo object in place, leaving the stored MemoRef unchanged.
    // Comparing raw area.get() before/after would then miss a real payload
    // change and fail to mark the field stale.
    const std::string visible_before = get_logical_field_text(area, field1);

    std::string to_store = user_value;
    std::string memo_err;
    if (!build_x64_memo_stored_value(area, field1, user_value, to_store, memo_err)) {
        cli::cmdout::print_prefixed_message(
            "CALCWRITE",
            dottalk::helpdata::MessageId::CalcWriteDetailText,
            {{"detail", memo_err}});
        return;
    }

    std::string validate_err;
    if (!dottalk::fieldstore::validate_and_normalize(area, field1, to_store, validate_err, &refusal)) {
        cli::cmdout::print_prefixed_message(
            "CALCWRITE",
            dottalk::helpdata::MessageId::CalcWriteDetailText,
            {{"detail", calcwrite_field_error(refusal.type, validate_err)}});
        return;
    }

    // ---- THE WRITE, THROUGH THE FUNNEL ---------------------------------
    //
    // CALCWRITE and REPLACE hand-rolled the SAME TABLE ON / TABLE OFF fork,
    // byte for byte -- the buffer staging, the persistent-journal note, the
    // stale marking, the direct replaceFieldStored call. Two copies of one
    // fork is two doors, and AIF-156 needed ONE place to refuse a write to a
    // PRIMARY key. xbase::cli::replaceFieldStored() owns all of it now.
    //
    // THE COMMENT THIS REPLACES WAS RIGHT AND IS WORTH KEEPING: a direct
    // area.set() + area.writeCurrent() here would bypass the CDX/LMDB replace
    // snapshot path and leave active indexes stale when the written field
    // participates in a tag. The funnel delegates to
    // DbArea::replaceFieldStored() for exactly that reason.
    //
    // The prose stays here. CALCWRITE and REPLACE say different things about
    // the same write, so the funnel returns outcomes and never prints; ask the
    // table state ourselves for which sentence to use.
    const bool buffered = dottalk::table::is_enabled(area0);

    std::string write_err;
    if (!xbase::cli::replaceFieldStored(area, field1, to_store, &write_err)) {
        cli::cmdout::print_prefixed_message(
            "CALCWRITE",
            dottalk::helpdata::MessageId::CalcWriteDetailText,
            {{"detail", (write_err.empty() ? cli::cmdout::message_text(MessageId::ReplaceWriteReason) :
                         area.isReadOnly() && !area.protectRule().on ? cli::cmdout::message_text(MessageId::TableReadOnlyReason) : write_err) + "."}});
        return;
    }

    if (buffered) {
        if (Settings::instance().talk_on.load()) {
            cli::cmdout::print_prefixed_message(
                "CALCWRITE",
                dottalk::helpdata::MessageId::CalcWriteBufferedFieldValueText,
                {{"field", lhs}, {"value", user_value}, {"recno", std::to_string(rn)}});
        } else {
            cli::cmdout::print_prefixed_message(
                "CALCWRITE",
                dottalk::helpdata::MessageId::CalcWriteBufferedFieldText,
                {{"field", lhs}});
        }
        return;
    }


    std::string after;
    try { after = get_logical_field_text(area, field1); } catch (...) { after.clear(); }

    if (visible_before != after) dottalk::table::mark_stale_field(area0, field1);

    // A true return with a non-empty write_err means the record was written but
    // index maintenance afterwards failed. Warn and mark the field stale; the
    // write itself stands. Mirrors the same check in cmd_REPLACE.
    if (!write_err.empty()) {
        dottalk::table::mark_stale_field(area0, field1);
        cli::cmdout::print_prefixed_message(
            "CALCWRITE",
            MessageId::ReplaceOneIndexWarning, {{"detail", write_err}});
    }

    cli::cmdout::print_prefixed_message(
        "CALCWRITE",
        dottalk::helpdata::MessageId::CalcWriteWroteFieldValueText,
        {{"field", lhs}, {"value", user_value}});
}
