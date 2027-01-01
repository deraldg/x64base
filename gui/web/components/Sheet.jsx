// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: a designed screen: its tabs, its lists, and which list follows which row
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
//
// The page above it has the tabs that lead here as links. In here everything stays put
// while a row is picked or a tab is changed: only the lists that follow are read again.
'use client';
import Link from 'next/link';
import { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import { Rows } from './Rows.jsx';
import { ENGLISH } from '../lib/words.js';
import { useShell } from './context.js';

const PAUSE_MS = 120;   // a held arrow key passes many rows; the lists follow the one it stops on

/** 'Sales orders' in the middle of a sentence; 'AR invoices' stays as it is. */
const inSentence = (caption) => (/^.[a-z]/.test(caption) ? caption[0].toLowerCase() + caption.slice(1) : caption);

async function fetchList(base, id, value, rows, signal, t) {
  const asked = new URLSearchParams({ value, ...(rows ? { rows } : {}) });
  try {
    const res = await fetch(`${base}/lists/${encodeURIComponent(id)}?${asked}`, { signal });
    if (!res.ok) throw new Error(`answer ${res.status}`);
    return await res.json();
  } catch (e) {
    if (signal.aborted) return null;
    return { error: t("The web page's own server did not answer ({why}). See the window it was started from.", { why: e.message }) };
  }
}

/** `first` is { value, data } read with the page; `value` is what it must show now. */
function List({ list, value, first, current, more, onPick }) {
  const { base, version, t } = useShell();
  const [shown, setShown] = useState(first ? { ...first, version } : { value: null, data: { columns: [], rows: [], total: 0, limit: 0 } });
  const [steps, setSteps] = useState({ value, rows: 0 });
  const start = list.leads ? 0 : -1;           // a list that others follow always has a row selected
  const [selected, setSelected] = useState(start);
  const rows = steps.value === value ? steps.rows : 0;   // another row above: back to the first rows
  const stale = shown.value !== value || (shown.rows ?? 0) !== rows || shown.version !== version;   // version: a row was changed

  useEffect(() => {
    if (!stale) return undefined;
    const stop = new AbortController();
    const timer = setTimeout(async () => {
      const data = await fetchList(base, list.id, value, rows, stop.signal, t);
      if (!data) return;
      if (shown.value !== value) setSelected(start);
      else if (data.rows) setSelected((was) => Math.min(was, data.rows.length - 1 < 0 ? start : data.rows.length - 1));
      setShown({ value, rows, version, data });
    }, shown.value === null ? 0 : PAUSE_MS);
    return () => { clearTimeout(timer); stop.abort(); };
  }, [base, list.id, value, rows, version, stale, shown.value, start, t]);

  const { data } = shown;
  // What the lists below follow: the selected row's fields, by name.
  useEffect(() => {
    onPick(list.id, Object.fromEntries(Object.entries(data.keys ?? {}).map(([name, all]) => [name, all[selected] ?? ''])));
  }, [list.id, data, selected, onPick]);

  const field = list.follows?.field;
  const preset = useMemo(() => (field && value ? { [field]: value } : {}), [field, value]);   // a new line belongs to the row above

  if (data.error) return <p className="note" role="alert">{data.error}</p>;
  const step = data.total === data.rows.length ? undefined : more.find((n) => n > data.limit);
  const none = shown.value === null ? t('Reading...') : list.follows ? t('There are no {list} for the selected row.', { list: t.code === ENGLISH ? inSentence(list.caption) : list.caption }) : t('This list has no rows.');
  return (
    <Rows id={list.id} label={list.caption} data={data} selected={data.rows.length ? selected : -1} onSelect={setSelected} current={current} busy={stale} empty={none} selector={list.selector} preset={preset}>
      {step && <p><button type="button" className="link" onClick={() => setSteps({ value, rows: step })}>{t('Show more rows')}</button></p>}
    </Rows>
  );
}

function Nav({ row, label }) {
  const { base } = useShell();
  const here = useRef(null);
  useEffect(() => { here.current.scrollIntoView({ block: 'nearest', inline: 'center' }); }, []);   // on a phone the tabs scroll
  return (
    <nav className="tabs" aria-label={label}>
      {row.map((tab) => <Link key={tab.id} ref={tab.current ? here : undefined} href={`${base}/screens/${encodeURIComponent(tab.id)}`} prefetch={false} aria-current={tab.current ? 'page' : undefined}>{tab.caption}</Link>)}
    </nav>
  );
}

/** What loadSheet() of lib/app.js reads, and the row counts "Show more rows" goes through. */
export function Sheet({ path, tabs, body, open: opened, lists, more }) {
  const { t } = useShell();
  const [open, setOpen] = useState(opened);
  const [picked, setPicked] = useState({});    // list id -> the selected row's shared fields
  const [current, setCurrent] = useState('');  // the list last clicked or tabbed into; '' = the first
  const onPick = useCallback((list, keys) => setPicked((was) => ({ ...was, [list]: keys })), []);

  const firstList = (part) => (part.kind === 'grid' ? part.id : part.under.map(firstList).find(Boolean));
  const here = current || firstList(body);
  const show = (set, page) => {
    setOpen((was) => ({ ...was, [set]: page }));
    // The address names the tab, so a reload or a bookmark comes back to it.
    window.history.replaceState(null, '', `/screens/${encodeURIComponent(page)}`);
  };

  const draw = (part) => {
    const style = { flexGrow: part.weight };
    if (part.kind === 'label') return <p key={part.id} className="note">{part.caption}</p>;
    if (part.kind === 'grid') {
      const above = part.list.follows, first = lists[part.id];
      const value = above ? picked[above.list]?.[above.field] ?? first?.value ?? '' : '';
      return (
        <div key={part.id} className="list" style={style} onFocus={() => setCurrent(part.id)} onPointerDown={() => setCurrent(part.id)}>
          <List list={part.list} value={value} first={first} current={here === part.id} more={more} onPick={onPick} />
        </div>
      );
    }
    if (part.kind === 'pageset') {
      const page = part.under.find((p) => p.id === open[part.id]);
      return (
        <div key={part.id} className="pages" style={style}>
          <TabList id={part.id} pages={part.under} open={page.id} onOpen={(p) => show(part.id, p)} />
          <div key={page.id} id={`${part.id}-page`} role="tabpanel" aria-label={page.caption} className={page.flow === 'row' ? 'across' : 'down'}>
            {page.under.map(draw)}
          </div>
        </div>
      );
    }
    return <div key={part.id} style={style} className={part.flow === 'row' ? 'across' : 'down'}>{part.under.map(draw)}</div>;
  };

  return (
    <section className="screen" aria-labelledby="screen-title">
      <h1 id="screen-title" className="unseen">{path}</h1>
      {tabs.map((row, i) => <Nav key={i} row={row} label={i ? t('Lists') : t('Screens')} />)}
      {draw({ ...body, weight: 1 })}
    </section>
  );
}

function TabList({ id, pages, open, onOpen }) {
  const onKeyDown = (e) => {
    const at = pages.findIndex((p) => p.id === open), n = pages.length;
    const to = { ArrowRight: (at + 1) % n, ArrowLeft: (at - 1 + n) % n, Home: 0, End: n - 1 }[e.key];
    if (to === undefined || e.ctrlKey || e.altKey || e.metaKey) return;
    e.preventDefault();
    onOpen(pages[to].id);
    e.currentTarget.children[to].focus();
  };
  return (
    <div className="tabs" role="tablist" onKeyDown={onKeyDown}>
      {pages.map((p) => (
        <button key={p.id} type="button" role="tab" aria-selected={p.id === open} aria-controls={`${id}-page`} tabIndex={p.id === open ? 0 : -1} onClick={() => onOpen(p.id)}>{p.caption}</button>
      ))}
    </div>
  );
}
