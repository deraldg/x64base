# Message Locale Phase 15X.1 -- X64 Memo TEXT Repair

This is a small correction before running Phase 15X.

The previous Phase 15X package staged `SYSTEM_MESSAGE_TEXT.TEXTVAL C(240)`.
The CREATE help confirms X64 supports memo fields:

```text
VFP/X64 currently implemented: C(n), N(n[,d]), F(n[,d]), D, L, M, I, B, Y, T
CREATE X64 teachers (teacher_id I, full_name C(80), bio M)
M fields trigger automatic memo attach after opening.
```

So this repair changes the candidate x64 table to:

```text
CREATE X64 SYSTEM_MESSAGE_TEXT (..., TEXT M, ...)
```

Compound CDX keys remain unsupported, so the package keeps the single-field
workaround fields:

```text
MSGLOCALE
SYMBOLLOC
```

Boundary remains candidate-only:
no active DBF/catalog mutation, no active CDX/index mutation, no LMDB build,
no HELP DATA mutation, no CMDHELPCHK mutation, no source-mining mutation, and no
active catalog promotion.
