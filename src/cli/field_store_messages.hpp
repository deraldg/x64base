// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: CLI rendering of field validation errors
// project: project.x64base.runtime
// owner: member.derald
// status: candidate

#pragma once

#include "cli/command_output.hpp"
#include "cli/field_store_validation.hpp"

namespace cli::cmdout {

// SQLSEL and REPLACE add their own punctuation around the validation detail.
// Keep the validator's canonical text for field types without a translation.
inline void localize_field_error(const dottalk::fieldstore::StoreRefusal& refusal,
                                 std::string& detail) {
    if (refusal.type != 'N') return;
    detail = message_text(dottalk::helpdata::MessageId::ReplaceMultiInvalidNumericForFieldText);
    if (!detail.empty() && detail.back() == '.') detail.pop_back();
}

} // namespace cli::cmdout
