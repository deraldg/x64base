// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: the page where a person types SQL
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
import { Sql } from '../../components/Sql.jsx';
import { Trouble } from '../../components/Trouble.jsx';
import { ROW_STEPS, loadApp } from '../../lib/app.js';

export const metadata = { title: 'SQL' };

export default async function SqlPage() {
  const app = await loadApp();
  if (app.error) return <Trouble what="The database can't be read" why={app.error} />;
  if (!app.sql && app.public) return <Trouble what="There is no SQL page here" why="The rest of the app still works." />;
  if (!app.sql) {
    return <Trouble what="The SQL page has no login yet" why="It uses one of its own, member.ai.sqlpage, that may only read. The section The SQL page in gui/web/README.md says how the owner makes it. Then start the web page again." />;
  }
  return <Sql tables={app.tables} steps={ROW_STEPS} isPublic={app.public} />;
}
