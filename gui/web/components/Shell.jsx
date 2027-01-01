// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: what every page shares: the menu's commands, the practice copy's buttons, the dialogs, the preferences (text size, theme, light or dark, grid lines, row selector, region, date format) and the status bar
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
'use client';
import Link from 'next/link';
import { usePathname, useRouter } from 'next/navigation';
import { createContext, useCallback, useContext, useEffect, useMemo, useRef, useState } from 'react';
import { Dialog } from './Dialog.jsx';
import { MenuBar } from './MenuBar.jsx';
import { RowForm } from './RowForm.jsx';
import { TableList } from './TableList.jsx';
import { DATE_COOKIE, FORMATS, REGION_COOKIE, countLike, dayLike, numberLike, styleOf } from '../lib/region.js';
import { THEME_COOKIE } from '../lib/theme.js';

const SIZES = [80, 90, 100, 110, 125, 150, 175, 200];   // percent
const SIZE_KEY = 'x64base-web.text-size';
const LIGHT_KEY = 'x64base-web.light';   // 'light' or 'dark'; anything else is the computer's choice
const SELECTOR_KEY = 'x64base-web.row-selector';   // a side for every list; without it, as each screen says
const GRID_KEY = 'x64base-web.grid-lines';
// Keys the browser has its own good use for. They still do what the menu says.
const BROWSER_KEYS = new Set(['view.text_larger', 'view.text_smaller', 'view.text_normal']);

const Context = createContext(null);
/** { base, count(n), setRow(cells | null), setPlace(text), setTarget, openForm, version, last }: where the
 *  app's addresses start (lib/apps.js), a count of rows as the region writes it, and how a page tells the frame what is selected.
 *  setTarget({ table, id, preset } | null) says which row the buttons mean, and
 *  openForm('save' | 'add' | 'delete') is those buttons. After a change `version` is another
 *  number, so lists are read again, and `last` is { table, id }, the row it was. */
export const useShell = () => useContext(Context);

const items = (list) => list.flatMap((i) => (i.under ? items(i.under) : i));
// 'Ctrl+Shift+O', from the menu table or from a key press.
const keyOf = (e) => (e.ctrlKey || e.metaKey ? 'Ctrl+' : '') + (e.altKey ? 'Alt+' : '') + (e.shiftKey ? 'Shift+' : '') + e.key.toUpperCase();

export function Shell({ app, children }) {
  const { base } = app, router = useRouter(), path = usePathname();
  const onSql = path === '/sql' || path === `${base}/sql`;   // the server draws the page at the first, the browser is at the second
  const [hint, setHint] = useState('');
  const [place, setPlace] = useState('');
  const [dialog, setDialog] = useState('');   // 'open', 'prefs', 'about' or 'menu'
  const [size, setSize] = useState(100);
  const [grid, setGrid] = useState(false);
  const [light, setLight] = useState('');
  const [selector, setSelector] = useState('');
  const row = useRef(null);
  const setRow = useCallback((cells) => { row.current = cells; }, []);
  // The practice copy.
  const practicing = app.practice === 'on';
  const target = useRef(null);
  const setTarget = useCallback((to) => { target.current = to; }, []);
  const [form, setForm] = useState(null);      // { todo, table, id, preset }
  const [last, setLast] = useState(null);
  const [version, setVersion] = useState(0);
  const [busy, setBusy] = useState('');
  const openForm = useCallback((todo) => {
    const to = target.current;
    if (!to?.table) return setHint(to ? 'This list only shows what the tables hold, so its rows are changed where they come from.' : 'Open a screen or a table first.');
    if (todo !== 'add' && !to.id) return setHint('Click a row first.');
    setForm({ todo, ...to, id: todo === 'add' ? '' : to.id });
  }, []);
  const changed = useCallback(({ done, id }, table) => {
    if (done) { setHint(done); setLast({ table, id }); }
    setVersion((n) => n + 1);
  }, []);
  const closeForm = useCallback(() => setForm(null), []);
  const practice = async (todo) => {
    setBusy(todo);
    setHint('');
    let answer;
    try {
      answer = await (await fetch(`${base}/practice`, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ todo }) })).json();
    } catch { answer = { error: 'The page got no answer. Check your connection, then try again.' }; }
    if (!answer.error) return location.reload();   // every list, and the menu, from the other data
    setBusy('');
    setHint(answer.error);
  };
  const thousands = app.region?.style.thousands;
  const shell = useMemo(() => ({ base, count: (n) => countLike(n, thousands && { thousands }), setRow, setPlace, setTarget, openForm, version, last }), [base, thousands, setRow, setTarget, openForm, version, last]);
  const close = useCallback(() => setDialog(''), []);

  useEffect(() => {
    const kept = Number(localStorage.getItem(SIZE_KEY));
    if (SIZES.includes(kept)) setSize(kept);
    setLight(document.documentElement.dataset.light ?? '');   // layout.jsx set it before the page was drawn
    setSelector(document.documentElement.dataset.selector ?? '');
    setGrid(localStorage.getItem(GRID_KEY) === 'on');
  }, []);
  useEffect(() => { document.documentElement.style.fontSize = `${size}%`; }, [size]);
  useEffect(() => { document.documentElement.toggleAttribute('data-grid', grid); }, [grid]);

  const resize = (to) => { setSize(to); localStorage.setItem(SIZE_KEY, to); };
  const pickGrid = (to) => { setGrid(to); localStorage.setItem(GRID_KEY, to ? 'on' : 'off'); };
  const pickLight = (to) => { setLight(to); document.documentElement.dataset.light = to; localStorage.setItem(LIGHT_KEY, to); };
  const pickSelector = (to) => {
    setSelector(to);
    if (to) { document.documentElement.dataset.selector = to; localStorage.setItem(SELECTOR_KEY, to); }
    else { delete document.documentElement.dataset.selector; localStorage.removeItem(SELECTOR_KEY); }
  };
  // The app's own theme is no choice at all, so it goes on following the app's row.
  const keep = (cookie, to) => {
    document.cookie = `${cookie}=${encodeURIComponent(to)}; path=/; max-age=${to ? 31536000 : 0}; samesite=lax`;
    router.refresh();
  };
  const pickTheme = (to) => keep(THEME_COOKIE, to === app.theme.own ? '' : to);
  // The server writes the values, so every list is read again.
  const pickRegion = (cookie, to) => { keep(cookie, to); setVersion((n) => n + 1); };
  const { rows: regions = [], own, person = '', format = '' } = app.region ?? {};
  const dated = (name) => dayLike(styleOf(regions, { app: own?.id ?? '', person, format: name }));
  // The lines of the Preferences window: each uses what the header and the View menu use.
  const settings = {
    TEXT_SIZE: { now: size === 100 ? '' : String(size), pick: (to) => resize(Number(to) || 100), choices: SIZES.filter((n) => n !== 100).map((n) => ({ value: String(n), text: `${n}%` })) },
    THEME: {
      now: app.theme.id === app.theme.own ? '' : app.theme.id, pick: (to) => pickTheme(to || app.theme.own),
      unset: app.theme.own && ` (${app.theme.all.find((t) => t.id === app.theme.own)?.title})`,
      choices: app.theme.all.filter((t) => t.id !== app.theme.own).map((t) => ({ value: t.id, text: t.title })),
    },
    LIGHT: { now: light, pick: pickLight },
    GRID_LINES: { now: grid ? 'on' : '', pick: (to) => pickGrid(to === 'on') },
    ROW_SELECTOR: { now: selector, pick: pickSelector },
    REGION: {
      now: regions.find((r) => r.id === person)?.id ?? '', pick: (to) => pickRegion(REGION_COOKIE, to), unset: own && `: ${own.title}`,
      choices: regions.map((r) => ({ value: r.id, text: `${r.title}: ${dayLike(r.style)}, ${numberLike(r.style)}` })).sort((a, b) => (a.text < b.text ? -1 : 1)),
    },
    DATE_FORMAT: { now: Object.hasOwn(FORMATS, format) ? format : '', pick: (to) => pickRegion(DATE_COOKIE, to), unset: `: ${dated('')}`, example: dated },
  };
  const copyRow = async () => {
    if (!row.current) return setHint('Click a row first, then copy it.');
    try {
      await navigator.clipboard.writeText(row.current.map((text) => (text ?? '').trim()).join('\t'));
      setHint('The row is on the clipboard.');
    } catch { setHint('The browser did not allow copying.'); }
  };
  const run = ({ action, target }) => {
    const step = SIZES.indexOf(size);
    switch (action) {
      case 'file.open_table': return setDialog('open');
      case 'open.screen': return router.push(`${base}/screens/${encodeURIComponent(target)}`);
      case 'open.table': return router.push(`${base}/tables/${encodeURIComponent(target)}`);
      case 'edit.copy': return copyRow();
      case 'edit.preferences': return setDialog('prefs');
      case 'view.text_larger': return resize(SIZES[Math.min(step + 1, SIZES.length - 1)]);
      case 'view.text_smaller': return resize(SIZES[Math.max(step - 1, 0)]);
      case 'view.text_normal': return resize(100);
      case 'row.edit': return openForm('save');
      case 'row.add': return openForm('add');
      case 'row.delete': return openForm('delete');
      case 'help.about': return setDialog('about');
      case 'help.menu': return setDialog('menu');
    }
  };

  const latest = useRef(run);
  useEffect(() => { latest.current = run; });
  useEffect(() => {
    const keys = new Map(items(app.bar).filter((i) => i.shortcut && !i.why && !BROWSER_KEYS.has(i.action)).map((i) => [i.shortcut.toUpperCase(), i]));
    const onKeyDown = (e) => {
      const item = keys.get(keyOf(e).toUpperCase());
      if (!item || document.querySelector('dialog[open]')) return;
      // Copy means the marked text when there is some, or when typing.
      if (item.action === 'edit.copy' && (String(getSelection()) || e.target.matches('input, textarea') || !row.current)) return;
      e.preventDefault();
      latest.current(item);
    };
    document.addEventListener('keydown', onKeyDown);
    return () => document.removeEventListener('keydown', onKeyDown);
  }, [app.bar]);

  return (
    <Context value={shell}>
      <header>
        {app.home && <a className="to-home" href={app.home} title="The home page: what this site is, and what else is on it"><img src="/favicon.ico" width="18" height="18" alt="" />Home</a>}
        {app.bar.length > 0 && <MenuBar bar={app.bar} run={run} setHint={setHint} />}
        <Link href={base || '/'}>{app.title}</Link>
        {app.apps.length > 0 && (
          <select aria-label="Other databases" title="Another database, with its own app" value="" onChange={(e) => location.assign(e.target.value)}>
            <option value="" hidden>Other databases</option>
            {app.apps.map((a) => a.base !== base && <option key={a.base} value={a.base || '/'}>{a.title}</option>)}
            {app.apps.some((a) => a.show) && (
              <optgroup label="Watch a company work">
                {app.apps.map((a) => a.show && <option key={a.show} value={a.show}>{a.title}</option>)}
              </optgroup>
            )}
          </select>
        )}
        {app.theme.all.length > 1 && (
          <select aria-label="Theme" title="The colors of this page, in this browser" value={app.theme.id} onChange={(e) => pickTheme(e.target.value)}>
            {!app.theme.id && <option value="">Theme</option>}
            {app.theme.all.map((t) => <option key={t.id} value={t.id}>{t.title}</option>)}
          </select>
        )}
        <select aria-label="Light or dark" title="Light or dark; System default follows this computer" value={light} onChange={(e) => pickLight(e.target.value)}>
          <option value="">System default</option>
          <option value="light">Light</option>
          <option value="dark">Dark</option>
        </select>
        <select aria-label="Row selector" title="Where the holes are that you click to select a row" value={selector} onChange={(e) => pickSelector(e.target.value)}>
          <option value="">Row selector</option>
          <option value="left">Holes: left</option>
          <option value="right">Holes: right</option>
          <option value="both">Holes: both</option>
          <option value="none">Holes: none</option>
        </select>
        <button type="button" aria-pressed={grid} title="Lines around every row and column, on or off" onClick={() => pickGrid(!grid)}>Grid lines</button>
        <span className="do">
          {app.show && <a href={app.show} title="Its moving screens: one dial takes the whole company through its year">Watch it work</a>}
          {app.practice && !practicing && <button type="button" disabled={!!busy} title="You get a copy of this data that is only yours, to change as you like" onClick={() => practice('begin')}>{busy === 'begin' ? 'Making your copy...' : 'Try editing'}</button>}
          {app.sql && <Link className="go" href={onSql ? base || '/' : `${base}/sql`} prefetch={false}>{onSql ? 'Back to the app' : 'Write a SQL query'}</Link>}
        </span>
      </header>
      {practicing && (
        <div className="practice" role="region" aria-label="Your practice copy">
          <p><strong>This copy is only yours.</strong> Nobody else sees your changes.</p>
          {!onSql && <><button type="button" onClick={() => openForm('save')}>Change row</button><button type="button" onClick={() => openForm('add')}>Add row</button><button type="button" onClick={() => openForm('delete')}>Delete row</button></>}
          <button type="button" className="go" disabled={!!busy} title="Your changes go, and the first data come back" onClick={() => practice('refresh')}>{busy === 'refresh' ? 'Putting it back...' : 'Refresh data'}</button>
          <button type="button" disabled={!!busy} title="Back to the page as everybody sees it" onClick={() => practice('end')}>Stop editing</button>
        </div>
      )}
      {app.practice === 'lost' && (
        <div className="practice" role="status">
          <p>Your practice copy was put away, because it was not used for a while. This is the data as everybody sees it.</p>
          <button type="button" disabled={!!busy} onClick={() => practice('end')}>OK</button>
        </div>
      )}
      <main>{children}</main>
      <footer>
        <span role="status">{hint || app.about}</span>
        <span>{place}</span>
      </footer>
      {form && <RowForm key={`${form.todo} ${form.table} ${form.id}`} {...form} onChanged={changed} onClose={closeForm} />}
      {dialog === 'open' && <Dialog title="Open a table" onClose={close}><TableList tables={app.tables} onOpen={close} /></Dialog>}
      {dialog === 'prefs' && (
        <Dialog title="Preferences" onClose={close}>
          <div className="prefs">
            {app.prefs.map(({ id, caption, unset, message, choices }) => {
              const s = settings[id];
              return (
                <label key={id} title={message}>
                  <span>{caption}</span>
                  <select value={s.now} onChange={(e) => s.pick(e.target.value)}>
                    <option value="">{unset}{s.unset}</option>
                    {(s.choices ?? choices).map((c) => <option key={c.value} value={c.value}>{c.text}{s.example && `: ${s.example(c.value)}`}</option>)}
                  </select>
                </label>
              );
            })}
          </div>
          <p>A change shows at once, and holds for this browser.</p>
        </Dialog>
      )}
      {dialog === 'about' && (
        <Dialog title={`About ${app.title}`} onClose={close}>
          {app.about && <p>{app.about}</p>}
          <p>{app.practice ? 'Everybody sees the same data here, and nobody can change it. Try editing gives you a copy that is only yours. It is put away after 30 quiet minutes.' : 'This web page only reads. The desktop app can change the data.'}</p>
          <p>Database server: {app.server}</p>
        </Dialog>
      )}
      {dialog === 'menu' && (
        <Dialog title="About this menu" onClose={close}>
          <p>This menu is the table <Link href={`${base}/tables/${encodeURIComponent(app.menuTable)}`} onClick={close}>{app.menuTable}</Link>, the same one the desktop app reads. Change its rows and reload this page to change the menu.</p>
          {app.problems.length > 0 && <><p>Rows to fix:</p><ul>{app.problems.map((p) => <li key={p}>{p}</li>)}</ul></>}
          {app.theme.id && <p>The colors are the theme {app.theme.title}, a row of the table <Link href={`${base}/tables/${encodeURIComponent(app.themeTable)}`} onClick={close}>{app.themeTable}</Link>.</p>}
          {app.theme.problems.length > 0 && <><p>Colors to fix:</p><ul>{app.theme.problems.map((p) => <li key={p}>{p}</li>)}</ul></>}
          {app.region?.problems.length > 0 && <><p>Regions to fix:</p><ul>{app.region.problems.map((p) => <li key={p}>{p}</li>)}</ul></>}
          {app.prefs.length > 0 && <p>The lines of Edit, Preferences are the table <Link href={`${base}/tables/${encodeURIComponent(app.prefsTable)}`} onClick={close}>{app.prefsTable}</Link>.</p>}
          {app.screenTable && <p>The screens it goes to are the table <Link href={`${base}/tables/${encodeURIComponent(app.screenTable)}`} onClick={close}>{app.screenTable}</Link>.</p>}
          {app.screenProblems.length > 0 && <><p>Screens to fix:</p><ul>{app.screenProblems.map((p) => <li key={p}>{p}</li>)}</ul></>}
        </Dialog>
      )}
    </Context>
  );
}
