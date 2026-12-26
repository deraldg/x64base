/**
 * Carry the Oregon Rain Forest teaching company from the ENGINE TREE to the site.
 *
 *   node scripts/sync-oregon-rain-forest.mjs --engine <path-to-engine-tree>
 *   node scripts/sync-oregon-rain-forest.mjs --engine <path> --check
 *
 * Two kinds of output, and neither is edited by hand here:
 *
 *   public/labtalk/oregon-rain-forest/   the PSAP screens, the sales catalog and
 *                                        the drawings, copied byte for byte
 *   content/docs/labtalk/oregon-rain-forest/*.mdx
 *                                        the lessons and the company's own pages,
 *                                        with links pointed at the site
 *
 * The hub, content/docs/labtalk/oregon-rain-forest.mdx, is NOT made here. It is
 * hand-written ("maintained" in the website documentation matrix).
 *
 * A link in a source page that this script has no site page for goes to the same
 * file on GitHub. A link to a file that does not exist in the engine tree stops
 * the run. --check writes nothing and exits 1 if the site is behind the tree.
 */
import fs from "node:fs";
import path from "node:path";
import { resolveEngine } from "./lib/engine-facts.mjs";

const TOOL = "sync-oregon-rain-forest";
const args = process.argv.slice(2);
const CHECK = args.includes("--check");
const engine = resolveEngine(args, TOOL);

const ORF = "dottalkpp/data/systems/oregon_rain_forest";
const LESSONS = "labtalk/lessons/student";
const ROUTE = "/docs/labtalk/oregon-rain-forest";
const STATIC = "/labtalk/oregon-rain-forest";
const GITHUB = "https://github.com/deraldg/x64base/blob/development";

const BUNDLE = [
  "screens/index.html", "screens/screens.css", "screens/app.js",
  "screens/data.js", "screens/models.js", "screens/scene.js",
  "catalog/index.html", "catalog/catalog.css", "catalog/fonts/", "catalog/images/",
  "diagrams/index.html"
];

const PAGES = [
  { src: `${LESSONS}/build_boats_run_a_company_v0.md`, slug: "build-boats-run-a-company",
    title: "Build Boats, Run a Company",
    description: "A draft learning module: ten stops through one small fictional boat company, from its story to its books." },
  { src: `${LESSONS}/what_should_we_charge_v0.md`, slug: "what-should-we-charge",
    title: "What Should We Charge?",
    description: "A draft lesson on price, cost and margin: set the price of a boat trailer, then see what a year does with it." },
  { src: `${LESSONS}/who_holds_up_the_boats_v0.md`, slug: "who-holds-up-the-boats",
    title: "Who Holds Up the Boats?",
    description: "A draft lesson on cause and coincidence: 31 of 172 boat orders left late, and the first explanation was wrong." },
  { src: `${ORF}/BUILD_SHEETS.md`, slug: "build-sheets",
    title: "Oregon Rain Forest: Build Sheets",
    description: "Each boat's parts, stock and build steps, and the places in the shop that do the work." },
  { src: `${ORF}/PEOPLE.md`, slug: "people-and-pay",
    title: "Oregon Rain Forest: People and Pay",
    description: "Who works at the fictional boat company, and how an hour of work becomes pay." },
  { src: `${ORF}/BOOKS.md`, slug: "books",
    title: "Oregon Rain Forest: The Books for 2025",
    description: "Profit and loss, balance sheet, cash by month and trial balance for one invented business year." },
  { src: `${ORF}/SAP_NAMES.md`, slug: "names",
    title: "Oregon Rain Forest: Our Names and SAP's",
    description: "What each of the company's plainly named tables is called in SAP S/4HANA." }
];

const siteFor = new Map(PAGES.map((p) => [p.src, `${ROUTE}/${p.slug}/`]));
siteFor.set(`${ORF}/README.md`, `${ROUTE}/`);
for (const kind of ["screens", "catalog", "diagrams"]) {
  siteFor.set(`${ORF}/${kind}/index.html`, `${STATIC}/${kind}/index.html`);
}

function relink(text, src) {
  // Fenced and indented code is shown as it is; links are only made in prose.
  let fenced = false;
  return text.split("\n").map((line) => {
    if (/^\s*```/.test(line)) fenced = !fenced;
    if (fenced || /^ {4}/.test(line)) return line;
    return line.replace(/\]\(([^)\s]+)\)/g, (whole, href) => {
      if (/^(https?:|#|\/)/.test(href)) return whole;
      const [file, hash] = href.split("#");
      const target = path.posix.normalize(path.posix.join(path.posix.dirname(src), file));
      if (!fs.existsSync(path.join(engine, target))) {
        console.error(`${TOOL}: ${src} links to ${target}, which is not in the engine tree`);
        process.exit(2);
      }
      return `](${siteFor.get(target) ?? `${GITHUB}/${target}`}${hash ? `#${hash}` : ""})`;
    });
  }).join("\n");
}

function page({ src, title, description }) {
  const raw = fs.readFileSync(path.join(engine, src), "utf8").replace(/\r\n/g, "\n");
  if (!raw.startsWith("# ")) {
    console.error(`${TOOL}: ${src} does not start with a title`);
    process.exit(2);
  }
  const body = relink(raw.slice(raw.indexOf("\n") + 1).trim(), src);
  return [
    "---",
    `# Derived from ${src} by scripts/sync-oregon-rain-forest.mjs. Do not edit; edit the source and re-run.`,
    `title: ${JSON.stringify(title)}`,
    `description: ${JSON.stringify(description)}`,
    "---",
    "",
    `Part of [Oregon Rain Forest](${ROUTE}/), a fictional teaching company. Source: [${path.posix.basename(src)}](${GITHUB}/${src}).`,
    "",
    body,
    ""
  ].join("\n");
}

const want = new Map();
const files = (rel) => rel.endsWith("/")
  ? fs.readdirSync(path.join(engine, ORF, rel)).sort().map((f) => rel + f)
  : [rel];
for (const rel of BUNDLE.flatMap(files)) {
  if (rel.endsWith(".json")) continue; // picture provenance stays with its sources
  let bytes = fs.readFileSync(path.join(engine, ORF, rel));
  // Both repositories store text as LF; a Windows checkout may not.
  if (/\.(html|css|js|txt)$/.test(rel)) bytes = Buffer.from(bytes.toString("utf8").replace(/\r\n/g, "\n"));
  want.set(`public${STATIC}/${rel}`, bytes);
}
for (const p of PAGES) want.set(`content${ROUTE}/${p.slug}.mdx`, Buffer.from(page(p)));

const walk = (dir) => !fs.existsSync(dir) ? [] : fs.readdirSync(dir, { withFileTypes: true })
  .flatMap((e) => e.isDirectory() ? walk(`${dir}/${e.name}`) : [`${dir}/${e.name}`]);
const extra = [...walk(`public${STATIC}`), ...walk(`content${ROUTE}`)].filter((f) => !want.has(f));
const behind = [...want].filter(([f, b]) => !fs.existsSync(f) || !fs.readFileSync(f).equals(b)).map(([f]) => f);

if (CHECK) {
  for (const f of behind) console.error(`  behind the engine tree: ${f}`);
  for (const f of extra) console.error(`  not made by this script: ${f}`);
  if (behind.length || extra.length) process.exit(1);
  console.log(`${TOOL}: PASS -- ${want.size} files match the engine tree`);
} else {
  for (const f of behind) {
    fs.mkdirSync(path.dirname(f), { recursive: true });
    fs.writeFileSync(f, want.get(f));
  }
  console.log(`${TOOL}: ${behind.length} of ${want.size} files written`);
  for (const f of extra) console.log(`  not made by this script, left alone: ${f}`);
}
