// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: one table on a page of its own
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
'use client';
import Link from 'next/link';
import { useRouter } from 'next/navigation';
import { useEffect, useRef, useState } from 'react';
import { Rows } from './Rows.jsx';
import { useShell } from './context.js';

export function Grid({ table, more, ...data }) {
  const [selected, setSelected] = useState(-1);
  const router = useRouter(), { version, t } = useShell(), read = useRef(version);
  useEffect(() => {
    if (read.current === version) return;
    read.current = version;   // a row was changed
    router.refresh();
  }, [version, router]);
  return (
    <section className="table">
      <h1>{table}</h1>
      <Rows label={table} data={data} selected={Math.min(selected, data.rows.length - 1)} onSelect={setSelected} empty={t('This table has no rows.')}>
        {more && <p><Link href={`?rows=${more}`} scroll={false} prefetch={false}>{t('Show more rows')}</Link></p>}
      </Rows>
    </section>
  );
}
