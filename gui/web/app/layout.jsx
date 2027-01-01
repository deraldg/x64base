// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: the frame every page sits in: menu, content, status bar
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
import './page.css';
import { Shell } from '../components/Shell.jsx';
import { loadApp } from '../lib/app.js';

export const dynamic = 'force-dynamic';   // every page is read from the database when it is asked for

export async function generateMetadata() {
  const { title } = await loadApp();
  return { title: { default: title, template: `%s - ${title}` } };
}

// Before anything is drawn, so that a dark page never starts with a white flash. The keys are Shell.jsx's.
const KEPT = `{ const kept = localStorage.getItem('x64base-web.light'); if (kept === 'light' || kept === 'dark') document.documentElement.dataset.light = kept;
  const where = localStorage.getItem('x64base-web.row-selector'); if (where) document.documentElement.dataset.selector = where; }`;

export default async function Layout({ children }) {
  const app = await loadApp();
  return (
    <html lang={app.language.now} style={app.theme.colors} data-stripe={app.theme.stripe} suppressHydrationWarning>
      <body><script dangerouslySetInnerHTML={{ __html: KEPT }} /><Shell app={app}>{children}</Shell></body>
    </html>
  );
}
