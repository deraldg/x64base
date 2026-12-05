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

} // namespace dottalk::fieldstore
