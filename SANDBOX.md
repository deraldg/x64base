# Sandbox: streamlined site structure

This branch (`sandbox/site-streamline`) is going to be the new x64base.com, and
all new web work goes here (owner, 2026-12-30 PT). It is never published from
this folder: `scripts/publish-github-pages.mjs` refuses every branch but the
site branch.

The order (owner, 2026-12-30 PT): the current site is backed up and retired, the
sandbox takes its place in `D:\dev\x64base-site`, and it goes to production when
the owner is satisfied with it. When the move happens, and how, is not decided:
ask the owner. The recommended way is one reviewed pull request from this branch
into the site branch. The full rule is in the engine tree's `AI_PORTAL.md`.

Run it beside the real preview, on its own port:

    npm ci
    npx next dev -p 3010

Then open http://localhost:3010/ for the new cover and menus.

## Stage 1: menus built from one list

| File | What it is |
| --- | --- |
| `config/site-map.json` | The one list: each page's door, shelf, order and menu label, and the pages kept out of the menu with the reason. |
| `lib/site-map.ts` | Reads the list, grows the shelves that follow a folder or the sample company registry, and stops the build when a page has no place, is listed twice, or does not exist. |
| `components/SiteSidebar.tsx` | The left column: six doors, only the current door and shelf open. |
| `components/Navbar.tsx` | Top menu: the six doors plus Search. |
| `app/sandbox/door/[door]/page.tsx` | One landing page per door, built from the list. |
| `app/docs/[...slug]/page.tsx` | Uses the new left column; breadcrumbs and previous/next follow the list. |
| `app/layout.tsx` | The sandbox banner. |

No page text and no page address is changed. `config/sidebars.ts` and
`config/nav.ts` are untouched and are used only by the comparison page.

To add a page to the menu, add one line to `config/site-map.json`. Pages under
a sample company's folder or `docs/labtalk/stem` place themselves.

## Cover page, pictures and diagrams

| File | What it is |
| --- | --- |
| `app/page.tsx` | The new cover, built from the mission and from lists. The old cover and the old-and-new comparison page were removed on 2026-12-29 at the owner's request; the old site is the site branch itself. |
| `config/site-map.json` (`picture`) | Each door's picture, with its alt text and kind. The start of one picture list. |
| `lib/diagram-frame.ts` | The one size rule for diagrams: label text never under 11 px; wider than the column, the diagram scrolls in its own white frame. Measured from each SVG at build. Applied on documentation and product pages. |
| `app/globals.css` (`.diagram-frame`) | The frame. |

## Rebuilt from the mission (third pass)

The first doors were sorted by topic and counts. These follow what the site
says it is for (`content/about/mission-vision.mdx`, `products/suite.mdx`,
`docs/engine/pinocchio-benchmarks.mdx`, the storyboard): Start, Engine,
DotTalk++, Suite, Proof, Campus, How it is built, Reference. Each door page
quotes the site. The cover (`/sandbox/cover`) leads with the public identity,
the three journeys, the storyboard, the suite and what has been measured.

`npm run check:anchors` (after a build) checks every link to a heading on
another site page or in the developer manual; with
`--anchor-map <engine tree>/docs/manuals/anchors/manual_generation_anchor_map_v1.csv`
it also checks every site page the manual cites. Both must stay at zero broken
through every move or merge.

## The storyboard page, built from a list

`/docs/labtalk/cases-storyboard` shows the seven lessons that hand one pay run
from punch cards to an AI. Nobody types them on the site.

| File | What it is |
| --- | --- |
| engine tree, `labtalk/registries/storyboard_chain_v1.json` | The list: each stop's lesson, scene, trap and the lines it really printed. Its test fails when a lesson of the chain is missing from it. |
| `scripts/sync-cases-storyboard.mjs` | Makes one page for each lesson under `docs/labtalk/cases-storyboard/`. |
| `scripts/derive-storyboard-authority.mjs` | Makes `public/artifacts/storyboard-chain-v1.json`. Run it after the sync. |
| `components/StoryboardChain.tsx` | Draws the chain where the page says `{{STORYBOARD}}`. |
| `config/site-map.json` (`pay-run`) | The shelf, filled from the same list and in its order. |

All older headings of the page are kept, so the links other pages and the
manual make to them still work.

## Starting the preview

`npm run sandbox` clears the preview's saved cache (`.next`) and starts it on port 3010.
Use it after every `git pull`: a cache left from an older commit makes the preview answer
404 for pages that exist (seen 2026-12-28).

## The manual's age

`npm run check:manual-age` (also part of `npm run build`) says how many days old the served
developer manual is and whether the command count drawn in the Command Reference Harvest
figure matches the command catalog. It reports and does not fail: both are regenerated in
the engine tree. `--strict` makes it fail.

## Facts: one home per number

A page writes `{{FACT:specs.registered}}` and the build puts the measured value in, so the
number cannot go stale on one page and not on another. `config/site-facts.json` says where
each value is: always a file a tool wrote. `npm run facts` prints them all. A misspelled
marker, or a fact with no value, stops the build. In a `.tsx` page, call
`fact("manual.parts")` from `scripts/lib/site-facts.mjs`. The freshness check reads pages
with the markers filled in. Numbers that describe a dated run stay typed, because they are
history.

## Lesson lists, from the registry

`{{LESSONS:student}}` and `{{LESSONS:career}}` draw the lists from
`public/artifacts/lessons-v1.json`. After a lesson is added or changed in the engine tree:
`npm run derive:lessons -- --engine <engine tree>`. A lesson that has a page here links to
it; any other links to its text on GitHub.

## SET options and the development queue, from the source

`{{SET:<group>}}` draws the forms of a group of SET options (`config/set-groups.json`)
from the engine's own usage blocks. Derive with
`npm run derive:set -- --engine <tree>`. The words about an option are written by
hand, and the build names any option that no page explains.

`{{QUEUE:doing|open|parked|projects|flush}}` draws the Current Tasks page from
`coordination/DEV_QUEUE.csv` and the project registry
(`npm run derive:dev-queue -- --engine <tree>`). Titles about our own machines are
counted and not named.

The matrix page's "Last change" column comes from this repository's history when
the site is built (`lib/page-dates.ts`).

## Door pictures and enlarging

- A door's illustration fills the column edge to edge; a screenshot is shown whole; a diagram keeps
  its white frame and is fitted to the column, never scrolled or cut off.
- `node scripts/sandbox-door-diagrams.mjs` draws the Start door's map of the eight doors (from
  `config/site-map.json`) and the chain on "How it is built". Re-run it after the doors change.
- `components/Enlarge.tsx` shows a picture large over the page when it is clicked (the storyboard
  panels on the cover). Use it where the reader needs to read the picture and the card already
  has a link of its own.
- `node scripts/check-door-quotes.mjs` (part of `npm run build`) fails when a door's "in the site's
  own words" sentence is not on a content page word for word.

## Diagrams: whole in the page, large in the viewer

Every diagram is shown whole in the text column, never cut off or scrolled inside a frame. A click
opens `components/DiagramViewer.tsx` (mounted once in `app/layout.tsx`), where it can be dragged,
zoomed and read. A diagram whose labels are under 11 px in the column says "Overview" under it.
Thirty of 63 diagram files are in that state; the lasting fix for those is a redraw, as was done
for the schema modules.

## Redrawn diagrams

Derald, 2026-12-28: "modest but readable if possible , and expandable". A diagram is shown no wider
than the column and no taller than 1,400 px, readable at that size where it can be, and always opens
in the viewer. `node scripts/sandbox-redraw-diagrams.mjs` redraws ten Mermaid drawings from their own
`.mmd` sources into `public/images/redrawn/` (upright, 14 px labels, lines routed around boxes). The
Mermaid originals stay in place and their provenance is unchanged; the pages point at the redrawn
files. Four dense drawings were tried and left as Mermaid (named in the script).

### Overview plus parts

Six drawings have too many boxes and lines to read at page width however they are laid out. The same
program (`SPLIT` in `scripts/sandbox-redraw-diagrams.mjs`) draws each as an overview and one drawing
per part, from the same source; a box that belongs to another part has a dashed outline. Only the
part titles are written by hand. `diagrams/redrawn-parts.json` lists the files. The whole drawing
stays behind a link on each page.

## The matrix page is folded

`lib/fold-long.ts` folds the website matrix page's dated records and its tables of more than 20
rows (116,000 px tall before, 16,000 after). Headings and anchors are unchanged; a link into a
folded part opens it (`components/DiagramViewer.tsx`). A generator's `{/* ...:begin */}` marker is
removed from every compiled page, since the pages are compiled as Markdown and it showed as text.

## The application map

`/products/application-map` (Derald, 2026-12-31: "put this in the website sandbox", "anchor it to the
manual too") charts our applications by area of use, and outside programs by how they connect. The
marks are typed in `config/application-map.json`, each with what it rests on; change `as_of` and the
page's date when they are checked again. `components/ApplicationMap.tsx` only draws them. Each
application links to its manual chapter, and the manual's anchor map names the page as
`ANCHOR-APPLICATION-MAP`.
