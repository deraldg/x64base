// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: the one answer to "how wide, which way aligned, and under what caption is this field shown"
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental
//
// include/cli/field_display.hpp -- SELF-DESCRIBING FIELDS, PHASE D1 (2026-12-14).
//
// WHY THIS EXISTS. Every surface that showed a field worked its width out on
// its own: LIST's full-row path (smartlist_output.cpp), LIST's projection path
// (cmd_smartlist.cpp), the GUI snapshot (gui_runtime_adapter.cpp, which used
// the STORED length), the ODBC driver and the TUI browsers. The two LIST copies
// had already drifted: the AIF-197 fix (a DateTime holds 8 bytes and displays
// 14; an Integer holds 4 and displays 11) reached the full-row path and not the
// projection path, so `LIST <datetime field>` still cut the value to 8. That is
// the N-surfaces-times-M-rules shape the DESCRIBE contract exists to end.
//
// THE CONTRACT. Design doc: SELF_DESCRIBING_OBJECTS_DESCRIBE_SCOPING_V1.md
// (owner rulings D-a..D-l approved 2026-12-14). Two rules from it bind here:
//
//   1. FACTS ARE NOT HINTS. Name, type, length, decimals, nullable and primary
//      come from the table and nothing may override them. Display width,
//      alignment and caption are HINTS that later layers (domains, stored field
//      properties, a UIDEF form, a user) may replace.
//   2. EVERY HINT SAYS WHERE IT CAME FROM. In D1 nothing is stored yet, so every
//      hint is `derived:<rule>` or `default:<rule>`. A renderer may trust a
//      `stored` value and must treat a derived one as a guess -- the same rule
//      UIDEF already enforces for a derived dimension (DEV-22 section 6).
//
// UNITS ARE CHARACTER CELLS, never pixels. A renderer maps cells to pixels with
// its own font.
//
// WHAT THIS FILE DOES NOT DECIDE. A surface's PRESENTATION POLICY stays with the
// surface: LIST caps a header at 24 characters and its projection path clamps
// columns to [8,32] / [8,18]. Those are choices about a report, not facts about
// a field, so they live where they are and call display_data_width() for the
// part that IS a fact.
//
// Header-only on the null_display.hpp pattern, so the GUI core can use it
// without linking the CLI.

#pragma once

#include <string>
#include <vector>

#include "cli/null_display.hpp"
#include "xbase.hpp"

namespace cli::fielddisp {

// The contract version DESCRIBE reports. Bump it when a key is added or a
// meaning changes, never silently.
inline constexpr const char* kContract = "describe_v1";

// How many cells the field's VALUE needs, before any column-header or NULL
// widening. Binary types store fewer bytes than they display; sizing them by
// storage bytes cut the value (AIF-197, the MOODLE lane: PULLED_AT listed as 9
// characters).
inline int display_data_width(const xbase::FieldDef& f) noexcept
{
    int stored = static_cast<int>(f.length);
    if (f.type == 'T' && stored < 18) stored = 18;   // YYYYMMDDHHMMSS.mmm
    if (f.type == 'I' && stored < 11) stored = 11;   // -2147483648
    // x64 BLOB W(8) shows "<blob N bytes>", never the 8 id bytes (DQ-0084
    // B-i); 23 cells hold the marker up to the hard cap 2147483647.
    if ((f.type == 'W' || f.type == 'w') && stored < 23) stored = 23;
    return stored < 1 ? 1 : stored;
}

// The rule display_data_width() applied, for the provenance string.
inline const char* display_data_width_rule(const xbase::FieldDef& f) noexcept
{
    if (f.type == 'T' && f.length < 18) return "derived:type_T_displays_18";
    if (f.type == 'I' && f.length < 11) return "derived:type_I_displays_11";
    if ((f.type == 'W' || f.type == 'w') && f.length < 23) return "derived:type_W_displays_blob_marker_23";
    return "derived:length";
}

// Value width including the six-cell `.NULL.` marker for a nullable field.
inline int display_width(const xbase::DbArea& a, int field1)
{
    const auto& f = a.fields().at(static_cast<std::size_t>(field1 - 1));
    return cli::nulldisp::widen_for_null(a, field1, display_data_width(f));
}

// Numbers read right-aligned; everything else left. A hint, not a fact.
inline bool is_numeric_type(char t) noexcept
{
    return t == 'N' || t == 'F' || t == 'I' || t == 'B' || t == 'Y';
}

struct FieldDescription {
    // FACTS -- from the table, never overridden.
    int         ordinal{0};
    std::string name;
    char        type{'C'};
    unsigned    length{0};
    unsigned    decimals{0};
    bool        nullable{false};
    bool        primary{false};   // the one-field key (enforced, mints on APPEND)
    bool        autoinc{false};   // a VFP or classic field declared AUTOINC (numbered by the table, read-only)
    // DQ-0149 K1: position 1..N in the table's primary key, one-field or
    // composite; 0 when the field is not part of it. A composite key is
    // declared, not enforced, until K3.
    int         key_seq{0};
    int         key_parts{0};     // how many fields the key has (0 = none)

    // AIF-184 RD3: the field's rule in its own database asks for a value, and
    // what a new row gets when none is given ("" when there is no default).
    // Filled by dottalk::display::overlay_all().
    bool        required{false};
    std::string default_value;

    // HINTS -- each with its provenance.
    int         display_width{0};
    std::string display_width_prov;
    std::string align;          // "left" | "right"
    std::string align_prov;
    std::string caption;
    std::string caption_prov;

    // Phase D2 hints. Empty until a stored property or a domain supplies one;
    // prov "none" means nothing stated it and the renderer chooses.
    std::string caption_msgid;  // message-catalog key for a translated caption
    std::string format;         // a TRANSFORM() picture
    std::string format_prov{"none"};
    bool        hidden{false};
    std::string hidden_prov{"default:shown"};
    std::string help;
    std::string help_prov{"none"};
    std::string domain;         // the display domain bound, if any
};

inline FieldDescription describe_field(const xbase::DbArea& a, int field1)
{
    const auto& f = a.fields().at(static_cast<std::size_t>(field1 - 1));
    FieldDescription d;
    d.ordinal  = field1;
    d.name     = f.name;
    d.type     = f.type;
    d.length   = f.length;
    d.decimals = f.decimals;
    d.nullable = a.fieldIsNullable(field1);
    d.primary  = (a.primaryFieldIndex() == field1);
    d.autoinc  = a.isAutoIncField(field1);
    {
        const std::vector<int> pk = a.primaryKeyFields();
        d.key_parts = static_cast<int>(pk.size());
        for (std::size_t i = 0; i < pk.size(); ++i)
            if (pk[i] == field1) d.key_seq = static_cast<int>(i + 1);
    }

    d.display_width = display_width(a, field1);
    d.display_width_prov = display_data_width_rule(f);
    if (d.nullable && display_data_width(f) < cli::nulldisp::kMarkerWidth) {
        d.display_width_prov = "derived:nullable_marker";
    }

    const bool num = is_numeric_type(f.type);
    d.align      = num ? "right" : "left";
    d.align_prov = num ? "derived:type_numeric" : "derived:type_text";

    // The name, until a stored property or a domain says otherwise (phase D2,
    // cli/display_catalog.hpp, overlays this).
    d.caption      = f.name;
    d.caption_prov = "default:name";
    return d;
}

inline std::vector<FieldDescription> describe_fields(const xbase::DbArea& a)
{
    std::vector<FieldDescription> out;
    const int n = static_cast<int>(a.fields().size());
    out.reserve(static_cast<std::size_t>(n));
    for (int i = 1; i <= n; ++i) out.push_back(describe_field(a, i));
    return out;
}

} // namespace cli::fielddisp
