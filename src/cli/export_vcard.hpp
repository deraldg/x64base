// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns:
// project: project.x64base.runtime
// lane: data_formats
// owner: member.derald
// status: supported

// src/cli/export_vcard.hpp -- EXPORT ... VCARD [VERSION 3.0|4.0] (lane M5, step V2).
#pragma once

#include <string>

namespace xbase { class DbArea; }

namespace cli_export {

// Write the rows of a CARDPROP-shaped `area` (fields CARD_ID, SEQ, NAME,
// VALUE; GRP and PARAMS optional) to `dest` as vCards, one card per CARD_ID
// in CARD_ID/SEQ order. Rulings V-b, V-c, V-h (AIF-206 section 4c): version
// "4.0" (default) or "3.0"; values escaped, CRLF line ends, lines folded at
// 75 octets without splitting a UTF-8 character. All or nothing: a side file
// renamed into place; a refusal names the row and field and leaves no file.
// Prints its own result lines. Returns true when the file was written.
bool export_area_to_vcard(xbase::DbArea& area,
                          std::string dest,
                          const std::string& version,
                          bool restore_cursors);

} // namespace cli_export
