// @dottalk.file v1
// subsystem: gui
// layer: host
// owns: the address where a program sends SQL and gets JSON
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
import { ServerError, TooLarge } from '../../../../../bindings/js/src/index.js';
import { API, Refusals, answerText, loginOf, readAsked } from '../../../lib/api.js';
import { thisApp } from '../../../lib/app.js';
import { CannotRead, openAs } from '../../../lib/connection.js';
import { PUBLIC, Room } from '../../../lib/public.js';

const JSON_TYPE = { 'Content-Type': 'application/json; charset=utf-8' };
const refused = (status, error, state, headers) => Response.json({ error, state }, { status, headers });
const refusals = new Refusals(), room = new Room(API.atOnce, API.each);
let logins = Promise.resolve();

/** Runs `work` after the logins before it, so each one knows which were refused. */
function inTurn(work) {
  const run = logins.then(work);
  logins = run.catch(() => {});
  return run;
}

/** A connection for this login, or the answer that says why there is none. */
async function connected(login) {
  const wait = refusals.check(login);
  if (wait === 'refused') return refused(401, 'The SQL server refused this member and token less than a minute ago.', '28000');
  if (wait) return refused(429, `Several logins were refused. Try again in ${wait} seconds.`, undefined, { 'Retry-After': `${wait}` });
  // The server's own time limit is 300 seconds unless its settings say otherwise.
  try { return await openAs((await thisApp()).database, login.member, login.token, 'x64base-web-api', { timeoutMs: 310_000 }); } catch (e) { return noConnection(e, login); }
}

/** Why no connection was made, as an answer. */
function noConnection(e, login) {
  if (e instanceof ServerError && e.state === '28000') {
    refusals.add(login);
    return refused(401, 'The SQL server refused this member and token.', e.state);
  }
  if (e instanceof ServerError && e.state === '53300') return refused(503, 'The SQL server has no free connection. Try again in a moment.', e.state, { 'Retry-After': '1' });
  if (e instanceof ServerError || e instanceof CannotRead) return refused(503, e.message, e.state);
  return refused(503, `No connection to the SQL server: ${e.code ?? e.message}`);
}

/**
 * POST /api/sql { sql, maxRows, numbers } with the member and token as Basic
 * authentication. For programs on this computer: proxy.js refuses every other host, a
 * browser names the site a POST comes from and is refused here, and a public page has no
 * such address. When the program gives up, its query is stopped on the SQL server too.
 */
export async function POST(request) {
  if (PUBLIC) return new Response(null, { status: 404 });
  if (request.headers.has('origin') || request.headers.has('sec-fetch-site')) return refused(403, 'This address is for programs, not for web pages.');
  if (!/^application\/json\b/i.test(request.headers.get('content-type') ?? '')) return refused(415, 'Send Content-Type: application/json.');
  if (!(Number(request.headers.get('content-length') ?? NaN) <= API.queryBytes)) return refused(413, `Send a Content-Length of at most ${API.queryBytes} bytes.`);
  const login = loginOf(request.headers.get('authorization'));
  if (!login) return refused(401, 'Send the member and its token as Basic authentication.', undefined, { 'WWW-Authenticate': 'Basic realm="x64base", charset="UTF-8"' });
  let asked;
  try { asked = readAsked(await request.json()); } catch { asked = 'This is not JSON.'; }
  if (typeof asked === 'string') return refused(400, asked);

  const leave = room.enter(login.member);
  if (typeof leave === 'string') return refused(429, `At most ${API.each} queries of one member and ${API.atOnce} in all run at once. Try again when one has ended.`, undefined, { 'Retry-After': '1' });
  let db;
  try {
    const made = await inTurn(() => connected(login));
    if (made instanceof Response) return made;
    db = made;
    const start = performance.now();
    try {
      const found = await db.query(asked.sql, { maxRows: asked.maxRows, maxBytes: API.answerBytes, signal: request.signal });
      return new Response(answerText(found, asked.asText, Math.round(performance.now() - start)), { headers: JSON_TYPE });
    } catch (e) {
      if (e instanceof ServerError) return refused(400, e.message.trim(), e.state);
      if (e instanceof TooLarge) return refused(400, `The answer is over ${API.answerBytes / 1024 / 1024} MB. Ask for fewer rows or fields.`, '54000');
      return refused(502, 'The SQL server ended the connection during this query. It may have needed too much time.');
    }
  } finally {
    db?.close();
    leave();
  }
}
