// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

#include <cstdint>
#include <string>

namespace xbase { class DbArea; }

namespace cli_memo
{
    // FoxPro/VFP .fpt memo, General and Picture values. Returns true when the
    // field is one (out = text, a G/P size marker, empty for null, or a
    // "<memo refused: ...>" reason); false leaves the caller's path unchanged.
    bool resolve_legacy_memo(xbase::DbArea& area,
                             int field1,
                             const std::string& raw_value,
                             std::string& out);

    // LIST marker for those fields ("Memo"/"memo", "Blob"/"blob", "Gen"/"gen",
    // "Pic"/"pic").
    bool legacy_memo_list_marker(const xbase::DbArea& area,
                                 int field1,
                                 const std::string& raw_value,
                                 std::string& out);

    // x64 BLOB (W) marker: "<blob N bytes>", "<blob 0 bytes>" or
    // "<blob refused: ...>". Returns false when the field is not an x64 BLOB.
    // The caller decides NULL first. A Visual FoxPro Blob answers here too, from
    // its .fpt (DQ-0242); so does x64_blob_bytes below.
    bool x64_blob_marker(xbase::DbArea& area,
                         int field1,
                         const std::string& raw_value,
                         std::string& out);

    // DQ-0084 B2b: an x64 BLOB (W) field's VALUE -- its bytes, exactly (a
    // blank slot is the empty BLOB). Expressions and SQLSEL rows carry this;
    // only display turns it into the marker. Returns false when the field is
    // not a BLOB; true with `ok` false (and `out` empty) when the store
    // refuses, so a caller can report rather than treat the id as bytes.
    bool x64_blob_bytes(xbase::DbArea& area,
                        int field1,
                        const std::string& raw_value,
                        std::string& out,
                        bool* ok = nullptr,
                        std::string* reason = nullptr);

    // The marker for a BLOB value already in hand (a SQLSEL cell).
    std::string blob_marker_for_size(std::uint64_t bytes);

    std::string resolve_display_value(xbase::DbArea& area,
                                      int field1,
                                      const std::string& raw_value);

    // The same value for a screen: a memo that holds a picture or other binary
    // data shows as "<PNG picture N bytes>" or "<binary N bytes>" (DQ-0241), and
    // text comes back as UTF-8, read in the table's code page (DQ-0243).
    std::string resolve_screen_value(xbase::DbArea& area,
                                     int field1,
                                     const std::string& raw_value);

    // Strict memo read (EXPORT ... MEMO TEXT). NotMemo: the field is not a
    // memo, use the raw value. Text: out holds the memo text (empty for a blank
    // slot). Refused: reason says why (no backend, unreadable, binary, G/P,
    // dBASE .dbt). Never falls back to the object id.
    enum class MemoTextAnswer { NotMemo, Text, Refused };

    MemoTextAnswer read_memo_text_strict(xbase::DbArea& area,
                                         int field1,
                                         const std::string& raw_value,
                                         std::string& out,
                                         std::string& reason);
}
