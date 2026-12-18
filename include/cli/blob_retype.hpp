// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: the row check before a memo-to-BLOB retype (DQ-0084 B5): every object read as bytes, tallied
// project: project.x64base.runtime
// lane: AIF-070
// owner: member.derald
// status: candidate
// Notes: ASCII only. Header-only so the CLI (FIELDMGR MODIFY ... TYPE W) and
// the ctest dottalkpp_x64_blob_convert_test run the same check.
#pragma once

#include "cli/blob_tally.hpp"
#include "memo/memo_text_strict.hpp"
#include "memo/memostore.hpp"
#include "xbase.hpp"

#include <cstdint>
#include <cstdlib>
#include <string>

namespace cli_blob {

// Reads field `field1` of EVERY record (deleted ones too: PACK keeps their
// objects until it runs) as bytes, with the strict BLOB reader every BLOB
// path uses: NULL is counted, a blank slot is the empty BLOB, any other id
// must name a Binary object in `store`. Each value goes into `tally` under
// key field1, so the caller can print the same check line IMPORT and EXPORT
// print. False with `why` naming the record on the first refusal. The area's
// position is left at the last record read.
inline bool verify_rows_as_blob(xbase::DbArea& area, int field1,
                                dottalk::memo::MemoStore* store,
                                BlobTally& tally, std::string& why)
{
    const auto& f = area.fields()[static_cast<std::size_t>(field1 - 1)];
    const std::uint64_t n = area.recCount64();
    for (std::uint64_t rn = 1; rn <= n; ++rn) {
        if (!area.gotoRec64(rn) || !area.readCurrent()) {
            why = "record " + std::to_string(rn) + " could not be read";
            return false;
        }
        if (area.fieldIsNullFromBuffer(field1)) {
            tally.add_null(static_cast<std::size_t>(field1));
            continue;
        }
        const std::string slot = area.get(field1);
        std::uint64_t id = 0;
        bool blank = true;
        for (char c : slot) {
            if (c == ' ') continue;
            blank = false;
            if (c < '0' || c > '9') { id = 0; break; }
            id = id * 10 + static_cast<std::uint64_t>(c - '0');
        }
        if (!blank && id == 0) {
            why = "record " + std::to_string(rn) + ", field " + f.name +
                  ": the slot does not hold an object id";
            return false;
        }
        std::string bytes;
        std::string reason;
        if (dottalk::memo::read_blob_strict_by_id(store, id, bytes, reason) !=
            dottalk::memo::StrictBlobAnswer::Bytes) {
            why = "record " + std::to_string(rn) + ", field " + f.name +
                  " cannot be read as bytes: " + reason;
            return false;
        }
        tally.add(static_cast<std::size_t>(field1), bytes);
    }
    return true;
}

} // namespace cli_blob
