# House CDX container: file header, table bind, tag directory entry

GENERATED from `src/formats/spec/cdx.json` (spec version 1) by
`tools/formats/gen_format_codecs.py`. Do not edit; edit the spec and
regenerate. The C++ codec is generated from the same spec.

Byte order: **little-endian**, on every host. AIF-186 M-b: every on-disk integer is little-endian, on every host.

- The house .cdx container (magic CDX1, read as the bytes 'C' 'D' 'X' '1') is written by src/cdx/cdx_file.cpp. Layout: CDXHeader at offset 0, TableBind at offset 56, then RUN8 tag blocks appended by the native rebuild, then the tag directory (tag_count TagDirEntry records) at tagdir_offset. A fresh container puts the directory at 200, right after the bind block.
- RUN8 blocks are written by src/xindex/cdx_native_backend.cpp with explicit little-endian byte pushes and are not part of this spec.
- The x64 default flow (BUILDLMDB) keeps its keys in the LMDB environment beside the container and reads this directory for tag names only; root_page_off, stats_rec and updated_ts are set only by the native rebuild.
- TagDirEntry carries a 4-byte zero pad at offset 44, where natural alignment of the following u64 left a hole. It was always zero on disk (the writer memsets the entry); the spec names it so the layout has no gaps.

## CDXHeader (56 bytes)

File header at offset 0.

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 4 | u32 LE | `magic` | 0x31584443, the bytes "CDX1". |
| 4 | 4 | u32 LE | `version` | 1. |
| 8 | 4 | u32 LE | `page_size` | 4096. |
| 12 | 4 | u32 LE | `flags` | Bit 0x0001: dirty. |
| 16 | 8 | u64 LE | `tagdir_offset` | Offset of the tag directory; 0 if none. |
| 24 | 4 | u32 LE | `tag_count` | Entries in the tag directory. |
| 28 | 4 | u32 LE | `reserved0` |  |
| 32 | 8 | u64 LE | `reserved1` |  |
| 40 | 8 | u64 LE | `reserved2` |  |
| 48 | 8 | u64 LE | `reserved3` |  |

## TableBind (144 bytes)

Identity of the table the container was built for, at offset 56.

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 16 | u8[16] | `table_uuid` |  |
| 16 | 8 | u64 LE | `schema_hash64` |  |
| 24 | 4 | u32 LE | `record_len` |  |
| 28 | 4 | u32 LE | `field_count` |  |
| 32 | 40 | char[40] | `table_basename` |  |
| 72 | 8 | u64 LE | `build_dbftime` |  |
| 80 | 64 | u8[64] | `_pad` |  |

## TagDirEntry (96 bytes)

One per tag, tag_count of them at tagdir_offset.

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 32 | char[32] | `name` | Upper-case tag name, NUL-padded. |
| 32 | 4 | u32 LE | `tag_id` |  |
| 36 | 4 | u32 LE | `flags` |  |
| 40 | 4 | u32 LE | `collation_id` |  |
| 44 | 4 | u8[4] | `pad0` | Zero; the alignment hole before expr_hash64. |
| 48 | 8 | u64 LE | `expr_hash64` |  |
| 56 | 8 | u64 LE | `for_hash64` |  |
| 64 | 8 | u64 LE | `root_page_off` | RUN8 block offset (native rebuild only). |
| 72 | 4 | u32 LE | `key_type` |  |
| 76 | 4 | u32 LE | `key_len` |  |
| 80 | 8 | u64 LE | `stats_rec` |  |
| 88 | 8 | u64 LE | `updated_ts` |  |
