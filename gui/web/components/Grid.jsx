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
import { useState } from 'react';
import { Rows } from './Rows.jsx';

export function Grid({ table, more, ...data }) {
  const [selected, setSelected] = useState(-1);
  return (
    <section className="table">
      <h1>{table}</h1>
      <Rows label={table} data={data} selected={selected} onSelect={setSelected} empty="This table has no rows.">
        {more && <p><Link href={`?rows=${more}`} scroll={false} prefetch={false}>Show more rows</Link></p>}
      </Rows>
    </section>
  );
}
