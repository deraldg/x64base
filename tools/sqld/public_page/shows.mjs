// @dottalk.file v1
// subsystem: sqld
// layer: generator
// owns: one company's moving screens as files for the public server, with links to that company's database and to the site's home page
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
// entry: node shows.mjs <the company's folder> <new folder> <address of its database, such as /boats>
// invoked_by: bundle.sh
//
// The screens are the company's own (screens/index.html, made by its *_screens.py), copied
// as they are, with the fonts and pictures they use from its catalog. Added are:
// the links, and a .gz beside each text file, so the small server does not pack them each time.
import { copyFileSync, mkdirSync, readFileSync, readdirSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { gzipSync } from 'node:zlib';

const [from, to, database] = process.argv.slice(2);
if (!/^\/[a-z][a-z0-9_-]*$/.test(database ?? '')) { console.error('usage: node shows.mjs <company folder> <new folder> </its address>'); process.exit(2); }
const stop = (why) => { console.error(`${from}: ${why}`); process.exit(1); };
const read = (name) => readFileSync(path.join(from, 'screens', name), 'utf8');
const write = (name, text) => {
  writeFileSync(path.join(to, 'screens', name), text);
  writeFileSync(path.join(to, 'screens', `${name}.gz`), gzipSync(text, { level: 9 }));
};
const copy = (folder, names) => {
  mkdirSync(path.join(to, 'catalog', folder), { recursive: true });
  for (const n of names) copyFileSync(path.join(from, 'catalog', folder, n), path.join(to, 'catalog', folder, n));
};

mkdirSync(path.join(to, 'screens'), { recursive: true });
const page = read('index.html');
if (page.split('</nav>').length !== 2 || page.split(/<nav[^>]*>/).length !== 2) stop('screens/index.html must have one menu, for the links to the home page and the database');
write('index.html', page.replace(/<nav[^>]*>/, '$&<a href="/home" title="The home page: what this site is, and what else is on it">Home</a>').replace('</nav>', `<a href="${database}" title="The tables these screens were made from: open them, or write a query">Its database</a></nav>`));
const files = [...page.matchAll(/<(?:script src|link rel="stylesheet" href)="([\w.-]+)"/g)].map((m) => m[1]);
for (const f of files) write(f, read(f));

const all = files.map(read).join('\n');
const fonts = [...all.matchAll(/\.\.\/catalog\/fonts\/([\w.-]+)/g)].map((m) => m[1]);
copy('fonts', [...new Set(fonts), ...readdirSync(path.join(from, 'catalog/fonts')).filter((n) => n.endsWith('-LICENSE.txt') && fonts.some((f) => f.startsWith(n.slice(0, -12))))]);
let pictures = [];
if (all.includes('../catalog/images/')) {   // the script puts the name in, so look for each picture's name
  pictures = readdirSync(path.join(from, 'catalog/images')).filter((n) => n.endsWith('.jpg') && all.includes(`"${n.slice(0, -4)}"`));
  if (!pictures.length) stop('the screens show pictures of the catalog, and none was found by name');
  copy('images', pictures);
}
console.log(`${database}: ${files.length + 1} files, ${new Set(fonts).size} fonts, ${pictures.length} pictures`);
