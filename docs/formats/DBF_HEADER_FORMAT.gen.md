# DBF table header and field descriptor (all flavors)

GENERATED from `src/formats/spec/dbf_header.json` (spec version 1) by
`tools/formats/gen_format_codecs.py`. Do not edit; edit the spec and
regenerate. The C++ codec is generated from the same spec.

Byte order: **little-endian**, on every host. AIF-186 M-b: every on-disk integer is little-endian, on every host.

- The 32-byte base header opens every table the engine writes: dBASE III (0x03, 0x83), FoxPro 2.6 (0xF5), Visual FoxPro (0x30-0x32) and x64 (0x64). x64 follows it with a 64-byte extension, specified separately.
- Two carriers describe the same 32 bytes. HeaderRec is the classic view (record count signed, last update as one 3-byte array); VfpHeader names the VFP bytes. They agree on every byte the classic formats define.
- Field descriptors are 32 bytes each, after the base header (and after the x64 extension), ended by 0x0D. FieldRec is the classic view; VfpField names the VFP flags byte (18) and the autoincrement bytes (19-23). x64 writes VfpField.
- dBASE II (0x02, AIF-212) shares nothing but the version byte: an 8-byte header, 16-byte descriptors from offset 8, 32 of them at most, and the first record always at offset 521. Read only; the engine never writes it.

## HeaderRec (32 bytes)

Classic view of the 32-byte base header.

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 1 | u8 | `version` | Version byte: 0x03 dBASE III, 0x83 dBASE III with memo, 0xF5 FoxPro 2.6 with memo, 0x30-0x32 VFP, 0x64 x64. |
| 1 | 3 | u8[3] | `last_updated` | Last update as YY (years since 1900), MM, DD. |
| 4 | 4 | i32 LE | `num_of_recs` | Record count. Read as signed by the classic loader; a negative value is clamped to 0. |
| 8 | 2 | i16 LE | `data_start` | Header length in bytes: offset of the first record. |
| 10 | 2 | i16 LE | `cpr` | Record length in bytes, including the deletion flag. |
| 12 | 20 | u8[20] | `reserved` | Flavor-specific bytes (FoxPro table flags at 28, code page at 29). |

## VfpHeader (32 bytes)

VFP view of the 32-byte base header. x64 writes this view.

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 1 | u8 | `version` |  |
| 1 | 1 | u8 | `yy` | Years since 1900. |
| 2 | 1 | u8 | `mm` |  |
| 3 | 1 | u8 | `dd` |  |
| 4 | 4 | u32 LE | `num_recs` | Record count. |
| 8 | 2 | u16 LE | `header_size` | Header length; for x64 a u16 mirror of the 64-bit value in the extension. |
| 10 | 2 | u16 LE | `record_size` | Record length; for x64 a u16 mirror. |
| 12 | 2 | u8[2] | `reserved1` |  |
| 14 | 1 | u8 | `in_transaction` |  |
| 15 | 1 | u8 | `encrypted` |  |
| 16 | 12 | u8[12] | `reserved2` |  |
| 28 | 1 | u8 | `table_flags` | 0x01 has CDX, 0x02 has memo, 0x04 is a database container. |
| 29 | 1 | u8 | `codepage` | Code page mark. |
| 30 | 2 | u16 LE | `reserved3` |  |

## FieldRec (32 bytes)

Classic view of a 32-byte field descriptor.

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 11 | char[11] | `field_name` | Name, NUL-padded. |
| 11 | 1 | char | `field_type` | Type letter. |
| 12 | 4 | u32 LE | `field_data_address` | Displacement of the field in the record (VFP, x64); 0 in dBASE III. |
| 16 | 1 | u8 | `field_length` |  |
| 17 | 1 | u8 | `decimal_places` |  |
| 18 | 14 | u8[14] | `reserved` | reserved[0] is the VFP/x64 field flags byte (18). |

## VfpField (32 bytes)

VFP view of a 32-byte field descriptor. x64 writes this view.

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 11 | char[11] | `name` |  |
| 11 | 1 | char | `type` |  |
| 12 | 4 | u32 LE | `displacement` |  |
| 16 | 1 | u8 | `length` |  |
| 17 | 1 | u8 | `decimals` |  |
| 18 | 1 | u8 | `flags` | 0x01 system, 0x02 nullable, 0x04 binary, 0x0C autoincrement. |
| 19 | 4 | u32 LE | `autoinc_next` | Next autoincrement value. |
| 23 | 1 | u8 | `autoinc_step` |  |
| 24 | 8 | u8[8] | `reserved` |  |

## Dbase2Header (8 bytes)

dBASE II header, up to the first field descriptor. Read only.

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 1 | u8 | `version` | 0x02. |
| 1 | 2 | u16 LE | `num_recs` | Record count. |
| 3 | 1 | u8 | `mm` | Last update: month. |
| 4 | 1 | u8 | `dd` | Last update: day. |
| 5 | 1 | u8 | `yy` | Last update: years since 1900. |
| 6 | 2 | u16 LE | `record_size` | Record length, including the deletion flag. |

## Dbase2Field (16 bytes)

dBASE II field descriptor. The list ends with 0x0D, or after 32 fields. Read only.

| Offset | Width | Kind | Field | Meaning |
|---:|---:|---|---|---|
| 0 | 11 | char[11] | `name` | Name, NUL-padded. May hold a colon. |
| 11 | 1 | char | `type` | C, N or L. |
| 12 | 1 | u8 | `length` |  |
| 13 | 2 | u16 LE | `data_address` | Address in dBASE II's own memory; no meaning in the file. |
| 15 | 1 | u8 | `decimals` |  |
