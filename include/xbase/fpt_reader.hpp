// @dottalk.file v1
// subsystem: xbase
// layer: header
// owns:
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: experimental

// fpt_reader.hpp -- READ-ONLY reader for FoxPro / Visual FoxPro .fpt memo files.
//
// NEW CAPABILITY, 2026-12-04. x64base never read .fpt in any version (owner).
// Scoping: docs/maintenance/GENERAL_FIELD_FPT_READS_SCOPING_V1.md. This is a
// port of tools/vfp/read_vfp_binary.py `read_memo`, which is the oracle.
//
// Format (big-endian header, as VFP writes it):
//   bytes 0-3  next free block      bytes 6-7  block size
//   block at (block number * block size): >II (block type, length) + payload
//   block type 0 = picture (P), 1 = text (M), 2 = object (G)
//   A Blob field (W) is also written as type 1. Measured 2026-12-22 on tables
//   Visual FoxPro wrote: 17 of 17 blobs in two Northwind tables (DQ-0242).
//
// THE POINTER ENCODING IS DECIDED BY FIELD WIDTH, NEVER BY SNIFFING: width 4 is
// a binary little-endian block number (FoxPro/VFP), width 10 is ASCII digits.
// Sniffing "are these digits?" misreads pointer 0x34333231 as block 1234.
//
// Never writes. Opens the sidecar per call; nothing is cached or locked.

#pragma once

#include <cstdint>
#include <string>

namespace xbase::fpt {

enum class ReadStatus { Ok, Null, Error };

struct MemoRead {
    ReadStatus    status{ReadStatus::Error};
    std::uint32_t block_type{0};   // valid when Ok
    std::string   bytes;           // payload, byte-exact, when Ok
    std::string   error;           // reason, when Error
};

// Block type a field type expects: M -> 1, W -> 1, G -> 2, P -> 0. -1 for any other type.
int expected_block_type(char field_type) noexcept;

// `raw_field` is the field's value as DbArea::get() returns it: the text codec
// strips TRAILING SPACES only, so for width 4 the missing bytes were 0x20 and
// are restored here. A width-4 value that was all spaces, or all zeros, is NULL.
MemoRead read_memo(const std::string& memo_path,
                   char field_type,
                   std::uint32_t field_width,
                   const std::string& raw_field);

// The table's language-driver byte (DBF header offset 29). 0 when unreadable.
std::uint8_t table_language_driver(const std::string& dbf_path);

// Stored memo text -> UTF-8, by language driver (AIF-120 R33). Implemented:
// 0x03 (Windows ANSI, cp1252). Any other driver passes pure ASCII and REFUSES
// non-ASCII bytes rather than guess; so does an undefined cp1252 byte.
bool text_to_utf8(const std::string& bytes, std::uint8_t language_driver,
                  std::string& out, std::string& err);

} // namespace xbase::fpt
