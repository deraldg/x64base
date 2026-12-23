# Metacollect SYSCMD Candidate Contract V1

Status: active source-defined candidate contract  
Owner: metadata / full-stack documentation  
Physical schema: `dottalkpp/data/schemas/metadata/syscmd_catalog.dtschema`  
Identity authority: `REFERENCE_IDENTITY_AUTHORITY_CONTRACT_V1.md`

## Purpose

This contract defines the report-only `metacollect` projection from active
static command registrations into a reviewable `SYSCMD` import candidate.
It does not authorize a metadata load, index rebuild, HELP mutation, or manual
publication.

## Amendment 2026-12-22 PT (DQ-0096): the table is built from the engine

Owner card "Rebuild the command catalog from the engine's own list?", answered
"Rebuild and add a check". Where this section and the rules below differ, this
section wins.

- **Which rows exist** is decided by the command registry, not by contracts.
  `CMDHELP REGISTRY AS JSON` lists what the running engine has registered, and
  `tools/fullstack_docs/generate_syscmd.py --engine <dottalkpp>` joins that list
  with the registration sites in source. A smaller build therefore never drops
  a row, and a dynamic registration is not missed.
- **No row** for a registry entry that is not a command of its own:
  `function`, `subcommand` (a name with a space, which the shell cannot
  dispatch), `punctuation` and `session` (made with `DEFCMD`). The engine and
  the generator name them with the same words.
- **`TYPE=alias`** marks a second spelling (`EXIT`, `SETORDER`). Rule 5 still
  holds: only an `aliases:` line, or a `@dottalk.subusage` parent and sub
  joined, proves an alias. A shared handler does not.
- **`VIS`** stays `public` on every row the generator writes, as it was in the
  live table. `developer` remains a metacollect candidate value.
- **The checks:** normcheck lane `COVERAGE` (exit 1) runs in the commit gate when
  the command surface changes. The gate prints that failure and lets the commit
  through unless it runs with `--strict-norm`;
  also `CMDHELP REGISTRY CHECK` in the engine; `REGRESSION RUN
  COMMAND_REGISTRY`; and `generate_syscmd.py --check` for HANDLER and TYPE.
- **The load** is `dottalkpp/data/scripts/metadata/SYSCMD_SEED_v1.dts`, which
  the generator writes with `SYSCMD_IMPORT_v1.csv`.

SYSCMD has no notes column, so a rebuild has nothing hand-written to carry over.
`SYSMSG` stays retired (`SYSMSG.SUPERSEDED_20260727.txt`) and `SYSHELP` is not
part of this rebuild.

## Output Shape

The candidate uses the reviewed physical field order exactly:

```text
CMD_ID,CAN_NAME,TYPE,VIS,HANDLER,ACTIVE
```

Field lengths and types remain governed by `syscmd_catalog.dtschema`.
`CMD_ID` is the deterministic `CMD_` projection of the canonical command name;
the logical identity remains `CMD:{canonical_name}`.

## Authority And Merge Rules

1. Literal active registrations in the C++ command registry establish the
   dispatch inventory and handler evidence.
2. A source `@dottalk.usage v1` contract may supply the canonical spaced name,
   status, and explicit aliases.
3. Exact registered/contract names remain separate canonical commands even
   when the documentation catalog presents them as one command family.
4. A unique compact match may map a registry token such as `SETORDER` to the
   source-contract canonical name `SET ORDER`.
5. An explicit `aliases:` value maps the alias token to its contract command;
   a shared handler alone never proves an alias.
6. Duplicate registrations resolve deterministically in favor of the central
   `src/cli/shell_commands.cpp` registry and then stable source order.
7. Rows sort by `CAN_NAME`; repeated runs over unchanged source must be
   byte-identical.

## Classification And Exclusions

- `TYPE=syntax-command` is reserved for the reviewed control-flow command set;
  other rows use `TYPE=command`.
- Default rows use `VIS=public`.
- Source-classified developer/canary surfaces are excluded unless
  `--include-dev-commands` is supplied; included developer rows use
  `VIS=developer`.
- Punctuation-only registry tokens are entry variants and do not receive a
  duplicate canonical `SYSCMD` row.
- Dynamic registrations whose name is not a source literal require runtime
  reflection and remain outside this static candidate.
- HELP, generated reference output, old `SYSCMD` rows, and shared handler names
  may be comparison evidence but may not silently create or rename a row.

## Conflict Rule

When two source authorities disagree and neither exact-name, explicit-alias,
nor unique-compact resolution applies, retain the registered token as its own
candidate name and route the disagreement to review. Do not use last-writer
wins and do not infer an alias from handler equality.

## Validation And Promotion Boundary

The candidate must pass the focused validator for schema, field lengths,
allowed values, unique ids, unique canonical names, and static-registry
backing. Determinism is proved by two byte-identical emissions.

The validator is `tools/fullstack_docs/validate_syscmd_candidate.py` (unit
tests alongside it). NAMED HERE 2026-09-24, because "the focused validator" was
an unnamed authority: nothing in the tree called the script, and the only
mention of it outside its own test was a 2026-07 run document. The Gate 5 block
of `FULL_STACK_DOC_PUSH_RECIPE_BOOK_V1.md` now runs it.

The sibling contract for the SYSARGS candidate emitted by the same command is
`METACOLLECT_SYSARGS_CANDIDATE_CONTRACT_V1.md`. It exists because this
contract's uniqueness clause covers `CMD_ID` and `CAN_NAME` -- which have
always passed -- and nothing covered `ARG_ID`, which has been non-unique since
at least 2026-08-05.

Any load into `dottalkpp/data/metadata/SYSCMD.dbf`, and any associated
CDX/LMDB work, requires a separate reviewed mutation gate with backup,
before/after readback, rollback evidence, and explicit maintainer authority.

