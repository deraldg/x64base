# labtalk_house (derived, not committed)

Built x64 tables of the LabTalk house schema (AIF-200): `dbf/`, `indexes/`, `lmdb/`, plus the
generated `scripts/` (build.dts, open.dts, check.dts) and `proofs/` transcripts.

Everything here is rebuilt from `labtalk/house_schema/` by:

```powershell
cd D:\code\ccode
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\labtalk\house_schema\scripts\house_bundle.py all --engine .\dottalkpp\bin\dottalkpp.exe
```

Open the tables in the shell: `DOTSCRIPT systems/labtalk_house/scripts/open.dts`.
