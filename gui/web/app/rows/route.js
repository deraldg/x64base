// @dottalk.file v1
// subsystem: gui
// layer: host
// owns: one row of a practice copy: its form, and what the form sends back
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
import { speech } from '../../lib/app.js';
import { askedOf, refused } from '../../lib/asked.js';
import { changeRow, formOf } from '../../lib/edit.js';
import { LIMITS, Pace } from '../../lib/public.js';

const pace = new Pace(LIMITS.changesPerMinute);

/** GET /rows?table=<name>&id=<the row's key, or nothing for a new row> */
export async function GET(request) {
  const asked = request.nextUrl.searchParams;
  return Response.json(await formOf(asked.get('table') ?? '', asked.get('id') ?? ''));
}

/** POST /rows: what changeRow() of lib/edit.js takes. */
export async function POST(request) {
  const { no, asked } = await askedOf(request, { most: LIMITS.changeBytes, pace });
  if (no) return no;
  const { todo, table, id = '', values = {}, was = {} } = asked, plain = (o) => o && typeof o === 'object';
  if (!['save', 'add', 'delete'].includes(todo) || typeof table !== 'string' || typeof id !== 'string' || !plain(values) || !plain(was)) return refused(400, (await speech())('This is not a request this page sends.'));
  return Response.json(await changeRow({ todo, table, id, values, was }));
}
