// @dottalk.file v1
// subsystem: xbase
// layer: header
// owns: which code page a table's text is in, and stored bytes -> UTF-8 for showing or exporting
// project: project.x64base.runtime
// lane: AIF-206 (DQ-0243)
// owner: member.derald
// status: experimental
//
// Owner card 2026-12-22 PT, "Read each DBF file in its own code page?" -> "Yes,
// with an override". A DBF header names its code page in byte 29 (the language
// driver id); until now text was shown and exported as the raw stored bytes.
//
// THE RULE, in this order, for one stored value:
//   1. The table's override, when there is one, always decides.
//   2. Else a value that is already well-formed UTF-8 is left alone. Our own x64
//      tables are stamped 0x03 (Windows-1252) and hold UTF-8 (Chinook,
//      Northwind), so the header byte alone would damage them.
//   3. Else the header byte decides. A blank or unknown byte means Windows-1252
//      (ruling MW1: narrow text is the Windows code page).
//
// THE OVERRIDE is <table>.cpg beside the DBF: a one-line text file naming the
// code page, the convention of ESRI and GDAL, which also puts it above the
// header byte. The DBF itself is never written.
//
// READING ONLY. Comparisons, index keys and writes keep using stored bytes
// (docs/database/VALUE_LOCALE_COLLATION_CONTRACT_V1.md: display must not change
// a stored value or a key).
//
// Single-byte pages only (ruling W-e). A header byte that names a double-byte
// page (932, 936, 949, 950) is recognised, and its text is passed through
// unchanged rather than shown as wrong letters.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

#include "xbase.hpp"

namespace xbase::codepage {

inline constexpr int kUtf8 = 65001;
inline constexpr int kWindows1252 = 1252;

// True for UTF-8 and the single-byte pages this build can decode.
bool supported(int page) noexcept;

// The page a header byte names; 0 when it names none that is known.
int page_from_header_byte(std::uint8_t language_driver) noexcept;

// "850", "CP850", "windows-1252", "ANSI 1252", "OEM 850", "ISO-8859-1", "UTF-8"
// -> the page number; 0 when the text names no code page.
int parse_name(std::string_view text);

// "Windows-1252", "DOS 850", "UTF-8".
std::string label(int page);

// The Unicode value of one stored byte; 0 when the page leaves it undefined.
std::uint16_t unit(int page, unsigned char b) noexcept;

// Strict: no overlong form, surrogate, or value above U+10FFFF.
bool is_utf8(std::string_view s) noexcept;

// Every byte through `page`; an undefined byte becomes U+FFFD. Text in a page
// that is not supported comes back unchanged.
std::string decode(int page, std::string_view bytes);

// The other way, for a value a client hands over as Unicode text and a column
// stores: valid UTF-8 -> bytes of `page`. False, and `out` is not to be used,
// when the text is not UTF-8, the page is not supported, or a character has no
// byte in it (refuse the value; never store '?'). The control codes U+0080 to
// U+009F are accepted for the bytes a page leaves undefined.
bool encode(int page, std::string_view utf8, std::string& out);

enum class Source { Override, Header, Default };

struct TablePage {
    int          page{kWindows1252};     // what text is read as
    Source       source{Source::Default};
    std::uint8_t header_byte{0};
    int          header_page{0};         // 0: the byte names no known page
    bool         override_present{false};
    std::string  override_text;          // the .cpg file's first line
};

// Reads the header byte and the .cpg file (real or RAM disk). The answer is
// kept for a moment, so asking once per value is cheap.
TablePage table_page(const std::string& dbf_path);

// The rule above, for one value of a table.
std::string to_utf8(const TablePage& tp, std::string value);

// The rule for one field's value, already read: only text is converted. C and V
// fields and FoxPro text memos are text; a field flagged binary is not, and an
// x64 memo is always UTF-8 already.
std::string field_text(const DbArea& area, int field1, std::string value);

// The override file's path (its on-disk spelling when it exists).
std::filesystem::path override_path(const std::string& dbf_path);

// Write or remove the override. False with a reason when the file could not be
// written or removed. Removing an override that is not there succeeds.
bool set_override(const std::string& dbf_path, int page, std::string& err);
bool clear_override(const std::string& dbf_path, std::string& err);

// A NEW table written from `src` keeps the source's bytes, so it must also say
// what they are: the header byte and the override travel (COPY TO, COPY TO AS,
// SORT TO). An override left beside `dst` by an earlier table is removed. Call
// it on the new file before it is opened.
bool carry(const std::string& src_dbf, const std::string& dst_dbf, std::string& err);

} // namespace xbase::codepage
