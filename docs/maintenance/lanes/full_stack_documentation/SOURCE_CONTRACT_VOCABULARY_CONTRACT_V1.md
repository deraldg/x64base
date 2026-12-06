# Source Contract Vocabulary Contract v1

Status: active descriptive contract.

## Purpose

Preserve the field and alias vocabulary discovered by the historical SelfDoc
source-contract inventory probe v1.1 without making that probe a default
collector or granting it authority to mutate source, COMMENTS, HELP, or manual
catalogs.

## Authorities

- Machine-readable vocabulary: `selfdoc/source_contract_vocabulary_v1.json`
- Historical source: `selfdoc/probes/source_contract_inventory_probe_v1_1.py`
- Validator and deterministic builder: `tools/selfdoc/validate_source_contract_vocabulary.py`
- Probe and current-tool lineage: `selfdoc/source_contract_probe_lineage_v1.json`
- Lineage validator: `tools/selfdoc/validate_documentation_lineages.py`

The registry is descriptive classifier vocabulary. It does not establish that
a field is true for a command, and it does not promote harvested values.

## Lifecycle

The v1.1 probe remains `HISTORICAL` and is not allowed as a default execution
path. Its unique core, recommended, extension, and alias constants are migrated
verbatim into the registry. Any change to those preserved values must be
reviewed as vocabulary drift, not silently absorbed during a reharvest.

## Safety Boundary

The builder may write only the vocabulary JSON when explicitly invoked with
`--write`. Validation is read-only. Neither mode may edit source comments,
reload COMMENTS, rebuild HELP, or promote manual or messaging catalogs.

## Verification

Run from the repository root:

```powershell
python tools/selfdoc/validate_source_contract_vocabulary.py
python tools/selfdoc/validate_documentation_lineages.py
python -m unittest tools.selfdoc.tests.test_source_contract_vocabulary
```

## The @dottalk.file v1 banner in scripts and build files (AIF-181)

Status: review-needed. Added 2026-12-05 by member.ai.claude.cowork; owner
rulings 2026-12-05 (all six scoping assumptions accepted).

The banner that every C++ file carries is also the contract banner for
durable scripts and build files. There is one grammar, not one per product:
the ODBC driver is identified by `project: project.x64base.odbc`, never by a
tag of its own. The change is additive, so the banner stays `v1`.

This section is the banner grammar. It is NOT part of the preserved probe
vocabulary in `selfdoc/source_contract_vocabulary_v1.json`, which stays bound
to the historical v1.1 probe by hash and is not edited here.

### Where it goes

- First comment in the file. After a shebang (`#!`), a PowerShell
  `#Requires` line or a Python encoding line, never before them.
- A banner never changes behaviour. A banner that would (for example inside
  a PowerShell `param()` block) is placed above it.
- The marker must OPEN a comment line. A line that only mentions it in prose
  is not a banner (`tools/staging/check_untracked_contracts.py` records why).

### Comment leader by file type

| Files | Leader |
| --- | --- |
| C, C++, C# | `//` |
| Python, PowerShell (`.ps1 .psm1 .psd1`), shell, CMake (`CMakeLists.txt`) | `#` |
| Module definition (`.def`) | `;` |
| cmd.exe (`.cmd .bat`) | `REM` |

A file format that cannot hold a comment (JSON, for example `vcpkg.json`)
carries no banner. It is governed by citation: the contract document that
owns it lists it in its source table.

### Fields

The seven existing fields keep their meaning: `subsystem`, `layer`, `owns`,
`project`, `lane`, `owner`, `status`. Two optional fields are added for
scripts. C++ files do not need them.

| Field | Meaning | Values |
| --- | --- | --- |
| `entry:` | how the file is run, as one copyable command line | free text, for example `python tools/reports/build_contract_change_audit.py --weekly` |
| `invoked_by:` | what runs it; this is what makes "durable" measurable | `gate`, `hook`, `task:<scheduled task name>`, `launcher`, `cmake:<target>`, `manual`, or a comma-separated list of repository paths that import it |

`status: retired` marks a file that is kept for the record and must not be
run or extended.

### Recommended layer values for scripts

`gate`, `hook`, `launcher`, `harness`, `generator`, `tool`, `test`,
`registry`, `build` (CMake files and `.def` files). The tree already uses
about 25 layer values; slice 3 of AIF-181 reports values outside this list as
advisory, never as a failure.

### Wrapped values

A long value may wrap onto the next line. The continuation line is the
comment leader followed by two or more spaces:

```python
# owns: the assertion that every page the accepted manual links to is tracked,
#       and that no untracked page sits unreferenced beside the accepted set
```

### Declared out of scope

These paths are on no scanner's script surface, each for a stated reason
(`SCRIPT_SURFACE_EXCLUDED_PREFIXES` in `contract_surface.py`): `tmp/`,
`tools/messaging/` (one-shot savepoint appenders), `tools/locale/` (phase
scripts), `tools/odbc_inspect/reports/`, `docs/messaging/` (frozen run
records) and `labtalk/proofs/runs/` (dated evidence), plus build trees and
virtual environments.

### Who reads script banners (slice 3, 2026-12-06, report-only)

| Reader | What it reports |
| --- | --- |
| `python tools/selfdoc/audit_contracts.py --scripts` | coverage per folder, empty owner or status, layer outside the list (`--scripts-verbose` lists the files) |
| `python tools/fullstack_docs/source_census.py --emit-sysscript <csv>` | the SYSSCRIPT harvest, one row per script, kept apart from SYSSRC |
| `tools/reports/build_contract_change_audit.py` | a Scripts section for scripts committed in the window |

None of the three changes an exit code, a SUMMARY line or the weekly
headline. Without `--scripts` the contract audit's output is byte-identical
to before.

### Example

```python
#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bindings
# layer: tool
# owns: grade the REGRESSION TRIGGERVETO two-pass autocommit probe
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# entry: python tools/odbc/check_autocommit_failure.py <transcript>
# invoked_by: manual
```

### Reader

`tools/selfdoc/contract_surface.py` (`banner_fields`, `has_banner`) reads the
banner under every leader above. It also holds the one definition of the
scanned file sets, so scanners import it instead of carrying a copy. Tests:
`python -m unittest tools.selfdoc.tests.test_contract_surface`.
