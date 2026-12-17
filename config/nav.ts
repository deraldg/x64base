import { homeCards } from "@/lib/home-cards";

/** One menu entry per home card (derived; see lib/home-cards.ts). */
export const newInX64baseNav: NavItem[] = homeCards.map((c) => ({ label: c.menu_label, href: c.href }));

export type NavItem = { label: string; href: string };

/**
 * The header is split in two because twelve items did not fit and never had.
 *
 * Measured on the live site 2026-08-14, at every desktop width: the twelve
 * links needed 1145px, the logo 131px and the padding 48px, against a header
 * capped at `max-w-6xl` = 1152px. The nav overflowed its container by ~170px,
 * which pushed the DOCUMENT scrollWidth past the viewport, so every page on
 * x64base.com carried a horizontal scrollbar and clipped "Search". Because the
 * cap is fixed, a wider monitor never helped -- this was not a small-screen
 * bug, it was every screen.
 *
 * primaryNav is what a first-time visitor needs to orient: who, what, docs,
 * get it, what it IS, find. Measured ~940px including logo and padding, which
 * fits 1152 with room for another item later.
 *
 * moreNav is everything a returning or deep reader wants. Nothing is deleted
 * and nothing is hidden from the mobile menu, which still lists all twelve.
 *
 * If you add an item here, add it to moreNav unless you have measured that
 * primaryNav still fits. That measurement is the whole reason this file has
 * two lists.
 */
export const primaryNav: NavItem[] = [
  { label: "About", href: "/about" },
  { label: "Products", href: "/products" },
  { label: "LabTalk", href: "/products/labtalk" },
  { label: "Documentation", href: "/docs" },
  { label: "Downloads", href: "/downloads" },
  // RDBMS took Contact's slot on 2026-09-09, on owner request: make it more
  // prominent. This is a SWAP, not an addition, so the measurement this file
  // demands is satisfied without a rendered page: "RDBMS" is five characters
  // where "Contact" was seven, at identical px-2 padding and text-sm, so the
  // bar's requirement went DOWN from the measured 972px, against an lg
  // breakpoint of 1024. A swap that shortens the longest-fitting row cannot
  // overflow a row that already fit. Contact moved to moreNav in exchange;
  // nothing was deleted, and topNav below still lists all thirteen.
  { label: "RDBMS", href: "/docs/engine/rdbms" },
  { label: "Search", href: "/search" }
];

export const moreNav: NavItem[] = [
  { label: "Schemas", href: "/schemas" },
  // ECO: the ecoschema drill-down map. This artifact is GENERATED, not static
  // -- tools/fullstack_docs/ecoschema_map.py in the x64base tree emits it from
  // projects.yaml + proofs.yaml + coordination/aif/*.claim + the intake queue
  // + a scan of the source roots in tools/fullstack_docs/ecoschema_roots.json.
  // DO NOT HAND-EDIT public/eco/index.html: the next generator run reverts you.
  // Since 2026-12-14 this file is the ONLY copy (the engine tree's old
  // docs/maintenance/ECOSCHEMA_MAP_V1.html is a pointer): the generator writes it
  // here directly and stamps the hash of its inputs, and check:freshness
  // (contract eco-page-inputs, authority public/artifacts/eco-authority-v1.json
  // from scripts/derive-eco-authority.mjs) fails when the registries moved on.
  //
  // It is self-contained (one <style>, one <script>, zero external refs), so
  // it needs no build step and cannot break the Next build. Linked as
  // index.html for the same reason as /AI/: a bare directory 404s under
  // `next dev`, which has no DirectoryIndex.
  //
  // Shipped deliberately as the RAW MAP (owner ruling 2026-08-13). A teaching
  // variant -- `edu_eco`, hand-authored prose classed `maintained` wrapping the
  // generated map, with the 4-of-41 registered-proof reading framed rather
  // than bare -- is kept as a possible improvement, not chartered.
  { label: "ECO", href: "/eco/index.html" },
  // Two LMS decks, kept deliberately separate and NOT reconciled (AIF-102).
  //
  //   /lms-proposal/     the received Microsoft Copilot pitch, preserved unchanged
  //                      as prior art. Authored with no repository access; it names
  //                      an "xBridge Protocol" that exists nowhere in the tree.
  //   /lms-architecture/ the local assessment of that pitch, measured against the
  //                      tree, carrying the LabTalk campus registry counts.
  //
  // Both are `static` in the website documentation matrix, and both are report-only:
  // no AIF closeout promotes either to repo authority. Provenance for the pair:
  // docs/maintenance/external_ai_intake/specialty_lms_ecosystem_2026-08-09/
  // Trailing slashes match the rest of the site and avoid a redirect hop.
  { label: "LMS", href: "/lms-proposal/" },
  // The AI views (lanes/runs/proofs/tasks + the maintenance console) are served by
  // the local reports gateway (tools/reports/serve_dynamic_reports.py) at `/AI/`,
  // which also keeps `/reports/` working as a transitional alias. Link index.html
  // directly: a bare directory 404s under `next dev` (no DirectoryIndex), and the
  // static snapshot in `public/reports/` is served the same way when the gateway
  // is not in front.
  { label: "AI", href: "/AI/index.html" },
  { label: "News", href: "/news" },
  // Contact took RDBMS's slot on 2026-09-09. RDBMS was placed here on
  // 2026-09-05 with the note "promote it to primaryNav once someone measures;
  // something may have to leave" -- this is that promotion, and Contact is the
  // something. Contact is the item that loses least by moving: it is one page
  // with no children, it is still in the More menu, still in the mobile list,
  // and still linked from the footer, which RDBMS was not.
  { label: "Contact", href: "/contact" },
  // Workspaces, added 2026-09-09 on owner observation: a major feature with a
  // full documentation page and no navigation entry anywhere -- `workspace`
  // did not occur in this file at all. APPENDED rather than inserted, because
  // topNav below indexes moreNav by position and an insertion would silently
  // renumber the mobile list. It is NOT in primaryNav: this file measures that
  // bar at ~972px against a 1024 breakpoint and requires a fresh measurement
  // for any addition, which a ten-character label does not get for free.
  { label: "Workspaces", href: "/docs/engine/workspaces" },
  // Pinocchio, added 2026-12-13 on owner request ("make pinocchio a menu
  // topic"): the scorecard of x64base against mature systems. APPENDED, for the
  // same reason as Workspaces (topNav indexes moreNav by position). It traces:
  // the page has section-matrix rows and the manual anchors ANCHOR-BENCHMARKS
  // (DEV-35) and ANCHOR-PERFORMANCE; tools/fullstack_docs/website_trace_check.py
  // checks that. The scorecard and the ledger views are sections of that one
  // page; this nav has no submenus, so they are reached from it.
  { label: "Pinocchio", href: "/docs/engine/pinocchio-benchmarks" },
  // Glossary, added 2026-12-14 after the owner asked "where is the glossary": the
  // only route to it was one sidebar entry deep in the Developer section. It
  // points at the generated Vocabulary Index (tools/fullstack_docs/glossary_sync.py
  // emit), not the doctrine page, because the index is the term list a reader
  // wants. APPENDED for the same reason as Workspaces; the More menu is a
  // dropdown, so this does not change the measured width of primaryNav. It
  // traces through the page's section-matrix rows (website_trace_check.py).
  { label: "Glossary", href: "/docs/dev/coined-vocabulary-index" },
  // New in x64base: one entry per home card, DERIVED from public/artifacts/home-cards-v1.json
  // (lib/home-cards.ts), each opening its developer-manual chapter. Not typed here.
  // They go LAST: topNav below picks moreNav items by index, so an entry put
  // in front would shift every one of them (measured on the first draft, 2026-12-17).
  ...newInX64baseNav
];

/**
 * Maintainer-only entries. These are appended to the More menu ONLY under local
 * preview (NEXT_PUBLIC_SITE_VERSION unset), so they never render on the
 * published site.
 *
 * RETRO, added 2026-08-15. Owner: "my private playground until I decide how
 * much of it goes into labtalk and dottalkpp." It is intended to hold emulator
 * payloads and captures of vintage operating systems, and the redistribution
 * rights on ROMs and BIOS images are unsettled -- Commodore KERNAL, Amiga
 * Kickstart, PS2 and Xbox BIOS are all proprietary. So this leaking is a
 * licensing exposure, not an untidy page, on a project that publishes under
 * GPL-3.0 and says so on its front door.
 *
 * Hiding the link is the WEAKEST of the three layers and must never be the only
 * one: a hidden link still builds a reachable route. The other two are
 * LOCAL_ONLY_DIRS in scripts/strip-local-only-output.mjs (deletes it from every
 * build output) and the refusal in scripts/publish-github-pages.mjs (aborts the
 * publish if it survived anyway). Same shape as /reports, which has been
 * local-only since it was written.
 */
export const localOnlyNav: NavItem[] = [
  { label: "RETRO", href: "/retro" },
  { label: "LAB", href: "/lab" }
];

/** Every item, in the original order. The mobile menu shows all of these. */
export const topNav: NavItem[] = [
  primaryNav[0], primaryNav[1], primaryNav[2], primaryNav[3],
  moreNav[0], moreNav[1], moreNav[2],
  primaryNav[4],
  // These two read across the arrays deliberately. The 2026-09-09 swap moved
  // RDBMS into primaryNav[5] and Contact into moreNav[5]; reading them in this
  // order keeps the MOBILE list byte-identical to what it rendered before the
  // swap (... AI, News, RDBMS, Contact, Search). The swap is a desktop-header
  // change only, which is what was asked for.
  moreNav[3], moreNav[4], primaryNav[5],
  // Workspaces sits beside RDBMS deliberately: both are engine-capability
  // pages rather than site sections, and a reader who wants one usually wants
  // the other. Everything after it keeps its previous relative order.
  moreNav[6], moreNav[7], moreNav[8],
  moreNav[5], primaryNav[6],
  ...newInX64baseNav
];
