// @dottalk.file v1
// subsystem: xbase
// layer: header
// owns:
// project: project.x64base.runtime
// lane: AIF-169
// owner: member.derald
// status: supported
#pragma once

// NULL THROUGH A REWRITE (AIF-169 P2, owner 2026-11-29).
//
// Every path that builds a NEW table from an old one -- COPY TO ... AS, the
// FIELDMGR rewrite, SORT TO -- copied each cell as set(get()). get() of a NULL
// cell is "", so a NULL arrived as a blank and nothing said so. These two
// helpers are what such a path needs:
//
//   count_nulls()   scan the source BEFORE the target is written, so a target
//                   that cannot hold NULL can refuse while nothing has changed
//                   (owner card 2026-11-29: refuse, naming field and count --
//                   the same rule SQLSEL DML follows).
//   source_cell_is_null()  is this cell NULL in the record just read? The
//                   caller then stages NULL in the target (setFieldNull) or
//                   copies the value as before.
//
// The value write stays in each CALLER on purpose: those set() calls are
// tracked by tools/staging/check_field_write_callers.py, and moving them into
// a helper would hide them from that gate rather than route them.

#include "xbase.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace xbase::null_carry {

struct NullCount {
    int           field1 {0};   // 1-based field in the SOURCE
    std::string   name;
    std::uint64_t cells  {0};   // NULL cells in that field, deleted rows included
};

// NULL cells per nullable field of `src`, over every physical record (a
// deleted row travels with COPY, so its NULL would too). Only fields with at
// least one NULL are returned; an empty result means nothing would be lost.
// `fields1` restricts the scan (1-based); empty means every field. Moves the
// cursor; callers that care restore it.
inline std::vector<NullCount> count_nulls(DbArea& src,
                                          const std::vector<int>& fields1 = {}) {
    std::vector<int> want = fields1;
    if (want.empty()) {
        for (int i = 1; i <= src.fieldCount(); ++i) want.push_back(i);
    }
    std::vector<NullCount> counts;
    std::vector<int> nullable;
    for (int f : want) {
        if (src.fieldIsNullable(f)) {
            nullable.push_back(f);
            NullCount c;
            c.field1 = f;
            c.name = src.fields()[static_cast<std::size_t>(f - 1)].name;
            counts.push_back(c);
        }
    }
    if (nullable.empty()) return {};
    const std::int32_t total = src.recCount();
    for (std::int32_t rn = 1; rn <= total; ++rn) {
        if (!src.gotoRec(rn) || !src.readCurrent()) continue;
        for (std::size_t k = 0; k < nullable.size(); ++k) {
            if (src.fieldIsNullFromBuffer(nullable[k])) ++counts[k].cells;
        }
    }
    std::vector<NullCount> out;
    for (auto& c : counts) {
        if (c.cells > 0) out.push_back(std::move(c));
    }
    return out;
}

// "NAME (3 NULL cells), QTY (1 NULL cell)" -- the field and count the owner
// card asks a refusal to name.
inline std::string describe(const std::vector<NullCount>& counts) {
    std::string s;
    for (const auto& c : counts) {
        if (!s.empty()) s += ", ";
        s += c.name + " (" + std::to_string(c.cells) +
             (c.cells == 1 ? " NULL cell)" : " NULL cells)");
    }
    return s;
}

// Is source field `sf1` NULL in the record just read? Fails closed (false)
// for a field that cannot be NULL.
inline bool source_cell_is_null(const DbArea& src, int sf1) {
    return src.fieldIsNullable(sf1) && src.fieldIsNullFromBuffer(sf1);
}

} // namespace xbase::null_carry
