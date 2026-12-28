// SANDBOX. A door page says "In the site's own words:" and then quotes. This
// stops the build when a quoted sentence is not on a content page word for word
// (Markdown bold and line breaks aside), so a door can never paraphrase and
// call it a quote.
import { readFileSync, readdirSync } from "node:fs";
import { join, dirname } from "node:path";
import { fileURLToPath } from "node:url";

const root = join(dirname(fileURLToPath(import.meta.url)), "..");
const walk = (d) =>
  readdirSync(d, { withFileTypes: true }).flatMap((e) =>
    e.isDirectory() ? walk(join(d, e.name)) : e.name.endsWith(".mdx") ? [join(d, e.name)] : [],
  );
const flat = (t) => t.replace(/\*\*/g, "").replace(/^#+\s*/gm, "").replace(/\s+/g, " ");
const pages = walk(join(root, "content")).map((f) => flat(readFileSync(f, "utf8")));
const map = JSON.parse(readFileSync(join(root, "config/site-map.json"), "utf8"));
const missing = [];
let n = 0;
for (const door of map.doors) {
  if (!door.mission) continue;
  for (const sentence of door.mission.split(/(?<=\.)\s+/)) {
    n++;
    const core = flat(sentence).replace(/\.$/, "");
    if (!pages.some((t) => t.includes(core))) missing.push(`${door.id}: "${sentence}"`);
  }
}
if (missing.length) {
  console.error(`door quotes: FAIL -- ${missing.length} quoted sentence(s) are not on any content page word for word`);
  for (const m of missing) console.error(`  - ${m}`);
  process.exit(1);
}
console.log(`door quotes: PASS -- ${n} quoted sentence(s) on ${map.doors.length} doors are on the site word for word`);
