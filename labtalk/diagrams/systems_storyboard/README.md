# Systems storyboard deck, rebuilt in Mermaid

Status: candidate (DQ-0140, 2026-12-19 PT). Review-needed until the owner accepts it.

These eight Mermaid sources rebuild the slides of
`docs/media/LabTalk_DotTalkpp_Systems_Storyboard_Deck.pptx` (May 2026). That deck is a standalone
LabTalk / SelfDoc teaching deck: the data trail from COBOL and ARPANET to xBase, enterprise data,
DotTalk++ and AI literacy. The deck, its slide PNGs and the seven storyboard images are not tracked
in git, so a clean clone could not see them. These sources can be tracked, and anyone can render
them with a free tool (Mermaid). That follows the owner's rule from 2026-12-08: build with the tools we teach with.

They are **diagram versions** of the slides, not look-alikes. The original slides are images generated with
ChatGPT. Mermaid draws boxes, stores and arrows, not portraits or screens. Each board keeps the
slide's structure: the title and subtitle, the lettered panels A to D with their small data story,
the caption under each panel, and the teaching point.

## Matrix rows

Each source has its own row in `docs/manuals/assets/diagrams/diagram_attachment_matrix_v1.csv`,
`DIAG-STORY-058` .. `DIAG-STORY-065`, with review_status `candidate` and no manual or site target yet.
Row `DIAG-SDLCPARALLEL-002` is a different diagram (the six-chevron "Parallel lanes" image,
replaced by `DIAG-SDLCCURATION-003`). It stays retired. Owner ruling 2026-12-19 PT: new rows, 002 stays retired.

| Row | Source | Deck slide | Media anchor | Slide PNG SHA-256 (docs/media/<deck>/slide-N.png) |
|---|---|---|---|---|
| DIAG-STORY-058 | storyboard_00_title_v1.mmd | 1 (text title slide) | -- | 8A32A3556C2CCA08787B990C25FE83076CCBD91C76ED0738A966B93BA1BC640C |
| DIAG-STORY-059 | storyboard_01_cobol_connected_computers_v1.mmd | 2 | MEDIA-STORY-001 | CD5925591DB52578FD76A8014793AC782CF413213698924C5B38EE25B5FE9354 |
| DIAG-STORY-060 | storyboard_02_jumps_army_system_v1.mmd | 3 | MEDIA-STORY-002 | FF5DB0D469327447FBE864CAEB369C7EBD3516F0BC55C90BD71870FD2AD7AA31 |
| DIAG-STORY-061 | storyboard_03_unisys_codasyl_alcoa_v1.mmd | 4 | MEDIA-STORY-003 | 03706D7221BC4AD4671DA9F7A6B4F976EF3FE315059577C9D581111E6E3E9AE8 |
| DIAG-STORY-062 | storyboard_04_xbase_major_platform_v1.mmd | 5 | MEDIA-STORY-004 | 6E0EAB6DEBBC4347595884FD8C1D67C3E3C67E590E34AF64780DA9A9DF5DACAE |
| DIAG-STORY-063 | storyboard_05_earthkids_carepax_v1.mmd | 6 | MEDIA-STORY-005 | 58742B329E7840CD4141415482672A0D2C98EABB37DA1B9ADD4B6234231E5F2D |
| DIAG-STORY-064 | storyboard_06_transfer_erp_industrial_v1.mmd | 7 | MEDIA-STORY-006 | 4415A381949EDEDF3ED76C80EF82DCE779D6619B696C01F4B50B83806A70974C |
| DIAG-STORY-065 | storyboard_07_dottalk_labtalk_ai_future_v1.mmd | 8 | MEDIA-STORY-007 | 39626090CE45D0C3DE6BCA033D477F7B200111809CA582CE5A2EDB230D21ECB3 |

Deck file SHA-256 (measured on Grimwood 2026-12-19 PT):
`7CC9CB5496717981FF77C5E10FF1CFB07B72C48F586339A2476436CFD34B6E3F`. The embedded images of slides 2 to 8
have the same SHA-256 hashes as MEDIA-STORY-001..007 in
`docs/manuals/developer/manualgen/accepted_manifests/MDO-219_ACCEPTED_MEDIA_ANCHOR_MANIFEST_v1.md`.

## Where the words come from

Only from the deck: the title slide text, the speaker notes (the one hand-written text in the deck),
and each board's panel titles, captions and teaching point. Panel contents summarize what the slide
shows. Sample data drawn into the images (names, service numbers, amounts) is left out. No detail
was added to the owner's own case histories (JUMPS, ALCOA, Earthkids / CAREPAX, TitleSCAN, the
auto-ID work, HYNIX). The case docs `docs/cases/CASE_HIST_*.md` are still stubs. When they are written,
they become the source, and these boards should be checked against them.

## Owner review list

The slide text was rendered by an image model, so these claims are carried over as drawn and need
the owner's check before any manual or site uses the boards:

1. Board 1: the ARPANET site list (UCLA, SRI, UCSB, Utah, Illinois, MIT, Carnegie Mellon) is labelled
   "circa 1971" on the slide. The first four sites (1969) are UCLA, SRI, UCSB and Utah. The other three
   joined later. The board names the sites without a year.
2. Board 1: Grace Hopper is credited with helping people describe business work to computers through
   COBOL. The slide's "UNIVAC 1107" backdrop is left out.
3. Board 2: what JUMPS stood for and the dates are not on the slide, so they are left out.
4. Board 5: "developed and used in Oregon as an early vaccination scheduling system", and the
   DOS / Windows / Mac versions of Earthkids. Both come from the slide, but only the owner knows the facts.
5. Board 6: the TitleSCAN, Spectra-Physics / Datalogic / PSC and HYNIX panels are the owner's work
   history as the slide draws it.
6. Board 7: the "Path Not Taken" panel is framed on the slide as imagined ("what xBase might have
   become"). The "Modern Pipelines" panel names OLE DB and cloud sources, which the engine does not
   provide today (it has an ODBC driver and an ODBC client). Keep that framing, or trim those names before publishing.

Product names on the boards (COBOL, UNIVAC, Unisys, ALCOA, dBASE, Clipper, FoxPro, Visual FoxPro,
Access, Excel, SQL Server, SAP, Spectra-Physics, Datalogic, PSC, HYNIX) are trademarks of their owners.
x64base is not affiliated with any of them.

## Rendering

The boards render with the pinned site renderer (`@mermaid-js/mermaid-cli` 11.16.0 and
`diagrams/mermaid-config.json` in x64base-site), the same as every other matrix row.
`tools/fullstack_docs/render_manual_mermaid.py` renders a row into the manual once it has a manual target.
Each source starts with one init line, which sets `flowchart.wrappingWidth` to 420 so the long
captions wrap less. Each board puts its panels in a `PANELS` frame and links them with invisible
links (`A ~~~ B ~~~ C`). Without those links the layout engine reordered the panels (C, B, A).

## Credits

- **Mermaid** (MIT, Knut Sveidqvist and contributors, `github.com/mermaid-js/mermaid`) and
  **mermaid-cli** (MIT, `github.com/mermaid-js/mermaid-cli`) draw these boards.
- The original deck and its storyboard images: Derald Grimwood, May 2026. The images were generated with
  ChatGPT (OpenAI) from his storyboard notes.
- The Mermaid rebuild: Claude (Anthropic), 2026-12-19 PT, at the owner's request.
