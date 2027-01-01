// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: rows on banded paper: one can be selected and copied
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
'use client';
import { useEffect, useLayoutEffect, useRef, useState } from 'react';
import { useShell } from './context.js';

const STEPS = { ArrowDown: 1, ArrowUp: -1, PageDown: 20, PageUp: -20, Home: -Infinity, End: Infinity };

/**
 * `data` is what lib/app.js reads. `total` null means there are more rows than these.
 * With several lists on a page, only the `current` one speaks in the status bar and to
 * the menu's Copy row. A null in a row shows as NULL. Children go under the last row.
 * The stripes go on to the bottom of the list, as on report paper. `selector`: where the
 * strip of holes is that selects a row, "left", "right", "both" or "none"; page.css draws it.
 * When `data.edit` says the rows can be changed, the buttons and keys that do it mean this list's
 * selected row; `preset` is what a new row in it starts with, by field name.
 */
export function Rows({ id = 'rows', label, data, selected, onSelect, current = true, busy = false, empty, selector, preset, children }) {
  const { columns, rows, total, limit } = data;
  const { count, setRow, setPlace, setTarget, openForm, last, t } = useShell();
  const { edit } = data;
  const body = useRef(null);
  const rest = useRef(null);
  const [fit, setFit] = useState({});   // the height of a row, and of what is left under the last one

  useLayoutEffect(() => {
    const paper = rest.current.closest('.paper');
    const measure = () => {
      const high = rows.length ? body.current.getBoundingClientRect().height / rows.length : undefined;
      const used = rest.current.getBoundingClientRect().top - rest.current.closest('table').getBoundingClientRect().top;
      const left = Math.max(0, Math.floor(paper.clientHeight - used));
      setFit((was) => (was.high === high && was.left === left ? was : { high, left }));
    };
    const watch = new ResizeObserver(measure);
    for (const part of [paper, body.current, rest.current.parentNode]) watch.observe(part);
    return () => watch.disconnect();
  }, [rows, columns]);

  useEffect(() => {
    if (!current) return undefined;
    setRow(rows[selected] ?? null);
    const all = total === rows.length;
    const many = { n: count(rows.length), all: count(total ?? 0), at: count(selected + 1) };
    setPlace(all ? (selected >= 0 ? t('Row {at} of {all}', many) : total === 1 ? t('1 row') : t('{n} rows', many))
      : total === null ? (selected < 0 ? t('{n} shown, and there are more', many) : t('Row {at} of {n} shown, and there are more', many))
      : selected < 0 ? t('{n} shown, {all} in all', many) : t('Row {at} of {n} shown, {all} in all', many));
    return () => { setRow(null); setPlace(''); };
  }, [current, selected, rows, total, count, setRow, setPlace, t]);

  useEffect(() => {
    if (!current || !setTarget) return undefined;
    setTarget({ table: edit?.table, id: edit?.ids[selected] ?? '', preset });
    return () => setTarget(null);
  }, [current, edit, selected, preset, setTarget]);

  // A row that was just added or saved here is the selected one.
  const seen = useRef(last);
  useEffect(() => {
    if (!last || seen.current === last || last.table !== edit?.table) return;
    const at = edit.ids.indexOf(last.id);
    if (at < 0) return;
    seen.current = last;
    onSelect(at);
    body.current.rows[at].scrollIntoView({ block: 'nearest' });
  }, [last, edit, onSelect]);

  const onKeyDown = (e) => {
    const does = edit && selected >= 0 && e.target === e.currentTarget && { F2: 'save', Enter: 'save', Delete: 'delete' }[e.key];
    if (does && !e.ctrlKey && !e.altKey && !e.metaKey) { e.preventDefault(); openForm(does); return; }
    const step = STEPS[e.key];
    if (step === undefined || !rows.length || e.target !== e.currentTarget || e.ctrlKey || e.altKey || e.metaKey) return;
    e.preventDefault();
    const next = Math.min(Math.max(selected + step, 0), rows.length - 1);
    onSelect(next);
    body.current.rows[next].scrollIntoView({ block: 'nearest' });
  };

  return (
    <div className="paper" data-selector={selector || 'left'} style={{ '--high': fit.high && `${fit.high}px`, '--rows': rows.length }} tabIndex={0} role="grid" aria-label={label} aria-rowcount={total ?? -1} aria-busy={busy}
         aria-activedescendant={selected < 0 || !rows.length ? undefined : `${id}-${selected}`} onKeyDown={onKeyDown}>
      <table role="presentation">
        <thead role="rowgroup">
          <tr role="row">{columns.map((c, i) => <th key={i} role="columnheader" className={c.right ? 'right' : undefined} title={c.help || undefined}>{c.caption}</th>)}</tr>
        </thead>
        <tbody role="rowgroup" ref={body}>
          {rows.map((row, r) => (
            <tr key={r} id={`${id}-${r}`} role="row" aria-selected={r === selected} onClick={() => onSelect(r)} onDoubleClick={edit ? () => openForm('save') : undefined}>
              {row.map((text, c) => <td key={c} role="gridcell" className={columns[c].right ? 'right' : undefined} title={text?.length > 48 ? text : undefined}>{text ?? <span className="null">NULL</span>}</td>)}
            </tr>
          ))}
        </tbody>
        <tbody role="presentation">
          {(!rows.length || children || total !== rows.length) && (
            <tr role="presentation" className="say">
              <td role="presentation" colSpan={columns.length || 1}>
                {!rows.length && <p>{empty}</p>}
                {children}
                {!children && total !== rows.length && <p>{t('The first {n} rows are shown. This page reads no further.', { n: count(limit) })}</p>}
              </td>
            </tr>
          )}
          <tr role="presentation" className="rest" ref={rest} style={{ height: fit.left ?? 0 }}>{(columns.length ? columns : [0]).map((c, i) => <td key={i} role="presentation" />)}</tr>
        </tbody>
      </table>
    </div>
  );
}
