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
import { useShell } from './Shell.jsx';

/** `onOpen` runs when a table is chosen. Enter in the box opens the first one listed. */
export function TableList({ tables, onOpen }) {
  const [sought, setSought] = useState('');
  const { base } = useShell(), router = useRouter();
  const href = (table) => `${base}/tables/${encodeURIComponent(table)}`;
  const words = sought.toLowerCase().split(/\s+/).filter(Boolean);
  const found = tables.filter((t) => words.every((w) => t.toLowerCase().includes(w)));
  const openFirst = (e) => {
    e.preventDefault();
    if (!found.length) return;
    router.push(href(found[0]));
    onOpen?.();
  };
  return (
    <div className="tables">
      <form onSubmit={openFirst}>
        <label>Find a table <input type="search" value={sought} onChange={(e) => setSought(e.target.value)} autoFocus={!!onOpen} autoComplete="off" spellCheck={false} /></label>
        <span role="status">{words.length ? `${found.length} of ${tables.length} tables` : `${tables.length} ${tables.length === 1 ? 'table' : 'tables'}`}</span>
      </form>
      {found.length
        ? <ul>{found.map((t) => <li key={t}><Link href={href(t)} prefetch={false} onClick={onOpen}>{t}</Link></li>)}</ul>
        : <p>No table has {sought.trim()} in its name.</p>}
    </div>
  );
}
