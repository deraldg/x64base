/**
 * Integrity of public/artifacts/website-section-matrix-v1.json, checked at build.
 *
 *   node scripts/check-section-matrix-artifact.mjs
 *
 * The artifact is a carried copy of the engine tree's
 * tools/fullstack_docs/website_section_matrix_v1.csv at the commit it stamps
 * (see derive-section-matrix-authority.mjs). A Next build cannot reach the
 * engine tree, so this script proves the next best thing, from the site alone:
 *
 *   1. ROWS ARE THE STAMPED CSV. The rows are re-serialised exactly as Python's
 *      csv module wrote them and hashed; the hash must equal source_sha256_lf,
 *      which the generator took over the engine file's bytes. A hand edit to
 *      any value fails here. Comparing against the engine itself is the engine
 *      side's job: tools/staging/check_site_artifacts.py runs the generator by
 *      glob, and `npm run check:section-matrix -- --engine <tree>` does it here.
 *   2. THE TOTALS ARE THE ROWS. Every count the page prints is recounted.
 *   3. EVERY ROUTE IS A PAGE. Each page row names content/<route>.mdx, a static
 *      app/<route>/page.tsx on disk, or a page a site artifact lists under an
 *      app/<x>/[segment]/page.tsx (GENERATED below), and every published page of
 *      any kind has a row. Anchors are the engine
 *      gate's job (section_inventory, with the site's own slugger rules).
 */

import crypto from "node:crypto";
import fs from "node:fs";
import path from "node:path";

const ROOT = process.cwd();
const ART = path.join(ROOT, "public", "artifacts", "website-section-matrix-v1.json");
const LOCAL_ONLY = new Set(["reports", "retro", "lab", "portal"]);
const PRIVATE = new Set(["portal/overview", "portal/schemas"]);

const fail = (msg) => {
  console.error(`section-matrix-artifact: FAIL -- ${msg}`);
  process.exit(1);
};

if (!fs.existsSync(ART)) fail(`${path.relative(ROOT, ART)} is missing`);
const doc = JSON.parse(fs.readFileSync(ART, "utf8"));
const { columns, rows, totals } = doc;

// 1. Re-serialise as csv.DictWriter(lineterminator="\n", QUOTE_MINIMAL).
const quote = (v) => (/[",\r\n]/.test(v) ? `"${v.replace(/"/g, '""')}"` : v);
const csv = [columns, ...rows].map((r) => r.map(quote).join(",")).join("\n") + "\n";
const sha = crypto.createHash("sha256").update(csv, "utf8").digest("hex");
if (sha !== doc.source_sha256_lf) {
  fail(`rows do not reproduce the stamped CSV (sha256 ${sha.slice(0, 12)} != ` +
    `${String(doc.source_sha256_lf).slice(0, 12)}). Re-derive; never hand-edit.`);
}

// 2. Totals.
const c = Object.fromEntries(columns.map((k, i) => [k, i]));
const pages = rows.filter((r) => r[c.level] === "0");
if (totals.rows !== rows.length || totals.pages !== pages.length ||
    totals.sections !== rows.length - pages.length) {
  fail("totals do not match the rows");
}
let gridSum = 0;
for (const [kind, byUpdate] of Object.entries(totals.by_kind_and_update)) {
  for (const [by, n] of Object.entries(byUpdate)) {
    const counted = rows.filter((r) => r[c.content_kind] === kind && r[c.update_by] === by).length;
    if (counted !== n) fail(`grid ${kind}/${by} says ${n}, rows say ${counted}`);
    gridSum += n;
  }
}
if (gridSum !== rows.length) fail("a row has a content_kind or update_by outside the grid");
const uns = pages.filter((r) => r[c.source_of_record].startsWith("UNSOURCED")).map((r) => r[c.route]);
if (JSON.stringify(uns) !== JSON.stringify(doc.unsourced_pages)) fail("unsourced list does not match the rows");

// 3. Routes against content/.
const content = path.join(ROOT, "content");
const published = new Set();
const walk = (dir) => {
  for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
    const p = path.join(dir, e.name);
    if (e.isDirectory()) walk(p);
    else if (e.name.endsWith(".mdx")) {
      const route = path.relative(content, p).split(path.sep).join("/").slice(0, -4);
      if (!LOCAL_ONLY.has(route.split("/")[0]) && !PRIVATE.has(route)) published.add(route);
    }
  }
};
walk(content);
// Pages written as code (app/**/page.tsx with no [dynamic] segment) are rows too,
// one page row each (engine side: the manifest's app_routes, added 2026-12-10).
// app/page.tsx is the home page, route "/". (group) segments are not in the URL.
const app = path.join(ROOT, "app");
const walkApp = (dir) => {
  for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
    const p = path.join(dir, e.name);
    if (e.isDirectory()) {
      if (!e.name.startsWith("[")) walkApp(p);
    } else if (e.name === "page.tsx") {
      const parts = path.relative(app, dir).split(path.sep).filter((s) => s && !(s.startsWith("(") && s.endsWith(")")));
      const route = parts.length ? parts.join("/") : "/";
      if (!LOCAL_ONLY.has(parts[0] ?? "") && !PRIVATE.has(route)) published.add(route);
    }
  }
};
if (fs.existsSync(app)) walkApp(app);
// Pages under a [segment] that a site artifact lists, one page row each (engine
// side: the manifest's generated_routes, DQ-0040 2026-12-16). Keep in step with
// tools/fullstack_docs/website_content_manifest.yaml.
const GENERATED = [
  { template: "schemas/[family]", artifact: "public/artifacts/schema-catalog-v1.json", list: "families", key: "slug" }
];
for (const g of GENERATED) {
  if (!fs.existsSync(path.join(app, ...g.template.split("/"), "page.tsx"))) continue;
  const file = path.join(ROOT, ...g.artifact.split("/"));
  if (!fs.existsSync(file)) fail(`${g.artifact} is missing (it lists the ${g.template} pages)`);
  const seg = g.template.match(/\[(\w+)\]/)[0];
  for (const item of JSON.parse(fs.readFileSync(file, "utf8"))[g.list] ?? []) {
    published.add(g.template.replace(seg, String(item[g.key])));
  }
}
// Generated HTML staged into public/ (the /AI/ snapshot pages), one page row
// each, route = the file path (engine side: the manifest's staged_reports,
// DQ-0043 2026-12-16, owner "normalize"). Keep in step with
// tools/fullstack_docs/website_content_manifest.yaml.
const STAGED_DIRS = ["AI"];
for (const dir of STAGED_DIRS) {
  const abs = path.join(ROOT, "public", dir);
  if (!fs.existsSync(abs)) continue;
  for (const e of fs.readdirSync(abs, { withFileTypes: true })) {
    if (e.isFile() && e.name.endsWith(".html")) published.add(`${dir}/${e.name}`);
  }
}
const matrixRoutes = new Set(pages.map((r) => r[c.route]));
const gone = [...matrixRoutes].filter((r) => !published.has(r));
const missing = [...published].filter((r) => !matrixRoutes.has(r));
if (gone.length) fail(`matrix names pages that are not published: ${gone.join(", ")}`);
if (missing.length) {
  fail(`published pages missing from the matrix: ${missing.join(", ")}. ` +
    "Classify them in the engine tree's page manifest, regenerate, re-derive.");
}

// 4. The page still asks for the table. The docs route swaps this marker for
// the rendered matrix; without it the build would succeed and render nothing.
const PAGE = path.join(content, "docs", "dev", "website-documentation-matrix.mdx");
const marker = /^\{\{SECTION_MATRIX\}\}$/m;
if (!marker.test(fs.readFileSync(PAGE, "utf8"))) {
  fail(`${path.relative(ROOT, PAGE)} lost its {{SECTION_MATRIX}} marker line`);
}

console.log(
  `section-matrix-artifact: PASS -- ${rows.length} rows (${pages.length} pages) reproduce ` +
    `the CSV stamped at engine ${doc.engine.commit_short}; totals and routes agree.`
);
