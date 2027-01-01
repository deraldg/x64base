// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: a box over the page
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
'use client';
import { useEffect, useRef } from 'react';
import { useShell } from './context.js';

/** A box over the page. `buttons`, when given, stand in place of Close; they get what closes the box. */
export function Dialog({ title, onClose, buttons, children }) {
  const box = useRef(null), { t } = useShell();
  useEffect(() => { box.current.showModal(); }, []);
  return (
    <dialog ref={box} onClose={onClose} aria-labelledby="dialog-title" onClick={(e) => { if (e.target === box.current) box.current.close(); }}>
      <div>
        <h2 id="dialog-title">{title}</h2>
        {children}
        {buttons ? buttons(() => box.current.close()) : <button type="button" onClick={() => box.current.close()}>{t('Close')}</button>}
      </div>
    </dialog>
  );
}
