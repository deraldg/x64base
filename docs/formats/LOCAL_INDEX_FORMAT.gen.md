# Local index stub (SCX and SIX): file header and tag descriptor

GENERATED from `src/formats/spec/local_index.json` (spec version 1) by
`tools/formats/gen_format_codecs.py`. Do not edit; edit the spec and
regenerate. The C++ codec is generated from the same spec.

Byte order: **little-endian**, on every host. AIF-186 M-b: every on-disk integer is little-endian, on every host.

- Written and read by src/xindex/local_index_stub.cpp (commands SCX in src/cli/cmd_scx.cpp and SIX in src/edu/edu_six.cpp). family is the three bytes IDX and a NUL.
- SIX: LocalIndexHeader, one TagDesc, then entry_count entries. SCX: LocalIndexHeader, then tag_count TagDesc records at tag_dir_offset (56), each new tag appended at the end of the file.
- An entry is not a fixed record and is not in this spec: a u32 LE key length, that many key bytes, then a u32 LE record number.

## LocalIndexHeader (56 bytes)

File header at offset 0.

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 4 | char[4] | `family` | "IDX" and a NUL. |
| 4 | 4 | u32 LE | `format` | LocalIndexFormat: 1 SIX, 2 SCX. |
| 8 | 4 | u32 LE | `version` | kFileVersion. |
| 12 | 4 | u32 LE | `fp.codec_version` | Fingerprint: key encoding version. |
| 16 | 4 | u32 LE | `fp.cpr` | Fingerprint: bytes per record. |
| 20 | 4 | u32 LE | `fp.field_count` | Fingerprint: fields in the key. |
| 24 | 4 | u32 LE | `fp.key_hash` | Fingerprint: hash of the key expression. |
| 28 | 4 | u32 LE | `tag_count` | 1 for SIX. |
| 32 | 8 | u64 LE | `tag_dir_offset` | Offset of the tag directory (56 for SCX). |
| 40 | 8 | u64 LE | `reserved0` |  |
| 48 | 8 | u64 LE | `reserved1` |  |

## TagDesc (56 bytes)

One per tag.

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 32 | char[32] | `name` | Upper-case tag name, NUL-padded. |
| 32 | 4 | u32 LE | `field_index1` | 1-based field number. |
| 36 | 4 | u32 LE | `flags` | LocalIndexFlags: bit 0 descending. |
| 40 | 8 | u64 LE | `root_offset` | Start of the serialized entries. |
| 48 | 8 | u64 LE | `entry_count` | Number of serialized entries. |
