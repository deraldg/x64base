// SANDBOX. Checks the anchors the website shares with the manual and with itself,
// on the BUILT site (run after `npm run build`):
//
//   1. every link from a site page to a heading (#anchor) of another site page,
//      or of the developer manual, lands on an id that exists there;
//   2. with --anchor-map <manual_generation_anchor_map_v1.csv> (engine tree),
//      every site page the manual's anchor map cites as evidence still exists.
//
// Moving or merging a page must leave both at zero. Exit 1 when anything is broken.
//
//   node scripts/check-shared-anchors.mjs [--anchor-map <csv>]
import fs from "node:fs";
import path from "node:path";

const OUT = path.join(process.cwd(), "out");
if (!fs.existsSync(OUT)) {
  console.error("check-shared-anchors: no out/ folder. Run `npm run build` first.");
  process.exit(2);
}

const htmlFiles = [];
(function walk(dir) {
  for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, e.name);
    if (e.isDirectory()) {
      if (e.name !== "pagefind" && e.name !== "_next") walk(full);
    } else if (e.name.endsWith(".html")) htmlFiles.push(full);
  }
})(OUT);

const idsOf = new Map();
function ids(file) {
  if (!idsOf.has(file)) {
    const html = fs.existsSync(file) ? fs.readFileSync(file, "utf8") : null;
    idsOf.set(file, html === null ? null : new Set([...html.matchAll(/\sid="([^"]+)"/g)].map((m) => m[1])));
  }
  return idsOf.get(file);
}

function target(href) {
  const [p, hash] = href.split("#");
  const clean = p.split("?")[0];
  const file = clean.endsWith(".html") ? path.join(OUT, clean) : path.join(OUT, clean, "index.html");
  return { file, hash: decodeURIComponent(hash) };
}

let checked = 0;
let toManual = 0;
const broken = [];
for (const file of htmlFiles) {
  const rel = "/" + path.relative(OUT, file).replace(/\\/g, "/");
  // The manual and other carried artifacts link inside themselves; only site pages are checked.
  if (rel.startsWith("/downloads/") || rel.startsWith("/AI/") || rel.startsWith("/eco/")) continue;
  const html = fs.readFileSync(file, "utf8");
  for (const m of html.matchAll(/href="(\/[^"#]*#[^"]+)"/g)) {
    const href = m[1].replace(/&amp;/g, "&");
    const t = target(href);
    const found = ids(t.file);
    checked += 1;
    if (href.includes("developer-manual-latest.html#")) toManual += 1;
    if (found === null) broken.push(`${rel}: ${href} (no such page)`);
    else if (!found.has(t.hash)) broken.push(`${rel}: ${href} (no such heading)`);
  }
}

const mapArg = process.argv.indexOf("--anchor-map");
let cited = 0;
if (mapArg > 0) {
  const csv = fs.readFileSync(process.argv[mapArg + 1], "utf8");
  for (const m of csv.matchAll(/x64base-site\/((?:content|app)\/[^;",\s]+)/g)) {
    cited += 1;
    // content/portal is a local-only folder that is not in the repository.
    if (m[1].startsWith("content/portal/")) continue;
    if (!fs.existsSync(path.join(process.cwd(), m[1]))) broken.push(`manual anchor map cites a missing site page: ${m[1]}`);
  }
}

const unique = [...new Set(broken)];
console.log(
  `check-shared-anchors: ${checked} links to a heading checked (${toManual} into the developer manual)` +
    (mapArg > 0 ? `, ${cited} site pages cited by the manual's anchor map` : "") +
    `; ${unique.length} broken.`
);
for (const b of unique) console.log("  " + b);
process.exit(unique.length ? 1 : 0);
