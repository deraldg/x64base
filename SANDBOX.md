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
