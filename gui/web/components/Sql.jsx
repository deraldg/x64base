// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: the SQL box, Run and Stop, the tables beside it and the rows below
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
'use client';
import { useEffect, useRef, useState } from 'react';
import { asWord, askedBy } from '../lib/sql.js';
import { Rows } from './Rows.jsx';
import { useShell } from './context.js';

const KEPT = 'x64base-web.sql';   // and the app's address: its last query, in this browser only

async function send(base, sql, rows, signal, isPublic, t) {
  try {
    const res = await fetch(`${base}/sql/run`, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ sql, rows }), signal });
    return await res.json();
  } catch (e) {
    if (signal.aborted) return { stopped: true };
    if (isPublic) return { error: t('The page got no answer. Check your connection, then run it again.') };
    return { error: t("The web page's own server did not answer ({why}). See the window it was started from.", { why: e.message }) };
  }
}

/** One table: its name goes into the box, and the arrow shows its fields. */
function Table({ name, put }) {
  const { base, t } = useShell();
  const [open, setOpen] = useState(false);
  const [found, setFound] = useState(null);
  const toggle = async () => {
    setOpen(!open);
    if (open || found?.fields) return;
    try { setFound(await (await fetch(`${base}/sql/fields/${encodeURIComponent(name)}`)).json()); } catch { setFound({ error: t('The fields could not be read.') }); }
  };
  return (
    <li>
      <button type="button" className="fold" aria-expanded={open} aria-label={t('Fields of {table}', { table: name })} onClick={toggle} />
      <button type="button" onClick={() => put(name, true)}>{name}</button>
      {open && (found?.fields
        ? <ul>{found.fields.map((f) => <li key={f.name}><button type="button" onClick={() => put(f.name)}>{f.name}</button> <span>{f.type}</span></li>)}</ul>
        : <p>{found?.error ?? t('Reading...')}</p>)}
    </li>
  );
}

export function Sql({ tables, steps, isPublic }) {
  const { base, count, t } = useShell(), key = KEPT + base;
  const [text, setText] = useState('');
  const [shown, setShown] = useState(null);     // the last answer, with the `sql` it is for
  const [running, setRunning] = useState(null); // an AbortController while a query runs
  const [selected, setSelected] = useState(-1);
  const box = useRef(null);

  // A link can bring a query. It only goes into the box: the person reads it and presses Run.
  useEffect(() => { setText(askedBy(location.hash) || (localStorage.getItem(key) ?? '')); }, [key]);

  const run = async (sql, rows) => {
    if (running || !sql.trim()) return;
    const stop = new AbortController();
    setRunning(stop);
    localStorage.setItem(key, text);
    const answer = await send(base, sql, rows, stop.signal, isPublic, t);
    setSelected(-1);
    setShown({ ...answer, sql });
    setRunning(null);
  };
  // As if typed in place of what is selected, so Ctrl+Z takes it back; setRangeText would empty that memory.
  const type = (words) => {
    const area = box.current;
    area.focus();
    if (!document.execCommand(words ? 'insertText' : 'delete', false, words)) area.setRangeText(words, area.selectionStart, area.selectionEnd, 'end');
    setText(area.value);
  };
  const put = (name, table = false) => {
    const { value, selectionStart, selectionEnd } = box.current;
    type(table && !value.trim() ? `SELECT * FROM ${name}` : asWord(value.slice(0, selectionStart), name, value.slice(selectionEnd)));
  };
  const clear = () => { box.current.select(); type(''); };
  const onKeyDown = (e) => {
    if (e.key !== 'Enter' || !(e.ctrlKey || e.metaKey)) return;
    e.preventDefault();
    run(text, steps[0]);
  };

  const next = shown?.rows && shown.total === null ? steps.find((n) => n > shown.limit) : undefined;
  const many = shown?.rows && count(shown.rows.length);
  const says = running ? t('Running...')
    : shown?.stopped ? t('Stopped.')
    : shown?.rows ? [shown.total === null ? t('The first {n} rows; there are more', { n: many }) : shown.total === 1 ? t('1 row') : t('{n} rows', { n: many }),
      shown.ms < 1000 ? `${shown.ms} ms` : t('{n} seconds', { n: (shown.ms / 1000).toFixed(1) })].join(', ')
    : '';

  return (
    <section className="sql" aria-labelledby="sql-title">
      <h1 id="sql-title">SQL</h1>
      <aside aria-label={t('Tables')}><ul>{tables.map((name) => <Table key={name} name={name} put={put} />)}</ul></aside>
      <form onSubmit={(e) => { e.preventDefault(); run(text, steps[0]); }}>
        <textarea ref={box} value={text} onChange={(e) => setText(e.target.value)} onKeyDown={onKeyDown} aria-label={t('Query')} rows={6}
                  placeholder="SELECT ... FROM ..." spellCheck={false} autoComplete="off" autoCapitalize="off" autoFocus />
        <p>
          <button type="submit" disabled={!!running || !text.trim()} title="Ctrl+Enter">{t('Run')}</button>
          <button type="button" disabled={!running} onClick={() => running.abort()}>{t('Stop')}</button>
          <button type="button" disabled={!!running || !text} onClick={clear} title={t('Ctrl+Z brings it back')}>{t('Clear')}</button>
          <span role="status">{says}</span>
        </p>
        {!running && shown?.error && <p className="refusal" role="alert">{shown.error}</p>}
      </form>
      {shown?.rows && (
        <Rows label={t('Result')} data={shown} selected={selected} onSelect={setSelected} busy={!!running} empty={t('The query found no rows.')}>
          {next && <p><button type="button" className="link" disabled={!!running} onClick={() => run(shown.sql, next)}>{t('Show up to {n} rows', { n: count(next) })}</button></p>}
        </Rows>
      )}
    </section>
  );
}
