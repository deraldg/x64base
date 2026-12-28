// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: rows on banded paper: one can be selected and copied
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
'use client';
import { useEffect, useRef } from 'react';
import { useShell } from './Shell.jsx';

const STEPS = { ArrowDown: 1, ArrowUp: -1, PageDown: 20, PageUp: -20, Home: -Infinity, End: Infinity };
const count = (n) => n.toLocaleString('en-US');

/**
 * `data` is what lib/app.js reads. `total` null means there are more rows than these.
 * With several lists on a page, only the `current` one speaks in the status bar and to
 * the menu's Copy row. A null in a row shows as NULL. Children go under the last row.
 */
export function Rows({ id = 'rows', label, data, selected, onSelect, current = true, busy = false, empty, children }) {
  const { columns, rows, total, limit } = data;
  const { setRow, setPlace } = useShell();
  const body = useRef(null);

  useEffect(() => {
    if (!current) return undefined;
    setRow(rows[selected] ?? null);
    const all = total === rows.length;
    const of = all ? count(total) : `${count(rows.length)} shown, ${total === null ? 'and there are more' : `${count(total)} in all`}`;
    setPlace(selected < 0 ? `${of}${all ? (total === 1 ? ' row' : ' rows') : ''}` : `Row ${count(selected + 1)} of ${of}`);
    return () => { setRow(null); setPlace(''); };
  }, [current, selected, rows, total, setRow, setPlace]);

  const onKeyDown = (e) => {
    const step = STEPS[e.key];
    if (step === undefined || !rows.length || e.target !== e.currentTarget || e.ctrlKey || e.altKey || e.metaKey) return;
    e.preventDefault();
    const next = Math.min(Math.max(selected + step, 0), rows.length - 1);
    onSelect(next);
    body.current.rows[next].scrollIntoView({ block: 'nearest' });
  };

  return (
    <div className="paper" tabIndex={0} role="grid" aria-label={label} aria-rowcount={total ?? -1} aria-busy={busy}
         aria-activedescendant={selected < 0 || !rows.length ? undefined : `${id}-${selected}`} onKeyDown={onKeyDown}>
      <table role="presentation">
        <thead role="rowgroup">
          <tr role="row">{columns.map((c, i) => <th key={i} role="columnheader" className={c.right ? 'right' : undefined} title={c.help || undefined}>{c.caption}</th>)}</tr>
        </thead>
        <tbody role="rowgroup" ref={body}>
          {rows.map((row, r) => (
            <tr key={r} id={`${id}-${r}`} role="row" aria-selected={r === selected} onClick={() => onSelect(r)}>
              {row.map((text, c) => <td key={c} role="gridcell" className={columns[c].right ? 'right' : undefined} title={text?.length > 48 ? text : undefined}>{text ?? <span className="null">NULL</span>}</td>)}
            </tr>
          ))}
        </tbody>
      </table>
      {!rows.length && <p>{empty}</p>}
      {children}
      {!children && total !== rows.length && <p>The first {count(limit)} rows are shown. This page reads no further.</p>}
    </div>
  );
}
