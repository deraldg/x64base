// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: memo text display and strict read (blank / text / unreadable), EXPORT MEMO TEXT
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "cli/memo_display.hpp"

#include "xbase.hpp"
#include "xbase_64.hpp"
#include "xbase/x64_memo_slot.hpp"
#include "xbase/code_page.hpp"
#include "xbase/fpt_reader.hpp"
#include "memo/memo_auto.hpp"
#include "memo/memostore.hpp"
#include "memo/memo_text_strict.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>

namespace cli_memo
{
namespace
{

// THE PREDICATE AND THE PARSER HAVE ONE OWNER -- xbase/x64_memo_slot.hpp (R149).
// What stood here were two of ten identical private bodies. Deleting them is
// the point: this predicate decides what a field READ returns, whether a value
// may be treated as an object id, and whether a WRITE lays down raw bytes --
// three layers that must not be able to disagree.
using xbase::is_x64_memo_field;
using xbase::is_x64_blob_field;
using xbase::parse_u64_or_zero;

static dottalk::memo::MemoStore* memo_store_for_area(xbase::DbArea& area) noexcept
{
    auto* backend = cli_memo::memo_backend_for(area);
    if (!backend) return nullptr;
    return dynamic_cast<dottalk::memo::MemoStore*>(backend);
}

} // namespace

// FoxPro / VFP memo, General and Picture values (2026-12-04). x64base never
// read .fpt before; these values used to print as their 4 raw pointer bytes.
// Text memos come back as stored bytes (no codepage translation yet); G and P
// come back as a short marker, never as raw OLE bytes on a terminal; anything
// the reader cannot read comes back as a refusal that names the reason.
// dBASE .dbt memos have a declared slot below that refuses until a reader exists.
// ONE BODY, TWO READERS (EXPORT MEMO TEXT, 2026-12-15). The display path wants
// a printable string (a refusal is shown in angle brackets); the strict path
// wants to know WHETHER it was a refusal without parsing the text, because a
// real memo may itself begin with "<memo refused:". So the body reports the
// kind of answer, and resolve_legacy_memo formats it exactly as before.
enum class LegacyAnswer { NotLegacy, Text, Refused, BinaryMarker };

static LegacyAnswer legacy_memo_answer(xbase::DbArea& area,
                                       int field1,
                                       const std::string& raw_value,
                                       std::string& out)
{
    const auto& fields = area.fields();
    if (field1 < 1 || field1 > static_cast<int>(fields.size())) return LegacyAnswer::NotLegacy;
    if (area.versionByte() == xbase::DBF_VERSION_64) return LegacyAnswer::NotLegacy;

    const auto& f = fields[static_cast<std::size_t>(field1 - 1)];
    const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(f.type)));
    if (t != 'M' && t != 'G' && t != 'P') return LegacyAnswer::NotLegacy;

    using Kind = xbase::DbArea::MemoKind;
    if (area.memoKind() == Kind::DBT) {
        // THE .dbt SLOT (owner, 2026-12-04): dBASE memos are planned, so the
        // dispatch names them and a reader drops in HERE later, beside the FPT
        // branch below. Until then a real dBASE pointer (10 ASCII digits)
        // refuses and says so. A blank slot is an empty memo. Anything else is
        // text an older DotTalk++ stored inline before AIF-070 W0 refused memo
        // writes; it stays visible as it always was rather than being hidden.
        std::string s = raw_value;
        while (!s.empty() && (s.back() == ' ' || s.back() == '\0')) s.pop_back();
        std::size_t i = 0;
        while (i < s.size() && (s[i] == ' ' || s[i] == '\0')) ++i;
        s.erase(0, i);
        if (s.empty()) { out.clear(); return LegacyAnswer::Text; }
        if (std::all_of(s.begin(), s.end(),
                        [](char c) { return c >= '0' && c <= '9'; })) {
            out = "dBASE .dbt memos are planned, not read yet (block " + s + ")";
            return LegacyAnswer::Refused;
        }
        return LegacyAnswer::NotLegacy;
    }
    if (area.memoKind() == Kind::NONE) {
        if (t == 'M' && f.length == 10) return LegacyAnswer::NotLegacy;   // dBASE-shaped, no sidecar
        out = "no .fpt memo file beside the table";
        return LegacyAnswer::Refused;
    }

    const auto r = xbase::fpt::read_memo(area.memoPath(), t, f.length, raw_value);
    switch (r.status) {
        case xbase::fpt::ReadStatus::Null:
            out.clear();
            return LegacyAnswer::Text;
        case xbase::fpt::ReadStatus::Error:
            out = r.error;
            return LegacyAnswer::Refused;
        case xbase::fpt::ReadStatus::Ok:
            break;
    }
    if (t == 'M') {
        out = r.bytes;
        return LegacyAnswer::Text;
    }
    out = std::string(t == 'G' ? "<General " : "<Picture ") +
          std::to_string(r.bytes.size()) + " bytes>";
    return LegacyAnswer::BinaryMarker;
}

bool resolve_legacy_memo(xbase::DbArea& area,
                         int field1,
                         const std::string& raw_value,
                         std::string& out)
{
    switch (legacy_memo_answer(area, field1, raw_value, out)) {
        case LegacyAnswer::NotLegacy:
            return false;
        case LegacyAnswer::Refused:
            out = "<memo refused: " + out + ">";
            return true;
        case LegacyAnswer::Text:
        case LegacyAnswer::BinaryMarker:
            return true;
    }
    return false;
}

// The bytes of a Visual FoxPro Blob field (DQ-0242). An empty slot is the empty
// BLOB. False, with the reason, when the .fpt cannot answer.
static bool vfp_blob_read(const xbase::DbArea& area, int field1, const std::string& raw_value,
                          std::string& out, std::string& why)
{
    out.clear();
    if (area.memoKind() != xbase::DbArea::MemoKind::FPT) {
        why = "no .fpt memo file beside the table";
        return false;
    }
    const auto& f = area.fields()[static_cast<std::size_t>(field1 - 1)];
    auto r = xbase::fpt::read_memo(area.memoPath(), 'W', f.length, raw_value);
    if (r.status == xbase::fpt::ReadStatus::Error) {
        why = r.error;
        return false;
    }
    if (r.status == xbase::fpt::ReadStatus::Ok) out = std::move(r.bytes);
    return true;
}

// LIST column marker for a FoxPro/VFP memo, Blob, General or Picture field, VFP's
// own convention: "Memo"/"Blob"/"Gen"/"Pic" when the pointer is set, lower case when not.
// Reads only the pointer; never opens the memo file.
bool legacy_memo_list_marker(const xbase::DbArea& area,
                             int field1,
                             const std::string& raw_value,
                             std::string& out)
{
    const auto& fields = area.fields();
    if (field1 < 1 || field1 > static_cast<int>(fields.size())) return false;
    if (area.versionByte() == xbase::DBF_VERSION_64) {
        // x64 BLOB: the same marker LIST, DISPLAY and BROWSE show (B-i). The
        // size lookup needs the store, which hangs off a non-const area.
        return x64_blob_marker(const_cast<xbase::DbArea&>(area), field1, raw_value, out);
    }
    if (area.memoKind() == xbase::DbArea::MemoKind::DBT) return false;
    const auto& f = fields[static_cast<std::size_t>(field1 - 1)];
    const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(f.type)));
    if (t != 'M' && t != 'G' && t != 'P' && !xbase::is_vfp_blob_field(area, field1)) return false;
    if (t == 'M' && f.length == 10 && area.memoKind() == xbase::DbArea::MemoKind::NONE)
        return false;
    bool set = false;
    for (char c : raw_value)
        if (c != '\0' && c != ' ') { set = true; break; }
    const char* word = (t == 'M') ? "memo" : (t == 'W') ? "blob" : (t == 'G') ? "gen" : "pic";
    out = word;
    if (set) out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    return true;
}

// x64 BLOB (W) DISPLAY MARKER (DQ-0084 phase B1, ruling B-i, 2026-12-18 PT).
// A BLOB is never shown as its bytes -- not on a terminal, not in a column --
// and no longer as its object id: it shows "<blob N bytes>", "<blob 0 bytes>"
// for the empty BLOB (id 0, or a never-written space-filled slot), and
// "<blob refused: ...>" when the store cannot answer. NULL is decided by the
// caller BEFORE this (the null bitmap, R1), exactly as for a memo. Reads only
// the object's size, never its payload. A Visual FoxPro Blob shows the same
// marker (DQ-0242).
bool x64_blob_marker(xbase::DbArea& area,
                     int field1,
                     const std::string& raw_value,
                     std::string& out)
{
    if (xbase::is_vfp_blob_field(area, field1)) {
        std::string bytes, why;
        out = vfp_blob_read(area, field1, raw_value, bytes, why)
                  ? blob_marker_for_size(bytes.size())
                  : "<blob refused: " + why + ">";
        return true;
    }
    if (!is_x64_blob_field(area, field1)) return false;
    const std::uint64_t id = parse_u64_or_zero(raw_value);
    if (id == 0 || id == dottalk::memo::kSpaceFilledMemoSlot) {
        out = "<blob 0 bytes>";
        return true;
    }
    auto* store = memo_store_for_area(area);
    if (!store) {
        out = "<blob refused: memo backend not attached>";
        return true;
    }
    std::uint64_t bytes = 0;
    if (!store->get_object_size_id(id, bytes, nullptr)) {
        out = "<blob refused: object " + std::to_string(id) + " could not be read>";
        return true;
    }
    out = blob_marker_for_size(bytes);
    return true;
}

std::string blob_marker_for_size(std::uint64_t bytes)
{
    return "<blob " + std::to_string(bytes) + (bytes == 1 ? " byte>" : " bytes>");
}

bool x64_blob_bytes(xbase::DbArea& area,
                    int field1,
                    const std::string& raw_value,
                    std::string& out,
                    bool* ok,
                    std::string* reason)
{
    out.clear();
    if (ok) *ok = true;
    std::string why;
    if (xbase::is_vfp_blob_field(area, field1)) {
        if (!vfp_blob_read(area, field1, raw_value, out, why)) {
            if (ok) *ok = false;
            if (reason) *reason = why;
        }
        return true;
    }
    if (!is_x64_blob_field(area, field1)) return false;
    const auto answer = dottalk::memo::read_blob_strict_by_id(
        memo_store_for_area(area), parse_u64_or_zero(raw_value), out, why);
    if (answer != dottalk::memo::StrictBlobAnswer::Bytes) {
        out.clear();
        if (ok) *ok = false;
        if (reason) *reason = why;
    }
    return true;
}

std::string resolve_display_value(xbase::DbArea& area,
                                  int field1,
                                  const std::string& raw_value)
{
    {
        std::string legacy;
        if (resolve_legacy_memo(area, field1, raw_value, legacy))
            return legacy;
    }

    {
        std::string blob;
        if (x64_blob_marker(area, field1, raw_value, blob))
            return blob;
    }

    if (!is_x64_memo_field(area, field1))
        return raw_value;

    // A slot no writer has touched is all spaces; it reads as a number, but it
    // is a blank memo (memo/memo_text_strict.hpp has the same rule).
    const std::uint64_t object_id = parse_u64_or_zero(raw_value);
    if (object_id == 0 || object_id == dottalk::memo::kSpaceFilledMemoSlot)
        return std::string{};

    auto* store = memo_store_for_area(area);
    if (!store)
        return raw_value;

    std::string text;
    if (!store->get_text_id(object_id, text, nullptr))
        return raw_value;

    return text;
}

// SCREEN VALUE (DQ-0241). Old tables keep pictures in memo fields, and DISPLAY
// used to print their bytes to the terminal. A memo that is not text shows as
// "<PNG picture 4096 bytes>" or "<binary 4096 bytes>". Only the screen gets the
// label: resolve_display_value also feeds SQLSEL rows and TUPLE, which need the
// memo's own bytes.
//
// "Not text" means a zero byte inside the value. The picture formats named here
// all have one early on. Zeros at the END are padding some writers leave, so
// they do not count. The FoxPro binary flag alone does not count either: it
// means "do not translate the code page", and such a memo is often plain text.
static bool not_text(const std::string& bytes)
{
    const auto last = bytes.find_last_not_of('\0');
    if (last == std::string::npos) return !bytes.empty();
    const auto zero = bytes.find('\0');
    return zero != std::string::npos && zero < last;
}

// A Windows bitmap without its 14-byte "BM" file header, as Xbase++ tables keep
// it: a 40-byte BITMAPINFOHEADER, one plane, a real colour depth.
static bool bare_bitmap(const std::string& b)
{
    if (b.size() < 40) return false;
    const auto at = [&b](std::size_t i) { return static_cast<unsigned char>(b[i]); };
    if (at(0) != 40 || at(1) != 0 || at(2) != 0 || at(3) != 0) return false;
    if (at(12) != 1 || at(13) != 0 || at(15) != 0) return false;
    switch (at(14)) {
        case 1: case 4: case 8: case 16: case 24: case 32: return true;
        default: return false;
    }
}

static const char* picture_kind(const std::string& b)
{
    if (b.rfind("\x89PNG\r\n\x1a\n", 0) == 0) return "PNG picture";
    if (b.rfind("\xFF\xD8\xFF", 0) == 0) return "JPEG picture";
    if (b.rfind("GIF87a", 0) == 0 || b.rfind("GIF89a", 0) == 0) return "GIF picture";
    if (b.rfind("BM", 0) == 0 || bare_bitmap(b)) return "BMP picture";
    return "binary";
}

std::string resolve_screen_value(xbase::DbArea& area,
                                 int field1,
                                 const std::string& raw_value)
{
    std::string shown = resolve_display_value(area, field1, raw_value);
    const auto& fields = area.fields();
    if (field1 < 1 || field1 > static_cast<int>(fields.size())) return shown;
    const char t = fields[static_cast<std::size_t>(field1 - 1)].type;
    if ((t != 'M' && t != 'm') || !not_text(shown))
        return xbase::codepage::field_text(area, field1, std::move(shown));   // DQ-0243
    return std::string("<") + picture_kind(shown) + " " + std::to_string(shown.size()) + " bytes>";
}

// STRICT MEMO TEXT (EXPORT ... MEMO TEXT, 2026-12-15). Unlike
// resolve_display_value, which falls back to the raw object id when a memo
// cannot be read, this never guesses: a blank slot is empty text, a readable
// text memo is its bytes, and anything else is a refusal with a reason.
MemoTextAnswer read_memo_text_strict(xbase::DbArea& area,
                                     int field1,
                                     const std::string& raw_value,
                                     std::string& out,
                                     std::string& reason)
{
    out.clear();
    reason.clear();

    {
        std::string legacy;
        switch (legacy_memo_answer(area, field1, raw_value, legacy)) {
            case LegacyAnswer::NotLegacy:
                break;
            case LegacyAnswer::Text:
                out = std::move(legacy);
                return MemoTextAnswer::Text;
            case LegacyAnswer::Refused:
                reason = std::move(legacy);
                return MemoTextAnswer::Refused;
            case LegacyAnswer::BinaryMarker:
                reason = "General/Picture field holds binary data (" + legacy + ")";
                return MemoTextAnswer::Refused;
        }
    }

    if (xbase::is_blob_field(area, field1)) {
        // A BLOB holds bytes, never text (B-d). Text formats carry BLOBs as
        // base64 from phase B3; until then the strict text read refuses.
        reason = "the field is a BLOB (bytes, not text); text exports carry BLOBs from phase B3";
        return MemoTextAnswer::Refused;
    }

    if (!is_x64_memo_field(area, field1))
        return MemoTextAnswer::NotMemo;

    // The x64 rule (blank and never-written slots, refusals) has one owner,
    // memo/memo_text_strict.hpp, shared with the pydottalk binding (F-j).
    switch (dottalk::memo::read_text_strict_by_id(memo_store_for_area(area),
                                                  parse_u64_or_zero(raw_value),
                                                  out, reason)) {
        case dottalk::memo::StrictTextAnswer::Text:
            return MemoTextAnswer::Text;
        case dottalk::memo::StrictTextAnswer::Refused:
            return MemoTextAnswer::Refused;
    }
    return MemoTextAnswer::Refused;
}

} // namespace cli_memo