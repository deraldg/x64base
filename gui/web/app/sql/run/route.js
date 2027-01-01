// @dottalk.file v1
// subsystem: gui
// layer: host
// owns: a query from the SQL page, run and answered as JSON
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
import { speech } from '../../../lib/app.js';
import { askedOf, refused } from '../../../lib/asked.js';
import { LIMITS, Pace, Room } from '../../../lib/public.js';
import { runQuery } from '../../../lib/query.js';

const pace = new Pace(LIMITS.queriesPerMinute), room = new Room(LIMITS.queriesAtOnce, LIMITS.queriesEach);

/**
 * POST /sql/run { sql, rows }. Only this page itself may ask: a browser names the site a
 * POST comes from, and proxy.js has already refused every host but this computer. The
 * query is in no address, so it is in no history and no log. When the browser gives up
 * (Stop), request.signal stops the query on the SQL server too. On a public page
 * lib/public.js says how many a visitor may run at once and in a minute.
 */
export async function POST(request) {
  const empty = ({ sql }, t) => (typeof sql === 'string' && sql.trim() ? '' : t('There is no query to run.'));
  const { no, asked, who } = await askedOf(request, { most: LIMITS.queryBytes, pace, wrong: empty });
  if (no) return no;
  const leave = room.enter(who, await speech());
  if (typeof leave === 'string') return refused(429, leave);
  try { return Response.json(await runQuery(asked.sql, asked.rows, request.signal)); } finally { leave(); }
}
