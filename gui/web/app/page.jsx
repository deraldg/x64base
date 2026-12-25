// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: the first page: every table, to open one
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
import { Trouble } from '../components/Trouble.jsx';
import { TableList } from '../components/TableList.jsx';
import { loadApp } from '../lib/app.js';

export default async function Home() {
  const app = await loadApp();
  if (app.error) return <Trouble what="The database can't be read" why={app.error} />;
  return (
    <section className="home">
      <h1>{app.title}</h1>
      {app.about && <p>{app.about}</p>}
      {!app.bar.length && app.problems.map((p) => <p key={p}>There is no menu. {p}</p>)}
      <TableList tables={app.tables} />
    </section>
  );
}
