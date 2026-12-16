// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: how a table's fields lay out on a character screen of a given size (DESCRIBE FIT)
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental
//
// include/cli/field_fit.hpp -- SELF-DESCRIBING FIELDS, PHASE D3a (2026-12-15).
//
// WHY THIS EXISTS. Every browser (LIST, the TUI browsers, the GUI grid) works
// out on its own how many columns fit across a screen and how a record form
// splits into pages. DESCRIBE FIT answers that once, from the same field
// descriptions DESCRIBE reports (cli/field_display.hpp plus the stored hints),
// so a surface can ask instead of re-deriving. Design doc:
// SELF_DESCRIBING_OBJECTS_DESCRIBE_SCOPING_V1.md, section 4.2 and ruling D-f
// (character cells only, never pixels).
//
// WHAT IT IS. Pure arithmetic over FieldDescription. It reads no rows and
// draws nothing. Its answer is a HINT, provenance "derived:fit_v1"; a surface
// may lay out differently, and the numbers below are its rules, stated:
//
//   GRID (browse). Chrome is 3 lines: header, divider, status. Data rows
//   visible = rows - 3. Hidden fields are skipped. A column is as wide as
//   max(display_width, caption cells), capped at the screen width (then it is
//   flagged truncated). Columns are separated by one cell and packed in field
//   order onto pages of columns: page 1 is what shows first, the rest are
//   reached by scrolling right.
//
//   FORM (one record). Chrome is 2 lines: title and status. Each field is one
//   line "LABEL : value": label = the widest caption, then 3 cells " : ", then
//   the value, which gets the rest of the line. Fields per page = rows - 2.
//   Two-up (two label/value pairs side by side, 2-cell gap) is reported when
//   the widest value still fits whole in half the line. A field whose value is
//   wider than the value cell is flagged; memo-like fields are always flagged,
//   since their text has no fixed width.
//
// Header-only on the field_display.hpp pattern, so the GUI core can use it.

#pragma once

#include <algorithm>
#include <string>
#include <vector>

#include "cli/field_display.hpp"

namespace cli::fielddisp {

inline constexpr const char* kFitRule = "derived:fit_v1";
inline constexpr int kFitGridChrome = 3;   // header, divider, status
inline constexpr int kFitFormChrome = 2;   // title, status
inline constexpr int kFitColGap     = 1;   // between grid columns
inline constexpr int kFitLabelSep   = 3;   // " : " between label and value
inline constexpr int kFitTwoUpGap   = 2;   // between the two halves of a two-up form

// Smallest and largest screens FIT accepts.
inline constexpr int kFitMinCols = 20, kFitMaxCols = 1000;
inline constexpr int kFitMinRows = 5,  kFitMaxRows = 500;

// Character cells in a UTF-8 string: one per code point (no wide-glyph table).
inline int text_cells(const std::string& s) noexcept
{
    int n = 0;
    for (unsigned char c : s) if ((c & 0xC0) != 0x80) ++n;
    return n;
}

inline bool is_memo_like(char t) noexcept
{
    return t == 'M' || t == 'G' || t == 'W' || t == 'P';
}

struct FitColumn {
    std::string name;
    std::string header;      // the caption shown as the column header
    int  width{0};           // cells, before the separator
    int  page{1};            // 1-based page of columns
    bool truncated{false};   // wider than the screen; cut to fit
};

struct FitFormField {
    std::string name;
    std::string reason;      // "memo" or "wider than value"
};

struct FitResult {
    int cols{0};
    int rows{0};

    // Grid.
    int grid_rows_visible{0};
    int grid_pages{0};
    std::vector<FitColumn>   columns;        // visible fields, in field order
    std::vector<std::string> skipped_hidden; // fields left out because hidden

    // Form.
    int  form_label_width{0};
    int  form_value_width{0};
    int  form_fields_per_page{0};
    int  form_pages{0};
    bool form_two_up{false};
    std::vector<FitFormField> form_truncated;
};

// Is "<cols>x<rows>" (also X) a size FIT accepts? Fills cols/rows when it parses,
// and why it does not otherwise.
inline bool parse_fit_size(const std::string& s, int& cols, int& rows, std::string& why)
{
    const auto x = s.find_first_of("xX");
    auto all_digits = [](const std::string& t) {
        return !t.empty() && t.size() <= 4 &&
               std::all_of(t.begin(), t.end(), [](unsigned char c) { return c >= '0' && c <= '9'; });
    };
    if (x == std::string::npos || !all_digits(s.substr(0, x)) || !all_digits(s.substr(x + 1))) {
        why = "FIT needs a screen size as <cols>x<rows>, for example FIT 80x25; got '" + s + "'.";
        return false;
    }
    cols = std::stoi(s.substr(0, x));
    rows = std::stoi(s.substr(x + 1));
    if (cols < kFitMinCols || cols > kFitMaxCols || rows < kFitMinRows || rows > kFitMaxRows) {
        why = "FIT size " + s + " is out of range; columns " + std::to_string(kFitMinCols) + ".." +
              std::to_string(kFitMaxCols) + ", rows " + std::to_string(kFitMinRows) + ".." +
              std::to_string(kFitMaxRows) + ".";
        return false;
    }
    return true;
}

inline FitResult fit(const std::vector<FieldDescription>& fs, int cols, int rows)
{
    FitResult r;
    r.cols = cols;
    r.rows = rows;

    std::vector<const FieldDescription*> shown;
    for (const auto& d : fs) {
        if (d.hidden) r.skipped_hidden.push_back(d.name);
        else          shown.push_back(&d);
    }

    // Grid.
    r.grid_rows_visible = std::max(0, rows - kFitGridChrome);
    int page = 1, used = 0;
    for (const auto* d : shown) {
        FitColumn c;
        c.name   = d->name;
        c.header = d->caption.empty() ? d->name : d->caption;
        c.width  = std::max(d->display_width, text_cells(c.header));
        if (c.width > cols) { c.width = cols; c.truncated = true; }
        const int need = (used == 0) ? c.width : used + kFitColGap + c.width;
        if (used != 0 && need > cols) { ++page; used = c.width; }
        else                          { used = need; }
        c.page = page;
        r.columns.push_back(std::move(c));
    }
    r.grid_pages = shown.empty() ? 0 : page;

    // Form.
    int label = 0, widest_value = 0;
    for (const auto* d : shown) {
        label = std::max(label, text_cells(d->caption.empty() ? d->name : d->caption));
        if (!is_memo_like(d->type)) widest_value = std::max(widest_value, d->display_width);
    }
    r.form_label_width     = label;
    r.form_value_width     = std::max(0, cols - label - kFitLabelSep);
    r.form_fields_per_page = std::max(0, rows - kFitFormChrome);
    if (!shown.empty() && r.form_fields_per_page > 0) {
        r.form_pages = static_cast<int>((shown.size() + r.form_fields_per_page - 1) /
                                        static_cast<std::size_t>(r.form_fields_per_page));
    }
    const int half = (cols - kFitTwoUpGap) / 2;
    r.form_two_up = !shown.empty() && label + kFitLabelSep + widest_value <= half;
    for (const auto* d : shown) {
        if (is_memo_like(d->type))                    r.form_truncated.push_back({d->name, "memo"});
        else if (d->display_width > r.form_value_width) r.form_truncated.push_back({d->name, "wider than value"});
    }
    return r;
}

} // namespace cli::fielddisp
