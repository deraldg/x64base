// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: the form that changes, adds or deletes one row of a practice copy
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
'use client';
import { useCallback, useEffect, useId, useRef, useState } from 'react';
import { Dialog } from './Dialog.jsx';
import { useShell } from './context.js';
import { word } from '../lib/words.js';

const TITLES = { save: 'Change row', add: 'Add row', delete: 'Delete row' };
const BUTTONS = { save: word('Save'), add: word('Add'), delete: word('Delete') };
const byName = (boxes) => Object.fromEntries(boxes.map((b) => [b.name, b.value]));

/** What belongs in a box, in a few words; '' when anything does. */
function says({ type, required, parent, help }, t) {
  const kind = parent ? t('a number in {table}', { table: parent }) : help || ('NFIBY'.includes(type) ? t('a number') : type === 'D' ? t('YYYY-MM-DD') : type === 'L' ? t('T or F') : '');
  return [required && t('required'), kind].filter(Boolean).join(', ');
}

function Box({ box, value, wrong, onChange }) {
  const id = useId(), { t } = useShell(), hint = says(box, t), Input = box.type === 'M' ? 'textarea' : 'input';
  return (
    <div className="box">
      <label htmlFor={id}>{box.caption}</label>
      <Input id={id} value={value} readOnly={!!box.locked} maxLength={box.type === 'C' ? box.length : undefined} spellCheck={false} autoComplete="off"
             inputMode={'NFIBY'.includes(box.type) ? 'decimal' : undefined} aria-invalid={!!wrong} aria-describedby={`${id}-says`} onChange={(e) => onChange(e.target.value)} />
      <small id={`${id}-says`} className={wrong ? 'wrong' : undefined}>{wrong || box.locked || hint}</small>
    </div>
  );
}

/** `todo` is 'save', 'add' or 'delete'; `preset` is what a new row starts with. onChanged(answer, table) when lists are out of date. */
export function RowForm({ todo, table, id, preset = {}, onChanged, onClose }) {
  const { base, t } = useShell();
  const [form, setForm] = useState(null);     // what /rows answered
  const [values, setValues] = useState({});
  const [said, setSaid] = useState({});       // { error } or { wrong }
  const [busy, setBusy] = useState(false);
  const noAnswer = useCallback(() => ({ error: t('The page got no answer. Check your connection, then try again.') }), [t]);

  useEffect(() => {
    const stop = new AbortController();
    (async () => {
      let found;
      try { found = await (await fetch(`${base}/rows?${new URLSearchParams({ table, id })}`, { signal: stop.signal })).json(); } catch { found = noAnswer(); }
      if (stop.signal.aborted) return;
      if (found.boxes && todo === 'add') {
        const given = Object.fromEntries(Object.entries(preset).map(([name, value]) => [name.toUpperCase(), value]));
        found.boxes = found.boxes.map((b) => ({ ...b, value: given[b.name.toUpperCase()] ?? b.value }));
      }
      if (found.boxes) setValues(byName(found.boxes));
      setForm(found);
    })();
    return () => stop.abort();
  }, [base, table, id, todo, preset, noAnswer]);

  // The dialog opened before the boxes were there.
  const first = useRef(null);
  useEffect(() => { first.current?.querySelector('input:not(:read-only), textarea:not(:read-only)')?.focus(); }, [form]);

  const send = async (close) => {
    if (busy) return;
    setBusy(true);
    let answer;
    try {
      const body = JSON.stringify({ todo, table, id, ...(todo === 'delete' ? {} : { values, was: byName(form.boxes) }) });
      answer = await (await fetch(`${base}/rows`, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body })).json();
    } catch { answer = noAnswer(); }
    setBusy(false);
    if (answer.changed || answer.done) onChanged(answer, table);
    if (answer.done) return close();
    setSaid(answer);
  };

  const boxes = form?.boxes;
  return (
    <Dialog title={`${t(TITLES[todo])}: ${table}`} onClose={onClose} buttons={(close) => (
      <div className="does">
        {said.error && <p className="refusal" role="alert">{said.error}</p>}
        {said.wrong && <p className="refusal" role="alert">{t('Nothing was saved. Look at the boxes marked in red.')}</p>}
        {boxes && <button type="submit" form="row-form" className="go" disabled={busy}>{t(BUTTONS[todo])}</button>}
        <button type="button" onClick={close}>{boxes ? t('Cancel') : t('Close')}</button>
      </div>
    )}>
      {!form && <p>{t('Reading...')}</p>}
      {form?.error && <p className="refusal" role="alert">{form.error}</p>}
      {boxes && (
        <form ref={first} id="row-form" className="row" noValidate onSubmit={(e) => { e.preventDefault(); const box = e.currentTarget.closest('dialog'); send(() => box.close()); }}>
          {todo === 'delete'
            ? <><p>{t('Delete this row from your copy?')}</p><dl>{boxes.filter((b) => b.value).slice(0, 6).map((b) => <div key={b.name}><dt>{b.caption}</dt><dd>{b.value}</dd></div>)}</dl></>
            : <div className="boxes">{boxes.map((b) => <Box key={b.name} box={b} value={values[b.name]} wrong={said.wrong?.[b.name]} onChange={(v) => setValues((was) => ({ ...was, [b.name]: v }))} />)}</div>}
        </form>
      )}
    </Dialog>
  );
}
