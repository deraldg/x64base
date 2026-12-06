// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "cli/memo_display.hpp"

#include "xbase.hpp"
#include "xbase_64.hpp"
#include "xbase/x64_memo_slot.hpp"
#include "xbase/fpt_reader.hpp"
#include "memo/memo_auto.hpp"
#include "memo/memostore.hpp"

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
bool resolve_legacy_memo(xbase::DbArea& area,
                         int field1,
                         const std::string& raw_value,
                         std::string& out)
{
    const auto& fields = area.fields();
    if (field1 < 1 || field1 > static_cast<int>(fields.size())) return false;
    if (area.versionByte() == xbase::DBF_VERSION_64) return false;

    const auto& f = fields[static_cast<std::size_t>(field1 - 1)];
    const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(f.type)));
    if (t != 'M' && t != 'G' && t != 'P') return false;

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
        if (s.empty()) { out.clear(); return true; }
        if (std::all_of(s.begin(), s.end(),
                        [](char c) { return c >= '0' && c <= '9'; })) {
            out = "<memo refused: dBASE .dbt memos are planned, not read yet (block " + s + ")>";
            return true;
        }
        return false;
    }
    if (area.memoKind() == Kind::NONE) {
        if (t == 'M' && f.length == 10) return false;   // dBASE-shaped, no sidecar
        out = "<memo refused: no .fpt memo file beside the table>";
        return true;
    }

    const auto r = xbase::fpt::read_memo(area.memoPath(), t, f.length, raw_value);
    switch (r.status) {
        case xbase::fpt::ReadStatus::Null:
            out.clear();
            return true;
        case xbase::fpt::ReadStatus::Error:
            out = "<memo refused: " + r.error + ">";
            return true;
        case xbase::fpt::ReadStatus::Ok:
            break;
    }
    if (t == 'M') {
        out = r.bytes;
    } else {
        out = std::string(t == 'G' ? "<General " : "<Picture ") +
              std::to_string(r.bytes.size()) + " bytes>";
    }
    return true;
}

// LIST column marker for a FoxPro/VFP memo, General or Picture field, VFP's own
// convention: "Memo"/"Gen"/"Pic" when the pointer is set, lower case when not.
// Reads only the pointer; never opens the memo file.
bool legacy_memo_list_marker(const xbase::DbArea& area,
                             int field1,
                             const std::string& raw_value,
                             std::string& out)
{
    const auto& fields = area.fields();
    if (field1 < 1 || field1 > static_cast<int>(fields.size())) return false;
    if (area.versionByte() == xbase::DBF_VERSION_64) return false;
    if (area.memoKind() == xbase::DbArea::MemoKind::DBT) return false;
    const auto& f = fields[static_cast<std::size_t>(field1 - 1)];
    const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(f.type)));
    if (t != 'M' && t != 'G' && t != 'P') return false;
    if (t == 'M' && f.length == 10 && area.memoKind() == xbase::DbArea::MemoKind::NONE)
        return false;
    bool set = false;
    for (char c : raw_value)
        if (c != '\0' && c != ' ') { set = true; break; }
    const char* word = (t == 'M') ? "memo" : (t == 'G') ? "gen" : "pic";
    out = word;
    if (set) out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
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

    if (!is_x64_memo_field(area, field1))
        return raw_value;

    const std::uint64_t object_id = parse_u64_or_zero(raw_value);
    if (object_id == 0)
        return std::string{};

    auto* store = memo_store_for_area(area);
    if (!store)
        return raw_value;

    std::string text;
    if (!store->get_text_id(object_id, text, nullptr))
        return raw_value;

    return text;
}

} // namespace cli_memo