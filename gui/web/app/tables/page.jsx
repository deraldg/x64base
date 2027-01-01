// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: every table of the database, to open one
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
import { Trouble } from '../../components/Trouble.jsx';
import { TableList } from '../../components/TableList.jsx';
import { loadApp, speech } from '../../lib/app.js';

export const generateMetadata = async () => ({ title: (await speech())('Tables') });

export default async function Tables() {
  const app = await loadApp(), t = await speech();
  if (app.error) return <Trouble what="The database can't be read" why={app.error} />;
  return (
    <section className="home">
      <h1>{app.title}</h1>
      {app.about && <p>{app.about}</p>}
      {!app.bar.length && app.problems.map((p) => <p key={p}>{t('There is no menu.')} {p}</p>)}
      {!app.first && app.screenProblems.map((p) => <p key={p}>{p}</p>)}
      <TableList tables={app.tables} />
    </section>
  );
}
