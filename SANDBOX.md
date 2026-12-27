# Sandbox: streamlined site structure

This branch (`sandbox/site-streamline`) is a sandbox. It is never merged and
never published: `scripts/publish-github-pages.mjs` refuses every branch but
the site branch. Accepted stages are re-cut as small pull requests against the
site branch.

Run it beside the real preview, on its own port:

    npm ci
    npx next dev -p 3010

Then open http://localhost:3010/sandbox/ for the old and new menus side by side.

## Stage 1: menus built from one list

| File | What it is |
| --- | --- |
| `config/site-map.json` | The one list: each page's door, shelf, order and menu label, and the pages kept out of the menu with the reason. |
| `lib/site-map.ts` | Reads the list, grows the shelves that follow a folder or the sample company registry, and stops the build when a page has no place, is listed twice, or does not exist. |
| `components/SiteSidebar.tsx` | The left column: six doors, only the current door and shelf open. |
| `components/Navbar.tsx` | Top menu: the six doors plus Search. |
| `app/sandbox/door/[door]/page.tsx` | One landing page per door, built from the list. |
| `app/sandbox/page.tsx` | Old and new menus side by side, with counts. |
| `app/docs/[...slug]/page.tsx` | Uses the new left column; breadcrumbs and previous/next follow the list. |
| `app/layout.tsx` | The sandbox banner. |

No page text and no page address is changed. `config/sidebars.ts` and
`config/nav.ts` are untouched and are used only by the comparison page.

To add a page to the menu, add one line to `config/site-map.json`. Pages under
a sample company's folder or `docs/labtalk/stem` place themselves.

## Cover page, pictures and diagrams

| File | What it is |
| --- | --- |
| `app/sandbox/cover/page.tsx` | A shorter cover page built only from lists: the six doors with a picture each, the sample companies, the storyboard panels and the "new" cards. The real cover (`app/page.tsx`) is unchanged. |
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
