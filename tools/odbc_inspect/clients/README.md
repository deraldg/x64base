# ODBC client checks (AIF-177, WM-11)

Scripts that drive real ODBC clients against the x64base driver, the way an
application uses it. The probe matrix (`../probes.psd1`) holds each finding as
a graded probe; these scripts are how the findings were made and how to repeat
them. They change data, so point them at a COPY of a fixture folder (the
inspection fixtures, `build-odbc-inspect\inspection-work\run-*\data`, or any
x64 tables you can throw away).

Run them from 64-bit PowerShell (`C:\Program Files\PowerShell\7\pwsh.exe`);
the 32-bit one cannot load the driver.

| Script | Client | Needs |
| --- | --- | --- |
| `Test-DotNetClient.ps1 -Dll <driver dll> -Data <folder> -Out <file>` | .NET `System.Data.Odbc` | nothing installed: registers the DLL inside its own process only (the harness's registry-view trick) |
| `Test-AccessLink.ps1 -Driver <name or DSN=...> -Data <folder> -Out <file>` | Access linked tables through DAO (the ACE engine), no Access UI | 64-bit Access or the Access database engine; a registered driver name or a DSN |
| `Test-LibreOfficeOdbc.py <DSN> <work dir>` | LibreOffice Base (`sdbc:odbc:<DSN>`), headless, throwaway profile | LibreOffice; run with its own Python, `C:\Program Files\LibreOffice\program\python.exe`; a DSN with `ACCESS=READWRITE` |

Setting up a per-user DSN, and the traps on the way:
`docs/manuals/user/odbc.md`, section 3.

Results of the 2026-12-05 run: `labtalk/proofs/runs/20261205_aif177_wm11_clients/`.
Record: `docs/maintenance/X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md`, s15.1, "WM-11".
