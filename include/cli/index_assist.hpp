// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: the shared index probe (one copy of the tag gate, key walks and C-key rule)
// project: project.x64base.runtime
// lane: rushmore_style_selection
// owner: member.derald
// status: experimental
#pragma once
// Index-assisted selection, step S1 (2026-12-20 PT, rulings R-a..R-k approved).
//
// Index-assisted selection follows the Rushmore technique created by Fox
// Software for FoxPro 2.0 and later owned by Microsoft (Visual FoxPro): match a
// FOR/WHERE condition to an index, build the set of record numbers it allows,
// read only those records, and re-check the whole condition on each one.
//
// This header is the ONE copy of the low-level probe that SQLSEL's WHERE seek
// and its join key read used to carry inline: which index may be asked, how a
// key or a key range is walked into record numbers, the C-tag leading-blank
// rule, and how the area is put back on the tag it held. Callers keep their
// own term analysis (which comparison becomes which key) and their own cost
// rules; S1 moves code, it does not change an answer. The xBase FOR commands
// (scan_selector) and the RelTalk hop seek move onto it in later steps; the
// RelTalk CDX/CNX hop did in DQ-0209 (its 2INX reader stays in set_relations:
// a 2INX is a file the hop reads itself, not an IndexManager tag).
//
// Every function here may throw what the index manager throws, exactly as the
// inline code did; callers keep their try/catch around a probe.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace xbase { class DbArea; }
namespace xindex { class IndexManager; }

namespace cli::index_assist {

// Plain decimal text (never exponent form: "100", not "1e+02") that reads
// back as exactly v: the text a numeric tag key is built from. The key
// builder parses it like a stored field value, so an exponent form would risk
// a mis-keyed seek. Empty when v is not finite or |v| >= 1e15 (no seek).
// Moved from SQLSEL (step 4a, 2026-12-21) so the FOR commands use the same.
std::string number_key_text(double v);

#if DOTTALK_HAS_XINDEX

// The index a probe may ask: attached, CDX, and maintained on every write
// (IndexManager::maintainsIncrementally, today the LMDB-backed CDX). nullptr
// otherwise, or when the manager cannot be read. `tags`, when given, receives
// listTags(). Never throws. The SET INDEXTXN rule stays with the caller,
// because only a CLI session has it (the ODBC driver always maintains tags).
xindex::IndexManager* self_maintaining_cdx(xbase::DbArea& area,
                                           std::vector<std::string>* tags = nullptr) noexcept;

// True when the manager's container promises that deleted rows are keyed:
// its <container>.meta carries DELETED_ROWS_KEYED=1 (DQ-0213 step 4c). An env
// without it may come from before ruling D1 (2026-12-17) and lack the keys of
// deleted rows. Never throws.
bool holds_deleted_rows(const xindex::IndexManager& im) noexcept;

// Make `tag` the manager's active tag and confirm it indexes 1-based field
// `field1`. False when either fails (the caller does not use the tag).
bool use_tag_for_field(xindex::IndexManager& im, const std::string& tag, int field1);

// Every record number filed under the one key built from `key_text` on the
// ACTIVE tag (seek, then walk the equal keys), appended to `out`. False when
// the key cannot be built or the seek gives no cursor.
bool append_equal_key(xindex::IndexManager& im, const std::string& key_text,
                      std::vector<std::uint64_t>& out);

// Every record number with a key in [lo, hi] on the ACTIVE tag (inclusive; a
// missing bound is open), appended to `out`, stopping once `out` holds more
// than `limit` numbers.
enum class RangeWalk { Ok, Unusable, TooMany };
RangeWalk append_key_range(xindex::IndexManager& im,
                           const std::string* lo, const std::string* hi,
                           std::size_t limit, std::vector<std::uint64_t>& out);

// Every record number whose CHARACTER key equals `needle` once trailing
// whitespace is trimmed, appended to `out` (DQ-0209, moved from the RelTalk
// hop seek). A trimmed comparison (the hop's values_match) also treats a child
// value "ABC<tab>" as "ABC", and its key "ABC<tab>  " sorts just below
// "ABC   ", so the walk starts at the needle's PREFIX and takes every key that
// is the prefix followed only by whitespace. Keys under one prefix sort by the
// next byte and every whitespace byte is <= 0x20, so the first key whose next
// byte is above 0x20 ends the walk; keys in between ("ABC DEF" for "ABC") are
// stepped over, and past `step_cap` of them the walk gives up (TooMany).
// `field_len` is the field's length; the key may carry one NULL class byte in
// front of it. The needle is upper-cased by the key builder, as a C tag is.
// Unusable: the key cannot be built or is shorter than the field. Record
// numbers are appended as the tag holds them (the caller checks the range).
RangeWalk append_char_key_trimmed(xindex::IndexManager& im, const std::string& needle,
                                  std::size_t field_len, std::size_t step_cap,
                                  std::vector<std::uint64_t>& out);

// Sort and drop duplicates (a candidate set is ascending and unique).
void sort_unique(std::vector<std::uint64_t>& v);

// True when the ACTIVE C tag (field length len) holds a value key starting
// with whitespace or a control character, other than the blank key: such a
// stored value ('  ABC' = 'ABC' after trimming) sits under another key, so a
// seek of the trimmed text would miss it. An unreadable tag counts as holding
// one.
bool c_tag_holds_leading_space(xindex::IndexManager* im, std::size_t len);

// Put the manager back on the tag it held before a probe switched tags. In the
// CLI, under natural order (SET ORDER TO 0, USE NOINDEX) the manager holds the
// container open for upkeep with NO tag, and setTag cannot select "no tag", so
// the same container is reopened tagless, as SET ORDER does. A build without
// the shell (SQLSEL_CORE_ONLY, the ODBC driver) only re-selects a non-empty
// saved tag. Never throws.
void restore_tag(xbase::DbArea& area, xindex::IndexManager& im, const std::string& saved_tag) noexcept;

#endif // DOTTALK_HAS_XINDEX

} // namespace cli::index_assist
