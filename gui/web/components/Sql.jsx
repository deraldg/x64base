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
import { useShell } from './Shell.jsx';

const KEPT = 'x64base-web.sql';   // and the app's address: its last query, in this browser only

async function send(base, sql, rows, signal, isPublic) {
  try {
    const res = await fetch(`${base}/sql/run`, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ sql, rows }), signal });
    return await res.json();
  } catch (e) {
    if (signal.aborted) return { stopped: true };
    if (isPublic) return { error: 'The page got no answer. Check your connection, then run it again.' };
    return { error: `The web page's own server did not answer (${e.message}). See the window it was started from.` };
  }
}

/** One table: its name goes into the box, and the arrow shows its fields. */
function Table({ name, put }) {
  const { base } = useShell();
  const [open, setOpen] = useState(false);
  const [found, setFound] = useState(null);
  const toggle = async () => {
    setOpen(!open);
    if (open || found?.fields) return;
    try { setFound(await (await fetch(`${base}/sql/fields/${encodeURIComponent(name)}`)).json()); } catch { setFound({ error: 'The fields could not be read.' }); }
  };
  return (
    <li>
      <button type="button" className="fold" aria-expanded={open} aria-label={`Fields of ${name}`} onClick={toggle} />
      <button type="button" onClick={() => put(name, true)}>{name}</button>
      {open && (found?.fields
        ? <ul>{found.fields.map((f) => <li key={f.name}><button type="button" onClick={() => put(f.name)}>{f.name}</button> <span>{f.type}</span></li>)}</ul>
        : <p>{found?.error ?? 'Reading...'}</p>)}
    </li>
  );
}

export function Sql({ tables, steps, isPublic }) {
  const { base } = useShell(), key = KEPT + base;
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
    const answer = await send(base, sql, rows, stop.signal, isPublic);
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
  const count = shown?.rows?.length.toLocaleString('en-US');
  const says = running ? 'Running...'
    : shown?.stopped ? 'Stopped.'
    : shown?.rows ? `${shown.total === null ? `The first ${count} rows; there are more` : `${count} ${shown.total === 1 ? 'row' : 'rows'}`}, ${shown.ms < 1000 ? `${shown.ms} ms` : `${(shown.ms / 1000).toFixed(1)} seconds`}`
    : '';

  return (
    <section className="sql" aria-labelledby="sql-title">
      <h1 id="sql-title">SQL</h1>
      <aside aria-label="Tables"><ul>{tables.map((t) => <Table key={t} name={t} put={put} />)}</ul></aside>
      <form onSubmit={(e) => { e.preventDefault(); run(text, steps[0]); }}>
        <textarea ref={box} value={text} onChange={(e) => setText(e.target.value)} onKeyDown={onKeyDown} aria-label="Query" rows={6}
                  placeholder="SELECT ... FROM ..." spellCheck={false} autoComplete="off" autoCapitalize="off" autoFocus />
        <p>
          <button type="submit" disabled={!!running || !text.trim()} title="Ctrl+Enter">Run</button>
          <button type="button" disabled={!running} onClick={() => running.abort()}>Stop</button>
          <button type="button" disabled={!!running || !text} onClick={clear} title="Ctrl+Z brings it back">Clear</button>
          <span role="status">{says}</span>
        </p>
        {!running && shown?.error && <p className="refusal" role="alert">{shown.error}</p>}
      </form>
      {shown?.rows && (
        <Rows label="Result" data={shown} selected={selected} onSelect={setSelected} busy={!!running} empty="The query found no rows.">
          {next && <p><button type="button" className="link" disabled={!!running} onClick={() => run(shown.sql, next)}>Show up to {next.toLocaleString('en-US')} rows</button></p>}
        </Rows>
      )}
    </section>
  );
}
