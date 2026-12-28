// SANDBOX. Splits the Cascade ERP module map into one overview and one small
// drawing per module, so that no drawing is taller than a screen.
//
// The tables, modules and links are READ from the one master source,
// diagrams/sources/cascade_erp_module_schema_v1.mmd. Nothing is typed twice:
// change the master and run this again.
//
//   node scripts/sandbox-module-diagrams.mjs            (writes .mmd and data)
//   node scripts/sandbox-module-diagrams.mjs --render   (also draws the SVGs)
//
// --render needs a Chrome for mermaid-cli. Set PUPPETEER_EXECUTABLE_PATH if
// puppeteer has none of its own.
import { readFileSync, writeFileSync, mkdirSync } from "node:fs";
import { execFileSync } from "node:child_process";
import { join, dirname } from "node:path";
import { fileURLToPath } from "node:url";
import { readManifest, projectRoot, provenanceRecord, writeProvenance } from "./diagram-lib.mjs";

const root = join(dirname(fileURLToPath(import.meta.url)), "..");
const src = readFileSync(join(root, "diagrams/sources/cascade_erp_module_schema_v1.mmd"), "utf8");

const modules = [];
const owner = new Map();
const label = new Map();
let cur = null;
const edges = [];
for (const line of src.split(/\r?\n/)) {
  let m;
  if ((m = line.match(/^\s*subgraph (\w+)\["(.+?) - (\d+) tables"\]/))) {
    cur = { id: m[1], name: m[2], tables: Number(m[3]), nodes: [] };
    modules.push(cur);
  } else if (/^\s*end\s*$/.test(line)) cur = null;
  else if (cur && (m = line.match(/^\s*(\w+)\["(.+)"\]/))) {
    cur.nodes.push(m[1]);
    owner.set(m[1], cur);
    label.set(m[1], m[2]);
  } else if ((m = line.match(/^\s*(\w+) --> (\w+)\s*$/))) edges.push([m[1], m[2]]);
}
const hubs = new Set((src.match(/class ([\w,]+) hub;/)?.[1] ?? "").split(","));
const slug = (mod) => mod.name.toLowerCase();
const style = [
  "  classDef table fill:#101d2e,stroke:#1e2e48,color:#e9f0ff;",
  "  classDef hub fill:#0d2a35,stroke:#60c8d4,color:#e9f0ff,stroke-width:2px;",
  "  classDef other fill:#ffffff,stroke:#52616c,color:#172334,stroke-dasharray:4 3;",
  "  classDef module fill:#fff4dc,stroke:#52616c,color:#172334;"
];

const outDir = join(root, "diagrams/sandbox");
mkdirSync(outDir, { recursive: true });
const files = [];

// The overview: one box per module, one arrow per pair of linked modules.
const pairs = new Map();
for (const [a, b] of edges) {
  const A = owner.get(a), B = owner.get(b);
  if (A !== B) pairs.set(`${A.id}>${B.id}`, (pairs.get(`${A.id}>${B.id}`) ?? 0) + 1);
}
const over = ["flowchart LR"];
for (const mod of modules) over.push(`  ${mod.id}["${mod.name}<br/>${mod.tables} tables"]`);
for (const key of pairs.keys()) over.push(`  ${key.replace(">", " --> ")}`);
over.push(...style, `  class ${modules.map((x) => x.id).join(",")} module;`);
writeFileSync(join(outDir, "cascade_modules_overview.mmd"), over.join("\n") + "\n");
files.push("cascade_modules_overview");

// One drawing per module: its own tables, and the tables of other modules it links to.
const data = { source: "diagrams/sources/cascade_erp_module_schema_v1.mmd", overview: "/images/schemas/modules/cascade-modules-overview.svg", modules: [] };
for (const mod of modules) {
  const mine = new Set(mod.nodes);
  const used = edges.filter(([a, b]) => mine.has(a) || mine.has(b));
  const outside = new Set(used.flat().filter((n) => !mine.has(n)));
  // Other modules are drawn as one dashed box each, naming the tables linked to.
  const others = new Map();
  for (const n of outside) {
    const o = owner.get(n);
    if (!others.has(o.id)) others.set(o.id, { mod: o, names: [] });
    others.get(o.id).names.push(...label.get(n).split("<br/>"));
  }
  const out = ["flowchart LR", `  subgraph ${mod.id}["${mod.name} - ${mod.tables} tables"]`];
  for (const n of mod.nodes) out.push(`    ${n}["${label.get(n)}"]`);
  out.push("  end");
  for (const { mod: o, names } of others.values()) {
    const rows = [];
    for (let i = 0; i < names.length; i += 2) rows.push(names.slice(i, i + 2).join(", "));
    out.push(`  X${o.id}["<b>${o.name}</b><br/>${rows.join("<br/>")}"]`);
  }
  const seen = new Set();
  for (const [a, b] of used) {
    const A = mine.has(a) ? a : `X${owner.get(a).id}`;
    const B = mine.has(b) ? b : `X${owner.get(b).id}`;
    if (!seen.has(`${A}>${B}`)) out.push(`  ${A} --> ${B}`);
    seen.add(`${A}>${B}`);
  }
  out.push(...style);
  const tableNodes = mod.nodes.filter((n) => !hubs.has(n));
  if (tableNodes.length) out.push(`  class ${tableNodes.join(",")} table;`);
  const hubNodes = mod.nodes.filter((n) => hubs.has(n));
  if (hubNodes.length) out.push(`  class ${hubNodes.join(",")} hub;`);
  if (others.size) out.push(`  class ${[...others.keys()].map((k) => `X${k}`).join(",")} other;`);
  const name = `cascade_module_${slug(mod)}`;
  writeFileSync(join(outDir, `${name}.mmd`), out.join("\n") + "\n");
  files.push(name);
  data.modules.push({
    id: slug(mod),
    name: mod.name,
    tables: mod.tables,
    src: `/images/schemas/modules/${name.replace(/_/g, "-")}.svg`,
    linksTo: [...new Set([...outside].map((n) => owner.get(n).name))]
  });
}
writeFileSync(join(root, "config/cascade-module-diagrams.json"), JSON.stringify(data, null, 2) + "\n");
console.log(`wrote ${files.length} sources from ${modules.length} modules, ${edges.length} links`);

// The drawings are Mermaid outputs like the others, so they go in the manifest
// and get the same provenance record the build checks.
const manifestPath = join(root, "diagrams/manifest.json");
const manifestJson = JSON.parse(readFileSync(manifestPath, "utf8"));
for (const f of files) {
  const id = `sandbox-${f.replace(/_/g, "-")}`;
  if (manifestJson.diagrams.some((d) => d.id === id)) continue;
  manifestJson.diagrams.push({
    id,
    source: `diagrams/sandbox/${f}.mmd`,
    output: `public/images/schemas/modules/${f.replace(/_/g, "-")}.svg`,
    upstream_authority: "ccode:labtalk/diagrams/cascade_erp_module_schema_v1.mmd",
    truth_status: "source-derived",
    review_status: "review-needed",
    origin: "SANDBOX. Derived by scripts/sandbox-module-diagrams.mjs from diagrams/sources/cascade_erp_module_schema_v1.mmd; not hand-edited."
  });
}
writeFileSync(manifestPath, JSON.stringify(manifestJson, null, 2) + "\n");

if (process.argv.includes("--render")) {
  const imgDir = join(root, "public/images/schemas/modules");
  mkdirSync(imgDir, { recursive: true });
  const pp = join(outDir, ".puppeteer.json");
  writeFileSync(pp, JSON.stringify({ args: ["--no-sandbox"], ...(process.env.PUPPETEER_EXECUTABLE_PATH ? { executablePath: process.env.PUPPETEER_EXECUTABLE_PATH } : {}) }));
  for (const f of files) {
    execFileSync(process.execPath, [join(root, "node_modules/@mermaid-js/mermaid-cli/src/cli.js"), "-i", join(outDir, `${f}.mmd`), "-o", join(imgDir, `${f.replace(/_/g, "-")}.svg`), "-c", join(root, "diagrams/mermaid-config.json"), "-p", pp, "-b", "transparent"], { stdio: "inherit" });
  }
  const manifest = readManifest();
  for (const diagram of manifest.diagrams.filter((d) => d.id.startsWith("sandbox-cascade-"))) {
    const output = join(projectRoot, diagram.output);
    writeProvenance(`${output}.provenance.json`, provenanceRecord(projectRoot, manifest, diagram, output));
  }
}
