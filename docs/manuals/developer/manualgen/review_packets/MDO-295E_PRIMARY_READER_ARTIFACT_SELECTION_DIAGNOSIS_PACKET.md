# MDO-295E Primary Reader Artifact Selection Diagnosis

- Status: PRIMARY_READER_ARTIFACT_SELECTION_DIAGNOSIS_GREEN_REPORT_ONLY
- Recommended primary reader artifact: `docs/manuals/developer/manualgen/published/developer_manual_publication_v1/developer_manual_publication_v1.md`
- Recommended first heading: `DotTalk++ / x64base Developer Manual`

## Diagnosis

MDO-294E showed the duplicate media/storyboard heading is isolated to the `reference_current_media_section_publication_combined.md` artifact. This package classifies that artifact as reference/overlay evidence rather than the best primary reader artifact.

## Findings

- **DIAG-001**: current primary skeleton artifact is better classified as reference/overlay evidence than primary reader artifact -- stop using reference_current_media_section_publication_combined.md as primary reader manual unless explicitly reviewing overlay lineage
- **DIAG-002**: a cleaner reader-facing artifact candidate is available for review -- use this artifact as the next primary reader-review target, pending user review
- **DIAG-003**: do not repair lower-level source collection based on current duplication evidence -- treat issue as artifact selection / assembly overlay until contradicted by further evidence

## Candidate ranking

- score 344: `docs/manuals/developer/manualgen/published/developer_manual_publication_v1/developer_manual_publication_v1.md` -- first heading `DotTalk++ / x64base Developer Manual`, target heading occurrences 0, role `reader_candidate`
- score 45: `docs/manuals/developer/manualgen/published/developer_manual_publication_v1_media_section_v1/developer_manual_publication_v1_media_section_v1.md` -- first heading `Why media needs an anchor manifest`, target heading occurrences 1, role `candidate_needs_title_wrapper_or_context`
- score 45: `docs/manuals/developer/manualgen/published/developer_manual_publication_v1_media_section_v1_manual_mutation_cycle_v1/developer_manual_publication_v1_media_section_v1.md` -- first heading `Why media needs an anchor manifest`, target heading occurrences 1, role `candidate_needs_title_wrapper_or_context`
- score 45: `docs/manuals/developer/manualgen/published/developer_manual_publication_v1_media_section_v1_man_cli_reference_v1/developer_manual_publication_v1_media_section_v1.md` -- first heading `Why media needs an anchor manifest`, target heading occurrences 1, role `candidate_needs_title_wrapper_or_context`
- score 44: `docs/manuals/developer/manualgen/published/developer_manual_publication_v1_python_rebuild_candidate_v1/developer_manual_publication_v1_python_rebuild_candidate.md` -- first heading `Why media needs an anchor manifest`, target heading occurrences 1, role `candidate_needs_title_wrapper_or_context`
- score 7: `docs/manuals/developer/manualgen/published/developer_manual_publication_v1_python_rebuild_candidate_v1/reference_current_media_section_publication_combined.md` -- first heading `DotTalk++ / x64base Developer Manual`, target heading occurrences 2, role `reference_overlay_not_primary_reader`
- score 4: `docs/manuals/developer/manualgen/published/developer_manual_publication_v1/sections/sections/command_reference_assembly_aliases_and_generated_page_hygiene.md` -- first heading `Command Reference Assembly, Aliases, and Generated Page Hygiene`, target heading occurrences 0, role `candidate_needs_title_wrapper_or_context`
- score 4: `docs/manuals/developer/manualgen/published/developer_manual_publication_v1_media_section_v1/sections/sections/command_reference_assembly_aliases_and_generated_page_hygiene.md` -- first heading `Command Reference Assembly, Aliases, and Generated Page Hygiene`, target heading occurrences 0, role `candidate_needs_title_wrapper_or_context`
- score 4: `docs/manuals/developer/manualgen/published/developer_manual_publication_v1_media_section_v1_man_cli_reference_v1/sections/sections/command_reference_assembly_aliases_and_generated_page_hygiene.md` -- first heading `Command Reference Assembly, Aliases, and Generated Page Hygiene`, target heading occurrences 0, role `candidate_needs_title_wrapper_or_context`
- score 4: `docs/manuals/developer/manualgen/published/developer_manual_publication_v1_media_section_v1_manual_mutation_cycle_v1/sections/sections/command_reference_assembly_aliases_and_generated_page_hygiene.md` -- first heading `Command Reference Assembly, Aliases, and Generated Page Hygiene`, target heading occurrences 0, role `candidate_needs_title_wrapper_or_context`

## Boundary

Report only. No publication, manifest, MAN*, MANSTAR, source, HELP/CMDHELPCHK/DOTREF, runtime, or build mutation.

Next gate: `HOLD_OR_AUTHORIZE_PRIMARY_READER_ARTIFACT_POINTER_PLAN_OR_WAIT_FOR_USER_REVIEW`
