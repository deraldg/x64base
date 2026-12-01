# DotTalk++ Developer Manual Publication Lanes

This directory contains multiple manual publication lanes. They do not all serve the same role.

## Current roles

- Primary reader artifact:
  `developer_manual_publication_v1/developer_manual_publication_v1.md`
- Controlled publication candidate:
  `developer_manual_publication_v1_python_rebuild_candidate_v1/developer_manual_publication_v1_python_rebuild_candidate.md`
- Supporting publication workspaces:
  `developer_manual_publication_v1_media_section_v1/`
  `developer_manual_publication_v1_media_section_v1_man_cli_reference_v1/`
  `developer_manual_publication_v1_media_section_v1_manual_mutation_cycle_v1/`

## Current continuity note

The stable primary reader artifact is intentionally more conservative than the
current source-manual lane.

Recent architecture-level source refreshes currently live in:

- `docs/manuals/developer/dev/dev-04-architecture-overview.md`
- `docs/manuals/developer/dev/dev-05-command-system.md`
- `docs/manuals/developer/dev/dev-09-indexing-inx-cnx-cdx-lmdb.md`
- `docs/manuals/developer/dev/dev-13-browsers-and-tui.md`

Those source chapters carry the newer open-architecture/workbench doctrine and
canonical reference-header path corrections. They are not considered reader
promotion until a controlled manualgen promotion cycle updates the publication
artifact explicitly.

## Policy

- Use the primary reader artifact when the goal is to read the manual.
- Use supporting publication workspaces when the goal is to inspect section assembly, media insertion, MAN/CLI reference integration, or mutation-cycle history.
- Do not assume the newest lane is the promoted lane.
- Promotion must be explicit through accepted manifests and reader-pointer updates.

## Evidence

- Primary reader pointer:
  `docs/manuals/developer/manualgen/accepted_artifacts/ACTIVE_PRIMARY_READER_ARTIFACT.txt`
- Primary reader decision package:
  `docs/manuals/developer/manualgen/review_packets/MDO-295E_PRIMARY_READER_ARTIFACT_SELECTION_DIAGNOSIS_PACKET.md`
- Current controlled rebuild candidate manifest:
  `docs/manuals/developer/manualgen/accepted_manifests/developer_manual_canonical_manifest_v1.json`
- Current documentation-family milestone packet:
  `docs/manuals/developer/manualgen/review_packets/MDO-381E_MANUAL_FAMILY_RUNTIME_SURFACE_ALIGNMENT_MILESTONE_PACKET.md`
- Current messaging/locale runtime alignment packet:
  `docs/manuals/developer/manualgen/review_packets/MDO-382E_MESSAGING_AND_LOCALE_RUNTIME_SURFACE_ALIGNMENT_PACKET.md`
