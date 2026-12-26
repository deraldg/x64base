// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: where the page starts: on the app's first designed screen, or on its tables when it has none
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
import { redirect } from 'next/navigation';
import { loadApp } from '../lib/app.js';
import Tables from './tables/page.jsx';

export default async function Home() {
  const { first } = await loadApp();
  if (first) redirect(`/screens/${encodeURIComponent(first)}`);
  return <Tables />;
}
