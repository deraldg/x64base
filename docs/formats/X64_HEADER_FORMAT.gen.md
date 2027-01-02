# x64 table header extension, metadata locator and field metadata

GENERATED from `src/formats/spec/x64_header.json` (spec version 1) by
`tools/formats/gen_format_codecs.py`. Do not edit; edit the spec and
regenerate. The C++ codec is generated from the same spec.

Byte order: **little-endian**, on every host. AIF-186 M-b: every on-disk integer is little-endian, on every host.

- An x64 table (version byte 0x64) opens with the 32-byte base header (spec dbf_header), followed at offset 32 by the 64-byte LargeHeaderExtension, then the 32-byte field descriptors (VfpField) ended by 0x0D.
- The 64-bit values in the extension are authoritative; the u16 header_size and record_size in the base header are mirrors.
- The metadata block holds the long field names and the authoritative field lengths. When table_flags says it is present, it sits between the 0x0D descriptor terminator and data_start_64. It opens with an X64MetaHeader (magic X64M), followed by its field entries and a string pool; offsets inside the block are relative as each field says.
- X64MetaLocator is declared and specified, but no table writes it today (measured 2026-12-09: no reader or writer in the tree). It is specified so that a future writer cannot invent a different layout.
- Version 1 of the block carries X64FieldNameEntry (12 bytes) per field; later versions carry X64FieldMetaEntry (16 bytes), which adds the field length.

## LargeHeaderExtension (64 bytes)

Follows the base header at file offset 32.

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 8 | u64 LE | `record_count` | Total records (64-bit). |
| 8 | 8 | u64 LE | `data_start_64` | Offset of the first record. |
| 16 | 8 | u64 LE | `record_size_64` | Bytes per record, including the deletion flag. |
| 24 | 8 | u64 LE | `autoq_next` | Sequence slot; reserved, not wired. |
| 32 | 4 | u32 LE | `table_flags` | x64 table capability flags (DBF64_FLAG_*). |
| 36 | 4 | u32 LE | `null_bitmap_bytes` | Width of the trailing NULL bitmap in each record (AIF-169 P1). |
| 40 | 8 | u64 LE | `write_generation` | Columnar C1a (CS-d): +1 once per session that writes row bytes and once per whole-file rewrite; 0 on older tables. |
| 48 | 8 | u64 LE | `protect_change` | With DBF64_FLAG_PROTECTED: the permission that changing the table takes. Otherwise 0. |
| 56 | 8 | u64 LE | `protect_read` | With DBF64_FLAG_PROTECTED: the permission that reading the table takes, 0 for none. Otherwise 0. |

## X64MetaLocator (16 bytes)

Reserved locator for the metadata block; not written today.

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 8 | u64 LE | `meta_offset` | Absolute file offset of the metadata block. |
| 8 | 4 | u32 LE | `meta_length` | Block length in bytes. |
| 12 | 2 | u16 LE | `meta_version` | Block sub-format version. |
| 14 | 2 | u16 LE | `meta_flags` | Reserved. |

## X64MetaHeader (44 bytes)

Opens the metadata block.

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 4 | char[4] | `magic` | "X64M". |
| 4 | 2 | u16 LE | `version` | Metadata version. |
| 6 | 2 | u16 LE | `flags` | Policy / reserved. |
| 8 | 4 | u32 LE | `total_length` | Total block length in bytes. |
| 12 | 4 | u32 LE | `table_name_offset` | Relative to string_pool_offset. |
| 16 | 2 | u16 LE | `table_name_length` | Bytes. |
| 18 | 2 | u16 LE | `reserved0` |  |
| 20 | 4 | u32 LE | `field_entry_offset` | Relative to the block start. |
| 24 | 4 | u32 LE | `field_count` | Number of field entries. |
| 28 | 4 | u32 LE | `string_pool_offset` | Relative to the block start. |
| 32 | 4 | u32 LE | `string_pool_length` | Bytes. |
| 36 | 4 | u32 LE | `checksum` | Optional; zero if unused. |
| 40 | 4 | u32 LE | `reserved1` |  |

## X64FieldNameEntry (12 bytes)

One field's long name (block version 1).

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 4 | u32 LE | `field_index` | 1-based field index. |
| 4 | 4 | u32 LE | `name_offset` | Relative to string_pool_offset. |
| 8 | 2 | u16 LE | `name_length` | Bytes. |
| 10 | 2 | u16 LE | `flags` | Reserved / policy. |

## X64FieldMetaEntry (16 bytes)

One field's long name and true length (later block versions).

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 4 | u32 LE | `field_index` | 1-based field index. |
| 4 | 4 | u32 LE | `name_offset` | Relative to string_pool_offset. |
| 8 | 2 | u16 LE | `name_length` | Bytes. |
| 10 | 2 | u16 LE | `flags` | Reserved / policy. |
| 12 | 4 | u32 LE | `field_length` | Authoritative runtime field length in bytes. |
