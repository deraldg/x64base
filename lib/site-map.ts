import fs from "node:fs";
import path from "node:path";
import siteMap from "@/config/site-map.json";
import { sampleCompanies } from "@/lib/sample-companies";
import { storyboardChain } from "@/lib/storyboard-chain";

/**
 * SANDBOX (branch sandbox/site-streamline). The one list of where every page
 * sits, and everything that is built from it.
 *
 * config/site-map.json gives each page a door, a shelf, an order and a menu
 * label. The left column (components/SiteSidebar.tsx), the top menu
 * (components/Navbar.tsx) and the door pages (app/sandbox/door/[door]) read
 * this module and nothing else, so a link is typed once.
 *
 * Two kinds of shelf grow by themselves:
 *   "prefix": "/docs/labtalk/stem"   every page under that address, index first
 *   "from": "sample-companies"       one link per company card, plus one shelf
 *                                    per company holding its own pages
 * so a new lesson of a company, or a new company in the registry, needs no
 * edit here. Any other new page stops the build (assertSiteMap below) until it
 * is given a place or listed as hidden with a reason.
 */

/** `also`: a second link to a page whose place is on another shelf. */
export type MapPage = { href: string; label: string; description?: string; also?: boolean };
export type MapShelf = { id: string; label: string; pages: MapPage[]; grows?: string };
export type MapPicture = { src: string; alt: string; kind: string };
export type MapDoor = { id: string; label: string; blurb: string; mission?: string; href: string; picture?: MapPicture; shelves: MapShelf[] };

type RawPage = { href: string; label?: string; description?: string; also?: boolean };
type RawShelf = { id: string; label: string; pages?: RawPage[]; prefix?: string; from?: string };

const CONTENT = path.join(/*turbopackIgnore: true*/ process.cwd(), "content");

function frontmatter(route: string): { title?: string; description?: string } {
  const rel = route.replace(/^\//, "");
  for (const file of [path.join(CONTENT, `${rel}.mdx`), path.join(CONTENT, rel, "index.mdx")]) {
    if (!fs.existsSync(file)) continue;
    const head = fs.readFileSync(file, "utf8").match(/^---\r?\n([\s\S]*?)\r?\n---/);
    if (!head) return {};
    const pick = (key: string) => {
      const m = head[1].match(new RegExp(`^${key}:\\s*(.*)$`, "m"));
      return m ? m[1].trim().replace(/^["']|["']$/g, "") : undefined;
    };
    return { title: pick("title"), description: pick("description") };
  }
  return {};
}

/** Every content page as a route, e.g. /docs/engine/workspaces. */
export function contentRoutes(): string[] {
  const out: string[] = [];
  const walk = (dir: string) => {
    for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, e.name);
      if (e.isDirectory()) walk(full);
      else if (e.name.endsWith(".mdx")) {
        const rel = path.relative(CONTENT, full).replace(/\\/g, "/").replace(/\.mdx$/, "");
        out.push("/" + rel.replace(/\/index$/, ""));
      }
    }
  };
  walk(CONTENT);
  return out.sort();
}

function page(raw: RawPage): MapPage {
  const fm = frontmatter(raw.href.split("#")[0]);
  return { href: raw.href, label: raw.label ?? fm.title ?? raw.href, description: raw.description ?? fm.description, ...(raw.also ? { also: true } : {}) };
}

function underPrefix(prefix: string, dropLead?: string): MapPage[] {
  const routes = contentRoutes().filter((r) => r === prefix || r.startsWith(prefix + "/"));
  routes.sort((a, b) => (a === prefix ? -1 : b === prefix ? 1 : a.localeCompare(b)));
  return routes.map((href) => {
    const fm = frontmatter(href);
    let label = fm.title ?? href;
    if (dropLead && label.startsWith(dropLead + ": ")) label = label.slice(dropLead.length + 2);
    return { href, label, description: fm.description };
  });
}

function expand(shelf: RawShelf): MapShelf[] {
  if (shelf.prefix) {
    return [{ id: shelf.id, label: shelf.label, pages: underPrefix(shelf.prefix), grows: `every page under ${shelf.prefix}` }];
  }
  if (shelf.from === "sample-companies") {
    const first: MapShelf = {
      id: shelf.id,
      label: shelf.label,
      grows: "the sample company registry",
      pages: sampleCompanies.map((c) => ({ href: c.href, label: c.name, description: c.hook }))
    };
    const own = sampleCompanies
      .filter((c) => c.href.startsWith("/docs/"))
      .map((c) => ({
        id: `${shelf.id}-${c.id}`,
        label: c.name,
        grows: `every page under ${c.href}`,
        pages: underPrefix(c.href, c.name)
      }));
    return [first, ...own];
  }
  if (shelf.from === "storyboard-chain") {
    return [{
      id: shelf.id,
      label: shelf.label,
      grows: "the storyboard chain registry",
      pages: storyboardChain.stops.map((s) => ({ href: s.href, label: s.title, description: s.scene }))
    }];
  }
  return [{ id: shelf.id, label: shelf.label, pages: (shelf.pages ?? []).map(page) }];
}

let cached: MapDoor[] | null = null;

export function doors(): MapDoor[] {
  if (cached) return cached;
  cached = (siteMap.doors as { id: string; label: string; blurb: string; mission?: string; picture?: MapPicture; shelves: RawShelf[] }[]).map((d) => ({
    id: d.id,
    label: d.label,
    blurb: d.blurb,
    mission: d.mission,
    picture: d.picture,
    href: `/sandbox/door/${d.id}`,
    shelves: d.shelves.flatMap(expand)
  }));
  return cached;
}

export function door(id: string): MapDoor | undefined {
  return doors().find((d) => d.id === id);
}

const norm = (href: string) => href.replace(/\/+$/, "") || "/";

/** Where a page sits: its door and shelf, or null when it has no place. */
export function placeOf(href: string): { door: MapDoor; shelf: MapShelf } | null {
  const want = norm(href);
  for (const d of doors()) for (const s of d.shelves) if (s.pages.some((p) => !p.also && norm(p.href) === want)) return { door: d, shelf: s };
  return null;
}

/** Every placed page once, in menu order: used for the previous and next links. */
export function reading(): MapPage[] {
  const seen = new Set<string>();
  const out: MapPage[] = [];
  for (const d of doors()) for (const s of d.shelves) for (const p of s.pages) {
    if (p.also || seen.has(p.href)) continue;
    seen.add(p.href);
    out.push(p);
  }
  return out;
}

export type MapReport = {
  contentPages: number;
  placed: number;
  hidden: { href: string; why: string }[];
  unplaced: string[];
  twice: string[];
  missing: string[];
  links: number;
};

/** The check: every content page has one place, or is hidden with a reason. */
export function report(): MapReport {
  const routes = contentRoutes();
  const count = new Map<string, number>();
  let links = 0;
  const also: string[] = [];
  for (const d of doors()) for (const s of d.shelves) for (const p of s.pages) {
    // A company card points at a page that has its own place (the company's
    // shelf, or Schemas for a database-only company), so cards are not places.
    if (s.grows === "the sample company registry") continue;
    links += 1;
    if (p.also) {
      also.push(p.href.split("#")[0]);
      continue;
    }
    count.set(p.href, (count.get(p.href) ?? 0) + 1);
  }
  const hiddenExact = new Map((siteMap.hidden as { href: string; why: string }[]).map((h) => [h.href, h.why]));
  const prefixes = siteMap.hidden_prefixes as { prefix: string; why: string }[];
  const hidden: { href: string; why: string }[] = [];
  const unplaced: string[] = [];
  for (const r of routes) {
    if (count.has(r)) continue;
    const why = hiddenExact.get(r) ?? prefixes.find((p) => r.startsWith(p.prefix))?.why;
    if (why) hidden.push({ href: r, why });
    else unplaced.push(r);
  }
  const isRoute = (href: string) => {
    if (routes.includes(href)) return true;
    const rel = href.replace(/^\//, "").split("#")[0];
    return (
      fs.existsSync(path.join(/*turbopackIgnore: true*/ process.cwd(), "app", rel, "page.tsx")) ||
      fs.existsSync(path.join(/*turbopackIgnore: true*/ process.cwd(), "public", rel))
    );
  };
  return {
    contentPages: routes.length,
    placed: routes.filter((r) => count.has(r)).length,
    hidden,
    unplaced,
    twice: [...count].filter(([, n]) => n > 1).map(([h]) => h),
    missing: [...count.keys(), ...also].filter((h) => !isRoute(h)),
    links
  };
}

/** Stops the build when the list and the pages disagree. Called by the docs route. */
export function assertSiteMap(): void {
  const r = report();
  const faults = [
    ...r.unplaced.map((h) => `no place and not hidden: ${h}`),
    ...r.twice.map((h) => `listed twice: ${h}`),
    ...r.missing.map((h) => `listed but no such page: ${h}`)
  ];
  if (faults.length) {
    throw new Error(`config/site-map.json does not match the site:\n  ${faults.join("\n  ")}`);
  }
}
