// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: the menu bar, drawn from the plan lib/menu.js makes of the menu table
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
//
// Mouse and keyboard as in a desktop program and as the ARIA menu bar pattern asks:
// arrows move, Enter picks, Escape goes back a level, the underlined letter jumps. A
// gray item can be reached, and the status bar says why it is gray.
'use client';
import { useEffect, useRef, useState } from 'react';
import { useShell } from './context.js';

const starts = (whole, part) => part.every((v, i) => whole[i] === v);

function Caption({ item: { text, at } }) {
  return at < 0 ? text : <>{text.slice(0, at)}<u>{text[at]}</u>{text.slice(at + 1)}</>;
}

export function MenuBar({ bar, run, setHint }) {
  const [open, setOpen] = useState([]);   // the open menu, as positions from the bar down; [] = none
  const [home, setHome] = useState(0);    // the bar's one tab stop
  const root = useRef(null), { t } = useShell();
  const focusNext = useRef(null);         // a path to focus once the menu it is in is drawn

  useEffect(() => {
    if (!focusNext.current) return;
    root.current.querySelector(`[data-path="${focusNext.current.join('.')}"]`)?.focus();
    focusNext.current = null;
  });
  useEffect(() => {
    const away = (e) => { if (!root.current.contains(e.target)) setOpen([]); };
    document.addEventListener('pointerdown', away);
    return () => document.removeEventListener('pointerdown', away);
  }, []);

  const inMenu = (path) => path.reduce((items, i) => items[i].under, bar);
  const go = (path, nowOpen) => { focusNext.current = path; setOpen(nowOpen); if (path.length === 1) setHome(path[0]); };
  // The nth item of the menu at `path`, stepping past separators.
  const pick = (path, from, step) => {
    const items = inMenu(path), n = items.length;
    for (let i = (from + n) % n, left = n; left > 0; --left, i = (i + step + n) % n) if (!items[i].separator) return [...path, i];
    return path;
  };
  const enter = (path) => go(pick(path, 0, 1), path);
  const choose = (item, path) => {
    if (item.under) return open.length >= path.length && starts(open, path) ? setOpen(path.slice(0, -1)) : enter(path);
    if (item.why) return;
    setOpen([]);
    setHint('');
    run(item);
  };

  const onKeyDown = (e) => {
    const at = e.target.closest('[data-path]')?.dataset.path;
    if (!at || e.ctrlKey || e.altKey || e.metaKey) return;
    const path = at.split('.').map(Number), up = path.slice(0, -1), here = path.at(-1);
    const onBar = path.length === 1, item = inMenu(up)[here];
    const across = (step) => {
      const next = [(path[0] + step + bar.length) % bar.length];
      if (open.length) enter(next); else go(next, []);
    };
    const moves = {
      ArrowRight: () => (item.under && !onBar ? enter(path) : across(1)),
      ArrowLeft: () => (path.length > 2 ? go(up, up.slice(0, -1)) : across(-1)),
      ArrowDown: () => (onBar ? enter(path) : go(pick(up, here + 1, 1), up)),
      ArrowUp: () => (onBar ? go(pick(path, -1, -1), path) : go(pick(up, here - 1, -1), up)),
      Home: () => go(pick(up, 0, 1), up),
      End: () => go(pick(up, -1, -1), up),
      Escape: () => (onBar ? setOpen([]) : go(up, up.slice(0, -1))),
    };
    if (e.key === 'Tab') { setOpen([]); return; }
    if (moves[e.key]) { e.preventDefault(); moves[e.key](); return; }
    if (e.key.length !== 1 || e.key === ' ') return;
    const letter = e.key.toUpperCase(), items = inMenu(up);
    const hit = items.findIndex((i) => i.letter === letter);
    if (hit < 0) return;
    e.preventDefault();
    const found = [...up, hit];
    if (items[hit].under) enter(found);
    else if (items[hit].why) go(found, up);
    else choose(items[hit], found);
  };

  const hint = (item) => setHint([item.message && `${item.message}.`.replace(/([.)])\.$/, '$1'), item.why].filter(Boolean).join(' '));
  const draw = (items, path) => items.map((item, i) => {
    const mine = [...path, i], onBar = !path.length;
    if (item.separator) return <li key={item.id} role="separator" />;
    const isOpen = !!item.under && open.length >= mine.length && starts(open, mine);
    return (
      <li key={item.id} role="none">
        <button type="button" role="menuitem" data-path={mine.join('.')} tabIndex={onBar && i === home ? 0 : -1}
                aria-haspopup={item.under ? 'menu' : undefined} aria-expanded={item.under ? isOpen : undefined}
                aria-disabled={item.why ? true : undefined} aria-keyshortcuts={item.shortcut?.replace('Ctrl', 'Control') || undefined}
                onClick={() => choose(item, mine)} onFocus={() => { hint(item); if (onBar) setHome(i); }}
                onPointerEnter={(e) => {
                  if (e.pointerType !== 'mouse' || (onBar && !open.length)) return;
                  e.currentTarget.focus();
                  setOpen(item.under ? mine : path);
                }}>
          <span><Caption item={item} /></span>
          {!onBar && item.shortcut && <kbd>{item.shortcut}</kbd>}
        </button>
        {isOpen && <ul role="menu" aria-label={item.text}>{draw(item.under, mine)}</ul>}
      </li>
    );
  });

  return (
    <ul className="menubar" role="menubar" aria-label={t('Menu')} ref={root} onKeyDown={onKeyDown}
        onBlur={(e) => { if (!root.current.contains(e.relatedTarget)) setHint(''); }}>
      {draw(bar, [])}
    </ul>
  );
}
