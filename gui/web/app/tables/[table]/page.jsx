// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: one table's rows
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
import { Grid } from '../../../components/Grid.jsx';
import { Trouble } from '../../../components/Trouble.jsx';
import { ROW_STEPS, loadTable, speech } from '../../../lib/app.js';

const read = async ({ params, searchParams }) =>
  loadTable(decodeURIComponent((await params).table), Number((await searchParams).rows));

export async function generateMetadata(props) {
  return { title: (await read(props)).table ?? (await speech())('Not opened') };
}

export default async function TablePage(props) {
  const t = await read(props);
  if (t.error) return <Trouble what="This table can't be opened" why={t.error} />;
  const more = t.total > t.rows.length ? ROW_STEPS.find((n) => n > t.limit) : undefined;
  return <Grid key={t.table} {...t} more={more} />;
}
