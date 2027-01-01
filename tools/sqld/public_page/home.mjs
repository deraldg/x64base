// @dottalk.file v1
// subsystem: sqld
// layer: generator
// owns: the home page as files for the public server: its list of databases from the rows of HOUSE_Apps, its colors from HOUSE_Themes
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
// entry: node home.mjs <apps.json> <HOUSE_Themes.csv> <folder of the National Park fonts> <new folder>
// invoked_by: bundle.sh
//
// The words are in home/index.html, the three questions in home/questions.json. The page
// asks the database nothing, so it opens when the SQL server is busy or away. Its links
// say try.example.org; setup.sh puts the real name there, as in the Caddyfile.
import { copyFileSync, mkdirSync, readFileSync, readdirSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { gzipSync } from 'node:zlib';

const [appsFile, themesFile, fonts, to] = process.argv.slice(2);
if (!to) { console.error('usage: node home.mjs <apps.json> <HOUSE_Themes.csv> <fonts folder> <new folder>'); process.exit(2); }
const here = path.join(import.meta.dirname, 'home');
const stop = (why) => { console.error(`home.mjs: ${why}`); process.exit(1); };
const html = (text) => String(text ?? '').replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]);
/** A CSV file as objects by column name; "" inside quotes is one quote. */
const csv = (text) => {
  const rows = [...text.trim().matchAll(/(?:^|\n)([^\n]*)/g)].map(([, line]) => [...line.replace(/\r$/, '').matchAll(/(?:^|,)(?:"((?:[^"]|"")*)"|([^,]*))/g)].map((m) => m[1]?.replaceAll('""', '"') ?? m[2]));
  return rows.slice(1).map((r) => Object.fromEntries(rows[0].map((name, i) => [name, r[i] ?? ''])));
};

const apps = JSON.parse(readFileSync(appsFile, 'utf8'));
const at = (id) => { const i = apps.findIndex((a) => a.App_ID === id); if (i < 0) stop(`there is no app ${id} in ${appsFile}`); return `https://try.example.org${i ? `/${id}` : ''}`; };
const databases = apps.map((a) => `      <li><h3>${html(a.Title)}</h3><p>${html(a.About)}</p><p class="links"><a href="${at(a.App_ID)}" aria-label="Open ${html(a.Title)}">Open</a><a href="${at(a.App_ID)}/sql" aria-label="Write a SQL query for ${html(a.Title)}">SQL</a></p></li>`);
const questions = JSON.parse(readFileSync(path.join(here, 'questions.json'), 'utf8'))
  .map((q) => `      <li><div><h3>${html(q.ask)}</h3><p>${html(q.note)}</p></div><pre tabindex="0" aria-label="The query">${html(q.sql)}</pre><p class="links"><a href="${at(q.app)}/sql#ask=${encodeURIComponent(q.sql)}" aria-label="Open the question: ${html(q.ask)}">Open it</a></p></li>`);

const theme = csv(readFileSync(themesFile, 'utf8')).find((t) => t.Theme_ID === apps[0].Theme) ?? stop(`${themesFile} has no theme ${apps[0].Theme}`);
const colors = Object.entries(theme).filter(([k]) => k.endsWith('_Light')).map(([k, light]) => {
  const part = k.slice(0, -6), dark = theme[`${part}_Dark`];
  for (const c of [light, dark]) if (!/^#[0-9a-f]{6}$/i.test(c)) stop(`theme ${theme.Theme_ID}: ${part} is "${c}", not a color such as #1d5c3a`);
  return `--${part.toLowerCase().replaceAll('_', '-')}: light-dark(${light}, ${dark});`;
});

const words = ['no', 'one', 'two', 'three', 'four', 'five', 'six', 'seven', 'eight', 'nine', 'ten'];
const pictures = JSON.parse(readFileSync(path.join(here, 'pictures.provenance.json'), 'utf8'));
const fill = { count: words[apps.length] ?? apps.length, databases: databases.join('\n'), questions: questions.join('\n'), pictured: new Date(`${pictures.taken}T12:00:00Z`).toLocaleDateString('en-US', { dateStyle: 'long', timeZone: 'UTC' }) };
const page = readFileSync(path.join(here, 'index.html'), 'utf8').replace(/\{\{(\w+)\}\}/g, (_, name) => fill[name] ?? stop(`index.html asks for {{${name}}}`));
const shows = [...page.matchAll(/https:\/\/try\.example\.org\/show\/([\w-]+)\//g)].map((m) => m[1]);
for (const s of shows) if (!apps.some((a) => a.App_ID === s && a.Show)) stop(`the page links to the moving screens of ${s}, and this bundle has none`);

mkdirSync(to, { recursive: true });
writeFileSync(path.join(to, 'index.html'), page);   // no .gz: setup.sh still puts the name in
const css = `:root { ${colors.join(' ')} --creamery: ${pictures.creamery_paper}; }\n${readFileSync(path.join(here, 'home.css'), 'utf8')}`;
writeFileSync(path.join(to, 'home.css'), css);
writeFileSync(path.join(to, 'home.css.gz'), gzipSync(css, { level: 9 }));
for (const f of ['logo.png', ...Object.keys(pictures.pictures)]) copyFileSync(path.join(here, f), path.join(to, f));
for (const f of readdirSync(fonts).filter((n) => n.startsWith('national-park-'))) copyFileSync(path.join(fonts, f), path.join(to, f));
console.log(`home page: ${apps.length} databases, ${questions.length} questions, theme ${theme.Theme_ID}`);
