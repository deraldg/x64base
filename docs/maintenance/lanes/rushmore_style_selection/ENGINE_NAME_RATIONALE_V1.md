# Naming the index-assisted selection engine (V1, 2026-12-21 PT)

Status: DECIDED. Owner ruling 2026-12-21 10:43 AM PT: "rangefinder it is". Lane: index-assisted selection, DEV_QUEUE DQ-0212. Code labels (report header) are not renamed yet.

## What the name has to cover

The engine is not only an index trick. It uses whatever narrows the rows:

1. Index tags: seek the tags, then intersect the row-number lists (SQLSEL today; FOR commands, OR and NOT in later steps).
2. Column zones: skip whole blocks of the column copy that cannot match.
3. Compiled conditions: parse and type the test once, then check each remaining row.
4. A report (SET OPTIMIZE REPORT / EXPLAIN) that says which path was used.

So the name should describe how the engine looks at the data (several views, one answer), not one mechanism. "Index-assisted selection" stays as the plain description under the name.

## Rules the name follows

- Our own name. No "Rush-" or "-more" names: Rushmore is a Microsoft product name ("legal is good").
- Credit the technique, not borrow the mark (see Credit below).
- A borrowed name with credit is fine and is house habit (the conch).
- Clear of software in the database and data-tools space, as far as a web search shows.

## Candidates and what already uses the name

Checked by web search on 2026-12-21. This is not a trademark clearance; a USPTO search is the real check before any public use. None of these words appear in the engine source (src/, grep of .cpp/.h/.hpp on Grimwood).

| Name | Idea | Already used by | Verdict |
|---|---|---|---|
| Rangefinder | A rangefinder camera finds focus by combining two views (parallax) into one exact distance | Laser rangefinder hardware and apps; an ArcGIS Survey123 feature; small GitHub repos. No database product found | Clear enough. Recommended |
| Cropduster | The crop-duster scene in North by Northwest, the same film as Rushmore: sweep the whole field low and fast | Only farm crop-tracking apps with other names found | Clear. Best tribute |
| Parallax | Several viewpoints show what is really there (The Parallax View, 1974) | Parallax Inc. (Propeller chips, holds PARALLAX trademarks); Parallax Performance Management (trademarks); parallax scrolling libraries | Crowded. Fine as an inside code name, weak as a public name |
| Sightline | Line of sight to the rows that matter | Sightline Systems (performance monitoring software); SightLine Applications (video) | Avoid: same IT space |
| Periscope | See over the wall without going there | Periscope Data (SQL/BI analytics, now Sisense) | Avoid: same data space |
| Winnow | Separate grain from chaff | winnow, a widely used Rust parser library; Winnow (food-waste AI company) | Avoid: dev-tools clash |
| Sluice | A gate that lets only some of the flow through | Sluice data-pipeline projects (caracal-lynx, Snowplow); Sluice Data | Avoid: data-pipeline clash |
| Loupe | A jeweler's magnifier | Gibraltar Loupe (logging); loupe-php (search engine) | Avoid |
| Spyglass | Look far, see a little | Spyglass search projects on GitHub; the 1990s Spyglass browser | Avoid |

## Decision

RANGEFINDER (recommended, and chosen by the owner), with "index-assisted selection" underneath.

- It keeps the Parallax idea (several views, one answer) and names the result: a precise range of rows.
- It is not tied to indexes, bitmaps or zones, so it still fits when OR/NOT, statistics or a vectorized evaluator arrive.
- It reads well in the report: "Rangefinder: tag CUSTID seek, 3 of 40 blocks read, 112 rows checked".
- Commands do not change. SET OPTIMIZE, SET OPTIMIZE REPORT and EXPLAIN keep their plain names; the name only labels the engine, the report header and the docs.

Runner-up: CROPDUSTER, if Derald wants the tribute to point straight back at Rushmore. It is the same film and a famous scene, and the picture (one fast low pass over the field) fits block skipping. It is more playful and says less about the method.

## Credit (to use in docs, manual and site)

> Rangefinder, x64base's index-assisted selection, follows the Rushmore query optimization technique created by the Fox Software development team led by Dr. David Fulton for FoxPro 2.0 (announced May 20, 1991, Perrysburg, Ohio). Dave Fulton and Eric Christensen designed Rushmore, and Christensen implemented it. Microsoft acquired Fox Software in 1992 and carried Rushmore into Visual FoxPro. No Fox or Microsoft code or text is used.

Name story: the Rushmore name is usually said to come from the Mount Rushmore climax of Alfred Hitchcock's North by Northwest (1959), and the Hacker's Guide to Visual FoxPro notes the word "rush" in it. I could not confirm the film story in a primary source, so docs should say "as the story is told".

Sources:
- Fox Software FoxPro 2.0 press release, May 20, 1991: https://landley.net/history/mirror/collate/foxpro/pres_rel_foxpro20.htm
- Fox Software original team (Fulton and Christensen designed Rushmore): https://landley.net/history/mirror/collate/foxpro/original_team.htm
- Parallax Inc. trademarks: https://trademarks.justia.com/owners/parallax-inc-2474741
- Parallax Performance Management trademarks: https://trademarks.justia.com/owners/parallax-performance-management-inc-2957017
- Periscope Data (now Sisense): https://www.trustradius.com/products/periscope-data/reviews
- Sightline Systems: https://iotforall.com/author/sightline-systems
- winnow Rust crate: https://docs.rs/winnow
- Sluice data pipeline: https://caracal-lynx.github.io/sluice/
- Loupe (Gibraltar Software): https://onloupe.com/comparisons
