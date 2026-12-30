// @dottalk.file v1
// subsystem: gui
// layer: header
// owns: lists that look like report paper: stripes to the edges, and the row selector drawn as holes
// project: project.x64base.gui
// lane: AIF-120, AIF-215
// owner: member.derald
// status: experimental

// gui/uidef/uidef_paper.hpp -- owner 2026-12-29 PT: "to look like report paper
// all of the rest of the empty rows would still alternate color"; holes on the
// edges, "yes optional left right both or none"; and "the holes can be where we
// click the rows" and "the row selector is an uid object". A list draws its own rows only, so what is below the last
// row, and right of the last column, is drawn here in the same stripes.
#pragma once

#include <string>

class wxListCtrl;

namespace uidef::paper {

// Stripes in the empty part of this list. More than once is fine.
void watch(wxListCtrl* list);

// The row selector: a strip beside a list with one hole for each row; a click on
// a hole selects its row. A grid's property says where it is, RowSelector = left,
// right, both or none (the contract is AIF120_DESIGN_TABLE_CONTRACT_V1.md, 4c).
void row_selector(wxListCtrl* list, const std::string& where);

// chosen: what the person picked for every list, or empty. usual: for a list
// whose screen says nothing.
void use(const std::string& chosen, const std::string& usual);

// Shows or hides this list's strips. A list that is in no sizer stays without.
void apply(wxListCtrl* list);

} // namespace uidef::paper
