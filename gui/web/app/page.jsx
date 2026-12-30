// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: where the page starts: on the app's first designed screen or table, or on the list of its tables
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
import { redirect } from 'next/navigation';
import { loadApp } from '../lib/app.js';
import Tables from './tables/page.jsx';

export default async function Home() {
  const { base, first, firstTable } = await loadApp();
  if (first) redirect(`${base}/screens/${encodeURIComponent(first)}`);
  if (firstTable) redirect(`${base}/tables/${encodeURIComponent(firstTable)}`);
  return <Tables />;
}
