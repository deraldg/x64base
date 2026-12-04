# EP-B C++ Runtime Contract Preview

This is a report-only contract preview. No C++ behavior is changed by EP-B.

## Intended future C++ support surfaces

1. Read-only HELP workspace/readback smoke surface.
2. Machine-readable SETPATH/WORKSPACE state reporting.
3. Optional generated-HELP target-key readback command.
4. DotScript OUT transcript contract: startup banner is optional; command output and target-row evidence are authoritative.
5. Source-comment contract rule: any future command-surface change must update relevant @dottalk.usage/source comments in the same guarded patch.

## Held gates

- Active HELP DBF writes remain held.
- HELP DATA apply remains held.
- CMDHELPCHK apply remains held.
- Latest pointer mutation remains held.
- CDX/LMDB rebuild remains held.
- C++ behavior changes remain held until a separately authorized source patch.
