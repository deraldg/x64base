# LabTalk Diagrams

Local diagram shelf for LabTalk and DotTalk++ documentation artifacts.

## LabTalk Campus and SDLC

- `LABTALK_VISUALS_v0.md` - campus, proof path, learning chain, and boundary model
- `LABTALK_SDLC_DIAGRAMS_v0.md` - SDLC/PDLC, real/dev/plugged/planned state maps, case-study lifecycle, and tool lifecycle

DotTalk++ runtime SDLC diagrams are maintained under:

- `D:/code/ccode/docs/maintenance/diagrams/DOTTALKPP_SDLC_DIAGRAMS_v0.md`
- `DOTTALKPP_SHELL_DISPATCH_AND_LOOP_CAPTURE_V1.md` - source-evidenced
  interactive dispatch, canonical execution, active buffering, and captured
  loop replay

## SelfDoc and Contract Lane Flow

- `selfdoc_contract_lane_v1.drawio` - diagrams.net source generated from `tools/diagram/diagram_seed_selfdoc_lane_v1.meta`
- `selfdoc_contract_lane_v1.mmd` - Mermaid flowchart for markdown and website publication
- `SELFDOC_MDO_DATAFLOW_MAP_v0.md` - index for the SelfDoc / MDO dataflow diagram pack
- `selfdoc_mdo_authority_dataflow_v0.mmd` - family-level authority and evidence flow
- `selfdoc_probe_pipeline_dataflow_v0.mmd` - SelfDoc read-only probe pipeline
- `selfdoc_metacollect_metadata_dataflow_v0.mmd` - `metacollect` metadata candidate pipeline
- `mdo_manualgen_publication_dataflow_v0.mmd` - MDO/manualgen draft and promotion pipeline
- `mdo_guarded_help_cmdhelpchk_dataflow_v0.mmd` - guarded HELP/CMDHELPCHK apply gate flow

The diagram captures the current SelfDoc/LANE model:

- intake from chat decisions, `USAGE` blocks, `@dottalk.contract`, HELP/CMDHELP, and metadata imports,
- contract registration, cross-linking, proof promotion, and drift checking,
- SelfDoc `metacollect` and `metadata_collection_v0` report-only pipeline,
- non-mutation and evidence-honesty guards,
- local LabTalk availability before website matriculation.

## AI Agent Assignment and Conversation Link

- `ai_agent_assignment_link_pfd_v1.mmd` - AIF-086 process flow for provisioning
  an agent assignment, minting `LINKKEY`/`CONVKEY`, observing provider UI state,
  and optionally binding the conversation to AI-BBS.
- `ai_agent_assignment_link_dfd_v1.mmd` - AIF-086 level-1 data flow across
  `SYSMEMBER`, `SYSASSIGN`, `SYSCHATLNK`, project/run registries, and the BBS
  tables. The diagram explicitly does not claim a production `SYSCHATLNK`
  catalog.
- `ai_portal_bbs_pseudo_chat_relational_erd_v1.mmd` - normalized candidate
  entity model keeping `SYSCHATLNK` as the assignment participation edge.
- `ai_portal_bbs_pseudo_chat_relational_dfd_v1.mmd` - data flow showing the
  interactive `dottalkpp` executable and the separate `dottalk_bbsd` daemon
  converging on one guarded BBS/conversation writer boundary.
- `ai_portal_bbs_pseudo_chat_relational_pfd_v1.mmd` - proposed write,
  observation, readback, and recovery lifecycle. It is design intent, not a
  production writer claim.

## Concept pages (AIF-226)

Small drawings for the website's concept pages, each of something a student can run:

- `concept_dfd_first_query_v1.mmd` - one query on the sample college, the smallest DFD
- `concept_dfd_plates_context_v1.mmd`, `concept_dfd_plates_v1.mmd` - `HELP /ED EX_STACKS`, context and level 1
- `concept_decision_grades_v1.mmd` - a flowchart of the questions in `HELP /ED EX_DECISIONS` and `EX_CASE`
- `concept_loop_sum_v1.mmd` - the counting loop in `HELP /ED EX_LOOPS`

## Masters moved from the website (2026-12-09)

One master per diagram, in ccode (owner ruling 2026-12-09). These were authored
in x64base-site and now live here; the site keeps copies that its build verifies
by checksum (`x64base-site/diagrams/manifest.json` upstream_authority, and
`diagrams/image-sources.json`). Edit them here, then re-render or re-copy on the
site. Where each one appears in the manual and on the site:
`docs/manuals/assets/diagrams/diagram_attachment_matrix_v1.csv`.

- `ai_portal_erd_v1.mmd`, `ai_portal_dfd_v1.mmd`, `ai_portal_pfd_v1.mmd` - AI
  Portal ERD, DFD and PFD (first drafted from frontal_mem `AI_Portal_diagrams.md`)
- `database_ecology_schema_catalog_v1.mmd` - database ecology schema catalog
  (derived from `labtalk/registries/database_ecology.yaml`)
- `cascade_erp_module_schema_v1.mmd`, `cascade_dual_carrier_schema_v1.mmd` -
  Cascade ERP sample schemas (derived from the cascade `dual_schema_contract.json`)
- `app_from_database_to_window_v1.mmd` - how an app is put together: database, metadata,
  GUI objects (UIDEF), table of apps, window, rules, and the solution file that writes them
- `frontal-mem-architecture-v1.svg` - frontal memory architecture
- `important-documents-authority-gates.svg` - manual / website artifact authority gates
- `laboratory-campus-live-systems.svg` - learning around live systems
- `laboratory-campus-proof-path-v2.svg` - proof-aware learning path
- `laboratory-campus-operational-sdlc.svg` - Laboratory Campus operational SDLC
