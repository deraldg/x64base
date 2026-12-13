# DTX memo store: file header and object header

GENERATED from `src/formats/spec/dtx.json` (spec version 1) by
`tools/formats/gen_format_codecs.py`. Do not edit; edit the spec and
regenerate. The C++ codec is generated from the same spec.

Byte order: **little-endian**, on every host. AIF-186 M-b: every on-disk integer is little-endian, on every host.

- A DTX file is the memo store of an x64 table. It opens with a 4096-byte DtxHeader (magic DTX1). Objects follow from first_object_offset, each a 56-byte DtxObjectHeader (tag OBJ1) followed by payload_bytes of payload, aligned to object_align.
- A memo field in an x64 record is an 8-byte little-endian object id (the M(8) slot); it names a DtxObjectHeader by object_id. The slot is read and written by xbase::le, not by this codec.
- The tools tools/memo/dtxread.py and tools/odbc_inspect/dtx_objects.py read the same bytes with explicit little-endian unpacking.

## DtxHeader (4096 bytes)

File header at offset 0.

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 4 | char[4] | `magic` | "DTX1". |
| 4 | 2 | u16 LE | `version_major` | 1. |
| 6 | 2 | u16 LE | `version_minor` | 0. |
| 8 | 4 | u32 LE | `header_bytes` | 4096. |
| 12 | 4 | u32 LE | `object_align` | 16. |
| 16 | 4 | u32 LE | `file_flags` | FileFlags bitmask. |
| 20 | 8 | u64 LE | `next_object_id` | Next id to allocate; the first is 1. |
| 28 | 8 | u64 LE | `object_count_live` | Advisory. |
| 36 | 8 | u64 LE | `object_count_dead` | Advisory. |
| 44 | 8 | u64 LE | `first_object_offset` | Normally 4096. |
| 52 | 8 | u64 LE | `append_offset` | Next append position. |
| 60 | 8 | u64 LE | `reserved_root1` | Reserved (index/map root). |
| 68 | 8 | u64 LE | `reserved_root2` | Reserved (free-list root). |
| 76 | 8 | u64 LE | `reserved_root3` | Reserved (metadata root). |
| 84 | 4 | u32 LE | `header_crc32` | Optional; 0 if unused in v1. |
| 88 | 4 | u32 LE | `reserved32` |  |
| 92 | 4004 | u8[4004] | `reserved` | Pad to 4096 bytes. |

## DtxObjectHeader (56 bytes)

Precedes every object's payload.

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 4 | char[4] | `tag` | "OBJ1". |
| 4 | 2 | u16 LE | `state` | ObjectState. |
| 6 | 2 | u16 LE | `kind` | PayloadKind. |
| 8 | 8 | u64 LE | `object_id` | Stable object id. |
| 16 | 8 | u64 LE | `payload_bytes` | Payload length in bytes. |
| 24 | 8 | u64 LE | `logical_bytes` | Optional logical text length. |
| 32 | 4 | u32 LE | `payload_crc32` | Optional; 0 if unused. |
| 36 | 4 | u32 LE | `reserved32` |  |
| 40 | 8 | u64 LE | `previous_version_of` | 0 if none. |
| 48 | 8 | u64 LE | `reserved64` |  |
