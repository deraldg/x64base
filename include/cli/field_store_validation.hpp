// @dottalk.file v1
// subsystem: cli
// layer: header
// project: project.x64base.runtime
// lane: AIF-074
// owner: member.derald
// status: supported

#pragma once

#include <string>

namespace xbase { class DbArea; }

namespace dottalk::fieldstore {

// Why a value was refused (WM-3e-2, AIF-177). `type` is the field's type letter
// (upper case). `reason` separates text that is not a value of that type at all
// (Format) from a value of the type that does not fit the field (Range: too
// wide, too many decimals, outside the type's range). Callers word their own
// refusal from it; SQL maps it to a SQLSTATE.
struct StoreRefusal {
    enum class Reason { None, Format, Range };
    char type = '\0';
    Reason reason = Reason::None;
};

// Validate and canonicalize a textual value for one physical field: the ONE
// type gate, used by REPLACE, MULTIREP, CALCWRITE and SQLsel DML (src/cli/
// field_store_validation.cpp). On success `stored_value` is in the field
// codec's canonical textual form. On refusal `error` holds REPLACE's wording
// and, when given, `refusal` says why.
bool validate_and_normalize(const xbase::DbArea& area,
                            int field1,
                            std::string& stored_value,
                            std::string& error,
                            StoreRefusal* refusal = nullptr);

// True when `raw` is a plain decimal number (the N/F grammar) carrying a
// NON-ZERO digit past `decimals` fractional places, i.e. storing it rounds
// (owner ruling 2026-12-09). Trailing zeros past the field's decimals change
// nothing and answer false. A pure question: validate_and_normalize is not
// changed by it, so REPLACE behaves as before. SQL DML asks it to warn 01S07.
bool numeric_text_rounds(const std::string& raw, int decimals);

// For verbs that re-encode a STORED value into a field of the same width and
// decimals (COPY TO AS, SORT; 2026-12-08). A value read from a field it fits
// can never overflow its copy, so what this catches is a FOREIGN file's bad
// cell: text in an N/F field, or a number wider than its field. True for a
// blank, a number that fits, or an all-asterisk overflow marker (copied as it
// is -- the copy stays faithful to the file it came from). False otherwise,
// with `why` worded for the refusal.
bool numeric_cell_copyable(const std::string& value, char type, int width, int decimals,
                           std::string& why);

} // namespace dottalk::fieldstore
