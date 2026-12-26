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

export default async function Layout({ children }) {
  return (
    <html lang="en">
      <body><Shell app={await loadApp()}>{children}</Shell></body>
    </html>
  );
}
