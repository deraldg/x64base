/**
 * Carry one sample company from the ENGINE TREE to the site. Each company has its
 * own small script (sync-oregon-rain-forest.mjs, sync-long-tom-creamery.mjs) that
 * says which files and pages it has; the work is done here.
 *
 * Two kinds of output, and neither is edited by hand:
 *
 *   public/labtalk/<slug>/              screens, catalog and drawings, byte for byte
 *   content/docs/labtalk/<slug>/*.mdx   lessons and the company's own pages, with
 *                                       links pointed at the site
 *
 * The hub, content/docs/labtalk/<slug>.mdx, is NOT made here. It is hand-written
 * ("maintained" in the website documentation matrix).
 *
 * A link in a source page that has no site page goes to the same file on GitHub.
 * A link to a file that does not exist in the engine tree stops the run. --check
 * writes nothing and exits 1 if the site is behind the tree.
 */
import fs from "node:fs";
import path from "node:path";
import { resolveEngine } from "./engine-facts.mjs";

const GITHUB = "https://github.com/deraldg/x64base/blob/development";

export const LESSONS = "labtalk/lessons/student";

// A page's `intro` is for a set of lessons that is not a company (sync-cases-storyboard.mjs).
export function syncSampleCompany({ slug, name, home, bundle: BUNDLE, pages: PAGES }) {
  const TOOL = `sync-${slug}`;
  const args = process.argv.slice(2);
  const CHECK = args.includes("--check");
  const engine = resolveEngine(args, TOOL);
  const ROUTE = `/docs/labtalk/${slug}`;
  const STATIC = `/labtalk/${slug}`;

  const siteFor = new Map(PAGES.map((p) => [p.src, `${ROUTE}/${p.slug}/`]));
  siteFor.set(`${home}/README.md`, `${ROUTE}/`);
  for (const kind of ["screens", "catalog", "diagrams"]) {
    siteFor.set(`${home}/${kind}/index.html`, `${STATIC}/${kind}/index.html`);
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

  function page({ src, title, description, intro }) {
    const raw = fs.readFileSync(path.join(engine, src), "utf8").replace(/\r\n/g, "\n");
    if (!raw.startsWith("# ")) {
      console.error(`${TOOL}: ${src} does not start with a title`);
      process.exit(2);
    }
    const body = relink(raw.slice(raw.indexOf("\n") + 1).trim(), src);
    return [
      "---",
      `# Derived from ${src} by scripts/${TOOL}.mjs. Do not edit; edit the source and re-run.`,
      `title: ${JSON.stringify(title)}`,
      `description: ${JSON.stringify(description)}`,
      "---",
      "",
      `${intro ?? `Part of [${name}](${ROUTE}/), a fictional teaching company.`} Source: [${path.posix.basename(src)}](${GITHUB}/${src}).`,
      "",
      body,
      ""
    ].join("\n");
  }

  const want = new Map();
  const files = (rel) => rel.endsWith("/")
    ? fs.readdirSync(path.join(engine, home, rel)).sort().map((f) => rel + f)
    : [rel];
  for (const rel of BUNDLE.flatMap(files)) {
    if (rel.endsWith(".json")) continue; // picture provenance stays with its sources
    let bytes = fs.readFileSync(path.join(engine, home, rel));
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
}
