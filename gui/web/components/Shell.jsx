// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: what every page shares: the menu's commands, the practice copy's buttons, the dialogs, the preferences (text size, theme, light or dark, grid lines, row selector, language, region, date format) and the status bar
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
'use client';
import Link from 'next/link';
import { usePathname, useRouter } from 'next/navigation';
import { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import { Dialog } from './Dialog.jsx';
import { MenuBar } from './MenuBar.jsx';
import { RowForm } from './RowForm.jsx';
import { Context } from './context.js';
import { TableList } from './TableList.jsx';
import { DATE_COOKIE, FORMATS, REGION_COOKIE, countLike, dayLike, numberLike, styleOf } from '../lib/region.js';
import { CLOCK_COOKIE, ZONE_COOKIE, zoneNames, zoneTitle } from '../lib/zone.js';
import { THEME_COOKIE } from '../lib/theme.js';
import { ENGLISH, LANGUAGE_COOKIE, speaker } from '../lib/words.js';

const SIZES = [80, 90, 100, 110, 125, 150, 175, 200];   // percent
const SIZE_KEY = 'x64base-web.text-size';
const LIGHT_KEY = 'x64base-web.light';   // 'light' or 'dark'; anything else is the computer's choice
const SELECTOR_KEY = 'x64base-web.row-selector';   // a side for every list; without it, as each screen says
const GRID_KEY = 'x64base-web.grid-lines';
// Keys the browser has its own good use for. They still do what the menu says.
const BROWSER_KEYS = new Set(['view.text_larger', 'view.text_smaller', 'view.text_normal']);

const items = (list) => list.flatMap((i) => (i.under ? items(i.under) : i));
// 'Ctrl+Shift+O', from the menu table or from a key press.
const keyOf = (e) => (e.ctrlKey || e.metaKey ? 'Ctrl+' : '') + (e.altKey ? 'Alt+' : '') + (e.shiftKey ? 'Shift+' : '') + e.key.toUpperCase();

export function Shell({ app, children }) {
  const { base } = app, router = useRouter(), path = usePathname();
  const onSql = path === '/sql' || path === `${base}/sql`;   // the server draws the page at the first, the browser is at the second
  const t = useMemo(() => speaker(app.words, app.language.now), [app.words, app.language.now]);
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
    if (!to?.table) return setHint(to ? t('This list only shows what the tables hold, so its rows are changed where they come from.') : t('Open a screen or a table first.'));
    if (todo !== 'add' && !to.id) return setHint(t('Click a row first.'));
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
    } catch { answer = { error: t('The page got no answer. Check your connection, then try again.') }; }
    if (!answer.error) return location.reload();   // every list, and the menu, from the other data
    setBusy('');
    setHint(answer.error);
  };
  const thousands = app.region?.style.thousands;
  const shell = useMemo(() => ({ base, t, count: (n) => countLike(n, thousands && { thousands }), setRow, setPlace, setTarget, openForm, version, last }), [base, t, thousands, setRow, setTarget, openForm, version, last]);
  const close = useCallback(() => setDialog(''), []);
  const tableLink = (name) => <Link key={name} href={`${base}/tables/${encodeURIComponent(name)}`} onClick={close}>{name}</Link>;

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
  // The server can't see a browser's time zone, so the page says it once, and the lists are read again.
  const { auto: askZone, computer: toldZone, person: zone = '', own: ownZone = 'UTC' } = app.zone ?? {};
  useEffect(() => {
    const mine = askZone && Intl.DateTimeFormat().resolvedOptions().timeZone;
    if (mine && mine !== toldZone && navigator.cookieEnabled) pickRegion(CLOCK_COOKIE, mine);
  }, [askZone, toldZone]);   // eslint-disable-line react-hooks/exhaustive-deps
  // The lines of the Preferences window: each uses what the header and the View menu use.
  const settings = {
    TEXT_SIZE: { now: size === 100 ? '' : String(size), pick: (to) => resize(Number(to) || 100), choices: SIZES.filter((n) => n !== 100).map((n) => ({ value: String(n), text: `${n}%` })) },
    THEME: {
      now: app.theme.id === app.theme.own ? '' : app.theme.id, pick: (to) => pickTheme(to || app.theme.own),
      unset: app.theme.own && ` (${t(app.theme.all.find((a) => a.id === app.theme.own)?.title ?? '')})`,
      choices: app.theme.all.filter((a) => a.id !== app.theme.own).map((a) => ({ value: a.id, text: t(a.title) })),
    },
    LIGHT: { now: light, pick: pickLight },
    GRID_LINES: { now: grid ? 'on' : '', pick: (to) => pickGrid(to === 'on') },
    ROW_SELECTOR: { now: selector, pick: pickSelector },
    LANGUAGE: {
      now: app.language.person, pick: (to) => keep(LANGUAGE_COOKIE, to), unset: `: ${app.language.all?.[app.language.own]}`,
      choices: Object.entries(app.language.all ?? {}).map(([value, text]) => ({ value, text })),
    },
    REGION: {
      now: regions.find((r) => r.id === person)?.id ?? '', pick: (to) => pickRegion(REGION_COOKIE, to), unset: own && `: ${t(own.title)}`,
      choices: regions.map((r) => ({ value: r.id, text: `${t(r.title)}: ${dayLike(r.style)}, ${numberLike(r.style)}` })).sort((a, b) => a.text.localeCompare(b.text, t.code)),
    },
    TIME_ZONE: {
      now: zone, pick: (to) => pickRegion(ZONE_COOKIE, to), unset: `: ${zoneTitle(ownZone)}`,
      choices: dialog === 'prefs' ? zoneNames(zone).map((value) => ({ value, text: zoneTitle(value) })) : [],
    },
    DATE_FORMAT: { now: Object.hasOwn(FORMATS, format) ? format : '', pick: (to) => pickRegion(DATE_COOKIE, to), unset: `: ${dated('')}`, example: dated },
  };
  const copyRow = async () => {
    if (!row.current) return setHint(t('Click a row first, then copy it.'));
    try {
      await navigator.clipboard.writeText(row.current.map((text) => (text ?? '').trim()).join('\t'));
      setHint(t('The row is on the clipboard.'));
    } catch { setHint(t('The browser did not allow copying.')); }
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
        {app.home && <a className="to-home" href={app.home} title={t('The home page: what this site is, and what else is on it')}><img src="/favicon.ico" width="18" height="18" alt="" />{t('Home')}</a>}
        {app.bar.length > 0 && <MenuBar bar={app.bar} run={run} setHint={setHint} />}
        <Link href={base || '/'}>{app.title}</Link>
        {app.apps.length > 0 && (
          <select aria-label={t('Other databases')} title={t('Another database, with its own app')} value="" onChange={(e) => location.assign(e.target.value)}>
            <option value="" hidden>{t('Other databases')}</option>
            {app.apps.map((a) => a.base !== base && <option key={a.base} value={a.base || '/'}>{a.title}</option>)}
            {app.apps.some((a) => a.show) && (
              <optgroup label={t('Watch a company work')}>
                {app.apps.map((a) => a.show && <option key={a.show} value={a.show}>{a.title}</option>)}
              </optgroup>
            )}
          </select>
        )}
        {app.theme.all.length > 1 && (
          <select aria-label={t('Theme')} title={t('The colors of this page, in this browser')} value={app.theme.id} onChange={(e) => pickTheme(e.target.value)}>
            {!app.theme.id && <option value="">{t('Theme')}</option>}
            {app.theme.all.map((a) => <option key={a.id} value={a.id}>{t(a.title)}</option>)}
          </select>
        )}
        <select aria-label={t('Light or dark')} title={t('Light or dark; System default follows this computer')} value={light} onChange={(e) => pickLight(e.target.value)}>
          <option value="">{t('System default')}</option>
          <option value="light">{t('Light')}</option>
          <option value="dark">{t('Dark')}</option>
        </select>
        <select aria-label={t('Row selector')} title={t('Where the holes are that you click to select a row')} value={selector} onChange={(e) => pickSelector(e.target.value)}>
          <option value="">{t('Row selector')}</option>
          <option value="left">{t('Holes: left')}</option>
          <option value="right">{t('Holes: right')}</option>
          <option value="both">{t('Holes: both')}</option>
          <option value="none">{t('Holes: none')}</option>
        </select>
        <button type="button" aria-pressed={grid} title={t('Lines around every row and column, on or off')} onClick={() => pickGrid(!grid)}>{t('Grid lines')}</button>
        <span className="do">
          {app.show && <a href={app.show} title={t('Its moving screens: one dial takes the whole company through its year')}>{t('Watch it work')}</a>}
          {app.practice && !practicing && <button type="button" disabled={!!busy} title={t('You get a copy of this data that is only yours, to change as you like')} onClick={() => practice('begin')}>{busy === 'begin' ? t('Making your copy...') : t('Try editing')}</button>}
          {app.sql && <Link className="go" href={onSql ? base || '/' : `${base}/sql`} prefetch={false}>{onSql ? t('Back to the app') : t('Write a SQL query')}</Link>}
        </span>
      </header>
      {practicing && (
        <div className="practice" role="region" aria-label={t('Your practice copy')}>
          <p><strong>{t('This copy is only yours.')}</strong> {t('Nobody else sees your changes.')}</p>
          {!onSql && <><button type="button" onClick={() => openForm('save')}>{t('Change row')}</button><button type="button" onClick={() => openForm('add')}>{t('Add row')}</button><button type="button" onClick={() => openForm('delete')}>{t('Delete row')}</button></>}
          <button type="button" className="go" disabled={!!busy} title={t('Your changes go, and the first data come back')} onClick={() => practice('refresh')}>{busy === 'refresh' ? t('Putting it back...') : t('Refresh data')}</button>
          <button type="button" disabled={!!busy} title={t('Back to the page as everybody sees it')} onClick={() => practice('end')}>{t('Stop editing')}</button>
        </div>
      )}
      {app.practice === 'lost' && (
        <div className="practice" role="status">
          <p>{t('Your practice copy was put away, because it was not used for a while. This is the data as everybody sees it.')}</p>
          <button type="button" disabled={!!busy} onClick={() => practice('end')}>{t('OK')}</button>
        </div>
      )}
      <main>{children}</main>
      <footer>
        <span role="status">{hint || app.about}</span>
        <span>{place}</span>
      </footer>
      {form && <RowForm key={`${form.todo} ${form.table} ${form.id}`} {...form} onChanged={changed} onClose={closeForm} />}
      {dialog === 'open' && <Dialog title={t('Open a table')} onClose={close}><TableList tables={app.tables} onOpen={close} /></Dialog>}
      {dialog === 'prefs' && (
        <Dialog title={t('Preferences')} onClose={close}>
          <div className="prefs">
            {app.prefs.map(({ id, caption, unset, message, choices }) => {
              const s = settings[id];
              return (
                <label key={id} title={t(message)}>
                  <span>{t(caption)}</span>
                  <select value={s.now} onChange={(e) => s.pick(e.target.value)}>
                    <option value="">{t(unset)}{s.unset}</option>
                    {(s.choices ?? choices.map((c) => ({ ...c, text: t(c.text) }))).map((c) => <option key={c.value} value={c.value}>{c.text}{s.example && `: ${s.example(c.value)}`}</option>)}
                  </select>
                </label>
              );
            })}
          </div>
          <p>{t('A change shows at once, and holds for this browser.')}{app.language.now !== ENGLISH && ` ${t('These words were translated by a machine, and no native speaker has checked them.')}`}</p>
        </Dialog>
      )}
      {dialog === 'about' && (
        <Dialog title={t('About {app}', { app: app.title })} onClose={close}>
          {app.about && <p>{app.about}</p>}
          <p>{app.practice ? t('Everybody sees the same data here, and nobody can change it. Try editing gives you a copy that is only yours. It is put away after 30 quiet minutes.') : t('This web page only reads. The desktop app can change the data.')}</p>
          <p>{t('Database server: {server}', { server: app.server })}</p>
        </Dialog>
      )}
      {dialog === 'menu' && (
        <Dialog title={t('About this menu')} onClose={close}>
          <p>{t.parts('This menu is the table {table}, the same one the desktop app reads. Change its rows and reload this page to change the menu.', { table: tableLink(app.menuTable) })}</p>
          {app.problems.length > 0 && <><p>{t('Rows to fix:')}</p><ul>{app.problems.map((p) => <li key={p}>{p}</li>)}</ul></>}
          {app.theme.id && <p>{t.parts('The colors are the theme {theme}, a row of the table {table}.', { theme: t(app.theme.title), table: tableLink(app.themeTable) })}</p>}
          {app.theme.problems.length > 0 && <><p>{t('Colors to fix:')}</p><ul>{app.theme.problems.map((p) => <li key={p}>{p}</li>)}</ul></>}
          {app.region?.problems.length > 0 && <><p>{t('Regions to fix:')}</p><ul>{app.region.problems.map((p) => <li key={p}>{p}</li>)}</ul></>}
          {app.prefs.length > 0 && <p>{t.parts('The lines of Edit, Preferences are the table {table}.', { table: tableLink(app.prefsTable) })}</p>}
          {app.screenTable && <p>{t.parts('The screens it goes to are the table {table}.', { table: tableLink(app.screenTable) })}</p>}
          {app.screenProblems.length > 0 && <><p>{t('Screens to fix:')}</p><ul>{app.screenProblems.map((p) => <li key={p}>{p}</li>)}</ul></>}
        </Dialog>
      )}
    </Context>
  );
}
