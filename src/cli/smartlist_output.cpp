// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: LIST presentation: column widths from the shared field-display answer (DESCRIBE), LIST FIELDS
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "cli/field_display.hpp"
#include "cli/null_display.hpp"
#include "cli/memo_display.hpp"
#include "cli/text_cells.hpp"
#include "xbase/code_page.hpp"
#include "smartlist_output.hpp"

#include "cli/table_state.hpp"

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <string>

namespace cli::smartlist {

namespace {

// Presentation policy only.
//
// Storage/name authority is not affected here:
// - STRUCT and diagnostics remain the place to see full schema names.
// - LIST is a report-style view and should stay readable when x64 field-name
//   vectors allow 64/128-byte identifiers.
constexpr int LIST_FIELD_NAME_DISPLAY_CAP = 24;

// WIDTH IS COMPUTED IN EXACTLY ONE PLACE, and it now needs the area because
// nullability is a property of the table rather than of the FieldDef. The header
// and every row call THIS -- if only one of them widened, the columns after a
// nullable field would shift and the table would be unreadable.
//
// The VALUE width (binary types that display wider than they store, AIF-197)
// is no longer worked out here: it comes from cli::fielddisp, the one answer
// every surface now shares (self-describing objects D1, 2026-12-14). What stays
// here is LIST's own presentation policy -- a column is at least as wide as its
// (capped) header.
static int field_column_width(const xbase::DbArea& a, int field1) {
    const auto& f = a.fields().at(static_cast<std::size_t>(field1 - 1));
    const int data_width = cli::fielddisp::display_data_width(f);
    const int name_width = std::min(
        static_cast<int>(f.name.size()),
        LIST_FIELD_NAME_DISPLAY_CAP
    );
    const int w = std::max(data_width, name_width);

    // `.NULL.` is six characters. A 4-wide numeric column would truncate it to
    // `.NUL`, which reads as data and is worse than the blank it replaced.
    // Non-nullable fields are untouched, so this widens ONLY tables that carry a
    // `_NullFlags` column.
    return cli::nulldisp::widen_for_null(a, field1, w);
}

static bool needs_header_truncation(const xbase::DbArea& a, int field1) {
    const auto& f = a.fields().at(static_cast<std::size_t>(field1 - 1));
    return static_cast<int>(f.name.size()) > field_column_width(a, field1);
}

static std::string fit_display(std::string s, int width) {
    if (width <= 0) return std::string{};
    if (static_cast<int>(s.size()) <= width) return s;

    if (width <= 3) {
        s.resize(static_cast<std::size_t>(width));
        return s;
    }

    s.resize(static_cast<std::size_t>(width - 3));
    s += "...";
    return s;
}

// The field numbers a row or header prints: the projection when one is given,
// otherwise every field in table order.
static std::vector<int> columns_to_print(const xbase::DbArea& a,
                                         const std::vector<int>* cols) {
    if (cols && !cols->empty()) return *cols;
    std::vector<int> all;
    const int n = static_cast<int>(a.fields().size());
    all.reserve(static_cast<std::size_t>(n));
    for (int i = 1; i <= n; ++i) all.push_back(i);
    return all;
}

} // namespace

int recno_width(const xbase::DbArea& a) {
    std::uint64_t n = std::max<std::uint64_t>(1, a.recCount64());
    int w = 0;
    while (n) {
        n /= 10;
        ++w;
    }
    return std::max(3, w);
}

void print_header(const xbase::DbArea& a, int recw, const std::vector<int>* cols) {
    const auto& Fs = a.fields();

    bool truncated = false;
    std::cout << "  " << std::setw(recw) << "" << " ";

    for (const int i : columns_to_print(a, cols)) {
        const auto& f = Fs[static_cast<std::size_t>(i - 1)];
        const int w = field_column_width(a, i);
        const std::string label = fit_display(f.name, w);
        if (needs_header_truncation(a, i)) truncated = true;

        std::cout << std::left << std::setw(w) << label << " ";
    }

    std::cout << std::right << "\n";

    if (truncated) {
        std::cout
            << "; LIST display note: one or more field-name headers were "
            << "truncated for readability; use STRUCT for full names.\n";
    }
}

void print_row(const xbase::DbArea& a, int recw, const std::vector<int>* cols) {
    std::cout << ' ' << (a.isDeleted() ? '*' : ' ')
              << ' ' << std::setw(recw) << a.recno64() << " ";

    for (const int i : columns_to_print(a, cols)) {
        std::string s = a.get(i);
        (void)cli_memo::legacy_memo_list_marker(a, i, s, s);
        // A NULL prints as VFP prints it. Applied AFTER get() and BEFORE the
        // width clamp, so the marker is never the thing that gets truncated --
        // the column was widened for it above.
        if (!cli::nulldisp::apply(a, i, s))
            s = xbase::codepage::field_text(a, i, std::move(s));   // DQ-0243
        std::cout << cli::cells::fit(std::move(s), field_column_width(a, i)) << " ";
    }

    std::cout << std::right << "\n";
}

void print_row(const xbase::DbArea& schema_area,
               const dottalk::table::Row& row,
               int recw,
               bool physical_deleted,
               const dottalk::table::Overlay* overlay,
               const std::vector<int>* cols) {

    // THE NULL MARKER IS ONLY SAFE HERE IF THIS AREA IS PARKED ON THE ROW BEING
    // PRINTED, because fieldIsNullFromBuffer() reads the record in `_recbuf` and
    // has no idea which recno the caller meant. Callers do position it (LIST
    // reads isDeleted() off the same area), but a future caller might not, and a
    // null painted from the wrong row is the kind of wrong answer that looks
    // like data. When they disagree, print no markers at all.
    const bool null_flags_trustworthy =
        (row.recno >= 0 && schema_area.recno64() == static_cast<std::uint64_t>(row.recno));

    const bool buffered_delete =
        (row.flags & dottalk::table::CHANGE_DELETE) != 0;

    std::cout << ' ' << ((physical_deleted || buffered_delete) ? '*' : ' ')
              << ' ' << std::setw(recw) << row.recno << " ";

    for (const int field1 : columns_to_print(schema_area, cols)) {
        const int i = field1 - 1;
        std::string s;
        if (i < static_cast<int>(row.values.size())) {
            s = row.values[static_cast<size_t>(i)];
        }
        (void)cli_memo::legacy_memo_list_marker(schema_area, i + 1, s, s);

        if (null_flags_trustworthy) {
            // A PENDING BUFFERED WRITE OUTRANKS THE PHYSICAL BIT: this path
            // shows what a COMMIT would produce. A buffered value over a
            // physical NULL shows the value; since AIF-169 P3b a buffered NULL
            // shows .NULL. over a physical value -- the rule runs both ways.
            const bool overlaid =
                overlay && overlay->new_values.count(i + 1) != 0;
            if (overlaid && overlay->null_fields.count(i + 1) != 0) {
                s = cli::nulldisp::kMarker;
            } else {
                (void)cli::nulldisp::apply(schema_area, i + 1, s, overlaid);
            }
        }

        s = xbase::codepage::field_text(schema_area, i + 1, std::move(s));   // DQ-0243
        std::cout << cli::cells::fit(std::move(s), field_column_width(schema_area, i + 1)) << " ";
    }

    std::cout << std::right << "\n";
}

void print_footer(bool all, int limit, int printed) {
    if (!all) {
        std::cout << printed << " record(s) listed (limit " << limit
                  << "). Use SMARTLIST ALL to show more.\n";
    } else {
        std::cout << printed << " record(s) listed.\n";
    }
}

} // namespace cli::smartlist
