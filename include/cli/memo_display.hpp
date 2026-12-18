// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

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

    // LIST marker for those fields ("Memo"/"memo", "Gen"/"gen", "Pic"/"pic").
    bool legacy_memo_list_marker(const xbase::DbArea& area,
                                 int field1,
                                 const std::string& raw_value,
                                 std::string& out);

    // x64 BLOB (W) marker: "<blob N bytes>", "<blob 0 bytes>" or
    // "<blob refused: ...>". Returns false when the field is not an x64 BLOB.
    // The caller decides NULL first.
    bool x64_blob_marker(xbase::DbArea& area,
                         int field1,
                         const std::string& raw_value,
                         std::string& out);

    std::string resolve_display_value(xbase::DbArea& area,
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
