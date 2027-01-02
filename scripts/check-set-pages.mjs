/**
 * Every SET option the engine dispatches is explained on a SET page, and no
 * page calls a working option missing.
 *
 *   node scripts/check-set-pages.mjs
 *
 * The forms come from public/artifacts/set-options-v1.json; the words about an
 * option are written by a person, and this names the ones still to write.
 */
import fs from "node:fs";
import path from "node:path";

const DIR = path.join("content", "docs", "dottalk");
const { options } = JSON.parse(fs.readFileSync("public/artifacts/set-options-v1.json", "utf8"));
const detail = fs.readdirSync(DIR).filter((f) => /^set-(?!family).*\.mdx$/.test(f))
  .concat("../engine/indexing-rules.mdx", "../engine/messaging-and-localization.mdx", "../engine/cdx-lmdb-indexing.mdx")
  .map((f) => [f, fs.readFileSync(path.join(DIR, f), "utf8")]);

const problems = [];
const absent = new Set();
// The family page explains the index forms in its prose; its form lists don't count.
let explained = fs.readFileSync(path.join(DIR, "set-family.mdx"), "utf8").replace(/```[\s\S]*?```/g, "");
for (const [file, text] of detail) {
  // A fenced block under "Not implemented" or "Planned" lists what is NOT there.
  const parts = text.split(/^(?=## )/m);
  for (const part of parts) {
    if (/^## (Not implemented|Planned)/.test(part)) {
      for (const block of part.match(/```text\n[\s\S]*?```/g) ?? [])
        for (const m of block.matchAll(/\bSET ([A-Z]+)/g)) absent.add(`${m[1]}|${file}`);
    } else explained += part;
  }
}
for (const o of options) {
  const names = [o.name, ...o.aliases];
  if (!names.some((n) => new RegExp(`\\bSET ${n}\\b`).test(explained)))
    problems.push(`SET ${o.name} is in the engine and no page explains it`);
}
for (const entry of absent) {
  const [name, file] = entry.split("|");
  if (options.some((o) => o.name === name || o.aliases.includes(name)))
    problems.push(`${file} lists SET ${name} as not implemented, and the engine has it`);
}
if (problems.length) {
  console.error(`SET pages: ${problems.length} problem(s)\n  ` + problems.join("\n  "));
  process.exit(1);
}
console.log(`SET pages: PASS (${options.length} options, ${absent.size} listed as not implemented)`);
