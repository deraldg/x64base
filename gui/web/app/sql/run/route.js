// @dottalk.file v1
// subsystem: gui
// layer: host
// owns: a query from the SQL page, run and answered as JSON
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
import { runQuery } from '../../../lib/query.js';

const LONGEST = 100_000;   // bytes
const refused = (status, error) => Response.json({ error }, { status });

/**
 * POST /sql/run { sql, rows }. Only this page itself may ask: a browser names the site a
 * POST comes from, and proxy.js has already refused every host but this computer. The
 * query is in no address, so it is in no history and no log. When the browser gives up
 * (Stop), request.signal stops the query on the SQL server too.
 */
export async function POST(request) {
  if (request.headers.get('origin') !== `http://${request.headers.get('host')}`) return refused(403, 'Only the SQL page itself can send a query.');
  if (!(Number(request.headers.get('content-length')) <= LONGEST)) return refused(413, 'This query is too long.');
  let asked;
  try { asked = await request.json(); } catch { return refused(400, 'This is not a query.'); }
  if (typeof asked?.sql !== 'string' || !asked.sql.trim()) return refused(400, 'There is no query to run.');
  return Response.json(await runQuery(asked.sql, asked.rows, request.signal));
}
