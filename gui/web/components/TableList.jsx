// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: the list of tables, with a box that narrows it
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
'use client';
import Link from 'next/link';
import { useRouter } from 'next/navigation';
import { useState } from 'react';
import { useShell } from './context.js';

/** `onOpen` runs when a table is chosen. Enter in the box opens the first one listed. */
export function TableList({ tables, onOpen }) {
  const [sought, setSought] = useState('');
  const { base, t } = useShell(), router = useRouter();
  const href = (table) => `${base}/tables/${encodeURIComponent(table)}`;
  const words = sought.toLowerCase().split(/\s+/).filter(Boolean);
  const found = tables.filter((name) => words.every((w) => name.toLowerCase().includes(w)));
  const openFirst = (e) => {
    e.preventDefault();
    if (!found.length) return;
    router.push(href(found[0]));
    onOpen?.();
  };
  return (
    <div className="tables">
      <form onSubmit={openFirst}>
        <label>{t('Find a table')} <input type="search" value={sought} onChange={(e) => setSought(e.target.value)} autoFocus={!!onOpen} autoComplete="off" spellCheck={false} /></label>
        <span role="status">{words.length ? t('{n} of {all} tables', { n: found.length, all: tables.length }) : tables.length === 1 ? t('1 table') : t('{n} tables', { n: tables.length })}</span>
      </form>
      {found.length
        ? <ul>{found.map((name) => <li key={name}><Link href={href(name)} prefetch={false} onClick={onOpen}>{name}</Link></li>)}</ul>
        : <p>{t('No table has {words} in its name.', { words: sought.trim() })}</p>}
    </div>
  );
}
