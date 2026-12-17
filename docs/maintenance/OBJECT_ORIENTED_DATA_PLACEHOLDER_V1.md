# Object-oriented x64base data -- placeholder (DQ-0061)

Status: PLACEHOLDER only. Nothing designed, nothing built, no rulings asked.
Raised 2026-12-17 PT by member.derald, after the sqld server and the
self-describing GUI landed: "are they OO?" Answer given: object-oriented in
design, not in their data. He asked for a simple placeholder in the feature
queue, and pointed out that "we are very close to the concept if you look at
minidb" and that a MINIDB is "even versioned in an encapsulated manner".
No deadline.

## Problem

Today the "objects" x64base exposes (tables, views, fields) describe
themselves (DESCRIBE) and carry rules (SYSRULE), but they have no behavior of
their own: no methods, no type a record is an instance of, no way to say
`customer.balance()` once beside the data. "OO" here means tables act as types,
records act as instances, and behavior is attached to the data in the
database, not declared in a separate class language.

## Prior art (cite, do not redo)

### MINIDB is already most of an object (main prior art)

A MINIDB is a whole small database sealed into one catalog row
(`include/dottalk/minidb.hpp`, writer `build_minidb_container` in
`src/cli/cmd_workspace.cpp`; user manual `docs/manuals/user/workspaces-and-minidbs.md`
Part 4). What it already gives toward objects:

| OO idea | What MINIDB already does | Where |
| --- | --- | --- |
| Encapsulation | One sealed unit: posture + table bytes + active index + memo sidecar + its own rules. After `LOAD ... MEMO RAM` the carried SYSRULE/SYSRULEBIND pair is the ONLY rule source (R-n): nothing leaks in from the disk it came from or the database it lands in. | `FIELD_RULES_PER_DATABASE_SCOPING_V1.md` 5.9; `cmd_workspace.cpp` SYSRULE members |
| Versioning, inside the unit | The container states its own format (`MINIDB 1`) and its posture version (v3 implied); every saved image gets a `PAYLOAD_SHA`, so each save is an identified, comparable version of the unit. | `minidb.hpp`; `cmd_workspace.cpp` catalog fields |
| Inheritance | Rule DEFINITIONS flow downward from enclosing databases, nearest first; a child may shadow a parent's rule by name; bindings never inherit (R-m). At save, inherited definitions are flattened in with `ORIGIN` naming where they came from. | scoping doc 5.9 |
| Composition | `WORKSPACE NEW <name> UNDER <parent>`; a nested MINIDB is a snapshot, and "a composition inherits durability, it never confers it" (R135). | manual Part 2; `AIF120_COMPOSITION_RULE_V1.md` |
| Identity | Workspaces have durable ids (WS_ID). Records now have declared primary keys in DDL (`primary_key`, PR 363), and XWP sends rows by key, never by record number. | manual Part 2; `docs/contracts/X64BASE_XWP_V1.md` 7.7a |

What is still missing for objects:
- **Behavior.** No methods travel with a table or a MINIDB. DEFFN/DEFCMD
  define functions and commands for the session, not for a table, and they
  are not carried in a container.
- **Type of a record.** Nothing says "this record is an instance of CUSTOMER"
  in a way a program can call methods on.
- **Behavior that belongs to no single table** (the RFC's known weak point
  for idea 3).
- **Method versioning.** If methods live in the data, they must ride the same
  sealed, versioned unit as the rules do, and stay reviewable in git
  (the RFC's known weak point for idea 4).

### Other prior art

- DotScript paradigm RFC,
  `docs/maintenance/lanes/dotscript_language/DOTSCRIPT_PARADIGM_RFC_V1.md`:
  idea 3 "tables are types, records are objects" and idea 4 "methods live in
  the data dictionary" (building on DEFFN/DEFCMD). Left for later; the outside
  AIs mostly rejected or deferred 3 and 4 and adopted idea 5 first.
- Self-describing objects (DESCRIBE, ruled the gold standard 2026-12-15):
  `docs/maintenance/lanes/self_describing_objects/SELF_DESCRIBING_OBJECTS_DESCRIBE_SCOPING_V1.md`
  and `DESCRIBE_UNIFY_SCOPE_V1.md`. Stored captions/formats/domains
  (SYSDISPFLD/SYSDISPDOM) follow the SYSRULE pattern, per database.
- UIDEF (AIF-120) stays the override layer over DESCRIBE.
- x64base_sqld + XWP (`docs/contracts/X64BASE_SQLD_SERVER_V1.md`,
  `X64BASE_XWP_V1.md`): serves relational rows by key; any object verbs would
  be XWP additions.
- Outside: Naked Objects (Richard Pawson; objects expose their own
  properties and actions, the UI is generated) and its successor Apache
  Causeway (keeps an override layer). Credit both if any of this is built.

## Open questions (not ruled)

1. Do methods live in the per-database dictionary (beside SYSRULE), so a
   MINIDB carries them sealed and versioned like its rules?
2. Does method inheritance follow the rule model (definitions down, bindings
   never), or something else?
3. Where does behavior that spans tables live?
4. What language is a method body: DotScript as today, or the future host
   layer of the RFC?
5. How are stored methods reviewed and diffed in git (source-contract
   coverage)?
6. Do DESCRIBE, the generated GUI and XWP expose methods as actions
   (the Naked Objects step)?
7. Does this wait on the DotScript paradigm outcome, or lead it?
