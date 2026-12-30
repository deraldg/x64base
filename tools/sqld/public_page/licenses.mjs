// @dottalk.file v1
// subsystem: sqld
// layer: generator
// owns: the license texts of the outside programs in the public page's bundle, as one file
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
// entry: node licenses.mjs <the standalone page> <gui/web> <Node's LICENSE> [<name>=<file> ...] > THIRD_PARTY_LICENSES.txt
// invoked_by: bundle.sh
//
// Every package folder in the page must have its text: one that has none stops the bundle.
import { existsSync, readFileSync, readdirSync } from 'node:fs';
import path from 'node:path';

const [page, web, node, ...others] = process.argv.slice(2);
const textIn = (dir) => {
  const name = existsSync(dir) && readdirSync(dir).find((f) => /^(licen[cs]e|copying)(\.\w+)?$/i.test(f));
  return name ? readFileSync(path.join(dir, name), 'utf8').trim() : '';
};
/** The packages directly in a node_modules folder, scoped ones as @scope/name. */
const packages = (dir) => (existsSync(dir) ? readdirSync(dir, { withFileTypes: true }) : []).filter((d) => d.isDirectory() && !d.name.startsWith('.'))
  .flatMap((d) => (d.name.startsWith('@') ? readdirSync(path.join(dir, d.name)).map((n) => `${d.name}/${n}`) : [d.name]));
/** Every folder under `dir` that has a license text: what Next.js carries inside itself. */
const carried = (dir, name = '') => {
  const text = textIn(path.join(dir, name));
  const under = readdirSync(path.join(dir, name), { withFileTypes: true }).filter((d) => d.isDirectory()).flatMap((d) => carried(dir, path.posix.join(name, d.name)));
  return text ? [[name, text], ...under] : under;
};

const parts = [[`Node.js ${process.version}`, readFileSync(node, 'utf8').trim()], ...others.map((o) => { const [name, file] = o.split('='); return [name, readFileSync(file, 'utf8').trim()]; })];
const missing = [], modules = path.join(web, 'node_modules');
const shipped = packages(path.join(page, 'gui/web/node_modules'));
for (const name of shipped) {
  const about = JSON.parse(readFileSync(path.join(modules, name, 'package.json'), 'utf8'));
  // client-only is React's own marker, two empty files, and comes without a text.
  const text = textIn(path.join(modules, name)) || (name === 'client-only' ? textIn(path.join(modules, 'react')) : '');
  if (text) parts.push([`${name} ${about.version} (${about.license})`, text]); else missing.push(`${name} ${about.version}`);
}
if (missing.length || !shipped.includes('next')) { console.error(`No license text for: ${missing.join(', ') || 'next, which is not in the page'}`); process.exit(1); }
parts.push(...carried(path.join(modules, 'next/dist/compiled')).map(([name, text]) => [`${name}, carried inside Next.js`, text]));

const seen = new Map();   // the same text once, under all its names
for (const [name, text] of parts) seen.set(text, [...(seen.get(text) ?? []), name]);
console.log(`The outside programs in this package, with their licenses. x64base's own is in LICENSE, and the
Chinook data's in tables/chinook/LICENSE.md. The fonts of the companies' screens have
theirs beside them in show/. Caddy, LMDB and libsodium are not in the
package: setup.sh installs them from Ubuntu.\n`);
for (const [text, names] of seen) console.log(`${'='.repeat(78)}\n${names.join('\n')}\n${'='.repeat(78)}\n\n${text}\n`);
console.error(`${parts.length} programs, ${seen.size} license texts`);
