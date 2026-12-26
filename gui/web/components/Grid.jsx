// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: rows on banded paper: one can be selected and copied
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
'use client';
import Link from 'next/link';
import { useEffect, useRef, useState } from 'react';
import { useShell } from './Shell.jsx';

const STEPS = { ArrowDown: 1, ArrowUp: -1, PageDown: 20, PageUp: -20, Home: -Infinity, End: Infinity };
const count = (n) => n.toLocaleString('en-US');

export function Grid({ table, columns, rows, total, limit, more }) {
  const { setRow, setPlace } = useShell();
  const [selected, setSelected] = useState(-1);
  const body = useRef(null);

  // The menu's Copy row and the status bar both follow the selection.
  useEffect(() => {
    setRow(rows[selected] ?? null);
    const of = total === rows.length ? count(total) : `${count(rows.length)} shown, ${count(total)} in the table`;
    setPlace(selected < 0 ? `${of}${total === rows.length ? (total === 1 ? ' row' : ' rows') : ''}` : `Row ${count(selected + 1)} of ${of}`);
    return () => { setRow(null); setPlace(''); };
  }, [selected, rows, total, setRow, setPlace]);

  const onKeyDown = (e) => {
    const step = STEPS[e.key];
    if (step === undefined || !rows.length || e.ctrlKey || e.altKey || e.metaKey) return;
    e.preventDefault();
    const next = Math.min(Math.max(selected + step, 0), rows.length - 1);
    setSelected(next);
    body.current.rows[next].scrollIntoView({ block: 'nearest' });
  };

  return (
    <section className="table">
      <h1>{table}</h1>
      <div className="paper" tabIndex={0} role="grid" aria-label={table} aria-rowcount={total}
           aria-activedescendant={selected < 0 ? undefined : `row-${selected}`} onKeyDown={onKeyDown}>
        <table role="presentation">
          <thead role="rowgroup">
            <tr role="row">{columns.map((c) => <th key={c.name} role="columnheader" className={c.right ? 'right' : undefined} title={c.help || undefined}>{c.caption}</th>)}</tr>
          </thead>
          <tbody role="rowgroup" ref={body}>
            {rows.map((row, r) => (
              <tr key={r} id={`row-${r}`} role="row" aria-selected={r === selected} onClick={() => setSelected(r)}>
                {row.map((text, c) => <td key={c} role="gridcell" className={columns[c].right ? 'right' : undefined} title={text.length > 48 ? text : undefined}>{text}</td>)}
              </tr>
            ))}
          </tbody>
        </table>
        {!rows.length && <p>This table has no rows.</p>}
        {more && <p><Link href={`?rows=${more}`} scroll={false} prefetch={false}>Show more rows</Link></p>}
        {!more && total > limit && <p>The first {count(limit)} rows are shown. This page reads no further.</p>}
      </div>
    </section>
  );
}
