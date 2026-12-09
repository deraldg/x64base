import { createHash } from "node:crypto";
import { copyFileSync, existsSync, readFileSync, readdirSync, writeFileSync } from "node:fs";
import { join, relative, resolve } from "node:path";
import { projectRoot, readManifest } from "./diagram-lib.mjs";

// Image source check (owner rule 2026-12-09: "we develop where possible with the
// tools we are going to teach with -- everything we use is open source and free
// for students and developers").
//
// 1. ACCOUNTED: every file under public/images is a Mermaid manifest output or is
//    listed in diagrams/image-sources.json with a class. An unlisted file fails,
//    so a new image cannot arrive without someone saying what it is.
// 2. NO RASTER DIAGRAMS: png/jpg/gif/webp are allowed only as evidence,
//    illustration, brand or legacy. A diagram must be an SVG (site-svg or
//    ccode-copy) or a Mermaid output, and an SVG may not embed a raster.
// 3. CCODE COPIES MATCH: a ccode-copy's bytes (LF-normalized) equal its recorded
//    sha256, and, when the ccode tree is reachable, so does the ccode master.
//    This repo is published separately, so it keeps real copies; the checksum is
//    what stops a copy from silently going stale.
// 4. MERMAID SOURCES MATCH: a manifest source vendored from ccode
//    (upstream_authority "ccode:...mmd") equals the ccode file, when reachable.
//
// ccode root: $X64BASE_CCODE_ROOT, else ../../code/ccode beside this repo. When it
// is not found, 3 and 4 check the recorded checksums only and say so; pass
// --require-ccode to make that a failure.
//
//   node scripts/check-image-sources.mjs                 check
//   node scripts/check-image-sources.mjs --require-ccode check, ccode must be present
//   node scripts/check-image-sources.mjs --sync          copy ccode masters in, re-record sha256

const args = new Set(process.argv.slice(2));
const sync = args.has("--sync");
const requireCcode = args.has("--require-ccode") || sync;
const RASTER = /\.(png|jpe?g|gif|webp)$/i;
const RASTER_OK = new Set(["evidence", "illustration", "brand", "legacy"]);
const CLASSES = new Set(["ccode-copy", "site-svg", ...RASTER_OK]);
const registryPath = join(projectRoot, "diagrams", "image-sources.json");

const toPosix = (p) => p.split("\\").join("/");
const textSha = (p) =>
  createHash("sha256").update(readFileSync(p, "utf8").replace(/\r\n/g, "\n")).digest("hex");

function walk(dir) {
  return readdirSync(dir, { withFileTypes: true }).flatMap((e) =>
    e.isDirectory() ? walk(join(dir, e.name)) : [join(dir, e.name)],
  );
}

function findCcode() {
  const candidates = [process.env.X64BASE_CCODE_ROOT, resolve(projectRoot, "..", "..", "code", "ccode")];
  for (const c of candidates) {
    if (c && existsSync(join(c, "docs", "manuals", "assets", "diagrams"))) return c;
  }
  return null;
}

const ccode = findCcode();
const registry = JSON.parse(readFileSync(registryPath, "utf8"));
const manifest = readManifest();
const findings = [];
const notes = [];

const outputs = new Set(manifest.diagrams.map((d) => toPosix(d.output)));
const byPath = new Map();
for (const e of registry.entries) {
  if (byPath.has(e.path)) findings.push(`${e.path}: listed twice in image-sources.json`);
  byPath.set(e.path, e);
}

// 1 + 2: every file accounted for, rasters never diagrams.
const onDisk = walk(join(projectRoot, "public", "images"))
  .map((p) => toPosix(relative(projectRoot, p)))
  .filter((p) => !p.endsWith(".provenance.json") && !p.endsWith("/README.md"));
const onDiskSet = new Set(onDisk);
for (const p of onDisk) {
  if (outputs.has(p)) continue;
  const e = byPath.get(p);
  if (!e) {
    findings.push(`${p}: not in diagrams/manifest.json or diagrams/image-sources.json -- classify it`);
    continue;
  }
  if (!CLASSES.has(e.class)) {
    findings.push(`${p}: class "${e.class}" is not one of ${[...CLASSES].join(", ")}`);
    continue;
  }
  if (RASTER.test(p) && !RASTER_OK.has(e.class)) {
    findings.push(`${p}: a raster image cannot be a diagram (class ${e.class}); redraw it in Mermaid or SVG`);
  }
  if (p.endsWith(".svg")) {
    const low = readFileSync(join(projectRoot, p), "utf8").toLowerCase();
    if (!low.includes("<svg")) findings.push(`${p}: has no <svg> element`);
    if (low.includes("<image") || low.includes("data:image")) {
      findings.push(`${p}: embeds a raster image, so it is not an editable source`);
    }
  }
}
for (const p of byPath.keys()) {
  if (!onDiskSet.has(p)) findings.push(`${p}: listed in image-sources.json but not on disk`);
}

// 3: ccode copies.
let registryChanged = false;
for (const e of registry.entries.filter((x) => x.class === "ccode-copy")) {
  if (!e.upstream?.startsWith("ccode:")) {
    findings.push(`${e.path}: ccode-copy needs upstream "ccode:<path>"`);
    continue;
  }
  const local = join(projectRoot, e.path);
  const master = ccode ? join(ccode, e.upstream.slice("ccode:".length)) : null;
  if (sync) {
    if (!master || !existsSync(master)) {
      findings.push(`${e.path}: cannot sync, ccode master ${e.upstream} not found`);
      continue;
    }
    copyFileSync(master, local);
    const fresh = textSha(local);
    if (fresh !== e.sha256) {
      notes.push(`synced ${e.path} from ${e.upstream}`);
      e.sha256 = fresh;
      registryChanged = true;
    }
    continue;
  }
  if (existsSync(local) && textSha(local) !== e.sha256) {
    findings.push(`${e.path}: bytes do not match the recorded sha256 (refresh with npm run sync:ccode-diagrams)`);
  }
  if (master) {
    if (!existsSync(master)) findings.push(`${e.path}: ccode master ${e.upstream} does not exist`);
    else if (textSha(master) !== e.sha256) {
      findings.push(`${e.path}: ccode master ${e.upstream} has changed; the site copy is stale (npm run sync:ccode-diagrams)`);
    }
  }
}

// 4: vendored Mermaid sources.
for (const d of manifest.diagrams) {
  const up = d.upstream_authority ?? "";
  if (!up.startsWith("ccode:") || !up.endsWith(".mmd") || !ccode) continue;
  const master = join(ccode, up.slice("ccode:".length));
  if (!existsSync(master)) findings.push(`${d.id}: upstream ${up} does not exist in ccode`);
  else if (textSha(master) !== textSha(join(projectRoot, d.source))) {
    findings.push(`${d.id}: ${d.source} differs from ${up}; copy the ccode source in and npm run generate:diagrams`);
  }
}

if (!ccode) {
  const msg = "ccode tree not found ($X64BASE_CCODE_ROOT or ../../code/ccode): masters NOT compared, recorded checksums only";
  if (requireCcode) findings.push(msg);
  else notes.push(msg);
}
if (registryChanged) writeFileSync(registryPath, `${JSON.stringify(registry, null, 2)}\n`, "utf8");

for (const n of notes) console.log(`image sources: note -- ${n}`);
if (findings.length) {
  for (const f of findings) console.error(`  - ${f}`);
  console.error(`image sources: FAIL -- ${findings.length} finding(s)`);
  process.exit(1);
}
const copies = registry.entries.filter((x) => x.class === "ccode-copy").length;
console.log(
  `image sources: PASS -- ${onDisk.length} files, ${outputs.size} Mermaid outputs, ${copies} ccode copies` +
    (ccode ? " checked against ccode" : " (recorded checksums only)"),
);
