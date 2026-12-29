// @dottalk.file v1
// subsystem: gui
// layer: host
// owns: a query from the SQL page, run and answered as JSON
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
import { LIMITS, PUBLIC, Pace, Room, visitorOf } from '../../../lib/public.js';
import { runQuery } from '../../../lib/query.js';

const refused = (status, error, headers) => Response.json({ error }, { status, headers });
const pace = new Pace(LIMITS.queriesPerMinute), room = new Room(LIMITS.queriesAtOnce, LIMITS.queriesEach);

/**
 * POST /sql/run { sql, rows }. Only this page itself may ask: a browser names the site a
 * POST comes from, and proxy.js has already refused every host but this computer. The
 * query is in no address, so it is in no history and no log. When the browser gives up
 * (Stop), request.signal stops the query on the SQL server too. On a public page
 * lib/public.js says how many a visitor may run at once and in a minute.
 */
export async function POST(request) {
  if (request.headers.get('origin') !== (PUBLIC?.origin ?? `http://${request.headers.get('host')}`)) return refused(403, 'Only the SQL page itself can send a query.');
  // A body that does not say its length is not from the page, and could be endless.
  if (!(Number(request.headers.get('content-length') ?? NaN) <= LIMITS.queryBytes)) return refused(413, `This query is too long. The most is about ${LIMITS.queryBytes.toLocaleString('en-US')} characters.`);
  let asked;
  try { asked = await request.json(); } catch { return refused(400, 'This is not a query.'); }
  if (typeof asked?.sql !== 'string' || !asked.sql.trim()) return refused(400, 'There is no query to run.');
  const who = visitorOf(request.headers.get('x-forwarded-for')), wait = pace.take(who);
  if (wait) return refused(429, `That is a lot of queries in one minute. Try again in ${wait} seconds.`, { 'Retry-After': `${wait}` });
  const leave = room.enter(who);
  if (typeof leave === 'string') return refused(429, leave);
  try { return Response.json(await runQuery(asked.sql, asked.rows, request.signal)); } finally { leave(); }
}
