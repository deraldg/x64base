# Generated HELP Maintenance Doctrine

This document records the repeatable maintenance doctrine established by Phase 22AE.6.5.10EN-B and repaired in EN-B v1.1.

## Permanent maintenance architecture

- Python 3.12 is the canonical cross-platform maintenance automation layer.
- C++/DotTalk++ provides native runtime behavior and readback surfaces where Python should not guess runtime semantics.
- Shell wrappers are convenience launchers only. They must not contain maintenance decisions.

## Source-locale HELP lane rules

1. Generate candidate HELP rows report-only first.
2. Validate schema, link, numeric, count, and text completeness before any apply.
3. Probe active HELP for collisions/readback before apply.
4. Apply active HELP only under explicit authorization.
5. Validate active DBF readback after apply.
6. Repair in place only when needed; never append duplicate repair rows.
7. Runtime smoke through DotTalk++ must prove visibility.
8. Close with savepointed reports and support rules.

## EN-B v1.1 repair lessons

- Direct Python CLI execution must use the correct import path for `tools/messaging/help_generator`.
- Generated Python source must be syntax-compiled before the package can be green.
- Runtime smoke writer must emit real newline escapes and real recnos.
- Transcript review must normalize Windows/POSIX paths without invalid backslash escapes.

## Held gates

The following remain separate explicit gates:

- active HELP DBF writes
- HELP DATA apply
- CMDHELPCHK apply
- source command documentation changes
- latest pointer changes
- CDX/LMDB rebuilds

## C++ integration

Future C++ work should add or clarify read-only runtime proof surfaces, not move generator policy into ad hoc command behavior. Any C++ behavior or command syntax change must update source-comment usage contracts in the same guarded patch.
