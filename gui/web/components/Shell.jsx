// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: what every page shares: the menu's commands, the dialogs, the text size, the grid lines, light or dark and the status bar
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
'use client';
import Link from 'next/link';
import { usePathname, useRouter } from 'next/navigation';
import { createContext, useCallback, useContext, useEffect, useMemo, useRef, useState } from 'react';
import { MenuBar } from './MenuBar.jsx';
import { TableList } from './TableList.jsx';
import { THEME_COOKIE } from '../lib/theme.js';

const SIZES = [80, 90, 100, 110, 125, 150, 175, 200];   // percent
const SIZE_KEY = 'x64base-web.text-size';
const LIGHT_KEY = 'x64base-web.light';   // 'light' or 'dark'; anything else is the computer's choice
const SELECTOR_KEY = 'x64base-web.row-selector';   // a side for every list; without it, as each screen says
const GRID_KEY = 'x64base-web.grid-lines';
// Keys the browser has its own good use for. They still do what the menu says.
const BROWSER_KEYS = new Set(['view.text_larger', 'view.text_smaller', 'view.text_normal']);

const Context = createContext(null);
/** { base, setRow(cells | null), setPlace(text) }: where the app's addresses start
 *  (lib/apps.js), and how a page tells the frame what is selected. */
export const useShell = () => useContext(Context);

const items = (list) => list.flatMap((i) => (i.under ? items(i.under) : i));
// 'Ctrl+Shift+O', from the menu table or from a key press.
const keyOf = (e) => (e.ctrlKey || e.metaKey ? 'Ctrl+' : '') + (e.altKey ? 'Alt+' : '') + (e.shiftKey ? 'Shift+' : '') + e.key.toUpperCase();

function Dialog({ title, onClose, children }) {
  const box = useRef(null);
  useEffect(() => { box.current.showModal(); }, []);
  return (
    <dialog ref={box} onClose={onClose} aria-labelledby="dialog-title" onClick={(e) => { if (e.target === box.current) box.current.close(); }}>
      <div>
        <h2 id="dialog-title">{title}</h2>
        {children}
        <button type="button" onClick={() => box.current.close()}>Close</button>
      </div>
    </dialog>
  );
}

export function Shell({ app, children }) {
  const { base } = app, router = useRouter(), path = usePathname();
  const onSql = path === '/sql' || path === `${base}/sql`;   // the server draws the page at the first, the browser is at the second
  const [hint, setHint] = useState('');
  const [place, setPlace] = useState('');
  const [dialog, setDialog] = useState('');   // 'open', 'about' or 'menu'
  const [size, setSize] = useState(100);
  const [grid, setGrid] = useState(false);
  const [light, setLight] = useState('');
  const [selector, setSelector] = useState('');
  const row = useRef(null);
  const setRow = useCallback((cells) => { row.current = cells; }, []);
  const shell = useMemo(() => ({ base, setRow, setPlace }), [base, setRow]);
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
  const flipGrid = () => { setGrid(!grid); localStorage.setItem(GRID_KEY, grid ? 'off' : 'on'); };
  const pickLight = (to) => { setLight(to); document.documentElement.dataset.light = to; localStorage.setItem(LIGHT_KEY, to); };
  const pickSelector = (to) => {
    setSelector(to);
    if (to) { document.documentElement.dataset.selector = to; localStorage.setItem(SELECTOR_KEY, to); }
    else { delete document.documentElement.dataset.selector; localStorage.removeItem(SELECTOR_KEY); }
  };
  // The app's own theme is no choice at all, so it goes on following the app's row.
  const pickTheme = (to) => {
    document.cookie = `${THEME_COOKIE}=${to === app.theme.own ? '' : encodeURIComponent(to)}; path=/; max-age=${to === app.theme.own ? 0 : 31536000}; samesite=lax`;
    router.refresh();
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
      case 'view.text_larger': return resize(SIZES[Math.min(step + 1, SIZES.length - 1)]);
      case 'view.text_smaller': return resize(SIZES[Math.max(step - 1, 0)]);
      case 'view.text_normal': return resize(100);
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
        {app.home && <a className="to-home" href={app.home} title="The home page: what this site is, and what else is on it">Home</a>}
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
        <button type="button" aria-pressed={grid} title="Lines around every row and column, on or off" onClick={flipGrid}>Grid lines</button>
        <span className="do">
          {app.show && <a href={app.show} title="Its moving screens: one dial takes the whole company through its year">Watch it work</a>}
          {app.sql && <Link className="go" href={onSql ? base || '/' : `${base}/sql`} prefetch={false}>{onSql ? 'Back to the app' : 'Write a SQL query'}</Link>}
        </span>
      </header>
      <main>{children}</main>
      <footer>
        <span role="status">{hint || app.about}</span>
        <span>{place}</span>
      </footer>
      {dialog === 'open' && <Dialog title="Open a table" onClose={close}><TableList tables={app.tables} onOpen={close} /></Dialog>}
      {dialog === 'about' && (
        <Dialog title={`About ${app.title}`} onClose={close}>
          {app.about && <p>{app.about}</p>}
          <p>This web page only reads. The desktop app can change the data.</p>
          <p>Database server: {app.server}</p>
        </Dialog>
      )}
      {dialog === 'menu' && (
        <Dialog title="About this menu" onClose={close}>
          <p>This menu is the table <Link href={`${base}/tables/${encodeURIComponent(app.menuTable)}`} onClick={close}>{app.menuTable}</Link>, the same one the desktop app reads. Change its rows and reload this page to change the menu.</p>
          {app.problems.length > 0 && <><p>Rows to fix:</p><ul>{app.problems.map((p) => <li key={p}>{p}</li>)}</ul></>}
          {app.theme.id && <p>The colors are the theme {app.theme.title}, a row of the table <Link href={`${base}/tables/${encodeURIComponent(app.themeTable)}`} onClick={close}>{app.themeTable}</Link>.</p>}
          {app.theme.problems.length > 0 && <><p>Colors to fix:</p><ul>{app.theme.problems.map((p) => <li key={p}>{p}</li>)}</ul></>}
          {app.screenTable && <p>The screens it goes to are the table <Link href={`${base}/tables/${encodeURIComponent(app.screenTable)}`} onClick={close}>{app.screenTable}</Link>.</p>}
          {app.screenProblems.length > 0 && <><p>Screens to fix:</p><ul>{app.screenProblems.map((p) => <li key={p}>{p}</li>)}</ul></>}
        </Dialog>
      )}
    </Context>
  );
}
