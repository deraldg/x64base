# House CNX container: file header and tag directory entry

GENERATED from `src/formats/spec/cnx.json` (spec version 1) by
`tools/formats/gen_format_codecs.py`. Do not edit; edit the spec and
regenerate. The C++ codec is generated from the same spec.

Byte order: **little-endian**, on every host. AIF-186 M-b: every on-disk integer is little-endian, on every host.

- The house .cnx container (magic CNX1, the bytes 'C' 'N' 'X' '1') is written by src/cnx/cnx_file.cpp. Layout: CNXHeader at offset 0, zero fill to page_size, the tag directory (tag_count TagDirEntry records) at tagdir_offset (4096 in a fresh file), then RUN1 tag blocks appended after it. When the directory grows past a block it moves to the end of the file; only tagdir_offset changes.
- RUN1 blocks are written (src/xindex/cnx_backend.cpp) and read (src/cnx/cnx_document.cpp, src/cli/cmd_cnx.cpp) with explicit little-endian byte handling and are not part of this spec.
- CNX has a TableBind type, but read_table_bind and write_table_bind are stubs: no bind block is on disk, so it is not specified here.
- TagDirEntry carries a 4-byte pad at offset 44, the natural-alignment hole before expr_hash64. Before AIF-186 it held whatever the stack did (the entry was not memset); the codec writes zero, and readers never looked at it.

## CNXHeader (56 bytes)

File header at offset 0.

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 4 | u32 LE | `magic` | 0x31584E43, the bytes "CNX1". |
| 4 | 4 | u32 LE | `version` | 1. |
| 8 | 4 | u32 LE | `page_size` | 4096. |
| 12 | 4 | u32 LE | `flags` | Bit 0x0001: dirty. |
| 16 | 8 | u64 LE | `tagdir_offset` | Offset of the tag directory. |
| 24 | 4 | u32 LE | `tag_count` | Entries in the tag directory. |
| 28 | 4 | u32 LE | `reserved0` |  |
| 32 | 8 | u64 LE | `reserved1` |  |
| 40 | 8 | u64 LE | `reserved2` |  |
| 48 | 8 | u64 LE | `reserved3` |  |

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
| 64 | 8 | u64 LE | `root_page_off` | RUN1 block offset. |
| 72 | 4 | u32 LE | `key_type` |  |
| 76 | 4 | u32 LE | `key_len` |  |
| 80 | 8 | u64 LE | `stats_rec` | Records in the RUN1 block. |
| 88 | 8 | u64 LE | `updated_ts` | Unix seconds of the last build. |
