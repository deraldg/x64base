// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: one designed screen
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
import { Sheet } from '../../../components/Sheet.jsx';
import { Trouble } from '../../../components/Trouble.jsx';
import { ROW_STEPS, loadSheet, speech } from '../../../lib/app.js';

const read = async ({ params }) => loadSheet(decodeURIComponent((await params).screen));

export async function generateMetadata(props) {
  return { title: (await read(props)).path ?? (await speech())('Not opened') };
}

export default async function ScreenPage(props) {
  const sheet = await read(props);
  if (sheet.error) return <Trouble what="This screen can't be opened" why={sheet.error} />;
  return <Sheet key={sheet.id} {...sheet} more={ROW_STEPS} />;
}
