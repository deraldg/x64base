// SANDBOX. Says how old the served developer manual is, and whether the
// command count drawn in the "Command Reference Harvest" figure still matches
// the command catalog page. It reports; it does not fail the build, because
// the manual and the figure are regenerated in the engine tree, not here.
//
//   node scripts/check-manual-age.mjs [--max-days 3] [--strict]
import { readFileSync } from "node:fs";
import { join, dirname } from "node:path";
import { fileURLToPath } from "node:url";

const root = join(dirname(fileURLToPath(import.meta.url)), "..");
const arg = (name, fallback) => {
  const i = process.argv.indexOf(name);
  return i > 0 ? process.argv[i + 1] : fallback;
};
const maxDays = Number(arg("--max-days", "3"));
const findings = [];

const stamp = JSON.parse(readFileSync(join(root, "public/downloads/current/DEVELOPER_MANUAL_LATEST.json"), "utf8"));
const days = Math.floor((Date.now() - Date.parse(stamp.generated_utc)) / 86400000);
if (days > maxDays) {
  findings.push(`the served developer manual was assembled ${days} days ago (${stamp.generated_on}, engine commit ${stamp.source_commit}); the limit is ${maxDays}`);
}

const catalog = readFileSync(join(root, "content/docs/dottalk/command-catalog.mdx"), "utf8");
const stated = catalog.match(/`(\d+)` registered command keys/)?.[1];
const rows = (catalog.match(/^\| `/gm) ?? []).length;
const figure = readFileSync(join(root, "public/images/dottalk/command_reference_harvest_v1.svg"), "utf8");
const drawn = [...figure.matchAll(/>(\d{3})</g)].map((m) => m[1]);
if (stated && drawn.some((n) => n !== stated)) {
  findings.push(`the Command Reference Harvest figure draws ${[...new Set(drawn)].join(" and ")} commands; the catalog page says ${stated} (${rows} rows)`);
}

if (findings.length) {
  console.log(`manual age: NOTE -- ${findings.length} thing(s) out of date`);
  for (const f of findings) console.log(`  - ${f}`);
  if (process.argv.includes("--strict")) process.exit(2);
} else {
  console.log(`manual age: PASS -- assembled ${days} day(s) ago, figure and catalog agree on ${stated}`);
}
